// Phase 5H — automated tests for the pure ballistics core: JSON
// validation of every shipped weapon/attachment, damage-profile
// interpolation, exact cadence under long frames, seeded recoil
// determinism, material penetration, radial explosion damage with
// line-of-sight, and TTK sanity values per weapon niche.

import { describe, expect, it } from 'vitest';
import { readFileSync, readdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  damageAt, FireScheduler, losBlocked, penetrationCheck, radialDamage,
  recoilStep, seededRng, ttkFor, zoneMultiplier,
} from './ballistics';
import { validateAttachmentDef, validateWeaponDef, WeaponDef } from './types';

const here = dirname(fileURLToPath(import.meta.url));
const weaponsDir = join(here, '..', 'config', 'weapons');
const attachmentsDir = join(here, '..', 'config', 'attachments');

function loadAll(): WeaponDef[] {
  const defs: WeaponDef[] = [];
  for (const file of readdirSync(weaponsDir)) {
    if (file === '_schema.json') continue;
    const raw = JSON.parse(readFileSync(join(weaponsDir, file), 'utf-8')) as unknown;
    const res = validateWeaponDef(raw, file);
    expect(res.ok, res.errors.join('; ')).toBe(true);
    defs.push(res.def!);
  }
  return defs;
}

const defs = loadAll();
const byId = (id: string): WeaponDef => {
  const d = defs.find((x) => x.id === id);
  if (!d) throw new Error(`missing weapon ${id}`);
  return d;
};

describe('5A data validation', () => {
  it('ships at least 9 firearms plus knife and 2 grenades', () => {
    const ids = defs.map((d) => d.id);
    for (const id of ['ak47', 'm4a1', 'mp5', 'm249', 'kar98', 'rem870', 'glock17', 'deagle', 'knife', 'frag', 'smoke']) {
      expect(ids).toContain(id);
    }
  });

  it('every attachment JSON validates', () => {
    const files = readdirSync(attachmentsDir).filter((f) => f.endsWith('.json'));
    expect(files.length).toBeGreaterThanOrEqual(4);
    for (const file of files) {
      const raw = JSON.parse(readFileSync(join(attachmentsDir, file), 'utf-8')) as unknown;
      const res = validateAttachmentDef(raw, file);
      expect(res.ok, res.errors.join('; ')).toBe(true);
    }
  });

  it('rejects a broken definition with a named field', () => {
    const res = validateWeaponDef({ id: 'BROKEN!' }, 'broken.json');
    expect(res.ok).toBe(false);
    expect(res.errors.join(' ')).toContain('broken.json');
    expect(res.errors.join(' ')).toContain('id');
  });
});

describe('5B damage profile interpolation', () => {
  it('AK-47: flat to 25 m, then falls to the authored curve', () => {
    const p = byId('ak47').damage.profile;
    expect(damageAt(p, 0)).toBeCloseTo(36);
    expect(damageAt(p, 25)).toBeCloseTo(36);
    expect(damageAt(p, 60)).toBeCloseTo(26);
    expect(damageAt(p, 42.5)).toBeCloseTo(31);
    expect(damageAt(p, 500)).toBeCloseTo(18);
  });

  it('zone multipliers: head x2.5, limbs fall back to family zones', () => {
    const ak = byId('ak47');
    expect(zoneMultiplier(ak, 'head')).toBeCloseTo(2.5);
    expect(zoneMultiplier(ak, 'legL')).toBeCloseTo(0.7);
    expect(zoneMultiplier(ak, 'chest')).toBeCloseTo(1.0);
    expect(zoneMultiplier(ak, null)).toBeCloseTo(1.0);
  });
});

describe('5B exact cadence (FireScheduler)', () => {
  it('a 350 ms frame at 600 RPM still yields exactly 4 shots', () => {
    const s = new FireScheduler(0.1);
    s.reset(0);
    let shots = 0;
    const now = 0.35;
    while (s.ready(now) && shots < 20) {
      shots++;
      s.consume(now);
    }
    expect(shots).toBe(4);
    expect(s.nextAt).toBeCloseTo(0.4);
  });
});

describe('5B recoil pattern determinism', () => {
  it('same seed -> same pattern steps', () => {
    const ak = byId('ak47');
    const run = (): Array<[number, number]> => {
      const rng = seededRng(42);
      const out: Array<[number, number]> = [];
      for (let i = 0; i < 6; i++) {
        const s = recoilStep(ak, i, rng, { adsAmount: 0, crouch: false, prone: false });
        out.push([s.yawDeg, s.pitchDeg]);
      }
      return out;
    };
    expect(run()).toEqual(run());
  });

  it('first shot is softer than the pattern peak', () => {
    const ak = byId('ak47');
    const rng = seededRng(7);
    const first = recoilStep(ak, 0, rng, { adsAmount: 0, crouch: false, prone: false });
    const fifth = recoilStep(ak, 4, rng, { adsAmount: 0, crouch: false, prone: false });
    expect(first.pitchDeg).toBeLessThan(fifth.pitchDeg);
  });
});

describe('5B penetration by material', () => {
  it('AK passes 0.12 m wood with loss, blocks thicker wood', () => {
    const ak = byId('ak47');
    const ok = penetrationCheck(ak, 'wood', 0.12);
    expect(ok.blocked).toBe(false);
    expect(ok.multiplier).toBeCloseTo(0.6);
    expect(penetrationCheck(ak, 'wood', 0.3).blocked).toBe(true);
  });

  it('concrete always blocks', () => {
    expect(penetrationCheck(byId('ak47'), 'concrete', 0.01).blocked).toBe(true);
    expect(penetrationCheck(byId('kar98'), 'concrete', 0.01).blocked).toBe(true);
  });
});

describe('5C radial damage + LOS', () => {
  const flat = (): number => 0;

  it('frag profile: 150 dmg at 3 m, 20 at 8 m, 0 beyond', () => {
    const p = byId('frag').throwable!.damageProfile;
    expect(radialDamage(p, 3)).toBeCloseTo(150);
    expect(radialDamage(p, 8)).toBeCloseTo(20);
    expect(radialDamage(p, 8.5)).toBe(0);
  });

  it('a box between blast and target blocks LOS', () => {
    const a = { x: 0, y: 1.5, z: 0 };
    const b = { x: 10, y: 1.5, z: 0 };
    const wall = { minX: 4, maxX: 5, minY: 0, maxY: 4, minZ: -3, maxZ: 3 };
    expect(losBlocked(a, b, [wall], flat)).toBe(true);
    expect(losBlocked(a, b, [], flat)).toBe(false);
  });

  it('a terrain hill between blast and target blocks LOS', () => {
    const hill = (x: number): number => (x >= 3.5 && x <= 6.5 ? 5 : 0);
    const a = { x: 0, y: 1.5, z: 0 };
    const b = { x: 10, y: 1.5, z: 0 };
    expect(losBlocked(a, b, [], (x) => hill(x))).toBe(true);
  });
});

describe('5H TTK niches', () => {
  it('AK kills in 3 chest hits up close (0.20 s)', () => {
    const r = ttkFor(byId('ak47'), 10, 'chest');
    expect(r.shotsToKill).toBe(3);
    expect(r.ttkSec).toBeCloseTo(0.2);
  });

  it('Kar98k one-shots the chest at 100 m', () => {
    const r = ttkFor(byId('kar98'), 100, 'chest');
    expect(r.shotsToKill).toBe(1);
    expect(r.ttkSec).toBe(0);
  });

  it('shotgun one-shots at 10 m with all pellets, needs 2 pulls at 20 m', () => {
    const close = ttkFor(byId('rem870'), 10, 'chest');
    expect(close.shotsToKill).toBe(1);
    expect(close.ttkSec).toBe(0);
    const far = ttkFor(byId('rem870'), 20, 'chest');
    expect(far.shotsToKill).toBe(2);
    expect(far.ttkSec).toBeCloseTo(0.85);
  });

  it('MP5 falls off hard by 60 m vs AK', () => {
    const mp5 = ttkFor(byId('mp5'), 60, 'chest');
    const ak = ttkFor(byId('ak47'), 60, 'chest');
    expect(mp5.damagePerHit).toBeLessThan(ak.damagePerHit);
  });
});
