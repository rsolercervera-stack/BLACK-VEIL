// BLACK VEIL V3 — Phase A perf bench (reused before/after every V3 phase).
// Runs the real world builders headlessly (no GPU): build times, height()
// cost, and JS-visible (pre-frustum) draw calls / triangles / instances
// per quality preset from the 3 spawns. Frustum culling removes roughly
// half of the off-screen chunk work on a real GPU, so read these as the
// submission upper bound the CPU must walk every frame, not as exact
// renderer.info numbers (the in-game P panel gives those on real HW).
//
// Run:  npx esbuild tools/perf-bench/bench.ts --bundle --platform=node
//         --format=esm --outfile=.bench-out.mjs && node .bench-out.mjs

import { installStub } from './stub';

installStub();

const SEED = 20261220;
const { Terrain } = await import('../../src/terrain');
const { Vegetation } = await import('../../src/vegetation');
const { buildForestProps } = await import('../../src/props');
const { QUALITIES, SPAWNS } = await import('../../src/config');
const THREE = await import('three');

type Obj3D = InstanceType<typeof THREE.Object3D>;

function now(): number { return performance.now(); }

function geoTris(geo: THREE.BufferGeometry): number {
  if (geo.index) return geo.index.count / 3;
  const pos = geo.attributes.position as THREE.BufferAttribute | undefined;
  return pos ? pos.count / 3 : 0;
}

interface SceneStats { draws: number; tris: number; instances: number; casters: number; geos: Set<THREE.BufferGeometry> }

function sceneStats(root: Obj3D, visibleOnly: boolean): SceneStats {
  const out: SceneStats = { draws: 0, tris: 0, instances: 0, casters: 0, geos: new Set() };
  const triCache = new Map<THREE.BufferGeometry, number>();
  root.traverse((o) => {
    const mesh = o as THREE.Mesh;
    if (!mesh.geometry) return;
    if (visibleOnly && !mesh.visible) return;
    out.geos.add(mesh.geometry);
    let t = triCache.get(mesh.geometry);
    if (t === undefined) { t = geoTris(mesh.geometry); triCache.set(mesh.geometry, t); }
    const inst = o as THREE.InstancedMesh;
    const count = typeof inst.count === 'number' && inst.isInstancedMesh ? inst.count : 1;
    out.draws++;
    out.instances += count;
    out.tris += t * count;
    if (mesh.castShadow) out.casters++;
  });
  return out;
}

function bufferBytes(geos: Set<THREE.BufferGeometry>): number {
  let bytes = 0;
  for (const g of geos) {
    const idx = g.index as THREE.BufferAttribute | null;
    if (idx) bytes += idx.array.byteLength;
    for (const name of Object.keys(g.attributes)) {
      bytes += (g.attributes[name] as THREE.BufferAttribute).array.byteLength;
    }
  }
  return bytes;
}

// ---- height() cost ---------------------------------------------------------
const terrain = new Terrain(SEED);
{
  const t0 = now();
  let acc = 0;
  for (let i = 0; i < 20000; i++) {
    const x = ((i * 37) % 1000) - 500;
    const z = ((i * 91) % 1000) - 500;
    acc += terrain.height(x, z);
  }
  const dt = now() - t0;
  console.log(`height(): ${(dt).toFixed(1)} ms / 20000 = ${(dt / 20000 * 1000).toFixed(2)} µs/call (acc ${acc.toFixed(1)})`);
}

// ---- terrain build -----------------------------------------------------------
let t0 = now();
const terrainGroup = terrain.build();
console.log(`terrain.build: ${(now() - t0).toFixed(0)} ms`);
const tStats = sceneStats(terrainGroup, false);
console.log(`terrain: ${tStats.draws} draws, ${Math.round(tStats.tris).toLocaleString()} tris, ${(bufferBytes(tStats.geos) / 1048576).toFixed(1)} MB buffers`);

// ---- vegetation per preset ---------------------------------------------------
t0 = now();
const vegetation = new Vegetation(terrain);
console.log(`vegetation ctor (tree kits): ${(now() - t0).toFixed(0)} ms`);

const spawnList = Object.entries(SPAWNS);
for (const qName of ['low', 'medium', 'high', 'ultra'] as const) {
  const q = QUALITIES[qName];
  t0 = now();
  vegetation.rebuild(q.treeDensity * 1, q.grassDensity * 1);
  const buildMs = now() - t0;
  const all = sceneStats(vegetation.group, false);
  for (const [spawnName, sp] of spawnList) {
    vegetation.updateChunks(sp.x, sp.z, q, q.shadowSize > 0);
    const vis = sceneStats(vegetation.group, true);
    console.log(
      `${qName.padEnd(6)} ${spawnName.padEnd(6)} rebuild ${buildMs.toFixed(0)} ms | visible ${vis.draws} draws, ${(vis.tris / 1e6).toFixed(2)} M tris, ${vis.instances.toLocaleString()} inst, casters ${vis.casters} | all-chunks ${all.draws} draws ${(all.tris / 1e6).toFixed(1)} M tris ${all.instances.toLocaleString()} inst`,
    );
  }
  console.log(`  stats ${JSON.stringify(vegetation.stats)} visibleInstances=${vegetation.visibleInstances}`);
}

// updateChunks cost (per-call CPU walk over all chunks)
{
  const q = QUALITIES.high;
  vegetation.rebuild(1, 1);
  const t1 = now();
  for (let i = 0; i < 20; i++) vegetation.updateChunks(0, 0, q, true);
  console.log(`updateChunks: ${((now() - t1) / 20).toFixed(2)} ms/call (all chunks loop)`);
}

// ---- props -------------------------------------------------------------------
t0 = now();
const props = buildForestProps(terrain, SEED);
const propsMs = now() - t0;
const pStats = sceneStats(props.group, false);
console.log(`props.build: ${propsMs.toFixed(0)} ms | ${pStats.draws} draws, ${Math.round(pStats.tris).toLocaleString()} tris, colliders circles ${props.circles.length} boxes ${props.boxes.length} platforms ${props.platforms.length}`);

// ---- vegetation buffer memory (high, all chunks) ----------------------------
{
  const all = sceneStats(vegetation.group, false);
  console.log(`vegetation buffers (unique geos, geometry data only): ${(bufferBytes(all.geos) / 1048576).toFixed(1)} MB across ${all.geos.size} geometries`);
}
console.log('BENCH OK');
