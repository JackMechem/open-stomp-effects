#!/usr/bin/env python3
"""A guitar-like test recording, made here so that CI needs no audio files: plucked strings (Karplus-Strong) at
48 kHz, as a guitar's pickup would give them, about -6 dBFS at the loudest pick. Single notes low and high, soft and
hard picks, a strummed chord and a held note ringing out.

    test_signal.py OUT.wav [--seconds 10]
"""
import argparse

import numpy as np

SR = 48000


def pluck(f, seconds, level, rng, bright=0.5):
    """one string (Karplus-Strong): a noise burst, softened by how hard it is picked, circling a delay line one period
    long with a two-sample average in its loop, so the highs die out first"""
    n = int(seconds * SR)
    d = max(2, int(round(SR / f - 0.5)))                      # (the average adds half a sample)
    burst = rng.uniform(-1, 1, d)
    for _ in range(int(3 * (1 - bright)) + 1):               # a softer pick: fewer highs
        burst = 0.5 * (burst + np.roll(burst, 1))
    burst -= burst.mean()
    loss = 0.998 ** (f / 110.0)                               # high strings die out sooner
    y = np.zeros(n + 1)
    y[:d] = burst
    for i in range(d, n + 1):
        y[i] = loss * 0.5 * (y[i - d] + y[i - d - 1 if i > d else i - d])
    y = y[:n]
    return level * y / (np.max(np.abs(y)) + 1e-12)


def pickup(x, hz=4000.0):
    """a pickup's top end: two gentle one-pole low-passes"""
    a = 1 - np.exp(-2 * np.pi * hz / SR)
    for _ in range(2):
        y, s = np.empty_like(x), 0.0
        for i, v in enumerate(x):
            s += a * (v - s)
            y[i] = s
        x = y
    return x


def make(seconds=10.0, seed=1):
    rng = np.random.default_rng(seed)
    x = np.zeros(int(seconds * SR))

    def put(t, sig):
        i = int(t * SR)
        sig = sig[:len(x) - i]
        x[i:i + len(sig)] += sig
    e2, a2, g3, b3, e4 = 82.41, 110.0, 196.0, 246.94, 329.63
    put(0.2, pluck(e2, 1.5, 0.45, rng))                       # low notes, hard picks
    put(1.0, pluck(a2, 1.5, 0.45, rng))
    put(1.8, pluck(e4, 1.0, 0.12, rng, 0.8))                  # soft high notes
    put(2.3, pluck(659.26, 1.0, 0.10, rng, 0.8))
    for k, f in enumerate((e2, 123.47, 164.81, g3, b3, e4)):  # a strummed E minor chord
        put(3.0 + 0.012 * k, pluck(f, 2.5, 0.22, rng))
    for k, t in enumerate(np.arange(5.6, 7.2, 0.2)):          # fast single notes
        put(t, pluck((196.0, 220.0, 246.94, 293.66)[k % 4], 0.4, 0.3, rng))
    put(7.4, pluck(a2, max(0.1, seconds - 7.4), 0.5, rng))    # a held note ringing out
    x = pickup(x)
    x += 0.0005 * rng.standard_normal(len(x))                 # a little hiss, as a pickup has
    x *= 0.5 / np.max(np.abs(x))
    return x.astype(np.float32)


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("output")
    p.add_argument("--seconds", type=float, default=10.0)
    a = p.parse_args()
    import soundfile as sf
    sf.write(a.output, make(a.seconds), SR, subtype="FLOAT")


if __name__ == "__main__":
    main()
