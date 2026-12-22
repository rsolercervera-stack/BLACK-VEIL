// Phase H (V3) — data-driven campaign engine.
//
// Missions are JSON (src/config/missions/*.json): spawn setup (hostiles,
// allies, civilians with routes), a sequential objective list
// (reach / intel-hold / eliminate / defend / extract), checkpoints on
// every objective, optional fail conditions (timer, civilian deaths),
// dialogue lines rendered as radio subtitles, an S/A/B/C grade, and
// allied-squad orders (follow/hold keys in main). The engine never
// touches rendering; main feeds it the player/combat state each frame
// and it drives HUD text, subtitles, spawns and checkpoints.

import { CombatController } from '../controller';
import { Bot } from '../bots';
import { PlayerController } from '../player';
import { Terrain } from '../terrain';
import { clamp } from '../noise';

export interface MissionSpawn {
  tag: string;
  enemyId: string;
  weaponId: string;
  x: number;
  z: number;
  yawDeg: number;
  patrol?: Array<{ x: number; z: number }>;
}

export interface MissionObjective {
  id: string;
  text: string;
  type: 'reach' | 'intel' | 'eliminate' | 'defend' | 'extract';
  x?: number;
  z?: number;
  r?: number;
  holdSec?: number;
  count?: number;
  tagPrefix?: string;
  durationSec?: number;
  /** Enemies spawned when this objective starts (alarm waves etc.). */
  spawnOnStart?: MissionSpawn[];
  radio?: string;
  /** Checkpoint respawn applied when this objective completes. */
  checkpoint?: { x: number; z: number; yawDeg: number };
}

export interface MissionDef {
  id: string;
  title: string;
  briefing: string[];
  weather: 'dawn' | 'dusk' | 'overcast' | 'rain' | 'night';
  start: { x: number; z: number; yawDeg: number };
  timeLimitSec?: number;
  failIfCivilianDeaths?: number;
  enemies: MissionSpawn[];
  allies: Array<Omit<MissionSpawn, 'tag'>>;
  civilians?: Array<{ x: number; z: number; route: Array<{ x: number; z: number }> }>;
  objectives: MissionObjective[];
  debriefSuccess: string[];
  debriefFail: string[];
}

export interface MissionResults {
  success: boolean;
  grade: string;
  timeSec: number;
  kills: number;
  deaths: number;
  civilianCasualties: number;
  detections: number;
  failReason?: string;
}

export interface EngineHooks {
  message: (text: string, sec?: number) => void;
  subtitle: (text: string, dur?: number) => void;
  setWeather: (w: MissionDef['weather']) => void;
  teleport: (x: number, z: number, yawDeg: number) => void;
}

export type AllyOrder = 'follow' | 'hold';

export class MissionEngine {
  active = false;
  def: MissionDef | null = null;
  results: MissionResults | null = null;
  allyOrder: AllyOrder = 'follow';

  private combat: CombatController;
  private player: PlayerController;
  private terrain: Terrain;
  private hooks: EngineHooks;
  private objIdx = 0;
  private holdProgress = 0;
  private elapsed = 0;
  private detections = 0;
  private wasDetected = false;
  private startKills = 0;
  private startDeaths = 0;
  private civBaseline = 0;
  private checkpoint: { x: number; z: number; yawDeg: number } | null = null;
  private missionBotTags = new Map<string, Bot>();
  private finished = false;

  constructor(combat: CombatController, player: PlayerController, terrain: Terrain, hooks: EngineHooks) {
    this.combat = combat;
    this.player = player;
    this.terrain = terrain;
    this.hooks = hooks;
  }

  start(def: MissionDef): void {
    this.def = def;
    this.active = true;
    this.finished = false;
    this.results = null;
    this.objIdx = 0;
    this.holdProgress = 0;
    this.elapsed = 0;
    this.detections = 0;
    this.wasDetected = false;
    this.startKills = this.combat.kills;
    this.startDeaths = this.combat.deaths;
    this.civBaseline = 0;
    this.checkpoint = { ...def.start };
    this.missionBotTags.clear();

    this.hooks.setWeather(def.weather);
    this.hooks.teleport(def.start.x, def.start.z, def.start.yawDeg);
    this.combat.heal(100);

    for (const e of def.enemies) this.spawnTagged(e);
    for (const a of def.allies) {
      const bot = this.combat.spawnBot({
        role: 'ally', enemyId: a.enemyId, weaponId: a.weaponId,
        x: a.x, z: a.z, yawDeg: a.yawDeg, patrol: a.patrol,
      });
      this.missionBotTags.set('ally:' + bot.id, bot);
    }
    for (const c of def.civilians ?? []) this.combat.spawnCivilian(c.x, c.z, c.route);

    const first = def.objectives[0];
    if (first?.spawnOnStart) for (const e of first.spawnOnStart) this.spawnTagged(e);
    this.hooks.subtitle(`MISIÓN: ${def.title}`, 4);
    if (def.briefing[0]) this.hooks.subtitle(def.briefing[0], 6);
    if (first) this.hooks.message(`Objetivo: ${first.text}`, 5);
  }

  private spawnTagged(e: MissionSpawn): void {
    const bot = this.combat.spawnBot({
      role: 'hostile', enemyId: e.enemyId, weaponId: e.weaponId,
      x: e.x, z: e.z, yawDeg: e.yawDeg, patrol: e.patrol, tag: e.tag,
    });
    this.missionBotTags.set(e.tag, bot);
  }

  currentObjective(): MissionObjective | null {
    if (!this.def || this.finished) return null;
    return this.def.objectives[this.objIdx] ?? null;
  }

  objectiveText(): string {
    const o = this.currentObjective();
    return o ? `OBJETIVO: ${o.text}` : '';
  }

  /** Called by main on player death: true when the engine respawned. */
  onPlayerDeath(): boolean {
    if (!this.active || this.finished || !this.checkpoint) return false;
    this.hooks.teleport(this.checkpoint.x, this.checkpoint.z, this.checkpoint.yawDeg);
    this.combat.heal(100);
    this.hooks.subtitle('Reincorporado al último punto de control.', 3);
    return true;
  }

  update(dt: number): void {
    if (!this.active || this.finished || !this.def) return;
    this.elapsed += dt;
    const def = this.def;

    // detection tracking (any hostile awareness spike = spotted)
    const aw = this.combat.nearestHostileAwareness();
    const detected = aw > 0.92;
    if (detected && !this.wasDetected) this.detections++;
    this.wasDetected = detected;

    // civilian casualties
    let civDead = 0;
    for (const c of this.combat.civilians) if (!c.ch.alive) civDead++;
    if (def.failIfCivilianDeaths !== undefined && civDead > this.civBaseline + def.failIfCivilianDeaths) {
      this.finish(false, 'Víctima civil');
      return;
    }

    // timer fail
    if (def.timeLimitSec && this.elapsed > def.timeLimitSec) {
      this.finish(false, 'Tiempo agotado');
      return;
    }

    this.updateCivilians(dt);
    this.updateAllies(dt);

    const obj = this.currentObjective();
    if (!obj) { this.finish(true); return; }
    const p = this.player.feet;
    const distTo = (x: number, z: number) => Math.hypot(p.x - x, p.z - z);
    let complete = false;

    switch (obj.type) {
      case 'reach':
      case 'extract':
        complete = distTo(obj.x ?? 0, obj.z ?? 0) < (obj.r ?? 10);
        break;
      case 'intel': {
        const inside = distTo(obj.x ?? 0, obj.z ?? 0) < (obj.r ?? 5);
        this.holdProgress = inside ? this.holdProgress + dt : Math.max(0, this.holdProgress - dt * 0.5);
        complete = this.holdProgress >= (obj.holdSec ?? 3);
        break;
      }
      case 'eliminate': {
        const need = obj.count ?? 1;
        let dead = 0;
        for (const [tag, bot] of this.missionBotTags) {
          if (tag.startsWith('ally:')) continue;
          if (obj.tagPrefix && !tag.startsWith(obj.tagPrefix)) continue;
          if (!bot.character.alive) dead++;
        }
        complete = dead >= need;
        break;
      }
      case 'defend': {
        const inside = distTo(obj.x ?? 0, obj.z ?? 0) < (obj.r ?? 20);
        this.holdProgress = inside ? this.holdProgress + dt : Math.max(0, this.holdProgress - dt * 0.25);
        complete = this.holdProgress >= (obj.durationSec ?? 30);
        break;
      }
    }

    if (complete) this.advance();
  }

  private advance(): void {
    const def = this.def!;
    const obj = this.currentObjective();
    if (obj?.checkpoint) this.checkpoint = { ...obj.checkpoint };
    if (obj?.radio) this.hooks.subtitle(obj.radio, 5);
    this.objIdx++;
    this.holdProgress = 0;
    const next = this.currentObjective();
    if (!next) { this.finish(true); return; }
    if (next.spawnOnStart) for (const e of next.spawnOnStart) this.spawnTagged(e);
    if (next.radio) this.hooks.subtitle(next.radio, 5);
    this.hooks.message(`Objetivo cumplido. Siguiente: ${next.text}`, 5);
  }

  private finish(success: boolean, failReason?: string): void {
    const def = this.def!;
    this.finished = true;
    let civDead = 0;
    for (const c of this.combat.civilians) if (!c.ch.alive) civDead++;
    const deaths = this.combat.deaths - this.startDeaths;
    let grade = 'C';
    if (success) {
      let score = 100;
      score -= this.detections * 12;
      score -= deaths * 18;
      score -= civDead * 60;
      if (def.timeLimitSec) score -= Math.max(0, (this.elapsed / def.timeLimitSec - 0.6) * 25);
      grade = score >= 92 ? 'S' : score >= 75 ? 'A' : score >= 55 ? 'B' : 'C';
    } else grade = 'F';
    this.results = {
      success, grade,
      timeSec: Math.round(this.elapsed),
      kills: this.combat.kills - this.startKills,
      deaths, civilianCasualties: civDead,
      detections: this.detections, failReason,
    };
    const lines = success ? def.debriefSuccess : def.debriefFail;
    for (const l of lines) this.hooks.message(l, 6);
    this.hooks.subtitle(
      success ? `MISIÓN CUMPLIDA — Nota ${grade}` : `MISIÓN FALLIDA${failReason ? ' (' + failReason + ')' : ''}`,
      8,
    );
  }

  private updateCivilians(dt: number): void {
    for (const c of this.combat.civilians) {
      const ch = c.ch;
      if (!ch.alive) { ch.update(dt, (x, z) => this.terrain.height(x, z), 0); continue; }
      const wp = c.route[c.idx] ?? c.route[0]!;
      const dx = wp.x - ch.position.x;
      const dz = wp.z - ch.position.z;
      const d = Math.hypot(dx, dz);
      if (d < 1.2) { c.idx = (c.idx + 1) % c.route.length; continue; }
      const sp = c.speed;
      ch.position.x += (dx / d) * sp * dt;
      ch.position.z += (dz / d) * sp * dt;
      ch.position.y = this.terrain.height(ch.position.x, ch.position.z);
      ch.yaw = Math.atan2(-dx, -dz);
      ch.stridePhase += dt * sp * 1.3;
      ch.update(dt, (x, z) => this.terrain.height(x, z), sp);
    }
  }

  private updateAllies(dt: number): void {
    for (const [tag, bot] of this.missionBotTags) {
      if (!tag.startsWith('ally:')) continue;
      const ch = bot.character;
      if (!ch.alive || this.allyOrder !== 'follow') continue;
      const p = this.player.feet;
      const fx = -Math.sin(this.player.yaw);
      const fz = -Math.cos(this.player.yaw);
      // formation slot: 2.5 m behind-left of the player
      const tx = p.x + fx * -2.5 - Math.cos(this.player.yaw) * 1.6;
      const tz = p.z + fz * -2.5 + Math.sin(this.player.yaw) * 1.6;
      const d = Math.hypot(tx - ch.position.x, tz - ch.position.z);
      if (d > 45) {
        ch.position.set(tx, this.terrain.height(tx, tz), tz);
      } else if (d > 2) {
        const sp = clamp(d * 0.9, 0, 6.5);
        ch.position.x += ((tx - ch.position.x) / d) * sp * dt;
        ch.position.z += ((tz - ch.position.z) / d) * sp * dt;
        ch.position.y = this.terrain.height(ch.position.x, ch.position.z);
        ch.stridePhase += dt * sp * 1.35;
      }
    }
    void dt;
  }
}
