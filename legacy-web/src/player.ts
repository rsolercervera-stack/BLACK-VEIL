// First-person controller: WASD + sprint + crouch + jump, terrain and
// platform following, circle/box collision push-out, weaponless ADS-free
// look with head-bob and landing dip, sprint FOV kick, flashlight (L)
// and a free-fly debug mode (F). Footstep events carry the surface so
// the audio module can voice leaves/mud/water/wood differently.

import * as THREE from 'three';
import { Terrain } from './terrain';
import { WORLD } from './config';
import { BoxCollider, CircleCollider, Platform } from './props';
import { clamp } from './noise';

export type SurfaceKind = 'leaves' | 'mud' | 'dirt' | 'water' | 'wood';

export interface PlayerEvents {
  onStep?: (surface: SurfaceKind) => void;
  onBoundHit?: () => void;
}

const EYE_STAND = 1.62;
const EYE_CROUCH = 1.08;
const EYE_PRONE = 0.58;

export class PlayerController {
  camera: THREE.PerspectiveCamera;
  terrain: Terrain;
  circles: CircleCollider[];
  boxes: BoxCollider[];
  platforms: Platform[];
  events: PlayerEvents;

  feet = new THREE.Vector3(8, 0, 458);
  vel = new THREE.Vector3();
  yaw = Math.PI; // rad; 0 faces -Z (north), PI faces +Z (south)
  pitch = 0;
  grounded = false;
  fly = false;
  crouch = false;
  sprinting = false;
  flashlightOn = false;

  private keys = new Set<string>();
  private vy = 0;
  private bobPhase = 0;
  private bobAmp = 0;
  private landDip = 0;
  private prevVy = 0;
  private stepAcc = 0;
  private boundCooldown = 0;
  private flashlight!: THREE.SpotLight;
  private dom: HTMLElement;
  onLockChange: ((locked: boolean) => void) | null = null;

  eyeHeight = EYE_STAND;
  speedNow = 0;

  // --- Phase 4 movement state (lean / prone / slide / stamina) ---
  lean = 0;
  prone = false;
  sliding = false;
  stamina = 1;
  sprintExhausted = false;
  /** Weapon ADS zoom multiplier on FOV (1 = hip). Written by WeaponSystem. */
  adsFovMult = 1;
  /** Weapon movement-speed multiplier (1 = none). Written by WeaponSystem. */
  moveSpeedMult = 1;
  fovBase = 72;
  /** ADS sensitivity multiplier (1 = hip). Written by WeaponSystem. */
  sensMult = 1;
  /** Camera trauma 0..1 (explosions, near misses); decays in update. */
  trauma = 0;
  /** Mouse sensitivity multiplier from settings (Phase F). */
  sensitivityScale = 1;
  /** Public copy of the stride phase for body/leg animation (Phase D). */
  stridePhase = 0;
  private leanCur = 0;
  private slideTimer = 0;
  private staminaDelay = 0;
  private wasCrouch = false;

  constructor(
    camera: THREE.PerspectiveCamera,
    dom: HTMLElement,
    terrain: Terrain,
    circles: CircleCollider[],
    boxes: BoxCollider[],
    platforms: Platform[],
    events: PlayerEvents = {},
  ) {
    this.camera = camera;
    this.dom = dom;
    this.terrain = terrain;
    this.circles = circles;
    this.boxes = boxes;
    this.platforms = platforms;
    this.events = events;
    camera.rotation.order = 'YXZ';

    this.flashlight = new THREE.SpotLight(0xfff2d8, 0, 75, 0.46, 0.55, 1.4);
    this.flashlight.position.set(0.18, -0.14, 0.05);
    const target = new THREE.Object3D();
    target.position.set(0.05, -0.03, -8);
    camera.add(target);
    this.flashlight.target = target;
    camera.add(this.flashlight);

    window.addEventListener('keydown', (ev) => {
      this.keys.add(ev.code);
      if (ev.code === 'Backquote') this.fly = !this.fly; // F is inspect (Phase 5)
      if (ev.code === 'KeyL') {
        this.flashlightOn = !this.flashlightOn;
        this.flashlight.intensity = this.flashlightOn ? 120 : 0;
      }
      if (ev.code === 'KeyX' && !this.fly && this.grounded) {
        this.prone = !this.prone;
      }
      if (['Space', 'ArrowUp', 'ArrowDown'].includes(ev.code)) ev.preventDefault();
    });
    window.addEventListener('keyup', (ev) => this.keys.delete(ev.code));
    window.addEventListener('blur', () => this.keys.clear());
    document.addEventListener('mousemove', (ev) => {
      if (document.pointerLockElement !== this.dom) return;
      const sens = 0.0022 * this.sensMult * this.sensitivityScale;
      this.yaw -= ev.movementX * sens;
      this.pitch -= ev.movementY * sens;
      this.pitch = clamp(this.pitch, -1.45, 1.45);
    });
    document.addEventListener('pointerlockchange', () => {
      const locked = document.pointerLockElement === this.dom;
      if (!locked) this.keys.clear();
      this.onLockChange?.(locked);
    });
  }

  teleport(x: number, z: number, yawDeg: number): void {
    this.feet.set(x, this.groundAt(x, z) + 0.1, z);
    this.vel.set(0, 0, 0);
    this.vy = 0;
    this.yaw = (yawDeg * Math.PI) / 180;
    this.pitch = 0;
    this.prone = false;
    this.sliding = false;
    this.leanCur = 0;
    this.syncCamera(0);
  }

  addTrauma(amount: number): void {
    this.trauma = Math.min(1, this.trauma + Math.max(0, amount));
  }

  yawDeg(): number {
    let d = (this.yaw * 180) / Math.PI;
    d = ((-d) % 360 + 360) % 360;
    return d;
  }

  private groundAt(x: number, z: number): number {
    let g = this.terrain.height(x, z);
    for (const p of this.platforms) {
      if (Math.abs(x - p.x) <= p.halfX && Math.abs(z - p.z) <= p.halfZ) {
        // only stand on the platform when arriving from at/below its top
        if (this.feet.y >= p.topY - 0.9 || this.fly) g = Math.max(g, p.topY);
      }
    }
    return g;
  }

  surfaceAt(x: number, z: number): SurfaceKind {
    const mo = this.terrain.moisture(x, z);
    if (this.terrain.streamDistance(x, z) < 7) return 'water';
    if (this.terrain.lakeDistance(x, z) < WORLD.lake.radius + 3) return 'water';
    for (const p of this.platforms) {
      if (Math.abs(x - p.x) <= p.halfX && Math.abs(z - p.z) <= p.halfZ && Math.abs(this.feet.y - p.topY) < 1.2) {
        return 'wood';
      }
    }
    if (this.terrain.pathDistance(x, z) < 2.6) return 'dirt';
    if (mo > 0.62) return 'mud';
    return 'leaves';
  }

  private collide(pos: THREE.Vector3): void {
    const pr = 0.42;
    for (const c of this.circles) {
      const dx = pos.x - c.x;
      const dz = pos.z - c.z;
      const rr = c.r + pr;
      const d2 = dx * dx + dz * dz;
      if (d2 < rr * rr && d2 > 1e-6) {
        const d = Math.sqrt(d2);
        pos.x = c.x + (dx / d) * rr;
        pos.z = c.z + (dz / d) * rr;
      }
    }
    for (const b of this.boxes) {
      if (pos.x > b.minX - pr && pos.x < b.maxX + pr && pos.z > b.minZ - pr && pos.z < b.maxZ + pr) {
        const left = Math.abs(pos.x - (b.minX - pr));
        const right = Math.abs(pos.x - (b.maxX + pr));
        const near = Math.abs(pos.z - (b.minZ - pr));
        const far = Math.abs(pos.z - (b.maxZ + pr));
        const m = Math.min(left, right, near, far);
        if (m === left) pos.x = b.minX - pr;
        else if (m === right) pos.x = b.maxX + pr;
        else if (m === near) pos.z = b.minZ - pr;
        else pos.z = b.maxZ + pr;
      }
    }
  }

  update(dt: number): void {
    dt = Math.min(dt, 0.05);
    const k = this.keys;
    const fwd = (k.has('KeyW') || k.has('ArrowUp') ? 1 : 0) + (k.has('KeyS') || k.has('ArrowDown') ? -1 : 0);
    const strafe = (k.has('KeyD') || k.has('ArrowRight') ? 1 : 0) + (k.has('KeyA') || k.has('ArrowLeft') ? -1 : 0);
    const wantCrouch = (k.has('ControlLeft') || k.has('ControlRight') || k.has('KeyC')) && !this.fly && !this.prone;
    const crouchPressed = wantCrouch && !this.wasCrouch;
    this.wasCrouch = wantCrouch;
    this.crouch = this.fly ? false : wantCrouch;
    // stamina-gated sprint
    const wantSprint = (k.has('ShiftLeft') || k.has('ShiftRight')) && fwd > 0 && !this.crouch && !this.fly && !this.prone && !this.sliding;
    if (wantSprint && this.stamina > 0.02 && !this.sprintExhausted) {
      this.sprinting = true;
      this.stamina = Math.max(0, this.stamina - dt * 0.22);
      this.staminaDelay = 0.9;
      if (this.stamina <= 0.02) this.sprintExhausted = true;
    } else {
      this.sprinting = false;
      this.staminaDelay -= dt;
      if (this.staminaDelay <= 0) {
        this.stamina = Math.min(1, this.stamina + dt * 0.16);
        if (this.stamina > 0.3) this.sprintExhausted = false;
      }
    }
    if (this.sprinting) this.prone = false;
    // slide: crouch tap while sprinting on the ground
    if (crouchPressed && this.sprinting && this.grounded && !this.fly && !this.prone && !this.sliding) {
      const vl = Math.hypot(this.vel.x, this.vel.z) || 1;
      this.vel.x = (this.vel.x / vl) * 9.5;
      this.vel.z = (this.vel.z / vl) * 9.5;
      this.sliding = true;
      this.slideTimer = 0.55;
      this.sprinting = false;
    }
    if (this.sliding) {
      this.crouch = true;
      this.slideTimer -= dt;
      const sp0 = Math.hypot(this.vel.x, this.vel.z);
      if (sp0 > 0.01) {
        const ns = Math.max(0, sp0 - 11 * dt);
        this.vel.x *= ns / sp0;
        this.vel.z *= ns / sp0;
      }
      if (this.slideTimer <= 0 || Math.hypot(this.vel.x, this.vel.z) < 2.6 || !this.grounded) {
        this.sliding = false;
      }
    }

    const sin = Math.sin(this.yaw);
    const cos = Math.cos(this.yaw);
    // forward (toward -Z rotated by yaw) and right vectors
    const fx = -sin, fz = -cos;
    const rx = cos, rz = -sin;
    let mx = fx * fwd + rx * strafe;
    let mz = fz * fwd + rz * strafe;
    const ml = Math.hypot(mx, mz);
    if (ml > 0) { mx /= ml; mz /= ml; }

    let speed = 4.6;
    if (this.fly) speed = k.has('ShiftLeft') ? 42 : 17;
    else if (this.prone) speed = 1.35;
    else if (this.crouch) speed = 2.1;
    else if (this.sprinting) speed = 8.4;
    if (!this.fly) speed *= this.moveSpeedMult;

    const accel = this.grounded || this.fly ? 14 : 3.2;
    if (!this.sliding) {
      this.vel.x += (mx * speed - this.vel.x) * Math.min(1, accel * dt);
      this.vel.z += (mz * speed - this.vel.z) * Math.min(1, accel * dt);
    }
    this.speedNow = Math.hypot(this.vel.x, this.vel.z);

    const prevY = this.feet.y;
    if (this.fly) {
      const up = (k.has('Space') ? 1 : 0) + (k.has('KeyC') ? -1 : 0);
      this.feet.x += this.vel.x * dt;
      this.feet.z += this.vel.z * dt;
      this.feet.y += up * speed * 0.8 * dt + this.pitch * speed * 0.35 * dt * fwd;
      const g = this.groundAt(this.feet.x, this.feet.z);
      if (this.feet.y < g + 0.4) this.feet.y = g + 0.4;
    } else {
      this.feet.x += this.vel.x * dt;
      this.feet.z += this.vel.z * dt;
      this.vy -= 22 * dt;
      if (k.has('Space') && this.grounded) {
        this.vy = 7.4;
        this.grounded = false;
        this.prone = false;
        this.sliding = false;
      }
      this.feet.y += this.vy * dt;
      const g = this.groundAt(this.feet.x, this.feet.z);
      const wasGrounded = this.grounded;
      if (this.feet.y <= g) {
        if (!wasGrounded && this.prevVy < -3.5) {
          this.landDip = clamp(-this.prevVy * 0.012, 0.04, 0.16);
        }
        this.feet.y = g;
        this.vy = 0;
        this.grounded = true;
      } else {
        this.grounded = this.feet.y - g < 0.05;
      }
    }
    this.prevVy = this.vy;
    void prevY;

    this.collide(this.feet);

    // playable bounds (invisible wall with a nudge back)
    this.boundCooldown -= dt;
    const rr = Math.hypot(this.feet.x, this.feet.z);
    if (rr > WORLD.playableRadius) {
      const s = WORLD.playableRadius / rr;
      this.feet.x *= s;
      this.feet.z *= s;
      if (this.boundCooldown <= 0) {
        this.events.onBoundHit?.();
        this.boundCooldown = 4;
      }
    }

    // eye height easing (crouch)
    const targetEye = this.fly ? EYE_STAND : this.prone ? EYE_PRONE : this.crouch ? EYE_CROUCH : EYE_STAND;
    this.eyeHeight += (targetEye - this.eyeHeight) * Math.min(1, dt * 11);

    // head-bob + footsteps
    const moving = this.speedNow > 0.4 && this.grounded;
    const bobTarget = moving ? (this.prone ? 0.004 : this.crouch ? 0.012 : this.sprinting ? 0.055 : 0.035) : 0;
    this.bobAmp += (bobTarget - this.bobAmp) * Math.min(1, dt * 8);
    if (moving) {
      const strideFreq = this.sprinting ? 2.6 : 1.9;
      const prevPhase = this.bobPhase;
      this.bobPhase += dt * strideFreq * Math.PI * 2 * (this.speedNow / 4.6);
      if (Math.floor(prevPhase / Math.PI) !== Math.floor(this.bobPhase / Math.PI)) {
        this.stepAcc += this.speedNow * 0.42;
        this.events.onStep?.(this.surfaceAt(this.feet.x, this.feet.z));
      }
    }
    this.landDip += (0 - this.landDip) * Math.min(1, dt * 6);
    if (this.trauma > 0) this.trauma = Math.max(0, this.trauma - dt * 0.55);

    this.stridePhase = this.bobPhase;
    void this.stepAcc;
    // lean (Q/E): smooth lateral peek with camera roll
    const leanTarget = this.fly || this.prone || this.sliding ? 0 : (k.has('KeyQ') ? -1 : 0) + (k.has('KeyE') ? 1 : 0);
    this.lean = leanTarget;
    this.leanCur += (leanTarget - this.leanCur) * Math.min(1, dt * 9);
    this.syncCamera(dt);
  }

  private syncCamera(dt: number): void {
    const bobY = Math.sin(this.bobPhase * 2) * this.bobAmp;
    const bobRoll = Math.sin(this.bobPhase) * this.bobAmp * 0.35;
    const rx = Math.cos(this.yaw);
    const rz = -Math.sin(this.yaw);
    const leanOff = this.leanCur * 0.34;
    this.camera.position.set(
      this.feet.x + rx * leanOff,
      this.feet.y + this.eyeHeight + bobY - this.landDip,
      this.feet.z + rz * leanOff,
    );
    let shakePitch = 0;
    let shakeYaw = 0;
    let shakeRoll = 0;
    if (this.trauma > 0.01) {
      const now = performance.now() / 1000;
      const sh = this.trauma * this.trauma;
      shakePitch = Math.sin(now * 47.3) * 0.045 * sh;
      shakeYaw = Math.sin(now * 39.7 + 1.7) * 0.04 * sh;
      shakeRoll = Math.sin(now * 53.1 + 0.6) * 0.05 * sh;
    }
    this.camera.rotation.set(this.pitch + shakePitch, this.yaw + shakeYaw, bobRoll + this.landDip * 0.4 - this.leanCur * 0.085 + shakeRoll);
    // FOV: configurable base with sprint kick (hip only), scaled by weapon ADS zoom
    let targetFov = this.fovBase;
    if (this.sprinting && this.speedNow > 5 && this.adsFovMult > 0.97) targetFov = this.fovBase + 7;
    targetFov *= this.adsFovMult;
    if (Math.abs(this.camera.fov - targetFov) > 0.05) {
      this.camera.fov += (targetFov - this.camera.fov) * Math.min(1, dt * 7 + 0.02);
      this.camera.updateProjectionMatrix();
    }
  }
}
