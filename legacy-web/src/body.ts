// Phase D — visible player body: procedural soldier (legs/torso/head,
// two-segment legs with knee bend, boots, vest, helmet) driven by the
// PlayerController state. In first person only legs + lower torso show
// (looking down); in third person the full body + a clone of the
// current weapon viewmodel aims with the player. Foot plants settle to
// the terrain height under each foot (simple procedural IK: leg swing
// amplitude fades near ground contact, body height follows feet.y which
// the controller already grounds on the heightfield/platforms).

import * as THREE from 'three';
import { Terrain } from './terrain';
import { PlayerController } from './player';
import { clamp } from './noise';

const MATS = {
  uniform: new THREE.MeshStandardMaterial({ color: 0x4a5240, roughness: 0.95 }),
  vest: new THREE.MeshStandardMaterial({ color: 0x2e332a, roughness: 0.9 }),
  cloth: new THREE.MeshStandardMaterial({ color: 0x5a6152, roughness: 1 }),
  boot: new THREE.MeshStandardMaterial({ color: 0x1e1c18, roughness: 0.8 }),
  helmet: new THREE.MeshStandardMaterial({ color: 0x3d4436, roughness: 0.7, metalness: 0.15 }),
  skin: new THREE.MeshStandardMaterial({ color: 0xc9a17a, roughness: 0.8 }),
  glove: new THREE.MeshStandardMaterial({ color: 0x26281f, roughness: 1 }),
};

function box(mat: THREE.Material, w: number, h: number, d: number, x: number, y: number, z: number): THREE.Mesh {
  const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mat);
  m.position.set(x, y, z);
  m.castShadow = true;
  return m;
}

export class PlayerBody {
  group = new THREE.Group();
  private terrain: Terrain;
  private legL: THREE.Group;
  private legR: THREE.Group;
  private shinL: THREE.Group;
  private shinR: THREE.Group;
  private torso = new THREE.Group();
  private headGrp = new THREE.Group();
  private armL: THREE.Group;
  private armR: THREE.Group;
  private gunHolder = new THREE.Group();
  private hips = new THREE.Group();
  private gunClone: THREE.Group | null = null;
  private poseCrouch = 0;
  private poseProne = 0;
  private swingAmp = 0;

  constructor(scene: THREE.Scene, terrain: Terrain) {
    this.terrain = terrain;

    // legs: hip pivot -> thigh -> knee pivot -> shin + boot
    const mkLeg = (side: number): { hip: THREE.Group; knee: THREE.Group } => {
      const hip = new THREE.Group();
      hip.position.set(0.11 * side, 0, 0);
      hip.add(box(MATS.uniform, 0.15, 0.46, 0.17, 0, -0.23, 0));
      const knee = new THREE.Group();
      knee.position.set(0, -0.46, 0);
      knee.add(box(MATS.cloth, 0.12, 0.42, 0.14, 0, -0.2, 0));
      knee.add(box(MATS.boot, 0.12, 0.09, 0.28, 0, -0.44, -0.06));
      hip.add(knee);
      return { hip, knee };
    };
    const L = mkLeg(-1);
    const R = mkLeg(1);
    this.legL = L.hip; this.shinL = L.knee;
    this.legR = R.hip; this.shinR = R.knee;
    this.hips.add(this.legL, this.legR);
    this.hips.add(box(MATS.uniform, 0.34, 0.2, 0.22, 0, 0.08, 0)); // pelvis

    // torso + vest
    this.torso.add(box(MATS.uniform, 0.42, 0.52, 0.24, 0, 0.28, 0));
    this.torso.add(box(MATS.vest, 0.44, 0.36, 0.3, 0, 0.26, 0.01));
    this.torso.add(box(MATS.vest, 0.3, 0.12, 0.31, 0, 0.02, 0));
    this.hips.add(this.torso);

    // head + helmet (third person / looking-down safe: below eye line)
    const head = new THREE.Mesh(new THREE.SphereGeometry(0.115, 12, 10), MATS.skin);
    head.position.y = 0.1;
    head.castShadow = true;
    const helmet = new THREE.Mesh(new THREE.SphereGeometry(0.135, 12, 8, 0, Math.PI * 2, 0, Math.PI * 0.55), MATS.helmet);
    helmet.position.y = 0.13;
    helmet.castShadow = true;
    this.headGrp.add(head, helmet);
    this.headGrp.position.set(0, 0.62, 0);
    this.torso.add(this.headGrp);

    // arms: shoulder pivots, angled forward to the weapon
    const mkArm = (side: number): THREE.Group => {
      const sh = new THREE.Group();
      sh.position.set(0.26 * side, 0.48, 0);
      sh.add(box(MATS.uniform, 0.11, 0.34, 0.12, 0, -0.15, 0));
      const fore = new THREE.Group();
      fore.position.set(0, -0.3, 0);
      fore.rotation.x = -1.15;
      fore.add(box(MATS.cloth, 0.1, 0.3, 0.11, 0, -0.13, 0));
      fore.add(box(MATS.glove, 0.1, 0.1, 0.12, 0, -0.3, 0));
      sh.add(fore);
      sh.rotation.x = -0.55;
      sh.rotation.z = side * -0.18;
      return sh;
    };
    this.armL = mkArm(-1);
    this.armR = mkArm(1);
    this.torso.add(this.armL, this.armR);

    this.gunHolder.position.set(0.09, 0.42, -0.34);
    this.torso.add(this.gunHolder);

    this.group.add(this.hips);
    this.group.visible = false;
    scene.add(this.group);
  }

  /** Swap the third-person weapon clone when the player switches guns. */
  setWeapon(group: THREE.Group | null): void {
    if (group === this.gunClone) return;
    this.gunHolder.clear();
    this.gunClone = group;
    if (group) {
      const clone = group.clone(true);
      clone.traverse((o) => {
        if (o instanceof THREE.Mesh) {
          o.castShadow = true;
          o.frustumCulled = false;
        }
      });
      clone.position.set(0, 0.02, 0);
      this.gunHolder.add(clone);
    }
  }

  update(dt: number, player: PlayerController, thirdPerson: boolean): void {
    const lookingDown = player.pitch < -0.42;
    const show = thirdPerson || lookingDown;
    this.group.visible = show;
    if (!show) return;

    const crouchTarget = player.crouch && !player.prone ? 1 : 0;
    const proneTarget = player.prone ? 1 : 0;
    this.poseCrouch += (crouchTarget - this.poseCrouch) * Math.min(1, dt * 8);
    this.poseProne += (proneTarget - this.poseProne) * Math.min(1, dt * 6);

    const feet = player.feet;
    this.group.position.copy(feet);
    this.group.rotation.set(0, player.yaw, 0);

    // hip height: stand 0.98, crouch 0.66, prone body laid out flat
    const hipH = 0.98 - this.poseCrouch * 0.32 - this.poseProne * 0.68;
    this.hips.position.y = hipH;
    this.hips.rotation.x = this.poseProne * -1.35 + this.poseCrouch * 0.35;
    this.hips.position.z = this.poseProne * 0.55;

    // leg swing from stride phase, scaled by actual speed; prone legs trail
    const speed = player.speedNow;
    const ampTarget = clamp(speed / 5, 0, 1) * (player.grounded ? 1 : 0.25);
    this.swingAmp += (ampTarget - this.swingAmp) * Math.min(1, dt * 6);
    const ph = player.stridePhase;
    const swing = Math.sin(ph) * 0.62 * this.swingAmp;
    const crouchThigh = this.poseCrouch * 1.15;
    if (this.poseProne > 0.5) {
      this.legL.rotation.x = 1.35 + Math.sin(ph) * 0.08 * this.swingAmp;
      this.legR.rotation.x = 1.35 + Math.sin(ph + Math.PI) * 0.08 * this.swingAmp;
      this.shinL.rotation.x = 0.12;
      this.shinR.rotation.x = 0.12;
    } else {
      this.legL.rotation.x = swing - crouchThigh + 0.06;
      this.legR.rotation.x = -swing - crouchThigh + 0.06;
      this.shinL.rotation.x = Math.max(0, -Math.sin(ph - 0.6)) * 0.7 * this.swingAmp + this.poseCrouch * 1.25;
      this.shinR.rotation.x = Math.max(0, -Math.sin(ph + Math.PI - 0.6)) * 0.7 * this.swingAmp + this.poseCrouch * 1.25;
    }

    // torso leans into movement/aim; head follows pitch in TP
    this.torso.rotation.x = this.poseCrouch * 0.3 + this.swingAmp * 0.08;
    this.headGrp.rotation.x = -player.pitch * 0.85 - 0.08;
    // gun aims with the player (holder is child of yaw-only group)
    this.gunHolder.rotation.x = player.pitch * 0.92;
    this.gunHolder.visible = thirdPerson;
    this.armL.visible = thirdPerson;
    this.armR.visible = thirdPerson;
    this.headGrp.visible = thirdPerson;
    // arms track aim pitch a little
    this.armL.rotation.x = -0.55 - player.pitch * 0.55;
    this.armR.rotation.x = -0.55 - player.pitch * 0.55;

    void this.terrain;
  }
}
