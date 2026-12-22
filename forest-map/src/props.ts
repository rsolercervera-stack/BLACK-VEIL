// Structures & props for the three zones plus scattered set dressing:
// north military camp, centre hunting cabin, south logging site,
// bridge, bunker, crashed helicopter, barn ruins, power line, stone
// walls, cover clusters and gameplay objective markers. Everything is
// procedural boxes/cylinders/extrusions with canvas textures.

import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { Terrain } from './terrain';
import { ZONES, WORLD } from './config';
import { mulberry32 } from './noise';
import {
  barkTexture, concreteTexture, rustedMetalTexture, woodPlanksTexture,
} from './materials';

export interface CircleCollider { x: number; z: number; r: number; }
export interface BoxCollider { minX: number; maxX: number; minZ: number; maxZ: number; }
export interface Platform { x: number; z: number; halfX: number; halfZ: number; topY: number; }

export interface PropsResult {
  group: THREE.Group;
  circles: CircleCollider[];
  boxes: BoxCollider[];
  platforms: Platform[];
  flags: THREE.Vector3[];
  bombSites: THREE.Vector3[];
  embers: THREE.Vector3[]; // fire-pit positions (smoke particles hook)
}

const woodTex = woodPlanksTexture(41);
woodTex.repeat.set(2, 2);
const woodGreyTex = woodPlanksTexture(43, true);
const rustTex = rustedMetalTexture(55);
const concTex = concreteTexture(67);
const barkTex = barkTexture('#6a4a33', '#3d281a', 21);
barkTex.repeat.set(2, 1);

const MAT = {
  wood: new THREE.MeshStandardMaterial({ map: woodTex, roughness: 0.92 }),
  woodDark: new THREE.MeshStandardMaterial({ map: woodTex, color: 0x9a7c62, roughness: 0.95 }),
  woodGrey: new THREE.MeshStandardMaterial({ map: woodGreyTex, roughness: 0.97 }),
  bark: new THREE.MeshStandardMaterial({ map: barkTex, roughness: 1 }),
  cutLog: new THREE.MeshStandardMaterial({ color: 0xb08c5e, roughness: 0.95 }),
  metal: new THREE.MeshStandardMaterial({ map: rustTex, roughness: 0.72, metalness: 0.55 }),
  metalDark: new THREE.MeshStandardMaterial({ color: 0x3c3f42, roughness: 0.55, metalness: 0.8 }),
  concrete: new THREE.MeshStandardMaterial({ map: concTex, roughness: 0.94 }),
  canvas: new THREE.MeshStandardMaterial({ color: 0x5d6146, roughness: 1 }),
  canvasDark: new THREE.MeshStandardMaterial({ color: 0x4c5040, roughness: 1 }),
  tire: new THREE.MeshStandardMaterial({ color: 0x1b1b1b, roughness: 0.95 }),
  glass: new THREE.MeshStandardMaterial({ color: 0x1e2b30, roughness: 0.18, metalness: 0.4 }),
  windowLit: new THREE.MeshStandardMaterial({ color: 0x2a1c0c, emissive: 0xffb469, emissiveIntensity: 0.85, roughness: 0.4 }),
  roof: new THREE.MeshStandardMaterial({ color: 0x4a4038, roughness: 0.95 }),
  sandbag: new THREE.MeshStandardMaterial({ color: 0x77694c, roughness: 1 }),
  stone: new THREE.MeshStandardMaterial({ color: 0x82817a, roughness: 0.97 }),
  hay: new THREE.MeshStandardMaterial({ color: 0xb39b5e, roughness: 1 }),
  ember: new THREE.MeshStandardMaterial({ color: 0x301408, emissive: 0xff6a22, emissiveIntensity: 1.6, roughness: 1 }),
};

class Builder {
  group = new THREE.Group();
  circles: CircleCollider[] = [];
  boxes: BoxCollider[] = [];
  platforms: Platform[] = [];
  terrain: Terrain;
  rand: () => number;

  constructor(terrain: Terrain, seed: number) {
    this.terrain = terrain;
    this.rand = mulberry32(seed + 5000);
  }

  gy(x: number, z: number): number {
    return this.terrain.height(x, z);
  }

  box(
    mat: THREE.Material, w: number, h: number, d: number,
    x: number, y: number, z: number, ry = 0, rx = 0, rz = 0,
  ): THREE.Mesh {
    const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mat);
    m.position.set(x, y, z);
    m.rotation.set(rx, ry, rz);
    m.castShadow = true;
    m.receiveShadow = true;
    this.group.add(m);
    return m;
  }

  cyl(
    mat: THREE.Material, rt: number, rb: number, hgt: number, seg: number,
    x: number, y: number, z: number, ry = 0, rx = 0, rz = 0,
  ): THREE.Mesh {
    const m = new THREE.Mesh(new THREE.CylinderGeometry(rt, rb, hgt, seg), mat);
    m.position.set(x, y, z);
    m.rotation.set(rx, ry, rz);
    m.castShadow = true;
    m.receiveShadow = true;
    this.group.add(m);
    return m;
  }

  prism(mat: THREE.Material, w: number, hgt: number, len: number, x: number, y: number, z: number, ry = 0): THREE.Mesh {
    const shape = new THREE.Shape();
    shape.moveTo(-w / 2, 0);
    shape.lineTo(w / 2, 0);
    shape.lineTo(0, hgt);
    shape.closePath();
    const geo = new THREE.ExtrudeGeometry(shape, { depth: len, bevelEnabled: false });
    geo.translate(0, 0, -len / 2);
    const m = new THREE.Mesh(geo, mat);
    m.position.set(x, y, z);
    m.rotation.y = ry;
    m.castShadow = true;
    m.receiveShadow = true;
    this.group.add(m);
    return m;
  }

  circle(x: number, z: number, r: number): void {
    this.circles.push({ x, z, r });
  }

  boxCollider(x: number, z: number, hw: number, hd: number): void {
    this.boxes.push({ minX: x - hw, maxX: x + hw, minZ: z - hd, maxZ: z + hd });
  }
}

function wheel(b: Builder, x: number, y: number, z: number, r: number, w: number): void {
  b.cyl(MAT.tire, r, r, w, 10, x, y, z, 0, 0, Math.PI / 2);
}

function buildTruck(b: Builder, x: number, z: number, ry: number, bedCanvas: boolean): void {
  const g = new THREE.Group();
  const gy = b.gy(x, z);
  g.position.set(x, gy, z);
  g.rotation.y = ry;
  b.group.add(g);
  const add = (mesh: THREE.Mesh) => { mesh.castShadow = true; mesh.receiveShadow = true; g.add(mesh); return mesh; };
  const bx = (mat: THREE.Material, w: number, h: number, d: number, mx: number, my: number, mz: number) => {
    const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mat);
    m.position.set(mx, my, mz);
    return add(m);
  };
  // chassis + bed + cab + hood
  bx(MAT.metalDark, 2.3, 0.35, 6.4, 0, 0.95, 0);
  bx(MAT.metal, 2.45, 0.85, 3.9, 0, 1.35, -0.95);
  if (bedCanvas) {
    const hood = new THREE.Mesh(new THREE.CylinderGeometry(1.28, 1.28, 3.7, 10, 1, false, 0, Math.PI), MAT.canvas);
    hood.rotation.z = Math.PI / 2;
    hood.rotation.y = Math.PI / 2;
    hood.position.set(0, 1.78, -0.95);
    hood.scale.set(1, 1, 0.62);
    add(hood);
  } else {
    bx(MAT.woodDark, 2.3, 0.5, 3.7, 0, 1.95, -0.95);
  }
  bx(MAT.metal, 2.35, 1.15, 1.7, 0, 1.85, 1.85); // cab
  bx(MAT.glass, 2.15, 0.62, 0.12, 0, 2.1, 2.72);
  bx(MAT.metal, 2.3, 0.8, 1.25, 0, 1.5, 3.15); // hood
  bx(MAT.metalDark, 2.34, 0.4, 0.3, 0, 1.05, 3.8);
  // wheels
  const wr = 0.52;
  for (const [wx, wz] of [[-1.12, 2.7], [1.12, 2.7], [-1.12, -1.9], [1.12, -1.9], [-1.12, -0.9], [1.12, -0.9]] as Array<[number, number]>) {
    const w = new THREE.Mesh(new THREE.CylinderGeometry(wr, wr, 0.34, 10), MAT.tire);
    w.rotation.z = Math.PI / 2;
    w.position.set(wx, wr, wz);
    add(w);
    const hub = new THREE.Mesh(new THREE.CylinderGeometry(0.2, 0.2, 0.38, 8), MAT.metalDark);
    hub.rotation.z = Math.PI / 2;
    hub.position.copy(w.position);
    add(hub);
  }
  b.circle(x, z, 3.4);
}

function buildTent(b: Builder, x: number, z: number, ry: number): void {
  const gy = b.gy(x, z);
  b.prism(MAT.canvas, 3.2, 2.1, 4.4, x, gy, z, ry);
  // door flap + ridge pole
  const dx = Math.sin(ry) * 2.21;
  const dz = Math.cos(ry) * 2.21;
  b.box(MAT.canvasDark, 0.9, 1.5, 0.06, x + dx, gy + 0.78, z + dz, ry);
  b.cyl(MAT.woodDark, 0.04, 0.04, 4.9, 6, x, gy + 2.14, z, ry, 0, Math.PI / 2);
  b.circle(x, z, 2.3);
}

function sandbagWall(b: Builder, x: number, z: number, ry: number, len: number): void {
  const geo = new THREE.SphereGeometry(0.5, 7, 5);
  const mats: THREE.Matrix4[] = [];
  const m4 = new THREE.Matrix4();
  const q = new THREE.Quaternion();
  const e = new THREE.Euler();
  const perRow = Math.floor(len / 0.62);
  for (let row = 0; row < 4; row++) {
    for (let i = 0; i < perRow; i++) {
      const along = -len / 2 + i * 0.62 + (row % 2) * 0.3;
      const lx = Math.cos(ry) * along;
      const lz = -Math.sin(ry) * along;
      const px = x + lx + (b.rand() - 0.5) * 0.08;
      const pz = z + lz + (b.rand() - 0.5) * 0.08;
      const py = b.gy(px, pz) + 0.16 + row * 0.3;
      e.set(0, ry + (b.rand() - 0.5) * 0.4, 0);
      q.setFromEuler(e);
      m4.compose(
        new THREE.Vector3(px, py, pz), q,
        new THREE.Vector3(1.15 + b.rand() * 0.25, 0.52, 0.72),
      );
      mats.push(m4.clone());
    }
  }
  const mesh = new THREE.InstancedMesh(geo, MAT.sandbag, mats.length);
  mats.forEach((m, i) => mesh.setMatrixAt(i, m));
  mesh.instanceMatrix.needsUpdate = true;
  mesh.castShadow = true;
  mesh.receiveShadow = true;
  b.group.add(mesh);
  b.circle(x, z, len / 2);
}

function crates(b: Builder, x: number, z: number, n: number, ryBase = 0): void {
  const gy = b.gy(x, z);
  let cx = x;
  let cz = z;
  for (let i = 0; i < n; i++) {
    const s = 0.75 + b.rand() * 0.5;
    const level = i > 2 ? 1 : 0;
    const px = cx + (b.rand() - 0.5) * 1.6;
    const pz = cz + (b.rand() - 0.5) * 1.6;
    const py = b.gy(px, pz) + s / 2 + level * 0.85;
    b.box(i % 3 === 0 ? MAT.metal : MAT.wood, s, s * 0.85, s, px, py, pz, ryBase + (b.rand() - 0.5) * 0.7);
    if (i === 1) { cx += 1.3; }
    if (i === 3) { cz += 1.2; }
  }
  b.circle(x, z, 1.9);
}

function barrel(b: Builder, x: number, z: number, mat: THREE.Material = MAT.metal): void {
  const gy = b.gy(x, z);
  b.cyl(mat, 0.34, 0.34, 0.95, 10, x, gy + 0.48, z);
  b.cyl(MAT.metalDark, 0.35, 0.35, 0.05, 10, x, gy + 0.72, z);
  b.circle(x, z, 0.5);
}

function buildWatchtower(b: Builder, x: number, z: number): void {
  const gy = b.gy(x, z);
  const legH = 6.2;
  for (const [ox, oz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]] as Array<[number, number]>) {
    const leg = b.cyl(MAT.bark, 0.09, 0.13, legH + 0.6, 6, x + ox * 1.05, gy + legH / 2, z + oz * 1.05);
    leg.rotation.z = -ox * 0.14;
    leg.rotation.x = oz * 0.14;
  }
  // cross braces
  b.box(MAT.woodDark, 3.0, 0.12, 0.12, x, gy + 2.2, z - 1.18, 0, 0, 0.62);
  b.box(MAT.woodDark, 3.0, 0.12, 0.12, x, gy + 2.2, z + 1.18, 0, 0, -0.62);
  b.box(MAT.woodDark, 3.0, 0.12, 0.12, x, gy + 4.0, z - 1.1, 0, 0, -0.62);
  b.box(MAT.woodDark, 3.0, 0.12, 0.12, x, gy + 4.0, z + 1.1, 0, 0, 0.62);
  // platform + rails
  b.box(MAT.wood, 3.3, 0.16, 3.3, x, gy + legH + 0.1, z);
  for (const [w, d, ox, oz] of [[3.3, 0.08, 0, -1.6], [3.3, 0.08, 0, 1.6], [0.08, 3.3, -1.6, 0], [0.08, 3.3, 1.6, 0]] as Array<[number, number, number, number]>) {
    b.box(MAT.woodDark, w, 0.08, d, x + ox, gy + legH + 1.05, z + oz);
    b.box(MAT.woodDark, w, 0.08, d, x + ox, gy + legH + 0.6, z + oz);
  }
  // roof
  const roof = new THREE.Mesh(new THREE.ConeGeometry(3.1, 1.5, 4), MAT.roof);
  roof.position.set(x, gy + legH + 2.5, z);
  roof.rotation.y = Math.PI / 4;
  roof.castShadow = true;
  b.group.add(roof);
  for (const [ox, oz] of [[-1.45, -1.45], [1.45, -1.45], [-1.45, 1.45], [1.45, 1.45]] as Array<[number, number]>) {
    b.cyl(MAT.woodDark, 0.06, 0.06, 1.9, 5, x + ox, gy + legH + 1.0, z + oz);
  }
  // ladder
  for (let i = 0; i < 9; i++) {
    b.box(MAT.woodDark, 0.55, 0.06, 0.1, x + 1.45, gy + 0.7 + i * 0.66, z, 0, 0, -0.16);
  }
  b.circle(x, z, 2.1);
}

function flagMarker(b: Builder, x: number, z: number, color: number): THREE.Vector3 {
  const gy = b.gy(x, z);
  b.cyl(MAT.metalDark, 0.05, 0.07, 6, 8, x, gy + 3, z);
  b.box(MAT.metalDark, 1.7, 0.06, 0.06, x + 0.85, gy + 5.8, z);
  const flag = new THREE.Mesh(
    new THREE.PlaneGeometry(1.6, 1.0, 6, 1),
    new THREE.MeshStandardMaterial({ color, side: THREE.DoubleSide, roughness: 0.9 }),
  );
  const p = flag.geometry.attributes.position as THREE.BufferAttribute;
  for (let i = 0; i < p.count; i++) {
    const fx = p.getX(i);
    p.setZ(i, Math.sin((fx + 0.8) * 3.4) * 0.1 * ((fx + 0.8) / 1.6));
  }
  flag.geometry.computeVertexNormals();
  flag.position.set(x + 0.85, gy + 5.25, z);
  flag.castShadow = true;
  b.group.add(flag);
  const ring = new THREE.Mesh(
    new THREE.RingGeometry(2.6, 3.1, 32),
    new THREE.MeshBasicMaterial({ color, transparent: true, opacity: 0.55, side: THREE.DoubleSide }),
  );
  ring.rotation.x = -Math.PI / 2;
  ring.position.set(x, gy + 0.06, z);
  b.group.add(ring);
  b.circle(x, z, 0.6);
  return new THREE.Vector3(x, gy, z);
}

function bombSite(b: Builder, x: number, z: number): THREE.Vector3 {
  const gy = b.gy(x, z);
  crates(b, x, z, 3, 0.4);
  b.box(MAT.metal, 0.7, 0.7, 0.7, x + 1.1, gy + 0.35, z + 0.4, 0.3);
  b.cyl(MAT.metal, 0.03, 0.03, 1.6, 6, x + 1.1, gy + 1.4, z + 0.4);
  const ring = new THREE.Mesh(
    new THREE.RingGeometry(2.2, 2.6, 32),
    new THREE.MeshBasicMaterial({ color: 0xd43a28, transparent: true, opacity: 0.6, side: THREE.DoubleSide }),
  );
  ring.rotation.x = -Math.PI / 2;
  ring.position.set(x, gy + 0.06, z);
  b.group.add(ring);
  return new THREE.Vector3(x, gy, z);
}


/**
 * Bake every static prop mesh into one merged geometry per material.
 * The Builder creates hundreds of small meshes (crates, planks, fence
 * posts, bridge boards...); merging them cuts props from ~500 draw
 * calls to ~25 with zero visual change: world matrices are baked in
 * (so truck/heli subgroups and later rotation tweaks are honoured),
 * transparent marker rings stay individual, and instanced meshes
 * (sandbags, stone walls) are already single draws and are skipped.
 */
function mergeStaticProps(root: THREE.Group): void {
  root.updateMatrixWorld(true);
  interface Bucket { mat: THREE.Material; geos: THREE.BufferGeometry[]; cast: boolean; receive: boolean; }
  const buckets = new Map<string, Bucket>();
  const sources: THREE.Mesh[] = [];
  root.traverse((o) => {
    if (!(o instanceof THREE.Mesh) || o instanceof THREE.InstancedMesh) return;
    if (Array.isArray(o.material)) return;
    const mat = o.material as THREE.Material;
    if (mat.transparent) return;
    sources.push(o);
    let bucket = buckets.get(mat.uuid);
    if (!bucket) {
      bucket = { mat, geos: [], cast: false, receive: false };
      buckets.set(mat.uuid, bucket);
    }
    let geo = o.geometry.clone();
    if (geo.index) geo = geo.toNonIndexed();
    geo.applyMatrix4(o.matrixWorld);
    bucket.geos.push(geo);
    bucket.cast = bucket.cast || o.castShadow;
    bucket.receive = bucket.receive || o.receiveShadow;
  });
  for (const m of sources) m.removeFromParent();
  // prune subgroup holders (truck / helicopter) left empty
  const prune = (g: THREE.Object3D): void => {
    for (const child of [...g.children]) {
      prune(child);
      if (child instanceof THREE.Group && child.children.length === 0) g.remove(child);
    }
  };
  prune(root);
  let mergedCount = 0;
  for (const bucket of buckets.values()) {
    if (bucket.geos.length === 0) continue;
    const merged = mergeGeometries(bucket.geos, false);
    for (const g of bucket.geos) g.dispose();
    if (!merged) {
      console.warn('[BVForest] prop merge failed for a material; those props are missing');
      continue;
    }
    const mesh = new THREE.Mesh(merged, bucket.mat);
    mesh.castShadow = bucket.cast;
    mesh.receiveShadow = bucket.receive;
    mesh.name = 'BV_Props_merged_' + mergedCount;
    root.add(mesh);
    mergedCount++;
  }
  // static world: freeze local matrices (merged geometry is baked in
  // world space; surviving meshes had their matrices updated above)
  root.traverse((o) => { o.matrixAutoUpdate = false; });
  // eslint-disable-next-line no-console
  console.info('[BVForest] props:', sources.length, 'meshes merged into', mergedCount, 'draw calls');
}

export function buildForestProps(terrain: Terrain, seed: number): PropsResult {
  const b = new Builder(terrain, seed);
  const flags: THREE.Vector3[] = [];
  const bombSites: THREE.Vector3[] = [];
  const embers: THREE.Vector3[] = [];

  // ================= NORTH: abandoned military camp =================
  {
    const { x, z } = ZONES.northCamp;
    buildTent(b, x - 18, z - 10, 0.4);
    buildTent(b, x + 16, z - 16, -0.7);
    buildTent(b, x - 6, z + 20, 1.2);
    buildTruck(b, x + 20, z + 8, 0.5, true);
    buildTruck(b, x - 24, z + 14, -1.9, false);
    buildWatchtower(b, x - 26, z - 22);
    sandbagWall(b, x + 4, z - 26, 0.15, 11);
    sandbagWall(b, x - 30, z + 4, Math.PI / 2.3, 8);
    // generator shed
    const gy = b.gy(x + 12, z + 22);
    b.box(MAT.metal, 2.4, 1.3, 1.4, x + 12, gy + 0.75, z + 22, 0.3);
    b.cyl(MAT.metalDark, 0.09, 0.09, 1.2, 6, x + 12.8, gy + 1.8, z + 22.4, 0, 0, 0.3);
    b.cyl(MAT.metal, 0.3, 0.3, 1.4, 8, x + 13.6, gy + 0.45, z + 21.2, 0, 0, Math.PI / 2);
    b.circle(x + 12, z + 22, 1.8);
    crates(b, x - 12, z - 2, 6, 0.2);
    crates(b, x + 2, z + 12, 4, -0.4);
    barrel(b, x + 26, z - 6); barrel(b, x + 27.2, z - 5.2); barrel(b, x - 20, z + 26);
    // fire pit
    const fx = x - 2, fz = z + 4;
    const fgy = b.gy(fx, fz);
    for (let i = 0; i < 9; i++) {
      const a = (i / 9) * Math.PI * 2;
      b.box(MAT.stone, 0.4, 0.3, 0.35, fx + Math.cos(a) * 0.85, fgy + 0.12, fz + Math.sin(a) * 0.85, a);
    }
    b.box(MAT.ember, 0.8, 0.18, 0.8, fx, fgy + 0.12, fz, 0.4);
    b.cyl(MAT.bark, 0.07, 0.09, 1.4, 6, fx + 0.15, fgy + 0.2, fz, 0, Math.PI / 2.2, 0.4);
    b.cyl(MAT.bark, 0.07, 0.09, 1.4, 6, fx - 0.15, fgy + 0.2, fz + 0.1, 0.7, Math.PI / 2.2, -0.3);
    embers.push(new THREE.Vector3(fx, fgy + 0.3, fz));
    b.circle(fx, fz, 1.1);
    // lantern light
    const lamp = new THREE.PointLight(0xffb469, 14, 22, 2);
    lamp.position.set(fx, fgy + 1.6, fz);
    b.group.add(lamp);
    flags.push(flagMarker(b, x + 8, z - 18, 0xd8b13a));
  }

  // ================= CENTRE: hunting cabin clearing =================
  {
    const { x, z } = ZONES.centerCabin;
    const gy = b.gy(x, z);
    // main two-storey block
    b.box(MAT.wood, 8.5, 3.1, 6.5, x, gy + 1.55, z);
    // upper floor, slightly smaller + balcony on the south face
    b.box(MAT.woodDark, 7.2, 2.5, 5.6, x - 0.4, gy + 4.35, z);
    b.box(MAT.woodDark, 7.4, 0.14, 1.1, x - 0.4, gy + 3.15, z + 3.35);
    for (let i = -3; i <= 3; i++) {
      b.box(MAT.woodDark, 0.09, 0.95, 0.09, x - 0.4 + i * 1.1, gy + 3.65, z + 3.85);
    }
    b.box(MAT.woodDark, 7.4, 0.09, 0.09, x - 0.4, gy + 4.12, z + 3.85);
    // prism roof over everything
    b.prism(MAT.roof, 7.6, 3.0, 9.6, x - 0.2, gy + 5.6, z, Math.PI / 2);
    // chimney
    b.box(MAT.concrete, 0.7, 2.2, 0.7, x + 2.6, gy + 7.6, z - 1.2);
    // windows: warm lit downstairs, dark upstairs
    for (const wx of [-2.8, 2.8]) {
      b.box(MAT.woodDark, 1.15, 1.3, 0.1, x + wx, gy + 1.9, z + 3.28);
      b.box(MAT.windowLit, 0.95, 1.1, 0.12, x + wx, gy + 1.9, z + 3.3);
    }
    b.box(MAT.woodDark, 1.0, 1.15, 0.1, x - 0.4, gy + 4.5, z + 3.42);
    b.box(MAT.glass, 0.82, 0.98, 0.12, x - 0.4, gy + 4.5, z + 3.44);
    b.box(MAT.glass, 0.1, 1.0, 0.9, x + 4.28, gy + 1.9, z);
    // door + porch
    b.box(MAT.woodDark, 1.1, 2.2, 0.12, x, gy + 1.1, z + 3.3);
    b.box(MAT.woodDark, 3.2, 0.12, 1.6, x, gy + 0.12, z + 4.1);
    b.box(MAT.roof, 3.4, 0.1, 1.7, x, gy + 2.55, z + 4.1, 0, 0.28, 0);
    b.cyl(MAT.bark, 0.07, 0.09, 2.5, 6, x - 1.45, gy + 1.25, z + 4.75);
    b.cyl(MAT.bark, 0.07, 0.09, 2.5, 6, x + 1.45, gy + 1.25, z + 4.75);
    b.boxCollider(x, z, 4.5, 3.5);
    // woodshed with stacked firewood
    const sx = x - 8.5, sz = z + 2;
    const sgy = b.gy(sx, sz);
    for (const [ox, oz] of [[-1.6, -1], [1.6, -1], [-1.6, 1], [1.6, 1]] as Array<[number, number]>) {
      b.cyl(MAT.bark, 0.08, 0.1, 2.1, 6, sx + ox, sgy + 1.05, sz + oz);
    }
    b.box(MAT.roof, 3.9, 0.1, 2.8, sx, sgy + 2.3, sz, 0, 0, 0.16);
    for (let row = 0; row < 3; row++) {
      for (let i = 0; i < 6; i++) {
        b.cyl(MAT.bark, 0.11, 0.11, 1.6, 6, sx - 1.25 + i * 0.5, sgy + 0.16 + row * 0.24, sz, 0, Math.PI / 2, 0);
        b.cyl(MAT.cutLog, 0.105, 0.105, 0.03, 6, sx - 1.25 + i * 0.5, sgy + 0.16 + row * 0.24, sz - 0.81, 0, Math.PI / 2, 0);
      }
    }
    b.circle(sx, sz, 2.0);
    // old car (rusted, door ajar)
    const cx = x + 9.5, cz = z + 6;
    const cgy = b.gy(cx, cz);
    b.box(MAT.metal, 1.8, 0.62, 4.3, cx, cgy + 0.75, cz, 0.5);
    b.box(MAT.glass, 1.65, 0.55, 2.0, cx + 0.15, cgy + 1.28, cz - 0.15, 0.5);
    b.box(MAT.metal, 1.75, 0.18, 1.1, cx - Math.sin(0.5) * 1.5, cgy + 0.62, cz - Math.cos(0.5) * 1.5, 0.5);
    wheel(b, cx - 0.85, cgy + 0.34, cz + 1.45, 0.34, 0.22);
    wheel(b, cx + 0.85, cgy + 0.34, cz - 1.45, 0.34, 0.22);
    wheel(b, cx + 0.8, cgy + 0.34, cz + 1.4, 0.34, 0.22);
    b.box(MAT.metal, 0.08, 0.62, 1.05, cx + 1.3, cgy + 1.0, cz + 0.75, 1.15);
    b.circle(cx, cz, 2.3);
    // well
    const wx = x - 6.5, wz = z - 7.5;
    const wgy = b.gy(wx, wz);
    b.cyl(MAT.concrete, 0.85, 0.95, 1.0, 10, wx, wgy + 0.5, wz);
    b.cyl(MAT.metalDark, 0.72, 0.72, 0.1, 10, wx, wgy + 0.92, wz);
    b.cyl(MAT.bark, 0.06, 0.08, 2.4, 6, wx - 0.85, wgy + 1.2, wz);
    b.cyl(MAT.bark, 0.06, 0.08, 2.4, 6, wx + 0.85, wgy + 1.2, wz);
    b.box(MAT.roof, 2.3, 0.08, 1.5, wx, wgy + 2.5, wz, 0, 0, 0.1);
    b.cyl(MAT.woodDark, 0.05, 0.05, 1.5, 6, wx, wgy + 2.1, wz, 0, 0, Math.PI / 2);
    b.circle(wx, wz, 1.2);
    // broken fence lines flanking the clearing
    const fenceRun = (fx: number, fz: number, ry: number, n: number) => {
      for (let i = 0; i < n; i++) {
        if (i === Math.floor(n / 2)) continue; // the gap
        const px = fx + Math.cos(ry) * i * 2.6;
        const pz = fz - Math.sin(ry) * i * 2.6;
        const py = b.gy(px, pz);
        const tilt = (b.rand() - 0.5) * 0.35;
        b.box(MAT.woodGrey, 0.14, 1.25, 0.14, px, py + 0.55, pz, ry, tilt, tilt * 0.6);
        if (i % 2 === 0) {
          const nx = px + Math.cos(ry) * 2.6;
          const nz = pz - Math.sin(ry) * 2.6;
          b.box(MAT.woodGrey, 2.6, 0.1, 0.06, (px + nx) / 2, py + 0.85, (pz + nz) / 2, ry, 0, tilt * 0.4);
        }
      }
    };
    fenceRun(x - 14, z + 10, 0.5, 9);
    fenceRun(x + 16, z - 14, -0.9, 8);
    crates(b, x + 6, z - 6, 4, 0.2);
    barrel(b, x - 6.8, z + 1.5);
    const lamp = new THREE.PointLight(0xffc07a, 10, 20, 2);
    lamp.position.set(x, gy + 2.1, z + 4.4);
    b.group.add(lamp);
    flags.push(flagMarker(b, x + 9, z - 10, 0xe8e8e8));
    // cabin approach sandbag lines (domination point cover)
    sandbagWall(b, x - 2, z + 15, 0.25, 6);
    sandbagWall(b, x + 3, z - 14, -0.2, 5);
    bombSites.push(bombSite(b, x + 30, z - 16));
  }

  // ================= SOUTH: logging site + bridge =================
  {
    const { x, z } = ZONES.southLogging;
    // log stacks (pyramids of long trunks)
    const logStack = (lx: number, lz: number, ry: number) => {
      const rows = [5, 4, 3];
      rows.forEach((count, row) => {
        for (let i = 0; i < count; i++) {
          const off = (i - (count - 1) / 2) * 0.52;
          const px = lx + Math.cos(ry) * off;
          const pz = lz - Math.sin(ry) * off;
          const py = b.gy(px, pz) + 0.28 + row * 0.46;
          const m = b.cyl(MAT.bark, 0.24, 0.26, 6.5, 8, px, py, pz, ry, 0, Math.PI / 2);
          void m;
          const ex = px - Math.sin(ry) * 3.26;
          const ez = pz - Math.cos(ry) * 3.26;
          b.cyl(MAT.cutLog, 0.225, 0.225, 0.04, 8, ex, py, ez, ry, 0, Math.PI / 2);
        }
      });
      b.circle(lx, lz, 3.4);
    };
    logStack(x - 18, z - 6, 0.25);
    logStack(x + 14, z + 16, -0.5);
    logStack(x + 26, z - 20, 1.1);
    // sawmill: deck, blade, guard, log carriage
    const mx = x - 4, mz = z + 14;
    const mgy = b.gy(mx, mz);
    b.box(MAT.woodDark, 7.5, 0.18, 2.2, mx, mgy + 0.85, mz, 0.15);
    for (const [ox, oz] of [[-3.2, -0.8], [3.2, -0.8], [-3.2, 0.8], [3.2, 0.8]] as Array<[number, number]>) {
      b.box(MAT.woodDark, 0.22, 0.9, 0.22, mx + ox, mgy + 0.45, mz + oz, 0.15);
    }
    b.cyl(MAT.bark, 0.26, 0.28, 5.4, 8, mx, mgy + 1.25, mz, 0.15, 0, Math.PI / 2);
    b.cyl(MAT.metalDark, 0.85, 0.85, 0.07, 18, mx - 1.2, mgy + 1.75, mz, 0, 0, Math.PI / 2);
    b.box(MAT.metal, 0.5, 1.1, 1.3, mx - 1.2, mgy + 1.9, mz, 0.15);
    b.box(MAT.metal, 1.2, 0.7, 0.9, mx + 2.8, mgy + 1.35, mz + 1.8, 0.4);
    b.circle(mx, mz, 3.6);
    // loader machine (yoke + tracks + cab + boom)
    const lx2 = x + 16, lz2 = z - 4;
    const lgy = b.gy(lx2, lz2);
    b.box(MAT.metalDark, 2.6, 0.8, 4.2, lx2, lgy + 0.55, lz2, 0.65);
    b.box(MAT.metal, 2.2, 1.5, 2.0, lx2, lgy + 1.6, lz2 + 0.6, 0.65);
    b.box(MAT.glass, 2.0, 0.9, 0.1, lx2 + 0.9, lgy + 1.85, lz2 + 1.5, 0.65);
    const boom = b.box(MAT.metal, 0.45, 0.5, 4.6, lx2 - 1.4, lgy + 2.6, lz2 + 2.6, 0.65);
    boom.rotation.x = -0.62;
    b.cyl(MAT.bark, 0.14, 0.16, 2.2, 6, lx2 - 2.2, lgy + 1.1, lz2 + 4.4, 0.4, 0, 0.9);
    b.circle(lx2, lz2, 3.0);
    // fuel tank on saddles
    const tx = x - 24, tz = z + 20;
    const tgy = b.gy(tx, tz);
    b.cyl(MAT.metal, 0.85, 0.85, 3.4, 12, tx, tgy + 1.25, tz, 0.3, 0, Math.PI / 2);
    b.box(MAT.woodDark, 0.3, 0.8, 1.2, tx - 1.2, tgy + 0.4, tz, 0.3);
    b.box(MAT.woodDark, 0.3, 0.8, 1.2, tx + 1.2, tgy + 0.4, tz, 0.3);
    b.circle(tx, tz, 2.2);
    crates(b, x + 4, z - 16, 5, 0.7);
    barrel(b, x - 12, z - 14); barrel(b, x + 22, z + 24);
    // plank stacks
    for (let s = 0; s < 3; s++) {
      const px = x - 20 + s * 9, pz = z - 26 + (s % 2) * 6;
      const py = b.gy(px, pz);
      for (let layer = 0; layer < 4; layer++) {
        b.box(MAT.woodGrey, 3.2, 0.09, 0.55, px, py + 0.18 + layer * 0.16, pz + (layer % 2) * 0.4 - 0.2, (b.rand() - 0.5) * 0.08);
      }
      b.circle(px, pz, 1.7);
    }
    flags.push(flagMarker(b, x - 10, z - 18, 0xc23b2a));
    bombSites.push(bombSite(b, x - 38, z - 30));

    // ---- wooden bridge over the stream at the main path ----
    const bx0 = ZONES.bridge.x, bz0 = ZONES.bridge.z;
    const bankN = b.gy(bx0, bz0 - 13);
    const bankS = b.gy(bx0, bz0 + 13);
    const deckY = Math.max(bankN, bankS) + 0.55;
    const deckLen = 30;
    for (let i = 0; i < 26; i++) {
      const pz = bz0 - deckLen / 2 + (i + 0.5) * (deckLen / 26);
      const sag = Math.sin(((pz - bz0) / deckLen) * Math.PI) * 0.22;
      b.box(i % 2 ? MAT.woodGrey : MAT.woodDark, 3.4, 0.09, 1.02, bx0, deckY - sag, pz, (b.rand() - 0.5) * 0.03);
    }
    for (const side of [-1.55, 1.55]) {
      b.box(MAT.bark, 0.18, 0.22, deckLen, bx0 + side, deckY - 0.32, bz0);
      b.box(MAT.woodDark, 0.12, 0.12, deckLen, bx0 + side, deckY + 0.95, bz0);
      for (let i = 0; i < 7; i++) {
        const pz = bz0 - deckLen / 2 + 2 + i * ((deckLen - 4) / 6);
        b.box(MAT.woodDark, 0.14, 1.0, 0.14, bx0 + side, deckY + 0.45, pz);
      }
      b.cyl(MAT.bark, 0.22, 0.26, 3.2, 7, bx0 + side, deckY - 1.7, bz0 - 6);
      b.cyl(MAT.bark, 0.22, 0.26, 3.2, 7, bx0 + side, deckY - 1.7, bz0 + 6);
    }
    b.platforms.push({ x: bx0, z: bz0, halfX: 1.8, halfZ: deckLen / 2, topY: deckY + 0.06 });
  }

  // ================= BUNKER (east) =================
  {
    const { x, z } = ZONES.bunker;
    const gy = b.gy(x, z);
    b.box(MAT.concrete, 6.5, 2.6, 4.5, x, gy + 0.7, z, 0.4);
    b.box(MAT.concrete, 7.0, 0.5, 5.0, x, gy + 2.15, z, 0.4);
    b.box(MAT.metalDark, 1.8, 0.4, 0.15, x - Math.sin(0.4) * 2.3, gy + 1.5, z + Math.cos(0.4) * 2.3, 0.4);
    b.box(MAT.metal, 1.0, 2.0, 0.12, x + Math.cos(0.4) * 3.3, gy + 0.8, z - Math.sin(0.4) * 3.3, 0.4 + Math.PI / 2);
    b.box(MAT.concrete, 2.5, 1.8, 0.5, x - 2.5, gy + 0.5, z + 2.8, 0.4);
    sandbagWall(b, x - 3.5, z + 3.2, 1.1, 6);
    b.cyl(MAT.metalDark, 0.05, 0.07, 5.5, 6, x + 2.2, gy + 4.2, z - 1.4);
    const dish = new THREE.Mesh(new THREE.ConeGeometry(1.1, 0.7, 10, 1, true), MAT.metal);
    dish.position.set(x + 2.2, gy + 6.6, z - 1.4);
    dish.rotation.x = -0.9;
    dish.castShadow = true;
    b.group.add(dish);
    b.boxCollider(x, z, 3.6, 2.6);
  }

  // ================= CRASHED HELICOPTER (west) =================
  {
    const { x, z } = ZONES.heliWreck;
    const gy = b.gy(x, z);
    const g = new THREE.Group();
    g.position.set(x, gy, z);
    g.rotation.y = 0.8;
    b.group.add(g);
    const add = (mesh: THREE.Mesh) => { mesh.castShadow = true; mesh.receiveShadow = true; g.add(mesh); return mesh; };
    const body = new THREE.Mesh(new THREE.SphereGeometry(1.6, 12, 9), MAT.metal);
    body.scale.set(1.15, 0.95, 2.1);
    body.position.set(0, 1.35, 0);
    body.rotation.x = 0.16;
    add(body);
    const cockpit = new THREE.Mesh(new THREE.BoxGeometry(1.9, 1.1, 1.5), MAT.glass);
    cockpit.position.set(0, 1.55, 2.7);
    add(cockpit);
    const tail = new THREE.Mesh(new THREE.CylinderGeometry(0.16, 0.5, 5.2, 8), MAT.metal);
    tail.position.set(0, 1.75, -4.9);
    tail.rotation.x = Math.PI / 2 - 0.22;
    add(tail);
    const fin = new THREE.Mesh(new THREE.BoxGeometry(0.12, 1.5, 0.9), MAT.metal);
    fin.position.set(0, 2.5, -7.1);
    fin.rotation.x = 0.35;
    add(fin);
    // main rotor: hub + three blades (one snapped onto the ground)
    const hub = new THREE.Mesh(new THREE.CylinderGeometry(0.32, 0.4, 0.5, 8), MAT.metalDark);
    hub.position.set(0, 2.85, 0.4);
    add(hub);
    for (const [ry, droop] of [[0.3, 0.1], [2.3, 0.42]] as Array<[number, number]>) {
      const blade = new THREE.Mesh(new THREE.BoxGeometry(5.6, 0.06, 0.42), MAT.metalDark);
      blade.position.set(0, 3.05 - droop, 0.4);
      blade.rotation.y = ry;
      blade.rotation.z = droop * 0.35;
      blade.translateX(0);
      blade.position.x += Math.cos(ry) * 2.6;
      blade.position.z += -Math.sin(ry) * 2.6;
      add(blade);
    }
    const fallenBlade = new THREE.Mesh(new THREE.BoxGeometry(4.2, 0.06, 0.42), MAT.metalDark);
    fallenBlade.position.set(3.4, 0.14, 2.2);
    fallenBlade.rotation.y = 1.2;
    fallenBlade.rotation.z = 0.06;
    add(fallenBlade);
    // skids
    for (const sx of [-1.15, 1.15]) {
      const skid = new THREE.Mesh(new THREE.CylinderGeometry(0.07, 0.07, 4.6, 6), MAT.metalDark);
      skid.rotation.x = Math.PI / 2;
      skid.position.set(sx, 0.35, 0.6);
      add(skid);
    }
    // moss patches on the hull
    const mossMat = new THREE.MeshStandardMaterial({ color: 0x4d6335, roughness: 1 });
    for (let i = 0; i < 7; i++) {
      const patch = new THREE.Mesh(new THREE.SphereGeometry(0.5 + b.rand() * 0.5, 7, 5), mossMat);
      patch.scale.set(1.3, 0.3, 1.1);
      patch.position.set((b.rand() - 0.5) * 2.2, 2.5 + b.rand() * 0.3, (b.rand() - 0.5) * 3.6);
      add(patch);
    }
    b.circle(x, z, 4.2);
    b.circle(x + 3.5, z + 2.5, 1.4);
  }

  // ================= BARN RUINS (east-centre) =================
  {
    const { x, z } = ZONES.barnRuins;
    const gy = b.gy(x, z);
    const wallMat = MAT.concrete;
    // back + side walls with a collapsed corner
    b.box(wallMat, 9, 3.6, 0.5, x, gy + 1.8, z - 3.2);
    b.box(wallMat, 0.5, 3.0, 6.4, x - 4.5, gy + 1.5, z);
    b.box(wallMat, 0.5, 2.2, 3.4, x + 4.5, gy + 1.1, z + 1.5);
    b.box(wallMat, 4.2, 1.8, 0.5, x - 2.4, gy + 0.9, z + 3.2);
    // window/door gaps suggested by dark inset boxes
    b.box(MAT.metalDark, 1.3, 1.6, 0.56, x + 2.2, gy + 2.0, z - 3.2);
    // surviving roof beams, one corner caved in
    for (let i = 0; i < 5; i++) {
      const beam = b.box(MAT.bark, 0.16, 0.2, 7.4, x - 3.6 + i * 1.8, gy + 4.1, z, 0, 0, i === 4 ? 0.5 : 0.18);
      beam.rotation.x = i === 4 ? 0.55 : 0.18;
    }
    b.box(MAT.roof, 4.4, 0.1, 7.0, x - 2.4, gy + 4.35, z, 0, 0.16, 0);
    // hay bales + crates inside
    for (const [hx, hz] of [[-2.5, 0.5], [-1.2, -1.4], [1.8, 1.2]] as Array<[number, number]>) {
      b.cyl(MAT.hay, 0.62, 0.62, 1.1, 9, x + hx, gy + 0.62, z + hz, b.rand() * 3, Math.PI / 2, 0);
    }
    crates(b, x + 3, z - 2, 3, 0.3);
    b.boxCollider(x, z - 3.2, 4.6, 0.5);
    b.boxCollider(x - 4.5, z, 0.5, 3.2);
    b.circle(x + 4.5, z + 1.5, 1.2);
    b.circle(x - 2, z, 2.0);
  }

  // ================= POWER LINE (east) =================
  {
    const poleXs: Array<[number, number]> = [];
    for (let i = 0; i < 9; i++) {
      const px = 150 + Math.sin(i * 0.8) * 22;
      const pz = -260 + i * 62;
      poleXs.push([px, pz]);
      const gy = b.gy(px, pz);
      const broken = i === 8;
      const pole = b.cyl(MAT.bark, 0.13, 0.2, broken ? 7.5 : 10, 7, px, gy + (broken ? 3.4 : 5), pz, 0, broken ? 0.22 : 0.01 * (b.rand() - 0.5), broken ? 0.3 : 0);
      void pole;
      b.box(MAT.woodDark, 2.4, 0.14, 0.14, px, gy + (broken ? 6.8 : 9.4), pz, 0.4);
      b.circle(px, pz, 0.45);
    }
    const wireMat = new THREE.MeshStandardMaterial({ color: 0x1a1a1a, roughness: 0.7, metalness: 0.4 });
    for (let i = 0; i < poleXs.length - 1; i++) {
      const [ax, az] = poleXs[i];
      const [bx2, bz2] = poleXs[i + 1];
      const ay = b.gy(ax, az) + 9.4;
      const by = b.gy(bx2, bz2) + (i + 1 === poleXs.length - 1 ? 6.8 : 9.4);
      for (const side of [-0.9, 0.9]) {
        const off = (t: number) => {
          const sag = Math.sin(t * Math.PI) * -2.4;
          return new THREE.Vector3(
            ax + (bx2 - ax) * t + side * Math.cos(0.4),
            ay + (by - ay) * t + sag,
            az + (bz2 - az) * t - side * Math.sin(0.4),
          );
        };
        const curve = new THREE.CatmullRomCurve3([off(0), off(0.35), off(0.65), off(1)]);
        const tube = new THREE.Mesh(new THREE.TubeGeometry(curve, 14, 0.03, 4), wireMat);
        b.group.add(tube);
      }
    }
  }

  // ================= DRY STONE WALLS =================
  {
    const stoneGeo = new THREE.BoxGeometry(0.85, 0.32, 0.5);
    const mats: THREE.Matrix4[] = [];
    const m4 = new THREE.Matrix4();
    const q = new THREE.Quaternion();
    const e = new THREE.Euler();
    const runWall = (pts: Array<[number, number]>) => {
      for (let s = 0; s < pts.length - 1; s++) {
        const [ax, az] = pts[s];
        const [bx2, bz2] = pts[s + 1];
        const len = Math.hypot(bx2 - ax, bz2 - az);
        const n = Math.floor(len / 0.9);
        const yaw = Math.atan2(-(bz2 - az), bx2 - ax);
        const courses = 2 + Math.floor(b.rand() * 2);
        for (let i = 0; i < n; i++) {
          if (b.rand() < 0.08) continue; // breaches
          const t = i / n;
          const px = ax + (bx2 - ax) * t;
          const pz = az + (bz2 - az) * t;
          for (let c = 0; c < courses; c++) {
            const py = b.gy(px, pz) + 0.18 + c * 0.32;
            e.set((b.rand() - 0.5) * 0.12, yaw + (b.rand() - 0.5) * 0.15, (b.rand() - 0.5) * 0.12);
            q.setFromEuler(e);
            m4.compose(
              new THREE.Vector3(px + (b.rand() - 0.5) * 0.1, py, pz + (b.rand() - 0.5) * 0.1),
              q,
              new THREE.Vector3(1, 1, 1),
            );
            mats.push(m4.clone());
          }
        }
      }
    };
    runWall([[-150, -40], [-105, -95], [-55, -120], [-15, -165]]);
    runWall([[95, 185], [135, 150], [172, 118]]);
    const mesh = new THREE.InstancedMesh(stoneGeo, MAT.stone, mats.length);
    mats.forEach((m, i) => mesh.setMatrixAt(i, m));
    mesh.instanceMatrix.needsUpdate = true;
    mesh.castShadow = true;
    mesh.receiveShadow = true;
    b.group.add(mesh);
  }

  // ================= ROUTE COVER CLUSTERS =================
  // Fallen logs / crate + barrel clusters. Phase 3 (tactical design):
  // hand-placed spots near the objectives plus lane sampling every
  // ~24 m on the main route and ~34 m on the east/west flanks, so
  // advances between zones always have cover within a short sprint.
  // (All geometry merges by material later: extra clusters are free
  // in draw calls.)
  {
    const clusterAt = (cx: number, cz: number, ry: number): void => {
      const gy = b.gy(cx, cz);
      b.cyl(MAT.bark, 0.26, 0.3, 3.6, 8, cx, gy + 0.28, cz, ry, 0, Math.PI / 2);
      const roll = b.rand();
      if (roll < 0.55) {
        b.box(MAT.woodDark, 0.85, 0.85, 0.85, cx + Math.cos(ry) * 1.7, gy + 0.43, cz - Math.sin(ry) * 1.7, ry + 0.3);
      } else if (roll < 0.82) {
        barrel(b, cx + Math.cos(ry) * 1.7, cz - Math.sin(ry) * 1.7);
      }
      b.circle(cx, cz, 1.6);
    };
    const coverSpots: Array<[number, number, number]> = [
      [26, 420, 0.4], [-16, 368, 1.2], [14, 322, 2.2], [-20, 262, 0.8],
      [16, 205, 1.7], [-14, 118, 0.2], [18, 62, 2.6], [-16, -42, 1.1],
      [12, -128, 0.6], [-20, -215, 2.0], [14, -298, 0.9], [-8, -360, 1.5],
      [120, 360, 0.5], [150, 210, 1.9], [-120, 350, 2.4], [-140, 180, 0.7],
    ];
    for (const [cx, cz, ry] of coverSpots) clusterAt(cx, cz, ry);

    // lane sampling along the three ground routes (same polylines the
    // terrain uses for its dirt tracks)
    const resample = (pts: Array<[number, number]>, stepM: number): Array<[number, number]> => {
      const out: Array<[number, number]> = [];
      for (let i = 0; i < pts.length - 1; i++) {
        const [ax, az] = pts[i];
        const [bx2, bz2] = pts[i + 1];
        const segLen = Math.hypot(bx2 - ax, bz2 - az);
        const steps = Math.max(1, Math.floor(segLen / stepM));
        for (let sIdx = 0; sIdx < steps; sIdx++) {
          const t = sIdx / steps;
          out.push([ax + (bx2 - ax) * t, az + (bz2 - az) * t]);
        }
      }
      out.push(pts[pts.length - 1]);
      return out;
    };
    const laneCover = (pts: Array<[number, number]>, spacing: number): void => {
      const line = resample(pts, 3);
      const pads: Array<[number, number, number]> = [[35, 395, 44], [-30, -385, 46], [0, 0, 34]];
      let side = 1;
      let acc = spacing * 0.5;
      for (let i = 1; i < line.length - 1; i++) {
        acc += 3;
        if (acc < spacing) continue;
        acc = 0;
        const [cx0, cz0] = line[i];
        const [qx, qz] = line[Math.min(line.length - 1, i + 2)];
        const [px0, pz0] = line[Math.max(0, i - 2)];
        let ux = qx - px0;
        let uz = qz - pz0;
        const ul = Math.hypot(ux, uz) || 1;
        ux /= ul; uz /= ul;
        const off = side * (3.6 + b.rand() * 2.4);
        const cx = cx0 - uz * off;
        const cz = cz0 + ux * off;
        side = -side;
        if (pads.some(([px2, pz2, pr]) => Math.hypot(cx - px2, cz - pz2) < pr)) continue;
        if (Math.abs(cz - 302) < 20 && Math.abs(cx) < 12) continue; // bridge
        clusterAt(cx, cz, Math.atan2(ux, uz) + (b.rand() - 0.5) * 0.8);
      }
    };
    laneCover(
      [[8, 475], [18, 425], [30, 398], [16, 352], [0, 302], [-6, 242], [-4, 140], [0, 20], [-8, -90], [-16, -200], [-26, -310], [-30, -385], [-30, -452]],
      24,
    );
    laneCover([[60, 440], [120, 425], [170, 355], [185, 250], [150, 130], [95, 40], [45, -40]], 34);
    laneCover([[-70, 445], [-140, 430], [-170, 300], [-150, 140], [-95, 30], [-45, -60], [-28, -180]], 34);
    // east flank watchtower (second overwatch position on the map)
    buildWatchtower(b, 132, 54);
  }

  // spawn pads (subtle rings)
  for (const [sx, sz, colHex] of [
    [8, 448, 0x4f8ac9], [-30, -438, 0xc94f4f],
  ] as Array<[number, number, number]>) {
    const ring = new THREE.Mesh(
      new THREE.RingGeometry(2.4, 2.9, 32),
      new THREE.MeshBasicMaterial({ color: colHex, transparent: true, opacity: 0.5, side: THREE.DoubleSide }),
    );
    ring.rotation.x = -Math.PI / 2;
    ring.position.set(sx, b.gy(sx, sz) + 0.07, sz);
    b.group.add(ring);
  }

  mergeStaticProps(b.group);
  return { group: b.group, circles: b.circles, boxes: b.boxes, platforms: b.platforms, flags, bombSites, embers };
}
