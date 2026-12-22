// Phase E (V3) — bots: perception (sight cone + hearing radius), a
// simple state AI (idle/patrol/alert2/engage/search) shared by hostiles
// and allied squad members, pathing that steers on the heightfield
// (avoiding prop circles), and shooting through the SAME weapon
// pipeline the player uses: bots aim with spread and damage falloff and
// their hits resolve against the player (trauma + damage hook) and
// against other characters via the WeaponSystem victim raycast bus.
// Damage is computed with the real ballistics functions; the enemy
// weapon defs are data (config/enemies.json), not magic numbers.

import * as THREE from 'three';
import { Terrain } from './terrain';
import { Character } from './characters';
import { VictimHit } from './weapons';
import { damageAt, zoneMultiplier } from './weapons/ballistics';
import { HitZone } from './weapons/types';
import { clamp, mulberry32 } from './noise';
import { WeaponDef } from './weapons/types';
import enemiesJson from './config/enemies.json';

export interface EnemyDef {
  id: string;
  displayName: string;
  weaponId: string;
  accuracy: number;       // 0..1 -> spread degrees at 50 m
  reactionTime: number;   // s before first shot after first sighting
  burstInterval: number;  // s between bursts
  burstCount: number;
  shotInterval: number;   // s inside a burst
  aggroRange: number;     // first-sight distance cap (fov + LOS)
  hearRange: number;
  speedWalk: number;
  speedRun: number;
  awareness: number;      // awareness gain rate when partially seen
  health: number;
  damageScale: number;    // multiplier on weapon damage vs player
}

const DEFS = enemiesJson as unknown as Record<string, EnemyDef>;

export type BotState = 'idle' | 'patrol' | 'alert' | 'engage' | 'search';

export interface BotOptions {
  role: 'hostile' | 'ally';
  /** Enemy profile key in config/enemies.json (stats/AI), not the weapon. */
  enemyId: string;
  x: number;
  z: number;
  yaw: number;
  /** The bot's weapon def (same JSON schema as the player inventory). */
  weaponDef: WeaponDef;
  /** Optional patrol waypoints (world coords). */
  patrol?: Array<{ x: number; z: number }>;
  characterOpts?: { uniform?: number; vest?: number; helmet?: number; skin?: number };
  initialState?: BotState;
}

const _v1 = new THREE.Vector3();
const _v2 = new THREE.Vector3();
const _v3 = new THREE.Vector3();

function wrapAngle(a: number): number {
  while (a > Math.PI) a -= Math.PI * 2;
  while (a < -Math.PI) a += Math.PI * 2;
  return a;
}

export class Bot {
  character: Character;
  role: 'hostile' | 'ally';
  def: EnemyDef;
  state: BotState = 'idle';
  awareness = 0; // 0..1 (alertness meter for HUD marker)
  targetId: string | null = null;
  private targetPos = new THREE.Vector3();
  private targetVel = new THREE.Vector3();
  private seen = false;
  private sightTimer = 0;
  private burstTimer = 0;
  private shotTimer = 0;
  private burstLeft = 0;
  private route: Array<{ x: number; z: number }> = [];
  private routeIdx = 0;
  private waitTimer = 0;
  private rand: () => number;
  private lastKnown = new THREE.Vector3();
  private lastSeenAge = 99;
  private moving = false;
  private speedNow = 0;
  private weaponDef: WeaponDef | null = null;
  private strafeDir = 1;
  private strafeTimer = 0;

  // callbacks wired by the controller (main)
  onShoot: ((bot: Bot, from: THREE.Vector3, hit: boolean, dist: number) => void) | null = null;

  constructor(scene: THREE.Scene, opts: BotOptions) {
    this.role = opts.role;
    this.def = DEFS[opts.enemyId] ?? Object.values(DEFS)[0]!;
    this.character = new Character(`bot-${opts.role}-${Math.floor(opts.x)}-${Math.floor(opts.z)}`, opts.role, scene, opts.characterOpts ?? {});
    this.character.health = this.def.health;
    this.character.position.set(opts.x, 0, opts.z);
    this.character.yaw = opts.yaw;
    this.route = (opts.patrol ?? []).map((p) => ({ x: p.x, z: p.z }));
    this.state = opts.initialState ?? (this.route.length >= 2 ? 'patrol' : 'idle');
    this.rand = mulberry32((opts.x * 131 + opts.z * 977 + 7) | 0);
    this.lastKnown.copy(this.character.position);
    this.weaponDef = opts.weaponDef;
  }

  get id(): string { return this.character.id; }
  get visual(): Character['visual'] { return this.character.visual; }
  get position(): THREE.Vector3 { return this.character.position; }

  /** Yaw that faces a world point (our model faces -Z at yaw 0). */
  static yawTo(from: THREE.Vector3, to: THREE.Vector3): number {
    return Math.atan2(-(to.x - from.x), -(to.z - from.z));
  }

  update(
    dt: number,
    terrain: Terrain,
    playerPos: THREE.Vector3,
    playerAlive: boolean,
    othersMask: (from: THREE.Vector3, to: THREE.Vector3, self: Bot) => boolean,
    damagePlayer: (dmg: number, zone: HitZone, fromPoint: THREE.Vector3) => void,
    playerSpeed: number,
    noiseEvents: { pos: THREE.Vector3; radius: number }[],
  ): void {
    const ch = this.character;
    const pos = ch.position;
    pos.y = terrain.height(pos.x, pos.z);
    const toPlayer = _v1.copy(playerPos).sub(pos);
    const distP = toPlayer.length();
    const eye = _v2.set(pos.x, pos.y + 1.62 - ch.crouchAmount * 0.4, pos.z);
    const pEye = _v3.copy(playerPos); pEye.y += 1.3;
    // facing vector (yaw around Y, model faces -Z)
    const fx = -Math.sin(ch.yaw);
    const fz = -Math.cos(ch.yaw);
    const dotF = distP > 0.01 ? (toPlayer.x * fx + toPlayer.z * fz) / distP : 1;
    const inFov = dotF > 0.32; // ~71 deg half-angle
    const eyeDelta = Math.abs(pEye.y - eye.y);

    // --- perception -------------------------------------------------
    let visible = false;
    if (playerAlive && distP < this.def.aggroRange) {
      const fovOk = distP < 6 || inFov;
      // light occlusion: if the player is far below/above the eye line
      // and far away, treat as hidden by terrain fold
      const terrainBlocked = eyeDelta > 4.5 && distP > 25 && !this.lineOfSight(terrain, eye, pEye);
      if (fovOk && !terrainBlocked) {
        visible = true;
        // crouching behind cover blocks sight at range
        if (distP > 14 && ch.crouchAmount < 0.5 && playerPos.y < eye.y - 1.4) visible = false;
      }
    }
    // hearing: gunshots / loud player movement
    let heard = false;
    for (const n of noiseEvents) {
      if (n.pos.distanceTo(pos) < n.radius * 0.8) { heard = true; break; }
    }
    if (distP < 7 && playerSpeed > 3.2) heard = true;

    // awareness
    if (visible) {
      this.awareness = Math.min(1, this.awareness + dt * (0.5 + (1 - distP / this.def.aggroRange)) * this.def.awareness);
      this.lastSeenAge = 0;
      this.lastKnown.copy(playerPos);
    } else {
      this.awareness = Math.max(0, this.awareness - dt * 0.12);
      this.lastSeenAge += dt;
      if (heard) this.awareness = Math.max(this.awareness, 0.45);
    }

    // --- state machine ----------------------------------------------
    this.moving = false;
    this.speedNow = 0;
    if (!ch.alive) {
      this.state = 'idle';
    } else if (this.state === 'patrol' || this.state === 'idle') {
      if (visible && this.awareness > 0.55) { this.state = 'engage'; this.sightTimer = 0; }
      else if (heard || this.awareness > 0.25) { this.state = 'alert'; this.waitTimer = 0; }
      else if (this.route.length >= 2) this.state = 'patrol';
    } else if (this.state === 'alert') {
      if (visible && this.awareness > 0.55) { this.state = 'engage'; this.sightTimer = 0; }
      else if (this.awareness < 0.1 && this.lastSeenAge > 4) this.state = this.route.length >= 2 ? 'patrol' : 'idle';
    } else if (this.state === 'engage') {
      if (this.lastSeenAge > 4) this.state = 'search';
      if (!playerAlive) this.state = 'search';
    } else if (this.state === 'search') {
      if (visible && this.awareness > 0.55) { this.state = 'engage'; this.sightTimer = 0; }
      else if (this.lastSeenAge > 12) this.state = this.route.length >= 2 ? 'patrol' : 'idle';
    }

    // --- movement -----------------------------------------------------
    let moveTarget: THREE.Vector3 | null = null;
    let speed = 0;
    let faceTarget: THREE.Vector3 | null = null;
    if (ch.alive) {
      if (this.state === 'patrol' && this.route.length >= 2) {
        const wp = this.route[this.routeIdx] ?? { x: pos.x, z: pos.z };
        _v1.set(wp.x, 0, wp.z);
        moveTarget = _v1;
        speed = this.def.speedWalk;
        const d = Math.hypot(wp.x - pos.x, wp.z - pos.z);
        if (d < 2.2) {
          this.routeIdx = (this.routeIdx + 1) % this.route.length;
          this.waitTimer = 1.5 + this.rand() * 2;
          speed = 0;
        }
        if (this.waitTimer > 0) { this.waitTimer -= dt; moveTarget = null; faceTarget = _v1.clone(); }
      } else if (this.state === 'alert') {
        faceTarget = this.lastKnown;
        speed = 0;
      } else if (this.state === 'engage') {
        this.sightTimer += dt;
        faceTarget = playerAlive ? playerPos : this.lastKnown;
        // strafe / advance: close to 18m then strafe sideways
        const desired = 16;
        if (distP > desired + 3) moveTarget = playerPos;
        else {
          this.strafeTimer -= dt;
          if (this.strafeTimer <= 0) { this.strafeDir = this.rand() < 0.5 ? -1 : 1; this.strafeTimer = 1.2 + this.rand() * 1.6; }
          _v2.set(pos.x - Math.cos(ch.yaw) * this.strafeDir * 6, 0, pos.z + Math.sin(ch.yaw) * this.strafeDir * 6);
          moveTarget = _v2;
        }
        speed = this.role === 'hostile' ? this.def.speedRun : this.def.speedWalk;
      } else if (this.state === 'search') {
        moveTarget = this.lastKnown;
        speed = this.def.speedWalk;
        faceTarget = moveTarget;
        if (Math.hypot(this.lastKnown.x - pos.x, this.lastKnown.z - pos.z) < 1.8) {
          // look around at the last known point
          ch.yaw += Math.sin(this.lastSeenAge * 0.7) * 0.7 * dt;
          speed = 0; moveTarget = null;
        }
      } else {
        faceTarget = _v1.set(pos.x - Math.sin(ch.yaw), 0, pos.z - Math.cos(ch.yaw));
      }
      if (moveTarget) {
        const dx = moveTarget.x - pos.x;
        const dz = moveTarget.z - pos.z;
        const d = Math.hypot(dx, dz);
        if (d > 0.05) {
          const vyaw = Bot.yawTo(pos, moveTarget);
          ch.yaw += wrapAngle(vyaw - ch.yaw) * Math.min(1, dt * 4);
          const vx = dx / d * speed;
          const vz = dz / d * speed;
          pos.x += vx * dt;
          pos.z += vz * dt;
          this.moving = true;
          this.speedNow = speed;
          ch.stridePhase += dt * speed * 1.35;
          if (faceTarget === null) faceTarget = moveTarget;
        }
      }
      if (faceTarget && faceTarget !== moveTarget) {
        const tyaw = Bot.yawTo(pos, faceTarget);
        ch.yaw += wrapAngle(tyaw - ch.yaw) * Math.min(1, dt * 5);
      }
      // keep inside the playable area
      pos.x = clamp(pos.x, -545, 545);
      pos.z = clamp(pos.z, -545, 545);
      pos.y = terrain.height(pos.x, pos.z);
    }

    // crouch when engaging at mid range
    const crouchTarget = this.state === 'engage' && distP < 40 && distP > 10 ? 0.85 : 0;
    ch.crouchAmount += (crouchTarget - ch.crouchAmount) * Math.min(1, dt * 4);

    // --- shooting -------------------------------------------------------
    if (ch.alive && this.state === 'engage' && visible && this.sightTimer > this.def.reactionTime && playerAlive) {
      this.shoot(dt, terrain, playerPos, othersMask, damagePlayer);
    } else {
      this.burstTimer = Math.max(0, this.burstTimer - dt);
      this.burstLeft = 0;
    }

    ch.update(dt, (x, z) => terrain.height(x, z), this.moving ? this.speedNow : 0);
    void eyeDelta;
  }

  private lineOfSight(terrain: Terrain, a: THREE.Vector3, b: THREE.Vector3): boolean {
    const steps = 14;
    for (let i = 1; i < steps; i++) {
      const t = i / steps;
      const x = a.x + (b.x - a.x) * t;
      const z = a.z + (b.z - a.z) * t;
      const y = a.y + (b.y - a.y) * t;
      if (terrain.height(x, z) > y) return false;
    }
    return true;
  }

  private shoot(
    dt: number,
    _terrain: Terrain,
    playerPos: THREE.Vector3,
    othersMask: (from: THREE.Vector3, to: THREE.Vector3, self: Bot) => boolean,
    damagePlayer: (dmg: number, zone: HitZone, fromPoint: THREE.Vector3) => void,
  ): void {
    const ch = this.character;
    this.shotTimer -= dt;
    if (this.burstLeft <= 0) {
      this.burstTimer -= dt;
      if (this.burstTimer <= 0) {
        this.burstLeft = this.def.burstCount;
        this.shotTimer = 0;
      } else return;
    }
    if (this.shotTimer > 0) return;
    this.shotTimer = this.def.shotInterval;
    this.burstLeft--;
    if (this.burstLeft <= 0) this.burstTimer = this.def.burstInterval;

    const from = _v1.set(ch.position.x, ch.position.y + 1.45 - ch.crouchAmount * 0.3, ch.position.z);
    const to = _v2.copy(playerPos); to.y += 1.25;
    const dist = from.distanceTo(to);
    // spread: accuracy 1 = tight, 0 = wild; scales with distance
    const baseDeg = (1 - this.def.accuracy) * 3.2 + 0.25;
    const spreadDeg = baseDeg * (0.6 + dist / 60);
    const dir = new THREE.Vector3().subVectors(to, from).normalize();
    // apply random cone perturbation
    const r = () => (this.rand() - 0.5) * 2;
    const spreadRad = (spreadDeg * Math.PI) / 180;
    dir.x += r() * spreadRad;
    dir.y += r() * spreadRad * 0.7;
    dir.z += r() * spreadRad;
    dir.normalize();
    const end = new THREE.Vector3().copy(from).addScaledVector(dir, dist + 4);
    const blocked = othersMask(from, end, this);
    let hit = false;
    let zone: HitZone = 'chest';
    // hit test: perpendicular distance from player center line
    const toEnd = end.clone().sub(from);
    const playerVec = new THREE.Vector3().subVectors(new THREE.Vector3(playerPos.x, playerPos.y + 1.25, playerPos.z), from);
    const tAlong = playerVec.dot(toEnd.clone().normalize());
    const closest = from.clone().addScaledVector(toEnd.clone().normalize(), tAlong);
    const perp = new THREE.Vector3().subVectors(new THREE.Vector3(playerPos.x, playerPos.y + 1.25, playerPos.z), closest).length();
    const radius = 0.42;
    if (perp < radius && tAlong > 0 && tAlong < dist + 1) {
      hit = true;
      const relY = clamp((playerPos.y + 1.25 + (perp * (this.rand() - 0.5))) - playerPos.y, 0, 1.7);
      zone = relY > 1.45 ? 'head' : relY > 1.05 ? 'chest' : relY > 0.8 ? 'abdomen' : relY > 0.35 ? 'abdomen' : 'legL';
    }
    if (hit && !blocked) {
      const def = this.weaponDefOf();
      const dmg = def ? damageAt(def.damage.profile, dist) * zoneMultiplier(def, zone) * this.def.damageScale : 12;
      damagePlayer(dmg, zone, from.clone());
      this.onShoot?.(this, from.clone(), true, dist);
    } else {
      this.onShoot?.(this, from.clone(), false, dist);
    }
  }

  private weaponDefOf(): WeaponDef | null { return this.weaponDef; }

  setWeaponDef(def: WeaponDef): void { this.weaponDef = def; }

  /** Raycast helper used by the controller: does a segment hit this bot? */
  raycast(origin: THREE.Vector3, dir: THREE.Vector3, maxDist: number): VictimHit | null {
    const ch = this.character;
    if (!ch.alive) return null;
    const inv = new THREE.Matrix4().copy(ch.worldMatrix()).invert();
    const o = origin.clone().applyMatrix4(inv);
    const d = dir.clone().transformDirection(inv);
    const boxes = ch.scaledHitboxes();
    let best: { t: number; zone: HitZone } | null = null;
    for (const hb of boxes) {
      if (hb.kind === 'sphere') {
        const oc = o.clone().sub(hb.center);
        const b = oc.dot(d);
        const c = oc.lengthSq() - hb.half.x * hb.half.x;
        const disc = b * b - c;
        if (disc < 0) continue;
        const t = -b - Math.sqrt(disc);
        if (t < 0 || t > maxDist) continue;
        if (!best || t < best.t) best = { t, zone: hb.zone };
      } else {
        const min = hb.center.clone().sub(hb.half);
        const max = hb.center.clone().add(hb.half);
        let tmin = 0;
        let tmax = maxDist;
        let ok = true;
        for (const ax of ['x', 'y', 'z'] as const) {
          if (Math.abs(d[ax]) < 1e-8) {
            if (o[ax] < min[ax] || o[ax] > max[ax]) { ok = false; break; }
          } else {
            let t1 = (min[ax] - o[ax]) / d[ax];
            let t2 = (max[ax] - o[ax]) / d[ax];
            if (t1 > t2) { const tmp = t1; t1 = t2; t2 = tmp; }
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
            if (tmin > tmax) { ok = false; break; }
          }
        }
        if (!ok) continue;
        if (tmin < 0 || tmin > maxDist) continue;
        if (!best || tmin < best.t) best = { t: tmin, zone: hb.zone };
      }
    }
    if (!best) return null;
    const point = origin.clone().addScaledVector(dir, best.t);
    const normal = dir.clone().negate();
    return { dist: best.t, zone: best.zone, victimId: ch.id, point, normal };
  }
}
