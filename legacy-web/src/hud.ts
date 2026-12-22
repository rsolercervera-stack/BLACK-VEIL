// DOM HUD: compass strip, canvas minimap (pre-rendered relief base +
// live markers/player arrow), FPS/position readouts and centre
// messages (map bounds, zone names).

import * as THREE from 'three';
import { Terrain } from './terrain';
import { WORLD, ZONES } from './config';

const FLAG_COLORS = ['#d8b13a', '#e8e8e8', '#c23b2a'];

export class Hud {
  private compass: HTMLCanvasElement;
  private minimap: HTMLCanvasElement;
  private fpsEl: HTMLElement;
  private posEl: HTMLElement;
  private zoneEl: HTMLElement;
  private msgEl: HTMLElement;
  private baseMap: HTMLCanvasElement;
  private terrain: Terrain;
  private flags: THREE.Vector3[];
  private bombs: THREE.Vector3[];
  private msgUntil = 0;
  private fpsSmooth = 60;
  private fpsTimer = 0;
  private drawTimer = 0;

  constructor(terrain: Terrain, flags: THREE.Vector3[], bombs: THREE.Vector3[]) {
    this.terrain = terrain;
    this.flags = flags;
    this.bombs = bombs;
    this.compass = document.getElementById('compass') as HTMLCanvasElement;
    this.minimap = document.getElementById('minimap') as HTMLCanvasElement;
    this.fpsEl = document.getElementById('fps')!;
    this.posEl = document.getElementById('pos')!;
    this.zoneEl = document.getElementById('zone')!;
    this.msgEl = document.getElementById('msg')!;
    this.baseMap = this.renderBaseMap();
  }

  private renderBaseMap(): HTMLCanvasElement {
    const S = 256;
    const canvas = document.createElement('canvas');
    canvas.width = S;
    canvas.height = S;
    const ctx = canvas.getContext('2d')!;
    const img = ctx.createImageData(S, S);
    for (let j = 0; j < S; j++) {
      for (let i = 0; i < S; i++) {
        const x = (i / (S - 1)) * 1000 - 500;
        const z = (j / (S - 1)) * 1000 - 500;
        const h = this.terrain.height(x, z);
        let r: number, g: number, b: number;
        if (h < WORLD.waterLevel) {
          r = 44; g = 74; b = 86;
        } else {
          const t = Math.min(1, Math.max(0, (h + 12) / 55));
          r = 62 + t * 95;
          g = 78 + t * 72;
          b = 44 + t * 52;
          const moist = this.terrain.moisture(x, z);
          const dk = 1 - moist * 0.25;
          r *= dk; g *= dk; b *= dk;
        }
        if (this.terrain.pathDistance(x, z) < 3.2) { r = 158; g = 132; b = 96; }
        const o = (j * S + i) * 4;
        img.data[o] = r;
        img.data[o + 1] = g;
        img.data[o + 2] = b;
        img.data[o + 3] = 255;
      }
    }
    ctx.putImageData(img, 0, 0);
    return canvas;
  }

  message(text: string, seconds = 3): void {
    this.msgEl.textContent = text;
    this.msgEl.style.opacity = '1';
    this.msgUntil = performance.now() / 1000 + seconds;
  }

  private w2m(x: number): number {
    return ((x + 500) / 1000) * this.minimap.width;
  }

  update(dt: number, px: number, pz: number, yaw: number, headingDeg: number, nowSec: number): void {
    // FPS (smoothed, refreshed at 4 Hz)
    if (dt > 0) this.fpsSmooth += (1 / dt - this.fpsSmooth) * 0.06;
    this.fpsTimer -= dt;
    if (this.fpsTimer <= 0) {
      this.fpsTimer = 0.25;
      this.fpsEl.textContent = `${Math.round(this.fpsSmooth)} FPS`;
      this.posEl.textContent = `X ${px.toFixed(0)} · Z ${pz.toFixed(0)}`;
    }

    // zone label
    let zone = 'Bosque abierto';
    const named: Array<[string, number, number, number]> = [
      ['Campamento militar abandonado', ZONES.northCamp.x, ZONES.northCamp.z, 85],
      ['Claro — cabaña de caza', ZONES.centerCabin.x, ZONES.centerCabin.z, 70],
      ['Zona de tala — aserradero', ZONES.southLogging.x, ZONES.southLogging.z, 90],
      ['Puente sobre el arroyo', ZONES.bridge.x, ZONES.bridge.z, 26],
      ['Búnker', ZONES.bunker.x, ZONES.bunker.z, 32],
      ['Helicóptero estrellado', ZONES.heliWreck.x, ZONES.heliWreck.z, 32],
      ['Ruinas del granero', ZONES.barnRuins.x, ZONES.barnRuins.z, 36],
    ];
    for (const [name, zx, zz, rr] of named) {
      if (Math.hypot(px - zx, pz - zz) < rr) { zone = name; break; }
    }
    if (this.zoneEl.textContent !== zone) this.zoneEl.textContent = zone;

    // message fade
    if (this.msgUntil > 0 && nowSec > this.msgUntil) {
      this.msgEl.style.opacity = '0';
      this.msgUntil = 0;
    }

    // 2D canvas redraws at 20 Hz instead of every frame (CPU saving;
    // compass/minimap motion is unaffected at gameplay speeds)
    this.drawTimer -= dt;
    if (this.drawTimer <= 0) {
      this.drawTimer = 1 / 20;
      this.drawCompass(headingDeg);
      this.drawMinimap(px, pz, yaw);
    }
  }

  private drawCompass(headingDeg: number): void {
    const ctx = this.compass.getContext('2d')!;
    const W = this.compass.width;
    const H = this.compass.height;
    ctx.clearRect(0, 0, W, H);
    ctx.fillStyle = 'rgba(12,16,12,0.55)';
    ctx.fillRect(0, 0, W, H);
    const pxPerDeg = W / 110;
    ctx.font = '11px ui-monospace, monospace';
    ctx.textAlign = 'center';
    for (let d = -60; d <= 60; d += 5) {
      const deg = ((Math.round(headingDeg / 5) * 5 + d) % 360 + 360) % 360;
      const diff = ((deg - headingDeg + 540) % 360) - 180;
      const x = W / 2 + diff * pxPerDeg;
      if (x < -20 || x > W + 20) continue;
      const cardinal: Record<number, string> = { 0: 'N', 90: 'E', 180: 'S', 270: 'O' };
      const label = cardinal[deg];
      ctx.fillStyle = label ? '#cfe3b8' : 'rgba(220,228,210,0.55)';
      ctx.fillRect(x - 0.5, H - 9, 1, label ? 8 : 5);
      if (label) ctx.fillText(label, x, 13);
      else if (deg % 45 === 0) ctx.fillText(String(deg), x, 13);
    }
    // heading caret
    ctx.fillStyle = '#ffb469';
    ctx.beginPath();
    ctx.moveTo(W / 2 - 5, H - 2);
    ctx.lineTo(W / 2 + 5, H - 2);
    ctx.lineTo(W / 2, H - 9);
    ctx.closePath();
    ctx.fill();
  }

  private drawMinimap(px: number, pz: number, yaw: number): void {
    const ctx = this.minimap.getContext('2d')!;
    const S = this.minimap.width;
    ctx.drawImage(this.baseMap, 0, 0, S, S);
    // bomb sites: red X
    ctx.strokeStyle = '#e0483a';
    ctx.lineWidth = 2;
    for (const bpos of this.bombs) {
      const x = this.w2m(bpos.x);
      const y = this.w2m(bpos.z);
      ctx.beginPath();
      ctx.moveTo(x - 4, y - 4);
      ctx.lineTo(x + 4, y + 4);
      ctx.moveTo(x + 4, y - 4);
      ctx.lineTo(x - 4, y + 4);
      ctx.stroke();
    }
    // objective flags
    this.flags.forEach((f, i) => {
      ctx.fillStyle = FLAG_COLORS[i % FLAG_COLORS.length];
      ctx.fillRect(this.w2m(f.x) - 3, this.w2m(f.z) - 3, 6, 6);
    });
    // player arrow (map north-up; canvas +y is world +Z/south)
    const x = this.w2m(px);
    const y = this.w2m(pz);
    const fx = -Math.sin(yaw);
    const fz = -Math.cos(yaw);
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(Math.atan2(fz, fx));
    ctx.fillStyle = '#ffd98a';
    ctx.strokeStyle = 'rgba(0,0,0,0.6)';
    ctx.beginPath();
    ctx.moveTo(8, 0);
    ctx.lineTo(-5, -4.5);
    ctx.lineTo(-5, 4.5);
    ctx.closePath();
    ctx.fill();
    ctx.stroke();
    ctx.restore();
    ctx.strokeStyle = 'rgba(230,238,220,0.35)';
    ctx.lineWidth = 1;
    ctx.strokeRect(0.5, 0.5, S - 1, S - 1);
  }
}
