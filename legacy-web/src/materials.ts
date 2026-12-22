// Procedural canvas textures + shared shader helpers.
// Every surface in the map is generated here (no external assets):
// bark, birch, planks, rusted metal, ground detail, fern alpha cards.

import * as THREE from 'three';
import { mulberry32 } from './noise';

function makeTexture(
  size: number,
  draw: (ctx: CanvasRenderingContext2D, rand: () => number) => void,
  seed = 7,
  srgb = true,
): THREE.CanvasTexture {
  const canvas = document.createElement('canvas');
  canvas.width = size;
  canvas.height = size;
  const ctx = canvas.getContext('2d')!;
  draw(ctx, mulberry32(seed));
  const tex = new THREE.CanvasTexture(canvas);
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.RepeatWrapping;
  if (srgb) tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = 4;
  tex.generateMipmaps = true;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  return tex;
}

/** Near-white speckle detail multiplied over terrain vertex colours. */
export function groundDetailTexture(): THREE.CanvasTexture {
  return makeTexture(256, (ctx, rand) => {
    ctx.fillStyle = '#e8e8e8';
    ctx.fillRect(0, 0, 256, 256);
    for (let i = 0; i < 9000; i++) {
      const v = 185 + Math.floor(rand() * 70);
      ctx.fillStyle = `rgb(${v},${v},${v})`;
      ctx.fillRect(rand() * 256, rand() * 256, 1 + rand() * 2, 1 + rand() * 2);
    }
    for (let i = 0; i < 260; i++) {
      // twigs / needle flecks
      ctx.strokeStyle = rand() > 0.5 ? 'rgba(150,140,125,0.8)' : 'rgba(120,128,110,0.8)';
      ctx.beginPath();
      const x = rand() * 256;
      const y = rand() * 256;
      ctx.moveTo(x, y);
      ctx.lineTo(x + (rand() - 0.5) * 9, y + (rand() - 0.5) * 9);
      ctx.stroke();
    }
  }, 11);
}

/** Vertical bark with deep fissures. `base` is the dry bark colour. */
export function barkTexture(base = '#6b4630', dark = '#3d281a', seed = 21): THREE.CanvasTexture {
  return makeTexture(256, (ctx, rand) => {
    ctx.fillStyle = base;
    ctx.fillRect(0, 0, 256, 256);
    for (let i = 0; i < 130; i++) {
      const x = rand() * 256;
      const w = 2 + rand() * 9;
      ctx.fillStyle = rand() > 0.45 ? dark : base;
      ctx.globalAlpha = 0.35 + rand() * 0.5;
      ctx.beginPath();
      ctx.moveTo(x, -10);
      ctx.bezierCurveTo(x + (rand() - 0.5) * 14, 80, x + (rand() - 0.5) * 14, 170, x + (rand() - 0.5) * 10, 266);
      ctx.lineTo(x + w, 266);
      ctx.bezierCurveTo(x + w + (rand() - 0.5) * 10, 170, x + w + (rand() - 0.5) * 12, 80, x + w, -10);
      ctx.closePath();
      ctx.fill();
    }
    ctx.globalAlpha = 1;
    // moss creeping on the damp side
    for (let i = 0; i < 260; i++) {
      ctx.fillStyle = rand() > 0.5 ? 'rgba(74,96,52,0.5)' : 'rgba(56,76,40,0.5)';
      ctx.beginPath();
      ctx.arc(rand() * 256, 150 + rand() * 106, 2 + rand() * 7, 0, Math.PI * 2);
      ctx.fill();
    }
  }, seed);
}

export function birchTexture(): THREE.CanvasTexture {
  return makeTexture(256, (ctx, rand) => {
    ctx.fillStyle = '#ddd8cc';
    ctx.fillRect(0, 0, 256, 256);
    for (let i = 0; i < 500; i++) {
      ctx.fillStyle = rand() > 0.6 ? 'rgba(190,182,166,0.5)' : 'rgba(235,230,220,0.6)';
      ctx.fillRect(rand() * 256, rand() * 256, 3 + rand() * 18, 2 + rand() * 5);
    }
    for (let i = 0; i < 90; i++) {
      ctx.fillStyle = 'rgba(28,26,24,0.85)';
      ctx.fillRect(rand() * 256, rand() * 256, 4 + rand() * 14, 1.5 + rand() * 2.5);
    }
    for (let i = 0; i < 40; i++) {
      ctx.fillStyle = 'rgba(20,18,16,0.9)';
      ctx.fillRect(rand() * 256, rand() * 256, 8 + rand() * 22, 3 + rand() * 4);
    }
  }, 33);
}

export function woodPlanksTexture(seed = 41, grey = false): THREE.CanvasTexture {
  return makeTexture(256, (ctx, rand) => {
    const tones = grey
      ? ['#7d7468', '#877d6f', '#6f665b', '#8f8474']
      : ['#7a5c3e', '#84664a', '#6d5136', '#7d5f40'];
    const plankH = 256 / 6;
    for (let p = 0; p < 6; p++) {
      ctx.fillStyle = tones[p % tones.length];
      ctx.fillRect(0, p * plankH, 256, plankH);
      // grain
      for (let i = 0; i < 46; i++) {
        ctx.strokeStyle = rand() > 0.5 ? 'rgba(40,26,14,0.28)' : 'rgba(230,205,170,0.18)';
        ctx.beginPath();
        const y = p * plankH + rand() * plankH;
        ctx.moveTo(0, y);
        ctx.bezierCurveTo(80, y + (rand() - 0.5) * 5, 170, y + (rand() - 0.5) * 5, 256, y);
        ctx.stroke();
      }
      ctx.fillStyle = 'rgba(20,12,6,0.75)';
      ctx.fillRect(0, p * plankH, 256, 2);
      // nail heads
      ctx.fillStyle = 'rgba(30,28,26,0.9)';
      ctx.beginPath();
      ctx.arc(10, p * plankH + plankH / 2, 2, 0, Math.PI * 2);
      ctx.arc(246, p * plankH + plankH / 2, 2, 0, Math.PI * 2);
      ctx.fill();
    }
  }, seed);
}

/** Olive military paint over rust, chipped edges. */
export function rustedMetalTexture(seed = 55): THREE.CanvasTexture {
  return makeTexture(256, (ctx, rand) => {
    ctx.fillStyle = '#565b40';
    ctx.fillRect(0, 0, 256, 256);
    for (let i = 0; i < 320; i++) {
      const rust = rand() > 0.55;
      ctx.fillStyle = rust
        ? `rgba(${120 + rand() * 40},${62 + rand() * 22},${30 + rand() * 14},${0.25 + rand() * 0.5})`
        : `rgba(${70 + rand() * 30},${74 + rand() * 26},${52 + rand() * 18},${0.3 + rand() * 0.4})`;
      ctx.beginPath();
      ctx.ellipse(rand() * 256, rand() * 256, 3 + rand() * 26, 2 + rand() * 14, rand() * 3, 0, Math.PI * 2);
      ctx.fill();
    }
    for (let i = 0; i < 46; i++) {
      // streaks running down
      ctx.fillStyle = 'rgba(96,58,32,0.35)';
      const x = rand() * 256;
      ctx.fillRect(x, rand() * 120, 2 + rand() * 3, 40 + rand() * 120);
    }
    ctx.fillStyle = 'rgba(200,205,190,0.5)';
    for (let i = 0; i < 60; i++) ctx.fillRect(rand() * 256, rand() * 256, 2, 2);
  }, seed);
}

export function concreteTexture(seed = 67): THREE.CanvasTexture {
  return makeTexture(256, (ctx, rand) => {
    ctx.fillStyle = '#8d8b84';
    ctx.fillRect(0, 0, 256, 256);
    for (let i = 0; i < 2600; i++) {
      const v = 115 + Math.floor(rand() * 55);
      ctx.fillStyle = `rgba(${v},${v},${v - 6},0.5)`;
      ctx.fillRect(rand() * 256, rand() * 256, 2 + rand() * 4, 2 + rand() * 4);
    }
    for (let i = 0; i < 14; i++) {
      // cracks
      ctx.strokeStyle = 'rgba(52,50,46,0.65)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      let x = rand() * 256;
      let y = rand() * 256;
      ctx.moveTo(x, y);
      for (let s = 0; s < 6; s++) {
        x += (rand() - 0.5) * 44;
        y += (rand() - 0.5) * 44;
        ctx.lineTo(x, y);
      }
      ctx.stroke();
    }
    for (let i = 0; i < 90; i++) {
      // damp / moss stains low down
      ctx.fillStyle = `rgba(70,84,58,${0.12 + rand() * 0.3})`;
      ctx.beginPath();
      ctx.arc(rand() * 256, 190 + rand() * 66, 4 + rand() * 18, 0, Math.PI * 2);
      ctx.fill();
    }
  }, seed);
}

/** Fern fronds on transparency, for alpha-tested instanced cards. */
export function fernTexture(): THREE.CanvasTexture {
  const canvas = document.createElement('canvas');
  canvas.width = 256;
  canvas.height = 256;
  const ctx = canvas.getContext('2d')!;
  const rand = mulberry32(99);
  ctx.clearRect(0, 0, 256, 256);
  const fronds = 9;
  for (let f = 0; f < fronds; f++) {
    const angle = (f / fronds) * Math.PI * 2 + rand() * 0.4;
    const len = 70 + rand() * 55;
    const bx = 128 + Math.cos(angle) * 8;
    const by = 252;
    const tipX = bx + Math.cos(angle) * len * 0.6;
    const tipY = by - len;
    const curve = Math.sin(angle) * 18;
    ctx.strokeStyle = 'rgba(46,78,36,1)';
    ctx.lineWidth = 3;
    ctx.beginPath();
    ctx.moveTo(bx, by);
    ctx.quadraticCurveTo(bx + curve * 0.4, by - len * 0.6, tipX, tipY);
    ctx.stroke();
    // leaflets
    for (let t = 0.12; t < 1; t += 0.09) {
      const px = (1 - t) * (1 - t) * bx + 2 * (1 - t) * t * (bx + curve * 0.4) + t * t * tipX;
      const py = (1 - t) * (1 - t) * by + 2 * (1 - t) * t * (by - len * 0.6) + t * t * tipY;
      const llen = 26 * (1 - t) + 6;
      ctx.strokeStyle = `rgba(${52 + rand() * 30},${96 + rand() * 40},${42 + rand() * 22},0.95)`;
      ctx.lineWidth = 2.4;
      for (const side of [-1, 1]) {
        ctx.beginPath();
        ctx.moveTo(px, py);
        ctx.lineTo(px + side * llen * (0.7 + rand() * 0.3), py - llen * 0.45);
        ctx.stroke();
      }
    }
  }
  const tex = new THREE.CanvasTexture(canvas);
  tex.colorSpace = THREE.SRGBColorSpace;
  return tex;
}

/** Water roughness variation (linear, no sRGB). */
/** Pine/spruce needle cluster card (alpha): twigs with radiating needles. */
export function pineNeedlesTexture(): THREE.CanvasTexture {
  return makeTexture(256, (ctx, rand) => {
    ctx.clearRect(0, 0, 256, 256);
    for (let b = 0; b < 7; b++) {
      const x0 = 30 + rand() * 196;
      const y0 = 40 + rand() * 176;
      const ang = rand() * Math.PI * 2;
      const ex = x0 + Math.cos(ang) * 72;
      const ey = y0 + Math.sin(ang) * 48;
      ctx.strokeStyle = 'rgba(58,42,26,0.9)';
      ctx.lineWidth = 2.2;
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(ex, ey);
      ctx.stroke();
      for (let i = 0; i < 70; i++) {
        const t = rand();
        const x = x0 + (ex - x0) * t + (rand() - 0.5) * 12;
        const y = y0 + (ey - y0) * t + (rand() - 0.5) * 12;
        const na = ang + (rand() - 0.5) * 1.9 + (rand() > 0.5 ? 0.7 : -0.7);
        const len = 9 + rand() * 13;
        const g = 90 + Math.floor(rand() * 90);
        ctx.strokeStyle = `rgba(${38 + (rand() * 30) | 0},${g},${28 + (rand() * 30) | 0},0.95)`;
        ctx.lineWidth = 1.6;
        ctx.beginPath();
        ctx.moveTo(x, y);
        ctx.lineTo(x + Math.cos(na) * len, y + Math.sin(na) * len);
        ctx.stroke();
      }
    }
  }, 31);
}

/** Broadleaf cluster card (alpha): overlapping veined leaves on twigs. */
export function leafTexture(): THREE.CanvasTexture {
  return makeTexture(256, (ctx, rand) => {
    ctx.clearRect(0, 0, 256, 256);
    for (let c = 0; c < 46; c++) {
      const cx = 20 + rand() * 216;
      const cy = 20 + rand() * 216;
      const n = 3 + Math.floor(rand() * 3);
      for (let i = 0; i < n; i++) {
        const x = cx + (rand() - 0.5) * 38;
        const y = cy + (rand() - 0.5) * 38;
        const w = 9 + rand() * 15;
        const h = w * (0.55 + rand() * 0.25);
        const rot = rand() * Math.PI * 2;
        const g = 95 + Math.floor(rand() * 85);
        ctx.fillStyle = `rgba(${38 + (rand() * 34) | 0},${g},${26 + (rand() * 26) | 0},0.96)`;
        ctx.beginPath();
        ctx.ellipse(x, y, w, h, rot, 0, Math.PI * 2);
        ctx.fill();
        ctx.strokeStyle = 'rgba(30,44,20,0.55)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(x - Math.cos(rot) * w * 0.8, y - Math.sin(rot) * w * 0.8);
        ctx.lineTo(x + Math.cos(rot) * w * 0.8, y + Math.sin(rot) * w * 0.8);
        ctx.stroke();
      }
    }
  }, 37);
}

/** Soft radial blob (mist sprites). No colour space conversion needed. */
export function softDotTexture(): THREE.CanvasTexture {
  return makeTexture(128, (ctx) => {
    const grad = ctx.createRadialGradient(64, 64, 2, 64, 64, 62);
    grad.addColorStop(0, 'rgba(255,255,255,0.85)');
    grad.addColorStop(0.55, 'rgba(255,255,255,0.38)');
    grad.addColorStop(1, 'rgba(255,255,255,0)');
    ctx.fillStyle = grad;
    ctx.fillRect(0, 0, 128, 128);
  }, 3, false);
}

export function waterNoiseTexture(): THREE.CanvasTexture {
  const tex = makeTexture(256, (ctx, rand) => {
    ctx.fillStyle = '#808080';
    ctx.fillRect(0, 0, 256, 256);
    for (let i = 0; i < 420; i++) {
      const v = 90 + Math.floor(rand() * 90);
      ctx.strokeStyle = `rgba(${v},${v},${v},0.55)`;
      ctx.lineWidth = 1 + rand() * 2;
      ctx.beginPath();
      const x = rand() * 256;
      const y = rand() * 256;
      ctx.moveTo(x, y);
      ctx.lineTo(x + 14 + rand() * 40, y + (rand() - 0.5) * 8);
      ctx.stroke();
    }
  }, 121, false);
  return tex;
}

/** Fill a geometry with a per-vertex colour (optionally by height band). */
export function colorize(
  geo: THREE.BufferGeometry,
  color: THREE.Color,
  topColor?: THREE.Color,
  yMin = 0,
  yMax = 1,
): THREE.BufferGeometry {
  const pos = geo.attributes.position as THREE.BufferAttribute;
  const colors = new Float32Array(pos.count * 3);
  const c = new THREE.Color();
  for (let i = 0; i < pos.count; i++) {
    if (topColor) {
      const t = THREE.MathUtils.clamp((pos.getY(i) - yMin) / Math.max(0.0001, yMax - yMin), 0, 1);
      c.copy(color).lerp(topColor, t);
    } else {
      c.copy(color);
    }
    colors[i * 3] = c.r;
    colors[i * 3 + 1] = c.g;
    colors[i * 3 + 2] = c.b;
  }
  geo.setAttribute('color', new THREE.BufferAttribute(colors, 3));
  return geo;
}

/**
 * Inject subtle wind sway into a MeshStandardMaterial. The canopy /
 * grass vertex displacement grows with local height; the phase comes
 * from the instance world position so gusts travel across the forest.
 */
export function addWind(material: THREE.MeshStandardMaterial, amp: number, heightRef = 9): void {
  material.onBeforeCompile = (shader) => {
    shader.uniforms.uWindTime = { value: 0 };
    shader.uniforms.uWindAmp = { value: amp };
    material.userData.windBase = amp;
    shader.vertexShader = shader.vertexShader
      .replace(
        '#include <common>',
        '#include <common>\nuniform float uWindTime;\nuniform float uWindAmp;',
      )
      .replace(
        '#include <begin_vertex>',
        `#include <begin_vertex>
        {
          float hgt = clamp(transformed.y / ${heightRef.toFixed(2)}, 0.0, 1.0);
          vec2 ip = vec2(0.0);
          #ifdef USE_INSTANCING
            ip = vec2(instanceMatrix[3].x, instanceMatrix[3].z);
          #endif
          float ph = ip.x * 0.045 + ip.y * 0.06;
          float gust = 0.6 + 0.4 * sin(uWindTime * 0.35 + ip.x * 0.01 - ip.y * 0.008);
          float sway = sin(uWindTime * 1.4 + ph) + 0.5 * sin(uWindTime * 2.3 + ph * 1.7);
          transformed.x += sway * uWindAmp * gust * hgt * hgt;
          transformed.z += (sway * 0.6 + 0.3 * sin(uWindTime * 0.9 + ph * 2.0)) * uWindAmp * gust * hgt * hgt;
          
        }`,
      );
    material.userData.shader = shader;
  };
  material.customProgramCacheKey = () => 'bv-wind-' + amp.toFixed(3) + '-' + heightRef.toFixed(2);
}

export function tickWind(material: THREE.Material, t: number, mult = 1): void {
  const mat = material as THREE.MeshStandardMaterial;
  const shader = mat.userData.shader as
    | THREE.WebGLProgramParametersWithUniforms
    | undefined;
  if (shader && shader.uniforms.uWindTime) {
    (shader.uniforms.uWindTime as { value: number }).value = t;
    const base = (mat.userData.windBase as number | undefined) ?? 0.3;
    (shader.uniforms.uWindAmp as { value: number }).value = base * mult;
  }
}
