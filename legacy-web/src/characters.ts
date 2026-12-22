// Phase E (V3) — human character system: shared procedural soldier
// factory (used by the player body and by bots/allies/civilians),
// capsule+box hitbox raycast with named zones, hit reactions, health,
// death by ragdoll collapse and a sangriento toggle (blood particles +
// optional limb separation). Characters are full node hierarchies with
// named bones/groups so models can later be swapped for articulated
// GLBs without touching the AI or the weapon pipeline.

import * as THREE from 'three';
import { HitZone } from './weapons/types';
import { clamp } from './noise';

export interface Hitbox {
  kind: 'box' | 'sphere';
  center: THREE.Vector3;   // local, in character space (feet origin, +Y up)
  half: THREE.Vector3;     // box half extents / sphere radius in x
  zone: HitZone;
}

export interface CharacterVisual {
  root: THREE.Group;
  hips: THREE.Group;
  torso: THREE.Group;
  headGrp: THREE.Group;
  legL: THREE.Group;
  legR: THREE.Group;
  shinL: THREE.Group;
  shinR: THREE.Group;
  armL: THREE.Group;
  armR: THREE.Group;
  gunHolder: THREE.Group;
  headMesh: THREE.Mesh;
  pelvisMesh: THREE.Mesh;
  helmetMesh: THREE.Mesh;
  thighLMesh: THREE.Mesh;
  thighRMesh: THREE.Mesh;
  shinLMesh: THREE.Mesh;
  shinRMesh: THREE.Mesh;
}

export type CharacterRole = 'hostile' | 'ally' | 'civilian';

export interface CharacterOptions {
  uniform?: number;
  vest?: number;
  helmet?: number;
  skin?: number;
  civilian?: boolean;
}

function boxMesh(mat: THREE.Material, w: number, h: number, d: number, x: number, y: number, z: number): THREE.Mesh {
  const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mat);
  m.position.set(x, y, z);
  m.castShadow = true;
  return m;
}

export function buildSoldier(opts: CharacterOptions = {}): CharacterVisual {
  const uniform = new THREE.MeshStandardMaterial({ color: opts.uniform ?? 0x4a5240, roughness: 0.95 });
  const vest = new THREE.MeshStandardMaterial({ color: opts.vest ?? 0x2e332a, roughness: 0.9 });
  const cloth = new THREE.MeshStandardMaterial({ color: (opts.uniform ?? 0x4a5240) + 0x0a0a08, roughness: 1 });
  const boot = new THREE.MeshStandardMaterial({ color: 0x1e1c18, roughness: 0.8 });
  const helmetMat = new THREE.MeshStandardMaterial({ color: opts.helmet ?? 0x3d4436, roughness: 0.7, metalness: 0.15 });
  const skin = new THREE.MeshStandardMaterial({ color: opts.skin ?? 0xc9a17a, roughness: 0.8 });
  const glove = new THREE.MeshStandardMaterial({ color: 0x26281f, roughness: 1 });

  const root = new THREE.Group();
  const hips = new THREE.Group();
  hips.position.y = 0.98;
  root.add(hips);

  const mkLeg = (side: number): { hip: THREE.Group; knee: THREE.Group; thigh: THREE.Mesh; shin: THREE.Mesh } => {
    const hip = new THREE.Group();
    hip.position.set(0.11 * side, 0, 0);
    const thigh = boxMesh(uniform, 0.15, 0.46, 0.17, 0, -0.23, 0);
    hip.add(thigh);
    const knee = new THREE.Group();
    knee.position.set(0, -0.46, 0);
    const shin = boxMesh(cloth, 0.12, 0.42, 0.14, 0, -0.2, 0);
    const bootM = boxMesh(boot, 0.12, 0.09, 0.28, 0, -0.44, -0.06);
    knee.add(shin, bootM);
    hip.add(knee);
    return { hip, knee, thigh, shin };
  };
  const L = mkLeg(-1);
  const R = mkLeg(1);
  hips.add(L.hip, R.hip);
  const pelvisMesh = boxMesh(uniform, 0.34, 0.2, 0.22, 0, 0.08, 0);
  hips.add(pelvisMesh);

  const torso = new THREE.Group();
  torso.add(boxMesh(uniform, 0.42, 0.52, 0.24, 0, 0.28, 0));
  torso.add(boxMesh(vest, 0.44, 0.36, 0.3, 0, 0.26, 0.01));
  torso.add(boxMesh(vest, 0.3, 0.12, 0.31, 0, 0.02, 0));
  hips.add(torso);

  const headGrp = new THREE.Group();
  headGrp.position.set(0, 0.62, 0);
  const headMesh = new THREE.Mesh(new THREE.SphereGeometry(0.115, 12, 10), skin);
  headMesh.position.y = 0.1;
  headMesh.castShadow = true;
  headGrp.add(headMesh);
  let helmetMesh = headMesh;
  if (!opts.civilian) {
    helmetMesh = new THREE.Mesh(new THREE.SphereGeometry(0.135, 12, 8, 0, Math.PI * 2, 0, Math.PI * 0.55), helmetMat);
    helmetMesh.position.y = 0.13;
    helmetMesh.castShadow = true;
    headGrp.add(helmetMesh);
  }
  torso.add(headGrp);

  const mkArm = (side: number): THREE.Group => {
    const sh = new THREE.Group();
    sh.position.set(0.26 * side, 0.48, 0);
    sh.add(boxMesh(uniform, 0.11, 0.34, 0.12, 0, -0.15, 0));
    const fore = new THREE.Group();
    fore.position.set(0, -0.3, 0);
    fore.rotation.x = -1.15;
    fore.add(boxMesh(cloth, 0.1, 0.3, 0.11, 0, -0.13, 0));
    fore.add(boxMesh(glove, 0.1, 0.1, 0.12, 0, -0.3, 0));
    sh.add(fore);
    sh.rotation.x = -0.55;
    sh.rotation.z = side * -0.18;
    return sh;
  };
  const gunHolder = new THREE.Group();
  gunHolder.position.set(0.09, 0.42, -0.34);
  torso.add(gunHolder);

  return {
    root, hips, torso, headGrp,
    legL: L.hip, legR: R.hip, shinL: L.knee, shinR: R.knee,
    armL: mkArm(-1), armR: mkArm(1),
    gunHolder,
    headMesh, pelvisMesh, helmetMesh,
    thighLMesh: L.thigh, thighRMesh: R.thigh, shinLMesh: L.shin, shinRMesh: R.shin,
  };
}

/** Stand hitboxes in character space (feet origin). Crouch/prone scaled by pose. */
export function soldierHitboxes(): Hitbox[] {
  const B = (cx: number, cy: number, cz: number, hx: number, hy: number, hz: number, zone: HitZone): Hitbox =>
    ({ kind: 'box', center: new THREE.Vector3(cx, cy, cz), half: new THREE.Vector3(hx, hy, hz), zone });
  const S = (cx: number, cy: number, cz: number, r: number, zone: HitZone): Hitbox =>
    ({ kind: 'sphere', center: new THREE.Vector3(cx, cy, cz), half: new THREE.Vector3(r, r, r), zone });
  return [
    S(0, 1.68, 0, 0.16, 'head'),
    B(0, 1.38, 0, 0.21, 0.17, 0.13, 'chest'),
    B(0, 1.12, 0, 0.2, 0.13, 0.12, 'abdomen'),
    B(0, 0.92, 0, 0.17, 0.1, 0.11, 'abdomen'),
    B(-0.27, 1.32, -0.05, 0.07, 0.24, 0.08, 'armL'),
    B(0.27, 1.32, -0.05, 0.07, 0.24, 0.08, 'armR'),
    B(-0.27, 1.05, -0.2, 0.06, 0.16, 0.07, 'armL'),
    B(0.27, 1.05, -0.2, 0.06, 0.16, 0.07, 'armR'),
    B(-0.11, 0.72, 0, 0.09, 0.24, 0.1, 'legL'),
    B(0.11, 0.72, 0, 0.09, 0.24, 0.1, 'legR'),
    B(-0.11, 0.26, 0, 0.07, 0.22, 0.08, 'legL'),
    B(0.11, 0.26, 0, 0.07, 0.22, 0.08, 'legR'),
    B(-0.11, 0.05, -0.05, 0.07, 0.06, 0.13, 'footL'),
    B(0.11, 0.05, -0.05, 0.07, 0.06, 0.13, 'footR'),
  ];
}

/** Closest hit along a ray against world-space boxes (slab test). */
export function raycastHitboxes(
  hitboxes: Hitbox[],
  origin: THREE.Vector3,
  dir: THREE.Vector3,
  maxDist: number,
  worldM: THREE.Matrix4,
): { dist: number; zone: HitZone; point: THREE.Vector3 } | null {
  const inv = new THREE.Matrix4().copy(worldM).invert();
  const o = origin.clone().applyMatrix4(inv);
  const d = dir.clone().transformDirection(inv);
  let best: { dist: number; zone: HitZone; point: THREE.Vector3 } | null = null;
  for (const hb of hitboxes) {
    if (hb.kind === 'sphere') {
      const oc = o.clone().sub(hb.center);
      const b = oc.dot(d);
      const c = oc.lengthSq() - hb.half.x * hb.half.x;
      const disc = b * b - c;
      if (disc < 0) continue;
      const t = -b - Math.sqrt(disc);
      if (t < 0 || t > maxDist) continue;
      if (!best || t < best.dist) {
        best = { dist: t, zone: hb.zone, point: origin.clone().addScaledVector(dir, t) };
      }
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
      const t = tmin;
      if (t < 0 || t > maxDist) continue;
      if (!best || t < best.dist) {
        best = { dist: t, zone: hb.zone, point: origin.clone().addScaledVector(dir, t) };
      }
    }
  }
  return best;
}

export class Character {
  id: string;
  role: CharacterRole;
  visual: CharacterVisual;
  hitboxes: Hitbox[];
  health = 100;
  alive = true;
  /** contact shadow blob (cheap, always grounded) */
  blob: THREE.Mesh;
  /** Optional pooled blood particle system (created lazily, Phase E). */
  blood?: THREE.Points;
  // pose/animation state
  yaw = 0;
  pitch = 0;
  crouchAmount = 0;
  proneAmount = 0;
  stridePhase = 0;
  ragdoll = false;
  private ragdollT = 0;
  private hitFlash = 0;
  private stagger = 0;
  private baseMats: THREE.MeshStandardMaterial[] = [];
  private bloodVel: Float32Array | null = null;
  private bloodLife = 0;
  // dismemberment (sangriento toggle): limbs that can separate
  private limbMeshes: { mesh: THREE.Mesh; parent: THREE.Object3D; pos: THREE.Vector3; flying: boolean }[] = [];

  constructor(id: string, role: CharacterRole, scene: THREE.Scene, opts: CharacterOptions = {}) {
    this.id = id;
    this.role = role;
    this.visual = buildSoldier(opts);
    this.hitboxes = soldierHitboxes();
    scene.add(this.visual.root);
    // contact blob
    const blobGeo = new THREE.CircleGeometry(0.45, 16);
    const blobMat = new THREE.MeshBasicMaterial({ color: 0x000000, transparent: true, opacity: 0.38, depthWrite: false });
    this.blob = new THREE.Mesh(blobGeo, blobMat);
    this.blob.rotation.x = -Math.PI / 2;
    this.blob.renderOrder = 1;
    scene.add(this.blob);
    // remember base materials for hit-flash tint restore
    this.visual.root.traverse((o) => {
      if (o instanceof THREE.Mesh) {
        const m = o.material as THREE.MeshStandardMaterial;
        m.userData.baseColor = (m.color.clone() as THREE.Color);
        this.baseMats.push(m);
      }
    });
    this.limbMeshes = [
      { mesh: this.visual.thighLMesh, parent: this.visual.legL, pos: this.visual.thighLMesh.position.clone(), flying: false },
      { mesh: this.visual.thighRMesh, parent: this.visual.legR, pos: this.visual.thighRMesh.position.clone(), flying: false },
      { mesh: this.visual.shinLMesh, parent: this.visual.shinL, pos: this.visual.shinLMesh.position.clone(), flying: false },
      { mesh: this.visual.shinRMesh, parent: this.visual.shinR, pos: this.visual.shinRMesh.position.clone(), flying: false },
    ];
  }

  get position(): THREE.Vector3 { return this.visual.root.position; }

  /** Crouch/prone-scaled copy of the base hitboxes for raycasts. */
  scaledHitboxes(): Hitbox[] {
    const sy = 1 - this.crouchAmount * 0.3 - this.proneAmount * 0.55;
    // prone rotates the boxes to horizontal via the hips rotation applied
    // to the root matrix update; approximating with squash is enough for
    // the campaign's cover gameplay (crouch behind sandbags ~ knee height).
    return this.hitboxes.map((hb) => ({
      kind: hb.kind,
      center: new THREE.Vector3(hb.center.x, hb.center.y * sy, hb.center.z),
      half: new THREE.Vector3(hb.half.x, hb.half.y * sy, hb.half.z),
      zone: hb.zone,
    }));
  }

  worldMatrix(): THREE.Matrix4 { return this.visual.root.matrixWorld; }

  applyDamage(dmg: number, zone: HitZone): boolean {
    if (!this.alive) return false;
    this.health -= dmg;
    this.hitFlash = 1;
    this.stagger = Math.min(1, this.stagger + dmg / 90);
    if (zone === 'head' || zone.startsWith('leg') || zone.startsWith('foot')) {
      this.stagger = Math.min(1, this.stagger + 0.25);
    }
    if (this.health <= 0) {
      this.alive = false;
      this.ragdoll = true;
      this.ragdollT = 0;
      return true; // died
    }
    return false;
  }

  /** Sangriento+: blood burst (+ limb separation on lethal leg hits). */
  spawnBlood(point: THREE.Vector3, enabled: boolean, gore: boolean): void {
    if (!enabled) return;
    const N = 60;
    if (!this.blood) {
      const geo = new THREE.BufferGeometry();
      geo.setAttribute('position', new THREE.BufferAttribute(new Float32Array(N * 3), 3));
      const mat = new THREE.PointsMaterial({ color: 0x8a0f0f, size: 0.09, transparent: true, opacity: 0.95, depthWrite: false });
      this.blood = new THREE.Points(geo, mat);
      this.blood.frustumCulled = false;
      this.visual.root.parent?.add(this.blood);
    }
    const pos = this.blood.geometry.attributes.position as THREE.BufferAttribute;
    if (!this.bloodVel) this.bloodVel = new Float32Array(N * 3);
    for (let i = 0; i < N; i++) {
      pos.setXYZ(i, point.x, point.y, point.z);
      this.bloodVel[i * 3] = (Math.random() - 0.5) * 3;
      this.bloodVel[i * 3 + 1] = Math.random() * 2.5;
      this.bloodVel[i * 3 + 2] = (Math.random() - 0.5) * 3;
    }
    pos.needsUpdate = true;
    this.bloodLife = 0.7;
    this.blood.visible = true;
    if (gore && !this.alive) {
      for (const limb of this.limbMeshes) {
        if (limb.flying) continue;
        const wp = new THREE.Vector3();
        limb.mesh.getWorldPosition(wp);
        limb.parent.remove(limb.mesh);
        this.visual.root.attach(limb.mesh); // note: keeps world transform
        limb.mesh.position.copy(wp).sub(this.visual.root.position);
        limb.flying = true;
      }
    }
  }

  update(dt: number, groundY: (x: number, z: number) => number, speed: number): void {
    const root = this.visual.root;
    root.rotation.set(0, this.yaw, 0);
    if (!this.ragdoll) {
      // standing/walking pose
      const targetHipH = 0.98 - this.crouchAmount * 0.32 - this.proneAmount * 0.68;
      this.visual.hips.position.y = targetHipH;
      this.visual.hips.rotation.x = this.proneAmount * -1.35 + this.crouchAmount * 0.35;
      const swingAmp = clamp(speed / 5, 0, 1);
      const ph = this.stridePhase;
      if (this.proneAmount > 0.5) {
        this.visual.legL.rotation.x = 1.35 + Math.sin(ph) * 0.08 * swingAmp;
        this.visual.legR.rotation.x = 1.35 + Math.sin(ph + Math.PI) * 0.08 * swingAmp;
        this.visual.shinL.rotation.x = 0.12;
        this.visual.shinR.rotation.x = 0.12;
      } else {
        const swing = Math.sin(ph) * 0.62 * swingAmp;
        const crouchThigh = this.crouchAmount * 1.15;
        this.visual.legL.rotation.x = swing - crouchThigh + 0.06;
        this.visual.legR.rotation.x = -swing - crouchThigh + 0.06;
        this.visual.shinL.rotation.x = Math.max(0, -Math.sin(ph - 0.6)) * 0.7 * swingAmp + this.crouchAmount * 1.25;
        this.visual.shinR.rotation.x = Math.max(0, -Math.sin(ph + Math.PI - 0.6)) * 0.7 * swingAmp + this.crouchAmount * 1.25;
      }
      this.visual.torso.rotation.x = this.crouchAmount * 0.3 + swingAmp * 0.06 + this.stagger * 0.22;
      this.visual.torso.rotation.z = this.stagger * 0.18 * Math.sin(this.hitFlash * 6);
      this.visual.headGrp.rotation.x = -this.pitch * 0.85 - 0.08;
      this.visual.gunHolder.rotation.x = this.pitch * 0.92;
      this.visual.armL.rotation.x = -0.55 - this.pitch * 0.55 + this.stagger * 0.4;
      this.visual.armR.rotation.x = -0.55 - this.pitch * 0.55 + this.stagger * 0.4;
      this.stagger *= Math.max(0, 1 - dt * 3.2);
    } else {
      // ragdoll collapse: hips drop, body pitches to the ground over ~0.45 s,
      // limbs splay procedurally (Rapier rigid-body ragdoll is an upgrade
      // path — see docs; this pass keeps the pipeline simple and robust).
      this.ragdollT += dt;
      const k = clamp(this.ragdollT / 0.45, 0, 1);
      const ease = 1 - (1 - k) * (1 - k);
      this.visual.hips.position.y = 0.98 - ease * 0.75;
      this.visual.hips.rotation.x = -ease * 1.45;
      this.visual.legL.rotation.x = ease * (0.9 + Math.sin(this.id.length) * 0.2);
      this.visual.legR.rotation.x = ease * -0.7;
      this.visual.shinL.rotation.x = ease * 0.9;
      this.visual.shinR.rotation.x = ease * 1.6;
      this.visual.armL.rotation.x = -0.55 + ease * 1.9;
      this.visual.armR.rotation.x = -0.55 - ease * 1.7;
      this.visual.armL.rotation.z = 0.5 * ease;
      this.visual.armR.rotation.z = -0.5 * ease;
      this.visual.torso.rotation.x = ease * 0.4;
      void groundY;
    }
    // blob follows ground
    const gy = groundY(root.position.x, root.position.z);
    this.blob.position.set(root.position.x, gy + 0.05, root.position.z);
    this.blob.visible = !this.ragdoll || this.ragdollT < 1.2;
    // hit flash -> emissive red pulse (materials are per-character clones)
    if (this.hitFlash > 0) {
      this.hitFlash = Math.max(0, this.hitFlash - dt * 2.2);
      const f = this.hitFlash;
      for (const m of this.baseMats) {
        const base = m.userData.baseColor as THREE.Color;
        m.color.copy(base).lerp(new THREE.Color(0xff2222), f * 0.55);
      }
    }
    // blood sim
    if (this.blood && this.bloodLife > 0) {
      this.bloodLife -= dt;
      const pos = this.blood.geometry.attributes.position as THREE.BufferAttribute;
      const vel = this.bloodVel!;
      for (let i = 0; i < 60; i++) {
        vel[i * 3 + 1] -= 9.8 * dt;
        pos.setXYZ(i,
          pos.getX(i) + vel[i * 3] * dt,
          Math.max(gy + 0.02, pos.getY(i) + vel[i * 3 + 1] * dt),
          pos.getZ(i) + vel[i * 3] * dt);
      }
      pos.needsUpdate = true;
      if (this.bloodLife <= 0) this.blood.visible = false;
    }
  }
}
