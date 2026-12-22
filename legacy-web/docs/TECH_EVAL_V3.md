# BLACK VEIL — V3 technology evaluation (Phase K)

Decision log for the V3 overhaul: what shipped, what was evaluated and
rejected, and why. Everything here is free/local tooling only.

## Shipped in V3

| Technology | Where | Notes |
|---|---|---|
| Custom offline lightmap baker | `tools/bake/bake.ts`, `npm run bake` | Software heightfield AO + analytic canopy-shadow projection from the real Terrain/Vegetation builders. Per-weather 512² grids (~350 KB JSON each incl. manifest). Not a path tracer (no Blender in build env); visually grounds forests and replaces far-field shadow cost. |
| Service Worker preload | `public/sw.js` (prod only) | Cache-first for repeat visits/offline; first load unchanged. |
| `renderer.compileAsync` | `src/main.ts` loading sequence | Shader compilation moved behind the loading bar; first-shot stutter removed. |
| Super-chunk instancing | `src/vegetation.ts` (Phase C) | 100 m chunks, one geometry variant per species per chunk. High centre: 2,432 → 690 visible draws (bench). |
| Data-driven weapons/enemies/missions | `src/config/**.json` | Validated schemas; TTK script + vitest for balance regressions. |
| Procedural ragdoll + hitboxes | `src/characters.ts` | Per-limb boxes/spheres, zone multipliers from the weapon defs, collapse animation, pooled blood, optional gore. |
| Convolver reverb + positional bus | `src/audio.ts` (Phase G) | Generated impulse; zone-scaled sends (cabin interior vs exterior). |
| Headless perf bench | `tools/perf-bench/` (`npm run bench`) | DOM-stub harness around the real builders; JS-visible draws/tris/instances per preset. |
| Electron launcher scaffold | `desktop/` | Experimental, explicitly **unvalidated** on target hardware; GPU flags ready for owner testing. |

## Evaluated and rejected (for now)

- **WebGPU renderer** — Three.js WebGPURenderer is still maturing;
  our wind/fade `onBeforeCompile` materials and composer stack would
  need a rewrite with real regression risk and no measured benefit on
  the target (RTX-class, WebGL2 is driver-mature). Revisit when
  upstream stabilises; the bottleneck analysis (Phase A) shows draw
  submission and fill-rate, not API overhead, dominate.
- **Cascaded shadow maps (CSM)** — the 150 m dynamic shadow ring plus
  baked canopy shadows cover the tactical view distances; CSM would
  add complexity and extra depth renders for negligible gain here.
- **BVH raycasting (three-mesh-bvh)** — shots resolve analytically
  against the heightfield + prop colliders in O(colliders) with tiny
  constants; a BVH only matters for dense mesh raycasts we don't do.
- **KTX2 / Meshopt / Draco compression** — the world is fully
  procedural (no binary meshes/textures to compress). If GLB assets
  are ever adopted, KTX2 (textures) + Meshopt (geometry) is the
  documented upgrade path.
- **Rapier rigid-body ragdoll** — the procedural collapse reads well
  at tactical distances and cannot explode the physics step. Rapier
  remains the documented upgrade path if close-up death playback
  becomes a priority; hitboxes already match the bone layout such a
  swap would need.
- **Navmesh (recast)** — bots steer on the heightfield with LOS
  sampling and prop-circle avoidance; the maps are open forest, so a
  navmesh adds build complexity without changing behaviour. Revisit
  if interior-heavy maps arrive.
- **Path-traced baking (Cycles/Blender)** — not available in the
  build environment and disproportionate for vertex-colour grids;
  the software baker stamps the same builders the game renders.

## Test tooling status

- `npm test` — vitest unit tests (ballistics/TTK invariants).
- `npm run bench` — headless volume/build-cost bench (Phase A/C numbers).
- `npm run ttk` — TTK table for all weapon JSONs.
- `npm run bake` — regenerate light grids after terrain/seed changes.
- Real-GPU FPS/1% lows: owner captures via the in-game `P` profiler
  (panel live in browser); sandbox has no GPU and never claims to.
