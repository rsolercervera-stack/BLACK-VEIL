// Phase 5A — data-driven weapon schema, runtime validation and the
// unified HitEvent contract shared by the player weapons (Phase 4/5),
// dummies/ragdoll (Phase 6), bots (Phase 7), HUD (Phase 9) and audio.
// Adding a weapon = dropping one JSON into src/config/weapons/ (see
// _schema.json there). Invalid files are reported with file/field/value
// and skipped — a bad JSON never crashes the game.

export type WeaponSlot = 'primary' | 'secondary' | 'melee' | 'lethal' | 'tactical';
export type WeaponClass =
  | 'assault_rifle' | 'smg' | 'lmg' | 'sniper' | 'shotgun' | 'pistol' | 'melee' | 'throwable';
export type FireMode = 'auto' | 'semi' | 'burst' | 'bolt' | 'pump' | 'melee' | 'throw';
export type BallisticsType = 'hitscan' | 'projectile' | 'pellets' | 'melee' | 'throwable';
export type HitZone =
  | 'head' | 'neck' | 'chest' | 'abdomen'
  | 'armL' | 'armR' | 'handL' | 'handR'
  | 'legL' | 'legR' | 'footL' | 'footR';

export interface DamagePoint { dist: number; dmg: number }
export interface SurfaceThickness { [material: string]: number }

export interface WeaponDef {
  id: string;
  displayName: string;
  class: WeaponClass;
  slot: WeaponSlot;
  ammoType: string;
  fire: { modes: FireMode[]; defaultMode: FireMode; rpm: number; burstCount: number };
  magazine: { size: number; reserve: number; chamberRound: boolean };
  reload: { tactical: number; empty: number; perShell: number; cancelable: boolean; chamberTime: number };
  damage: {
    profile: DamagePoint[];
    zoneMultipliers: Record<string, number>;
    penetration: { power: number; maxMaterialThickness: SurfaceThickness; damageLossPerPen: number };
  };
  ballistics: {
    type: BallisticsType; muzzleVelocity: number; gravity: number;
    tracerEvery: number; pellets: number; range: number;
    pelletSpreadHip?: number; pelletSpreadAds?: number;
    zoomLevels?: number[]; breathHoldTime?: number; breathRecoverTime?: number;
  };
  recoil: {
    pattern: Array<[number, number]>; patternRepeatFromIndex?: number;
    randomness: number; cameraRatio: number; recoverySpeed: number; recoverDelay: number;
    adsMultiplier: number; crouchMultiplier: number; proneMultiplier: number; firstShotMultiplier: number;
  };
  spread: {
    hipBase: number; adsBase: number; movingPenalty: number; sprintFirePenalty: number;
    jumpPenalty: number; perShotBloom: number; maxBloom: number; bloomRecovery: number;
    crouchMultiplier: number; proneMultiplier: number;
  };
  ads: { time: number; fovMultiplier: number; sensitivityMultiplier: number; moveSpeedMultiplier: number; vignette: number };
  handling: { moveSpeedMultiplier: number; sprintToFireTime: number; equipTime: number; unequipTime: number };
  sway: { idle: number; moving: number; ads: number; inertia: number };
  audio: { pitch: number; shotSuppressedPitch: number; kind: string; volume: number };
  effects: { muzzleFlash: string; tracerColor: number; ejectPortOffset: [number, number, number] };
  melee?: {
    damage: number; heavyDamage: number; range: number; arcDeg: number;
    backstabAngleDeg: number; swingTime: number; heavyTime: number; lungeSpeed: number;
  };
  throwable?: {
    itemType: 'frag' | 'smoke'; fuseTime: number; throwSpeedMin: number; throwSpeedMax: number;
    radius: number; damageProfile: DamagePoint[]; cookable: boolean; inventory: number;
    smokeDuration: number; smokeDelayAfterGround?: number;
  };
  model: {
    firstPerson: string | null; proceduralFallback: string;
    sockets: { optic: [number, number, number]; muzzle: [number, number, number]; underbarrel: [number, number, number] };
  };
  attachmentsAllowed: string[];
  animations: { inspectDuration: number };
}

export interface AttachmentDef {
  id: string;
  displayName: string;
  slot: 'optic' | 'muzzle' | 'grip' | 'mag';
  mods: Record<string, number>;
  zoom?: number;
  model: string;
}

/** One record per attachment slot on an instance ("none"/null = empty). */
export interface AttachmentSet {
  optic: string | null;
  muzzle: string | null;
  grip: string | null;
  mag: string | null;
}

/** Unified impact contract (Phase 5A). World hits: victimId/hitZone null. */
export interface HitEvent {
  attackerId: string;
  weaponId: string;
  victimId: string | null;
  hitZone: HitZone | null;
  damage: number;
  distance: number;
  point: { x: number; y: number; z: number };
  normal: { x: number; y: number; z: number };
  direction: { x: number; y: number; z: number };
  surfaceMaterial: string;
  isHeadshot: boolean;
  penetrated: boolean;
  time: number;
}

/** Gunshot noise heard by AI (Phase 7). emitted for every shot. */
export interface NoiseEvent {
  weaponId: string;
  position: { x: number; y: number; z: number };
  volume: number;      // 0..1 at source
  suppressed: boolean;
  hearRadius: number;  // metres at which it is still audible
  time: number;
}

type Listener<T> = (e: T) => void;

/** Typed synchronous event bus. Listener errors are isolated. */
export class EventBus<T> {
  private listeners = new Set<Listener<T>>();
  on(fn: Listener<T>): () => void {
    this.listeners.add(fn);
    return () => { this.listeners.delete(fn); };
  }
  emit(e: T): void {
    for (const fn of this.listeners) {
      try { fn(e); } catch (err) { console.warn('[weapons] listener error', err); }
    }
  }
  clear(): void { this.listeners.clear(); }
}

const CLASSES = ['assault_rifle', 'smg', 'lmg', 'sniper', 'shotgun', 'pistol', 'melee', 'throwable'];
const SLOTS = ['primary', 'secondary', 'melee', 'lethal', 'tactical'];
const MODES = ['auto', 'semi', 'burst', 'bolt', 'pump', 'melee', 'throw'];
const BTYPES = ['hitscan', 'projectile', 'pellets', 'melee', 'throwable'];

function isObj(v: unknown): v is Record<string, unknown> {
  return typeof v === 'object' && v !== null && !Array.isArray(v);
}
function num(v: unknown): boolean { return typeof v === 'number' && Number.isFinite(v); }

export interface ValidationResult { ok: boolean; errors: string[]; def?: WeaponDef }

/** Validate one weapon JSON. Errors name file field + expected shape. */
export function validateWeaponDef(raw: unknown, file = '?'): ValidationResult {
  const errors: string[] = [];
  const err = (field: string, expected: string, got?: unknown): void => {
    errors.push(`${file}: field "${field}" expected ${expected}${got !== undefined ? `, got ${JSON.stringify(got)}` : ''}`);
  };
  if (!isObj(raw)) return { ok: false, errors: [`${file}: expected JSON object`] };
  const d = raw as unknown as WeaponDef;
  if (typeof d.id !== 'string' || !/^[a-z0-9_]+$/.test(d.id)) err('id', 'string [a-z0-9_]', d.id);
  if (typeof d.displayName !== 'string' || !d.displayName) err('displayName', 'non-empty string', d.displayName);
  if (!CLASSES.includes(d.class)) err('class', CLASSES.join('|'), d.class);
  if (!SLOTS.includes(d.slot)) err('slot', SLOTS.join('|'), d.slot);
  if (!isObj(d.fire) || !Array.isArray(d.fire.modes) || !d.fire.modes.every((m) => MODES.includes(m))) err('fire.modes', `array of ${MODES.join('|')}`);
  else if (!d.fire.modes.includes(d.fire.defaultMode)) err('fire.defaultMode', 'one of fire.modes', d.fire.defaultMode);
  const meleeLike = d.class === 'melee' || d.class === 'throwable';
  if (!isObj(d.fire) || !num(d.fire.rpm) || d.fire.rpm < 0) err('fire.rpm', 'number >= 0');
  if (!isObj(d.magazine) || !num(d.magazine.size) || d.magazine.size < 0) err('magazine.size', 'number >= 0');
  else if (!meleeLike && d.magazine.size <= 0) err('magazine.size', 'number > 0 for firearms');
  if (!isObj(d.reload) || !num(d.reload.tactical) || !num(d.reload.empty)) err('reload.tactical/empty', 'numbers (seconds)');
  if (!isObj(d.damage) || !Array.isArray(d.damage.profile) || d.damage.profile.length === 0) {
    err('damage.profile', 'non-empty [{dist,dmg}]');
  } else {
    let prev = -1;
    for (const p of d.damage.profile) {
      if (!isObj(p) || !num(p.dist) || !num(p.dmg) || p.dist < prev) { err('damage.profile', 'sorted [{dist ascending, dmg}] entries'); break; }
      prev = p.dist;
    }
    if (!isObj(d.damage.zoneMultipliers)) err('damage.zoneMultipliers', 'object zone->multiplier');
  }
  if (!isObj(d.ballistics) || !BTYPES.includes(d.ballistics.type)) err('ballistics.type', BTYPES.join('|'));
  else if ((d.ballistics.type === 'projectile' || d.ballistics.type === 'pellets') && !(d.ballistics.muzzleVelocity > 0)) {
    err('ballistics.muzzleVelocity', 'number > 0 for projectile/pellets');
  }
  if (!isObj(d.recoil) || !Array.isArray(d.recoil.pattern) || d.recoil.pattern.length === 0) err('recoil.pattern', 'non-empty [[yawDeg,pitchDeg],...]');
  else for (const p of d.recoil.pattern) {
    if (!Array.isArray(p) || p.length !== 2 || !num(p[0]) || !num(p[1])) { err('recoil.pattern', 'pairs of numbers [yaw,pitch] degrees'); break; }
  }
  if (!isObj(d.spread) || !num(d.spread.hipBase) || !num(d.spread.adsBase)) err('spread.hipBase/adsBase', 'numbers (degrees)');
  if (!isObj(d.ads) || !num(d.ads.time) || !num(d.ads.fovMultiplier)) err('ads.time/fovMultiplier', 'numbers');
  if (!isObj(d.handling) || !num(d.handling.moveSpeedMultiplier)) err('handling.moveSpeedMultiplier', 'number');
  if (!isObj(d.model) || !isObj(d.model.sockets)) err('model.sockets', 'object {optic,muzzle,underbarrel}');
  if (!Array.isArray(d.attachmentsAllowed)) err('attachmentsAllowed', 'array of attachment ids');
  if (d.class === 'melee' && !isObj(d.melee)) err('melee', 'object with damage/range/swingTime for class melee');
  if (d.class === 'throwable' && !isObj(d.throwable)) err('throwable', 'object with itemType/fuseTime for class throwable');
  return errors.length ? { ok: false, errors } : { ok: true, errors: [], def: d };
}

export function validateAttachmentDef(raw: unknown, file = '?'): { ok: boolean; errors: string[]; def?: AttachmentDef } {
  const errors: string[] = [];
  if (!isObj(raw)) return { ok: false, errors: [`${file}: expected JSON object`] };
  const a = raw as unknown as AttachmentDef;
  if (typeof a.id !== 'string' || !a.id) errors.push(`${file}: field "id" expected non-empty string`);
  if (!['optic', 'muzzle', 'grip', 'mag'].includes(a.slot)) errors.push(`${file}: field "slot" expected optic|muzzle|grip|mag, got ${JSON.stringify(a.slot)}`);
  if (!isObj(a.mods)) errors.push(`${file}: field "mods" expected object of numeric multipliers`);
  return errors.length ? { ok: false, errors } : { ok: true, errors: [], def: a };
}
