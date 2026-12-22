// Heightfield terrain: seeded fbm hills, a carved stream with a lake,
// flattened pads for the three zones, dirt routes and a mountain rim.
// One height(x, z) function feeds the mesh, vegetation, props and the
// player controller, so everything always sits on the ground.

import * as THREE from 'three';
import { SimplexNoise, clamp, lerp, mulberry32, smoothstep } from './noise';
import { WORLD, ZONES } from './config';
import { groundDetailTexture, softDotTexture, waterNoiseTexture } from './materials';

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

// Terrain splat palette + scratch colours, hoisted out of the
// per-vertex loop (231k vertices: allocating these per vertex cost
// ~1 s of load time for nothing).
const GRID_C = {
  humus: new THREE.Color(0x4b3826),
  litter: new THREE.Color(0x74502e),
  litterHot: new THREE.Color(0x8a5f30),
  moss: new THREE.Color(0x42592c),
  mossWet: new THREE.Color(0x31491f),
  grass: new THREE.Color(0x5f7038),
  grassDry: new THREE.Color(0x84804c),
  mud: new THREE.Color(0x463322),
  mudWet: new THREE.Color(0x352619),
  path: new THREE.Color(0x8f7554),
  sand: new THREE.Color(0xa2937a),
  rock: new THREE.Color(0x7e807c),
  lichen: new THREE.Color(0x8b9578),
};
const GRID_TMP = new THREE.Color();
const GRID_MIX_TMP = new THREE.Color();

export class Terrain {
  private noise: SimplexNoise;
  private pads: Pad[] = [];
  private pathSegs: Seg[] = [];
  mesh!: THREE.Group;
  private terrainMaterial!: THREE.MeshStandardMaterial;
  lakeWater!: THREE.Mesh;
  streamWater!: THREE.Mesh;
  streamMaterial!: THREE.MeshPhysicalMaterial;
  lakeMaterial!: THREE.MeshPhysicalMaterial;
  private foamMat: THREE.MeshBasicMaterial | null = null;
  private mistSprites: THREE.Sprite[] = [];
  segPerp = new THREE.Vector2();
  // Phase B baked light grid (from `npm run bake`): Uint8 multiplier
  // over [-extent, extent]^2, sampled per-vertex into tile colours.
  private bakedData: Uint8Array | null = null;
  private bakedSize = 0;
  private bakedExtent = 0;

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

  /**
   * Tiled heightfield (8x8) sampled from one shared grid, so tile edges
   * share vertices/normals exactly (no cracks) while frustum culling
   * can drop tiles behind the camera. Normals come from grid central
   * differences; colours use the same splat rules as before.
   */
  build(): THREE.Group {
    const group = new THREE.Group();
    const size = WORLD.terrainSize;
    const seg = WORLD.terrainSegments; // 480
    const n = seg + 1;
    const spacing = size / seg;
    const half = size / 2;

    const heights = new Float32Array(n * n);
    for (let j = 0; j < n; j++) {
      const z = -half + j * spacing;
      for (let i = 0; i < n; i++) {
        const x = -half + i * spacing;
        heights[j * n + i] = this.height(x, z);
      }
    }
    const normals = new Float32Array(n * n * 3);
    const colors = new Float32Array(n * n * 3);
    const hAt = (i: number, j: number): number => heights[clamp(j, 0, seg) * n + clamp(i, 0, seg)];
    for (let j = 0; j < n; j++) {
      const z = -half + j * spacing;
      for (let i = 0; i < n; i++) {
        const x = -half + i * spacing;
        const dhdx = (hAt(i + 1, j) - hAt(i - 1, j)) / (2 * spacing);
        const dhdz = (hAt(i, j + 1) - hAt(i, j - 1)) / (2 * spacing);
        const inv = 1 / Math.sqrt(dhdx * dhdx + 1 + dhdz * dhdz);
        const o = (j * n + i) * 3;
        normals[o] = -dhdx * inv;
        normals[o + 1] = inv;
        normals[o + 2] = -dhdz * inv;
        this.gridColor(x, z, heights[j * n + i], inv, colors, o);
      }
    }

    const detail = groundDetailTexture();
    detail.repeat.set(1, 1); // world-planar UVs (x300) are baked per tile
    this.terrainMaterial = new THREE.MeshStandardMaterial({
      vertexColors: true,
      map: detail,
      bumpMap: detail,
      bumpScale: 0.35,
      roughness: 0.96,
      metalness: 0.0,
    });

    this.mesh = new THREE.Group();
    this.mesh.name = 'BV_Forest_TerrainTiles';
    const TILES = 8;
    const per = seg / TILES; // 60 quads per tile edge
    for (let ty = 0; ty < TILES; ty++) {
      for (let tx = 0; tx < TILES; tx++) {
        const i0 = tx * per;
        const j0 = ty * per;
        const vertsX = per + 1;
        const vcount = vertsX * vertsX;
        const positions = new Float32Array(vcount * 3);
        const tnormals = new Float32Array(vcount * 3);
        const tcolors = new Float32Array(vcount * 3);
        const uvs = new Float32Array(vcount * 2);
        let vi = 0;
        for (let j = j0; j <= j0 + per; j++) {
          for (let i = i0; i <= i0 + per; i++) {
            const gi = j * n + i;
            const x = -half + i * spacing;
            const z = -half + j * spacing;
            positions[vi * 3] = x;
            positions[vi * 3 + 1] = heights[gi];
            positions[vi * 3 + 2] = z;
            tnormals[vi * 3] = normals[gi * 3];
            tnormals[vi * 3 + 1] = normals[gi * 3 + 1];
            tnormals[vi * 3 + 2] = normals[gi * 3 + 2];
            tcolors[vi * 3] = colors[gi * 3];
            tcolors[vi * 3 + 1] = colors[gi * 3 + 1];
            tcolors[vi * 3 + 2] = colors[gi * 3 + 2];
            uvs[vi * 2] = ((x + half) / size) * 300;
            uvs[vi * 2 + 1] = ((z + half) / size) * 300;
            vi++;
          }
        }
        const idx: number[] = [];
        for (let j = 0; j < per; j++) {
          for (let i = 0; i < per; i++) {
            const a = j * vertsX + i;
            const b = a + 1;
            const c = a + vertsX;
            const d = c + 1;
            idx.push(a, c, b, b, c, d);
          }
        }
        const geo = new THREE.BufferGeometry();
        geo.userData.baseColors = tcolors.slice(); // V3 bake reapplies from here
        geo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
        geo.setAttribute('normal', new THREE.BufferAttribute(tnormals, 3));
        geo.setAttribute('color', new THREE.BufferAttribute(tcolors, 3));
        geo.setAttribute('uv', new THREE.BufferAttribute(uvs, 2));
        geo.setIndex(idx);
        geo.computeBoundingSphere();
        const tile = new THREE.Mesh(geo, this.terrainMaterial);
        tile.receiveShadow = true;
        tile.matrixAutoUpdate = false; // baked world-space geometry, identity matrix
        tile.name = `BV_Forest_Terrain_${tx}x${ty}`;
        this.mesh.add(tile);
      }
    }
    group.add(this.mesh);
    group.add(this.buildWaters());
    return group;
  }

  /** Apply (or clear) the baked light grid: vertex colours = base × bake. */
  setBaked(data: Uint8Array | null, size = 0, extent = 0): void {
    this.bakedData = data;
    this.bakedSize = size;
    this.bakedExtent = extent;
    if (!this.mesh) return;
    for (const child of this.mesh.children) {
      const mesh = child as THREE.Mesh;
      const geo = mesh.geometry as THREE.BufferGeometry;
      const base = geo.userData.baseColors as Float32Array | undefined;
      if (!base) continue;
      const posAttr = geo.attributes.position as THREE.BufferAttribute;
      const colAttr = geo.attributes.color as THREE.BufferAttribute;
      const pos = posAttr.array as Float32Array;
      const col = colAttr.array as Float32Array;
      for (let i = 0; i < posAttr.count; i++) {
        const mult = this.sampleBaked(pos[i * 3], pos[i * 3 + 2]);
        col[i * 3] = base[i * 3] * mult;
        col[i * 3 + 1] = base[i * 3 + 1] * mult;
        col[i * 3 + 2] = base[i * 3 + 2] * mult;
      }
      colAttr.needsUpdate = true;
    }
  }

  private sampleBaked(x: number, z: number): number {
    const data = this.bakedData;
    if (!data || this.bakedSize <= 0 || this.bakedExtent <= 0) return 1;
    const n = this.bakedSize;
    const gx = ((x + this.bakedExtent) / (2 * this.bakedExtent)) * (n - 1);
    const gz = ((z + this.bakedExtent) / (2 * this.bakedExtent)) * (n - 1);
    if (gx < 0 || gz < 0 || gx > n - 1 || gz > n - 1) return 1;
    const x0 = Math.floor(gx);
    const z0 = Math.floor(gz);
    const x1 = Math.min(n - 1, x0 + 1);
    const z1 = Math.min(n - 1, z0 + 1);
    const fx = gx - x0;
    const fz = gz - z0;
    const v00 = data[z0 * n + x0] / 255;
    const v10 = data[z0 * n + x1] / 255;
    const v01 = data[z1 * n + x0] / 255;
    const v11 = data[z1 * n + x1] / 255;
    return (v00 * (1 - fx) + v10 * fx) * (1 - fz) + (v01 * (1 - fx) + v11 * fx) * fz;
  }

  private gridColor(x: number, z: number, y: number, ny: number, out: Float32Array, o: number): void {
    // NOTE: mix() must target a scratch colour distinct from `tmp` —
    // lerping tmp toward itself is a no-op (the original splat code
    // had that aliasing bug, silently dropping moss/grass/mud).
    const mix = (a: THREE.Color, b: THREE.Color, t: number): THREE.Color =>
      GRID_MIX_TMP.copy(a).lerp(b, clamp(t, 0, 1));

    const moisture = this.moisture(x, z);
    const forest = this.forestNoise(x, z);
    const patch = 0.5 + 0.5 * this.noise.noise2D(x * 0.03 + 7, z * 0.03);

    const tmp = GRID_TMP.copy(mix(GRID_C.humus, GRID_C.litter, forest * 0.85));
    if (patch > 0.72) tmp.lerp(GRID_C.litterHot, (patch - 0.72) * 2.2);
    tmp.lerp(mix(GRID_C.moss, GRID_C.mossWet, moisture), clamp(moisture - 0.35, 0, 1) * (0.35 + forest * 0.5));
    const open = 1 - forest;
    tmp.lerp(mix(GRID_C.grass, GRID_C.grassDry, patch * 0.7), open * 0.75);
    const wetBand = smoothstep(0.62, 0.9, moisture);
    tmp.lerp(mix(GRID_C.mud, GRID_C.mudWet, moisture), wetBand * 0.8);
    const steep = 1 - smoothstep(0.68, 0.86, ny);
    if (steep > 0) {
      tmp.lerp(GRID_C.rock, steep);
      if (patch > 0.78) tmp.lerp(GRID_C.lichen, steep * (patch - 0.78) * 3);
    }
    const bank = 1 - smoothstep(0.4, 1.6, Math.abs(y - WORLD.waterLevel));
    if (bank > 0 && ny > 0.8) tmp.lerp(GRID_C.sand, bank * 0.65);
    const pd = this.pathDistance(x, z);
    if (pd < 5.5) {
      const m = 1 - smoothstep(2.4, 5.5, pd);
      tmp.lerp(GRID_C.path, m * 0.9);
      const rut = Math.exp(-(((pd - 1.1) / 0.45) ** 2));
      tmp.multiplyScalar(1 - rut * m * 0.22);
    }
    const jitter = 0.94 + 0.12 * (0.5 + 0.5 * this.noise.noise2D(x * 0.35, z * 0.35));
    out[o] = tmp.r * jitter;
    out[o + 1] = tmp.g * jitter;
    out[o + 2] = tmp.b * jitter;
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

    // shoreline foam ring on the lake (animated in tickWater)
    this.foamMat = new THREE.MeshBasicMaterial({
      color: 0xe9f3ee, transparent: true, opacity: 0.15, depthWrite: false,
    });
    const foam = new THREE.Mesh(
      new THREE.RingGeometry(WORLD.lake.radius * 1.0, WORLD.lake.radius * 1.12, 48),
      this.foamMat,
    );
    foam.rotation.x = -Math.PI / 2;
    foam.position.set(WORLD.lake.x, WORLD.waterLevel + 0.05, WORLD.lake.z);
    foam.name = 'BV_Forest_LakeFoam';
    group.add(foam);

    // low mist sprites over lake + stream (cheap billboards, no volumetrics)
    const mrand = mulberry32(2026);
    const mistTex = softDotTexture();
    const addMist = (x: number, y: number, z: number, w: number, h: number, op: number): void => {
      const sm = new THREE.SpriteMaterial({
        map: mistTex, transparent: true, opacity: op, depthWrite: false, color: 0xdfe9dc, fog: false,
      });
      const sp = new THREE.Sprite(sm);
      sp.position.set(x, y, z);
      sp.scale.set(w, h, 1);
      sp.userData.baseX = x;
      sp.userData.ph = mrand() * Math.PI * 2;
      this.mistSprites.push(sp);
      group.add(sp);
    };
    for (let i = 0; i < 6; i++) {
      const a = mrand() * Math.PI * 2;
      const rr = WORLD.lake.radius * (0.3 + mrand() * 0.6);
      addMist(
        WORLD.lake.x + Math.cos(a) * rr, WORLD.waterLevel + 2.2 + mrand() * 1.6,
        WORLD.lake.z + Math.sin(a) * rr, 55 + mrand() * 45, 11 + mrand() * 7, 0.10 + mrand() * 0.07,
      );
    }
    for (const sx of [-320, -120, 80, 260]) {
      const sz = this.streamZ(sx);
      addMist(sx, this.height(sx, sz) + 3.2, sz, 46, 9, 0.09);
    }
    return group;
  }

  /** Animate flow by scrolling the roughness map offset. */
  tickWater(t: number): void {
    if (this.streamMaterial.roughnessMap) this.streamMaterial.roughnessMap.offset.x = -t * 0.03;
    if (this.lakeMaterial.roughnessMap) this.lakeMaterial.roughnessMap.offset.x = Math.sin(t * 0.11) * 0.02;
    if (this.foamMat) this.foamMat.opacity = 0.12 + Math.sin(t * 0.7) * 0.045;
    for (const sp of this.mistSprites) {
      sp.position.x = (sp.userData.baseX as number) + Math.sin(t * 0.045 + (sp.userData.ph as number)) * 4;
    }
  }

  /** Anisotropy of the ground-detail texture, per quality preset. */
  setDetailAnisotropy(anisotropy: number): void {
    if (!this.terrainMaterial) return;
    const map = this.terrainMaterial.map;
    if (map && map.anisotropy !== anisotropy) {
      map.anisotropy = anisotropy;
      map.needsUpdate = true;
    }
  }

  setWetGround(wet: number): void {
    if (this.terrainMaterial) this.terrainMaterial.roughness = lerp(0.96, 0.72, wet);
  }
}
