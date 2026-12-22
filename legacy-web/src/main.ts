// BLACK VEIL forest map — entry point.
// Builds the world in phases: terrain -> vegetation -> structures ->
// atmosphere -> player -> HUD/audio, then runs the render loop with
// quality/weather presets applied from config.ts.

import * as THREE from 'three';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';
import { DEFAULT_CONFIG, GameConfig, QualityName, QUALITIES, SPAWNS, WEATHERS, WeatherName, ZONES } from './config';
import { Terrain } from './terrain';
import { Vegetation } from './vegetation';
import { buildForestProps } from './props';
import { PlayerController } from './player';
import { Hud } from './hud';
import { ForestAudio } from './audio';
import { Atmosphere } from './effects';
import { WeaponSystem } from './weapons';
import { PlayerBody } from './body';
import { CombatController } from './controller';
import { MissionEngine, MissionDef } from './campaign/engine';
import mission1Json from './config/missions/mission1.json';
import mission2Json from './config/missions/mission2.json';

const params = new URLSearchParams(location.search);
const config: GameConfig = { ...DEFAULT_CONFIG };
if (params.get('seed')) config.seed = parseInt(params.get('seed')!, 10) || config.seed;
const qParam = params.get('quality');
if (qParam && qParam in QUALITIES) config.quality = qParam as QualityName;
const wParam = params.get('weather');
if (wParam && wParam in WEATHERS) config.weather = wParam as WeatherName;

const container = document.getElementById('app')!;
const overlay = document.getElementById('overlay')!;
const hudEl = document.getElementById('hud')!;
const ammoEl = document.getElementById('ammo');
let lastAmmoTxt = '';
const loadingEl = document.getElementById('loading');

// Visible error surface: a silent black screen is the worst failure
// mode, so any runtime problem lands in #errbar where the player can
// read it (and report it) instead of staring at nothing.
function showError(message: string): void {
  const bar = document.getElementById('errbar');
  if (bar) {
    bar.style.display = 'block';
    bar.textContent = 'ERROR: ' + message + '  (recarga la página; si persiste, cópiame este texto)';
  }
}
window.addEventListener('error', (ev) => showError(ev.message || 'error desconocido'));
window.addEventListener('unhandledrejection', (ev) => showError(String((ev.reason as Error)?.message ?? ev.reason)));

if (!document.createElement('canvas').getContext('webgl2')) {
  if (loadingEl) loadingEl.textContent = 'TU NAVEGADOR NO SOPORTA WEBGL2 — prueba Chrome/Edge/Firefox recientes con aceleración por hardware activada.';
  throw new Error('WebGL2 no disponible en este navegador');
}

const renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.05;
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;
// Shadows re-render only when something that casts/moves changes
// (sun snap cell, chunk caster toggles, quality/weather switches).
// The scene is static apart from wind sway, so this saves a full
// shadow pass on most frames without visible difference.
renderer.shadowMap.autoUpdate = false;
renderer.info.autoReset = false; // profiler reads whole-frame totals
function requestShadowUpdate(): void {
  renderer.shadowMap.needsUpdate = true;
}

// ---- GPU identity (phase-0 panel): name the real renderer so a
// software/integrated fallback is visible instead of guessed. ----
const glCtx = renderer.getContext();
interface DebugRendererInfoExt { UNMASKED_RENDERER_WEBGL: number; UNMASKED_VENDOR_WEBGL: number; }
const debugRendererExt = glCtx.getExtension('WEBGL_debug_renderer_info') as unknown as DebugRendererInfoExt | null;
const GPU_RENDERER = debugRendererExt
  ? String(glCtx.getParameter(debugRendererExt.UNMASKED_RENDERER_WEBGL))
  : String(glCtx.getParameter(glCtx.RENDERER));
const GPU_VENDOR = debugRendererExt
  ? String(glCtx.getParameter(debugRendererExt.UNMASKED_VENDOR_WEBGL))
  : String(glCtx.getParameter(glCtx.VENDOR));
const SOFTWARE_RENDERER = /swiftshader|llvmpipe|software|basic render|angle \(google/i.test(GPU_RENDERER);
if (SOFTWARE_RENDERER) {
  console.warn(`[BVForest] RENDER POR SOFTWARE detectado: ${GPU_RENDERER} (${GPU_VENDOR}). Ningún preset compensará esto: activa la aceleración por hardware en el navegador.`);
}
interface GpuTimerExt { TIME_ELAPSED_EXT: number; GPU_DISJOINT_EXT: number; }
const gpuTimerExt = glCtx.getExtension('EXT_disjoint_timer_query_webgl2') as unknown as GpuTimerExt | null;
container.appendChild(renderer.domElement);

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x9db8c8);
scene.fog = new THREE.FogExp2(0xb6c2bd, 0.0028);

const camera = new THREE.PerspectiveCamera(72, innerWidth / innerHeight, 0.1, 2600);
scene.add(camera);

// ---- sky dome (gradient shader, recoloured per weather) ----
const skyUniforms = {
  topColor: { value: new THREE.Color(0x7fa3bd) },
  horizonColor: { value: new THREE.Color(0xd8c9a8) },
  bottomColor: { value: new THREE.Color(0x39432f) },
};
const sky = new THREE.Mesh(
  new THREE.SphereGeometry(600, 24, 12), // inside every preset's camera.far (min 950)
  new THREE.ShaderMaterial({
    uniforms: skyUniforms,
    side: THREE.BackSide,
    depthWrite: false,
    fog: false,
    vertexShader: 'varying vec3 vP; void main(){ vP = position; gl_Position = projectionMatrix * modelViewMatrix * vec4(position,1.0); }',
    fragmentShader: [
      'uniform vec3 topColor; uniform vec3 horizonColor; uniform vec3 bottomColor; varying vec3 vP;',
      'void main(){ float h = normalize(vP).y;',
      ' vec3 c = h > 0.0 ? mix(horizonColor, topColor, pow(h, 0.55)) : mix(horizonColor, bottomColor, pow(-h, 0.6));',
      ' gl_FragColor = vec4(c, 1.0); }',
    ].join('\n'),
  }),
);
sky.frustumCulled = false;
scene.add(sky);

const SKY: Record<WeatherName, { top: number; horizon: number; bottom: number }> = {
  dawn: { top: 0x7fa3bd, horizon: 0xe2cf9f, bottom: 0x3a4430 },
  dusk: { top: 0x565a7e, horizon: 0xdd9160, bottom: 0x33302c },
  overcast: { top: 0x8fa3ab, horizon: 0xbcc2ba, bottom: 0x424a3e },
  rain: { top: 0x6e7f88, horizon: 0x95a39b, bottom: 0x3a4038 },
  night: { top: 0x0a1424, horizon: 0x233044, bottom: 0x0a0f0c },
};

// ---- lights ----
const hemi = new THREE.HemisphereLight(0xbdd3e0, 0x4a5638, 0.55);
scene.add(hemi);
const sun = new THREE.DirectionalLight(0xffc98a, 3.0);
sun.castShadow = true;
sun.shadow.camera.left = -100;
sun.shadow.camera.right = 100;
sun.shadow.camera.top = 100;
sun.shadow.camera.bottom = -100;
sun.shadow.camera.near = 1;
sun.shadow.camera.far = 700;
sun.shadow.bias = -0.0004;
sun.shadow.normalBias = 0.9;
scene.add(sun);
scene.add(sun.target);

// post-processing (bloom on High/Ultra only)
let composer: EffectComposer | null = null;
let composerBroken = false;
let composerProbed = false;
let bloomPass: UnrealBloomPass | null = null;
function ensureComposer(): EffectComposer {
  if (composer) return composer;
  // NOTE: no multisampled custom target. On some GPUs/browsers a
  // HalfFloat+MSAA framebuffer comes up incomplete and the composer
  // renders pure black with no error — plain HalfFloat is the safe path.
  const rt = new THREE.WebGLRenderTarget(innerWidth, innerHeight, { type: THREE.HalfFloatType });
  composer = new EffectComposer(renderer, rt);
  composer.addPass(new RenderPass(scene, camera));
  bloomPass = new UnrealBloomPass(new THREE.Vector2(innerWidth, innerHeight), 0.32, 0.55, 0.88);
  composer.addPass(bloomPass);
  composer.addPass(new OutputPass());
  return composer;
}

// world objects (filled in init)
let terrain: Terrain;
let vegetation: Vegetation;
let player: PlayerController;
let hud: Hud;
let audio: ForestAudio;
let atmosphere: Atmosphere;
let weapons: WeaponSystem;
let playerBody: PlayerBody;
let combat: CombatController;
let engine: MissionEngine | null = null;
let thirdPerson = false;
let photoMode = false;
let barkShownAt = -99;
let curT = 0;
let subtitleUntil = 0;
function showSubtitle(text: string, dur = 3): void {
  const sub = document.getElementById('subtitle');
  if (!sub) return;
  sub.textContent = text;
  sub.style.display = 'block';
  subtitleUntil = curT + dur;
}
let lastBodyGun: THREE.Group | null = null;

// ---- Phase B: baked lightmaps fetched during loading (precarga total) ----
type BakedWeather = 'dawn' | 'dusk' | 'overcast' | 'night';
const bakedMaps = new Map<BakedWeather, Uint8Array>();
let bakedMeta = { size: 0, extent: 0 };

function decodeBase64U8(b64: string): Uint8Array {
  const bin = atob(b64);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

async function loadBakedMaps(progress: (pct: number) => void): Promise<void> {
  const base = import.meta.env.BASE_URL || '/';
  try {
    const manRes = await fetch(`${base}baked/manifest.json`);
    if (!manRes.ok) throw new Error(`manifest ${manRes.status}`);
    const manifest = (await manRes.json()) as { size: number; extent: number; weathers: string[] };
    bakedMeta = { size: manifest.size, extent: manifest.extent };
    const names = manifest.weathers;
    for (let i = 0; i < names.length; i++) {
      const name = names[i];
      const res = await fetch(`${base}baked/light-${name}.json`);
      if (!res.ok) throw new Error(`light-${name} ${res.status}`);
      const payload = (await res.json()) as { data: string };
      bakedMaps.set(name as BakedWeather, decodeBase64U8(payload.data));
      progress(Math.round(((i + 1) / names.length) * 100));
    }
    console.info(`[BVForest] baked lightmaps loaded: ${bakedMaps.size} presets (${bakedMeta.size}^2 over ±${bakedMeta.extent} m)`);
  } catch (err) {
    console.warn('[BVForest] baked lightmaps unavailable, dynamic lighting only', err);
    bakedMaps.clear();
  }
}

function applyBakedForWeather(name: WeatherName): void {
  if (!terrain || bakedMaps.size === 0) return;
  const key = (name === 'rain' ? 'overcast' : name) as BakedWeather;
  const data = bakedMaps.get(key) ?? null;
  terrain.setBaked(data, bakedMeta.size, bakedMeta.extent);
}
let windMult = 1;
let started = false;

// ---- dynamic resolution: hold frame time by adapting render scale ----
// frameMsEma tracks smoothed frame time; every 0.5 s the scale steps
// down (min 0.55x of the preset cap) if frames run long, and back up
// when there is headroom. Reset on quality change + 3 s grace so
// startup hitches do not collapse the resolution.
let dynScale = 1;
let dynTimer = 3;
let frameMsEma = 16.7;
function applyPixelRatio(): void {
  const q = QUALITIES[config.quality];
  const base = Math.min(devicePixelRatio || 1, q.pixelRatioCap);
  const pr = Math.max(0.5, base * (config.dynamicResolution ? dynScale : 1));
  renderer.setPixelRatio(pr);
  if (composer) composer.setPixelRatio(pr);
  renderer.setSize(innerWidth, innerHeight);
  if (composer) composer.setSize(innerWidth, innerHeight);
}

// ---- perf state ----
let chunkTimer = 0;
let lastChunkX = Number.POSITIVE_INFINITY;
let lastChunkZ = Number.POSITIVE_INFINITY;
let lastSunSnapX = Number.NaN;
let lastSunSnapZ = Number.NaN;
const perfEl = document.getElementById('perf');
let perfOn = false;
let perfTimer = 0;

function applyQuality(name: QualityName): void {
  const q = QUALITIES[name];
  config.quality = name;
  if (q.bloom) ensureComposer();
  dynScale = 1;
  dynTimer = 3;
  applyPixelRatio();
  camera.far = q.farPlane;
  camera.updateProjectionMatrix();
  if (terrain) terrain.setDetailAnisotropy(q.anisotropy);
  // shadows
  sun.castShadow = q.shadowSize > 0;
  if (q.shadowSize > 0) {
    sun.shadow.mapSize.set(q.shadowSize, q.shadowSize);
    if (sun.shadow.map) {
      sun.shadow.map.dispose();
      sun.shadow.map = null;
    }
  }
  if (vegetation) {
    vegetation.rebuild(q.treeDensity * config.treeDensity, q.grassDensity);
    // place chunks immediately so the first frames are already culled
    const fx = player ? player.feet.x : SPAWNS.south.x;
    const fz = player ? player.feet.z : SPAWNS.south.z;
    vegetation.updateChunks(fx, fz, q, q.shadowSize > 0);
    vegetation.shadowDirty = false;
    lastChunkX = fx;
    lastChunkZ = fz;
    chunkTimer = 0.25;
  }
  requestShadowUpdate();
  if (atmosphere) atmosphere.setMoteMultiplier(q.particles);
  // precompile programs now (menu/loading) so the first frames and
  // first shots do not hitch on shader compilation
  renderer.compile(scene, camera);
}

function applyWeather(name: WeatherName): void {
  applyBakedForWeather(name);
  const w = WEATHERS[name];
  config.weather = name;
  sun.color.setHex(w.sunColor);
  sun.intensity = w.sunIntensity;
  hemi.intensity = w.hemiIntensity;
  (scene.background as THREE.Color).setHex(w.skyColor);
  (scene.fog as THREE.FogExp2).color.setHex(w.fogColor);
  (scene.fog as THREE.FogExp2).density = w.fogDensity * config.fogDensity;
  renderer.toneMappingExposure = w.exposure;
  const skyCols = SKY[name];
  skyUniforms.topColor.value.setHex(skyCols.top);
  skyUniforms.horizonColor.value.setHex(skyCols.horizon);
  skyUniforms.bottomColor.value.setHex(skyCols.bottom);
  windMult = w.windAmp * config.windAmp;
  if (atmosphere) atmosphere.raining = w.rain;
  if (atmosphere) atmosphere.group.traverse(() => { /* rain toggled in update via group children */ });
  if (terrain) terrain.setWetGround(w.wetGround);
  requestShadowUpdate();
  // rain points visibility follows the flag (2nd points system is rain)
  if (atmosphere) {
    atmosphere.group.children.forEach((child) => {
      if (child instanceof THREE.Points && (child.material as THREE.PointsMaterial).color.getHex() === 0xb9c9d8) {
        child.visible = w.rain;
      }
    });
  }
}

const sunDirVec = new THREE.Vector3();
function sunDirection(out: THREE.Vector3): THREE.Vector3 {
  const w = WEATHERS[config.weather];
  const el = THREE.MathUtils.degToRad(w.sunElevationDeg);
  const az = THREE.MathUtils.degToRad(w.sunAzimuthDeg);
  return out.set(Math.sin(az) * Math.cos(el), Math.sin(el), -Math.cos(az) * Math.cos(el));
}

async function init(): Promise<void> {
  // let the loading text paint before the heavy synchronous build,
  // and keep it updated between phases so a slow machine never looks
  // like a frozen black screen.
  const phase = async (text: string): Promise<void> => {
    if (loadingEl) loadingEl.textContent = text;
    await new Promise((r) => setTimeout(r, 30));
  };
  await phase('CARGANDO LUZ PRECALCULADA… 0%');
  await loadBakedMaps((pct) => {
    if (loadingEl) loadingEl.textContent = `CARGANDO LUZ PRECALCULADA… ${pct}%`;
  });

  await phase('GENERANDO EL TERRENO…');

  terrain = new Terrain(config.seed);
  scene.add(terrain.build());
  applyBakedForWeather(config.weather);

  await phase('PLANTANDO EL BOSQUE…');
  vegetation = new Vegetation(terrain);
  scene.add(vegetation.group);

  await phase('LEVANTANDO ESTRUCTURAS…');
  const props = buildForestProps(terrain, config.seed);
  scene.add(props.group);
  // static world: freeze local matrices of terrain tiles + props
  // (vegetation chunks freeze themselves at creation; sky/player move)
  for (const g of [terrain.mesh, props.group]) {
    g.traverse((o) => { o.matrixAutoUpdate = false; });
  }

  audio = new ForestAudio(config.seed);

  const cabinChimney = new THREE.Vector3(
    ZONES.centerCabin.x + 2.6,
    terrain.height(ZONES.centerCabin.x, ZONES.centerCabin.z) + 8.6,
    ZONES.centerCabin.z - 1.2,
  );
  const emitters = [...props.embers, cabinChimney];
  atmosphere = new Atmosphere(terrain, config.seed, emitters);
  scene.add(atmosphere.group);

  player = new PlayerController(
    camera, renderer.domElement, terrain,
    props.circles, props.boxes, props.platforms,
    {
      onStep: (surface) => audio.step(surface),
      onBoundHit: () => hud?.message('LÍMITE DEL MAPA — DA LA VUELTA'),
    },
  );
  scene.add(camera);
  player.teleport(SPAWNS.south.x, SPAWNS.south.z, SPAWNS.south.yawDeg);
  weapons = new WeaponSystem(scene, camera, terrain, props.circles, props.boxes, player, audio);
  playerBody = new PlayerBody(scene, terrain);
  combat = new CombatController(scene, terrain, player, weapons, document.getElementById('dmgVin'));
  combat.spawnDefaultRoster();
  combat.onMessage = (t) => hud.message(t);
  combat.onBotShot = (bot, from) => {
    const KIND: Record<string, string> = { ak47: 'rifle_heavy', m4a1: 'rifle', mp5: 'smg', kar98: 'sniper', rem870: 'shotgun', glock17: 'pistol', m249: 'rifle_heavy' };
    audio.shotAt(KIND[bot.def.weaponId] ?? 'rifle', from);
  };
  combat.onPlayerHit = (_dmg, zone, fromPoint) => {
    const d = fromPoint.distanceTo(player.feet);
    if (zone === 'head' || _dmg > 2) audio.crack(d);
  };
  combat.onPlayerDeath = () => {
    if (engine && engine.onPlayerDeath()) return; // checkpoint respawn
    hud.message('Has muerto — respawn en el sur (7)');
    combat.heal(100);
    player.teleport(SPAWNS.south.x, SPAWNS.south.z, SPAWNS.south.yawDeg);
  };
  // ---- Phase H: campaign engine --------------------------------------
  engine = new MissionEngine(combat, player, terrain, {
    message: (t, sec) => hud.message(t, sec),
    subtitle: (t, dur) => showSubtitle(t, dur),
    setWeather: (w) => applyWeather(w),
    teleport: (x, z, yawDeg) => player.teleport(x, z, yawDeg),
  });
  try {
    const mode = sessionStorage.getItem('bv-mode');
    if (mode === 'mission1') engine.start(mission1Json as unknown as MissionDef);
    else if (mode === 'mission2') engine.start(mission2Json as unknown as MissionDef);
  } catch { /* corrupted/missing mode -> free-play (default roster) */ }

  hud = new Hud(terrain, props.flags, props.bombSites);
  if (SOFTWARE_RENDERER) {
    hud.message('GPU POR SOFTWARE DETECTADA — activa la aceleración por hardware del navegador (detalle con P)', 14);
  }
  player.onLockChange = (locked) => {
    hudEl.classList.toggle('on', locked);
    overlay.classList.toggle('on', !locked);
    if (locked) audio.init();
  };

  applyQuality(config.quality);
  applyWeather(config.weather);

  // Phase B precarga: compile every program now (async) so the first
  // shot/frame inside the match never stutters on shader compilation.
  await phase('COMPILANDO SHADERS…');
  try {
    await renderer.compileAsync(scene, camera);
  } catch {
    renderer.compile(scene, camera);
  }

  // Phase B: offline cache (production only; dev keeps HMR semantics).
  if (import.meta.env.PROD && 'serviceWorker' in navigator) {
    navigator.serviceWorker.register(`${import.meta.env.BASE_URL}sw.js`).catch(() => { /* optional */ });
  }

  // ---- menu wiring ----
  const qualitySel = document.getElementById('qualitySel') as HTMLSelectElement;
  const weatherSel = document.getElementById('weatherSel') as HTMLSelectElement;
  qualitySel.value = config.quality;
  weatherSel.value = config.weather;
  qualitySel.addEventListener('change', () => { applyQuality(qualitySel.value as QualityName); saveSettingsSoon(); });
  weatherSel.addEventListener('change', () => { applyWeather(weatherSel.value as WeatherName); saveSettingsSoon(); });

  const bindRange = (id: string, valId: string, apply: (v: number) => void) => {
    const el = document.getElementById(id) as HTMLInputElement;
    const val = document.getElementById(valId)!;
    const update = () => {
      const v = parseInt(el.value, 10) / 100;
      val.textContent = `${el.value}%`;
      apply(v);
    };
    el.addEventListener('input', update);
    update();
  };
  let densityTimer: ReturnType<typeof setTimeout> | undefined;
  let settingsTimer: ReturnType<typeof setTimeout> | undefined;
  const saveSettingsSoon = () => { clearTimeout(settingsTimer); settingsTimer = setTimeout(saveSettings, 250); };
  bindRange('densityRange', 'densityVal', (v) => {
    config.treeDensity = v;
    clearTimeout(densityTimer);
    densityTimer = setTimeout(() => applyQuality(config.quality), 450);
  });
  bindRange('fogRange', 'fogVal', (v) => {
    config.fogDensity = v;
    applyWeather(config.weather);
  });
  bindRange('windRange', 'windVal', (v) => {
    config.windAmp = v;
    applyWeather(config.weather);
  });
  bindRange('volumeRange', 'volumeVal', (v) => {
    audio.setVolume(v);
  });

  // ---- Phase F: persisted settings + mode buttons + save/load ----
  const SETTINGS_KEY = 'bv-forest-settings-v1';
  const SAVE_KEY = 'bv-forest-save-v1';
  const saveSettings = () => {
    try {
      localStorage.setItem(SETTINGS_KEY, JSON.stringify({
        quality: config.quality, weather: config.weather,
        fogDensity: config.fogDensity, windAmp: config.windAmp,
        volume: audio.volume, dynamicResolution: config.dynamicResolution,
        blood: combat.toggles.blood, gore: combat.toggles.gore,
        ragdoll: combat.toggles.ragdoll, bots: combat.toggles.botsEnabled,
      }));
    } catch { /* storage unavailable (privacy mode) — settings just won't persist */ }
  };
  const loadSettings = () => {
    try {
      const raw = localStorage.getItem(SETTINGS_KEY);
      return raw ? (JSON.parse(raw) as Record<string, unknown>) : null;
    } catch { return null; }
  };
  const saved = loadSettings();
  if (saved) {
    if (typeof saved.quality === 'string') { qualitySel.value = saved.quality; }
    if (typeof saved.weather === 'string') { weatherSel.value = saved.weather; }
    applyQuality(qualitySel.value as QualityName);
    applyWeather(weatherSel.value as WeatherName);
    if (typeof saved.fogDensity === 'number') { config.fogDensity = saved.fogDensity; applyWeather(config.weather); }
    if (typeof saved.windAmp === 'number') { config.windAmp = saved.windAmp; applyWeather(config.weather); }
    if (typeof saved.volume === 'number') audio.setVolume(saved.volume);
    if (typeof saved.dynamicResolution === 'boolean') config.dynamicResolution = saved.dynamicResolution;
    if (typeof saved.blood === 'boolean') combat.toggles.blood = saved.blood;
    if (typeof saved.gore === 'boolean') combat.toggles.gore = saved.gore;
    if (typeof saved.ragdoll === 'boolean') combat.toggles.ragdoll = saved.ragdoll;
    if (typeof saved.bots === 'boolean') combat.toggles.botsEnabled = saved.bots;
  }
  const bindChk = (id: string, get: () => boolean, set: (v: boolean) => void) => {
    const el = document.getElementById(id) as HTMLInputElement;
    el.checked = get();
    el.addEventListener('change', () => { set(el.checked); saveSettings(); });
  };
  bindChk('bloodChk', () => combat.toggles.blood, (v) => { combat.toggles.blood = v; });
  bindChk('goreChk', () => combat.toggles.gore, (v) => { combat.toggles.gore = v; });
  bindChk('ragdollChk', () => combat.toggles.ragdoll, (v) => { combat.toggles.ragdoll = v; });
  bindChk('botsChk', () => combat.toggles.botsEnabled, (v) => { combat.toggles.botsEnabled = v; });
  bindChk('dynResChk', () => config.dynamicResolution, (v) => { config.dynamicResolution = v; });
  // sens overrides the player default sensitivity live
  const sensEl = document.getElementById('sensRange') as HTMLInputElement;
  const sensVal = document.getElementById('sensVal')!;
  sensEl.addEventListener('input', () => {
    sensVal.textContent = `${sensEl.value}%`;
    player.sensitivityScale = parseInt(sensEl.value, 10) / 100;
  });
  // mode buttons stash the chosen mode; campaign engine (Phase H)
  // reads it from sessionStorage on start.
  const pickMode = (mode: string) => {
    try { sessionStorage.setItem('bv-mode', mode); } catch { /* ignore */ }
    hud.message(mode === 'freeplay' ? 'Modo libre' : mode === 'mission1' ? 'Misión 1 «Bosque»' : 'Misión 2 «Casa Segura»');
  };
  document.getElementById('freeplayBtn')!.addEventListener('click', () => pickMode('freeplay'));
  document.getElementById('mission1Btn')!.addEventListener('click', () => pickMode('mission1'));
  document.getElementById('mission2Btn')!.addEventListener('click', () => pickMode('mission2'));
  // pause-menu save slots (localStorage): position + health + kills
  const saveNote = document.getElementById('saveNote')!;
  document.getElementById('saveBtn')!.addEventListener('click', () => {
    try {
      localStorage.setItem(SAVE_KEY, JSON.stringify({
        x: player.feet.x, y: player.feet.y, z: player.feet.z, yaw: player.yaw,
        health: combat.health.value, kills: combat.kills, deaths: combat.deaths,
        quality: config.quality, weather: config.weather,
      }));
      saveNote.textContent = 'guardado ✓';
    } catch { saveNote.textContent = 'sin espacio'; }
  });
  document.getElementById('loadBtn')!.addEventListener('click', () => {
    try {
      const raw = localStorage.getItem(SAVE_KEY);
      if (!raw) { saveNote.textContent = 'sin partida'; return; }
      const sv = JSON.parse(raw) as { x: number; y: number; z: number; yaw: number; health: number; kills: number; deaths: number };
      player.teleport(sv.x, sv.z, (sv.yaw * 180) / Math.PI);
      player.feet.y = sv.y;
      combat.heal(sv.health);
      combat.kills = sv.kills;
      combat.deaths = sv.deaths;
      saveNote.textContent = 'cargado ✓';
    } catch { saveNote.textContent = 'error'; }
  });
  saveSettings();

  const seedInput = document.getElementById('seedInput') as HTMLInputElement;
  seedInput.value = String(config.seed);
  document.getElementById('seedBtn')!.addEventListener('click', () => {
    const s = parseInt(seedInput.value, 10);
    if (!Number.isNaN(s)) location.search = `?seed=${s}`;
  });

  document.getElementById('playBtn')!.addEventListener('click', () => {
    const p = renderer.domElement.requestPointerLock() as unknown as Promise<void> | undefined;
    if (p && typeof p.catch === 'function') {
      p.catch(() => hud.message('Haz clic otra vez para capturar el ratón', 3));
    }
  });

  window.addEventListener('keydown', (ev) => {
    if (ev.code === 'KeyP') {
      perfOn = !perfOn;
      if (perfEl) perfEl.style.display = perfOn ? 'block' : 'none';
      return;
    }
    if (document.pointerLockElement !== renderer.domElement) return;
    // 1/2 are weapon slots now; teleports moved to 7/8/9
    if (ev.code === 'Digit7') { player.teleport(SPAWNS.south.x, SPAWNS.south.z, SPAWNS.south.yawDeg); hud.message('Despliegue sur'); }
    if (ev.code === 'Digit8') { player.teleport(SPAWNS.center.x, SPAWNS.center.z, SPAWNS.center.yawDeg); hud.message('Claro de la cabaña'); }
    if (ev.code === 'Digit9') { player.teleport(SPAWNS.north.x, SPAWNS.north.z, SPAWNS.north.yawDeg); hud.message('Campamento norte'); }
    if (ev.code === 'Comma') {
      if (engine) engine.allyOrder = 'follow';
      hud.message('Escuadra: seguidme (,)');
    }
    if (ev.code === 'Period') {
      if (engine) engine.allyOrder = 'hold';
      hud.message('Escuadra: mantened posiciones (.)');
    }
    if (ev.code === 'KeyH') {
      thirdPerson = !thirdPerson;
      weapons.setViewmodelSuppressed(thirdPerson);
      hud.message(thirdPerson ? 'Tercera persona (H)' : 'Primera persona (H)');
    }
    if (ev.code === 'F2') {
      ev.preventDefault();
      photoMode = !photoMode;
      hudEl.style.display = photoMode ? 'none' : '';
      if (ammoEl) ammoEl.style.display = photoMode ? 'none' : '';
    }
  });

  window.addEventListener('resize', () => {
    camera.aspect = innerWidth / innerHeight;
    camera.updateProjectionMatrix();
    applyPixelRatio();
  });

  loadingEl?.remove();
  overlay.classList.add('on');
  started = true;
  hud.message('Pulsa ENTRAR AL BOSQUE para jugar', 6);

  // Phase A (V3): one-line GPU/backend dump for the user's report.
  console.info(
    `[BVForest] GPU=${GPU_RENDERER} | vendor=${GPU_VENDOR} | software=${SOFTWARE_RENDERER} | ` +
    `backend=WebGL2 | DPR=${window.devicePixelRatio || 1} | canvas=${renderer.domElement.width}x${renderer.domElement.height}`,
  );

  // debug/tuning handle for the console
  (window as unknown as { BVFOREST: unknown }).BVFOREST = {
    config, terrain, vegetation, player, audio, weapons,
    setWeather: applyWeather, setQuality: applyQuality,
  };
}

const clock = new THREE.Clock();
const sunDirTmp = new THREE.Vector3();

let frameErrorShown = false;
function animate(): void {
  requestAnimationFrame(animate);
  if (!started) return;
  try {
    animateFrame();
  } catch (err) {
    composerBroken = true;
    if (!frameErrorShown) {
      frameErrorShown = true;
      showError('Fallo en el bucle de render: ' + String((err as Error)?.message ?? err) + ' — el juego sigue con render directo; recarga si esto persiste.');
    }
    try { renderer.render(scene, camera); } catch { /* last resort: keep RAF alive */ }
  }
}

// ---- optional GPU frame timing (EXT_disjoint_timer_query_webgl2) ----
// Only runs while the profiler is open; every step is guarded so a
// missing/buggy extension can never break rendering.
const gl2 = glCtx as WebGL2RenderingContext;
let gpuQuery: WebGLQuery | null = null;
let gpuMs = -1;
function gpuTimerBegin(): boolean {
  if (!perfOn || !gpuTimerExt || gpuQuery) return false;
  try {
    gpuQuery = gl2.createQuery();
    if (!gpuQuery) return false;
    gl2.beginQuery(gpuTimerExt.TIME_ELAPSED_EXT, gpuQuery);
    return true;
  } catch {
    gpuQuery = null;
    return false;
  }
}
function gpuTimerEnd(active: boolean): void {
  if (!active || !gpuTimerExt || !gpuQuery) return;
  try { gl2.endQuery(gpuTimerExt.TIME_ELAPSED_EXT); } catch { /* ignore */ }
}
function gpuTimerPoll(): void {
  if (!gpuTimerExt || !gpuQuery) return;
  try {
    const available = gl2.getQueryParameter(gpuQuery, gl2.QUERY_RESULT_AVAILABLE) as boolean;
    if (available) {
      const disjoint = gl2.getParameter(gpuTimerExt.GPU_DISJOINT_EXT) as boolean;
      if (!disjoint) gpuMs = (gl2.getQueryParameter(gpuQuery, gl2.QUERY_RESULT) as number) / 1e6;
      gl2.deleteQuery(gpuQuery);
      gpuQuery = null;
    }
  } catch {
    gpuQuery = null;
  }
}

function animateFrame(): void {
  const dt = Math.min(clock.getDelta(), 0.05);
  const t = clock.elapsedTime;
  curT = t;
  renderer.info.reset();
  gpuTimerPoll();
  // dynamic resolution adaptation (0.5 s steps, after the grace timer)
  if (dt > 0) frameMsEma += (dt * 1000 - frameMsEma) * 0.05;
  dynTimer -= dt;
  if (config.dynamicResolution && dynTimer <= 0) {
    dynTimer = 0.5;
    if (frameMsEma > 19 && dynScale > 0.55) {
      dynScale = Math.max(0.55, dynScale * 0.88);
      applyPixelRatio();
    } else if (frameMsEma < 12.5 && dynScale < 1) {
      dynScale = Math.min(1, dynScale * 1.06);
      applyPixelRatio();
    }
  }

  player.update(dt);
  weapons.update(dt, t);
  combat.update(dt);
  engine?.update(dt);
  {
    const objEl = document.getElementById('objective');
    if (objEl) {
      const txt = engine && engine.active ? engine.objectiveText() : '';
      objEl.style.display = txt ? 'block' : 'none';
      if (txt) objEl.textContent = txt;
    }
  }
  audio.setListener(player.feet.x, player.feet.z, player.yaw);
  audio.setTension(combat.nearestHostileAwareness());
  {
    const hp = document.getElementById('hpbar');
    const fill = document.getElementById('hpFill');
    if (hp && fill) {
      const v = combat.health.value;
      hp.style.display = v < 99.5 ? 'block' : 'none';
      fill.style.width = v.toFixed(0) + '%';
      fill.style.background = v > 45 ? '#7fa845' : v > 20 ? '#d8b13a' : '#c23b2a';
    }
  }
  {
    // radio barks -> subtitles (Phase G): first-contact bark per engage
    const aw = combat.nearestHostileAwareness();
    if (aw > 0.92 && !barkShownAt || (aw > 0.92 && t - barkShownAt > 14)) {
      barkShownAt = t;
      showSubtitle('⚠ ¡Contacto! — hostiles alertados', 2.6);
    }
    const sub = document.getElementById('subtitle');
    if (sub && t > subtitleUntil) sub.style.display = 'none';
    const wg = weapons.currentGroup();
    if (wg !== lastBodyGun) { lastBodyGun = wg; playerBody.setWeapon(wg); }
    playerBody.update(dt, player, thirdPerson);
  }
  const p = player.feet;

  // sun + shadow frustum follow the player (snapped to reduce shimmer)
  const dir = sunDirection(sunDirVec);
  const snap = 6;
  const tx = Math.round(p.x / snap) * snap;
  const tz = Math.round(p.z / snap) * snap;
  sunDirTmp.copy(dir).multiplyScalar(320);
  sun.position.set(tx + sunDirTmp.x, sunDirTmp.y + 40, tz + sunDirTmp.z);
  sun.target.position.set(tx, 0, tz);
  sky.position.set(p.x, 0, p.z);
  if (tx !== lastSunSnapX || tz !== lastSunSnapZ) {
    lastSunSnapX = tx;
    lastSunSnapZ = tz;
    requestShadowUpdate();
  }

  // chunk visibility/LOD pass (throttled; also on teleports via move eps)
  chunkTimer -= dt;
  const chunkMoved = Math.hypot(p.x - lastChunkX, p.z - lastChunkZ) > 8;
  if (chunkMoved || chunkTimer <= 0) {
    chunkTimer = 0.25;
    lastChunkX = p.x;
    lastChunkZ = p.z;
    const qq = QUALITIES[config.quality];
    vegetation.updateChunks(p.x, p.z, qq, qq.shadowSize > 0);
    if (vegetation.shadowDirty) {
      vegetation.shadowDirty = false;
      requestShadowUpdate();
    }
  }

  terrain.tickWater(t);
  vegetation.tickWind(t, windMult);
  atmosphere.update(dt, t, p);
  audio.update(dt, p.x, p.z, terrain, windMult, WEATHERS[config.weather].rain);
  hud.update(dt, p.x, p.z, player.yaw, player.yawDeg(), performance.now() / 1000);
  if (ammoEl) {
    const txt = weapons.hudText();
    if (txt !== lastAmmoTxt) {
      lastAmmoTxt = txt;
      ammoEl.textContent = txt;
    }
  }

  const q = QUALITIES[config.quality];
  const gpuTimed = gpuTimerBegin();
  if (thirdPerson) {
    // pull the camera back along the view direction (rotation untouched)
    const cp = Math.cos(player.pitch);
    const fx = -Math.sin(player.yaw) * cp;
    const fy = Math.sin(player.pitch);
    const fz = -Math.cos(player.yaw) * cp;
    camera.position.x -= fx * 4.2;
    camera.position.y -= fy * 4.2;
    camera.position.z -= fz * 4.2;
    const minY = terrain.height(camera.position.x, camera.position.z) + 0.45;
    if (camera.position.y < minY) camera.position.y = minY;
  }
  if (q.bloom && composer && !composerBroken) {
    try {
      composer.render();
      // one-time probe: an incomplete framebuffer renders black without
      // throwing; detect it once and fall back to direct rendering.
      if (!composerProbed) {
        composerProbed = true;
        const buf = composer.readBuffer;
        const px = new Uint8Array(4);
        renderer.readRenderTargetPixels(buf, Math.floor(buf.width / 2), Math.floor(buf.height / 2), 1, 1, px);
        if (px[0] + px[1] + px[2] === 0) {
          composerBroken = true;
          console.warn('[BVForest] composer framebuffer negro detectado: se desactiva el bloom en esta sesión');
          renderer.render(scene, camera);
        }
      }
    } catch (err) {
      composerBroken = true;
      console.warn('[BVForest] composer fallo, fallback a render directo', err);
      renderer.render(scene, camera);
    }
  } else {
    renderer.render(scene, camera);
  }
  gpuTimerEnd(gpuTimed);

  if (perfOn && perfEl) {
    perfTimer -= dt;
    if (perfTimer <= 0) {
      perfTimer = 0.25;
      const info = renderer.info.render;
      const qNow = QUALITIES[config.quality];
      const fps = frameMsEma > 0 ? Math.round(1000 / frameMsEma) : 0;
      const mem = renderer.info.memory;
      const programCount = (renderer.info as unknown as { programs?: unknown[] }).programs?.length ?? -1;
      perfEl.textContent =
        `PERF (P)  ${fps} FPS · ${frameMsEma.toFixed(1)} ms CPU${gpuMs >= 0 ? ` · ${gpuMs.toFixed(1)} ms GPU` : ' · GPU n/a'}\n` +
        `Draw calls: ${info.calls}   Tris: ${Math.round(info.triangles / 1000)}k\n` +
        `Instancias visibles (chunks): ${vegetation.visibleInstances.toLocaleString()}\n` +
        `Res. dinámica: ${(dynScale * 100).toFixed(0)}% (${config.dynamicResolution ? 'on' : 'off'})\n` +
        `Canvas: ${renderer.domElement.width}×${renderer.domElement.height} · DPR ${devicePixelRatio || 1}\n` +
        `Geometrías: ${mem.geometries} · Texturas: ${mem.textures}${programCount >= 0 ? ` · Programas: ${programCount}` : ''}\n` +
        `GPU: ${GPU_RENDERER}\n` +
        (SOFTWARE_RENDERER ? '⚠ RENDER POR SOFTWARE — activa la aceleración por hardware\n' : '') +
        `Calidad: ${qNow.label} · Sombras: ${renderer.shadowMap.autoUpdate ? 'auto' : 'bajo demanda'} · Bloom: ${qNow.bloom && !composerBroken ? 'on' : 'off'}`;
    }
  }
}

void init().then(() => animate()).catch((err) => {
  console.error('[BVForest] init failed', err);
  if (loadingEl) loadingEl.textContent = 'Error al generar el bosque: ' + String(err);
});
