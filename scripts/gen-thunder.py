#!/usr/bin/env python3
"""Synthesises assets/audio/weather/thunder.wav (ROADMAP R13.2), deterministically.

Thunder is the sum of the shock waves of a tortuous lightning channel: each
short, nearly straight segment radiates an N-wave, loudest perpendicular to
the segment, and the segments' different distances spread the arrivals over
seconds (Ribner & Roy, "Acoustics of thunder: a quasilinear model for
tortuous lightning", JASA 72(6), 1982). Air absorbs the high frequencies of
the later, farther arrivals, so the clap turns into a low rumble.

    scripts/gen-thunder.py [OUT.wav]   (default assets/audio/weather/thunder.wav)

Standard library only (Python 3.8+); the same output on every run.
"""
import math
import random
import struct
import sys
import wave

RATE = 22050
SECONDS = 6.0
SPEED_OF_SOUND = 343.0


def channel(rng):
    """A random walk from a cloud 1.5 km up down to the ground, 2.5 km away."""
    p = [2500.0, 1500.0, 0.0]
    segments = []
    while p[1] > 0.0:
        d = [rng.gauss(0.0, 0.35), -1.0, rng.gauss(0.0, 0.35)]
        n = math.sqrt(sum(c * c for c in d))
        length = rng.uniform(4.0, 14.0)
        q = [p[i] + d[i] / n * length for i in range(3)]
        segments.append((p, q))
        p = q
    return segments


def synthesize(rng):
    count = int(RATE * SECONDS)
    out = [0.0] * count
    segs = channel(rng)
    dists = []
    for a, b in segs:
        mid = [(a[i] + b[i]) * 0.5 for i in range(3)]
        dists.append(math.sqrt(sum(c * c for c in mid)))
    nearest = min(dists)
    for (a, b), r in zip(segs, dists):
        mid = [(a[i] + b[i]) * 0.5 for i in range(3)]
        axis = [b[i] - a[i] for i in range(3)]
        al = math.sqrt(sum(c * c for c in axis))
        cosang = abs(sum(axis[i] * mid[i] for i in range(3))) / (al * r)
        directivity = (1.0 - cosang * cosang) ** 2  # loudest broadside
        t0 = (r - nearest) / SPEED_OF_SOUND + 0.05
        # The N-wave lengthens with range (nonlinear steepening, absorption).
        duration = 0.004 + 0.006 * (r / nearest) + rng.uniform(0.0, 0.004)
        amp = directivity * nearest / r
        start = int(t0 * RATE)
        n = max(int(duration * RATE), 2)
        for k in range(n):
            i = start + k
            if 0 <= i < count:
                out[i] += amp * (1.0 - 2.0 * k / (n - 1))
    # Rumble: brown noise under an envelope following the arrivals.
    brown = 0.0
    for i in range(count):
        brown = 0.995 * brown + rng.uniform(-1.0, 1.0) * 0.05
        t = i / RATE
        env = (1.0 - math.exp(-t / 0.08)) * math.exp(-t / 1.9)
        out[i] += brown * env * 0.6
    # Air absorption: a two-pole low-pass whose cutoff falls with time.
    y1 = y2 = 0.0
    for i in range(count):
        t = i / RATE
        cutoff = 60.0 + 420.0 * math.exp(-t / 0.6)
        alpha = 1.0 - math.exp(-2.0 * math.pi * cutoff / RATE)
        y1 += alpha * (out[i] - y1)
        y2 += alpha * (y1 - y2)
        out[i] = y2
    peak = max(abs(v) for v in out) or 1.0
    fade = int(1.0 * RATE)
    for i in range(count):
        g = 0.89 / peak  # -1 dBFS
        if i < int(0.01 * RATE):
            g *= i / (0.01 * RATE)
        if i > count - fade:
            g *= (count - i) / fade
        out[i] *= g
    return out


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "assets/audio/weather/thunder.wav"
    samples = synthesize(random.Random(1313))
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s)) * 32767)) for s in samples))


if __name__ == "__main__":
    main()
