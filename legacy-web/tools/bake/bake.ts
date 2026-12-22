// BLACK VEIL V3 Phase B — offline light bake (npm run bake).
// Runs the REAL world builders headlessly (Terrain + Vegetation at
// High density, seed 20261220) and renders, per weather preset:
//   light-<weather>.json — single-channel u8 grid (512² over ±520 m,
//   ~2 m/texel): baked terrain AO (concavity + moisture) multiplied by
//   projected canopy shadows of every scattered tree, sun-offset per
//   preset. Runtime multiplies terrain vertex colours by this grid
//   (0 runtime lighting cost) — the "baked canopy shadow/AO" layer.
//
// Honest scope: this is a software baker (heightfield AO + analytic
// canopy projection), not a path-traced Cycles bake — there is no
// Blender/Cycles in the build environment and the scene is procedural.
// What it buys on GPU: static shadows/AO for terrain far field without
// drawing 18.9 M tris of vegetation into the shadow map. Dynamic
// near-field shadows (props, characters, near trees) stay real-time.
//
// Run: npm run bake   (esbuild-bundles this file, then node executes it)

import { installStub } from '../perf-bench/stub';
import { mkdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

installStub();

const SEED = 20261220;
const SIZE = 512;
const EXTENT = 520;
const DEG = Math.PI / 180;

const { Terrain } = await import('../../src/terrain');
const { Vegetation } = await import('../../src/vegetation');
const { WEATHERS } = await import('../../src/config');
const THREE = await import('three');

// NOTE: the bundle runs from the forest-map root (npm run bake), so
// resolve outputs from cwd — import.meta.url points at the bundle.
void dirname; void fileURLToPath;
const outDir = join(process.cwd(), 'public', 'baked');
mkdirSync(outDir, { recursive: true });

const terrain = new Terrain(SEED);
const vegetation = new Vegetation(terrain);
vegetation.rebuild(1.0, 1.0);

// Collect tree instances (canopy casters): position + scale from matrices.
interface TreeInstance { x: number; z: number; scale: number }
const trees: TreeInstance[] = [];
vegetation.group.traverse((o) => {
  const im = o as THREE.InstancedMesh;
  if (!im.isInstancedMesh) return;
  const m = new THREE.Matrix4();
  // tree geometries are already metre-sized (instance scale ~1);
  // classify by world height: geometry height × scale > 5 m = tree.
  im.geometry.computeBoundingBox();
  const geoH = (im.geometry.boundingBox?.max.y ?? 0) - (im.geometry.boundingBox?.min.y ?? 0);
  for (let i = 0; i < im.count; i++) {
    im.getMatrixAt(i, m);
    const e = m.elements;
    const scale = Math.sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
    if (geoH * scale < 5) continue; // shrubs/rocks/mushrooms don't cast canopy shadows
    trees.push({ x: e[12], z: e[14], scale: Math.max(0.6, scale) });
  }
});
console.log(`bake: ${trees.length} canopy casters`);

// Base AO per texel (weather independent): concavity + moisture darkening.
const baseAO = new Float32Array(SIZE * SIZE);
{
  const texel = (EXTENT * 2) / SIZE;
  for (let j = 0; j < SIZE; j++) {
    const z = -EXTENT + (j + 0.5) * texel;
    for (let i = 0; i < SIZE; i++) {
      const x = -EXTENT + (i + 0.5) * texel;
      const h = terrain.height(x, z);
      const avg = (terrain.height(x - 3, z) + terrain.height(x + 3, z)
        + terrain.height(x, z - 3) + terrain.height(x, z + 3)) / 4;
      const concave = Math.max(0, avg - h);
      const moist = terrain.moisture(x, z);
      let ao = 1 - concave * 0.05 - Math.max(0, moist - 0.4) * 0.18;
      if (h < -0.7) ao *= 0.8; // lake/stream bed
      baseAO[j * SIZE + i] = Math.max(0.45, Math.min(1, ao));
    }
  }
}

function sunDir(azDeg: number, elDeg: number): { x: number; y: number; z: number } {
  const el = elDeg * DEG;
  const az = azDeg * DEG;
  return { x: Math.sin(az) * Math.cos(el), y: Math.sin(el), z: -Math.cos(az) * Math.cos(el) };
}

const weatherNames = ['dawn', 'dusk', 'overcast', 'night'] as const;
const manifestWeathers: string[] = [];
for (const name of weatherNames) {
  const w = WEATHERS[name];
  const sun = sunDir(w.sunElevationDeg, w.sunAzimuthDeg);
  const strength = name === 'overcast' ? 0.35 : name === 'night' ? 0.18 : 0.62;
  const coverage = new Float32Array(SIZE * SIZE);
  const texel = (EXTENT * 2) / SIZE;
  for (const t of trees) {
    const hgt = t.scale * 11;
    const ox = (-sun.x / Math.max(0.12, sun.y)) * hgt;
    const oz = (-sun.z / Math.max(0.12, sun.y)) * hgt;
    const cx = t.x + ox;
    const cz = t.z + oz;
    const r = Math.max(2.5, t.scale * 3.4);
    const i0 = Math.max(0, Math.floor((cx - r + EXTENT) / texel));
    const i1 = Math.min(SIZE - 1, Math.ceil((cx + r + EXTENT) / texel));
    const j0 = Math.max(0, Math.floor((cz - r + EXTENT) / texel));
    const j1 = Math.min(SIZE - 1, Math.ceil((cz + r + EXTENT) / texel));
    for (let j = j0; j <= j1; j++) {
      const wz = -EXTENT + (j + 0.5) * texel;
      for (let i = i0; i <= i1; i++) {
        const wx = -EXTENT + (i + 0.5) * texel;
        const d = Math.hypot(wx - cx, wz - cz);
        if (d >= r) continue;
        const fall = 1 - (d / r) * (d / r);
        const idx = j * SIZE + i;
        coverage[idx] = Math.min(1, coverage[idx] + fall * 0.55);
      }
    }
  }
  const out = new Uint8Array(SIZE * SIZE);
  for (let k = 0; k < out.length; k++) {
    const v = baseAO[k] * (1 - coverage[k] * strength);
    out[k] = Math.round(Math.max(0, Math.min(1, v)) * 255);
  }
  const payload = {
    size: SIZE, extent: EXTENT, encoding: 'u8-base64',
    data: Buffer.from(out).toString('base64'),
  };
  writeFileSync(join(outDir, `light-${name}.json`), JSON.stringify(payload));
  manifestWeathers.push(name);
  console.log(`bake: light-${name}.json written`);
}

writeFileSync(join(outDir, 'manifest.json'), JSON.stringify({
  seed: SEED, size: SIZE, extent: EXTENT, weathers: manifestWeathers,
  generatedBy: 'npm run bake (tools/bake/bake.ts)',
}, null, 2));
console.log('BAKE OK ->', outDir);
