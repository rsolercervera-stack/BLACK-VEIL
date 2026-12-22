// Procedural WebAudio ambience: wind through the canopy (filtered
// noise), birdsong chirps, stream murmur that swells near water, and
// surface footsteps. Starts on the first user gesture (pointer lock).

import { Terrain } from './terrain';
import { WORLD } from './config';
import { SurfaceKind } from './player';
import { mulberry32, clamp } from './noise';

export class ForestAudio {
  private ctx: AudioContext | null = null;
  private master: GainNode | null = null;
  private windGain: GainNode | null = null;
  private streamGain: GainNode | null = null;
  private nextBird = 0;
  private shotBuf: AudioBuffer | null = null;
  private rand: () => number;
  volume = 0.7;
  // ---- Phase G spatial bus ----------------------------------------
  private revIn: GainNode | null = null;          // convolver send
  private listener = { x: 0, z: 0, yaw: 0 };
  private musicGain: GainNode | null = null;
  private musicFilter: BiquadFilterNode | null = null;
  private tension = 0;
  /** Cabin interior zone (walls muffle exterior shots; Phase G). */
  private static CABIN = { x: 0, z: 0, inner: 9, outer: 24 };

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

      // convolver reverb (generated impulse: decaying noise, 1.7 s)
      const conv = this.ctx.createConvolver();
      const impLen = Math.floor(this.ctx.sampleRate * 1.7);
      const imp = this.ctx.createBuffer(2, impLen, this.ctx.sampleRate);
      for (let chn = 0; chn < 2; chn++) {
        const d = imp.getChannelData(chn);
        for (let i = 0; i < impLen; i++) d[i] = (Math.random() * 2 - 1) * Math.pow(1 - i / impLen, 2.6) * 0.6;
      }
      conv.buffer = imp;
      const revOut = this.ctx.createGain();
      revOut.gain.value = 0.5;
      conv.connect(revOut).connect(this.master);
      this.revIn = this.ctx.createGain();
      this.revIn.gain.value = 0.55;
      this.revIn.connect(conv);

      // tension music: two detuned triangle drones + fifth, lowpassed;
      // gain follows combat awareness (setTension). Silent at peace.
      this.musicFilter = this.ctx.createBiquadFilter();
      this.musicFilter.type = 'lowpass';
      this.musicFilter.frequency.value = 320;
      this.musicGain = this.ctx.createGain();
      this.musicGain.gain.value = 0;
      this.musicFilter.connect(this.musicGain).connect(this.master);
      for (const [freq, g] of [[55, 0.5], [55.9, 0.5], [110, 0.22], [164.8, 0.14]] as Array<[number, number]>) {
        const o = this.ctx.createOscillator();
        o.type = 'triangle';
        o.frequency.value = freq;
        const og = this.ctx.createGain();
        og.gain.value = g;
        o.connect(og).connect(this.musicFilter);
        o.start();
      }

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

  private tinnitusOsc: OscillatorNode | null = null;
  private tinnitusGain: GainNode | null = null;

  /** Temporary hearing loss: master dips + fading tinnitus tone. */
  deafen(seconds: number): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime;
    this.master.gain.cancelScheduledValues(t);
    this.master.gain.setTargetAtTime(Math.max(0.05, this.volume * 0.15), t, 0.03);
    this.master.gain.setTargetAtTime(this.volume, t + seconds, 1.2);
    if (this.tinnitusOsc) { try { this.tinnitusOsc.stop(); } catch { /* already stopped */ } }
    const osc = ctx.createOscillator();
    osc.type = 'sine';
    osc.frequency.value = 4200;
    const g = ctx.createGain();
    g.gain.setValueAtTime(0.012, t);
    g.gain.exponentialRampToValueAtTime(0.0001, t + seconds * 0.9);
    osc.connect(g).connect(this.master);
    osc.start(t);
    osc.stop(t + seconds);
    this.tinnitusOsc = osc;
    this.tinnitusGain = g;
  }

  /**
   * Layered synthesized shot (5F): crack + body + low thump, detuned
   * per weapon class, with a short feedback-delay echo for the big
   * guns. Suppressed shots lose the crack and most of the body.
   */
  shotEx(kind: string, pitch = 1, suppressed = false, volume = 1, ads = 0): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime;
    const P: Record<string, { dur: number; lp: number; thump: number; gain: number; tail: number }> = {
      rifle:        { dur: 0.18, lp: 3200, thump: 140, gain: 0.5, tail: 0.05 },
      rifle_heavy:  { dur: 0.24, lp: 2300, thump: 105, gain: 0.62, tail: 0.08 },
      smg:          { dur: 0.12, lp: 3800, thump: 170, gain: 0.42, tail: 0.03 },
      pistol:       { dur: 0.13, lp: 3600, thump: 160, gain: 0.44, tail: 0.03 },
      pistol_heavy: { dur: 0.19, lp: 2500, thump: 115, gain: 0.58, tail: 0.06 },
      shotgun:      { dur: 0.32, lp: 1900, thump: 85, gain: 0.72, tail: 0.12 },
      sniper:       { dur: 0.38, lp: 4400, thump: 68, gain: 0.78, tail: 0.18 },
    };
    const prm = P[kind] ?? P.rifle;
    const vol = volume * (suppressed ? 0.45 : 1) * (1 - ads * 0.08);
    // body: filtered noise burst
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    src.playbackRate.value = pitch * (0.94 + Math.random() * 0.12);
    const filt = ctx.createBiquadFilter();
    filt.type = 'lowpass';
    const lp0 = prm.lp * pitch * (suppressed ? 0.28 : 1);
    filt.frequency.setValueAtTime(lp0, t);
    filt.frequency.exponentialRampToValueAtTime(Math.max(120, lp0 * 0.1), t + prm.dur);
    const g = ctx.createGain();
    g.gain.setValueAtTime(prm.gain * vol, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + prm.dur + prm.tail);
    src.connect(filt).connect(g).connect(this.master);
    // echo send for big weapons (open-clearing bark)
    if (!suppressed && (kind === 'sniper' || kind === 'shotgun')) {
      const delay = ctx.createDelay(0.5);
      delay.delayTime.value = 0.11;
      const fb = ctx.createGain();
      fb.gain.value = 0.28;
      const wet = ctx.createGain();
      wet.gain.value = 0.22;
      const lp2 = ctx.createBiquadFilter();
      lp2.type = 'lowpass';
      lp2.frequency.value = 900;
      g.connect(delay);
      delay.connect(lp2).connect(fb).connect(delay);
      lp2.connect(wet).connect(this.master);
    }
    src.start(t, Math.random() * 0.5);
    src.stop(t + prm.dur + prm.tail + 0.05);
    // crack transient (absent when suppressed)
    if (!suppressed) {
      const csrc = ctx.createBufferSource();
      csrc.buffer = this.whiteNoise();
      const hp = ctx.createBiquadFilter();
      hp.type = 'highpass';
      hp.frequency.value = 1800 * pitch;
      const cg = ctx.createGain();
      cg.gain.setValueAtTime(0.22 * vol, t);
      cg.gain.exponentialRampToValueAtTime(0.001, t + 0.035);
      csrc.connect(hp).connect(cg).connect(this.master);
      csrc.start(t, Math.random() * 0.3);
      csrc.stop(t + 0.06);
    }
    // low thump
    const osc = ctx.createOscillator();
    osc.type = 'triangle';
    osc.frequency.setValueAtTime(prm.thump * pitch, t);
    osc.frequency.exponentialRampToValueAtTime(38, t + 0.12);
    const og = ctx.createGain();
    og.gain.setValueAtTime(0.3 * vol, t);
    og.gain.exponentialRampToValueAtTime(0.001, t + 0.14);
    osc.connect(og).connect(this.master);
    osc.start(t);
    osc.stop(t + 0.16);
  }

  /** Distant shot foregone through air: delayed by the speed of sound. */
  distantShot(pitch: number, dist: number): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime + dist / 343;
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    src.playbackRate.value = pitch;
    const f = ctx.createBiquadFilter();
    f.type = 'lowpass';
    f.frequency.value = 1100;
    const g = ctx.createGain();
    const vol = 0.3 / (1 + dist * 0.015);
    g.gain.setValueAtTime(vol, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + 0.35);
    src.connect(f).connect(g).connect(this.master);
    src.start(t, Math.random() * 0.5);
    src.stop(t + 0.4);
  }

  /** Feed the listener transform every frame (Phase G spatial bus). */
  setListener(x: number, z: number, yaw: number): void {
    this.listener.x = x; this.listener.z = z; this.listener.yaw = yaw;
  }

  /** Tension 0..1 from enemy awareness; drives the drone music. */
  setTension(v: number): void {
    this.tension = Math.max(0, Math.min(1, v));
    if (this.ctx && this.musicGain && this.musicFilter) {
      const t = this.ctx.currentTime;
      const g = this.tension * this.tension * 0.16;
      this.musicGain.gain.setTargetAtTime(g, t, 0.8);
      this.musicFilter.frequency.setTargetAtTime(240 + this.tension * 700, t, 0.8);
    }
  }

  private inCabin(x: number, z: number): boolean {
    const C = ForestAudio.CABIN;
    const dx = x - C.x; const dz = z - C.z;
    return dx * dx + dz * dz < C.inner * C.inner;
  }

  /**
   * Positional gunshot for bots/other sources: speed-of-sound delay,
   * inverse-distance gain, air absorption lowpass, stereo pan from the
   * listener yaw, wall muffling through the cabin zone, and a reverb
   * send that blooms indoors. The player's own weapon stays direct.
   */
  shotAt(kind: string, from: { x: number; y: number; z: number }, opts: { suppressed?: boolean; volume?: number } = {}): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const dx = from.x - this.listener.x;
    const dz = from.z - this.listener.z;
    const dist = Math.hypot(dx, dz);
    if (dist > 420) return; // beyond battlefield audibility
    const delay = Math.min(1.2, dist / 343);
    const t = ctx.currentTime + delay;
    const vol = (opts.volume ?? 1) * (opts.suppressed ? 0.45 : 1) / (1 + dist * 0.028);
    const srcIn = this.inCabin(from.x, from.z);
    const lisIn = this.inCabin(this.listener.x, this.listener.z);
    const throughWall = srcIn !== lisIn;
    // pan: source direction vs listener facing (yaw 0 faces -Z)
    const ang = Math.atan2(-dx, -dz) - this.listener.yaw;
    let pan = Math.sin(ang) * Math.min(1, dist / 14);
    pan = Math.max(-0.92, Math.min(0.92, pan));
    const P: Record<string, { dur: number; lp: number; gain: number }> = {
      rifle: { dur: 0.2, lp: 3000, gain: 0.55 },
      rifle_heavy: { dur: 0.26, lp: 2100, gain: 0.66 },
      smg: { dur: 0.13, lp: 3600, gain: 0.46 },
      pistol: { dur: 0.14, lp: 3400, gain: 0.48 },
      shotgun: { dur: 0.32, lp: 1800, gain: 0.74 },
      sniper: { dur: 0.36, lp: 4200, gain: 0.8 },
    };
    const prm = P[kind] ?? P.rifle!;
    // air absorption + wall muffle
    let lp = prm.lp / (1 + dist * 0.012);
    if (throughWall) lp *= 0.32;
    if (opts.suppressed) lp *= 0.3;
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    src.playbackRate.value = 0.95 + Math.random() * 0.1;
    const filt = ctx.createBiquadFilter();
    filt.type = 'lowpass';
    filt.frequency.setValueAtTime(lp, t);
    filt.frequency.exponentialRampToValueAtTime(Math.max(110, lp * 0.12), t + prm.dur);
    const g = ctx.createGain();
    g.gain.setValueAtTime(prm.gain * vol * (throughWall ? 0.55 : 1), t);
    g.gain.exponentialRampToValueAtTime(0.001, t + prm.dur + 0.06);
    src.connect(filt);
    // routing: dry -> pan -> master; wet -> convolver (zone-scaled)
    let head: AudioNode = g;
    filt.connect(g);
    if (ctx.createStereoPanner) {
      const pn = ctx.createStereoPanner();
      pn.pan.value = pan;
      head.connect(pn).connect(this.master);
    } else {
      head.connect(this.master);
    }
    if (this.revIn) {
      const wet = ctx.createGain();
      wet.gain.value = (lisIn ? 0.5 : 0.16) * (1 / (1 + dist * 0.01));
      g.connect(wet).connect(this.revIn);
    }
    src.start(t, Math.random() * 0.5);
    src.stop(t + prm.dur + 0.12);
  }

  /** Supersonic crack when a near miss snaps past the player's head. */
  crack(dist: number): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime;
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    const hp = ctx.createBiquadFilter();
    hp.type = 'highpass';
    hp.frequency.value = 2600;
    const g = ctx.createGain();
    const v = Math.max(0.04, 0.5 / (1 + dist * 0.05));
    g.gain.setValueAtTime(v, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + 0.05);
    src.connect(hp).connect(g).connect(this.master);
    src.start(t, Math.random() * 0.4);
    src.stop(t + 0.08);
  }

  /** Explosion boom + (when close) temporary deafening. */
  explosion(dist: number): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime + Math.min(0.3, dist / 343);
    const vol = 0.9 / (1 + dist * 0.045);
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    const f = ctx.createBiquadFilter();
    f.type = 'lowpass';
    f.frequency.setValueAtTime(1100, t);
    f.frequency.exponentialRampToValueAtTime(70, t + 0.7);
    const g = ctx.createGain();
    g.gain.setValueAtTime(vol, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + 0.85);
    src.connect(f).connect(g).connect(this.master);
    src.start(t, Math.random() * 0.4);
    src.stop(t + 0.9);
    const osc = ctx.createOscillator();
    osc.type = 'sine';
    osc.frequency.setValueAtTime(95, t);
    osc.frequency.exponentialRampToValueAtTime(28, t + 0.5);
    const og = ctx.createGain();
    og.gain.setValueAtTime(vol * 0.8, t);
    og.gain.exponentialRampToValueAtTime(0.001, t + 0.6);
    osc.connect(og).connect(this.master);
    osc.start(t);
    osc.stop(t + 0.65);
    if (dist < 16) this.deafen(clampExposure(dist));
  }

  /** Smoke grenade hiss. */
  hiss(): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime;
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    src.loop = true;
    const f = ctx.createBiquadFilter();
    f.type = 'highpass';
    f.frequency.value = 3200;
    const g = ctx.createGain();
    g.gain.setValueAtTime(0.0, t);
    g.gain.linearRampToValueAtTime(0.05, t + 0.15);
    g.gain.setValueAtTime(0.05, t + 1.4);
    g.gain.exponentialRampToValueAtTime(0.001, t + 2.6);
    src.connect(f).connect(g).connect(this.master);
    src.start(t, Math.random() * 0.3);
    src.stop(t + 2.8);
  }

  meleeSwing(heavy: boolean): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime;
    const src = ctx.createBufferSource();
    src.buffer = this.whiteNoise();
    const f = ctx.createBiquadFilter();
    f.type = 'bandpass';
    f.Q.value = 1.6;
    f.frequency.setValueAtTime(heavy ? 700 : 1000, t);
    f.frequency.exponentialRampToValueAtTime(260, t + (heavy ? 0.18 : 0.11));
    const g = ctx.createGain();
    g.gain.setValueAtTime(heavy ? 0.16 : 0.1, t);
    g.gain.exponentialRampToValueAtTime(0.001, t + (heavy ? 0.2 : 0.13));
    src.connect(f).connect(g).connect(this.master);
    src.start(t, Math.random() * 0.4);
    src.stop(t + 0.25);
  }

  meleeHit(flesh: boolean, surface = ''): void {
    if (!this.ctx || !this.master) return;
    const ctx = this.ctx;
    const t = ctx.currentTime;
    if (flesh) {
      const osc = ctx.createOscillator();
      osc.type = 'sine';
      osc.frequency.setValueAtTime(190, t);
      osc.frequency.exponentialRampToValueAtTime(55, t + 0.1);
      const og = ctx.createGain();
      og.gain.setValueAtTime(0.32, t);
      og.gain.exponentialRampToValueAtTime(0.001, t + 0.13);
      osc.connect(og).connect(this.master);
      osc.start(t);
      osc.stop(t + 0.15);
      this.impact('mud', 1);
    } else {
      this.impact(surface || 'leaves', 1);
    }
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

function clampExposure(dist: number): number { return Math.max(0.8, Math.min(2.6, 2.6 - dist * 0.12)); }
