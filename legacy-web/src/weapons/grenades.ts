// Phase 5C — throwable system: frag + smoke grenades with their own
// lightweight physics (gravity, terrain/collider bounces), cookable
// fuses, radial explosion damage gated by line-of-sight, and cheap
// sprite smoke clouds that occlude vision (bots in Phase 7 query
// `smokeOccludes`; the player sees a tint through `smokeAt`).
// Explosion damage is delivered on the shared HitEvent bus against
// every registered target — the player now, dummies/bots later.

import * as THREE from 'three';
import { Terrain } from '../terrain';
import { BoxCollider, CircleCollider } from '../props';
import { EventBus, HitEvent, WeaponDef } from './types';
import { losBlocked, radialDamage, segmentHitsBox } from './ballistics';

export interface GrenadeAudio {
  impact(surface: string, dist: number): void;
  explosion(dist: number): void;
  hiss?(): void;
}

export interface GrenadeCallbacks {
  onBurst(pos: THREE.Vector3, normal: THREE.Vector3, colorHex: number, count: number, speed: number): void;
  onScorch(pos: THREE.Vector3, normal: THREE.Vector3, size: number): void;
}

export interface ExplosiveTarget {
  id: string;
  getPos: () => { x: number; y: number; z: number };
}

interface LiveGrenade {
  mesh: THREE.Mesh;
  itemType: 'frag' | 'smoke';
  def: WeaponDef;
  vel: THREE.Vector3;
  fuse: number;
  touchedGround: boolean;
  hardCap: number;
  active: boolean;
  rest: boolean;
  lastBounceAt: number;
}

export interface SmokeCloud {
  x: number; y: number; z: number;
  radius: number;       // current visual/occlusion radius
  active: boolean;
  age: number;
  life: number;
  sprites: THREE.Sprite[];
}

function smokeTexture(): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = c.height = 128;
  const ctx = c.getContext('2d')!;
  const g = ctx.createRadialGradient(64, 64, 4, 64, 64, 62);
  g.addColorStop(0, 'rgba(235,238,240,0.85)');
  g.addColorStop(0.55, 'rgba(220,225,228,0.42)');
  g.addColorStop(1, 'rgba(210,215,218,0)');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, 128, 128);
  return new THREE.CanvasTexture(c);
}

const UP = new THREE.Vector3(0, 1, 0);

export class GrenadeSystem {
  /** Active smoke clouds (read-only for AI vision queries). */
  clouds: SmokeCloud[] = [];
  /** Noise events (explosions/smoke) for Phase 7 AI hearing. */
  onNoise: ((pos: THREE.Vector3, radius: number, kind: string) => void) | null = null;

  private scene: THREE.Scene;
  private terrain: Terrain;
  private circles: CircleCollider[];
  private boxes: BoxCollider[];
  private audio: GrenadeAudio;
  private cb: GrenadeCallbacks;
  private hitBus: EventBus<HitEvent>;
  private flashLight: THREE.PointLight;
  private flashTimer = 0;
  private live: LiveGrenade[] = [];
  private targets = new Map<string, ExplosiveTarget>();
  private tmpA = new THREE.Vector3();
  private tmpB = new THREE.Vector3();
  private time = 0;

  constructor(
    scene: THREE.Scene, terrain: Terrain,
    circles: CircleCollider[], boxes: BoxCollider[],
    audio: GrenadeAudio, hitBus: EventBus<HitEvent>, cb: GrenadeCallbacks,
  ) {
    this.scene = scene;
    this.terrain = terrain;
    this.circles = circles;
    this.boxes = boxes;
    this.audio = audio;
    this.cb = cb;
    this.hitBus = hitBus;
    this.flashLight = new THREE.PointLight(0xffb066, 0, 26, 1.8);
    scene.add(this.flashLight);
    // pooled grenade bodies
    const geo = new THREE.CylinderGeometry(0.035, 0.035, 0.1, 8);
    const mat = new THREE.MeshStandardMaterial({ color: 0x3d4a32, roughness: 0.6, metalness: 0.35 });
    for (let i = 0; i < 8; i++) {
      const m = new THREE.Mesh(geo, mat);
      m.visible = false;
      m.castShadow = true;
      scene.add(m);
      this.live.push({
        mesh: m, itemType: 'frag', def: null as unknown as WeaponDef,
        vel: new THREE.Vector3(), fuse: 0, touchedGround: false,
        hardCap: 0, active: false, rest: false, lastBounceAt: -9,
      });
    }
  }

  registerTarget(t: ExplosiveTarget): void { this.targets.set(t.id, t); }
  unregisterTarget(id: string): void { this.targets.delete(id); }

  private box3(b: BoxCollider): { minX: number; maxX: number; minY: number; maxY: number; minZ: number; maxZ: number } {
    const gy = this.terrain.height((b.minX + b.maxX) / 2, (b.minZ + b.maxZ) / 2);
    return { minX: b.minX, maxX: b.maxX, minY: gy - 0.3, maxY: gy + 5.2, minZ: b.minZ, maxZ: b.maxZ };
  }

  throwGrenade(def: WeaponDef, origin: THREE.Vector3, vel: THREE.Vector3, fuseOverride?: number): boolean {
    const th = def.throwable;
    if (!th) return false;
    const g = this.live.find((x) => !x.active);
    if (!g) return false;
    g.active = true;
    g.rest = false;
    g.itemType = th.itemType;
    g.def = def;
    g.vel.copy(vel);
    g.fuse = fuseOverride ?? th.fuseTime;
    g.hardCap = 5;
    g.touchedGround = false;
    g.lastBounceAt = -9;
    g.mesh.position.copy(origin);
    g.mesh.rotation.set(Math.random() * 3, Math.random() * 3, 0);
    g.mesh.visible = true;
    return true;
  }

  private explode(g: LiveGrenade): void {
    const pos = g.mesh.position;
    const th = g.def.throwable!;
    g.active = false;
    g.mesh.visible = false;
    this.audio.explosion(this.distToPlayer(pos));
    this.flashLight.position.copy(pos);
    this.flashLight.intensity = 260;
    this.flashTimer = 0.22;
    this.cb.onBurst(pos, UP, 0xff9a3d, 42, 7);
    this.cb.onBurst(pos, UP, 0x8a8578, 26, 3.5);
    this.cb.onScorch(pos, UP, 1.7);
    this.onNoise?.(pos, 90, 'explosion');
    // damage every registered target in radius with clear LOS
    const a = { x: pos.x, y: pos.y + 0.2, z: pos.z };
    for (const t of this.targets.values()) {
      const tp = t.getPos();
      const dist = Math.hypot(tp.x - pos.x, tp.y - pos.y, tp.z - pos.z);
      if (dist > th.radius + 1) continue;
      const blocked = losBlocked(a, tp, this.boxes.map((b) => this.box3(b)), (x, z) => this.terrain.height(x, z));
      const dmg = blocked ? 0 : radialDamage(th.damageProfile, dist);
      if (dmg <= 0) continue;
      this.hitBus.emit({
        attackerId: 'player', weaponId: g.def.id, victimId: t.id,
        hitZone: 'chest', damage: dmg, distance: dist,
        point: { x: tp.x, y: tp.y, z: tp.z },
        normal: { x: 0, y: 1, z: 0 },
        direction: { x: (tp.x - pos.x) / (dist || 1), y: (tp.y - pos.y) / (dist || 1), z: (tp.z - pos.z) / (dist || 1) },
        surfaceMaterial: 'explosion', isHeadshot: false, penetrated: false, time: this.time,
      });
    }
  }

  private distToPlayer(pos: THREE.Vector3): number {
    const t = this.targets.get('player');
    if (!t) return 60;
    const p = t.getPos();
    return Math.hypot(p.x - pos.x, p.y - pos.y, p.z - pos.z);
  }

  private detonateSmoke(g: LiveGrenade): void {
    const pos = g.mesh.position;
    const th = g.def.throwable!;
    g.active = false;
    g.mesh.visible = false;
    this.audio.hiss?.();
    this.onNoise?.(pos, 12, 'smoke');
    const tex = smokeTexture();
    const sprites: THREE.Sprite[] = [];
    for (let i = 0; i < 16; i++) {
      const mat = new THREE.SpriteMaterial({ map: tex, transparent: true, opacity: 0, depthWrite: false });
      const s = new THREE.Sprite(mat);
      const ang = Math.random() * Math.PI * 2;
      const rr = Math.random() * th.radius * 0.55;
      s.position.set(pos.x + Math.cos(ang) * rr, pos.y + 0.5 + Math.random() * 1.4, pos.z + Math.sin(ang) * rr);
      s.scale.setScalar(0.8);
      s.renderOrder = 18;
      this.scene.add(s);
      sprites.push(s);
    }
    this.clouds.push({
      x: pos.x, y: pos.y + 1.1, z: pos.z, radius: 0.8,
      active: true, age: 0, life: th.smokeDuration || 15, sprites,
    });
  }

  /** Smoke cloud between a and b? (segment vs sphere per cloud) */
  smokeOccludes(a: { x: number; y: number; z: number }, b: { x: number; y: number; z: number }): boolean {
    for (const c of this.clouds) {
      if (!c.active || c.radius < 1) continue;
      this.tmpA.set(a.x, a.y, a.z);
      this.tmpB.set(b.x, b.y, b.z);
      const center = new THREE.Vector3(c.x, c.y, c.z);
      const ab = this.tmpB.clone().sub(this.tmpA);
      const len2 = ab.lengthSq();
      const t = len2 > 0 ? clamp01(center.clone().sub(this.tmpA).dot(ab) / len2) : 0;
      const p = this.tmpA.clone().addScaledVector(ab, t);
      if (p.distanceTo(center) < c.radius * 0.92) return true;
    }
    return false;
  }

  /** Is a point inside any active smoke cloud? */
  smokeAt(p: { x: number; y: number; z: number }): boolean {
    for (const c of this.clouds) {
      if (!c.active) continue;
      const dx = p.x - c.x;
      const dy = p.y - c.y;
      const dz = p.z - c.z;
      if (dx * dx + dy * dy + dz * dz < (c.radius * 0.85) ** 2) return true;
    }
    return false;
  }

  update(dt: number, windX: number, windZ: number): void {
    this.time += dt;
    if (this.flashTimer > 0) {
      this.flashTimer -= dt;
      this.flashLight.intensity = Math.max(0, this.flashLight.intensity * Math.exp(-dt * 14));
    }
    for (const g of this.live) {
      if (!g.active) continue;
      const th = g.def.throwable!;
      if (g.itemType === 'frag') {
        g.fuse -= dt;
        if (g.fuse <= 0) { this.explode(g); continue; }
      } else {
        g.hardCap -= dt;
        if (g.touchedGround) {
          g.fuse -= dt;
          if (g.fuse <= 0) { this.detonateSmoke(g); continue; }
        }
        if (g.hardCap <= 0) { this.detonateSmoke(g); continue; }
      }
      if (!g.rest) {
        // substep so fast grenades cannot tunnel through thin props
        const steps = Math.max(1, Math.ceil(dt / (1 / 180)));
        const sdt = dt / steps;
        for (let s = 0; s < steps && g.active; s++) {
          g.vel.y -= 9.81 * sdt;
          g.mesh.position.addScaledVector(g.vel, sdt);
          g.mesh.rotation.x += g.vel.length() * sdt * 0.7;
          g.mesh.rotation.z += g.vel.x * sdt * 0.5;
          this.collide(g, th.radius);
        }
      }
    }
    // smoke clouds: expand, drift with wind, fade out
    for (let i = this.clouds.length - 1; i >= 0; i--) {
      const c = this.clouds[i];
      c.age += dt;
      const targetR = 5;
      c.radius = Math.min(targetR, c.radius + dt * 2.2);
      c.x += windX * dt * 0.8;
      c.z += windZ * dt * 0.8;
      c.y = this.terrain.height(c.x, c.z) + 1.15;
      const grow = Math.min(1, c.age / 2.5);
      const fade = c.age > c.life - 4 ? Math.max(0, (c.life - c.age) / 4) : 1;
      for (let si = 0; si < c.sprites.length; si++) {
        const spr = c.sprites[si];
        const mat = spr.material as THREE.SpriteMaterial;
        mat.opacity = 0.5 * grow * fade;
        const sc = (1.4 + si * 0.22) * (0.3 + grow * 0.9);
        spr.scale.set(sc, sc * 0.75, 1);
        spr.position.x += windX * dt * 0.5;
        spr.position.z += windZ * dt * 0.5;
        spr.position.y = c.y + (si % 4) * 0.35;
      }
      if (c.age >= c.life) {
        for (const spr of c.sprites) {
          this.scene.remove(spr);
          (spr.material as THREE.Material).dispose();
        }
        c.active = false;
        this.clouds.splice(i, 1);
      }
    }
  }

  private collide(g: LiveGrenade, _radius: number): void {
    const p = g.mesh.position;
    const v = g.vel;
    const ground = this.terrain.height(p.x, p.z) + 0.07;
    if (p.y < ground) {
      p.y = ground;
      if (Math.abs(v.y) > 0.4 || Math.hypot(v.x, v.z) > 1.2) {
        const impactSpeed = Math.abs(v.y);
        v.y = -v.y * 0.42;
        v.x *= 0.72;
        v.z *= 0.72;
        this.bounceSound(g, impactSpeed);
      } else {
        v.y = 0;
      }
      g.touchedGround = true;
      if (Math.hypot(v.x, v.z) < 0.55 && Math.abs(v.y) < 0.9) {
        g.rest = true;
        v.set(0, 0, 0);
      }
    }
    // circle colliders: horizontal push-out
    for (const c of this.circles) {
      const dx = p.x - c.x;
      const dz = p.z - c.z;
      const rr = c.r + 0.09;
      const d2 = dx * dx + dz * dz;
      if (d2 < rr * rr && d2 > 1e-6) {
        const d = Math.sqrt(d2);
        p.x = c.x + (dx / d) * rr;
        p.z = c.z + (dz / d) * rr;
        const nx = dx / d;
        const nz = dz / d;
        const dot = v.x * nx + v.z * nz;
        if (dot < 0) {
          v.x -= 1.6 * dot * nx;
          v.z -= 1.6 * dot * nz;
          this.bounceSound(g, Math.abs(dot));
        }
        g.touchedGround = true;
      }
    }
    // box colliders: expanded AABB push-out on the shallowest XZ axis
    for (const b of this.boxes) {
      const gy = this.terrain.height((b.minX + b.maxX) / 2, (b.minZ + b.maxZ) / 2);
      if (p.y > gy + 5.2) continue;
      const e = 0.09;
      if (p.x > b.minX - e && p.x < b.maxX + e && p.z > b.minZ - e && p.z < b.maxZ + e) {
        const left = Math.abs(p.x - (b.minX - e));
        const right = Math.abs(p.x - (b.maxX + e));
        const near = Math.abs(p.z - (b.minZ - e));
        const far = Math.abs(p.z - (b.maxZ + e));
        const m = Math.min(left, right, near, far);
        if (m === left) { p.x = b.minX - e; v.x = -Math.abs(v.x) * 0.5; }
        else if (m === right) { p.x = b.maxX + e; v.x = Math.abs(v.x) * 0.5; }
        else if (m === near) { p.z = b.minZ - e; v.z = -Math.abs(v.z) * 0.5; }
        else { p.z = b.maxZ + e; v.z = Math.abs(v.z) * 0.5; }
        this.bounceSound(g, 1.2);
        g.touchedGround = true;
      }
    }
    void segmentHitsBox;
  }

  private bounceSound(g: LiveGrenade, speed: number): void {
    if (this.time - g.lastBounceAt < 0.12 || speed < 0.8) return;
    g.lastBounceAt = this.time;
    this.audio.impact('rock', this.distToPlayer(g.mesh.position));
  }
}

function clamp01(v: number): number { return Math.max(0, Math.min(1, v)); }
