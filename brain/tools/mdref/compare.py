#!/usr/bin/env python3
"""How far our drums are from the recordings: compare.py <mdref's folder> <render's folder> name...

wave   energy of the difference against the recording's, after lining the two up (noise and long slides spoil it)
bands  mean difference of the level in 18 bands and 6 ms steps, weighted by loudness: closer to what is heard
"""
import sys
import numpy as np

EDGES = np.geomspace(4, 450, 15).astype(int)
BANDS = [(1, 2), (2, 3), (3, 4)] + [(a, max(b, a + 1)) for a, b in zip(EDGES, [*EDGES[1:], 500])]


def levels(x, size=1024, step=256):
    frames = [np.abs(np.fft.rfft(x[i:i + size] * np.hanning(size))) ** 2 for i in range(0, len(x) - size, step)]
    return np.array([[f[a:b].sum() for a, b in BANDS] for f in frames])


def compare(real, ours, length=30000):
    start = int(np.argmax(np.abs(real) > 0.0015))
    ours = np.concatenate([np.zeros(6), ours])
    n = min(9000, len(ours), len(real) - start - 8)
    shift = min((s for s in range(-14, 1) if start + s >= 0),
                key=lambda s: np.sum((real[start + s:start + s + n] - ours[:n]) ** 2))
    real = real[start + shift:][:length]
    n = min(len(real), len(ours))
    real, ours = real[:n], ours[:n]
    wave = 10 * np.log10(np.sum((real - ours) ** 2) / np.sum(real ** 2) + 1e-12)
    a, b = levels(real), levels(ours)
    floor, weight = a.max() * 1e-5, (a + b) ** 0.25
    return wave, np.sum(np.abs(10 * np.log10((a + floor) / (b + floor))) * weight) / weight.sum()


if __name__ == '__main__':
    total = []
    for name in sys.argv[3:]:
        real = np.fromfile(f'{sys.argv[1]}/{name}.f32', '<f4').astype(float)[::2]
        ours = np.fromfile(f'{sys.argv[2]}/{name}.f32', '<f4').astype(float)
        wave, bands = compare(real, ours)
        total.append(bands)
        print(f'{name:12s} wave {wave:6.1f} dB   bands {bands:5.2f} dB')
    print(f'mean of the bands {np.mean(total):.2f} dB')
