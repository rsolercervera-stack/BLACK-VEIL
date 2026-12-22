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
const loadingEl = document.getElementById('loading');

const renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.05;
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;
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
  new THREE.SphereGeometry(1500, 24, 12),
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
let bloomPass: UnrealBloomPass | null = null;
function ensureComposer(): EffectComposer {
  if (composer) return composer;
  const rt = new THREE.WebGLRenderTarget(innerWidth, innerHeight, { samples: 4, type: THREE.HalfFloatType });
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
let windMult = 1;
let started = false;

function applyQuality(name: QualityName): void {
  const q = QUALITIES[name];
  config.quality = name;
  renderer.setPixelRatio(Math.min(devicePixelRatio, q.pixelRatioCap));
  renderer.setSize(innerWidth, innerHeight);
  if (q.bloom) ensureComposer();
  if (composer) composer.setSize(innerWidth, innerHeight);
  // shadows
  sun.castShadow = q.shadowSize > 0;
  if (q.shadowSize > 0) {
    sun.shadow.mapSize.set(q.shadowSize, q.shadowSize);
    if (sun.shadow.map) {
      sun.shadow.map.dispose();
      sun.shadow.map = null;
    }
  }
  if (vegetation) vegetation.rebuild(q.treeDensity * config.treeDensity, q.grassDensity);
  if (atmosphere) atmosphere.setMoteMultiplier(q.particles);
}

function applyWeather(name: WeatherName): void {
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
  // rain points visibility follows the flag (2nd points system is rain)
  if (atmosphere) {
    atmosphere.group.children.forEach((child) => {
      if (child instanceof THREE.Points && (child.material as THREE.PointsMaterial).color.getHex() === 0xb9c9d8) {
        child.visible = w.rain;
      }
    });
  }
}

function sunDirection(): THREE.Vector3 {
  const w = WEATHERS[config.weather];
  const el = THREE.MathUtils.degToRad(w.sunElevationDeg);
  const az = THREE.MathUtils.degToRad(w.sunAzimuthDeg);
  return new THREE.Vector3(Math.sin(az) * Math.cos(el), Math.sin(el), -Math.cos(az) * Math.cos(el));
}

async function init(): Promise<void> {
  // let the loading text paint before the heavy synchronous build
  await new Promise((r) => setTimeout(r, 40));

  terrain = new Terrain(config.seed);
  scene.add(terrain.build());

  vegetation = new Vegetation(terrain);
  scene.add(vegetation.group);

  const props = buildForestProps(terrain, config.seed);
  scene.add(props.group);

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

  hud = new Hud(terrain, props.flags, props.bombSites);
  player.onLockChange = (locked) => {
    hudEl.classList.toggle('on', locked);
    overlay.classList.toggle('on', !locked);
    if (locked) audio.init();
  };

  applyQuality(config.quality);
  applyWeather(config.weather);

  // ---- menu wiring ----
  const qualitySel = document.getElementById('qualitySel') as HTMLSelectElement;
  const weatherSel = document.getElementById('weatherSel') as HTMLSelectElement;
  qualitySel.value = config.quality;
  weatherSel.value = config.weather;
  qualitySel.addEventListener('change', () => applyQuality(qualitySel.value as QualityName));
  weatherSel.addEventListener('change', () => applyWeather(weatherSel.value as WeatherName));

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

  const seedInput = document.getElementById('seedInput') as HTMLInputElement;
  seedInput.value = String(config.seed);
  document.getElementById('seedBtn')!.addEventListener('click', () => {
    const s = parseInt(seedInput.value, 10);
    if (!Number.isNaN(s)) location.search = `?seed=${s}`;
  });

  document.getElementById('playBtn')!.addEventListener('click', () => {
    renderer.domElement.requestPointerLock();
  });

  window.addEventListener('keydown', (ev) => {
    if (document.pointerLockElement !== renderer.domElement) return;
    if (ev.code === 'Digit1') { player.teleport(SPAWNS.south.x, SPAWNS.south.z, SPAWNS.south.yawDeg); hud.message('Despliegue sur'); }
    if (ev.code === 'Digit2') { player.teleport(SPAWNS.center.x, SPAWNS.center.z, SPAWNS.center.yawDeg); hud.message('Claro de la cabaña'); }
    if (ev.code === 'Digit3') { player.teleport(SPAWNS.north.x, SPAWNS.north.z, SPAWNS.north.yawDeg); hud.message('Campamento norte'); }
  });

  window.addEventListener('resize', () => {
    camera.aspect = innerWidth / innerHeight;
    camera.updateProjectionMatrix();
    renderer.setSize(innerWidth, innerHeight);
    if (composer) composer.setSize(innerWidth, innerHeight);
  });

  loadingEl?.remove();
  overlay.classList.add('on');
  started = true;
  hud.message('Pulsa ENTRAR AL BOSQUE para jugar', 6);

  // debug/tuning handle for the console
  (window as unknown as { BVFOREST: unknown }).BVFOREST = {
    config, terrain, vegetation, player, audio,
    setWeather: applyWeather, setQuality: applyQuality,
  };
}

const clock = new THREE.Clock();
const sunDirTmp = new THREE.Vector3();

function animate(): void {
  requestAnimationFrame(animate);
  if (!started) return;
  const dt = Math.min(clock.getDelta(), 0.05);
  const t = clock.elapsedTime;

  player.update(dt);
  const p = player.feet;

  // sun + shadow frustum follow the player (snapped to reduce shimmer)
  const dir = sunDirection();
  const snap = 6;
  const tx = Math.round(p.x / snap) * snap;
  const tz = Math.round(p.z / snap) * snap;
  sunDirTmp.copy(dir).multiplyScalar(320);
  sun.position.set(tx + sunDirTmp.x, sunDirTmp.y + 40, tz + sunDirTmp.z);
  sun.target.position.set(tx, 0, tz);
  sky.position.set(p.x, 0, p.z);

  terrain.tickWater(t);
  vegetation.tickWind(t, windMult);
  atmosphere.update(dt, t, p);
  audio.update(dt, p.x, p.z, terrain, windMult, WEATHERS[config.weather].rain);
  hud.update(dt, p.x, p.z, player.yaw, player.yawDeg(), performance.now() / 1000);

  const q = QUALITIES[config.quality];
  if (q.bloom && composer) composer.render();
  else renderer.render(scene, camera);
}

void init().then(() => animate()).catch((err) => {
  console.error('[BVForest] init failed', err);
  if (loadingEl) loadingEl.textContent = 'Error al generar el bosque: ' + String(err);
});
