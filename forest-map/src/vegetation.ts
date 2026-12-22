// Instanced vegetation with spatial chunking and distance LOD:
// pine / spruce / birch / dead trees plus far impostors, grass tufts,
// fern cards, rocks, stumps, fallen logs and mushrooms. Placement
// follows moisture, slope, path distance and terrain forest-noise.
//
// Performance design (HOTFIX-perf): instances are bucketed into 60 m
// chunks, each with its own InstancedMesh and an explicit bounding
// sphere, so frustum culling works per chunk (main + shadow passes).
// A throttled updateChunks() pass toggles visibility by distance and
// swaps near/far LOD geometry per chunk, and only near chunks cast
// shadows. The scatter rules are unchanged from the first version.

import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { Terrain } from './terrain';
import { WORLD, QualityPreset } from './config';
import { mulberry32, smoothstep } from './noise';
import { addWind, barkTexture, birchTexture, colorize, fernTexture, tickWind } from './materials';

export interface SpeciesKit {
  trunkGeo: THREE.BufferGeometry;
  trunkMat: THREE.Material;
  canopyGeo: THREE.BufferGeometry;
  canopyMat: THREE.Material;
}

type SpeciesKey = 'pine' | 'spruce' | 'birch' | 'dead';
export const CHUNK_SIZE = 60;
const CHUNK_ORIGIN = -960;

function coneLayers(layers: Array<[number, number, number]>, cBottom: THREE.Color, cTop: THREE.Color, radial = 7): THREE.BufferGeometry {
  const parts: THREE.BufferGeometry[] = [];
  for (const [y, r, h] of layers) {
    const g = new THREE.CylinderGeometry(0.02, r, h, radial, 1);
    g.translate(0, y, 0);
    colorize(g, cBottom, cTop, y - h / 2, y + h / 2);
    parts.push(g);
  }
  return mergeGeometries(parts)!;
}

const windMats: THREE.MeshStandardMaterial[] = [];

function canopyMaterial(opts: { windAmp: number; windHeight: number }): THREE.MeshStandardMaterial {
  const m = new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.95, metalness: 0 });
  addWind(m, opts.windAmp, opts.windHeight);
  windMats.push(m);
  return m;
}

function buildPine(): SpeciesKit {
  const trunkGeo = new THREE.CylinderGeometry(0.15, 0.34, 5.4, 6);
  trunkGeo.translate(0, 2.7, 0);
  const trunkMat = new THREE.MeshStandardMaterial({ map: barkTexture('#6e4a32', '#3f2817', 21), roughness: 0.95 });
  const canopyGeo = coneLayers(
    [[5.2, 2.7, 4.4], [7.4, 2.05, 3.8], [9.6, 1.35, 3.2]],
    new THREE.Color(0x2c4423), new THREE.Color(0x4a6334),
  );
  return { trunkGeo, trunkMat, canopyGeo, canopyMat: canopyMaterial({ windAmp: 0.35, windHeight: 11 }) };
}

function buildSpruce(): SpeciesKit {
  const trunkGeo = new THREE.CylinderGeometry(0.11, 0.26, 6.4, 6);
  trunkGeo.translate(0, 3.2, 0);
  const trunkMat = new THREE.MeshStandardMaterial({ map: barkTexture('#5b4636', '#33241a', 29), roughness: 0.95 });
  const canopyGeo = coneLayers(
    [[4.6, 2.25, 3.8], [6.8, 1.8, 3.4], [8.9, 1.3, 3.0], [11.0, 0.8, 2.4]],
    new THREE.Color(0x20371c), new THREE.Color(0x354d2a),
  );
  return { trunkGeo, trunkMat, canopyGeo, canopyMat: canopyMaterial({ windAmp: 0.22, windHeight: 12.5 }) };
}

function buildBirch(): SpeciesKit {
  const trunkGeo = new THREE.CylinderGeometry(0.11, 0.19, 7.2, 6);
  trunkGeo.translate(0, 3.6, 0);
  const trunkMat = new THREE.MeshStandardMaterial({ map: birchTexture(), roughness: 0.85 });
  const parts: THREE.BufferGeometry[] = [];
  const blobs: Array<[number, number, number, number]> = [
    [0, 8.6, 0, 1.75], [0.95, 7.5, 0.35, 1.3], [-0.85, 7.9, -0.45, 1.45],
  ];
  for (const [x, y, z, r] of blobs) {
    const g = new THREE.IcosahedronGeometry(r, 0);
    g.scale(1, 1.28, 1);
    g.translate(x, y, z);
    colorize(g, new THREE.Color(0x5f7434), new THREE.Color(0x93a355), y - r, y + r);
    parts.push(g);
  }
  return { trunkGeo, trunkMat, canopyGeo: mergeGeometries(parts)!, canopyMat: canopyMaterial({ windAmp: 0.55, windHeight: 9.5 }) };
}

function buildDead(): SpeciesKit {
  const parts: THREE.BufferGeometry[] = [];
  const trunk = new THREE.CylinderGeometry(0.08, 0.3, 6.6, 6);
  trunk.translate(0, 3.3, 0);
  parts.push(trunk);
  const branchSpecs: Array<[number, number, number, number]> = [
    [0.9, 4.6, 0, 0.9], [-0.8, 5.4, 0.4, 2.4], [0.3, 5.9, -0.7, 4.2], [-0.4, 4.1, -0.5, 5.3],
  ];
  for (const [x, y, z, rz] of branchSpecs) {
    const b = new THREE.CylinderGeometry(0.02, 0.07, 2.1, 5);
    b.translate(0, 1.05, 0);
    b.rotateZ(rz * 0.9);
    b.translate(x * 0.4, y, z * 0.4);
    parts.push(b);
  }
  const geo = mergeGeometries(parts)!;
  colorize(geo, new THREE.Color(0x8a8378), new THREE.Color(0xa39a8b), 0, 6.6);
  const mat = new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 1 });
  return { trunkGeo: geo, trunkMat: mat, canopyGeo: geo, canopyMat: mat };
}

/** Cheap single-geometry far LOD per species (vertex colours, one material). */
function buildFarGeos(): Record<SpeciesKey, THREE.BufferGeometry> {
  const bark = new THREE.Color(0x5d4630);
  const pineTrunk = new THREE.CylinderGeometry(0.14, 0.3, 5.2, 5);
  pineTrunk.translate(0, 2.6, 0);
  colorize(pineTrunk, bark);
  const pine = mergeGeometries([
    pineTrunk,
    coneLayers([[5.8, 2.5, 4.2], [8.6, 1.7, 3.4]], new THREE.Color(0x2c4423), new THREE.Color(0x4a6334), 6),
  ])!;

  const spruceTrunk = new THREE.CylinderGeometry(0.1, 0.24, 6.2, 5);
  spruceTrunk.translate(0, 3.1, 0);
  colorize(spruceTrunk, new THREE.Color(0x53402c));
  const spruce = mergeGeometries([
    spruceTrunk,
    coneLayers([[5.2, 2.1, 3.6], [7.6, 1.6, 3.2], [9.8, 1.0, 2.8]], new THREE.Color(0x20371c), new THREE.Color(0x354d2a), 6),
  ])!;

  const birchTrunk = new THREE.CylinderGeometry(0.1, 0.17, 7.0, 5);
  birchTrunk.translate(0, 3.5, 0);
  colorize(birchTrunk, new THREE.Color(0xddd8cc));
  const birchBlob = new THREE.IcosahedronGeometry(1.9, 0);
  birchBlob.scale(1, 1.3, 1);
  birchBlob.translate(0, 8.4, 0);
  colorize(birchBlob, new THREE.Color(0x5f7434), new THREE.Color(0x93a355), 6.5, 10.3);
  // icosahedra are non-indexed: match the indexed cylinder trunk first
  const birch = mergeGeometries([birchTrunk.toNonIndexed(), birchBlob])!;

  const deadTrunk = new THREE.CylinderGeometry(0.07, 0.26, 6.2, 5);
  deadTrunk.translate(0, 3.1, 0);
  colorize(deadTrunk, new THREE.Color(0x8a8378), new THREE.Color(0xa39a8b), 0, 6.2);

  return { pine, spruce, birch, dead: deadTrunk };
}

function buildImpostor(): THREE.BufferGeometry {
  const trunk = new THREE.CylinderGeometry(0.14, 0.3, 3.2, 5);
  trunk.translate(0, 1.6, 0);
  colorize(trunk, new THREE.Color(0x4a3826));
  const cone = new THREE.CylinderGeometry(0.05, 2.5, 8.6, 6);
  cone.translate(0, 6.4, 0);
  colorize(cone, new THREE.Color(0x273d24), new THREE.Color(0x3d5530), 2.1, 10.7);
  return mergeGeometries([trunk, cone])!;
}

function grassTuftGeometry(): THREE.BufferGeometry {
  const parts: THREE.BufferGeometry[] = [];
  for (let i = 0; i < 5; i++) {
    const blade = new THREE.PlaneGeometry(0.1, 0.55, 1, 2);
    blade.translate(0, 0.27, 0);
    const p = blade.attributes.position as THREE.BufferAttribute;
    for (let v = 0; v < p.count; v++) {
      const y = p.getY(v);
      p.setX(v, p.getX(v) + (y / 0.55) * (y / 0.55) * 0.16);
    }
    blade.computeVertexNormals();
    blade.rotateY((i / 5) * Math.PI * 2);
    blade.translate(Math.cos(i * 2.4) * 0.07, 0, Math.sin(i * 2.4) * 0.07);
    colorize(blade, new THREE.Color(0x3d5426), new THREE.Color(0x86955a), 0, 0.6);
    parts.push(blade);
  }
  return mergeGeometries(parts)!;
}

function fernGeometry(): THREE.BufferGeometry {
  const a = new THREE.PlaneGeometry(1.15, 0.85);
  a.translate(0, 0.42, 0);
  const b = a.clone();
  b.rotateY(Math.PI / 2);
  return mergeGeometries([a, b])!;
}

export interface ScatterStats { trees: number; impostors: number; grass: number; ferns: number; rocks: number; }

interface InstBucket { m: THREE.Matrix4[]; c: THREE.Color[]; }
interface ChunkBucket {
  kx: number; kz: number;
  trees: Record<SpeciesKey, InstBucket>;
  grass: InstBucket;
  fern: InstBucket;
  impostor: InstBucket;
}
interface ChunkTreeItem {
  near: THREE.InstancedMesh[];
  far: THREE.InstancedMesh | null;
  count: number;
}
interface Chunk {
  cx: number; cz: number; cy: number; radius: number;
  trees: ChunkTreeItem[];
  impostors: Array<{ mesh: THREE.InstancedMesh; count: number }>;
  grass: THREE.InstancedMesh | null; grassCount: number;
  fern: THREE.InstancedMesh | null; fernCount: number;
}

interface FadeUniforms { uFadeA: { value: number }; uFadeB: { value: number }; }

/**
 * Screen-door (dither) distance fade for LOD transitions: fragments
 * fade in/out by view depth around the boundary instead of popping.
 * 'out' materials (near LOD, grass) fade away with distance; 'in'
 * materials (far LOD) fade in. Chains over any existing
 * onBeforeCompile (wind) and keeps its program cache key distinct.
 */
function injectDistanceFade(mat: THREE.MeshStandardMaterial, uniforms: FadeUniforms, mode: 'in' | 'out'): void {
  const prevCompile = mat.onBeforeCompile;
  const prevKey = mat.customProgramCacheKey;
  mat.onBeforeCompile = (shader, renderer) => {
    if (prevCompile) prevCompile(shader, renderer);
    shader.uniforms.uBvFadeA = uniforms.uFadeA;
    shader.uniforms.uBvFadeB = uniforms.uFadeB;
    shader.vertexShader = shader.vertexShader
      .replace('#include <common>', '#include <common>\nvarying float vBvViewZ;')
      .replace('#include <project_vertex>', '#include <project_vertex>\nvBvViewZ = -mvPosition.z;');
    const alpha = mode === 'in'
      ? 'smoothstep(uBvFadeA, uBvFadeB, vBvViewZ)'
      : '(1.0 - smoothstep(uBvFadeA, uBvFadeB, vBvViewZ))';
    shader.fragmentShader = shader.fragmentShader
      .replace('#include <common>', '#include <common>\nvarying float vBvViewZ;\nuniform float uBvFadeA;\nuniform float uBvFadeB;\nfloat bvHash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }')
      .replace('#include <clipping_planes_fragment>', `#include <clipping_planes_fragment>\n{ float bvAlpha = ${alpha}; if (bvHash12(gl_FragCoord.xy) > bvAlpha) discard; }`);
  };
  mat.customProgramCacheKey = () => `${prevKey.call(mat)}|bv-fade-${mode}`;
}

export class Vegetation {
  group = new THREE.Group();
  private terrain: Terrain;
  private kits: Record<SpeciesKey, SpeciesKit>;
  private farGeos: Record<SpeciesKey, THREE.BufferGeometry>;
  private farMat: THREE.MeshStandardMaterial;
  private impostorGeo: THREE.BufferGeometry;
  private impostorMat: THREE.MeshStandardMaterial;
  private grassGeo: THREE.BufferGeometry;
  private grassMat: THREE.MeshStandardMaterial;
  private fernGeo: THREE.BufferGeometry;
  private fernMat: THREE.MeshStandardMaterial;
  private rockGeo: THREE.BufferGeometry;
  private logGeo: THREE.BufferGeometry;
  private stumpGeo: THREE.BufferGeometry;
  private shroomGeo: THREE.BufferGeometry;
  private chunks: Chunk[] = [];
  /** Shared LOD cross-fade ranges (metres of view depth), set per quality. */
  private lodUniforms: FadeUniforms = { uFadeA: { value: 170 }, uFadeB: { value: 200 } };
  private grassUniforms: FadeUniforms = { uFadeA: { value: 142 }, uFadeB: { value: 158 } };
  stats: ScatterStats = { trees: 0, impostors: 0, grass: 0, ferns: 0, rocks: 0 };
  /** Instances in JS-visible chunks (pre-frustum estimate for the profiler). */
  visibleInstances = 0;
  /** Set when a chunk cast-shadow toggle changed; the renderer should re-render shadows. */
  shadowDirty = false;

  constructor(terrain: Terrain) {
    this.terrain = terrain;
    this.kits = { pine: buildPine(), spruce: buildSpruce(), birch: buildBirch(), dead: buildDead() };
    this.farGeos = buildFarGeos();
    this.farMat = canopyMaterial({ windAmp: 0.18, windHeight: 10 });
    this.impostorGeo = buildImpostor();
    this.impostorMat = canopyMaterial({ windAmp: 0.18, windHeight: 11 });

    this.grassGeo = grassTuftGeometry();
    this.grassMat = new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 1, side: THREE.DoubleSide });
    addWind(this.grassMat, 0.55, 0.75);
    windMats.push(this.grassMat);

    this.fernGeo = fernGeometry();
    this.fernMat = new THREE.MeshStandardMaterial({
      map: fernTexture(), alphaTest: 0.42, side: THREE.DoubleSide, roughness: 1,
    });

    // rock: jittered icosahedron
    this.rockGeo = new THREE.IcosahedronGeometry(1, 0);
    {
      const rand = mulberry32(4242);
      const p = this.rockGeo.attributes.position as THREE.BufferAttribute;
      const seen = new Map<string, [number, number, number]>();
      for (let i = 0; i < p.count; i++) {
        const key = `${p.getX(i).toFixed(3)},${p.getY(i).toFixed(3)},${p.getZ(i).toFixed(3)}`;
        let v = seen.get(key);
        if (!v) {
          v = [p.getX(i) * (0.78 + rand() * 0.45), p.getY(i) * (0.62 + rand() * 0.4), p.getZ(i) * (0.78 + rand() * 0.45)];
          seen.set(key, v);
        }
        p.setXYZ(i, v[0], v[1], v[2]);
      }
      this.rockGeo.computeVertexNormals();
      colorize(this.rockGeo, new THREE.Color(0x7c7e79), new THREE.Color(0x9a9c94), -1, 1);
    }
    this.logGeo = new THREE.CylinderGeometry(0.2, 0.24, 5.2, 7);
    this.logGeo.rotateZ(Math.PI / 2);
    colorize(this.logGeo, new THREE.Color(0x5f4630), new THREE.Color(0x74573a), -0.25, 0.25);
    this.stumpGeo = new THREE.CylinderGeometry(0.34, 0.42, 0.55, 8);
    this.stumpGeo.translate(0, 0.27, 0);
    colorize(this.stumpGeo, new THREE.Color(0x6b4e33), new THREE.Color(0x9a7c56), 0, 0.55);
    const stem = new THREE.CylinderGeometry(0.035, 0.05, 0.16, 5);
    stem.translate(0, 0.08, 0);
    colorize(stem, new THREE.Color(0xd8cdb4));
    const cap = new THREE.CylinderGeometry(0.02, 0.11, 0.1, 7);
    cap.translate(0, 0.2, 0);
    colorize(cap, new THREE.Color(0xa34a2c), new THREE.Color(0xbf6238), 0.15, 0.25);
    this.shroomGeo = mergeGeometries([stem, cap])!;

    // LOD cross-fade via screen-door dithering (see injectDistanceFade)
    const faded = new Set<THREE.Material>();
    for (const kit of Object.values(this.kits)) {
      for (const m of [kit.trunkMat, kit.canopyMat]) {
        if (faded.has(m)) continue;
        faded.add(m);
        injectDistanceFade(m as THREE.MeshStandardMaterial, this.lodUniforms, 'out');
      }
    }
    injectDistanceFade(this.farMat, this.lodUniforms, 'in');
    injectDistanceFade(this.grassMat, this.grassUniforms, 'out');
  }

  tickWind(t: number, mult = 1): void {
    for (const m of windMats) tickWind(m, t, mult);
  }

  private instanced(
    geo: THREE.BufferGeometry, mat: THREE.Material,
    mats: THREE.Matrix4[], colors: THREE.Color[] | null,
    castShadow: boolean, name: string,
    wideBounds = false,
  ): THREE.InstancedMesh | null {
    if (mats.length === 0 || !geo) return null;
    const mesh = new THREE.InstancedMesh(geo, mat, mats.length);
    for (let i = 0; i < mats.length; i++) {
      mesh.setMatrixAt(i, mats[i]);
      if (colors) mesh.setColorAt(i, colors[i]);
    }
    mesh.instanceMatrix.needsUpdate = true;
    if (mesh.instanceColor) mesh.instanceColor.needsUpdate = true;
    mesh.castShadow = castShadow;
    mesh.receiveShadow = true;
    mesh.matrixAutoUpdate = false; // instances carry world transforms; mesh sits at origin
    mesh.name = name;
    // Chunked meshes get explicit bounding spheres (set by the caller);
    // wide/global scatter stays unculled. Note: mesh.boundingBox (used
    // by the shadow pass) is only computed for globally-scattered
    // meshes; chunk spheres are in `boundingSphere`.
    mesh.frustumCulled = !wideBounds;
    return mesh;
  }

  private setChunkBounds(mesh: THREE.InstancedMesh, cx: number, cy: number, cz: number): void {
    mesh.boundingSphere = new THREE.Sphere(new THREE.Vector3(cx, cy + 8, cz), CHUNK_SIZE * 0.72 + 16);
  }

  /**
   * Distance/LOD visibility pass over all chunks. Cheap enough (few
   * hundred chunks) to run several times a second; sets shadowDirty
   * when any caster toggled so the renderer can refresh shadow maps.
   */
  updateChunks(camX: number, camZ: number, q: QualityPreset, shadowsOn: boolean): void {
    // dither cross-fade ranges (per-fragment view depth, metres)
    this.lodUniforms.uFadeA.value = q.lodDistance - 15;
    this.lodUniforms.uFadeB.value = q.lodDistance + 15;
    this.grassUniforms.uFadeA.value = q.grassDistance - 8;
    this.grassUniforms.uFadeB.value = q.grassDistance + 8;
    let dirty = false;
    let visible = 0;
    for (const chunk of this.chunks) {
      const dx = camX - chunk.cx;
      const dz = camZ - chunk.cz;
      const dEdge = Math.max(0, Math.sqrt(dx * dx + dz * dz) - chunk.radius);
      for (const item of chunk.trees) {
        // overlap band: near+far both drawn, screen-door dither cross-fades
        const nearVis = dEdge < q.lodDistance + 25;
        const farVis = dEdge > q.lodDistance - 25 && dEdge < q.treeDistance;
        if (nearVis || farVis) visible += item.count;
        for (const mesh of item.near) {
          mesh.visible = nearVis;
          const cast = shadowsOn && nearVis && dEdge < q.shadowDistance;
          if (mesh.castShadow !== cast) {
            mesh.castShadow = cast;
            dirty = true;
          }
        }
        if (item.far) item.far.visible = farVis;
      }
      for (const imp of chunk.impostors) {
        imp.mesh.visible = true; // frustum culling handles these
        visible += imp.count;
      }
      const grassVis = dEdge < q.grassDistance + 10;
      if (chunk.grass) chunk.grass.visible = grassVis;
      if (grassVis) visible += chunk.grassCount;
      if (chunk.fern) chunk.fern.visible = grassVis;
      if (grassVis) visible += chunk.fernCount;
    }
    this.visibleInstances = visible;
    if (dirty) this.shadowDirty = true;
  }

  rebuild(treeDensity: number, grassDensity: number): void {
    // clear previous scatter (shared geometries/materials stay alive)
    for (const child of [...this.group.children]) {
      this.group.remove(child);
      if (child instanceof THREE.InstancedMesh) child.dispose();
    }
    this.chunks = [];
    const t = this.terrain;
    const rand = mulberry32(777);

    const buckets = new Map<string, ChunkBucket>();
    const bucketFor = (x: number, z: number): ChunkBucket => {
      const kx = Math.floor((x - CHUNK_ORIGIN) / CHUNK_SIZE);
      const kz = Math.floor((z - CHUNK_ORIGIN) / CHUNK_SIZE);
      const key = kx + ':' + kz;
      let b = buckets.get(key);
      if (!b) {
        const mk = (): InstBucket => ({ m: [], c: [] });
        b = {
          kx, kz,
          trees: { pine: mk(), spruce: mk(), birch: mk(), dead: mk() },
          grass: mk(), fern: mk(), impostor: mk(),
        };
        buckets.set(key, b);
      }
      return b;
    };

    const rockMats: THREE.Matrix4[] = [];
    const rockCols: THREE.Color[] = [];
    const logMats: THREE.Matrix4[] = [];
    const logCols: THREE.Color[] = [];
    const stumpMats: THREE.Matrix4[] = [];
    const shroomMats: THREE.Matrix4[] = [];
    let totalGrass = 0;

    const q = new THREE.Quaternion();
    const e = new THREE.Euler();
    const v3 = new THREE.Vector3();
    const s3 = new THREE.Vector3();
    const col = new THREE.Color();
    const compose = (x: number, y: number, z: number, yaw: number, tiltX: number, tiltZ: number, sx: number, sy: number, sz: number): THREE.Matrix4 => {
      e.set(tiltX, yaw, tiltZ);
      q.setFromEuler(e);
      v3.set(x, y, z);
      s3.set(sx, sy, sz);
      return new THREE.Matrix4().compose(v3, q, s3);
    };

    const padReject = (x: number, z: number): boolean => {
      const pads: Array<[number, number, number]> = [
        [-30, -385, 52], [0, 0, 40], [35, 395, 56],
      ];
      for (const [px, pz, r] of pads) {
        const dx = x - px, dz = z - pz;
        if (dx * dx + dz * dz < r * r) return true;
      }
      return false;
    };

    // ---- trees inside the playable 1000 m ----
    const step = 3.4;
    for (let gx = -545; gx <= 545; gx += step) {
      for (let gz = -545; gz <= 545; gz += step) {
        const x = gx + (rand() - 0.5) * 3.1;
        const z = gz + (rand() - 0.5) * 3.1;
        const r2 = x * x + z * z;
        if (r2 > 545 * 545) continue;
        const forest = t.forestNoise(x, z);
        const accept = smoothstep(0.22, 0.72, forest) * treeDensity;
        if (rand() > accept) continue;
        const pd = t.pathDistance(x, z);
        if (pd < 4.2) continue;
        if (padReject(x, z)) continue;
        const dl = t.lakeDistance(x, z);
        if (dl < WORLD.lake.radius + 7) continue;
        const ds = t.streamDistance(x, z);
        if (ds < 4.5) continue;
        if (t.slopeAt(x, z) > 0.85) continue;
        const y = t.height(x, z);
        const moisture = t.moisture(x, z);
        let sp: SpeciesKey = 'pine';
        const roll = rand();
        if (roll < 0.028) sp = 'dead';
        else if (roll < 0.19 + (pd < 16 ? 0.12 : 0)) sp = 'birch';
        else if ((moisture > 0.55 && rand() < 0.62) || y > 13) sp = 'spruce';
        const sMax = sp === 'spruce' ? 1.45 : sp === 'birch' ? 1.15 : 1.3;
        const s = 0.8 + rand() * (sMax - 0.8);
        const yaw = rand() * Math.PI * 2;
        const tilt = (rand() - 0.5) * 0.05;
        const bucket = bucketFor(x, z).trees[sp];
        bucket.m.push(compose(x, y - 0.15, z, yaw, tilt, (rand() - 0.5) * 0.05, s, s * (0.9 + rand() * 0.25), s));
        const tint = 0.82 + rand() * 0.36;
        col.setRGB(tint, tint * (0.95 + rand() * 0.1), tint * (0.85 + rand() * 0.12));
        if (sp === 'dead') col.setRGB(1, 1, 1);
        bucket.c.push(col.clone());
      }
    }

    // ---- far impostors on the decorative rim ----
    const step2 = 8.5;
    for (let gx = -880; gx <= 880; gx += step2) {
      for (let gz = -880; gz <= 880; gz += step2) {
        const x = gx + (rand() - 0.5) * 7;
        const z = gz + (rand() - 0.5) * 7;
        const r = Math.sqrt(x * x + z * z);
        if (r < 535 || r > 875) continue;
        if (rand() > smoothstep(0.3, 0.75, t.forestNoise(x, z)) * 1.15) continue;
        const y = t.height(x, z);
        const s = 1.1 + rand() * 0.9;
        const bucket = bucketFor(x, z).impostor;
        bucket.m.push(compose(x, y - 0.3, z, rand() * Math.PI * 2, 0, 0, s, s * (1 + rand() * 0.5), s));
        const tint = 0.75 + rand() * 0.4;
        bucket.c.push(col.setRGB(tint, tint, tint * (0.95 + rand() * 0.15)).clone());
      }
    }

    // ---- grass tufts (denser in clearings & near paths) ----
    const capGrass = Math.floor(62000 * grassDensity);
    for (let gx = -520; gx <= 520 && totalGrass < capGrass; gx += 2.3) {
      for (let gz = -520; gz <= 520 && totalGrass < capGrass; gz += 2.3) {
        const x = gx + (rand() - 0.5) * 2.1;
        const z = gz + (rand() - 0.5) * 2.1;
        if (x * x + z * z > 520 * 520) continue;
        const pd = t.pathDistance(x, z);
        if (pd < 1.7) continue;
        if (t.lakeDistance(x, z) < WORLD.lake.radius + 2) continue;
        if (t.streamDistance(x, z) < 2.2) continue;
        const moist = t.moisture(x, z);
        const open = 1 - t.forestNoise(x, z);
        const p = (0.16 + open * 0.5 + moist * 0.34) * grassDensity;
        if (rand() > p) continue;
        const y = t.height(x, z);
        const s = 0.7 + rand() * 0.9;
        const bucket = bucketFor(x, z).grass;
        bucket.m.push(compose(x, y - 0.03, z, rand() * Math.PI * 2, (rand() - 0.5) * 0.12, (rand() - 0.5) * 0.12, s, s * (0.8 + rand() * 0.5), s));
        const dry = rand() > 0.72;
        if (dry) col.setRGB(1.15, 1.02, 0.62);
        else {
          const g = 0.8 + rand() * 0.45;
          col.setRGB(g * 0.9, g, g * 0.72);
        }
        bucket.c.push(col.clone());
        totalGrass++;
      }
    }

    // ---- ferns (wet, shaded ground near the stream) ----
    const capFerns = Math.floor(7500 * grassDensity);
    let fernTotal = 0;
    let fernTries = 0;
    while (fernTotal < capFerns && fernTries++ < capFerns * 9) {
      const a = rand() * Math.PI * 2;
      const rr = Math.sqrt(rand()) * 510;
      const x = Math.cos(a) * rr;
      const z = Math.sin(a) * rr;
      const moist = t.moisture(x, z);
      if (moist < 0.44) continue;
      if (t.pathDistance(x, z) < 2.2) continue;
      if (t.streamDistance(x, z) < 3) continue;
      if (t.lakeDistance(x, z) < WORLD.lake.radius + 3) continue;
      const s = 0.8 + rand() * 1.1;
      const bucket = bucketFor(x, z).fern;
      bucket.m.push(compose(x, t.height(x, z) - 0.02, z, rand() * Math.PI * 2, 0, 0, s, s, s));
      const g = 0.75 + rand() * 0.5;
      bucket.c.push(col.setRGB(g * 0.85, g, g * 0.8).clone());
      fernTotal++;
    }

    // ---- rocks, stumps, fallen logs, mushrooms (global, small counts) ----
    for (let i = 0; i < 24000 && rockMats.length < 1700; i++) {
      const a = rand() * Math.PI * 2;
      const rr = Math.sqrt(rand()) * 640;
      const x = Math.cos(a) * rr;
      const z = Math.sin(a) * rr;
      const nearStream = t.streamDistance(x, z) < 26;
      const steep = t.slopeAt(x, z) > 0.55;
      if (rand() > (nearStream ? 0.5 : steep ? 0.35 : 0.08)) continue;
      if (t.pathDistance(x, z) < 2.4) continue;
      if (t.lakeDistance(x, z) < WORLD.lake.radius + 1) continue;
      const s = 0.35 + rand() * 2.3;
      rockMats.push(compose(x, t.height(x, z) + s * 0.18, z, rand() * Math.PI * 2, (rand() - 0.5) * 0.6, (rand() - 0.5) * 0.6, s, s * (0.6 + rand() * 0.5), s * (0.7 + rand() * 0.5)));
      const mossy = rand() > 0.55;
      if (mossy) col.setRGB(0.62, 0.78, 0.5);
      else { const g = 0.85 + rand() * 0.3; col.setRGB(g, g, g * 0.98); }
      rockCols.push(col.clone());
    }
    for (let i = 0; i < 9000 && stumpMats.length < 520; i++) {
      const a = rand() * Math.PI * 2;
      const rr = Math.sqrt(rand()) * 505;
      const x = Math.cos(a) * rr;
      const z = Math.sin(a) * rr;
      if (t.forestNoise(x, z) < 0.42 || rand() > 0.4) continue;
      if (t.pathDistance(x, z) < 3 || padReject(x, z)) continue;
      if (t.lakeDistance(x, z) < WORLD.lake.radius + 4 || t.streamDistance(x, z) < 4) continue;
      const s = 0.8 + rand() * 0.9;
      stumpMats.push(compose(x, t.height(x, z) - 0.04, z, rand() * Math.PI * 2, 0, 0, s, s * (0.8 + rand() * 0.5), s));
      if (shroomMats.length < 650 && rand() > 0.55) {
        const n = 2 + Math.floor(rand() * 4);
        for (let k = 0; k < n; k++) {
          const ang = rand() * Math.PI * 2;
          const mx = x + Math.cos(ang) * (0.45 + rand() * 0.5);
          const mz = z + Math.sin(ang) * (0.45 + rand() * 0.5);
          const ms = 0.8 + rand() * 1.1;
          shroomMats.push(compose(mx, t.height(mx, mz) - 0.02, mz, rand() * 6.3, (rand() - 0.5) * 0.3, (rand() - 0.5) * 0.3, ms, ms, ms));
        }
      }
    }
    for (let i = 0; i < 9000 && logMats.length < 560; i++) {
      const a = rand() * Math.PI * 2;
      const rr = Math.sqrt(rand()) * 505;
      const x = Math.cos(a) * rr;
      const z = Math.sin(a) * rr;
      if (t.forestNoise(x, z) < 0.35) continue;
      if (t.pathDistance(x, z) < 3.2 || padReject(x, z)) continue;
      if (t.streamDistance(x, z) < 3.5) continue;
      if (t.lakeDistance(x, z) < WORLD.lake.radius + 3) continue;
      const s = 0.75 + rand() * 0.8;
      logMats.push(compose(x, t.height(x, z) + 0.16 * s, z, rand() * Math.PI * 2, 0, 0, s * (0.8 + rand() * 0.5), s, s));
      const g = 0.8 + rand() * 0.4;
      logCols.push(col.setRGB(g, g * 0.95, g * 0.9).clone());
    }

    // ---- build chunked meshes ----
    const add = (mesh: THREE.InstancedMesh | null) => { if (mesh) this.group.add(mesh); };
    let treeTotal = 0;
    let impostorTotal = 0;
    let fernTotalAll = 0;
    for (const b of buckets.values()) {
      const cx = b.kx * CHUNK_SIZE + CHUNK_ORIGIN + CHUNK_SIZE / 2;
      const cz = b.kz * CHUNK_SIZE + CHUNK_ORIGIN + CHUNK_SIZE / 2;
      const cy = t.height(cx, cz);
      const chunk: Chunk = {
        cx, cz, cy,
        radius: CHUNK_SIZE * 0.72,
        trees: [], impostors: [],
        grass: null, grassCount: 0, fern: null, fernCount: 0,
      };
      const chunkTag = `_${b.kx}x${b.kz}`;
      for (const sp of ['pine', 'spruce', 'birch', 'dead'] as const) {
        const { m, c } = b.trees[sp];
        if (m.length === 0) continue;
        treeTotal += m.length;
        const kit = this.kits[sp];
        const isDead = sp === 'dead';
        const near: THREE.InstancedMesh[] = [];
        const trunk = this.instanced(kit.trunkGeo, kit.trunkMat, m, isDead ? null : c, true, `BV_Trees_${sp}_trunk${chunkTag}`);
        if (trunk) { this.setChunkBounds(trunk, cx, cy, cz); near.push(trunk); add(trunk); }
        if (!isDead) {
          const canopy = this.instanced(kit.canopyGeo, kit.canopyMat, m, c, true, `BV_Trees_${sp}_canopy${chunkTag}`);
          if (canopy) { this.setChunkBounds(canopy, cx, cy, cz); near.push(canopy); add(canopy); }
        }
        const far = this.instanced(this.farGeos[sp], this.farMat, m, c, false, `BV_Trees_${sp}_far${chunkTag}`);
        if (far) { this.setChunkBounds(far, cx, cy, cz); far.visible = false; add(far); }
        chunk.trees.push({ near, far, count: m.length });
      }
      if (b.impostor.m.length > 0) {
        impostorTotal += b.impostor.m.length;
        const imp = this.instanced(this.impostorGeo, this.impostorMat, b.impostor.m, b.impostor.c, false, `BV_Trees_far${chunkTag}`);
        if (imp) { this.setChunkBounds(imp, cx, cy, cz); add(imp); chunk.impostors.push({ mesh: imp, count: b.impostor.m.length }); }
      }
      if (b.grass.m.length > 0) {
        const g = this.instanced(this.grassGeo, this.grassMat, b.grass.m, b.grass.c, false, `BV_Grass${chunkTag}`);
        if (g) { this.setChunkBounds(g, cx, cy, cz); add(g); chunk.grass = g; chunk.grassCount = b.grass.m.length; }
      }
      if (b.fern.m.length > 0) {
        fernTotalAll += b.fern.m.length;
        const f = this.instanced(this.fernGeo, this.fernMat, b.fern.m, b.fern.c, false, `BV_Ferns${chunkTag}`);
        if (f) { this.setChunkBounds(f, cx, cy, cz); add(f); chunk.fern = f; chunk.fernCount = b.fern.m.length; }
      }
      this.chunks.push(chunk);
    }

    // global small scatter (always submitted; tris are negligible)
    add(this.instanced(this.rockGeo, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.95 }), rockMats, rockCols, true, 'BV_Rocks', true));
    add(this.instanced(this.logGeo, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 1 }), logMats, logCols, true, 'BV_Fallen_logs', true));
    add(this.instanced(this.stumpGeo, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 1 }), stumpMats, null, true, 'BV_Stumps', true));
    add(this.instanced(this.shroomGeo, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.9 }), shroomMats, null, false, 'BV_Mushrooms', true));

    this.stats = {
      trees: treeTotal,
      impostors: impostorTotal,
      grass: totalGrass,
      ferns: fernTotalAll,
      rocks: rockMats.length,
    };
    // eslint-disable-next-line no-console
    console.info('[BVForest] vegetation (chunked)', this.stats, 'chunks', this.chunks.length);
  }
}
