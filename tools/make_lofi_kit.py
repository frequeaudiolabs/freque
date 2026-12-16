#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Freque Audio Labs (Skiff)
"""Synthesize the LOFI KIT: sixteen drum one-shots in the manner of an SP-1200 (12 bit, 26.04 kHz), into assets/lofi-kit/.

  python3 tools/make_lofi_kit.py            (writes assets/lofi-kit/NN_NAME.wav)

Nothing is sampled from a record: every hit is made here from sines, squares and noise (a seeded generator: the same files
every run). The files are the SAMPLE engine's LOFI KIT: tools/gen_samples.py reads assets/lofi-kit/*.wav in file-name
order, the first on the key F3, the next on the next key (16 at most). Put your own wavs there to change the kit (mono or
stereo, any rate; each is cut at 1.2 s and stored as 4 bit ADPCM at 26.04 kHz), or change the recipes below and run it again.

The SP-1200 way, in short: made at twice the rate, a gentle low-pass, every second sample kept (no anti-alias filter: a
little fold-back, the grit), rounded to 12 bits, a touch of clipping.
"""
import math
import random
import struct
import wave
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "assets" / "lofi-kit"
RATE = 26040                    # the SP-1200's
HI = RATE * 2                   # made at twice that
TAU = 2.0 * math.pi


def n_of(sec):
    return int(sec * HI)


def noise(rng, n):
    return [rng.uniform(-1.0, 1.0) for _ in range(n)]


def lp1(x, fc):
    a = 1.0 - math.exp(-TAU * fc / HI)
    y, s = [], 0.0
    for v in x:
        s += a * (v - s)
        y.append(s)
    return y


def hp1(x, fc):
    lo = lp1(x, fc)
    return [v - l for v, l in zip(x, lo)]


def band(x, lo, hi):
    return hp1(lp1(x, hi), lo)


def env(n, tau, attack=0.0015):
    """exp decay with a short attack ramp"""
    at = max(1, int(attack * HI))
    return [(i / at if i < at else 1.0) * math.exp(-i / (tau * HI)) for i in range(n)]


def sweep(n, f0, f1, tsweep):
    """a sine from f0 down (or up) to f1, exponentially, in tsweep seconds"""
    ph, out = 0.0, []
    for i in range(n):
        f = f1 + (f0 - f1) * math.exp(-i / (tsweep * HI))
        ph += TAU * f / HI
        out.append(math.sin(ph))
    return out


def sq(n, f):
    return [1.0 if (i * f / HI) % 1.0 < 0.5 else -1.0 for i in range(n)]


def mix(*parts):
    n = max(len(p) for p in parts)
    return [sum(p[i] for p in parts if i < len(p)) for i in range(n)]


def mul(x, e):
    return [a * b for a, b in zip(x, e)]


def gain(x, g):
    return [v * g for v in x]


def clip(x, k):
    return [math.tanh(v * k) for v in x]


def kick(rng, sec, f0, f1, tsw, tau, click=0.25):
    n = n_of(sec)
    body = mul(sweep(n, f0, f1, tsw), env(n, tau, 0.0008))
    c = mul(lp1(noise(rng, n), 3000), env(n, 0.003, 0.0002))
    return clip(mix(body, gain(c, click)), 1.6)


def snare(rng, sec, f, tone_tau, noise_tau, nz=0.9):
    n = n_of(sec)
    t = mix(mul(sweep(n, f * 1.35, f, 0.012), env(n, tone_tau)), mul(sweep(n, f * 1.9, f * 1.6, 0.01), env(n, tone_tau * 0.7)))
    z = mul(band(noise(rng, n), 900, 7500), env(n, noise_tau, 0.0004))
    return clip(mix(gain(t, 0.7), gain(z, nz)), 1.5)


def clap(rng, sec):
    n = n_of(sec)
    z = band(noise(rng, n), 900, 3800)
    e = [0.0] * n
    for k, at in enumerate((0.0, 0.009, 0.019, 0.031)):          # four fast bursts, then the tail
        s = int(at * HI)
        for i in range(s, n):
            e[i] += math.exp(-(i - s) / ((0.006 if k < 3 else 0.075) * HI)) * (0.7 if k < 3 else 1.0)
    return clip(gain(mul(z, e), 1.6), 1.4)


def rim(rng, sec):
    n = n_of(sec)
    t = mix(mul(sweep(n, 520, 480, 0.01), env(n, 0.012)), mul(sweep(n, 1750, 1700, 0.01), env(n, 0.008)))
    z = mul(hp1(noise(rng, n), 2500), env(n, 0.004, 0.0002))
    return clip(mix(t, gain(z, 0.5)), 1.5)


METAL = (1.0, 1.4471, 1.617, 1.9265, 2.5028, 2.6637)


def metal(n, base):
    return [sum(1.0 if (i * base * m / HI) % 1.0 < 0.5 else -1.0 for m in METAL) / 6.0 for i in range(n)]


def hat(rng, sec, tau, low=6500, nz=0.35):
    n = n_of(sec)
    m = hp1(metal(n, 205.3 * 1.5), low)
    z = hp1(noise(rng, n), low)
    return clip(gain(mul(mix(m, gain(z, nz)), env(n, tau, 0.0004)), 1.5), 1.3)


def tom(rng, sec, f, tau):
    n = n_of(sec)
    b = mul(sweep(n, f * 1.7, f, 0.025), env(n, tau, 0.001))
    c = mul(lp1(noise(rng, n), 2500), env(n, 0.004, 0.0002))
    return clip(mix(b, gain(c, 0.2)), 1.4)


def cowbell(rng, sec):
    n = n_of(sec)
    s = mix(sq(n, 540.0), sq(n, 805.0))
    return clip(gain(mul(band(s, 500, 3200), env(n, 0.09, 0.0006)), 1.8), 1.3)


def shaker(rng, sec):
    n = n_of(sec)
    a = int(0.009 * HI)
    e = [(i / a if i < a else math.exp(-(i - a) / (0.035 * HI))) for i in range(n)]
    return clip(gain(mul(hp1(noise(rng, n), 5500), e), 1.8), 1.2)


def crash(rng, sec):
    n = n_of(sec)
    m = hp1(metal(n, 205.3 * 1.2), 4000)
    z = hp1(noise(rng, n), 3500)
    e = [math.exp(-i / (0.22 * HI)) * 0.8 + math.exp(-i / (0.05 * HI)) * 0.5 for i in range(n)]
    return clip(gain(mul(mix(m, gain(z, 0.8)), e), 1.5), 1.3)


def conga(rng, sec):
    n = n_of(sec)
    b = mul(sweep(n, 420, 330, 0.03), env(n, 0.09, 0.0008))
    s = mul(band(noise(rng, n), 1500, 4500), env(n, 0.006, 0.0002))
    return clip(mix(b, gain(s, 0.3)), 1.5)


def kit(rng):
    return [
        ("KICK", kick(rng, 0.26, 175, 52, 0.020, 0.075)),
        ("KICK2", kick(rng, 0.42, 120, 38, 0.060, 0.17, 0.12)),
        ("SNARE", snare(rng, 0.26, 190, 0.055, 0.085)),
        ("SNARE2", snare(rng, 0.16, 235, 0.03, 0.05, 0.7)),
        ("CLAP", clap(rng, 0.24)),
        ("RIM", rim(rng, 0.07)),
        ("CHAT", hat(rng, 0.09, 0.022)),
        ("PHAT", hat(rng, 0.14, 0.045, 5500)),
        ("OHAT", hat(rng, 0.36, 0.13)),
        ("TOMLO", tom(rng, 0.34, 92, 0.12)),
        ("TOMMID", tom(rng, 0.28, 130, 0.095)),
        ("TOMHI", tom(rng, 0.22, 185, 0.075)),
        ("COWBELL", cowbell(rng, 0.26)),
        ("SHAKER", shaker(rng, 0.12)),
        ("CRASH", crash(rng, 0.62)),
        ("CONGA", conga(rng, 0.22)),
    ]


def sp1200(x):
    """twice the rate -> a gentle low-pass -> every second sample (no anti-alias) -> 12 bits -> int16 (a multiple of 16)"""
    y = lp1(lp1(x, 11000), 11000)[::2]
    pk = max(abs(v) for v in y) or 1.0
    out = []
    for v in y:
        q = int(round(v / pk * 0.92 * 2047.0))          # 12 bit
        out.append(max(-2048, min(2047, q)) * 16)
    # the tail's last 6 ms to zero (no click at the end)
    f = int(0.006 * RATE)
    for i in range(f):
        out[len(out) - f + i] = int(out[len(out) - f + i] * (1 - (i + 1) / f))
    return out


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.wav"):
        old.unlink()
    rng = random.Random(1200)
    total = 0
    for k, (name, x) in enumerate(kit(rng)):
        s = sp1200(x)
        total += len(s)
        with wave.open(str(OUT / f"{k + 1:02d}_{name}.wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(struct.pack("<%dh" % len(s), *s))
        print(f"{k + 1:02d}_{name}.wav  {len(s) / RATE:.2f} s")
    print(f"{total / RATE:.2f} s in all, about {total // 2} bytes as 4 bit ADPCM")


if __name__ == "__main__":
    main()
