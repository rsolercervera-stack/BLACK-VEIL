// Phase 5H TTK calculator (offline twin of src/weapons/ballistics.ts).
// Run: node scripts/ttk.mjs   — prints the markdown table used in README.
import { readFileSync, readdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const dir = join(dirname(fileURLToPath(import.meta.url)), '..', 'src', 'config', 'weapons');
const defs = [];
for (const f of readdirSync(dir)) {
  if (f === '_schema.json') continue;
  defs.push(JSON.parse(readFileSync(join(dir, f), 'utf-8')));
}
const ORDER = ['ak47', 'm4a1', 'mp5', 'm249', 'kar98', 'rem870', 'glock17', 'deagle'];
defs.sort((a, b) => ORDER.indexOf(a.id) - ORDER.indexOf(b.id));

function dmgAt(profile, d) {
  if (d <= profile[0].dist) return profile[0].dmg;
  for (let i = 1; i < profile.length; i++) {
    const a = profile[i - 1], b = profile[i];
    if (d <= b.dist) return a.dmg + (b.dmg - a.dmg) * ((d - a.dist) / (b.dist - a.dist));
  }
  return profile[profile.length - 1].dmg;
}
function interval(def) {
  const cycle = (def.class === 'sniper' || def.class === 'shotgun') ? def.reload.chamberTime : 0;
  return Math.max(def.fire.rpm > 0 ? 60 / def.fire.rpm : 0, cycle, 0.05);
}
function ttk(def, dist, zoneMult) {
  const pellets = def.ballistics.pellets > 1 ? def.ballistics.pellets : 1;
  const per = dmgAt(def.damage.profile, dist) * zoneMult * pellets;
  const shots = per > 0 ? Math.ceil(100 / per) : Infinity;
  const t = Number.isFinite(shots) ? (shots - 1) * interval(def) : Infinity;
  return { per, shots, t: Number.isFinite(t) ? t.toFixed(2) : '∞' };
}

console.log('| Arma | 10 m pecho | 10 m cabeza | 30 m pecho | 60 m pecho | 100 m pecho |');
console.log('|---|---:|---:|---:|---:|---:|');
for (const def of defs) {
  if (def.class === 'melee' || def.class === 'throwable') continue;
  const hm = def.damage.zoneMultipliers.head ?? 2.5;
  const f = (r) => `${r.t}s · ${r.shots}×${Math.round(r.per)}`;
  console.log(`| ${def.displayName} | ${f(ttk(def, 10, 1))} | ${f(ttk(def, 10, hm))} | ${f(ttk(def, 30, 1))} | ${f(ttk(def, 60, 1))} | ${f(ttk(def, 100, 1))} |`);
}
console.log('\nFormato: TTK · disparos necesarios × daño por disparo (o por detonación en escopeta, 8 perdigones). Salud 100 PV.');
