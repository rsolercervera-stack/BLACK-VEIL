// BLACK VEIL — unified weapon system (Phases 4+5).
//
// Phase 5 refactor of the Phase 4 single-file shooter:
//  REUSED verbatim: the pooled FX (particles/decals/tracers/shells), the
//  analytic heightfield+collider raycast, synthesized audio hooks and
//  the player movement fusion (lean/prone/slide/stamina).
//  REFACTORED: flat Phase-4 JSON -> validated nested schema (5A), single
//  shoot() -> state machine + fire controller with recoil pattern /
//  bloom / modes / chamber / bolt & pump cycling (5B), 3 flat guns ->
//  9 data-driven weapons + knife + frag/smoke grenades (5C),
//  attachments that change stats, viewmodel and sound (5D), layered
//  procedural viewmodel animation (5E), per-class synthesized audio
//  (5F), slots/loadout/HUD/debug panel (5G).
//
// Every shot emits a HitEvent on `hitBus` (world hits have victimId
// null; Phase 6 dummies hook `victimRaycast` and receive exact zones).
// Tuning lives ONLY in src/config/weapons/*.json and
// src/config/attachments/*.json — add a weapon by adding a JSON file.
//
// Honest approximations: prop colliders still use generic height bands
// (terrain+3.2 m circles, +5.2 m boxes) with wood material for standard
// props; grenade prop collision shares the same bands. Props remain
// indestructible; destruction is a later phase if ever.

import * as THREE from 'three';
import { Terrain } from './terrain';
import { WORLD, ZONES } from './config';
import { BoxCollider, CircleCollider } from './props';
import { PlayerController } from './player';
import { ForestAudio } from './audio';
import { clamp } from './noise';
import {
  AttachmentDef, AttachmentSet, EventBus, FireMode, HitEvent, HitZone,
  NoiseEvent, WeaponDef, validateAttachmentDef, validateWeaponDef,
} from './weapons/types';
import {
  computeSpreadDeg, damageAt, DEG, penetrationCheck, recoilStep,
  shotInterval, ttkFor, zoneMultiplier,
} from './weapons/ballistics';
import { GrenadeSystem } from './weapons/grenades';

export type { HitEvent, NoiseEvent, HitZone } from './weapons/types';
export type { WeaponDef } from './weapons/types';

export type SurfaceName = 'dirt' | 'mud' | 'rock' | 'wood' | 'water' | 'leaves';

export interface RayHit {
  dist: number;
  point: THREE.Vector3;
  normal: THREE.Vector3;
  surface: SurfaceName;
}

/** Victim hook for Phase 6 dummies / Phase 7 bots. */
export interface VictimHit {
  dist: number;
  zone: HitZone;
  victimId: string;
  point: THREE.Vector3;
  normal: THREE.Vector3;
  backstab?: boolean;
}
export type VictimRaycaster = (
  origin: THREE.Vector3, dir: THREE.Vector3, maxDist: number,
) => VictimHit | null;

export type WeaponState =
  | 'idle' | 'firing' | 'reloading_tactical' | 'reloading_empty' | 'reloading_shell'
  | 'chambering' | 'switching_in' | 'switching_out' | 'sprinting'
  | 'inspecting' | 'melee' | 'throwing';

const STEP = 1 / 120; // fixed simulation step for weapon timing (Phase 4 kept)

// ---- data loading (5A): glob every JSON, validate, skip bad files ----

const weaponModules = import.meta.glob('./config/weapons/*.json', { eager: true }) as Record<string, { default: unknown }>;
const attachmentModules = import.meta.glob('./config/attachments/*.json', { eager: true }) as Record<string, { default: unknown }>;

const WEAPON_ORDER = ['ak47', 'm4a1', 'mp5', 'm249', 'kar98', 'rem870', 'glock17', 'deagle', 'knife'];

export function loadWeaponDefs(): WeaponDef[] {
  const defs: WeaponDef[] = [];
  for (const [path, mod] of Object.entries(weaponModules)) {
    const file = path.split('/').pop() ?? path;
    if (file === '_schema.json') continue;
    const res = validateWeaponDef((mod as { default: unknown }).default, file);
    if (!res.ok || !res.def) {
      for (const e of res.errors) console.warn(`[weapons] INVALID weapon definition skipped — ${e}`);
      continue;
    }
    defs.push(res.def);
  }
  defs.sort((a, b) => {
    const ia = WEAPON_ORDER.indexOf(a.id);
    const ib = WEAPON_ORDER.indexOf(b.id);
    const ka = ia >= 0 ? ia : 90;
    const kb = ib >= 0 ? ib : 90;
    return ka !== kb ? ka - kb : a.id.localeCompare(b.id);
  });
  return defs;
}

export function loadAttachmentDefs(): Map<string, AttachmentDef> {
  const map = new Map<string, AttachmentDef>();
  for (const [path, mod] of Object.entries(attachmentModules)) {
    const file = path.split('/').pop() ?? path;
    const res = validateAttachmentDef((mod as { default: unknown }).default, file);
    if (!res.ok || !res.def) {
      for (const e of res.errors) console.warn(`[weapons] INVALID attachment skipped — ${e}`);
      continue;
    }
    map.set(res.def.id, res.def);
  }
  return map;
}

// ---- effective stats: base JSON x attachment multipliers (5D) ----

export interface EffectiveStats {
  interval: number;
  magSize: number;
  reloadTac: number;
  reloadEmpty: number;
  perShell: number;
  adsTime: number;
  fovMult: number;
  sensMult: number;
  moveSpeedMult: number;
  recoilMult: number;
  spreadAdsMult: number;
  swayMult: number;
  range: number;
  flashMult: number;
  volumeMult: number;
  hearRadiusMult: number;
  suppressed: boolean;
}

function computeStats(def: WeaponDef, atts: AttachmentSet, byId: Map<string, AttachmentDef>): EffectiveStats {
  const get = (id: string | null): AttachmentDef | null => (id ? byId.get(id) ?? null : null);
  const optic = get(atts.optic);
  const muzzle = get(atts.muzzle);
  const grip = get(atts.grip);
  const mag = get(atts.mag);
  const mod = (a: AttachmentDef | null, key: string): number => {
    const v = a?.mods[key];
    return typeof v === 'number' ? v : 1;
  };
  const reloadMult = mod(mag, 'reloadTimeMult');
  return {
    interval: shotInterval(def),
    magSize: Math.max(0, Math.round(def.magazine.size * mod(mag, 'magSizeMult'))),
    reloadTac: def.reload.tactical * reloadMult,
    reloadEmpty: def.reload.empty * reloadMult,
    perShell: def.reload.perShell * reloadMult,
    adsTime: def.ads.time * mod(optic, 'adsTimeMult') * mod(grip, 'adsTimeMult'),
    fovMult: optic?.mods.fovMultiplier ?? def.ads.fovMultiplier,
    sensMult: def.ads.sensitivityMultiplier,
    moveSpeedMult: def.handling.moveSpeedMultiplier * mod(optic, 'moveSpeedMult'),
    recoilMult: mod(muzzle, 'recoilMult') * mod(grip, 'recoilMult'),
    spreadAdsMult: mod(optic, 'spreadAdsMult') * mod(muzzle, 'spreadAdsMult'),
    swayMult: mod(grip, 'swayMult'),
    range: def.ballistics.range * mod(muzzle, 'rangeMult'),
    flashMult: mod(muzzle, 'flashMult'),
    volumeMult: mod(muzzle, 'volumeMult'),
    hearRadiusMult: mod(muzzle, 'hearRadiusMult'),
    suppressed: atts.muzzle === 'suppressor',
  };
}

interface VmNodes {
  mag: THREE.Object3D | null;
  bolt: THREE.Object3D | null;
  pump: THREE.Object3D | null;
  slide: THREE.Object3D | null;
  attRed: THREE.Group;
  attAcog: THREE.Group;
  attSupp: THREE.Group;
  attGrip: THREE.Group;
  attMag: THREE.Group;
}

interface WeaponInstance {
  def: WeaponDef;
  stats: EffectiveStats;
  atts: AttachmentSet;
  mag: number;
  chambered: number;
  reserve: number;
  group: THREE.Group;
  muzzle: THREE.Object3D;
  eject: THREE.Object3D;
  nodes: VmNodes;
  magBaseY: number;
  sightY: number;
  mode: FireMode;
  nextShotAt: number;
  patternIdx: number;
  bloom: number;
  lastShotAt: number;
}

interface Projectile {
  mesh: THREE.Mesh;
  vel: THREE.Vector3;
  active: boolean;
  life: number;
  def: WeaponDef;
  attackerId: string;
}

const SURFACE_COLORS: Record<SurfaceName, THREE.Color> = {
  dirt: new THREE.Color(0x9a7c56),
  mud: new THREE.Color(0x5a4630),
  rock: new THREE.Color(0x9a9c94),
  wood: new THREE.Color(0xa37c4a),
  water: new THREE.Color(0xbfe0ea),
  leaves: new THREE.Color(0x6d7a3c),
};

// ---- small procedural textures for effects -------------------------------

function flashTexture(): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = c.height = 128;
  const ctx = c.getContext('2d')!;
  const g = ctx.createRadialGradient(64, 64, 2, 64, 64, 60);
  g.addColorStop(0, 'rgba(255,240,200,1)');
  g.addColorStop(0.35, 'rgba(255,190,90,0.85)');
  g.addColorStop(1, 'rgba(255,150,40,0)');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, 128, 128);
  ctx.strokeStyle = 'rgba(255,220,150,0.9)';
  ctx.lineWidth = 5;
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * Math.PI * 2 + 0.4;
    ctx.beginPath();
    ctx.moveTo(64, 64);
    ctx.lineTo(64 + Math.cos(a) * 62, 64 + Math.sin(a) * 62);
    ctx.stroke();
  }
  return new THREE.CanvasTexture(c);
}

function decalTexture(): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = c.height = 64;
  const ctx = c.getContext('2d')!;
  const g = ctx.createRadialGradient(32, 32, 2, 32, 32, 30);
  g.addColorStop(0, 'rgba(12,10,8,0.9)');
  g.addColorStop(0.55, 'rgba(16,13,10,0.55)');
  g.addColorStop(1, 'rgba(20,16,12,0)');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, 64, 64);
  ctx.fillStyle = 'rgba(10,8,6,0.75)';
  for (let i = 0; i < 9; i++) {
    const a = Math.random() * Math.PI * 2;
    const r = 12 + Math.random() * 16;
    ctx.beginPath();
    ctx.arc(32 + Math.cos(a) * r, 32 + Math.sin(a) * r, 2 + Math.random() * 4, 0, Math.PI * 2);
    ctx.fill();
  }
  return new THREE.CanvasTexture(c);
}

// ---- pooled effects -------------------------------------------------------

class ParticlePool {
  points: THREE.Points;
  private pos: Float32Array;
  private col: Float32Array;
  private vel: Float32Array;
  private life: Float32Array;
  private cursor = 0;
  private grav: number;

  constructor(scene: THREE.Scene, count = 600, grav = 6) {
    this.grav = grav;
    this.pos = new Float32Array(count * 3);
    this.col = new Float32Array(count * 3);
    this.vel = new Float32Array(count * 3);
    this.life = new Float32Array(count);
    for (let i = 0; i < count; i++) this.pos[i * 3 + 1] = -9999;
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(this.pos, 3));
    geo.setAttribute('color', new THREE.BufferAttribute(this.col, 3));
    geo.boundingSphere = new THREE.Sphere(new THREE.Vector3(), 3000);
    const mat = new THREE.PointsMaterial({
      size: 0.07, vertexColors: true, transparent: true, opacity: 0.95, depthWrite: false,
    });
    this.points = new THREE.Points(geo, mat);
    this.points.frustumCulled = false;
    this.points.renderOrder = 20;
    scene.add(this.points);
  }

  spawn(origin: THREE.Vector3, normal: THREE.Vector3, color: THREE.Color, n: number, speed: number, upBias = 0.3): void {
    const count = this.life.length;
    for (let k = 0; k < n; k++) {
      const i = this.cursor;
      this.cursor = (this.cursor + 1) % count;
      const i3 = i * 3;
      this.pos[i3] = origin.x;
      this.pos[i3 + 1] = origin.y;
      this.pos[i3 + 2] = origin.z;
      const th = Math.random() * Math.PI * 2;
      const ph = Math.acos(Math.random() * 2 - 1);
      const sp = speed * (0.35 + Math.random() * 0.85);
      this.vel[i3] = normal.x * sp * 0.55 + Math.sin(ph) * Math.cos(th) * sp * 0.7;
      this.vel[i3 + 1] = normal.y * sp * 0.55 + Math.cos(ph) * sp * 0.7 + upBias * speed;
      this.vel[i3 + 2] = normal.z * sp * 0.55 + Math.sin(ph) * Math.sin(th) * sp * 0.7;
      const tint = 0.75 + Math.random() * 0.45;
      this.col[i3] = color.r * tint;
      this.col[i3 + 1] = color.g * tint;
      this.col[i3 + 2] = color.b * tint;
      this.life[i] = 0.3 + Math.random() * 0.45;
    }
    (this.points.geometry.attributes.color as THREE.BufferAttribute).needsUpdate = true;
  }

  update(dt: number): void {
    let any = false;
    for (let i = 0; i < this.life.length; i++) {
      if (this.life[i] <= 0) continue;
      any = true;
      this.life[i] -= dt;
      const i3 = i * 3;
      if (this.life[i] <= 0) {
        this.pos[i3 + 1] = -9999;
        continue;
      }
      this.vel[i3 + 1] -= this.grav * dt;
      this.pos[i3] += this.vel[i3] * dt;
      this.pos[i3 + 1] += this.vel[i3 + 1] * dt;
      this.pos[i3 + 2] += this.vel[i3 + 2] * dt;
    }
    if (any) (this.points.geometry.attributes.position as THREE.BufferAttribute).needsUpdate = true;
  }
}

class DecalPool {
  mesh: THREE.InstancedMesh;
  private age: Float32Array;
  private scale0: Float32Array;
  private cursor = 0;
  private dummy = new THREE.Object3D();

  constructor(scene: THREE.Scene, count = 96) {
    const geo = new THREE.PlaneGeometry(1, 1);
    const mat = new THREE.MeshBasicMaterial({
      map: decalTexture(), transparent: true, depthWrite: false,
      polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2,
    });
    this.mesh = new THREE.InstancedMesh(geo, mat, count);
    this.mesh.frustumCulled = false;
    this.mesh.renderOrder = 5;
    this.age = new Float32Array(count).fill(1e9);
    this.scale0 = new Float32Array(count);
    for (let i = 0; i < count; i++) {
      this.dummy.position.set(0, -9999, 0);
      this.dummy.scale.setScalar(0.0001);
      this.dummy.updateMatrix();
      this.mesh.setMatrixAt(i, this.dummy.matrix);
    }
    this.mesh.instanceMatrix.needsUpdate = true;
    scene.add(this.mesh);
  }

  spawn(point: THREE.Vector3, normal: THREE.Vector3, size: number): void {
    const i = this.cursor;
    this.cursor = (this.cursor + 1) % this.age.length;
    this.age[i] = 0;
    this.scale0[i] = size;
    const q = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 0, 1), normal);
    const roll = new THREE.Quaternion().setFromAxisAngle(normal, Math.random() * Math.PI * 2);
    q.premultiply(roll);
    this.dummy.position.copy(point).addScaledVector(normal, 0.03);
    this.dummy.quaternion.copy(q);
    this.dummy.scale.setScalar(size);
    this.dummy.updateMatrix();
    this.mesh.setMatrixAt(i, this.dummy.matrix);
    this.mesh.instanceMatrix.needsUpdate = true;
  }

  update(dt: number): void {
    let dirty = false;
    for (let i = 0; i < this.age.length; i++) {
      if (this.age[i] > 10) continue;
      this.age[i] += dt;
      if (this.age[i] > 9) {
        const s = Math.max(0.0001, this.scale0[i] * (1 - (this.age[i] - 9)));
        this.mesh.getMatrixAt(i, this.dummy.matrix);
        this.dummy.matrix.decompose(this.dummy.position, this.dummy.quaternion, this.dummy.scale);
        this.dummy.scale.setScalar(s);
        this.dummy.updateMatrix();
        this.mesh.setMatrixAt(i, this.dummy.matrix);
        dirty = true;
      }
    }
    if (dirty) this.mesh.instanceMatrix.needsUpdate = true;
  }
}

class TracerPool {
  private meshes: THREE.Mesh[] = [];
  private life: Float32Array;
  private cursor = 0;
  private tmp = new THREE.Vector3();

  constructor(scene: THREE.Scene, count = 16) {
    this.life = new Float32Array(count);
    const geo = new THREE.BoxGeometry(0.014, 0.014, 1);
    geo.translate(0, 0, 0.5);
    for (let i = 0; i < count; i++) {
      const mat = new THREE.MeshBasicMaterial({
        color: 0xffd27a, transparent: true, opacity: 0, blending: THREE.AdditiveBlending, depthWrite: false,
      });
      const m = new THREE.Mesh(geo, mat);
      m.visible = false;
      m.frustumCulled = false;
      m.renderOrder = 21;
      scene.add(m);
      this.meshes.push(m);
    }
  }

  spawn(from: THREE.Vector3, to: THREE.Vector3, colorHex: number): void {
    const i = this.cursor;
    this.cursor = (this.cursor + 1) % this.meshes.length;
    const m = this.meshes[i];
    const mat = m.material as THREE.MeshBasicMaterial;
    mat.color.setHex(colorHex);
    mat.opacity = 0.85;
    m.position.copy(from);
    m.lookAt(to.x, to.y, to.z);
    this.tmp.copy(to).sub(from);
    const len = Math.max(0.2, this.tmp.length());
    m.scale.set(1, 1, len);
    m.visible = true;
    this.life[i] = 0.07;
  }

  update(dt: number): void {
    for (let i = 0; i < this.meshes.length; i++) {
      if (this.life[i] <= 0) continue;
      this.life[i] -= dt;
      const mat = this.meshes[i].material as THREE.MeshBasicMaterial;
      mat.opacity = Math.max(0, this.life[i] / 0.07) * 0.85;
      if (this.life[i] <= 0) this.meshes[i].visible = false;
    }
  }
}

class ShellPool {
  mesh: THREE.InstancedMesh;
  private pos: THREE.Vector3[] = [];
  private vel: THREE.Vector3[] = [];
  private rot: THREE.Euler[] = [];
  private rotVel: THREE.Euler[] = [];
  private life: Float32Array;
  private cursor = 0;
  private dummy = new THREE.Object3D();
  private terrain: Terrain;

  constructor(scene: THREE.Scene, terrain: Terrain, count = 24) {
    this.terrain = terrain;
    const geo = new THREE.BoxGeometry(0.014, 0.014, 0.04);
    const mat = new THREE.MeshStandardMaterial({ color: 0xc9a24a, metalness: 0.7, roughness: 0.35 });
    this.mesh = new THREE.InstancedMesh(geo, mat, count);
    this.mesh.frustumCulled = false;
    this.life = new Float32Array(count).fill(1e9);
    for (let i = 0; i < count; i++) {
      this.pos.push(new THREE.Vector3(0, -9999, 0));
      this.vel.push(new THREE.Vector3());
      this.rot.push(new THREE.Euler());
      this.rotVel.push(new THREE.Euler());
      this.dummy.position.copy(this.pos[i]);
      this.dummy.scale.setScalar(0.0001);
      this.dummy.updateMatrix();
      this.mesh.setMatrixAt(i, this.dummy.matrix);
    }
    this.mesh.instanceMatrix.needsUpdate = true;
    this.mesh.castShadow = false;
    scene.add(this.mesh);
  }

  spawn(origin: THREE.Vector3, right: THREE.Vector3, up: THREE.Vector3, back: THREE.Vector3): void {
    const i = this.cursor;
    this.cursor = (this.cursor + 1) % this.life.length;
    this.life[i] = 0;
    this.pos[i].copy(origin);
    this.vel[i].copy(right).multiplyScalar(1.1 + Math.random() * 0.4)
      .addScaledVector(up, 1.6 + Math.random() * 0.5)
      .addScaledVector(back, 0.3);
    this.rot[i].set(Math.random() * 3, Math.random() * 3, Math.random() * 3);
    this.rotVel[i].set((Math.random() - 0.5) * 24, (Math.random() - 0.5) * 24, (Math.random() - 0.5) * 24);
    this.dummy.position.copy(this.pos[i]);
    this.dummy.rotation.copy(this.rot[i]);
    this.dummy.scale.setScalar(1);
    this.dummy.updateMatrix();
    this.mesh.setMatrixAt(i, this.dummy.matrix);
    this.mesh.instanceMatrix.needsUpdate = true;
  }

  update(dt: number): void {
    let dirty = false;
    for (let i = 0; i < this.life.length; i++) {
      if (this.life[i] > 5) continue;
      this.life[i] += dt;
      const p = this.pos[i];
      const v = this.vel[i];
      if (this.life[i] >= 5) {
        this.dummy.position.set(0, -9999, 0);
        this.dummy.scale.setScalar(0.0001);
      } else {
        v.y -= 7.5 * dt;
        p.addScaledVector(v, dt);
        const g = this.terrain.height(p.x, p.z) + 0.02;
        if (p.y < g) {
          p.y = g;
          v.y = Math.abs(v.y) > 0.8 ? -v.y * 0.3 : 0;
          v.x *= 0.6;
          v.z *= 0.6;
          this.rotVel[i].x *= 0.5;
          this.rotVel[i].y *= 0.5;
          this.rotVel[i].z *= 0.5;
        }
        this.rot[i].x += this.rotVel[i].x * dt;
        this.rot[i].y += this.rotVel[i].y * dt;
        this.rot[i].z += this.rotVel[i].z * dt;
        this.dummy.position.copy(p);
        this.dummy.rotation.copy(this.rot[i]);
        this.dummy.scale.setScalar(1);
      }
      this.dummy.updateMatrix();
      this.mesh.setMatrixAt(i, this.dummy.matrix);
      dirty = true;
    }
    if (dirty) this.mesh.instanceMatrix.needsUpdate = true;
  }
}


// ---- procedural first-person viewmodels (5E) -------------------------------
// Shared materials only; each gun is a handful of boxes/cylinders
// (~30-60 meshes, well under the 15k-tri budget — real GLBs drop in at
// model.firstPerson later without touching this code). Attachment
// meshes live on socket groups and toggle with the loadout (5D).

const VM_MATS = {
  gunmetal: new THREE.MeshStandardMaterial({ color: 0x2b2e33, metalness: 0.65, roughness: 0.45 }),
  polymer: new THREE.MeshStandardMaterial({ color: 0x33382e, metalness: 0.1, roughness: 0.85 }),
  wood: new THREE.MeshStandardMaterial({ color: 0x6e4a2f, metalness: 0, roughness: 0.8 }),
  steel: new THREE.MeshStandardMaterial({ color: 0x777d84, metalness: 0.85, roughness: 0.35 }),
  glove: new THREE.MeshStandardMaterial({ color: 0x2a2c26, metalness: 0, roughness: 0.95 }),
  blade: new THREE.MeshStandardMaterial({ color: 0xb9c1c7, metalness: 0.9, roughness: 0.25 }),
  lens: new THREE.MeshBasicMaterial({ color: 0x2a4a5a }),
  redDot: new THREE.MeshBasicMaterial({ color: 0xff2a1a }),
  magDark: new THREE.MeshStandardMaterial({ color: 0x23262a, metalness: 0.5, roughness: 0.5 }),
};

function vmBox(mat: THREE.Material, w: number, h: number, d: number, x: number, y: number, z: number, rx = 0, rz = 0): THREE.Mesh {
  const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mat);
  m.position.set(x, y, z);
  m.rotation.x = rx;
  m.rotation.z = rz;
  return m;
}
function vmBarrel(mat: THREE.Material, r: number, len: number, x: number, y: number, z: number): THREE.Mesh {
  const m = new THREE.Mesh(new THREE.CylinderGeometry(r, r, len, 10), mat);
  m.rotation.x = Math.PI / 2;
  m.position.set(x, y, z);
  return m;
}
function vmHand(x: number, y: number, z: number, rz = 0): THREE.Mesh {
  const m = new THREE.Mesh(new THREE.SphereGeometry(0.05, 10, 8), VM_MATS.glove);
  m.scale.set(0.85, 0.62, 1.7);
  m.position.set(x, y, z);
  m.rotation.z = rz;
  return m;
}

interface VmBuild {
  group: THREE.Group;
  muzzle: THREE.Object3D;
  eject: THREE.Object3D;
  sightY: number;
  nodes: VmNodes;
  magBaseY: number;
}

/** Attachment meshes on the JSON sockets (optic/muzzle/underbarrel). */
function buildAttachments(def: WeaponDef, nodes: VmNodes, magAnchor: [number, number, number]): void {
  const [ox, oy, oz] = def.model.sockets.optic;
  // red dot: base + frame + emissive dot (no extra camera/shader cost)
  nodes.attRed.position.set(ox, oy, oz);
  nodes.attRed.add(vmBox(VM_MATS.gunmetal, 0.034, 0.012, 0.05, 0, -0.012, 0));
  nodes.attRed.add(vmBox(VM_MATS.gunmetal, 0.006, 0.04, 0.02, -0.016, 0.012, 0));
  nodes.attRed.add(vmBox(VM_MATS.gunmetal, 0.006, 0.04, 0.02, 0.016, 0.012, 0));
  nodes.attRed.add(vmBox(VM_MATS.gunmetal, 0.04, 0.006, 0.02, 0, 0.032, 0));
  const dot = new THREE.Mesh(new THREE.SphereGeometry(0.0035, 8, 6), VM_MATS.redDot);
  dot.position.set(0, 0.014, 0);
  nodes.attRed.add(dot);
  // ACOG: tube + lenses
  nodes.attAcog.position.set(ox, oy + 0.012, oz - 0.01);
  nodes.attAcog.add(vmBox(VM_MATS.gunmetal, 0.036, 0.016, 0.09, 0, -0.018, 0));
  nodes.attAcog.add(vmBarrel(VM_MATS.gunmetal, 0.021, 0.14, 0, 0, -0.01));
  const lensF = new THREE.Mesh(new THREE.CircleGeometry(0.018, 14), VM_MATS.lens);
  lensF.position.set(0, 0, -0.082);
  lensF.rotation.y = Math.PI;
  nodes.attAcog.add(lensF);
  nodes.attAcog.add(vmBarrel(VM_MATS.polymer, 0.024, 0.03, 0, 0, 0.065));
  // suppressor on the muzzle socket, extending forward
  const [mx, my, mz] = def.model.sockets.muzzle;
  nodes.attSupp.position.set(mx, my, mz - 0.085);
  nodes.attSupp.add(vmBarrel(VM_MATS.magDark, 0.021, 0.2, 0, 0, 0));
  nodes.attSupp.add(vmBarrel(VM_MATS.gunmetal, 0.024, 0.03, 0, 0, 0.08));
  // vertical foregrip under the handguard
  const [ux, uy, uz] = def.model.sockets.underbarrel;
  nodes.attGrip.position.set(ux, uy - 0.05, uz);
  nodes.attGrip.add(vmBox(VM_MATS.polymer, 0.036, 0.1, 0.05, 0, 0, 0, 0, 0.12));
  // extended magazine (taller box over the standard mag anchor)
  nodes.attMag.position.set(magAnchor[0], magAnchor[1] - 0.045, magAnchor[2]);
  nodes.attMag.add(vmBox(VM_MATS.magDark, 0.05, 0.3, 0.105, 0, 0, 0, 0.12));
}

function emptyNodes(): VmNodes {
  return {
    mag: null, bolt: null, pump: null, slide: null,
    attRed: new THREE.Group(), attAcog: new THREE.Group(), attSupp: new THREE.Group(),
    attGrip: new THREE.Group(), attMag: new THREE.Group(),
  };
}

function buildViewmodel(def: WeaponDef): VmBuild {
  const id = def.id;
  const g = new THREE.Group();
  const muzzle = new THREE.Object3D();
  muzzle.position.set(...def.model.sockets.muzzle);
  const eject = new THREE.Object3D();
  eject.position.set(...def.effects.ejectPortOffset);
  const nodes = emptyNodes();
  let sightY = 0.085;
  let magAnchor: [number, number, number] = [0, -0.15, -0.18];

  if (id === 'ak47') {
    sightY = 0.078;
    g.add(vmBox(VM_MATS.gunmetal, 0.055, 0.095, 0.58, 0, 0, -0.05));
    g.add(vmBox(VM_MATS.gunmetal, 0.05, 0.03, 0.4, 0, 0.055, -0.02));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.016, 0.36, 0, 0.045, -0.55));
    g.add(vmBarrel(VM_MATS.steel, 0.02, 0.05, 0, 0.045, -0.72));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.013, 0.3, 0, 0.075, -0.5));
    g.add(vmBox(VM_MATS.wood, 0.06, 0.07, 0.3, 0, 0.03, -0.42));
    const hood = new THREE.Mesh(new THREE.TorusGeometry(0.018, 0.004, 6, 12), VM_MATS.gunmetal);
    hood.position.set(0, 0.085, -0.68);
    g.add(hood);
    g.add(vmBox(VM_MATS.wood, 0.05, 0.09, 0.3, 0, -0.01, 0.38, 0.06));
    g.add(vmBox(VM_MATS.polymer, 0.04, 0.11, 0.05, 0, -0.1, 0.12, -0.35));
    const mag = new THREE.Group();
    mag.position.set(0, -0.05, -0.16);
    mag.add(vmBox(VM_MATS.magDark, 0.045, 0.13, 0.1, 0, -0.05, -0.02, 0.25));
    mag.add(vmBox(VM_MATS.magDark, 0.045, 0.13, 0.1, 0, -0.13, -0.045, 0.5));
    g.add(mag);
    nodes.mag = mag;
    g.add(vmHand(-0.01, -0.045, -0.4));
    g.add(vmHand(0.005, -0.095, 0.13, -0.3));
  } else if (id === 'm4a1') {
    sightY = 0.088;
    g.add(vmBox(VM_MATS.gunmetal, 0.055, 0.09, 0.52, 0, 0, -0.04));
    g.add(vmBox(VM_MATS.gunmetal, 0.052, 0.02, 0.42, 0, 0.062, -0.08)); // top rail
    for (let i = 0; i < 6; i++) g.add(vmBox(VM_MATS.gunmetal, 0.056, 0.012, 0.02, 0, 0.075, 0.06 - i * 0.055));
    g.add(vmBox(VM_MATS.polymer, 0.06, 0.075, 0.34, 0, 0.005, -0.44));
    for (let i = 0; i < 4; i++) g.add(vmBox(VM_MATS.polymer, 0.064, 0.079, 0.018, 0, 0.005, -0.32 - i * 0.07));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.014, 0.3, 0, 0.045, -0.66));
    g.add(vmBox(VM_MATS.gunmetal, 0.006, 0.06, 0.05, 0, 0.085, -0.62, 0.2)); // front sight
    g.add(vmBox(VM_MATS.polymer, 0.05, 0.085, 0.28, 0, -0.005, 0.36, 0.04));
    g.add(vmBox(VM_MATS.polymer, 0.04, 0.11, 0.05, 0, -0.1, 0.1, -0.35));
    const mag = vmBox(VM_MATS.magDark, 0.045, 0.22, 0.09, 0, -0.15, -0.16, 0.18);
    g.add(mag);
    nodes.mag = mag;
    g.add(vmHand(-0.005, -0.055, -0.42));
    g.add(vmHand(0.005, -0.095, 0.11, -0.3));
  } else if (id === 'mp5') {
    sightY = 0.082;
    g.add(vmBox(VM_MATS.gunmetal, 0.05, 0.09, 0.5, 0, 0, -0.06));
    g.add(vmBox(VM_MATS.polymer, 0.055, 0.075, 0.34, 0, 0.01, -0.4));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.013, 0.2, 0, 0.04, -0.62));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.02, 0.09, 0, 0.04, -0.7));
    const ring = new THREE.Mesh(new THREE.TorusGeometry(0.028, 0.006, 6, 14), VM_MATS.gunmetal);
    ring.position.set(0, 0.095, -0.62);
    g.add(ring);
    g.add(vmBox(VM_MATS.polymer, 0.05, 0.1, 0.26, 0, -0.01, 0.34));
    g.add(vmBox(VM_MATS.polymer, 0.04, 0.11, 0.05, 0, -0.1, 0.1, -0.3));
    const mag = vmBox(VM_MATS.gunmetal, 0.04, 0.2, 0.07, 0, -0.13, -0.22, 0.18);
    g.add(mag);
    nodes.mag = mag;
    magAnchor = [0, -0.14, -0.22];
    g.add(vmHand(-0.005, -0.04, -0.38));
    g.add(vmHand(0.005, -0.095, 0.11, -0.3));
  } else if (id === 'm249') {
    sightY = 0.095;
    g.add(vmBox(VM_MATS.gunmetal, 0.07, 0.12, 0.55, 0, 0, -0.02));
    g.add(vmBox(VM_MATS.polymer, 0.075, 0.09, 0.34, 0, 0.01, -0.44));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.028, 0.34, 0, 0.045, -0.68));
    g.add(vmBox(VM_MATS.gunmetal, 0.008, 0.07, 0.008, 0, 0.09, -0.8));
    g.add(vmBox(VM_MATS.gunmetal, 0.02, 0.02, 0.3, 0, 0.1, -0.05)); // carry handle bar
    g.add(vmBox(VM_MATS.gunmetal, 0.02, 0.05, 0.03, 0, 0.075, 0.08));
    g.add(vmBox(VM_MATS.gunmetal, 0.02, 0.05, 0.03, 0, 0.075, -0.18));
    g.add(vmBox(VM_MATS.polymer, 0.055, 0.1, 0.26, 0, -0.01, 0.36, 0.05));
    g.add(vmBox(VM_MATS.polymer, 0.04, 0.11, 0.05, 0, -0.1, 0.14, -0.3));
    const mag = vmBox(VM_MATS.magDark, 0.09, 0.16, 0.17, 0, -0.13, -0.18);
    g.add(mag);
    nodes.mag = mag;
    magAnchor = [0, -0.13, -0.18];
    // folded bipod legs along the barrel
    for (const sx of [-1, 1]) {
      const leg = vmBarrel(VM_MATS.steel, 0.006, 0.3, sx * 0.035, 0.005, -0.62);
      leg.rotation.z = sx * 0.16;
      g.add(leg);
    }
    g.add(vmHand(-0.01, -0.05, -0.44));
    g.add(vmHand(0.005, -0.095, 0.15, -0.3));
  } else if (id === 'kar98') {
    sightY = 0.118;
    g.add(vmBox(VM_MATS.wood, 0.055, 0.1, 0.34, 0, -0.03, 0.4, 0.1));  // buttstock
    g.add(vmBox(VM_MATS.wood, 0.052, 0.075, 0.62, 0, -0.015, -0.28)); // forestock
    g.add(vmBarrel(VM_MATS.gunmetal, 0.019, 0.55, 0, 0.045, -0.35));   // barrel
    g.add(vmBarrel(VM_MATS.gunmetal, 0.012, 0.3, 0, 0.045, -0.82));
    g.add(vmBox(VM_MATS.gunmetal, 0.006, 0.05, 0.006, 0, 0.085, -0.9));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.026, 0.18, 0, 0.045, 0.02));    // receiver
    const bolt = new THREE.Group();
    bolt.position.set(0.03, 0.05, 0.06);
    const boltArm = vmBarrel(VM_MATS.steel, 0.006, 0.05, 0.02, 0, 0);
    boltArm.rotation.z = Math.PI / 2.4;
    bolt.add(boltArm);
    const knob = new THREE.Mesh(new THREE.SphereGeometry(0.013, 8, 6), VM_MATS.gunmetal);
    knob.position.set(0.045, -0.012, 0);
    bolt.add(knob);
    g.add(bolt);
    nodes.bolt = bolt;
    // integral scope
    g.add(vmBox(VM_MATS.gunmetal, 0.03, 0.035, 0.03, 0, 0.085, -0.02));
    g.add(vmBox(VM_MATS.gunmetal, 0.03, 0.035, 0.03, 0, 0.085, -0.18));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.017, 0.26, 0, 0.115, -0.1));
    g.add(vmBarrel(VM_MATS.polymer, 0.021, 0.05, 0, 0.115, -0.24));
    const lensF = new THREE.Mesh(new THREE.CircleGeometry(0.015, 14), VM_MATS.lens);
    lensF.position.set(0, 0.115, -0.272);
    lensF.rotation.y = Math.PI;
    g.add(lensF);
    const tur = new THREE.Mesh(new THREE.CylinderGeometry(0.011, 0.011, 0.02, 8), VM_MATS.gunmetal);
    tur.position.set(0, 0.138, -0.1);
    g.add(tur);
    g.add(vmHand(-0.01, -0.055, -0.36));
    g.add(vmHand(0.005, -0.08, 0.18, -0.35));
  } else if (id === 'rem870') {
    sightY = 0.078;
    g.add(vmBox(VM_MATS.gunmetal, 0.052, 0.085, 0.3, 0, 0, 0.08));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.013, 0.52, 0, 0.05, -0.5));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.011, 0.44, 0, 0.012, -0.42)); // tube
    const pump = new THREE.Group();
    pump.position.set(0, 0.012, -0.34);
    pump.add(vmBarrel(VM_MATS.polymer, 0.021, 0.16, 0, 0, 0));
    g.add(pump);
    nodes.pump = pump;
    const bead = new THREE.Mesh(new THREE.SphereGeometry(0.006, 8, 6), VM_MATS.steel);
    bead.position.set(0, 0.072, -0.74);
    g.add(bead);
    g.add(vmBox(VM_MATS.polymer, 0.05, 0.095, 0.3, 0, -0.015, 0.36, 0.08));
    g.add(vmBox(VM_MATS.polymer, 0.04, 0.11, 0.05, 0, -0.1, 0.16, -0.3));
    g.add(vmHand(-0.005, -0.04, -0.34));
    g.add(vmHand(0.005, -0.095, 0.17, -0.3));
  } else if (id === 'glock17' || id === 'deagle') {
    const big = id === 'deagle';
    sightY = big ? 0.082 : 0.075;
    const slide = new THREE.Group();
    slide.position.set(0, 0, 0);
    slide.add(vmBox(VM_MATS.gunmetal, big ? 0.05 : 0.042, big ? 0.055 : 0.05, big ? 0.26 : 0.2, 0, 0.045, big ? -0.12 : -0.1));
    slide.add(vmBarrel(VM_MATS.steel, big ? 0.016 : 0.011, 0.03, 0, 0.045, big ? -0.26 : -0.21));
    slide.add(vmBox(VM_MATS.gunmetal, 0.006, 0.025, 0.006, 0, 0.08, big ? -0.24 : -0.19));
    slide.add(vmBox(VM_MATS.gunmetal, 0.03, 0.02, 0.006, 0, 0.078, 0.0));
    if (big) slide.add(vmBox(VM_MATS.gunmetal, 0.014, 0.03, 0.02, 0, 0.06, 0.03, -0.4)); // hammer
    g.add(slide);
    nodes.slide = slide;
    g.add(vmBox(VM_MATS.polymer, big ? 0.046 : 0.04, 0.06, big ? 0.2 : 0.17, 0, -0.005, big ? -0.09 : -0.08));
    const mag = vmBox(VM_MATS.polymer, 0.038, big ? 0.15 : 0.13, 0.055, 0, -0.09, big ? 0.03 : 0.02, big ? -0.22 : -0.18);
    g.add(mag);
    nodes.mag = mag;
    magAnchor = [0, -0.1, big ? 0.03 : 0.02];
    g.add(vmBox(VM_MATS.polymer, 0.042, 0.02, 0.07, 0, -0.16, 0.045));
    g.add(vmHand(0.01, -0.085, 0.03, -0.25));
    g.add(vmHand(-0.03, -0.06, -0.02, 0.2));
  } else if (id === 'knife') {
    sightY = 0.05;
    const blade = vmBox(VM_MATS.blade, 0.005, 0.045, 0.27, 0, 0.02, -0.22);
    g.add(blade);
    const tip = new THREE.Mesh(new THREE.ConeGeometry(0.023, 0.08, 8), VM_MATS.blade);
    tip.scale.set(0.12, 1, 1);
    tip.rotation.x = -Math.PI / 2;
    tip.position.set(0, 0.02, -0.39);
    g.add(tip);
    g.add(vmBox(VM_MATS.steel, 0.02, 0.07, 0.015, 0, 0.01, -0.07));
    const handle = vmBarrel(VM_MATS.polymer, 0.017, 0.13, 0, 0.005, 0.01);
    g.add(handle);
    for (let i = 0; i < 3; i++) {
      const ridge = new THREE.Mesh(new THREE.TorusGeometry(0.018, 0.003, 6, 12), VM_MATS.gunmetal);
      ridge.position.set(0, 0.005, -0.02 + i * 0.03);
      g.add(ridge);
    }
    const hand = vmHand(0.005, -0.01, 0.03, -0.2);
    g.add(hand);
    g.rotation.x = -0.12;
  } else {
    // generic procedural fallback for any new JSON-only weapon
    sightY = 0.08;
    g.add(vmBox(VM_MATS.gunmetal, 0.05, 0.09, 0.55, 0, 0, -0.05));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.014, 0.35, 0, 0.045, -0.55));
    g.add(vmBox(VM_MATS.polymer, 0.05, 0.09, 0.28, 0, -0.01, 0.36));
    g.add(vmBox(VM_MATS.magDark, 0.045, 0.2, 0.09, 0, -0.14, -0.16, 0.2));
    g.add(vmHand(-0.005, -0.045, -0.38));
    g.add(vmHand(0.005, -0.095, 0.12, -0.3));
  }

  buildAttachments(def, nodes, magAnchor);
  for (const att of [nodes.attRed, nodes.attAcog, nodes.attSupp, nodes.attGrip, nodes.attMag]) {
    att.visible = false;
    g.add(att);
  }
  g.add(muzzle);
  g.add(eject);
  g.traverse((o) => {
    if (o instanceof THREE.Mesh) {
      o.castShadow = false;
      o.receiveShadow = false;
      o.frustumCulled = false;
    }
  });
  const magBaseY = nodes.mag ? nodes.mag.position.y : 0;
  return { group: g, muzzle, eject, sightY, nodes, magBaseY };
}

// ---- the weapon system (5B fire control + 5C content + 5G inventory) ----

export class WeaponSystem {
  /** Current aim spread (radians), for the dynamic crosshair. */
  spreadNow = 0.02;
  spreadDegNow = 2;
  /** Unified buses: Phase 6 dummies / Phase 7 bots / HUD subscribe here. */
  hitBus = new EventBus<HitEvent>();
  noiseBus = new EventBus<NoiseEvent>();
  /** Phase 6/7 victim raycast hook (null until a victim system exists). */
  victimRaycast: VictimRaycaster | null = null;
  /** Phase 9 health hook (default: camera trauma only). */
  onPlayerDamaged: ((damage: number, ev: HitEvent) => void) | null = null;
  /** Debug (F1 panel): firing never consumes ammunition. */
  infiniteAmmo = false;
  state: WeaponState = 'idle';
  readonly grenades: GrenadeSystem;

  private scene: THREE.Scene;
  private camera: THREE.PerspectiveCamera;
  private terrain: Terrain;
  private circles: CircleCollider[];
  private boxes: BoxCollider[];
  private player: PlayerController;
  private audio: ForestAudio;
  private canvas: HTMLElement | null = null;
  private attachmentsById: Map<string, AttachmentDef>;
  private inventory: WeaponInstance[] = [];
  private current = 0;
  private prevIndex = -1;
  private lastBySlot = new Map<string, number>();
  private fragDef: WeaponDef | null = null;
  private smokeDef: WeaponDef | null = null;
  private fragCount = 0;
  private smokeCount = 0;
  private vmRoot = new THREE.Group();

  private particles: ParticlePool;
  private decals: DecalPool;
  private tracers: TracerPool;
  private shells: ShellPool;
  private projectiles: Projectile[] = [];
  private flashSprite: THREE.Sprite;
  private flashTimer = 0;
  private flashLight: THREE.PointLight;

  private simTime = 0;
  private acc = 0;
  private stateEnd = 0;
  private switchTarget = -1;
  private fireHeld = false;
  private prevFireHeld = false;
  private adsHeld = false;
  private adsAmount = 0;
  private burstLeft = 0;
  private sprintReadyAt = 0;
  private unrecPitch = 0;
  private unrecYaw = 0;
  private lastShotAt = -9;
  private kick = 0;
  private kickPitchV = 0;
  private kickYawV = 0;
  private swayX = 0;
  private swayY = 0;
  private prevYaw = 0;
  private prevPitch = 0;
  private bobPhase = 0;
  private sprintPose = 0;
  private wallLower = 0;
  private wallDist = 9;
  private wallTimer = 0;
  private inspectT = 0;
  private meleeDownAt = -9;
  private meleeHeavy = false;
  private meleeHitAt = 0;
  private meleeHitDone = false;
  private throwKind: 'frag' | 'smoke' | null = null;
  private throwStartedAt = 0;
  private shiftHeld = false;
  private breathRemaining = 4.5;
  private breathRecoverUntil = 0;
  private breathHeld = false;
  private scopeZoomIdx = 0;
  private lastSwayYaw = 0;
  private lastSwayPitch = 0;
  private hitmarkTimer = 0;
  private pickupTimer = 0;
  private hudTimer = 0;
  private panelTimer = 0;
  private loadoutOpen = false;
  private debugOpen = false;
  private loadoutWeaponId = '';

  private orgV = new THREE.Vector3();
  private dirV = new THREE.Vector3();
  private rightV = new THREE.Vector3();
  private upV = new THREE.Vector3();
  private tmpV = new THREE.Vector3();
  private tmpV2 = new THREE.Vector3();
  private tmpEnd = new THREE.Vector3();
  private tmpDir = new THREE.Vector3();
  private tmpColor = new THREE.Color();

  private static HIP_POS = new THREE.Vector3(0.235, -0.24, -0.55);
  private pickups: Array<{ mesh: THREE.Group; x: number; z: number; respawnAt: number }> = [];

  constructor(
    scene: THREE.Scene, camera: THREE.PerspectiveCamera, terrain: Terrain,
    circles: CircleCollider[], boxes: BoxCollider[],
    player: PlayerController, audio: ForestAudio,
  ) {
    this.scene = scene;
    this.camera = camera;
    this.terrain = terrain;
    this.circles = circles;
    this.boxes = boxes;
    this.player = player;
    this.audio = audio;
    this.canvas = document.getElementById('app')?.querySelector('canvas') ?? null;

    this.attachmentsById = loadAttachmentDefs();
    const defs = loadWeaponDefs();
    const saved = this.loadSavedLoadout();
    for (const def of defs) {
      if (def.class === 'throwable') {
        if (def.throwable?.itemType === 'frag') { this.fragDef = def; this.fragCount = def.throwable.inventory; }
        if (def.throwable?.itemType === 'smoke') { this.smokeDef = def; this.smokeCount = def.throwable.inventory; }
        continue;
      }
      const atts: AttachmentSet = this.sanitiseAtts(def, saved.atts[def.id]);
      const vm = buildViewmodel(def);
      const inst: WeaponInstance = {
        def, stats: computeStats(def, atts, this.attachmentsById), atts,
        mag: def.magazine.size, chambered: 0, reserve: def.magazine.reserve,
        group: vm.group, muzzle: vm.muzzle, eject: vm.eject, nodes: vm.nodes,
        magBaseY: vm.magBaseY, sightY: vm.sightY,
        mode: def.fire.defaultMode, nextShotAt: 0, patternIdx: 0, bloom: 0, lastShotAt: -9,
      };
      // chamber the first round for chambered weapons
      if (def.magazine.chamberRound && inst.mag > 0) { inst.mag--; inst.chambered = 1; }
      vm.group.visible = false;
      this.vmRoot.add(vm.group);
      this.inventory.push(inst);
      this.applyAttachmentNodes(inst);
    }
    const firstPrimary = this.inventory.findIndex((i) => i.def.slot === 'primary');
    this.current = firstPrimary >= 0 ? firstPrimary : 0;
    if (this.inventory[this.current]) this.inventory[this.current].group.visible = true;
    this.lastBySlot.set('primary', this.current);
    this.vmRoot.position.copy(WeaponSystem.HIP_POS);
    camera.add(this.vmRoot);

    this.particles = new ParticlePool(scene);
    this.decals = new DecalPool(scene);
    this.tracers = new TracerPool(scene);
    this.shells = new ShellPool(scene, terrain);
    // sniper projectile streaks
    const projGeo = new THREE.BoxGeometry(0.012, 0.012, 0.5);
    for (let i = 0; i < 6; i++) {
      const m = new THREE.Mesh(projGeo, new THREE.MeshBasicMaterial({
        color: 0xfff2b0, transparent: true, opacity: 0.9, blending: THREE.AdditiveBlending, depthWrite: false,
      }));
      m.visible = false;
      m.frustumCulled = false;
      scene.add(m);
      this.projectiles.push({ mesh: m, vel: new THREE.Vector3(), active: false, life: 0, def: null as unknown as WeaponDef, attackerId: 'player' });
    }

    const flashMat = new THREE.SpriteMaterial({
      map: flashTexture(), transparent: true, depthWrite: false, blending: THREE.AdditiveBlending,
    });
    this.flashSprite = new THREE.Sprite(flashMat);
    this.flashSprite.visible = false;
    this.flashSprite.renderOrder = 30;
    scene.add(this.flashSprite);
    this.flashLight = new THREE.PointLight(0xffc07a, 0, 14, 2);
    scene.add(this.flashLight);

    this.grenades = new GrenadeSystem(scene, terrain, circles, boxes, audio, this.hitBus, {
      onBurst: (p, n, c, count, speed) => this.particles.spawn(p, n, this.tmpColor.setHex(c), count, speed, 0.7),
      onScorch: (p, n, s) => this.decals.spawn(p, n, s),
    });
    this.grenades.registerTarget({ id: 'player', getPos: () => this.player.feet });
    this.grenades.onNoise = (pos, radius, kind) => {
      if (kind === 'explosion') {
        this.noiseBus.emit({ weaponId: 'explosion', position: { x: pos.x, y: pos.y, z: pos.z }, volume: 1, suppressed: false, hearRadius: radius, time: this.simTime });
      }
    };
    // Player damage -> camera trauma now; health in Phase 9 via onPlayerDamaged.
    this.hitBus.on((ev) => {
      if (ev.victimId === 'player' && ev.damage > 0) {
        this.player.addTrauma(clamp(ev.damage / 90, 0.15, 0.9));
        this.onPlayerDamaged?.(ev.damage, ev);
      } else if (ev.victimId && ev.damage > 0) {
        this.hitmarkTimer = 0.1;
      }
    });

    this.buildPickups();
    this.bindInput();
    this.prevYaw = player.yaw;
    this.prevPitch = player.pitch;
  }

  // ---- loadout persistence (5D) -------------------------------------------

  private static STORAGE_KEY = 'bv5_loadout_v1';

  private loadSavedLoadout(): { atts: Record<string, AttachmentSet>; preset: string | null } {
    try {
      const raw = localStorage.getItem(WeaponSystem.STORAGE_KEY);
      if (raw) {
        const parsed = JSON.parse(raw) as { atts?: Record<string, AttachmentSet>; preset?: string | null };
        return { atts: parsed.atts ?? {}, preset: parsed.preset ?? null };
      }
    } catch { /* storage unavailable: defaults */ }
    return { atts: {}, preset: null };
  }

  private saveLoadout(preset?: string | null): void {
    try {
      const atts: Record<string, AttachmentSet> = {};
      for (const inst of this.inventory) atts[inst.def.id] = { ...inst.atts };
      localStorage.setItem(WeaponSystem.STORAGE_KEY, JSON.stringify({ atts, preset: preset ?? null }));
    } catch { /* ignore */ }
  }

  private sanitiseAtts(def: WeaponDef, saved?: AttachmentSet): AttachmentSet {
    const out: AttachmentSet = { optic: null, muzzle: null, grip: null, mag: null };
    const slots: Array<keyof AttachmentSet> = ['optic', 'muzzle', 'grip', 'mag'];
    for (const slot of slots) {
      const id = saved?.[slot] ?? null;
      if (!id) continue;
      const att = this.attachmentsById.get(id);
      if (att && att.slot === slot && def.attachmentsAllowed.includes(id)) out[slot] = id;
    }
    return out;
  }

  private applyAttachmentNodes(inst: WeaponInstance): void {
    inst.nodes.attRed.visible = inst.atts.optic === 'red_dot';
    inst.nodes.attAcog.visible = inst.atts.optic === 'acog';
    inst.nodes.attSupp.visible = inst.atts.muzzle === 'suppressor';
    inst.nodes.attGrip.visible = inst.atts.grip === 'foregrip';
    inst.nodes.attMag.visible = inst.atts.mag === 'ext_mag';
    const before = inst.stats.magSize;
    inst.stats = computeStats(inst.def, inst.atts, this.attachmentsById);
    if (inst.stats.magSize !== before) {
      inst.mag = Math.min(inst.mag, inst.stats.magSize);
      if (inst.chambered > 1) inst.chambered = 1;
    }
  }

  /** Public attach API (loadout panel + F1 debug + loadout presets). */
  debugAttach(weaponId: string, slot: keyof AttachmentSet, attId: string | null): boolean {
    const inst = this.inventory.find((i) => i.def.id === weaponId);
    if (!inst) return false;
    if (attId !== null) {
      const att = this.attachmentsById.get(attId);
      if (!att || att.slot !== slot || !inst.def.attachmentsAllowed.includes(attId)) return false;
    }
    inst.atts[slot] = attId;
    this.applyAttachmentNodes(inst);
    this.saveLoadout();
    return true;
  }

  private get inst(): WeaponInstance {
    return this.inventory[this.current];
  }

  private totalAmmo(inst: WeaponInstance): number { return inst.mag + inst.chambered; }
  private capacityOf(inst: WeaponInstance): number {
    return inst.stats.magSize + (inst.def.magazine.chamberRound ? 1 : 0);
  }

  hudText(): string {
    const inst = this.inst;
    const modeLabel = inst.def.fire.modes.length > 1 ? ` · ${inst.mode.toUpperCase()}` : '';
    const ammo = this.infiniteAmmo ? `∞ / ${inst.reserve}` : `${this.totalAmmo(inst)} / ${inst.reserve}`;
    let suffix = '';
    if (this.state === 'reloading_tactical' || this.state === 'reloading_empty' || this.state === 'reloading_shell') suffix = ' · RECARGANDO';
    else if (this.state === 'chambering') suffix = inst.def.class === 'sniper' ? ' · CERROJO' : ' · BOMBEO';
    else if (this.state === 'switching_in' || this.state === 'switching_out') suffix = ' · CAMBIANDO';
    else if (this.state === 'inspecting') suffix = ' · INSPECCIÓN';
    else if (this.totalAmmo(inst) === 0 && inst.reserve === 0 && inst.def.class !== 'melee') suffix = ' · SIN MUNICIÓN';
    else if (this.totalAmmo(inst) <= Math.ceil(this.capacityOf(inst) * 0.25) && inst.def.class !== 'melee') suffix = ' · POCA MUNICIÓN';
    return `${inst.def.displayName}${modeLabel}  ${ammo}${suffix}\nG frag ${this.fragCount} · T humo ${this.smokeCount}${this.infiniteAmmo ? ' · ∞ debug' : ''}`;
  }

  currentLabel(): string { return this.inst?.def.displayName ?? ''; }
  /** Current first-person viewmodel group (cloned for the TP body, Phase D). */
  currentGroup(): THREE.Group | null { return this.inst?.group ?? null; }
  private vmSuppressed = false;
  /** Hide the first-person viewmodel (third-person camera, Phase D). */
  setViewmodelSuppressed(on: boolean): void { this.vmSuppressed = on; }
  currentDef(): WeaponDef | null { return this.inst?.def ?? null; }
  isScoped(): boolean {
    const inst = this.inst;
    return !!inst && inst.def.class === 'sniper' && this.adsAmount > 0.92;
  }

  /** Last world impact (Phase 4 hook kept): fed from the HitEvent bus. */
  lastImpact: { damage: number; surface: SurfaceName; dist: number; point: THREE.Vector3 } | null = null;

  // ---- input (5G keys; lean stays Q/E, tab = quick swap) -------------------

  private bindInput(): void {
    document.addEventListener('mousedown', (ev) => {
      if (!document.pointerLockElement) return;
      if (ev.button === 0) {
        this.fireHeld = true;
        if (this.inst?.def.class === 'melee') this.meleeDownAt = this.simTime;
      }
      if (ev.button === 2) this.adsHeld = true;
    });
    document.addEventListener('mouseup', (ev) => {
      if (ev.button === 0) {
        this.fireHeld = false;
        if (this.inst?.def.class === 'melee' && this.meleeDownAt >= 0) {
          const held = this.simTime - this.meleeDownAt;
          this.meleeDownAt = -9;
          if (this.state === 'idle') this.startMelee(held > 0.3);
        }
      }
      if (ev.button === 2) this.adsHeld = false;
    });
    document.addEventListener('contextmenu', (ev) => {
      if (document.pointerLockElement) ev.preventDefault();
    });
    document.addEventListener('wheel', (ev) => {
      if (!document.pointerLockElement) return;
      if (this.isScoped()) {
        // sniper second zoom level with the wheel (spec 5C)
        const levels = this.inst.def.ballistics.zoomLevels ?? [6];
        const dir = ev.deltaY > 0 ? 1 : -1;
        this.scopeZoomIdx = (this.scopeZoomIdx + dir + levels.length) % levels.length;
        return;
      }
      const dir = ev.deltaY > 0 ? 1 : -1;
      this.cycleWeapon(dir);
    }, { passive: true });
    window.addEventListener('keydown', (ev) => {
      if (ev.code === 'ShiftLeft' || ev.code === 'ShiftRight') this.shiftHeld = true;
      if (ev.code === 'F1') {
        ev.preventDefault();
        this.debugOpen = !this.debugOpen;
        const el = document.getElementById('debugPanel');
        if (el) el.style.display = this.debugOpen ? 'block' : 'none';
        this.panelTimer = 0;
        return;
      }
      if (ev.code === 'KeyU' && this.loadoutOpen) { this.toggleLoadout(); return; }
      if (!document.pointerLockElement) return;
      switch (ev.code) {
        case 'Digit1': this.slotPress('primary'); break;
        case 'Digit2': this.slotPress('secondary'); break;
        case 'Digit3': this.quickMelee(); break;
        case 'KeyR': this.startReload(); break;
        case 'KeyB': this.cycleFireMode(); break;
        case 'KeyF': this.toggleInspect(); break;
        case 'KeyV': this.quickMelee(); break;
        case 'KeyG': if (!ev.repeat) this.beginThrow('frag'); break;
        case 'KeyT': if (!ev.repeat) this.beginThrow('smoke'); break;
        case 'Tab': ev.preventDefault(); this.quickSwap(); break;
        case 'KeyU': this.toggleLoadout(); break;
      }
    });
    window.addEventListener('keyup', (ev) => {
      if (ev.code === 'ShiftLeft' || ev.code === 'ShiftRight') this.shiftHeld = false;
      if (ev.code === 'KeyG') this.releaseThrow('frag');
      if (ev.code === 'KeyT') this.releaseThrow('smoke');
    });
    window.addEventListener('blur', () => {
      this.fireHeld = false; this.adsHeld = false; this.shiftHeld = false;
    });
    document.addEventListener('pointerlockchange', () => {
      if (!document.pointerLockElement) {
        this.fireHeld = false; this.adsHeld = false; this.shiftHeld = false;
        this.throwKind = null;
        if (this.state === 'throwing') this.state = 'idle';
      }
    });
  }

  private cycleWeapon(dir: number): void {
    const n = this.inventory.length;
    if (n <= 1) return;
    this.switchTo((this.current + dir + n) % n);
  }

  private slotPress(slot: 'primary' | 'secondary'): void {
    const inSlot = this.inventory.map((inst, i) => inst.def.slot === slot ? i : -1).filter((i) => i >= 0);
    if (!inSlot.length) return;
    if (this.inst.def.slot === slot && inSlot.length > 1) {
      const pos = inSlot.indexOf(this.current);
      this.switchTo(inSlot[(pos + 1) % inSlot.length]);
    } else {
      const last = this.lastBySlot.get(slot);
      this.switchTo(last !== undefined && inSlot.includes(last) ? last : inSlot[0]);
    }
  }

  private quickMelee(): void {
    const idx = this.inventory.findIndex((i) => i.def.slot === 'melee');
    if (idx < 0) return;
    if (idx === this.current) {
      if (this.state === 'idle') this.startMelee(false);
    } else this.switchTo(idx);
  }

  private quickSwap(): void {
    if (this.prevIndex >= 0 && this.prevIndex !== this.current) this.switchTo(this.prevIndex);
  }

  private cycleFireMode(): void {
    const inst = this.inst;
    if (!inst || inst.def.fire.modes.length <= 1) return;
    const modes = inst.def.fire.modes.filter((m) => m === 'auto' || m === 'semi' || m === 'burst');
    if (modes.length <= 1) return;
    const at = modes.indexOf(inst.mode as 'auto' | 'semi' | 'burst');
    inst.mode = modes[(at + 1) % modes.length];
    inst.patternIdx = 0;
    inst.bloom = 0;
    this.burstLeft = 0;
    this.audio.click();
  }

  private toggleInspect(): void {
    if (this.state === 'inspecting') { this.state = 'idle'; return; }
    if (this.state !== 'idle') return;
    this.state = 'inspecting';
    this.inspectT = 0;
    this.stateEnd = this.simTime + this.inst.def.animations.inspectDuration;
    this.audio.click(0.1);
  }

  // ---- switching / reloading ------------------------------------------------

  private switchTo(i: number): void {
    if (i === this.current || i < 0 || i >= this.inventory.length) return;
    const cur = this.inst;
    if (this.state === 'switching_out' || this.state === 'switching_in') return;
    if (this.state === 'throwing') this.throwKind = null;
    // reloads are cancelable per JSON (shell reload keeps loaded shells)
    if (this.state === 'reloading_tactical' || this.state === 'reloading_empty'
      || this.state === 'reloading_shell' || this.state === 'inspecting' || this.state === 'melee') {
      this.state = 'idle';
    }
    this.prevIndex = this.current;
    this.lastBySlot.set(cur.def.slot, this.current);
    this.switchTarget = i;
    this.state = 'switching_out';
    this.stateEnd = this.simTime + cur.def.handling.unequipTime;
    this.fireHeld = false;
    this.adsHeld = false;
    this.adsAmount = 0;
    this.kick = 0;
    this.burstLeft = 0;
    this.audio.click();
  }

  private swapNow(): void {
    this.inventory[this.current].group.visible = false;
    this.current = this.switchTarget;
    const inst = this.inst;
    inst.group.visible = true;
    this.lastBySlot.set(inst.def.slot, this.current);
    this.state = 'switching_in';
    this.stateEnd = this.simTime + inst.def.handling.equipTime;
    inst.nextShotAt = Math.max(inst.nextShotAt, this.simTime);
    this.audio.click(0.05);
  }

  private startReload(): void {
    const inst = this.inst;
    if (!inst || inst.def.class === 'melee' || inst.def.class === 'throwable') return;
    if (this.state === 'reloading_tactical' || this.state === 'reloading_empty' || this.state === 'reloading_shell') return;
    if (this.state !== 'idle' && this.state !== 'chambering') return;
    if (inst.def.class === 'shotgun') {
      if (inst.reserve <= 0 || inst.mag >= inst.stats.magSize) return;
      this.state = 'reloading_shell';
      this.shellNextAt = this.simTime + inst.stats.perShell;
      this.audio.click(0.05);
      return;
    }
    if (this.infiniteAmmo) {
      this.refillFromReserve(inst, true);
      this.state = 'idle';
      this.audio.click();
      return;
    }
    if (inst.reserve <= 0 || this.totalAmmo(inst) >= this.capacityOf(inst)) return;
    const empty = this.totalAmmo(inst) === 0;
    this.state = empty ? 'reloading_empty' : 'reloading_tactical';
    const dur = empty ? inst.stats.reloadEmpty : inst.stats.reloadTac;
    this.stateEnd = this.simTime + dur;
    this.audio.click(0.08);
    this.audio.click(dur * 0.55);
    this.audio.click(dur * 0.85);
  }

  private shellNextAt = 0;

  private finishReload(): void {
    const inst = this.inst;
    this.refillFromReserve(inst, false);
    this.state = 'idle';
    this.audio.click();
  }

  private refillFromReserve(inst: WeaponInstance, infinite: boolean): void {
    const cap = this.capacityOf(inst);
    let total = this.totalAmmo(inst);
    let need = cap - total;
    if (need <= 0) return;
    if (!infinite) {
      const take = Math.min(need, inst.reserve);
      inst.reserve -= take;
      total += take;
    } else {
      total = cap;
    }
    inst.chambered = inst.def.magazine.chamberRound && total > 0 ? 1 : 0;
    inst.mag = total - inst.chambered;
  }

  private consumeOne(inst: WeaponInstance): void {
    if (this.infiniteAmmo) return;
    if (inst.chambered > 0) inst.chambered--;
    else if (inst.mag > 0) inst.mag--;
  }

  private autoChamber(inst: WeaponInstance): void {
    if (inst.def.magazine.chamberRound && inst.chambered === 0 && inst.mag > 0) {
      inst.mag--;
      inst.chambered = 1;
    }
  }

  // ---- raycasting against terrain + colliders (Phase 4, kept) -------------

  private terrainSurface(x: number, z: number, y: number): SurfaceName {
    if (y < WORLD.waterLevel + 0.3) {
      if (this.terrain.lakeDistance(x, z) < WORLD.lake.radius + 3 || this.terrain.streamDistance(x, z) < 6) {
        return 'water';
      }
    }
    if (this.terrain.slopeAt(x, z) > 0.55) return 'rock';
    if (this.terrain.pathDistance(x, z) < 2.6) return 'dirt';
    if (this.terrain.moisture(x, z) > 0.62) return 'mud';
    return 'leaves';
  }

  private rayTerrain(o: THREE.Vector3, d: THREE.Vector3, maxDist: number): RayHit | null {
    let prevD = 0;
    const firstDiff = o.y - this.terrain.height(o.x, o.z);
    if (firstDiff <= 0) {
      return { dist: 0, point: o.clone(), normal: new THREE.Vector3(0, 1, 0), surface: 'leaves' };
    }
    let dist = 0.4;
    while (dist < maxDist) {
      const x = o.x + d.x * dist;
      const y = o.y + d.y * dist;
      const z = o.z + d.z * dist;
      const diff = y - this.terrain.height(x, z);
      if (diff <= 0) {
        let lo = prevD;
        let hi = dist;
        for (let i = 0; i < 12; i++) {
          const mid = (lo + hi) / 2;
          const my = o.y + d.y * mid;
          const mh = this.terrain.height(o.x + d.x * mid, o.z + d.z * mid);
          if (my > mh) lo = mid;
          else hi = mid;
        }
        const hd = (lo + hi) / 2;
        const hx = o.x + d.x * hd;
        const hy = o.y + d.y * hd;
        const hz = o.z + d.z * hd;
        const e = 0.4;
        const dhdx = (this.terrain.height(hx + e, hz) - this.terrain.height(hx - e, hz)) / (2 * e);
        const dhdz = (this.terrain.height(hx, hz + e) - this.terrain.height(hx, hz - e)) / (2 * e);
        const n = new THREE.Vector3(-dhdx, 1, -dhdz).normalize();
        return { dist: hd, point: new THREE.Vector3(hx, hy, hz), normal: n, surface: this.terrainSurface(hx, hz, hy) };
      }
      prevD = dist;
      dist += Math.min(3.5, Math.max(0.5, dist * 0.03));
    }
    return null;
  }

  private raycastAll(o: THREE.Vector3, d: THREE.Vector3, maxDist: number): RayHit[] {
    const hits: RayHit[] = [];
    const th = this.rayTerrain(o, d, maxDist);
    if (th) hits.push(th);

    // water surface plane (lake / stream)
    if (d.y < -1e-4) {
      const tw = (WORLD.waterLevel - o.y) / d.y;
      if (tw > 0.5 && tw < maxDist) {
        const p = o.clone().addScaledVector(d, tw);
        if (this.terrain.lakeDistance(p.x, p.z) < WORLD.lake.radius + 4 || this.terrain.streamDistance(p.x, p.z) < 6) {
          hits.push({ dist: tw, point: p, normal: new THREE.Vector3(0, 1, 0), surface: 'water' });
        }
      }
    }

    // circle colliders as vertical cylinders (approx. height band)
    for (const c of this.circles) {
      const ox = o.x - c.x;
      const oz = o.z - c.z;
      const bq = ox * d.x + oz * d.z;
      const cq = ox * ox + oz * oz - c.r * c.r;
      const disc = bq * bq - cq;
      if (disc < 0) continue;
      const t = -bq - Math.sqrt(disc);
      if (t < 0.5 || t > maxDist) continue;
      const y = o.y + d.y * t;
      const gy = this.terrain.height(c.x, c.z);
      if (y < gy - 0.4 || y > gy + 3.2) continue;
      const p = o.clone().addScaledVector(d, t);
      const n = new THREE.Vector3(p.x - c.x, 0, p.z - c.z).normalize();
      hits.push({ dist: t, point: p, normal: n, surface: 'wood' });
    }

    // box colliders as AABBs with an approximate height band
    for (const b of this.boxes) {
      const gyc = this.terrain.height((b.minX + b.maxX) / 2, (b.minZ + b.maxZ) / 2);
      const yMin = gyc - 0.3;
      const yMax = gyc + 5.2;
      let tmin = 0;
      let tmax = maxDist;
      let axis = -1;
      let sign = 0;
      let ok = true;
      const axes: Array<[number, number, number, number]> = [
        [o.x, d.x, b.minX, b.maxX],
        [o.y, d.y, yMin, yMax],
        [o.z, d.z, b.minZ, b.maxZ],
      ];
      for (let a = 0; a < 3; a++) {
        const [oo, dd, mn, mx] = axes[a];
        if (Math.abs(dd) < 1e-8) {
          if (oo < mn || oo > mx) { ok = false; break; }
        } else {
          let t1 = (mn - oo) / dd;
          let t2 = (mx - oo) / dd;
          let sgn = -1;
          if (t1 > t2) { const tmp = t1; t1 = t2; t2 = tmp; sgn = 1; }
          if (t1 > tmin) { tmin = t1; axis = a; sign = sgn; }
          tmax = Math.min(tmax, t2);
          if (tmin > tmax) { ok = false; break; }
        }
      }
      if (!ok || tmin < 0.5 || tmin > maxDist || axis < 0) continue;
      const p = o.clone().addScaledVector(d, tmin);
      const n = new THREE.Vector3();
      if (axis === 0) n.x = sign;
      else if (axis === 1) n.y = sign;
      else n.z = sign;
      hits.push({ dist: tmin, point: p, normal: n, surface: 'wood' });
    }

    hits.sort((a, b2) => a.dist - b2.dist);
    return hits;
  }

  private spawnImpact(hit: RayHit): void {
    const color = SURFACE_COLORS[hit.surface];
    if (hit.surface === 'water') this.particles.spawn(hit.point, hit.normal, color, 16, 2.6, 1.1);
    else if (hit.surface === 'wood') this.particles.spawn(hit.point, hit.normal, color, 8, 3.2, 0.25);
    else if (hit.surface === 'rock') this.particles.spawn(hit.point, hit.normal, color, 10, 3.6, 0.4);
    else this.particles.spawn(hit.point, hit.normal, color, 12, 2.2, 0.5);
    if (hit.surface !== 'water' && hit.surface !== 'leaves') {
      this.decals.spawn(hit.point, hit.normal, 0.13 + Math.random() * 0.08);
    }
    this.audio.impact(hit.surface, hit.dist);
  }

  private emitHit(
    inst: WeaponInstance, damage: number, dist: number,
    point: THREE.Vector3, normal: THREE.Vector3, dir: THREE.Vector3,
    surface: string, zone: HitZone | null, victimId: string | null, penetrated: boolean,
  ): void {
    this.hitBus.emit({
      attackerId: 'player', weaponId: inst.def.id, victimId, hitZone: zone,
      damage, distance: dist,
      point: { x: point.x, y: point.y, z: point.z },
      normal: { x: normal.x, y: normal.y, z: normal.z },
      direction: { x: dir.x, y: dir.y, z: dir.z },
      surfaceMaterial: surface,
      isHeadshot: zone === 'head',
      penetrated, time: this.simTime,
    });
    if (!victimId) {
      this.lastImpact = {
        damage, surface: surface as SurfaceName, dist, point: point.clone(),
      };
    }
  }

  // ---- firing (5B) ------------------------------------------------------------

  private baseSpreadDeg(inst: WeaponInstance): number {
    const pellets = inst.def.ballistics.pellets > 1;
    if (pellets) {
      const hip = inst.def.ballistics.pelletSpreadHip ?? inst.def.spread.hipBase;
      const ads = inst.def.ballistics.pelletSpreadAds ?? inst.def.spread.adsBase;
      return hip + (ads - hip) * this.adsAmount;
    }
    const deg = computeSpreadDeg(inst.def, {
      adsAmount: this.adsAmount,
      speed: this.player.speedNow,
      sprinting: this.player.sprinting,
      grounded: this.player.grounded,
      crouch: this.player.crouch,
      prone: this.player.prone,
      bloom: inst.bloom,
    });
    const adsMult = 1 - (1 - inst.stats.spreadAdsMult) * this.adsAmount;
    return deg * adsMult;
  }

  private shoot(): void {
    const inst = this.inst;
    const def = inst.def;
    const stats = inst.stats;
    if (this.totalAmmo(inst) <= 0 && !this.infiniteAmmo) return;
    this.consumeOne(inst);
    // exact-cadence accumulator: schedule from the planned shot time
    inst.nextShotAt += stats.interval;
    if (inst.nextShotAt < this.simTime - stats.interval * 4) inst.nextShotAt = this.simTime;
    const patternIdx = inst.patternIdx;
    inst.patternIdx++;
    inst.bloom = Math.min(def.spread.maxBloom, inst.bloom + def.spread.perShotBloom);
    inst.lastShotAt = this.simTime;
    this.lastShotAt = this.simTime;

    this.camera.updateMatrixWorld(true);
    this.camera.getWorldPosition(this.orgV);
    this.camera.getWorldDirection(this.dirV);
    this.rightV.setFromMatrixColumn(this.camera.matrixWorld, 0);
    this.upV.setFromMatrixColumn(this.camera.matrixWorld, 1);

    const spreadDeg = this.baseSpreadDeg(inst);
    const spreadRad = spreadDeg * DEG;
    const muzzlePos = inst.muzzle.getWorldPosition(this.tmpV);
    const suppressed = stats.suppressed;

    // audio + AI noise event (sound layers in 5F via audio.shotEx)
    this.audio.shotEx(def.audio.kind, def.audio.pitch, suppressed, stats.volumeMult * def.audio.volume, this.adsAmount);
    this.noiseBus.emit({
      weaponId: def.id,
      position: { x: this.orgV.x, y: this.orgV.y, z: this.orgV.z },
      volume: stats.volumeMult, suppressed,
      hearRadius: (suppressed ? 55 : 300) * stats.hearRadiusMult,
      time: this.simTime,
    });

    if (def.ballistics.type === 'projectile') {
      this.fireProjectile(inst);
    } else {
      const pellets = Math.max(1, def.ballistics.pellets);
      const tracerEvery = Math.max(1, def.ballistics.tracerEvery || 1);
      for (let p = 0; p < pellets; p++) {
        const ang = Math.random() * Math.PI * 2;
        const r = spreadRad * Math.sqrt(Math.random());
        this.tmpDir.copy(this.dirV)
          .addScaledVector(this.rightV, Math.cos(ang) * r)
          .addScaledVector(this.upV, Math.sin(ang) * r)
          .normalize();
        const hits = this.raycastAll(this.orgV, this.tmpDir, stats.range);
        const victim = this.victimRaycast?.(this.orgV, this.tmpDir, stats.range) ?? null;
        let endPoint: THREE.Vector3 = this.tmpEnd.copy(this.orgV).addScaledVector(this.tmpDir, stats.range);
        let penMult = 1;
        let penetrated = false;
        let finalHit: RayHit | null = null;
        let victimDist = victim ? victim.dist : Infinity;
        for (const h of hits) {
          if (h.dist >= victimDist) break;
          if (h.surface === 'wood') {
            const pen = penetrationCheck(def, 'wood', 0.12);
            this.spawnImpact(h);
            if (pen.blocked) { finalHit = h; break; }
            penMult *= pen.multiplier;
            penetrated = true;
            continue;
          }
          this.spawnImpact(h);
          finalHit = h;
          break;
        }
        if (victim && (finalHit === null || victim.dist < finalHit.dist) &&
          (hits.length === 0 || victim.dist <= (finalHit?.dist ?? Infinity) || penetrated)) {
          const zoneDmg = damageAt(def.damage.profile, victim.dist) * zoneMultiplier(def, victim.zone) * penMult;
          this.emitHit(inst, zoneDmg, victim.dist, victim.point, victim.normal, this.tmpDir, penetrated ? 'wood' : 'flesh', victim.zone, victim.victimId, penetrated);
          this.particles.spawn(victim.point, victim.normal, this.tmpColor.setHex(0x8a1f1a), 8, 2.2, 0.2);
          endPoint = victim.point;
        } else if (finalHit) {
          const dmg = damageAt(def.damage.profile, finalHit.dist) * penMult;
          this.emitHit(inst, dmg, finalHit.dist, finalHit.point, finalHit.normal, this.tmpDir, finalHit.surface, null, null, penetrated);
          endPoint = finalHit.point;
        }
        if (p === 0 || p % tracerEvery === 0) {
          this.tracers.spawn(muzzlePos, endPoint, def.effects.tracerColor);
        }
      }
    }

    // casing (bolt guns eject during the cycle instead)
    if (def.class !== 'sniper') {
      inst.eject.getWorldPosition(this.tmpV2);
      const back = this.tmpEnd.copy(this.dirV).multiplyScalar(-1);
      this.shells.spawn(this.tmpV2, this.rightV, this.upV, back);
    }

    // muzzle flash (suppressed = much smaller)
    this.flashSprite.position.copy(muzzlePos);
    const fs = (0.34 + Math.random() * 0.22) * Math.max(0.25, stats.flashMult);
    this.flashSprite.scale.set(fs, fs, 1);
    (this.flashSprite.material as THREE.SpriteMaterial).rotation = Math.random() * Math.PI;
    this.flashSprite.visible = true;
    this.flashTimer = 0.05;
    this.flashLight.position.copy(muzzlePos);
    this.flashLight.intensity = 90 * Math.max(0.15, stats.flashMult);

    // recoil: pattern -> camera layer (cameraRatio share, recovered later)
    // + separate visual layer (kickPitchV/kickYawV on the viewmodel)
    const step = recoilStep(def, patternIdx, Math.random, {
      adsAmount: this.adsAmount, crouch: this.player.crouch, prone: this.player.prone,
    });
    const pitchRad = step.pitchDeg * DEG * stats.recoilMult;
    const yawRad = step.yawDeg * DEG * stats.recoilMult;
    const camShare = def.recoil.cameraRatio;
    const camPitch = pitchRad * camShare;
    const camYaw = yawRad * camShare;
    this.player.pitch = clamp(this.player.pitch + camPitch, -1.45, 1.45);
    this.unrecPitch += camPitch;
    this.player.yaw += camYaw;
    this.unrecYaw += camYaw;
    this.kickPitchV += pitchRad * (1 - camShare) + pitchRad * 0.35;
    this.kickYawV += yawRad * (1 - camShare);
    this.kick = 1;

    // post-shot cycling
    if (def.class === 'sniper') {
      this.state = 'chambering';
      this.stateEnd = this.simTime + def.reload.chamberTime;
    } else if (def.class === 'shotgun') {
      this.state = 'chambering';
      this.stateEnd = this.simTime + def.reload.chamberTime;
    } else {
      this.autoChamber(inst);
      if (this.totalAmmo(inst) === 0 && inst.reserve > 0) this.startReload();
    }
  }

  private fireProjectile(inst: WeaponInstance): void {
    const def = inst.def;
    const p = this.projectiles.find((x) => !x.active);
    if (!p) return;
    p.active = true;
    p.def = def;
    p.life = 0;
    p.attackerId = 'player';
    p.mesh.visible = true;
    (p.mesh.material as THREE.MeshBasicMaterial).color.setHex(def.effects.tracerColor);
    p.mesh.position.copy(this.orgV).addScaledVector(this.dirV, 0.6);
    p.vel.copy(this.dirV).multiplyScalar(def.ballistics.muzzleVelocity);
    p.mesh.lookAt(this.tmpEnd.copy(p.mesh.position).add(this.dirV));
  }

  private updateProjectiles(dt: number): void {
    for (const p of this.projectiles) {
      if (!p.active) continue;
      p.life += dt;
      const def = p.def;
      const g = def.ballistics.gravity || 9.81;
      const steps = Math.max(1, Math.ceil((p.vel.length() * dt) / 1.0));
      const sdt = dt / steps;
      let done = false;
      for (let s = 0; s < steps && !done; s++) {
        p.vel.y -= g * sdt;
        const segLen = p.vel.length() * sdt;
        this.tmpDir.copy(p.vel).normalize();
        const hits = this.raycastAll(p.mesh.position, this.tmpDir, segLen + 0.05);
        const victim = this.victimRaycast?.(p.mesh.position, this.tmpDir, segLen + 0.05) ?? null;
        const worldHit = hits.length ? hits[0] : null;
        if (victim && (!worldHit || victim.dist <= worldHit.dist)) {
          const dmg = damageAt(def.damage.profile, victim.dist) * zoneMultiplier(def, victim.zone);
          this.emitHit(this.inst, dmg, victim.dist, victim.point, victim.normal, this.tmpDir, 'flesh', victim.zone, victim.victimId, false);
          this.particles.spawn(victim.point, victim.normal, this.tmpColor.setHex(0x8a1f1a), 10, 2.4, 0.2);
          done = true;
        } else if (worldHit) {
          this.spawnImpact(worldHit);
          const dmg = damageAt(def.damage.profile, worldHit.dist);
          this.emitHit(this.inst, dmg, worldHit.dist, worldHit.point, worldHit.normal, this.tmpDir, worldHit.surface, null, null, false);
          done = true;
        } else {
          p.mesh.position.addScaledVector(p.vel, sdt);
        }
      }
      p.mesh.lookAt(this.tmpEnd.copy(p.mesh.position).add(p.vel));
      if (done || p.life > 2.2) {
        p.active = false;
        p.mesh.visible = false;
      }
    }
  }

  private endChamber(): void {
    const inst = this.inst;
    const def = inst.def;
    // eject the spent case as the bolt/pump cycles
    inst.eject.getWorldPosition(this.tmpV2);
    this.camera.getWorldDirection(this.dirV);
    this.rightV.setFromMatrixColumn(this.camera.matrixWorld, 0);
    this.upV.setFromMatrixColumn(this.camera.matrixWorld, 1);
    const back = this.tmpEnd.copy(this.dirV).multiplyScalar(-1);
    this.shells.spawn(this.tmpV2, this.rightV, this.upV, back);
    this.audio.click();
    if (def.class === 'sniper') {
      if (inst.mag > 0) {
        inst.mag--;
        inst.chambered = 1;
        this.state = 'idle';
      } else {
        inst.chambered = 0;
        this.state = 'idle';
        if (inst.reserve > 0) this.startReload();
      }
    } else if (def.class === 'shotgun') {
      this.state = 'idle';
      if (inst.mag === 0 && inst.reserve > 0) this.startReload();
    } else {
      this.state = 'idle';
    }
  }

  // ---- melee (knife) ---------------------------------------------------------

  private startMelee(heavy: boolean): void {
    const inst = this.inst;
    const m = inst.def.melee;
    if (!m || this.state !== 'idle') return;
    this.meleeHeavy = heavy;
    this.state = 'melee';
    const dur = heavy ? m.heavyTime : m.swingTime;
    this.stateEnd = this.simTime + dur;
    this.meleeHitAt = this.simTime + dur * 0.45;
    this.meleeHitDone = false;
    this.audio.meleeSwing(heavy);
    if (heavy) {
      this.camera.getWorldDirection(this.dirV);
      this.player.vel.x += this.dirV.x * m.lungeSpeed * 0.6;
      this.player.vel.z += this.dirV.z * m.lungeSpeed * 0.6;
    }
  }

  private doMeleeHit(): void {
    const inst = this.inst;
    const m = inst.def.melee;
    if (!m) return;
    this.meleeHitDone = true;
    this.camera.updateMatrixWorld(true);
    this.camera.getWorldPosition(this.orgV);
    this.camera.getWorldDirection(this.dirV);
    this.rightV.setFromMatrixColumn(this.camera.matrixWorld, 0);
    let bestDist = m.range;
    let bestVictim: VictimHit | null = null;
    let bestWorld: RayHit | null = null;
    let bestDir = this.dirV;
    const offsets = [0, -0.32, 0.32];
    for (const off of offsets) {
      this.tmpDir.copy(this.dirV).addScaledVector(this.rightV, off).normalize();
      const victim = this.victimRaycast?.(this.orgV, this.tmpDir, m.range) ?? null;
      if (victim && victim.dist < bestDist) { bestDist = victim.dist; bestVictim = victim; bestDir = this.tmpDir; }
      const hits = this.raycastAll(this.orgV, this.tmpDir, m.range);
      if (hits.length && hits[0].dist < bestDist) { bestDist = hits[0].dist; bestWorld = hits[0]; bestDir = this.tmpDir; }
    }
    if (bestVictim && (!bestWorld || bestVictim.dist <= bestWorld.dist)) {
      const dmg = bestVictim.backstab ? 9999 : (this.meleeHeavy ? m.heavyDamage : m.damage);
      this.emitHit(inst, dmg, bestVictim.dist, bestVictim.point, bestVictim.normal, bestDir, 'flesh', bestVictim.zone, bestVictim.victimId, false);
      this.particles.spawn(bestVictim.point, bestVictim.normal, this.tmpColor.setHex(0x8a1f1a), 10, 2.0, 0.2);
      this.audio.meleeHit(true);
      if (this.meleeHeavy) {
        this.player.vel.x += bestDir.x * m.lungeSpeed * 0.5;
        this.player.vel.z += bestDir.z * m.lungeSpeed * 0.5;
      }
    } else if (bestWorld) {
      this.spawnImpact(bestWorld);
      this.emitHit(inst, 0, bestWorld.dist, bestWorld.point, bestWorld.normal, bestDir, bestWorld.surface, null, null, false);
      this.audio.meleeHit(false, bestWorld.surface);
    } else {
      this.audio.meleeHit(false);
    }
  }

  // ---- grenade throwing (hold to cook) ----------------------------------------

  private beginThrow(kind: 'frag' | 'smoke'): void {
    if (this.state !== 'idle') return;
    const count = kind === 'frag' ? this.fragCount : this.smokeCount;
    if (count <= 0) { this.audio.click(); return; }
    this.throwKind = kind;
    this.throwStartedAt = this.simTime;
    this.state = 'throwing';
    this.adsHeld = false;
  }

  private releaseThrow(kind: 'frag' | 'smoke'): void {
    if (this.throwKind !== kind || this.state !== 'throwing') return;
    const def = kind === 'frag' ? this.fragDef : this.smokeDef;
    this.throwKind = null;
    this.state = 'idle';
    if (!def?.throwable) return;
    if (kind === 'frag') this.fragCount--; else this.smokeCount--;
    const hold = Math.max(0, this.simTime - this.throwStartedAt);
    const th = def.throwable;
    const t = clamp(0.25 + hold * 0.5, 0, 1);
    const speed = th.throwSpeedMin + (th.throwSpeedMax - th.throwSpeedMin) * t;
    this.camera.updateMatrixWorld(true);
    this.camera.getWorldPosition(this.tmpV);
    this.camera.getWorldDirection(this.dirV);
    this.tmpDir.copy(this.dirV);
    this.tmpDir.y += 0.28; // lob arc
    this.tmpDir.normalize();
    const origin = this.tmpV.clone().addScaledVector(this.tmpDir, 0.5);
    origin.y -= 0.12;
    const vel = this.tmpDir.clone().multiplyScalar(speed);
    const fuse = kind === 'frag' ? Math.max(0.15, th.fuseTime - hold) : th.fuseTime;
    this.grenades.throwGrenade(def, origin, vel, fuse);
    this.audio.click();
  }

  // ---- fixed-step simulation ---------------------------------------------------

  private stepSim(dt: number): void {
    this.simTime += dt;
    const inst = this.inst;
    if (!inst) return;
    const def = inst.def;

    // state timers
    switch (this.state) {
      case 'reloading_tactical':
      case 'reloading_empty':
        if (this.simTime >= this.stateEnd) this.finishReload();
        break;
      case 'reloading_shell': {
        if (this.simTime >= this.shellNextAt) {
          if (inst.reserve > 0 && inst.mag < inst.stats.magSize) {
            if (!this.infiniteAmmo) { inst.reserve--; }
            inst.mag++;
            this.audio.click();
            this.shellNextAt = this.simTime + inst.stats.perShell;
          }
          if (inst.mag >= inst.stats.magSize || (inst.reserve <= 0 && !this.infiniteAmmo)) {
            this.state = 'idle';
          }
        }
        break;
      }
      case 'chambering':
        if (this.simTime >= this.stateEnd) this.endChamber();
        break;
      case 'switching_out':
        if (this.simTime >= this.stateEnd) this.swapNow();
        break;
      case 'switching_in':
      case 'inspecting':
        if (this.simTime >= this.stateEnd) this.state = 'idle';
        break;
      case 'melee':
        if (!this.meleeHitDone && this.simTime >= this.meleeHitAt) this.doMeleeHit();
        if (this.simTime >= this.stateEnd) this.state = 'idle';
        break;
      case 'throwing': {
        // frag cook-off: holding past the fuse detonates in hand
        if (this.throwKind === 'frag' && this.fragDef?.throwable) {
          const hold = this.simTime - this.throwStartedAt;
          if (hold >= this.fragDef.throwable.fuseTime) {
            this.camera.getWorldPosition(this.tmpV);
            this.camera.getWorldDirection(this.dirV);
            const origin = this.tmpV.clone().addScaledVector(this.dirV, 0.5);
            origin.y -= 0.1;
            if (this.fragCount > 0) {
              this.fragCount--;
              this.grenades.throwGrenade(this.fragDef, origin, this.dirV.clone().multiplyScalar(2), 0.05);
            }
            this.throwKind = null;
            this.state = 'idle';
          }
        }
        break;
      }
      default: break;
    }

    // shotgun shell reload interrupted by firing (spec 5B)
    if (this.state === 'reloading_shell' && this.fireHeld && !this.prevFireHeld && inst.mag > 0) {
      this.state = 'idle';
    }

    // firing
    const locked = !!document.pointerLockElement;
    const busy = this.state !== 'idle';
    const sprintBlocked = this.player.sprinting || this.simTime < this.sprintReadyAt;
    const trigger = this.fireHeld && locked && !busy && !sprintBlocked && def.class !== 'melee' && def.class !== 'throwable';
    if (trigger && this.simTime >= inst.nextShotAt) {
      if (this.totalAmmo(inst) > 0 || this.infiniteAmmo) {
        if (inst.mode === 'auto') {
          let guard = 0;
          while (this.fireHeld && this.simTime >= inst.nextShotAt && guard++ < 5 && this.state === 'idle') {
            this.shoot();
            if (this.state !== 'idle') break;
          }
        } else if (inst.mode === 'semi' || inst.mode === 'pump' || inst.mode === 'bolt') {
          if (!this.prevFireHeld) this.shoot();
        } else if (inst.mode === 'burst') {
          if (!this.prevFireHeld) this.burstLeft = Math.max(1, def.fire.burstCount || 3);
        }
      } else if (!this.prevFireHeld) {
        this.audio.click();
        if (inst.reserve > 0) this.startReload();
      }
    }
    if (trigger && inst.mode === 'burst' && this.burstLeft > 0 && this.simTime >= inst.nextShotAt && this.state === 'idle') {
      if (this.totalAmmo(inst) > 0 || this.infiniteAmmo) {
        this.shoot();
        this.burstLeft--;
      }
    }
    this.prevFireHeld = this.fireHeld;
  }

  // ---- ammo pickups --------------------------------------------------------------

  private buildPickups(): void {
    const spots: Array<[number, number]> = [
      [ZONES.southLogging.x + 6, ZONES.southLogging.z + 4],
      [ZONES.centerCabin.x + 5, ZONES.centerCabin.z + 6],
      [ZONES.bridge.x + 4, ZONES.bridge.z - 5],
      [ZONES.northCamp.x - 6, ZONES.northCamp.z + 5],
      [ZONES.bunker.x + 5, ZONES.bunker.z + 3],
      [ZONES.heliWreck.x - 5, ZONES.heliWreck.z - 4],
    ];
    const crateMat = new THREE.MeshStandardMaterial({ color: 0x44513a, roughness: 0.8, metalness: 0.1 });
    const lidMat = new THREE.MeshStandardMaterial({ color: 0x2e3826, roughness: 0.85, metalness: 0.1 });
    for (const [x, z] of spots) {
      const y = this.terrain.height(x, z);
      const g = new THREE.Group();
      const body = new THREE.Mesh(new THREE.BoxGeometry(0.62, 0.4, 0.45), crateMat);
      body.position.y = 0.2;
      body.castShadow = true;
      const lid = new THREE.Mesh(new THREE.BoxGeometry(0.66, 0.08, 0.49), lidMat);
      lid.position.y = 0.44;
      g.add(body, lid);
      g.position.set(x, y, z);
      g.rotation.y = (x * 0.7 + z) % Math.PI;
      this.scene.add(g);
      this.circles.push({ x, z, r: 0.42 });
      this.pickups.push({ mesh: g, x, z, respawnAt: 0 });
    }
  }

  private updatePickups(): void {
    this.pickupTimer -= 1 / 60;
    if (this.pickupTimer > 0) return;
    this.pickupTimer = 0.25;
    const px = this.player.feet.x;
    const pz = this.player.feet.z;
    for (const pk of this.pickups) {
      if (!pk.mesh.visible && this.simTime >= pk.respawnAt) pk.mesh.visible = true;
      if (!pk.mesh.visible) continue;
      if (Math.hypot(px - pk.x, pz - pk.z) < 1.5) {
        pk.mesh.visible = false;
        pk.respawnAt = this.simTime + 20;
        const cur = this.inst;
        if (cur) cur.reserve = cur.def.magazine.reserve;
        for (const inst of this.inventory) {
          if (inst !== cur) inst.reserve = Math.min(inst.def.magazine.reserve, inst.reserve + Math.ceil(inst.def.magazine.size * 0.5));
        }
        if (this.fragDef?.throwable) this.fragCount = Math.min(this.fragDef.throwable.inventory, this.fragCount + 1);
        if (this.smokeDef?.throwable) this.smokeCount = Math.min(this.smokeDef.throwable.inventory, this.smokeCount + 1);
        this.audio.click();
        this.audio.click(0.12);
        const msg = document.getElementById('msg');
        if (msg) {
          msg.textContent = 'Munición + granadas repuestas';
          msg.style.opacity = '1';
          window.setTimeout(() => { msg.style.opacity = '0'; }, 2000);
        }
      }
    }
  }

  // ---- per-frame update -------------------------------------------------------------

  update(dt: number, t: number): void {
    this.acc += Math.min(dt, 0.1);
    while (this.acc >= STEP) {
      this.stepSim(STEP);
      this.acc -= STEP;
    }
    const inst = this.inst;
    if (!inst) return;
    const def = inst.def;
    const stats = inst.stats;
    const locked = !!document.pointerLockElement;

    if (this.player.sprinting) this.sprintReadyAt = this.simTime + def.handling.sprintToFireTime;
    if (this.player.sprinting && this.state === 'inspecting') this.state = 'idle';

    // ADS amount
    const adsBlocked = !locked || this.state === 'reloading_tactical' || this.state === 'reloading_empty'
      || this.state === 'reloading_shell' || this.state === 'switching_out' || this.state === 'switching_in'
      || this.state === 'melee' || this.state === 'throwing' || def.class === 'melee' || this.player.sprinting;
    const adsTarget = this.adsHeld && !adsBlocked ? 1 : 0;
    const adsStep = dt / Math.max(0.01, stats.adsTime);
    this.adsAmount = adsTarget > this.adsAmount
      ? Math.min(adsTarget, this.adsAmount + adsStep)
      : Math.max(adsTarget, this.adsAmount - adsStep);

    // effective FOV / sensitivity / move speed (sniper zoom levels)
    let effFov = stats.fovMult;
    if (def.class === 'sniper') {
      const levels = def.ballistics.zoomLevels ?? [6];
      const zoom = levels[this.scopeZoomIdx] ?? 6;
      effFov = 1 / zoom;
      if (this.breathHeld) effFov *= 0.94;
    }
    this.player.adsFovMult = 1 - this.adsAmount * (1 - effFov);
    this.player.sensMult = 1 - this.adsAmount * (1 - stats.sensMult);
    this.player.moveSpeedMult = stats.moveSpeedMult
      * (1 - this.adsAmount * (1 - def.ads.moveSpeedMultiplier));

    // sniper breath: hold Shift to steady (4.5 s), then gasp/recover
    const scoped = def.class === 'sniper' && this.adsAmount > 0.92;
    const holdTime = def.ballistics.breathHoldTime ?? 4.5;
    const recoverTime = def.ballistics.breathRecoverTime ?? 4.0;
    if (scoped && this.shiftHeld && this.simTime >= this.breathRecoverUntil && this.player.speedNow < 2.2) {
      this.breathHeld = true;
      this.breathRemaining -= dt;
      if (this.breathRemaining <= 0) {
        this.breathHeld = false;
        this.breathRecoverUntil = this.simTime + recoverTime;
        this.breathRemaining = holdTime;
      }
    } else {
      this.breathHeld = false;
      if (this.simTime >= this.breathRecoverUntil) this.breathRemaining = holdTime;
    }
    if (scoped) {
      let amp = 0.14 * DEG * def.sway.ads;
      if (this.player.prone) amp *= 0.5;
      else if (this.player.crouch) amp *= 0.75;
      if (this.player.speedNow > 1.5) amp *= 2.6;
      if (this.breathHeld) amp *= 0.06;
      if (this.simTime < this.breathRecoverUntil) amp *= 1.7;
      const sy = Math.sin(t * 0.9) * amp + Math.sin(t * 2.17) * amp * 0.35;
      const sp = Math.sin(t * 1.13 + 1.3) * amp + Math.sin(t * 2.71) * amp * 0.3;
      this.player.yaw += sy - this.lastSwayYaw;
      this.player.pitch = clamp(this.player.pitch + (sp - this.lastSwayPitch), -1.45, 1.45);
      this.lastSwayYaw = sy;
      this.lastSwayPitch = sp;
    }

    // recoil recovery (after recoverDelay, at recoverySpeed)
    if (this.simTime - this.lastShotAt > def.recoil.recoverDelay) {
      const recP = this.unrecPitch * Math.min(1, dt * def.recoil.recoverySpeed);
      this.player.pitch = clamp(this.player.pitch - recP, -1.45, 1.45);
      this.unrecPitch -= recP;
      const recY = this.unrecYaw * Math.min(1, dt * def.recoil.recoverySpeed);
      this.player.yaw -= recY;
      this.unrecYaw -= recY;
    }
    // bloom decay + pattern reset
    inst.bloom = Math.max(0, inst.bloom - def.spread.bloomRecovery * dt);
    if (this.simTime - inst.lastShotAt > 0.45) inst.patternIdx = 0;

    // look sway spring (inertia from JSON)
    const yawD = this.player.yaw - this.prevYaw;
    const pitchD = this.player.pitch - this.prevPitch;
    this.prevYaw = this.player.yaw;
    this.prevPitch = this.player.pitch;
    const inertia = Math.max(0.05, def.sway.inertia * stats.swayMult);
    this.swayX += (clamp(-yawD * 1.6, -0.05, 0.05) - this.swayX) * Math.min(1, dt * 9 * inertia);
    this.swayY += (clamp(pitchD * 1.6, -0.04, 0.04) - this.swayY) * Math.min(1, dt * 9 * inertia);

    // walk bob
    const speedNorm = clamp(this.player.speedNow / 8, 0, 1);
    if (speedNorm > 0.03 && this.player.grounded) this.bobPhase += dt * (5 + this.player.speedNow * 1.1);
    const bobAmp = speedNorm * (1 - this.adsAmount * 0.85) * def.sway.moving;
    const bobX = Math.cos(this.bobPhase) * 0.007 * bobAmp;
    const bobY = Math.sin(this.bobPhase * 2) * 0.009 * bobAmp;

    this.kick *= Math.exp(-dt * 11);
    this.kickPitchV *= Math.exp(-dt * 9);
    this.kickYawV *= Math.exp(-dt * 9);
    this.sprintPose += ((this.player.sprinting ? 1 : 0) - this.sprintPose) * Math.min(1, dt * 8);

    // wall proximity lowering (throttled analytic ray, 10 Hz)
    this.wallTimer -= dt;
    if (this.wallTimer <= 0) {
      this.wallTimer = 0.1;
      this.camera.getWorldPosition(this.tmpV);
      this.camera.getWorldDirection(this.tmpDir);
      const hits = this.raycastAll(this.tmpV, this.tmpDir, 1.1);
      this.wallDist = hits.length ? hits[0].dist : 9;
    }
    const wallTarget = this.wallDist < 1.0 ? clamp((1.0 - this.wallDist) / 0.7, 0, 1) : 0;
    this.wallLower += (wallTarget - this.wallLower) * Math.min(1, dt * 10);

    // --- viewmodel pose composition ---
    let reloadDip = 0;
    let reloadRot = 0;
    let magDip = 0;
    if (this.state === 'reloading_tactical' || this.state === 'reloading_empty') {
      const dur = this.state === 'reloading_empty' ? stats.reloadEmpty : stats.reloadTac;
      const prog = 1 - Math.max(0, (this.stateEnd - this.simTime) / Math.max(0.01, dur));
      const dipCurve = Math.sin(clamp(prog, 0, 1) * Math.PI);
      reloadDip = dipCurve * 0.09;
      reloadRot = dipCurve * 0.5;
      magDip = dipCurve * 0.16;
    } else if (this.state === 'reloading_shell') {
      const cyc = clamp((this.simTime - (this.shellNextAt - stats.perShell)) / Math.max(0.01, stats.perShell), 0, 1);
      reloadDip = Math.sin(cyc * Math.PI) * 0.05;
      reloadRot = Math.sin(cyc * Math.PI) * 0.35;
    }
    if (inst.nodes.mag) inst.nodes.mag.position.y = inst.magBaseY - magDip;
    if (inst.nodes.slide) inst.nodes.slide.position.z = this.kick * -0.045;
    if (inst.nodes.bolt && this.state === 'chambering' && def.class === 'sniper') {
      const prog = 1 - Math.max(0, (this.stateEnd - this.simTime) / Math.max(0.01, def.reload.chamberTime));
      inst.nodes.bolt.rotation.y = Math.sin(clamp(prog, 0, 1) * Math.PI) * 0.9;
      inst.nodes.bolt.position.z = 0.06 + Math.sin(clamp(prog * 1.4, 0, 1) * Math.PI) * 0.05;
    }
    if (inst.nodes.pump && this.state === 'chambering' && def.class === 'shotgun') {
      const prog = 1 - Math.max(0, (this.stateEnd - this.simTime) / Math.max(0.01, def.reload.chamberTime));
      inst.nodes.pump.position.z = -0.34 + Math.sin(clamp(prog, 0, 1) * Math.PI) * 0.11;
    }

    let poseRotX = this.kickPitchV + reloadRot + this.swayY * 0.6;
    let poseRotY = this.swayX * 0.7 + this.kickYawV;
    let poseRotZ = this.swayX * 0.4;
    let poseDip = reloadDip;
    let poseFwd = this.kick * 0.055;

    if (this.state === 'inspecting') {
      const dur = Math.max(0.01, def.animations.inspectDuration);
      const prog = clamp(1 - Math.max(0, (this.stateEnd - this.simTime) / dur), 0, 1);
      const swayInsp = Math.sin(prog * Math.PI);
      poseRotY += swayInsp * 1.15;
      poseRotX += swayInsp * 0.25;
      poseDip += swayInsp * 0.04;
    }
    if (this.state === 'melee') {
      const dur = this.meleeHeavy ? (def.melee?.heavyTime ?? 0.6) : (def.melee?.swingTime ?? 0.38);
      const prog = clamp(1 - Math.max(0, (this.stateEnd - this.simTime) / Math.max(0.01, dur)), 0, 1);
      const cut = Math.sin(prog * Math.PI);
      poseRotZ -= cut * (this.meleeHeavy ? 1.7 : 1.25);
      poseRotX -= cut * 0.35;
      poseFwd -= cut * 0.18;
    }
    if (this.state === 'throwing') {
      poseDip -= 0.13;
      poseRotX -= 0.55;
    }
    if (this.state === 'switching_out') {
      poseRotX += 0.85;
      poseDip += 0.12;
    } else if (this.state === 'switching_in') {
      const dur = Math.max(0.01, def.handling.equipTime);
      const prog = clamp(1 - Math.max(0, (this.stateEnd - this.simTime) / dur), 0, 1);
      poseRotX += (1 - prog) * 0.85;
      poseDip += (1 - prog) * 0.12;
    }
    if (this.state === 'chambering' && def.class === 'sniper') {
      const prog = clamp(1 - Math.max(0, (this.stateEnd - this.simTime) / Math.max(0.01, def.reload.chamberTime)), 0, 1);
      poseRotZ += Math.sin(prog * Math.PI) * 0.22;
    }

    const breathVm = Math.sin(t * 1.25) * 0.0016 * def.sway.idle * (this.adsAmount > 0.5 ? 1.6 : 0.7) * stats.swayMult;
    const adsPosY = -inst.sightY - 0.005;
    this.vmRoot.visible = locked && !this.vmSuppressed;
    this.vmRoot.position.set(
      THREE.MathUtils.lerp(WeaponSystem.HIP_POS.x, 0, this.adsAmount) + bobX + this.swayX * 0.4,
      THREE.MathUtils.lerp(WeaponSystem.HIP_POS.y, adsPosY, this.adsAmount)
        + bobY - poseDip + breathVm + this.swayY * 0.3
        - this.sprintPose * 0.07 - this.wallLower * 0.09,
      THREE.MathUtils.lerp(WeaponSystem.HIP_POS.z, -0.42, this.adsAmount) + poseFwd,
    );
    this.vmRoot.rotation.set(
      poseRotX + this.sprintPose * 0.5 + this.wallLower * 0.55,
      poseRotY,
      poseRotZ + this.sprintPose * 0.35,
    );
    if (def.class === 'sniper' && this.isScoped()) {
      // through the scope the weapon body is hidden by the overlay design
      this.vmRoot.visible = locked && !this.vmSuppressed && this.adsAmount < 0.92;
    }

    // spread readout (HUD crosshair + F1 panel)
    this.spreadDegNow = this.baseSpreadDeg(inst);
    this.spreadNow = this.spreadDegNow * DEG;

    // scope overlay
    const scopeEl = document.getElementById('scopeOverlay');
    if (scopeEl) {
      const show = this.isScoped() && locked;
      scopeEl.style.display = show ? 'block' : 'none';
      if (show) {
        this.vmRoot.visible = false;
      }
    }
    // smoke tint when standing inside a smoke cloud
    const smokeEl = document.getElementById('smokeTint');
    if (smokeEl) {
      const inside = this.grenades.smokeAt(this.player.camera.position);
      smokeEl.style.opacity = inside ? '0.55' : '0';
    }
    // hitmarker flash (victim hits)
    if (this.hitmarkTimer > 0) {
      this.hitmarkTimer -= dt;
      const hm = document.getElementById('hitmarker');
      if (hm) hm.style.opacity = this.hitmarkTimer > 0 ? '1' : '0';
    }

    // effects
    if (this.flashTimer > 0) {
      this.flashTimer -= dt;
      if (this.flashTimer <= 0) this.flashSprite.visible = false;
    }
    this.flashLight.intensity *= Math.exp(-dt * 38);
    this.particles.update(dt);
    this.decals.update(dt);
    this.tracers.update(dt);
    this.shells.update(dt);
    this.updateProjectiles(dt);
    this.grenades.update(dt, 0.6, 0.2);
    this.updatePickups();

    // throttled DOM: crosshair gap + panels
    this.hudTimer -= dt;
    if (this.hudTimer <= 0) {
      this.hudTimer = 0.05;
      const xh = document.getElementById('xhair');
      if (xh) {
        const fovRad = this.camera.fov * DEG;
        const px = Math.tan(this.spreadNow) * (window.innerHeight * 0.5) / Math.max(0.05, Math.tan(fovRad / 2));
        xh.style.setProperty('--gap', `${Math.round(clamp(px, 3, 90))}px`);
        xh.style.opacity = locked && this.adsAmount < 0.85 ? '0.9' : '0';
      }
    }
    this.panelTimer -= dt;
    if (this.panelTimer <= 0) {
      this.panelTimer = 0.25;
      if (this.debugOpen) this.refreshDebugPanel();
      if (this.loadoutOpen) this.refreshLoadoutStats();
    }
  }

  // ---- debugSetInfiniteAmmo + F1 panel (5G) -------------------------------------

  debugSetInfiniteAmmo(on: boolean): void {
    this.infiniteAmmo = on;
  }

  debugGiveWeapon(id: string): boolean {
    const idx = this.inventory.findIndex((i) => i.def.id === id);
    if (idx < 0) return false;
    this.switchTo(idx);
    return true;
  }

  /** Refill reserves of every weapon + grenades (ammo boxes/debug). */
  giveAmmo(): void {
    for (const inst of this.inventory) inst.reserve = inst.def.magazine.reserve;
    if (this.fragDef?.throwable) this.fragCount = this.fragDef.throwable.inventory;
    if (this.smokeDef?.throwable) this.smokeCount = this.smokeDef.throwable.inventory;
  }

  private refreshDebugPanel(): void {
    const el = document.getElementById('debugPanel');
    if (!el) return;
    const inst = this.inst;
    if (!inst) return;
    const lines: string[] = [
      `ARMAS DEBUG (F1) — estado: ${this.state}`,
      `${inst.def.displayName} [${inst.mode}] munición ${this.totalAmmo(inst)}/${inst.reserve}${this.infiniteAmmo ? ' ∞' : ''}`,
      `spread ${this.spreadDegNow.toFixed(2)}° · bloom ${inst.bloom.toFixed(2)}° · patrón #${inst.patternIdx}`,
      `ADS ${(this.adsAmount * 100).toFixed(0)}% · respiración ${this.breathHeld ? 'CONTENIDA' : (this.simTime < this.breathRecoverUntil ? 'JADEO' : 'libre')}`,
      `Patrón de recoil (°): ${inst.def.recoil.pattern.map((p) => `${p[0]},${p[1]}`).join(' ')}`,
      '',
      'TTK (pecho / cabeza) — segundos hasta matar (100 PV):',
    ];
    for (const dist of [10, 30, 60, 100]) {
      const c = ttkFor(inst.def, dist, 'chest');
      const h = ttkFor(inst.def, dist, 'head');
      const fmt = (n: number) => (Number.isFinite(n) ? n.toFixed(2) : '∞');
      lines.push(`  ${dist} m  pecho ${fmt(c.ttkSec)}s (${c.shotsToKill} disparos, ${c.damagePerHit.toFixed(0)} da) · cabeza ${fmt(h.ttkSec)}s (${h.shotsToKill})`);
    }
    lines.push('', 'Consola: BVFOREST.weapons.debugSetInfiniteAmmo(true|false) · debugGiveWeapon("kar98") · debugAttach("ak47","muzzle","suppressor") · giveAmmo()');
    el.textContent = lines.join('\n');
  }

  // ---- loadout panel (5D/5G) ---------------------------------------------------------

  private toggleLoadout(): void {
    this.loadoutOpen = !this.loadoutOpen;
    const el = document.getElementById('loadout');
    if (el) el.style.display = this.loadoutOpen ? 'block' : 'none';
    if (this.loadoutOpen) {
      document.exitPointerLock?.();
      this.buildLoadoutPanel();
    } else if (this.canvas) {
      (this.canvas as HTMLCanvasElement).requestPointerLock?.();
    }
  }

  private buildLoadoutPanel(): void {
    const body = document.getElementById('loadoutBody');
    if (!body) return;
    if (!this.loadoutWeaponId || !this.inventory.some((i) => i.def.id === this.loadoutWeaponId)) {
      this.loadoutWeaponId = this.inst.def.id;
    }
    const inst = this.inventory.find((i) => i.def.id === this.loadoutWeaponId) ?? this.inst;
    const optsFor = (slot: keyof AttachmentSet, selected: string | null): string => {
      let html = `<option value="">— ninguno —</option>`;
      for (const att of this.attachmentsById.values()) {
        if (att.slot !== slot || !inst.def.attachmentsAllowed.includes(att.id)) continue;
        html += `<option value="${att.id}"${selected === att.id ? ' selected' : ''}>${att.displayName}</option>`;
      }
      return html;
    };
    const weaponOpts = this.inventory
      .map((i) => `<option value="${i.def.id}"${i.def.id === inst.def.id ? ' selected' : ''}>${i.def.displayName}</option>`)
      .join('');
    body.innerHTML = `
      <div class="loRow"><span>Arma</span><select id="loWeapon">${weaponOpts}</select></div>
      <div class="loRow"><span>Mira</span><select id="loOptic">${optsFor('optic', inst.atts.optic)}</select></div>
      <div class="loRow"><span>Boca</span><select id="loMuzzle">${optsFor('muzzle', inst.atts.muzzle)}</select></div>
      <div class="loRow"><span>Empuñadura</span><select id="loGrip">${optsFor('grip', inst.atts.grip)}</select></div>
      <div class="loRow"><span>Cargador</span><select id="loMag">${optsFor('mag', inst.atts.mag)}</select></div>
      <div id="loStats" class="loStats"></div>
      <div class="loPresets">
        <button data-preset="asalto">Asalto</button>
        <button data-preset="rastreador">Rastreador</button>
        <button data-preset="francotirador">Francotirador</button>
        <button data-preset="cuerpo">Cuerpo a cuerpo</button>
      </div>
      <button id="loClose">Cerrar (U) y volver a jugar</button>`;
    const onChange = (slot: keyof AttachmentSet) => (ev: Event) => {
      const v = (ev.target as HTMLSelectElement).value || null;
      this.debugAttach(inst.def.id, slot, v);
      this.refreshLoadoutStats();
    };
    body.querySelector('#loWeapon')?.addEventListener('change', (ev) => {
      this.loadoutWeaponId = (ev.target as HTMLSelectElement).value;
      this.buildLoadoutPanel();
    });
    body.querySelector('#loOptic')?.addEventListener('change', onChange('optic'));
    body.querySelector('#loMuzzle')?.addEventListener('change', onChange('muzzle'));
    body.querySelector('#loGrip')?.addEventListener('change', onChange('grip'));
    body.querySelector('#loMag')?.addEventListener('change', onChange('mag'));
    body.querySelector('#loClose')?.addEventListener('click', () => this.toggleLoadout());
    body.querySelectorAll('button[data-preset]').forEach((btn) => {
      btn.addEventListener('click', () => {
        this.applyPreset(btn.getAttribute('data-preset') ?? '');
        this.buildLoadoutPanel();
      });
    });
    this.refreshLoadoutStats();
  }

  private refreshLoadoutStats(): void {
    const el = document.getElementById('loStats');
    if (!el) return;
    const inst = this.inventory.find((i) => i.def.id === this.loadoutWeaponId) ?? this.inst;
    if (!inst) return;
    const s = inst.stats;
    el.textContent = `Cargador ${s.magSize} (+recámara) · recarga ${s.reloadTac.toFixed(1)}s · ADS ${s.adsTime.toFixed(2)}s ×${s.fovMult.toFixed(2)} · recoil ×${s.recoilMult.toFixed(2)} · alcance ${s.range.toFixed(0)} m${s.suppressed ? ' · SUPRIMIDA' : ''}`;
  }

  private applyPreset(name: string): void {
    const set = (weaponId: string, atts: Partial<Record<keyof AttachmentSet, string | null>>) => {
      for (const slot of Object.keys(atts) as Array<keyof AttachmentSet>) {
        this.debugAttach(weaponId, slot, atts[slot] ?? null);
      }
    };
    let primary: string | null = null;
    if (name === 'asalto') { primary = 'm4a1'; set('m4a1', { optic: 'red_dot', grip: 'foregrip' }); set('glock17', { muzzle: null }); }
    else if (name === 'rastreador') { primary = 'mp5'; set('mp5', { optic: 'red_dot', muzzle: 'suppressor', mag: 'ext_mag' }); set('deagle', { mag: null }); }
    else if (name === 'francotirador') { primary = 'kar98'; set('glock17', { muzzle: 'suppressor' }); }
    else if (name === 'cuerpo') { primary = 'rem870'; set('rem870', { optic: 'red_dot', mag: 'ext_mag' }); }
    else return;
    this.saveLoadout(name);
    this.loadoutWeaponId = primary;
    const idx = this.inventory.findIndex((i) => i.def.id === primary);
    if (idx >= 0) {
      // direct equip (panel closes back into the game on user action)
      this.inventory[this.current].group.visible = false;
      this.current = idx;
      this.inventory[idx].group.visible = true;
      this.state = 'idle';
    }
  }
}

export { WeaponSystem as WeaponManager };
