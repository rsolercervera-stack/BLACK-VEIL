// Phase 5B/5H — pure, dependency-free ballistics math: damage profiles,
// penetration, spread, recoil pattern, explosion falloff/LOS and the TTK
// calculator. Kept free of three.js so it runs identically in the game,
// in vitest and in the offline TTK script. Angles in degrees, distances
// in metres, cadence in RPM (project scale: 1 unit = 1 m).

import type { DamagePoint, WeaponDef } from './types';

export const DEG = Math.PI / 180;

/** Damage at `dist` by linear interpolation of the profile curve. */
export function damageAt(profile: DamagePoint[], dist: number): number {
  if (!profile.length) return 0;
  if (dist <= profile[0].dist) return profile[0].dmg;
  for (let i = 1; i < profile.length; i++) {
    const a = profile[i - 1];
    const b = profile[i];
    if (dist <= b.dist) {
      const t = b.dist > a.dist ? (dist - a.dist) / (b.dist - a.dist) : 0;
      return a.dmg + (b.dmg - a.dmg) * t;
    }
  }
  // beyond the last point: hold the final value (profiles are authored
  // to the weapon's useful range; range limiting happens in the caller)
  return profile[profile.length - 1].dmg;
}

export function zoneMultiplier(def: WeaponDef, zone: string | null): number {
  if (!zone) return 1;
  const m = def.damage.zoneMultipliers[zone]
    ?? (zone.startsWith('arm') ? def.damage.zoneMultipliers.arm
      : zone.startsWith('leg') ? def.damage.zoneMultipliers.leg
      : zone.startsWith('hand') ? def.damage.zoneMultipliers.hand
      : zone.startsWith('foot') ? def.damage.zoneMultipliers.foot
      : 1);
  return typeof m === 'number' ? m : 1;
}

export interface PenetrationResult { blocked: boolean; multiplier: number }

/**
 * Can the round pass `thickness` metres of `material`, and with what
 * damage multiplier? Concrete/rock (thickness limit 0) always block.
 */
export function penetrationCheck(def: WeaponDef, material: string, thickness: number): PenetrationResult {
  const maxT = def.damage.penetration.maxMaterialThickness[material];
  if (maxT === undefined) return { blocked: true, multiplier: 0 };
  if (maxT <= 0 || thickness > maxT || def.damage.penetration.power <= 0) {
    // power scales the allowed thickness: effective limit = maxT * power
    if (!(thickness <= maxT * def.damage.penetration.power && maxT > 0)) {
      return { blocked: true, multiplier: 0 };
    }
  }
  const loss = def.damage.penetration.damageLossPerPen;
  return { blocked: false, multiplier: Math.max(0, 1 - loss) };
}

export interface SpreadState {
  adsAmount: number;      // 0 hip .. 1 full ADS
  speed: number;          // m/s horizontal
  sprinting: boolean;
  grounded: boolean;
  crouch: boolean;
  prone: boolean;
  bloom: number;          // current bloom, degrees (carried by caller)
}

/** Total cone half-angle in degrees for the next shot. */
export function computeSpreadDeg(def: WeaponDef, s: SpreadState): number {
  const sp = def.spread;
  let deg = sp.hipBase + (sp.adsBase - sp.hipBase) * s.adsAmount;
  if (s.speed > 1.2) deg += sp.movingPenalty * Math.min(1, s.speed / 6);
  if (s.sprinting) deg += sp.sprintFirePenalty;
  if (!s.grounded) deg += sp.jumpPenalty;
  if (s.crouch) deg *= sp.crouchMultiplier;
  if (s.prone) deg *= sp.proneMultiplier;
  deg += s.bloom;
  return Math.max(0.005, deg);
}

/**
 * Recoil pattern step for shot index `n`: [yawDeg, pitchDeg] before
 * randomness. After the pattern ends it repeats from
 * patternRepeatFromIndex (default 0 = whole pattern loops).
 */
export function recoilPatternAt(def: WeaponDef, n: number): [number, number] {
  const pat = def.recoil.pattern;
  if (!pat.length) return [0, 0];
  if (n < pat.length) return pat[n];
  const from = def.recoil.patternRepeatFromIndex;
  if (from === undefined || from < 0 || from >= pat.length) return pat[n % pat.length];
  return pat[from + ((n - from) % (pat.length - from))];
}

// Deterministic RNG for tests (mulberry32, same family as noise.ts).
export function seededRng(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/** Pattern step + controlled randomness + first-shot/stance scaling. */
export function recoilStep(
  def: WeaponDef, shotIndex: number, rng: () => number,
  opts: { adsAmount: number; crouch: boolean; prone: boolean },
): { yawDeg: number; pitchDeg: number } {
  const [yaw, pitch] = recoilPatternAt(def, shotIndex);
  const r = def.recoil;
  const rand = 1 + (rng() * 2 - 1) * r.randomness;
  let scale = shotIndex === 0 ? r.firstShotMultiplier : 1;
  scale *= 1 - (1 - r.adsMultiplier) * opts.adsAmount;
  if (opts.crouch) scale *= r.crouchMultiplier;
  if (opts.prone) scale *= r.proneMultiplier;
  return { yawDeg: yaw * rand * scale, pitchDeg: pitch * rand * scale };
}

/** Exact cadence: accumulates shot debt so long frames don't lose RPM. */
export class FireScheduler {
  nextAt = 0;
  constructor(private interval: number) {}
  setInterval(rpm: number): void { this.interval = rpm > 0 ? 60 / rpm : 1e9; }
  reset(now: number): void { this.nextAt = now; }
  /** Call after each fired shot; advances by one interval from the
   *  scheduled (not actual) time so cadence stays exact. */
  consume(now: number): void {
    this.nextAt += this.interval;
    if (this.nextAt < now - this.interval * 4) this.nextAt = now; // anti-spiral
  }
  ready(now: number): boolean { return now >= this.nextAt; }
}

export interface Box3Like { minX: number; maxX: number; minY: number; maxY: number; minZ: number; maxZ: number }
export interface Vec3Like { x: number; y: number; z: number }

/** Slab test: does segment a->b intersect the AABB (ignoring endpoints)? */
export function segmentHitsBox(a: Vec3Like, b: Vec3Like, box: Box3Like): boolean {
  let tmin = 0;
  let tmax = 1;
  const axes: Array<[number, number, number, number]> = [
    [a.x, b.x - a.x, box.minX, box.maxX],
    [a.y, b.y - a.y, box.minY, box.maxY],
    [a.z, b.z - a.z, box.minZ, box.maxZ],
  ];
  for (const [o, d, mn, mx] of axes) {
    if (Math.abs(d) < 1e-9) {
      if (o < mn || o > mx) return false;
    } else {
      let t1 = (mn - o) / d;
      let t2 = (mx - o) / d;
      if (t1 > t2) { const t = t1; t1 = t2; t2 = t; }
      tmin = Math.max(tmin, t1);
      tmax = Math.min(tmax, t2);
      if (tmin > tmax) return false;
    }
  }
  return tmin > 0.001 && tmin < 0.999;
}

/**
 * Line-of-sight block for explosions/bot vision: blocked if the segment
 * crosses any box or dips below the terrain height function.
 */
export function losBlocked(
  a: Vec3Like, b: Vec3Like, boxes: Box3Like[],
  heightAt: (x: number, z: number) => number, step = 2,
): boolean {
  for (const box of boxes) if (segmentHitsBox(a, b, box)) return true;
  const dist = Math.hypot(b.x - a.x, b.y - a.y, b.z - a.z);
  const n = Math.max(2, Math.ceil(dist / step));
  for (let i = 1; i < n; i++) {
    const t = i / n;
    const x = a.x + (b.x - a.x) * t;
    const y = a.y + (b.y - a.y) * t;
    const z = a.z + (b.z - a.z) * t;
    if (y < heightAt(x, z) + 0.05) return true;
  }
  return false;
}

/** Radial explosion damage (falls to 0 outside the profile). */
export function radialDamage(profile: DamagePoint[], dist: number): number {
  if (!profile.length) return 0;
  if (dist > profile[profile.length - 1].dist) return 0;
  return damageAt(profile, dist);
}

// ---- TTK calculator (Phase 5H) -------------------------------------------

export interface TtkRow {
  weaponId: string;
  displayName: string;
  dist: number;
  zone: string;
  damagePerHit: number;   // per round, or per trigger pull for pellets (all pellets)
  shotsToKill: number;
  ttkSec: number;         // time to kill incl. first-shot interval cadence
  intervalSec: number;
  rpm: number;
}

export function shotInterval(def: WeaponDef): number {
  // bolt/pump cycle times dominate the nominal RPM
  const cycle = def.class === 'sniper' ? def.reload.chamberTime
    : def.class === 'shotgun' ? def.reload.chamberTime
    : 0;
  const byRpm = def.fire.rpm > 0 ? 60 / def.fire.rpm : 0;
  return Math.max(byRpm, cycle, 0.05);
}

/** Shots (trigger pulls) to kill a `health` HP target at `dist`/`zone`. */
export function ttkFor(
  def: WeaponDef, dist: number, zone: string, health = 100,
): TtkRow {
  const per = damageAt(def.damage.profile, dist) * zoneMultiplier(def, zone);
  const pellets = def.ballistics.pellets > 1 ? def.ballistics.pellets : 1;
  const perPull = per * pellets;
  const shots = perPull > 0 ? Math.ceil(health / perPull) : Infinity;
  const interval = shotInterval(def);
  return {
    weaponId: def.id, displayName: def.displayName, dist, zone,
    damagePerHit: perPull, shotsToKill: shots,
    ttkSec: Number.isFinite(shots) ? (shots - 1) * interval : Infinity,
    intervalSec: interval, rpm: def.fire.rpm,
  };
}

export function ttkTable(defs: WeaponDef[], distances = [10, 30, 60, 100]): TtkRow[] {
  const rows: TtkRow[] = [];
  for (const def of defs) {
    if (def.class === 'melee' || def.class === 'throwable') continue;
    for (const dist of distances) {
      rows.push(ttkFor(def, dist, 'chest'));
      rows.push(ttkFor(def, dist, 'head'));
    }
  }
  return rows;
}

/** DPS at a given distance (chest), sustained within one magazine. */
export function dpsAt(def: WeaponDef, dist: number, zone = 'chest'): number {
  const per = damageAt(def.damage.profile, dist) * zoneMultiplier(def, zone)
    * (def.ballistics.pellets > 1 ? def.ballistics.pellets : 1);
  const interval = shotInterval(def);
  return interval > 0 ? per / interval : 0;
}
