#!/usr/bin/env python3
"""BLACK VEIL provisional procedural audio (100% original, stdlib only).

Synthesizes short WAV effects so the vertical slice is never silent while
final licensed recordings are selected: rifle/pistol fire, reload clicks,
dry fire, generic surface impact and a soft footstep. Deterministic
(seeded), peak-normalized with headroom (no clipping), mono 22050 Hz.

Usage:
  python generate_provisional_audio.py [--out DIR]
Output (git-ignored): Tools/Audio/Generated/
"""
import argparse
import math
import pathlib
import random
import struct
import wave


def normalize(samples, peak=0.85):
    top = max((abs(s) for s in samples), default=0.0)
    if top <= 0:
        return samples
    gain = peak / top
    return [max(-1.0, min(1.0, s * gain)) for s in samples]


def write_wav(path, samples, rate=22050):
    frames = b"".join(struct.pack("<h", int(max(-32767, min(32767, s * 32767)))) for s in samples)
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        wav.writeframes(frames)


def lowpass_step(state, value, coeff):
    return state + coeff * (value - state)


def gunshot(seed, duration, crack_level, thump_hz_start, thump_hz_end, rate=22050):
    rng = random.Random(seed)
    count = int(duration * rate)
    samples = []
    lp_state = 0.0
    phase = 0.0
    for i in range(count):
        t = i / rate
        decay = math.exp(-t * 26.0)
        slow_decay = math.exp(-t * 9.0)
        hz = thump_hz_start + (thump_hz_end - thump_hz_start) * min(1.0, t * 6.0)
        phase += 2.0 * math.pi * hz / rate
        noise = rng.uniform(-1.0, 1.0)
        lp_state = lowpass_step(lp_state, noise, 0.35)
        thump = math.sin(phase) * slow_decay
        crack = noise * decay * crack_level
        body = lp_state * decay * 0.9
        samples.append(crack + body + thump * 0.8)
    return normalize(samples)


def click_burst(seed, duration=0.05, rate=22050, metallic=0.5):
    rng = random.Random(seed)
    count = int(duration * rate)
    samples = []
    state = 0.0
    for i in range(count):
        t = i / rate
        decay = math.exp(-t * 90.0)
        noise = rng.uniform(-1.0, 1.0)
        state = lowpass_step(state, noise, 0.15 + metallic * 0.5)
        samples.append((noise * (0.4 + metallic) + state) * decay)
    return normalize(samples, peak=0.7)


def place(base_rate, events):
    """events: list of (offset_seconds, samples) -> merged buffer."""
    total = 0
    for offset, samples in events:
        total = max(total, int(offset * base_rate) + len(samples))
    out = [0.0] * total
    for offset, samples in events:
        start = int(offset * base_rate)
        for i, value in enumerate(samples):
            out[start + i] = max(-1.0, min(1.0, out[start + i] + value))
    return normalize(out)


def impact(seed):
    rng = random.Random(seed)
    rate = 22050
    count = int(0.10 * rate)
    samples = []
    state = 0.0
    for i in range(count):
        t = i / rate
        decay = math.exp(-t * 55.0)
        state = lowpass_step(state, rng.uniform(-1.0, 1.0), 0.22)
        samples.append(state * decay + rng.uniform(-1.0, 1.0) * decay * 0.25)
    return normalize(samples, peak=0.75)


def footstep(seed):
    rng = random.Random(seed)
    rate = 22050
    count = int(0.09 * rate)
    samples = []
    state = 0.0
    for i in range(count):
        t = i / rate
        env = math.exp(-t * 40.0) * (1.0 - math.exp(-t * 300.0))
        state = lowpass_step(state, rng.uniform(-1.0, 1.0), 0.10)
        samples.append(state * env)
    return normalize(samples, peak=0.55)


def main():
    parser = argparse.ArgumentParser(description="Generate BLACK VEIL provisional WAV effects.")
    root = pathlib.Path(__file__).resolve().parent
    parser.add_argument("--out", default=str(root / "Generated"))
    args = parser.parse_args()
    out_dir = pathlib.Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    rate = 22050

    effects = {
        "S_BV_RifleFire.wav": gunshot(1001, 0.32, 1.0, 110.0, 45.0, rate),
        "S_BV_PistolFire.wav": gunshot(2002, 0.22, 1.15, 160.0, 60.0, rate),
        "S_BV_DryFire.wav": click_burst(3003, 0.07, rate, metallic=0.7),
        "S_BV_ImpactGeneral.wav": impact(4004),
        "S_BV_Footstep.wav": footstep(5005),
        "S_BV_WeaponReload.wav": place(rate, [
            (0.00, click_burst(6001, 0.06, rate, metallic=0.3)),
            (0.34, click_burst(6002, 0.06, rate, metallic=0.6)),
            (0.72, click_burst(6003, 0.08, rate, metallic=0.85)),
        ]),
    }
    for name, samples in effects.items():
        write_wav(out_dir / name, samples, rate)
        print("wrote %s (%d samples, %.2fs)" % (name, len(samples), len(samples) / rate))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
