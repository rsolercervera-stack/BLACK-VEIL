// Ambient particles that sell the forest air: drifting pollen/dust
// motes in the light shafts, falling leaves near the player, rain
// streaks (weather preset) and campfire/chimney smoke columns.

import * as THREE from 'three';
import { Terrain } from './terrain';
import { mulberry32 } from './noise';

const BOX = 64;

export class Atmosphere {
  group = new THREE.Group();
  private terrain: Terrain;
  private rand: () => number;

  private motes!: THREE.Points;
  private moteOffsets!: Float32Array;
  private moteCount = 900;

  private leaves!: THREE.InstancedMesh;
  // scratch objects reused every frame (no per-frame allocation)
  private leafM4 = new THREE.Matrix4();
  private leafQ = new THREE.Quaternion();
  private leafE = new THREE.Euler();
  private leafV = new THREE.Vector3();
  private leafS = new THREE.Vector3(1, 1, 1);
  private leafState: Array<{ x: number; y: number; z: number; vy: number; ph: number; rot: number }> = [];

  private rain!: THREE.Points;
  private rainOffsets!: Float32Array;
  raining = false;

  private smoke!: THREE.Points;
  private smokeState: Array<{ e: number; t: number; drift: number }> = [];
  private emitters: THREE.Vector3[];

  constructor(terrain: Terrain, seed: number, emitters: THREE.Vector3[]) {
    this.terrain = terrain;
    this.rand = mulberry32(seed + 31337);
    this.emitters = emitters;
    this.buildMotes();
    this.buildLeaves();
    this.buildRain();
    this.buildSmoke();
  }

  private pointsMaterial(color: number, size: number, opacity: number): THREE.PointsMaterial {
    return new THREE.PointsMaterial({
      color, size, transparent: true, opacity,
      depthWrite: false, sizeAttenuation: true,
    });
  }

  private buildMotes(): void {
    const geo = new THREE.BufferGeometry();
    this.moteOffsets = new Float32Array(this.moteCount * 3);
    const pos = new Float32Array(this.moteCount * 3);
    for (let i = 0; i < this.moteCount; i++) {
      this.moteOffsets[i * 3] = (this.rand() - 0.5) * BOX;
      this.moteOffsets[i * 3 + 1] = this.rand() * 14;
      this.moteOffsets[i * 3 + 2] = (this.rand() - 0.5) * BOX;
    }
    geo.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    this.motes = new THREE.Points(geo, this.pointsMaterial(0xffe9bd, 0.07, 0.55));
    this.motes.frustumCulled = false;
    this.group.add(this.motes);
  }

  setMoteMultiplier(mult: number): void {
    const geo = this.motes.geometry as THREE.BufferGeometry;
    geo.setDrawRange(0, Math.floor(this.moteCount * Math.min(1.6, mult)));
  }

  private buildLeaves(): void {
    const geo = new THREE.PlaneGeometry(0.13, 0.1);
    const mat = new THREE.MeshStandardMaterial({ side: THREE.DoubleSide, roughness: 1 });
    const COUNT = 130;
    this.leaves = new THREE.InstancedMesh(geo, mat, COUNT);
    const col = new THREE.Color();
    for (let i = 0; i < COUNT; i++) {
      this.leafState.push({
        x: 0, y: -100, z: 0,
        vy: 0.5 + this.rand() * 0.7,
        ph: this.rand() * Math.PI * 2,
        rot: this.rand() * Math.PI * 2,
      });
      const autumn = this.rand();
      if (autumn > 0.75) col.setHex(0xb5813c);
      else if (autumn > 0.55) col.setHex(0x9a7a35);
      else col.setHex(0x6d8038);
      this.leaves.setColorAt(i, col);
    }
    if (this.leaves.instanceColor) this.leaves.instanceColor.needsUpdate = true;
    this.leaves.frustumCulled = false;
    this.group.add(this.leaves);
  }

  private buildRain(): void {
    const COUNT = 1600;
    const geo = new THREE.BufferGeometry();
    this.rainOffsets = new Float32Array(COUNT * 3);
    const pos = new Float32Array(COUNT * 3);
    for (let i = 0; i < COUNT; i++) {
      this.rainOffsets[i * 3] = (this.rand() - 0.5) * 46;
      this.rainOffsets[i * 3 + 1] = this.rand() * 26;
      this.rainOffsets[i * 3 + 2] = (this.rand() - 0.5) * 46;
    }
    geo.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    this.rain = new THREE.Points(geo, this.pointsMaterial(0xb9c9d8, 0.09, 0.5));
    this.rain.frustumCulled = false;
    this.rain.visible = false;
    this.group.add(this.rain);
  }

  private buildSmoke(): void {
    const per = 26;
    const COUNT = per * this.emitters.length;
    const geo = new THREE.BufferGeometry();
    const pos = new Float32Array(COUNT * 3);
    for (let e = 0; e < this.emitters.length; e++) {
      for (let i = 0; i < per; i++) {
        this.smokeState.push({ e, t: this.rand(), drift: this.rand() * Math.PI * 2 });
      }
    }
    geo.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    this.smoke = new THREE.Points(geo, this.pointsMaterial(0x9aa0a0, 0.85, 0.32));
    this.smoke.frustumCulled = false;
    this.group.add(this.smoke);
  }

  update(dt: number, t: number, player: THREE.Vector3): void {
    // motes: wrap a box of drifting points around the player
    {
      const pos = this.motes.geometry.attributes.position as THREE.BufferAttribute;
      const baseY = this.terrain.height(player.x, player.z);
      for (let i = 0; i < this.moteCount; i++) {
        let ox = this.moteOffsets[i * 3] + t * 0.55;
        ox = ((ox + BOX / 2) % BOX + BOX) % BOX - BOX / 2;
        let oz = this.moteOffsets[i * 3 + 2] + Math.sin(t * 0.4 + i) * 1.4;
        oz = ((oz + BOX / 2) % BOX + BOX) % BOX - BOX / 2;
        const oy = 0.4 + ((this.moteOffsets[i * 3 + 1] + Math.sin(t * 0.7 + i * 1.7) * 1.2) % 14);
        pos.setXYZ(i, player.x + ox, baseY + Math.abs(oy) * 0.4 + 0.4, player.z + oz);
      }
      pos.needsUpdate = true;
    }

    // leaves: recycle around the player, settle on the ground
    {
      const m4 = this.leafM4;
      const q = this.leafQ;
      const e = this.leafE;
      const v = this.leafV;
      const s = this.leafS;
      for (let i = 0; i < this.leafState.length; i++) {
        const lf = this.leafState[i];
        const d2 = (lf.x - player.x) ** 2 + (lf.z - player.z) ** 2;
        if (lf.y < -50 || d2 > 38 * 38) {
          const a = this.rand() * Math.PI * 2;
          const r = 4 + this.rand() * 30;
          lf.x = player.x + Math.cos(a) * r;
          lf.z = player.z + Math.sin(a) * r;
          lf.y = this.terrain.height(lf.x, lf.z) + 5 + this.rand() * 6;
          lf.vy = 0.5 + this.rand() * 0.7;
        }
        lf.y -= lf.vy * dt;
        lf.x += Math.sin(t * 1.3 + lf.ph) * dt * 0.9 + dt * 0.5;
        lf.z += Math.cos(t * 1.1 + lf.ph) * dt * 0.7;
        lf.rot += dt * (1 + Math.sin(lf.ph));
        const ground = this.terrain.height(lf.x, lf.z) + 0.06;
        if (lf.y < ground) lf.y = ground;
        e.set(lf.rot, lf.ph, lf.rot * 0.7);
        q.setFromEuler(e);
        v.set(lf.x, lf.y, lf.z);
        m4.compose(v, q, s);
        this.leaves.setMatrixAt(i, m4);
      }
      this.leaves.instanceMatrix.needsUpdate = true;
    }

    // rain
    if (this.raining) {
      const pos = this.rain.geometry.attributes.position as THREE.BufferAttribute;
      const baseY = this.terrain.height(player.x, player.z);
      for (let i = 0; i < pos.count; i++) {
        let y = this.rainOffsets[i * 3 + 1] - (t * 21 + i * 0.37) % 26;
        if (y < 0) y += 26;
        pos.setXYZ(i, player.x + this.rainOffsets[i * 3], baseY + 0.3 + y, player.z + this.rainOffsets[i * 3 + 2]);
      }
      pos.needsUpdate = true;
    }

    // smoke columns
    {
      const pos = this.smoke.geometry.attributes.position as THREE.BufferAttribute;
      for (let i = 0; i < this.smokeState.length; i++) {
        const st = this.smokeState[i];
        st.t += dt * 0.14;
        if (st.t > 1) st.t -= 1;
        const src = this.emitters[st.e];
        const h = st.t * 7;
        pos.setXYZ(
          i,
          src.x + Math.sin(st.drift + st.t * 9) * (0.12 + st.t * 0.8) + st.t * 1.6,
          src.y + h,
          src.z + Math.cos(st.drift + st.t * 7) * (0.12 + st.t * 0.7),
        );
      }
      pos.needsUpdate = true;
    }
  }
}
