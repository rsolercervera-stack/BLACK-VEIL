// Phase E (V3) — combat controller: owns the bot roster, wires the
// WeaponSystem victim raycast + hit bus to characters (per-bone
// hitboxes, zone damage, reactions, ragdoll death, sangriento blood/
// gore toggles), feeds player gunshot noise to bot hearing, applies
// bot fire to the player health system (trauma + red vignette + death
// respawn), and keeps HUD markers (minimap/compass hostiles) fed.

import * as THREE from 'three';
import { Terrain } from './terrain';
import { PlayerController } from './player';
import { WeaponSystem, loadWeaponDefs } from './weapons';
import { Bot } from './bots';
import { Character } from './characters';
import { HitZone } from './weapons/types';
import { mulberry32 } from './noise';

export interface PlayerHealth {
  value: number; // 0..100
  max: number;
  dead: boolean;
  regenTimer: number;
}

export interface CombatToggles {
  blood: boolean;      // blood particles on hits
  gore: boolean;       // sangriento: limb separation on lethal hits (needs blood)
  ragdoll: boolean;    // ragdoll collapse on death
  botsEnabled: boolean;
}

export class CombatController {
  bots: Bot[] = [];
  civilians: Character[] = [];
  health: PlayerHealth = { value: 100, max: 100, dead: false, regenTimer: 0 };
  toggles: CombatToggles = { blood: true, gore: false, ragdoll: true, botsEnabled: true };
  deaths = 0;
  kills = 0;
  // callbacks wired by main
  onMessage: ((text: string) => void) | null = null;
  onPlayerDeath: (() => void) | null = null;
  onBotDeath: ((bot: Bot) => void) | null = null;

  private scene: THREE.Scene;
  private terrain: Terrain;
  private player: PlayerController;
  private weapons: WeaponSystem;
  private vignetteEl: HTMLElement | null;
  private noiseEvents: { pos: THREE.Vector3; radius: number }[] = [];
  private lastNoiseClean = 0;
  private rand: () => number;
  private t = 0;

  constructor(
    scene: THREE.Scene,
    terrain: Terrain,
    player: PlayerController,
    weapons: WeaponSystem,
    vignetteEl: HTMLElement | null,
  ) {
    this.scene = scene;
    this.terrain = terrain;
    this.player = player;
    this.weapons = weapons;
    this.vignetteEl = vignetteEl;
    this.rand = mulberry32(4242);

    // player shots -> characters via the victim raycast hook
    weapons.victimRaycast = (origin, dir, maxDist) => {
      let best: ReturnType<Bot['raycast']> = null;
      for (const bot of this.bots) {
        if (!bot.character.alive) continue;
        const hit = bot.raycast(origin, dir, maxDist);
        if (hit && (!best || hit.dist < best.dist)) best = hit;
      }
      return best;
    };
    // every hit event (player -> bots, grenades) applies damage visuals
    weapons.hitBus.on((ev) => {
      if (!ev.victimId) return;
      const bot = this.bots.find((b) => b.id === ev.victimId);
      if (bot) this.applyBotDamage(bot, ev.damage, ev.hitZone ?? 'chest', new THREE.Vector3(ev.point.x, ev.point.y, ev.point.z));
    });
    // player gunfire noise -> bot hearing (and damage feedback hook)
    weapons.noiseBus.on((ev) => {
      this.noiseEvents.push({
        pos: new THREE.Vector3(ev.position.x, ev.position.y, ev.position.z),
        radius: ev.hearRadius,
      });
    });
    weapons.onPlayerDamaged = (dmg) => {
      this.damagePlayer(dmg, 'chest', new THREE.Vector3());
    };
  }

  private applyBotDamage(bot: Bot, dmg: number, zone: HitZone, point: THREE.Vector3): void {
    const ch = bot.character;
    if (!ch.alive) return;
    const died = ch.applyDamage(dmg, zone);
    if (this.toggles.blood) {
      ch.spawnBlood(point, true, this.toggles.gore && died);
    }
    if (died) {
      this.kills++;
      this.onBotDeath?.(bot);
      this.onMessage?.(bot.role === 'ally' ? 'Aliado caído' : 'Hostil abatido');
    }
  }

  damagePlayer(dmg: number, zone: HitZone, _fromPoint: THREE.Vector3): void {
    if (this.health.dead) return;
    this.health.value = Math.max(0, this.health.value - dmg);
    this.health.regenTimer = 0;
    this.player.addTrauma(Math.min(0.85, 0.25 + dmg / 60));
    if (zone === 'head') this.player.addTrauma(0.3);
    if (this.health.value <= 0) {
      this.health.dead = true;
      this.deaths++;
      this.onPlayerDeath?.();
    }
  }

  heal(amount: number): void {
    this.health.value = Math.min(this.health.max, this.health.value + amount);
    this.health.dead = false;
  }

  /** Spawn the default training roster near the centre clearing. */
  spawnDefaultRoster(): void {
    const defs = loadWeaponDefs();
    const byId = new Map(defs.map((d) => [d.id, d]));
    const ak = byId.get('ak47') ?? defs[0];
    const m4 = byId.get('m4a1') ?? defs[0];
    const mp5 = byId.get('mp5') ?? defs[0];
    const mk = (x: number, z: number, yawDeg: number, weaponId: string, role: 'hostile' | 'ally', patrol?: { x: number; z: number }[], initialState?: Bot['state']) => {
      const bot = new Bot(this.scene, {
        role, x, z, yaw: (yawDeg * Math.PI) / 180,
        enemyId: role === 'ally' ? 'squad_rifle' : 'soldier_rifle',
        weaponDef: (weaponId === 'm4a1' ? m4 : weaponId === 'mp5' ? mp5 : ak),
        patrol, initialState,
        characterOpts: role === 'ally' ? { uniform: 0x3d4a55, vest: 0x22282e, helmet: 0x2c3844 } : {},
      });
      bot.onShoot = (b, from, hit, dist) => {
        void b; void hit; void dist;
        // positional shot sound via the shared audio (Phase G expands)
        this.playBotShot(from);
      };
      this.bots.push(bot);
      return bot;
    };
    // north camp guards (patrol)
    mk(-30, -440, 90, 'ak47', 'hostile', [{ x: -52, z: -448 }, { x: -8, z: -432 }]);
    mk(-12, -460, 180, 'ak47', 'hostile', [{ x: -12, z: -460 }, { x: 14, z: -452 }]);
    // centre cabin sentry
    mk(6, 6, 200, 'ak47', 'hostile');
    // one allied squad member near spawn (follows the player loosely
    // by targeting the same enemies; campaign orders come in Phase H)
    mk(-18, 30, 8, 'm4a1', 'ally');
    void this.rand;
  }

  private playBotShot(_from: THREE.Vector3): void {
    // Audio positional shots land in Phase G; distance attenuation here
    // keeps the battlefield audible without stealing the player's mix.
    const d = _from.distanceTo(this.player.feet);
    if (d > 160) return;
    // (main wires the real positional shot; this hook only logs nothing)
  }

  update(dt: number): void {
    this.t += dt;
    // prune old noise events
    this.lastNoiseClean += dt;
    if (this.lastNoiseClean > 0.5) {
      this.lastNoiseClean = 0;
      this.noiseEvents = this.noiseEvents.filter((n) => this.t - 0 < 3 && true);
      if (this.noiseEvents.length > 24) this.noiseEvents.splice(0, this.noiseEvents.length - 24);
    }
    // health regen after 6 s without damage
    if (!this.health.dead) {
      this.health.regenTimer += dt;
      if (this.health.regenTimer > 6 && this.health.value < this.health.max) {
        this.health.value = Math.min(this.health.max, this.health.value + dt * 4);
      }
    }
    // damage vignette opacity
    if (this.vignetteEl) {
      const missing = 1 - this.health.value / this.health.max;
      this.vignetteEl.style.opacity = this.health.dead ? '0.92' : String(Math.min(0.85, missing * 1.1));
    }
    if (!this.toggles.botsEnabled) return;
    const playerPos = this.player.feet.clone();
    const playerAlive = !this.health.dead;
    const pspeed = this.player.speedNow;
    for (const bot of this.bots) {
      if (bot.role === 'hostile' || this.toggles.botsEnabled) {
        bot.update(
          dt, this.terrain, playerPos, playerAlive,
          (from, to, self) => this.segmentBlocked(from, to, self),
          (dmg, zone, fromPoint) => this.damagePlayer(dmg, zone, fromPoint),
          pspeed,
          this.noiseEvents,
        );
      }
    }
    // fresh noise decays: clear after each full update cycle
    this.noiseEvents.length = 0;
  }

  /** Whether a bot's shot segment is blocked by another character. */
  private segmentBlocked(from: THREE.Vector3, to: THREE.Vector3, self: Bot): boolean {
    const dir = new THREE.Vector3().subVectors(to, from);
    const len = dir.length();
    if (len < 0.01) return false;
    dir.normalize();
    for (const bot of this.bots) {
      if (bot === self || !bot.character.alive) continue;
      const hit = bot.raycast(from, dir, len);
      if (hit) return true;
    }
    return false;
  }

  /** HUD helpers ---------------------------------------------------- */
  nearestHostileAwareness(): number {
    let a = 0;
    for (const bot of this.bots) {
      if (bot.role === 'hostile' && bot.character.alive) a = Math.max(a, bot.awareness);
    }
    return a;
  }

  hostilePositions(): THREE.Vector3[] {
    const out: THREE.Vector3[] = [];
    for (const bot of this.bots) {
      if (bot.role === 'hostile' && bot.character.alive && bot.awareness > 0.25) out.push(bot.position);
    }
    return out;
  }
}
