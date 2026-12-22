// Procedural WebAudio ambience: wind through the canopy (filtered
// noise), birdsong chirps, stream murmur that swells near water, and
// surface footsteps. Starts on the first user gesture (pointer lock).

import { Terrain } from './terrain';
import { WORLD } from './config';
import { SurfaceKind } from './player';
import { mulberry32 } from './noise';

export class ForestAudio {
  private ctx: AudioContext | null = null;
  private master: GainNode | null = null;
  private windGain: GainNode | null = null;
  private streamGain: GainNode | null = null;
  private nextBird = 0;
  private shotBuf: AudioBuffer | null = null;
  private rand: () => number;
  volume = 0.7;

  constructor(seed: number) {
    this.rand = mulberry32(seed + 9000);
  }

  init(): void {
    if (this.ctx) {
      void this.ctx.resume();
      return;
    }
    try {
      const AC = window.AudioContext || (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext;
      this.ctx = new AC();
      this.master = this.ctx.createGain();
      this.master.gain.value = this.volume;
      this.master.connect(this.ctx.destination);

      const noiseBuf = this.makeNoise(4);

      // wind bed: brown-ish noise through a slow-breathing lowpass
      const windSrc = this.ctx.createBufferSource();
      windSrc.buffer = noiseBuf;
      windSrc.loop = true;
      const windFilter = this.ctx.createBiquadFilter();
      windFilter.type = 'lowpass';
      windFilter.frequency.value = 420;
      this.windGain = this.ctx.createGain();
      this.windGain.gain.value = 0.07;
      windSrc.connect(windFilter).connect(this.windGain).connect(this.master);
      windSrc.start();

      // stream bed: brighter bandpassed noise (gain follows distance)
      const streamSrc = this.ctx.createBufferSource();
      streamSrc.buffer = noiseBuf;
      streamSrc.loop = true;
      streamSrc.playbackRate.value = 0.7;
      const streamFilter = this.ctx.createBiquadFilter();
      streamFilter.type = 'bandpass';
      streamFilter.frequency.value = 950;
      streamFilter.Q.value = 0.7;
      this.streamGain = this.ctx.createGain();
      this.streamGain.gain.value = 0;
      streamSrc.connect(streamFilter).connect(this.streamGain).connect(this.master);
      streamSrc.start();

      this.nextBird = this.ctx.currentTime + 2;
    } catch {
      this.ctx = null; // audio is decorative; never block the game
    }
  }

  setVolume(v: number): void {
    this.volume = v;
    if (this.ctx && this.master) {
      this.master.gain.setTargetAtTime(v, this.ctx.currentTime, 0.1);
    }
  }

  private makeNoise(seconds: number): AudioBuffer {
    const ctx = this.ctx!;
    const buf = ctx.createBuffer(1, ctx.sampleRate * seconds, ctx.sampleRate);
    const data = buf.getChannelData(0);
    let last = 0;
    for (let i = 0; i < data.length; i++) {
      const white = this.rand() * 2 - 1;
      last = (last + 0.02 * white) / 1.02; // gentle brown tint
      data[i] = (last * 3.2 + white * 0.35) * 0.6;
    }
    return buf;
  }

  update(dt: number, px: number, pz: number, terrain: Terrain, windMult: number, raining: boolean): void {
    if (!this.ctx || !this.windGain || !this.streamGain) return;
    const t = this.ctx.currentTime;
    const gust = 0.75 + 0.45 * Math.sin(t * 0.23) * Math.sin(t * 0.071 + 1.7);
    const windTarget = (0.05 + 0.075 * windMult) * gust * (raining ? 1.5 : 1);
    this.windGain.gain.setTargetAtTime(windTarget, t, 0.6);

    const ds = terrain.streamDistance(px, pz);
    const dl = terrain.lakeDistance(px, pz);
    const nearWater = Math.max(Math.exp(-((ds / 42) ** 2)), Math.exp(-(((dl - WORLD.lake.radius) / 55) ** 2)));
    this.streamGain.gain.setTargetAtTime(nearWater * 0.16, t, 0.5);

    if (!raining && t > this.nextBird) {
      this.chirp();
      this.nextBird = t + 2.5 + this.rand() * 8;
    }
    void dt;
  }

  private chirp(): void {
    if (!this.ctx || !this.master) return;
    const t0 = this.ctx.currentTime + 0.02;
    const osc = this.ctx.createOscillator();
    osc.type = 'sine';
    const base = 2400 + this.rand() * 1800;
    const notes = 2 + Math.floor(this.rand() * 3);
    const gain = this.ctx.createGain();
    gain.gain.value = 0;
    const pan = this.ctx.createStereoPanner ? this.ctx.createStereoPanner() : null;
    if (pan) {
      pan.pan.value = this.rand() * 1.6 - 0.8;
      gain.connect(pan).connect(this.master);
    } else {
      gain.connect(this.master);
    }
    osc.connect(gain);
    let at = t0;
    for (let i = 0; i < notes; i++) {
      const f = base * (0.85 + this.rand() * 0.45);
      osc.frequency.setValueAtTime(f, at);
      osc.frequency.exponentialRampToValueAtTime(f * (1.12 + this.rand() * 0.2), at + 0.09);
      gain.gain.setValueAtTime(0, at);
      gain.gain.linearRampToValueAtTime(0.045 + this.rand() * 0.03, at + 0.03);
      gain.gain.exponentialRampToValueAtTime(0.0001, at + 0.16);
      at += 0.13 + this.rand() * 0.1;
    }
    osc.start(t0);
    osc.stop(at + 0.1);
  }

  private whiteNoise(): AudioBuffer {
    if (this.shotBuf) return this.shotBuf;
    const ctx = this.ctx!;
    const buf = ctx.createBuffer(1, ctx.sampleRate, ctx.sampleRate);
    const data = buf.getChannelData(0);
    for (let i = 0; i < data.length; i++) data[i] = Math.random() * 2 - 1;
    this.shotBuf = buf;
    return buf;
  }

  /** Synthesized gunshot: noise crack + low thump, detuned per weapon. */
  shot(pitch = 1, ads = 0): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime;
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    src.playbackRate.value = pitch * (0.94 + Math.random() * 0.12);
    const filt = ctx.createBiquadFilter();
    filt.type = 'lowpass';
    filt.frequency.setValueAtTime(3400 * pitch, t);
    filt.frequency.exponentialRampToValueAtTime(320, t + 0.16);
    const g = ctx.createGain();
    g.gain.setValueAtTime(0.5 - ads * 0.12, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + 0.2);
    src.connect(filt).connect(g).connect(this.master);
    src.start(t, Math.random() * 0.5);
    src.stop(t + 0.22);
    const osc = ctx.createOscillator();
    osc.type = 'triangle';
    osc.frequency.setValueAtTime(150 * pitch, t);
    osc.frequency.exponentialRampToValueAtTime(42, t + 0.11);
    const og = ctx.createGain();
    og.gain.setValueAtTime(0.3, t);
    og.gain.exponentialRampToValueAtTime(0.001, t + 0.13);
    osc.connect(og).connect(this.master);
    osc.start(t);
    osc.stop(t + 0.15);
  }

  /** Impact tick by surface, attenuated by distance. */
  impact(surface: string, dist: number): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime;
    const vol = 0.16 / (1 + dist * 0.03);
    if (vol < 0.004) return;
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    const f = ctx.createBiquadFilter();
    const g = ctx.createGain();
    let dur = 0.09;
    switch (surface) {
      case 'wood': f.type = 'bandpass'; f.frequency.value = 720; f.Q.value = 1.4; break;
      case 'rock': f.type = 'highpass'; f.frequency.value = 2600; dur = 0.05; break;
      case 'mud': f.type = 'lowpass'; f.frequency.value = 320; dur = 0.14; break;
      case 'water': f.type = 'bandpass'; f.frequency.value = 1250; f.Q.value = 0.7; dur = 0.2; break;
      case 'dirt': f.type = 'lowpass'; f.frequency.value = 520; break;
      default: f.type = 'bandpass'; f.frequency.value = 900; f.Q.value = 0.8;
    }
    g.gain.setValueAtTime(vol, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + dur);
    src.connect(f).connect(g).connect(this.master);
    src.start(t, Math.random() * 0.5);
    src.stop(t + dur + 0.02);
  }

  /** Short mechanical click (reload stages, empty trigger, weapon swap). */
  click(when = 0): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime + when;
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    const f = ctx.createBiquadFilter();
    f.type = 'bandpass'; f.frequency.value = 1900; f.Q.value = 3;
    const g = ctx.createGain();
    g.gain.setValueAtTime(0.14, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + 0.05);
    src.connect(f).connect(g).connect(this.master);
    src.start(t, Math.random() * 0.5);
    src.stop(t + 0.07);
  }

  step(surface: SurfaceKind): void {
    if (!this.ctx || !this.master) return;
    const t = this.ctx.currentTime;
    const src = this.ctx.createBufferSource();
    src.buffer = this.makeNoise(0.25);
    const filter = this.ctx.createBiquadFilter();
    const gain = this.ctx.createGain();
    const now = t;
    switch (surface) {
      case 'leaves':
        filter.type = 'highpass'; filter.frequency.value = 1400;
        gain.gain.setValueAtTime(0.11, now);
        gain.gain.exponentialRampToValueAtTime(0.001, now + 0.13);
        break;
      case 'mud':
        filter.type = 'lowpass'; filter.frequency.value = 380;
        gain.gain.setValueAtTime(0.16, now);
        gain.gain.exponentialRampToValueAtTime(0.001, now + 0.18);
        break;
      case 'dirt':
        filter.type = 'bandpass'; filter.frequency.value = 650; filter.Q.value = 0.8;
        gain.gain.setValueAtTime(0.09, now);
        gain.gain.exponentialRampToValueAtTime(0.001, now + 0.1);
        break;
      case 'water':
        filter.type = 'bandpass'; filter.frequency.value = 1150; filter.Q.value = 0.6;
        gain.gain.setValueAtTime(0.13, now);
        gain.gain.exponentialRampToValueAtTime(0.001, now + 0.22);
        break;
      case 'wood':
        filter.type = 'bandpass'; filter.frequency.value = 300; filter.Q.value = 2.2;
        gain.gain.setValueAtTime(0.14, now);
        gain.gain.exponentialRampToValueAtTime(0.001, now + 0.09);
        break;
    }
    src.connect(filter).connect(gain).connect(this.master);
    src.start(now);
    src.stop(now + 0.3);
  }
}
