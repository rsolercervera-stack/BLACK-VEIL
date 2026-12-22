// Instanced vegetation: pine / spruce / birch / dead trees plus far
// impostors, grass tufts, fern cards, rocks, stumps, fallen logs and
// mushrooms. Placement follows moisture, slope, path distance and the
// terrain forest-noise so the woodland feels designed, not sprinkled.

import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { Terrain } from './terrain';
import { WORLD } from './config';
import { SimplexNoise, clamp, mulberry32, smoothstep } from './noise';
import { addWind, barkTexture, birchTexture, colorize, fernTexture, tickWind } from './materials';

export interface SpeciesKit {
  trunkGeo: THREE.BufferGeometry;
  trunkMat: THREE.Material;
  canopyGeo: THREE.BufferGeometry;
  canopyMat: THREE.Material;
}

function xgeo(
  geo: THREE.BufferGeometry,
  x = 0, y = 0, z = 0,
  rx = 0, ry = 0, rz = 0,
  sx = 1, sy = 1, sz = 1,
): THREE.BufferGeometry {
  const m = new THREE.Matrix4().compose(
    new THREE.Vector3(x, y, z),
    new THREE.Quaternion().setFromEuler(new THREE.Euler(rx, ry, rz)),
    new THREE.Vector3(sx, sy, sz),
  );
  geo.applyMatrix4(m);
  return geo;
}

function coneLayers(layers: Array<[number, number, number]>, cBottom: THREE.Color, cTop: THREE.Color): THREE.BufferGeometry {
  const parts: THREE.BufferGeometry[] = [];
  for (const [y, r, h] of layers) {
    const g = new THREE.CylinderGeometry(0.02, r, h, 7, 1);
    g.translate(0, y, 0);
    colorize(g, cBottom, cTop, y - h / 2, y + h / 2);
    parts.push(g);
  }
  return mergeGeometries(parts)!;
}

const windMats: THREE.MeshStandardMaterial[] = [];

function canopyMaterial(
  opts: { windAmp: number; windHeight: number },
): THREE.MeshStandardMaterial {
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

export class Vegetation {
  group = new THREE.Group();
  private terrain: Terrain;
  private kits: Record<'pine' | 'spruce' | 'birch' | 'dead', SpeciesKit>;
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
  stats: ScatterStats = { trees: 0, impostors: 0, grass: 0, ferns: 0, rocks: 0 };

  constructor(terrain: Terrain) {
    this.terrain = terrain;
    this.kits = { pine: buildPine(), spruce: buildSpruce(), birch: buildBirch(), dead: buildDead() };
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
  }

  tickWind(t: number, mult = 1): void {
    for (const m of windMats) tickWind(m, t, mult);
  }

  private instanced(
    geo: THREE.BufferGeometry, mat: THREE.Material,
    mats: THREE.Matrix4[], colors: THREE.Color[] | null,
    castShadow: boolean, name: string,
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
    mesh.name = name;
    mesh.frustumCulled = false;
    return mesh;
  }

  rebuild(treeDensity: number, grassDensity: number): void {
    // clear previous scatter (shared geometries/materials stay alive)
    for (const child of [...this.group.children]) {
      this.group.remove(child);
      if (child instanceof THREE.InstancedMesh) child.dispose();
    }
    const t = this.terrain;
    const rand = mulberry32(777);
    const treeMats: Record<string, THREE.Matrix4[]> = { pine: [], spruce: [], birch: [], dead: [] };
    const treeCols: Record<string, THREE.Color[]> = { pine: [], spruce: [], birch: [], dead: [] };
    const impostorMats: THREE.Matrix4[] = [];
    const impostorCols: THREE.Color[] = [];
    const grassMats: THREE.Matrix4[] = [];
    const grassCols: THREE.Color[] = [];
    const fernMats: THREE.Matrix4[] = [];
    const fernCols: THREE.Color[] = [];
    const rockMats: THREE.Matrix4[] = [];
    const rockCols: THREE.Color[] = [];
    const logMats: THREE.Matrix4[] = [];
    const logCols: THREE.Color[] = [];
    const stumpMats: THREE.Matrix4[] = [];
    const shroomMats: THREE.Matrix4[] = [];

    const m4 = new THREE.Matrix4();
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
        // species by moisture / altitude / chance
        let sp: 'pine' | 'spruce' | 'birch' | 'dead' = 'pine';
        const roll = rand();
        if (roll < 0.028) sp = 'dead';
        else if (roll < 0.19 + (pd < 16 ? 0.12 : 0)) sp = 'birch';
        else if ((moisture > 0.55 && rand() < 0.62) || y > 13) sp = 'spruce';
        const sMax = sp === 'spruce' ? 1.45 : sp === 'birch' ? 1.15 : 1.3;
        const s = 0.8 + rand() * (sMax - 0.8);
        const yaw = rand() * Math.PI * 2;
        const tilt = (rand() - 0.5) * 0.05;
        treeMats[sp].push(compose(x, y - 0.15, z, yaw, tilt, (rand() - 0.5) * 0.05, s, s * (0.9 + rand() * 0.25), s));
        const tint = 0.82 + rand() * 0.36;
        col.setRGB(tint, tint * (0.95 + rand() * 0.1), tint * (0.85 + rand() * 0.12));
        if (sp === 'dead') col.setRGB(1, 1, 1);
        treeCols[sp].push(col.clone());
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
        impostorMats.push(compose(x, y - 0.3, z, rand() * Math.PI * 2, 0, 0, s, s * (1 + rand() * 0.5), s));
        const tint = 0.75 + rand() * 0.4;
        impostorCols.push(col.setRGB(tint, tint, tint * (0.95 + rand() * 0.15)).clone());
      }
    }

    // ---- grass tufts (denser in clearings & near paths) ----
    const capGrass = Math.floor(62000 * grassDensity);
    for (let gx = -520; gx <= 520 && grassMats.length < capGrass; gx += 2.3) {
      for (let gz = -520; gz <= 520 && grassMats.length < capGrass; gz += 2.3) {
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
        grassMats.push(compose(x, y - 0.03, z, rand() * Math.PI * 2, (rand() - 0.5) * 0.12, (rand() - 0.5) * 0.12, s, s * (0.8 + rand() * 0.5), s));
        const dry = rand() > 0.72;
        if (dry) col.setRGB(1.15, 1.02, 0.62);
        else {
          const g = 0.8 + rand() * 0.45;
          col.setRGB(g * 0.9, g, g * 0.72);
        }
        grassCols.push(col.clone());
      }
    }

    // ---- ferns (wet, shaded ground near the stream) ----
    const capFerns = Math.floor(7500 * grassDensity);
    let fernTries = 0;
    while (fernMats.length < capFerns && fernTries++ < capFerns * 9) {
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
      fernMats.push(compose(x, t.height(x, z) - 0.02, z, rand() * Math.PI * 2, 0, 0, s, s, s));
      const g = 0.75 + rand() * 0.5;
      fernCols.push(col.setRGB(g * 0.85, g, g * 0.8).clone());
    }

    // ---- rocks, stumps, fallen logs, mushrooms ----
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
      logMats.push(compose(x, t.height(x, z) + 0.16 * s, z, rand() * Math.PI * 2, 0, 0, s * (0.8 + rand() * 0.9), s, s));
      const g = 0.8 + rand() * 0.4;
      logCols.push(col.setRGB(g, g * 0.95, g * 0.9).clone());
    }

    // silence unused warnings for shared helpers used above
    void clamp;

    const add = (mesh: THREE.InstancedMesh | null) => { if (mesh) this.group.add(mesh); };
    for (const sp of ['pine', 'spruce', 'birch', 'dead'] as const) {
      const kit = this.kits[sp];
      const isDead = sp === 'dead';
      add(this.instanced(kit.trunkGeo, kit.trunkMat, treeMats[sp], isDead ? null : treeCols[sp], true, `BV_Trees_${sp}_trunk`));
      if (!isDead) {
        add(this.instanced(kit.canopyGeo, kit.canopyMat, treeMats[sp], treeCols[sp], true, `BV_Trees_${sp}_canopy`));
      }
    }
    add(this.instanced(this.impostorGeo, this.impostorMat, impostorMats, impostorCols, false, 'BV_Trees_far_impostors'));
    add(this.instanced(this.grassGeo, this.grassMat, grassMats, grassCols, false, 'BV_Grass_tufts'));
    add(this.instanced(this.fernGeo, this.fernMat, fernMats, fernCols, false, 'BV_Ferns'));
    add(this.instanced(this.rockGeo, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.95 }), rockMats, rockCols, true, 'BV_Rocks'));
    add(this.instanced(this.logGeo, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 1 }), logMats, logCols, true, 'BV_Fallen_logs'));
    add(this.instanced(this.stumpGeo, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 1 }), stumpMats, null, true, 'BV_Stumps'));
    add(this.instanced(this.shroomGeo, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.9 }), shroomMats, null, false, 'BV_Mushrooms'));

    this.stats = {
      trees: treeMats.pine.length + treeMats.spruce.length + treeMats.birch.length + treeMats.dead.length,
      impostors: impostorMats.length,
      grass: grassMats.length,
      ferns: fernMats.length,
      rocks: rockMats.length,
    };
    // per-scatter diagnostics (console, not gameplay)
    // eslint-disable-next-line no-console
    console.info('[BVForest] vegetation', this.stats);
    void m4;
  }
}
