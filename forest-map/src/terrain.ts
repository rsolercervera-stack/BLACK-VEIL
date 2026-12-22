// Heightfield terrain: seeded fbm hills, a carved stream with a lake,
// flattened pads for the three zones, dirt routes and a mountain rim.
// One height(x, z) function feeds the mesh, vegetation, props and the
// player controller, so everything always sits on the ground.

import * as THREE from 'three';
import { SimplexNoise, clamp, lerp, smoothstep } from './noise';
import { WORLD, ZONES } from './config';
import { groundDetailTexture, waterNoiseTexture } from './materials';

interface Pad { x: number; z: number; inner: number; outer: number; h: number; strength: number; }
interface Seg { ax: number; az: number; bx: number; bz: number; }

const MAIN_PATH: Array<[number, number]> = [
  [8, 475], [18, 425], [30, 398], [16, 352], [0, 302], [-6, 242],
  [-4, 140], [0, 20], [-8, -90], [-16, -200], [-26, -310], [-30, -385], [-30, -452],
];
const EAST_PATH: Array<[number, number]> = [
  [60, 440], [120, 425], [170, 355], [185, 250], [150, 130], [95, 40], [45, -40],
];
const WEST_PATH: Array<[number, number]> = [
  [-70, 445], [-140, 430], [-170, 300], [-150, 140], [-95, 30], [-45, -60], [-28, -180],
];

function toSegments(path: Array<[number, number]>): Seg[] {
  const segs: Seg[] = [];
  for (let i = 0; i < path.length - 1; i++) {
    segs.push({ ax: path[i][0], az: path[i][1], bx: path[i + 1][0], bz: path[i + 1][1] });
  }
  return segs;
}

export class Terrain {
  private noise: SimplexNoise;
  private pads: Pad[] = [];
  private pathSegs: Seg[] = [];
  mesh!: THREE.Mesh;
  lakeWater!: THREE.Mesh;
  streamWater!: THREE.Mesh;
  streamMaterial!: THREE.MeshPhysicalMaterial;
  lakeMaterial!: THREE.MeshPhysicalMaterial;
  segPerp = new THREE.Vector2();

  constructor(seed: number) {
    this.noise = new SimplexNoise(seed);
    this.pathSegs = [...toSegments(MAIN_PATH), ...toSegments(EAST_PATH), ...toSegments(WEST_PATH)];
    // Pad heights are sampled from the raw hills so zones sit naturally.
    const mk = (zone: { x: number; z: number; padRadius: number }, strength = 1): Pad => ({
      x: zone.x, z: zone.z,
      inner: zone.padRadius * 0.45, outer: zone.padRadius,
      h: this.rawHeight(zone.x, zone.z), strength,
    });
    this.pads.push(mk(ZONES.northCamp));
    this.pads.push(mk(ZONES.centerCabin));
    this.pads.push(mk(ZONES.southLogging));
    this.pads.push({ x: ZONES.bunker.x, z: ZONES.bunker.z, inner: 12, outer: 26, h: this.rawHeight(ZONES.bunker.x, ZONES.bunker.z), strength: 0.75 });
    this.pads.push({ x: ZONES.heliWreck.x, z: ZONES.heliWreck.z, inner: 14, outer: 30, h: this.rawHeight(ZONES.heliWreck.x, ZONES.heliWreck.z), strength: 0.75 });
    this.pads.push({ x: ZONES.barnRuins.x, z: ZONES.barnRuins.z, inner: 16, outer: 34, h: this.rawHeight(ZONES.barnRuins.x, ZONES.barnRuins.z), strength: 0.8 });
  }

  /** Stream centreline z for a given x (flows west into the lake). */
  streamZ(x: number): number {
    return 300 + 80 * Math.sin(x * 0.005) + 30 * Math.sin(x * 0.013);
  }

  streamDistance(x: number, z: number): number {
    return Math.abs(z - this.streamZ(x));
  }

  lakeDistance(x: number, z: number): number {
    const dx = x - WORLD.lake.x;
    const dz = z - WORLD.lake.z;
    return Math.sqrt(dx * dx + dz * dz);
  }

  private rawHeight(x: number, z: number): number {
    const n = this.noise;
    let h = n.fbm(x * 0.0035, z * 0.0035, 4) * 20;
    h += n.fbm(x * 0.016 + 40, z * 0.016, 3) * 3.0;
    h += n.noise2D(x * 0.055, z * 0.055) * 0.45;
    // gentle east-west valley so the lane reads as a corridor
    h += Math.exp(-(x * x) / (2 * 260 * 260)) * -4;
    // decorative mountain rim beyond the playable area
    const d = Math.max(Math.abs(x), Math.abs(z));
    const rim = smoothstep(520, 880, d);
    if (rim > 0) {
      const ridge = 1 - Math.abs(n.fbm(x * 0.004 + 9, z * 0.004, 3));
      h += rim * (30 + ridge * ridge * 85);
    }
    return h;
  }

  /** Height with zone pads flattened but before path/stream/lake carving. */
  private paddedHeight(x: number, z: number): number {
    let h = this.rawHeight(x, z);
    for (const p of this.pads) {
      const dx = x - p.x;
      const dz = z - p.z;
      const d = Math.sqrt(dx * dx + dz * dz);
      if (d < p.outer) {
        const m = (1 - smoothstep(p.inner, p.outer, d)) * p.strength;
        h = lerp(h, p.h, m);
      }
    }
    return h;
  }

  pathDistance(x: number, z: number): number {
    let best = Infinity;
    for (const s of this.pathSegs) {
      const vx = s.bx - s.ax;
      const vz = s.bz - s.az;
      const len2 = vx * vx + vz * vz;
      let t = len2 > 0 ? ((x - s.ax) * vx + (z - s.az) * vz) / len2 : 0;
      t = clamp(t, 0, 1);
      const px = s.ax + vx * t;
      const pz = s.az + vz * t;
      const dx = x - px;
      const dz = z - pz;
      const d = dx * dx + dz * dz;
      if (d < best) best = d;
    }
    return Math.sqrt(best);
  }

  private nearestPathPoint(x: number, z: number): [number, number] {
    let best = Infinity;
    let bx = x, bz = z;
    for (const s of this.pathSegs) {
      const vx = s.bx - s.ax;
      const vz = s.bz - s.az;
      const len2 = vx * vx + vz * vz;
      let t = len2 > 0 ? ((x - s.ax) * vx + (z - s.az) * vz) / len2 : 0;
      t = clamp(t, 0, 1);
      const px = s.ax + vx * t;
      const pz = s.az + vz * t;
      const dx = x - px;
      const dz = z - pz;
      const d = dx * dx + dz * dz;
      if (d < best) { best = d; bx = px; bz = pz; }
    }
    return [bx, bz];
  }

  height(x: number, z: number): number {
    let h = this.paddedHeight(x, z);

    // smooth the dirt routes so walking them feels carved, not random
    const pd = this.pathDistance(x, z);
    if (pd < 8) {
      const [px, pz] = this.nearestPathPoint(x, z);
      const ph = this.paddedHeight(px, pz);
      const m = (1 - smoothstep(3.2, 8, pd)) * 0.55;
      h = lerp(h, ph, m);
    }

    // lake basin
    const dl = this.lakeDistance(x, z);
    if (dl < WORLD.lake.radius * 1.25) {
      const m = 1 - smoothstep(WORLD.lake.radius * 0.5, WORLD.lake.radius * 1.15, dl);
      h = lerp(h, -3.4, m);
    }

    // stream carve (soft banks, deeper middle)
    const ds = this.streamDistance(x, z);
    if (ds < 34) {
      const g1 = Math.exp(-((ds / 6.5) * (ds / 6.5)));
      const g2 = Math.exp(-((ds / 17) * (ds / 17)));
      // shallower at the bridge ford so the deck meets the banks
      const bridgeD = Math.abs(x - ZONES.bridge.x) + Math.abs(z - ZONES.bridge.z);
      const ford = 1 - 0.35 * Math.exp(-((bridgeD / 16) * (bridgeD / 16)));
      h -= (2.7 * g1 + 0.55 * g2) * ford;
    }
    return h;
  }

  /** 0 drier .. 1 wetter (stream/lake proximity + patchy noise). */
  moisture(x: number, z: number): number {
    const ds = this.streamDistance(x, z);
    const dl = this.lakeDistance(x, z);
    let m = 0.42;
    m += 0.5 * Math.exp(-((ds / 40) * (ds / 40)));
    m += 0.45 * Math.exp(-(((dl / (WORLD.lake.radius * 1.35)) ** 2)));
    m += this.noise.fbm(x * 0.008 + 71, z * 0.008, 3) * 0.28;
    return clamp(m, 0, 1);
  }

  /** Patchiness driving forest density / litter colour (0..1). */
  forestNoise(x: number, z: number): number {
    return clamp(0.5 + this.noise.fbm(x * 0.0055 + 31, z * 0.0055, 3) * 0.85, 0, 1);
  }

  slopeAt(x: number, z: number): number {
    const e = 2.5;
    const hC = this.height(x, z);
    const hx = this.height(x + e, z) - hC;
    const hz = this.height(x, z + e) - hC;
    return Math.sqrt(hx * hx + hz * hz) / e; // rise/run
  }

  build(): THREE.Group {
    const group = new THREE.Group();
    const size = WORLD.terrainSize;
    const seg = WORLD.terrainSegments;
    const geo = new THREE.PlaneGeometry(size, size, seg, seg);
    geo.rotateX(-Math.PI / 2);
    const pos = geo.attributes.position as THREE.BufferAttribute;
    for (let i = 0; i < pos.count; i++) {
      const x = pos.getX(i);
      const z = pos.getZ(i);
      pos.setY(i, this.height(x, z));
    }
    geo.computeVertexNormals();
    this.applyVertexColors(geo);

    const detail = groundDetailTexture();
    detail.repeat.set(300, 300);
    const mat = new THREE.MeshStandardMaterial({
      vertexColors: true,
      map: detail,
      roughness: 0.96,
      metalness: 0.0,
    });
    this.mesh = new THREE.Mesh(geo, mat);
    this.mesh.receiveShadow = true;
    this.mesh.name = 'BV_Forest_Terrain';
    group.add(this.mesh);
    group.add(this.buildWaters());
    return group;
  }

  private applyVertexColors(geo: THREE.BufferGeometry): void {
    const pos = geo.attributes.position as THREE.BufferAttribute;
    const nor = geo.attributes.normal as THREE.BufferAttribute;
    const colors = new Float32Array(pos.count * 3);
    const cHumus = new THREE.Color(0x4b3826);
    const cLitter = new THREE.Color(0x74502e);
    const cLitterHot = new THREE.Color(0x8a5f30);
    const cMoss = new THREE.Color(0x42592c);
    const cMossWet = new THREE.Color(0x31491f);
    const cGrass = new THREE.Color(0x5f7038);
    const cGrassDry = new THREE.Color(0x84804c);
    const cMud = new THREE.Color(0x463322);
    const cMudWet = new THREE.Color(0x352619);
    const cPath = new THREE.Color(0x8f7554);
    const cSand = new THREE.Color(0xa2937a);
    const cRock = new THREE.Color(0x7e807c);
    const cLichen = new THREE.Color(0x8b9578);
    const tmp = new THREE.Color();
    const mix = (a: THREE.Color, b: THREE.Color, t: number) => tmp.copy(a).lerp(b, clamp(t, 0, 1));

    for (let i = 0; i < pos.count; i++) {
      const x = pos.getX(i);
      const z = pos.getZ(i);
      const y = pos.getY(i);
      const ny = nor.getY(i);
      const moisture = this.moisture(x, z);
      const forest = this.forestNoise(x, z);
      const patch = 0.5 + 0.5 * this.noise.noise2D(x * 0.03 + 7, z * 0.03);

      // base forest floor: humus -> pine litter in dense stands
      tmp.copy(mix(cHumus, cLitter, forest * 0.85));
      if (patch > 0.72) tmp.lerp(cLitterHot, (patch - 0.72) * 2.2);
      // moss where wet/shaded
      tmp.lerp(mix(cMoss, cMossWet, moisture), clamp(moisture - 0.35, 0, 1) * (0.35 + forest * 0.5));
      // grass in open ground
      const open = 1 - forest;
      tmp.lerp(mix(cGrass, cGrassDry, patch * 0.7), open * 0.75);
      // mud near water
      const wetBand = smoothstep(0.62, 0.9, moisture);
      tmp.lerp(mix(cMud, cMudWet, moisture), wetBand * 0.8);
      // rock on steeps + high rim, lichen flecks
      const steep = 1 - smoothstep(0.68, 0.86, ny);
      if (steep > 0) {
        tmp.lerp(cRock, steep);
        if (patch > 0.78) tmp.lerp(cLichen, steep * (patch - 0.78) * 3);
      }
      // sandy banks at water level
      const bank = 1 - smoothstep(0.4, 1.6, Math.abs(y - WORLD.waterLevel));
      if (bank > 0 && ny > 0.8) tmp.lerp(cSand, bank * 0.65);
      // dirt routes
      const pd = this.pathDistance(x, z);
      if (pd < 5.5) {
        const m = 1 - smoothstep(2.4, 5.5, pd);
        tmp.lerp(cPath, m * 0.9);
        // wheel ruts darken the wheel lines
        const rut = Math.exp(-(((pd - 1.1) / 0.45) ** 2));
        tmp.multiplyScalar(1 - rut * m * 0.22);
      }
      // subtle per-vertex variation to kill banding
      const jitter = 0.94 + 0.12 * (0.5 + 0.5 * this.noise.noise2D(x * 0.35, z * 0.35));
      colors[i * 3] = tmp.r * jitter;
      colors[i * 3 + 1] = tmp.g * jitter;
      colors[i * 3 + 2] = tmp.b * jitter;
    }
    geo.setAttribute('color', new THREE.BufferAttribute(colors, 3));
  }

  private buildWaters(): THREE.Group {
    const group = new THREE.Group();
    const rough = waterNoiseTexture();
    rough.repeat.set(24, 24);

    const makeWaterMat = (repeat: number): THREE.MeshPhysicalMaterial => {
      const r = rough.clone();
      r.needsUpdate = true;
      r.repeat.set(repeat, repeat);
      return new THREE.MeshPhysicalMaterial({
        color: 0x33502f,
        roughness: 0.14,
        roughnessMap: r,
        metalness: 0.0,
        transparent: true,
        opacity: 0.9,
        envMapIntensity: 0.7,
      });
    };

    // lake disc
    this.lakeMaterial = makeWaterMat(10);
    const lakeGeo = new THREE.CircleGeometry(WORLD.lake.radius * 1.12, 48);
    lakeGeo.rotateX(-Math.PI / 2);
    this.lakeWater = new THREE.Mesh(lakeGeo, this.lakeMaterial);
    this.lakeWater.position.set(WORLD.lake.x, WORLD.waterLevel, WORLD.lake.z);
    this.lakeWater.name = 'BV_Forest_Lake';
    group.add(this.lakeWater);

    // stream ribbon following the carved bed west->east
    this.streamMaterial = makeWaterMat(60);
    const pts: number[] = [];
    const uvs: number[] = [];
    const idx: number[] = [];
    const halfW = 5.2;
    let vi = 0;
    for (let x = -560; x <= 560; x += 7) {
      const zc = this.streamZ(x) + 1; // just above the bed centreline
      const y = this.height(x, zc) + 0.55;
      const dz = (this.streamZ(x + 4) - this.streamZ(x - 4)) / 8;
      const inv = 1 / Math.sqrt(1 + dz * dz);
      const px = -dz * inv; // perpendicular in xz
      const pz = inv;
      pts.push(x - px * halfW, y, zc - pz * halfW, x + px * halfW, y, zc + pz * halfW);
      uvs.push(x / 14, 0, x / 14, 1);
      if (vi > 0) {
        const a = vi * 2 - 2, b = vi * 2 - 1, c = vi * 2, d = vi * 2 + 1;
        idx.push(a, b, c, b, d, c);
      }
      vi++;
    }
    const sGeo = new THREE.BufferGeometry();
    sGeo.setAttribute('position', new THREE.Float32BufferAttribute(pts, 3));
    sGeo.setAttribute('uv', new THREE.Float32BufferAttribute(uvs, 2));
    sGeo.setIndex(idx);
    sGeo.computeVertexNormals();
    this.streamWater = new THREE.Mesh(sGeo, this.streamMaterial);
    this.streamWater.name = 'BV_Forest_Stream';
    group.add(this.streamWater);
    return group;
  }

  /** Animate flow by scrolling the roughness map offset. */
  tickWater(t: number): void {
    if (this.streamMaterial.roughnessMap) this.streamMaterial.roughnessMap.offset.x = -t * 0.03;
    if (this.lakeMaterial.roughnessMap) this.lakeMaterial.roughnessMap.offset.x = Math.sin(t * 0.11) * 0.02;
  }

  setWetGround(wet: number): void {
    const m = this.mesh.material as THREE.MeshStandardMaterial;
    m.roughness = lerp(0.96, 0.72, wet);
  }
}
