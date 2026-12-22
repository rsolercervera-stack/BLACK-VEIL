// Central tunables for the forest map. Everything the level designer
// would window-shop lives here: seed, world size, tree density,
// quality presets and weather/time-of-day presets.

export const WORLD = {
  playableRadius: 500, // metres from centre that are walkable
  terrainSize: 1700, // full heightfield edge (incl. decorative rim)
  terrainSegments: 480,
  lake: { x: -270, z: 235, radius: 78 },
  waterLevel: -0.7,
} as const;

/** Zone layout (x, z). North is -Z. */
export const ZONES = {
  northCamp: { x: -30, z: -385, padRadius: 58 },
  centerCabin: { x: 0, z: 0, padRadius: 46 },
  southLogging: { x: 35, z: 395, padRadius: 62 },
  bridge: { x: 0, z: 302 },
  bunker: { x: 215, z: -150 },
  heliWreck: { x: -195, z: 95 },
  barnRuins: { x: 150, z: 110 },
} as const;

export const SPAWNS = {
  south: { x: 8, z: 458, yawDeg: 180 },
  center: { x: -14, z: 18, yawDeg: 8 },
  north: { x: -30, z: -448, yawDeg: 0 },
} as const;

export type QualityName = 'low' | 'medium' | 'high' | 'ultra';

export interface QualityPreset {
  label: string;
  pixelRatioCap: number;
  treeDensity: number; // multiplier over the base scatter
  grassDensity: number;
  shadowSize: number; // 0 = shadows off
  bloom: boolean;
  particles: number; // ambient motes multiplier
  // chunked-vegetation draw distances (metres from the camera)
  treeDistance: number;
  grassDistance: number;
  lodDistance: number; // beyond this, trees swap to the cheap LOD geometry
  shadowDistance: number; // only nearer chunks cast shadows
  farPlane: number; // camera.far (fog hides the cut at these distances)
  anisotropy: number; // terrain detail texture anisotropy
}

export const QUALITIES: Record<QualityName, QualityPreset> = {
  low: { label: 'Bajo', pixelRatioCap: 1, treeDensity: 0.4, grassDensity: 0.35, shadowSize: 0, bloom: false, particles: 0.4, treeDistance: 240, grassDistance: 90, lodDistance: 100, shadowDistance: 120, farPlane: 950, anisotropy: 1 },
  medium: { label: 'Medio', pixelRatioCap: 1, treeDensity: 0.85, grassDensity: 0.8, shadowSize: 1024, bloom: false, particles: 0.7, treeDistance: 300, grassDistance: 115, lodDistance: 135, shadowDistance: 145, farPlane: 1250, anisotropy: 4 },
  high: { label: 'Alto', pixelRatioCap: 1.35, treeDensity: 1.1, grassDensity: 1.5, shadowSize: 2048, bloom: true, particles: 1.0, treeDistance: 400, grassDistance: 125, lodDistance: 150, shadowDistance: 150, farPlane: 1700, anisotropy: 8 },
  ultra: { label: 'Ultra', pixelRatioCap: 1.75, treeDensity: 1.55, grassDensity: 2.2, shadowSize: 2048, bloom: true, particles: 1.6, treeDistance: 540, grassDistance: 165, lodDistance: 195, shadowDistance: 180, farPlane: 2300, anisotropy: 16 },
};

export type WeatherName = 'dawn' | 'dusk' | 'overcast' | 'rain' | 'night';

export interface WeatherPreset {
  label: string;
  sunColor: number;
  sunIntensity: number;
  sunElevationDeg: number;
  sunAzimuthDeg: number;
  hemiIntensity: number;
  skyColor: number;
  fogColor: number;
  fogDensity: number;
  exposure: number;
  windAmp: number;
  rain: boolean;
  wetGround: number; // 0..1, darkens terrain + lowers roughness
}

export const WEATHERS: Record<WeatherName, WeatherPreset> = {
  dawn: {
    label: 'Amanecer', sunColor: 0xffc98a, sunIntensity: 3.1,
    sunElevationDeg: 17, sunAzimuthDeg: 105, hemiIntensity: 0.55,
    skyColor: 0x9db8c8, fogColor: 0xc6c9ae, fogDensity: 0.0016,
    exposure: 1.05, windAmp: 1.0, rain: false, wetGround: 0.15,
  },
  dusk: {
    label: 'Atardecer', sunColor: 0xff9a55, sunIntensity: 2.6,
    sunElevationDeg: 9, sunAzimuthDeg: 262, hemiIntensity: 0.38,
    skyColor: 0x7e7f9e, fogColor: 0xa8908a, fogDensity: 0.0021,
    exposure: 1.0, windAmp: 1.2, rain: false, wetGround: 0.1,
  },
  overcast: {
    label: 'Nublado', sunColor: 0xbcc8ce, sunIntensity: 1.5,
    sunElevationDeg: 42, sunAzimuthDeg: 180, hemiIntensity: 0.95,
    skyColor: 0x8fa3ab, fogColor: 0xa7b5ac, fogDensity: 0.0027,
    exposure: 0.98, windAmp: 1.35, rain: false, wetGround: 0.45,
  },
  rain: {
    label: 'Lluvia', sunColor: 0x9fb2bd, sunIntensity: 1.1,
    sunElevationDeg: 38, sunAzimuthDeg: 195, hemiIntensity: 0.8,
    skyColor: 0x75868e, fogColor: 0x8b9a92, fogDensity: 0.0042,
    exposure: 0.94, windAmp: 1.7, rain: true, wetGround: 1.0,
  },
  night: {
    label: 'Noche', sunColor: 0x8fb0d8, sunIntensity: 0.55,
    sunElevationDeg: 38, sunAzimuthDeg: 210, hemiIntensity: 0.22,
    skyColor: 0x0d1622, fogColor: 0x14202c, fogDensity: 0.0034,
    exposure: 0.92, windAmp: 0.7, rain: false, wetGround: 0.2,
  },
};

export interface GameConfig {
  seed: number;
  quality: QualityName;
  weather: WeatherName;
  treeDensity: number; // user multiplier on top of the preset
  fogDensity: number; // user multiplier on top of the preset
  windAmp: number; // user multiplier
  masterVolume: number;
  dynamicResolution: boolean; // adapt render scale to hold frame time
}

export const DEFAULT_CONFIG: GameConfig = {
  seed: 20261220,
  quality: 'high',
  weather: 'dawn',
  treeDensity: 1,
  fogDensity: 1,
  windAmp: 1,
  masterVolume: 0.7,
  dynamicResolution: true,
};
