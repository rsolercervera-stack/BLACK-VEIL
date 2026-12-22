// Data-driven weapon system (Phase 4 fusion): hitscan shooting against
// the heightfield terrain (analytic ray march) and the map colliders,
// pooled impact particles/decals/tracers/shells, procedural first-person
// viewmodels, recoil/ads/reload. Weapon tuning lives in
// src/config/weapons/*.json — add a weapon by adding a JSON file and one
// inventory entry below; no other code changes.
//
// Honest approximations (documented in the Phase 4 report): prop
// colliders have no per-object height/material tag yet, so bullet-vs-prop
// uses a generic height band (terrain +3.2 m circles, +5.2 m boxes) and
// wood surface. Props are indestructible for now; `lastImpact` carries
// computed damage out for the Phase 6 dummy system.

import * as THREE from 'three';
import { Terrain } from './terrain';
import { WORLD } from './config';
import { BoxCollider, CircleCollider } from './props';
import { PlayerController } from './player';
import { ForestAudio } from './audio';
import { clamp } from './noise';
import ak47Def from './config/weapons/ak47.json';
import mp5Def from './config/weapons/mp5.json';
import glockDef from './config/weapons/glock17.json';

export interface WeaponDef {
  id: string;
  label: string;
  slot: 'primary' | 'secondary' | 'melee' | 'throwable';
  damage: number;
  headshotMult: number;
  damageFalloffStart: number;
  damageFalloffEnd: number;
  minDamageMult: number;
  rpm: number;
  fireMode: 'auto' | 'semi';
  magSize: number;
  reserveAmmo: number;
  reloadTimeTac: number;
  reloadTimeEmpty: number;
  recoilPitch: number;
  recoilYaw: number;
  spreadHip: number;
  spreadAds: number;
  adsZoom: number;
  adsTime: number;
  moveSpeedMult: number;
  range: number;
  soundPitch: number;
  tracerColor: number;
  penetrateWood: boolean;
  penetrationDamageMult: number;
}

export type SurfaceName = 'dirt' | 'mud' | 'rock' | 'wood' | 'water' | 'leaves';

export interface RayHit {
  dist: number;
  point: THREE.Vector3;
  normal: THREE.Vector3;
  surface: SurfaceName;
}

interface WeaponInstance {
  def: WeaponDef;
  mag: number;
  reserve: number;
  group: THREE.Group;
  muzzle: THREE.Object3D;
  eject: THREE.Object3D;
}

const STEP = 1 / 120; // fixed simulation step for weapon timing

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

// ---- procedural first-person viewmodels -----------------------------------

const VM_MATS = {
  gunmetal: new THREE.MeshStandardMaterial({ color: 0x2b2e33, metalness: 0.65, roughness: 0.45 }),
  polymer: new THREE.MeshStandardMaterial({ color: 0x33382e, metalness: 0.1, roughness: 0.85 }),
  wood: new THREE.MeshStandardMaterial({ color: 0x6e4a2f, metalness: 0, roughness: 0.8 }),
  steel: new THREE.MeshStandardMaterial({ color: 0x777d84, metalness: 0.85, roughness: 0.35 }),
};

function vmBox(mat: THREE.Material, w: number, h: number, d: number, x: number, y: number, z: number, rx = 0): THREE.Mesh {
  const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mat);
  m.position.set(x, y, z);
  m.rotation.x = rx;
  return m;
}
function vmBarrel(mat: THREE.Material, r: number, len: number, x: number, y: number, z: number): THREE.Mesh {
  const m = new THREE.Mesh(new THREE.CylinderGeometry(r, r, len, 10), mat);
  m.rotation.x = Math.PI / 2;
  m.position.set(x, y, z);
  return m;
}

function buildViewmodel(id: string): { group: THREE.Group; muzzle: THREE.Object3D; eject: THREE.Object3D } {
  const g = new THREE.Group();
  const muzzle = new THREE.Object3D();
  const eject = new THREE.Object3D();
  if (id === 'ak47') {
    g.add(vmBox(VM_MATS.gunmetal, 0.055, 0.095, 0.58, 0, 0, -0.05));
    g.add(vmBox(VM_MATS.gunmetal, 0.05, 0.03, 0.4, 0, 0.055, -0.02));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.016, 0.36, 0, 0.045, -0.55));
    g.add(vmBarrel(VM_MATS.steel, 0.02, 0.05, 0, 0.045, -0.72));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.013, 0.3, 0, 0.075, -0.5));
    g.add(vmBox(VM_MATS.wood, 0.06, 0.07, 0.3, 0, 0.03, -0.42));
    g.add(vmBox(VM_MATS.gunmetal, 0.008, 0.07, 0.008, 0, 0.1, -0.68));
    g.add(vmBox(VM_MATS.wood, 0.05, 0.09, 0.3, 0, -0.01, 0.38, 0.06));
    g.add(vmBox(VM_MATS.polymer, 0.04, 0.11, 0.05, 0, -0.1, 0.12, -0.35));
    g.add(vmBox(VM_MATS.gunmetal, 0.045, 0.24, 0.1, 0, -0.14, -0.18, 0.45));
    muzzle.position.set(0, 0.045, -0.78);
    eject.position.set(0.05, 0.02, -0.05);
  } else if (id === 'mp5') {
    g.add(vmBox(VM_MATS.gunmetal, 0.05, 0.09, 0.5, 0, 0, -0.06));
    g.add(vmBox(VM_MATS.polymer, 0.055, 0.075, 0.34, 0, 0.01, -0.4));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.013, 0.2, 0, 0.04, -0.62));
    g.add(vmBarrel(VM_MATS.gunmetal, 0.02, 0.09, 0, 0.04, -0.7));
    const ring = new THREE.Mesh(new THREE.TorusGeometry(0.028, 0.006, 6, 14), VM_MATS.gunmetal);
    ring.position.set(0, 0.095, -0.62);
    g.add(ring);
    g.add(vmBox(VM_MATS.polymer, 0.05, 0.1, 0.26, 0, -0.01, 0.34));
    g.add(vmBox(VM_MATS.polymer, 0.04, 0.11, 0.05, 0, -0.1, 0.1, -0.3));
    g.add(vmBox(VM_MATS.gunmetal, 0.04, 0.2, 0.07, 0, -0.13, -0.22, 0.18));
    muzzle.position.set(0, 0.04, -0.78);
    eject.position.set(0.045, 0.02, -0.05);
  } else { // glock17
    g.add(vmBox(VM_MATS.gunmetal, 0.042, 0.05, 0.2, 0, 0.045, -0.1));
    g.add(vmBox(VM_MATS.polymer, 0.04, 0.06, 0.17, 0, -0.005, -0.08));
    g.add(vmBox(VM_MATS.polymer, 0.038, 0.13, 0.055, 0, -0.09, 0.02, -0.18));
    g.add(vmBox(VM_MATS.polymer, 0.042, 0.02, 0.07, 0, -0.16, 0.045));
    g.add(vmBarrel(VM_MATS.steel, 0.011, 0.03, 0, 0.045, -0.21));
    g.add(vmBox(VM_MATS.gunmetal, 0.006, 0.025, 0.006, 0, 0.08, -0.19));
    g.add(vmBox(VM_MATS.gunmetal, 0.03, 0.02, 0.006, 0, 0.078, 0.0));
    muzzle.position.set(0, 0.045, -0.25);
    eject.position.set(0.04, 0.03, -0.08);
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
  return { group: g, muzzle, eject };
}

// ---- the weapon system -----------------------------------------------------

const SURFACE_COLORS: Record<SurfaceName, THREE.Color> = {
  dirt: new THREE.Color(0x9a7c56),
  mud: new THREE.Color(0x5a4630),
  rock: new THREE.Color(0x9a9c94),
  wood: new THREE.Color(0xa37c4a),
  water: new THREE.Color(0xbfe0ea),
  leaves: new THREE.Color(0x6d7a3c),
};

export class WeaponSystem {
  /** Current aim spread (radians), for the Phase 9 crosshair. */
  spreadNow = 0.02;
  /** Last computed world impact (damage hook for Phase 6 dummies). */
  lastImpact: { damage: number; surface: SurfaceName; dist: number; point: THREE.Vector3 } | null = null;

  private scene: THREE.Scene;
  private camera: THREE.PerspectiveCamera;
  private terrain: Terrain;
  private circles: CircleCollider[];
  private boxes: BoxCollider[];
  private player: PlayerController;
  private audio: ForestAudio;
  private inventory: WeaponInstance[] = [];
  private current = 0;
  private vmRoot = new THREE.Group();

  private particles: ParticlePool;
  private decals: DecalPool;
  private tracers: TracerPool;
  private shells: ShellPool;
  private flashSprite: THREE.Sprite;
  private flashLight: THREE.PointLight;
  private flashTimer = 0;

  private simTime = 0;
  private acc = 0;
  private nextShotAt = 0;
  private fireHeld = false;
  private prevFireHeld = false;
  private adsHeld = false;
  private adsAmount = 0;
  private reloading = false;
  private reloadEndAt = 0;
  private reloadDur = 1;
  private unrecPitch = 0;
  private unrecYaw = 0;
  private kick = 0;
  private swayX = 0;
  private swayY = 0;
  private prevYaw = 0;
  private prevPitch = 0;
  private bobPhase = 0;

  private orgV = new THREE.Vector3();
  private dirV = new THREE.Vector3();
  private rightV = new THREE.Vector3();
  private upV = new THREE.Vector3();
  private tmpV = new THREE.Vector3();
  private tmpV2 = new THREE.Vector3();
  private tmpEnd = new THREE.Vector3();

  private static HIP_POS = new THREE.Vector3(0.235, -0.24, -0.55);
  private static ADS_POS = new THREE.Vector3(0, -0.165, -0.42);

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

    const defs: WeaponDef[] = [
      ak47Def as unknown as WeaponDef,
      mp5Def as unknown as WeaponDef,
      glockDef as unknown as WeaponDef,
    ];
    for (const def of defs) {
      const vm = buildViewmodel(def.id);
      this.inventory.push({ def, mag: def.magSize, reserve: def.reserveAmmo, group: vm.group, muzzle: vm.muzzle, eject: vm.eject });
      vm.group.visible = false;
      this.vmRoot.add(vm.group);
    }
    this.vmRoot.position.copy(WeaponSystem.HIP_POS);
    camera.add(this.vmRoot);
    this.inventory[this.current].group.visible = true;

    this.particles = new ParticlePool(scene);
    this.decals = new DecalPool(scene);
    this.tracers = new TracerPool(scene);
    this.shells = new ShellPool(scene, terrain);

    const flashMat = new THREE.SpriteMaterial({
      map: flashTexture(), transparent: true, depthWrite: false, blending: THREE.AdditiveBlending,
    });
    this.flashSprite = new THREE.Sprite(flashMat);
    this.flashSprite.visible = false;
    this.flashSprite.renderOrder = 30;
    scene.add(this.flashSprite);
    this.flashLight = new THREE.PointLight(0xffc07a, 0, 14, 2);
    scene.add(this.flashLight);

    document.addEventListener('mousedown', (ev) => {
      if (!document.pointerLockElement) return;
      if (ev.button === 0) this.fireHeld = true;
      if (ev.button === 2) this.adsHeld = true;
    });
    document.addEventListener('mouseup', (ev) => {
      if (ev.button === 0) this.fireHeld = false;
      if (ev.button === 2) this.adsHeld = false;
    });
    document.addEventListener('contextmenu', (ev) => {
      if (document.pointerLockElement) ev.preventDefault();
    });
    document.addEventListener('wheel', (ev) => {
      if (!document.pointerLockElement) return;
      const dir = ev.deltaY > 0 ? 1 : -1;
      this.switchTo((this.current + dir + this.inventory.length) % this.inventory.length);
    }, { passive: true });
    window.addEventListener('keydown', (ev) => {
      if (!document.pointerLockElement) return;
      if (ev.code === 'Digit1') this.switchTo(0);
      else if (ev.code === 'Digit2') this.switchTo(1);
      else if (ev.code === 'KeyR') this.startReload();
    });
    this.prevYaw = player.yaw;
    this.prevPitch = player.pitch;
  }

  private get inst(): WeaponInstance {
    return this.inventory[this.current];
  }

  hudText(): string {
    const inst = this.inst;
    const base = `${inst.def.label}  ${inst.mag} / ${inst.reserve}`;
    return this.reloading ? `${base} · RECARGANDO` : base;
  }

  currentLabel(): string {
    return this.inst.def.label;
  }

  private switchTo(i: number): void {
    if (i === this.current || i < 0 || i >= this.inventory.length) return;
    this.inventory[this.current].group.visible = false;
    this.current = i;
    this.inventory[i].group.visible = true;
    this.reloading = false;
    this.fireHeld = false;
    this.adsHeld = false;
    this.adsAmount = 0;
    this.kick = 0;
    this.audio.click();
  }

  private startReload(): void {
    const inst = this.inst;
    if (this.reloading || inst.mag >= inst.def.magSize || inst.reserve <= 0) return;
    const dur = inst.mag === 0 ? inst.def.reloadTimeEmpty : inst.def.reloadTimeTac;
    this.reloading = true;
    this.reloadDur = dur;
    this.reloadEndAt = this.simTime + dur;
    this.audio.click(0.08);
    this.audio.click(dur * 0.6);
  }

  private finishReload(): void {
    const inst = this.inst;
    const take = Math.min(inst.def.magSize - inst.mag, inst.reserve);
    inst.mag += take;
    inst.reserve -= take;
    this.reloading = false;
    this.audio.click();
  }

  // ---- raycasting ----------------------------------------------------------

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

  private falloff(def: WeaponDef, dist: number): number {
    if (dist <= def.damageFalloffStart) return 1;
    if (dist >= def.damageFalloffEnd) return def.minDamageMult;
    const t = (dist - def.damageFalloffStart) / (def.damageFalloffEnd - def.damageFalloffStart);
    return 1 + (def.minDamageMult - 1) * t;
  }

  private spawnImpact(hit: RayHit, mult: number): void {
    const color = SURFACE_COLORS[hit.surface];
    if (hit.surface === 'water') {
      this.particles.spawn(hit.point, hit.normal, color, 16, 2.6, 1.1);
    } else if (hit.surface === 'wood') {
      this.particles.spawn(hit.point, hit.normal, color, 8, 3.2, 0.25);
    } else if (hit.surface === 'rock') {
      this.particles.spawn(hit.point, hit.normal, color, 10, 3.6, 0.4);
    } else {
      this.particles.spawn(hit.point, hit.normal, color, 12, 2.2, 0.5);
    }
    if (hit.surface !== 'water' && hit.surface !== 'leaves') {
      this.decals.spawn(hit.point, hit.normal, 0.13 + Math.random() * 0.08);
    }
    this.audio.impact(hit.surface, hit.dist);
    void mult;
  }

  private shoot(): void {
    const inst = this.inst;
    const def = inst.def;
    inst.mag--;
    this.nextShotAt = this.simTime + 60 / def.rpm;

    this.camera.updateMatrixWorld(true);
    this.camera.getWorldPosition(this.orgV);
    this.camera.getWorldDirection(this.dirV);
    this.rightV.setFromMatrixColumn(this.camera.matrixWorld, 0);
    this.upV.setFromMatrixColumn(this.camera.matrixWorld, 1);
    const moving = this.player.sprinting ? 1.9 : this.player.speedNow > 1.2 ? 1.5 : 1;
    const airborne = this.player.grounded ? 1 : 1.9;
    const stance = this.player.prone ? 0.65 : this.player.crouch ? 0.8 : 1;
    const spread = (def.spreadHip + (def.spreadAds - def.spreadHip) * this.adsAmount) * moving * airborne * stance;
    this.spreadNow = spread;
    const ang = Math.random() * Math.PI * 2;
    const r = spread * Math.sqrt(Math.random());
    this.dirV.addScaledVector(this.rightV, Math.cos(ang) * r)
      .addScaledVector(this.upV, Math.sin(ang) * r)
      .normalize();

    const hits = this.raycastAll(this.orgV, this.dirV, def.range);
    const muzzlePos = inst.muzzle.getWorldPosition(this.tmpV);
    let endPoint: THREE.Vector3;
    if (hits.length === 0) {
      endPoint = this.tmpEnd.copy(this.orgV).addScaledVector(this.dirV, def.range);
    } else {
      const h0 = hits[0];
      this.spawnImpact(h0, 1);
      this.lastImpact = {
        damage: def.damage * this.falloff(def, h0.dist),
        surface: h0.surface,
        dist: h0.dist,
        point: h0.point.clone(),
      };
      endPoint = h0.point;
      if (def.penetrateWood && h0.surface === 'wood' && hits[1]) {
        this.spawnImpact(hits[1], def.penetrationDamageMult);
        endPoint = hits[1].point;
      }
    }
    this.tracers.spawn(muzzlePos, endPoint, def.tracerColor);

    // shell casing
    inst.eject.getWorldPosition(this.tmpV2);
    const back = this.tmpEnd.copy(this.dirV).multiplyScalar(-1);
    this.shells.spawn(this.tmpV2, this.rightV, this.upV, back);

    // muzzle flash sprite + light
    this.flashSprite.position.copy(muzzlePos);
    const fs = 0.34 + Math.random() * 0.22;
    this.flashSprite.scale.set(fs, fs, 1);
    (this.flashSprite.material as THREE.SpriteMaterial).rotation = Math.random() * Math.PI;
    this.flashSprite.visible = true;
    this.flashTimer = 0.05;
    this.flashLight.position.copy(muzzlePos);
    this.flashLight.intensity = 90;

    this.audio.shot(def.soundPitch, this.adsAmount);

    // recoil: kick the aim, then recover a share of it over time
    const kp = def.recoilPitch * (0.85 + Math.random() * 0.3);
    this.player.pitch = clamp(this.player.pitch + kp, -1.45, 1.45);
    this.unrecPitch += kp;
    const ky = (Math.random() - 0.5) * 2 * def.recoilYaw;
    this.player.yaw += ky;
    this.unrecYaw += ky;
    this.kick = 1;

    if (inst.mag === 0 && inst.reserve > 0) this.startReload();
  }

  private stepSim(dt: number): void {
    this.simTime += dt;
    const inst = this.inst;
    const def = inst.def;
    if (this.reloading && this.simTime >= this.reloadEndAt) this.finishReload();
    if (!this.reloading && this.fireHeld && this.simTime >= this.nextShotAt) {
      const semiBlocked = def.fireMode === 'semi' && this.prevFireHeld;
      if (!semiBlocked) {
        if (inst.mag > 0) this.shoot();
        else if (!this.prevFireHeld) {
          this.audio.click();
          if (inst.reserve > 0) this.startReload();
        }
      }
    }
    this.prevFireHeld = this.fireHeld;
  }

  update(dt: number, t: number): void {
    // fixed-step weapon simulation (cadence/reload), variable-step visuals
    this.acc += Math.min(dt, 0.1);
    while (this.acc >= STEP) {
      this.stepSim(STEP);
      this.acc -= STEP;
    }

    const inst = this.inst;
    const def = inst.def;
    const locked = !!document.pointerLockElement;

    // ADS amount + derived movement/FOV effects
    const adsTarget = this.adsHeld && locked && !this.reloading ? 1 : 0;
    const adsStep = dt / Math.max(0.01, def.adsTime);
    this.adsAmount = adsTarget > this.adsAmount
      ? Math.min(adsTarget, this.adsAmount + adsStep)
      : Math.max(adsTarget, this.adsAmount - adsStep);
    this.player.adsFovMult = 1 - this.adsAmount * (1 - def.adsZoom);
    this.player.moveSpeedMult = def.moveSpeedMult * (1 - 0.45 * this.adsAmount);

    // recoil recovery (partial)
    const recP = this.unrecPitch * Math.min(1, dt * 4.5);
    this.player.pitch -= recP;
    this.unrecPitch -= recP;
    const recY = this.unrecYaw * Math.min(1, dt * 4.5);
    this.player.yaw -= recY;
    this.unrecYaw -= recY;

    // look sway (viewmodel lags behind the camera turn)
    const yawD = this.player.yaw - this.prevYaw;
    const pitchD = this.player.pitch - this.prevPitch;
    this.prevYaw = this.player.yaw;
    this.prevPitch = this.player.pitch;
    this.swayX += (clamp(-yawD * 1.6, -0.05, 0.05) - this.swayX) * Math.min(1, dt * 9);
    this.swayY += (clamp(pitchD * 1.6, -0.04, 0.04) - this.swayY) * Math.min(1, dt * 9);

    // walk bob
    const speedNorm = clamp(this.player.speedNow / 8, 0, 1);
    if (speedNorm > 0.03 && this.player.grounded) this.bobPhase += dt * (5 + this.player.speedNow * 1.1);
    const bobAmp = speedNorm * (1 - this.adsAmount * 0.85);
    const bobX = Math.cos(this.bobPhase) * 0.007 * bobAmp;
    const bobY = Math.sin(this.bobPhase * 2) * 0.009 * bobAmp;

    this.kick *= Math.exp(-dt * 11);

    // reload dip animation
    let reloadDip = 0;
    let reloadRot = 0;
    if (this.reloading) {
      const prog = 1 - Math.max(0, (this.reloadEndAt - this.simTime) / this.reloadDur);
      const dipCurve = Math.sin(Math.min(1, prog) * Math.PI);
      reloadDip = dipCurve * 0.09;
      reloadRot = dipCurve * 0.5;
    }

    // idle breathing sway (stronger when aiming)
    const breath = Math.sin(t * 1.25) * 0.0016 * (this.adsAmount > 0.5 ? 1.6 : 0.7);

    this.vmRoot.visible = locked;
    this.vmRoot.position.lerpVectors(WeaponSystem.HIP_POS, WeaponSystem.ADS_POS, this.adsAmount);
    this.vmRoot.position.x += bobX + this.swayX * 0.4;
    this.vmRoot.position.y += bobY - reloadDip + breath + this.swayY * 0.3;
    this.vmRoot.position.z += this.kick * 0.055;
    this.vmRoot.rotation.set(this.kick * 0.05 + reloadRot + this.swayY * 0.6, this.swayX * 0.7, this.swayX * 0.4);

    // spread readout for HUD (Phase 9 crosshair)
    const moving = this.player.sprinting ? 1.9 : this.player.speedNow > 1.2 ? 1.5 : 1;
    const stance = this.player.prone ? 0.65 : this.player.crouch ? 0.8 : 1;
    this.spreadNow = (def.spreadHip + (def.spreadAds - def.spreadHip) * this.adsAmount) * moving * stance;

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
  }
}
