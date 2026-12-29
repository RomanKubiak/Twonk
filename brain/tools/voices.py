#!/usr/bin/env python3
"""Makes the ACID LAMA's singers from recordings: brain/src/ACID/LAMA/voices/<name>.voice (scripture/brain/cells/lama.md).

    tools/voices.py sung  OUT VOWEL=FILE[,FILE...] ...      a voice that sings: vowels a e i o u, several notes of each
    tools/voices.py rough OUT VOWEL=FILE[,FILE...] ...      one that growls or screams: a, and i and u if there are any

One person, dry, straight tones. Needs numpy and scipy. What is kept is no recording but, for each vowel, the spectrum's
envelope (sung: at a low, a middle and a high part of the range, and the breath's), how it wavers over a few seconds,
and for a rough voice its texture with the vowel taken out.
"""
import struct
import sys
import warnings
from math import gcd

import numpy as np
import scipy.io.wavfile
import scipy.ndimage
import scipy.signal

RATE, BANDS, ZONES, FRAMES = 48000, 64, 3, 200
VOWELS = 'uoaei'   # OOH, OH, AH, EH, EE: the order VOWEL goes through


def band_hz():   # evenly spaced as the ear has it, 60 Hz to 20 kHz
    erb = lambda f: 21.4 * np.log10(1 + 0.00437 * f)
    return (10 ** (np.linspace(erb(60), erb(20000), BANDS) / 21.4) - 1) / 0.00437


HZ = band_hz()


def load(path):
    with warnings.catch_warnings():
        warnings.simplefilter('ignore')
        rate, x = scipy.io.wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == 'i' else 1.0)
    if x.ndim > 1:
        x = x[:, 0]
    if rate != RATE:
        g = gcd(rate, RATE)
        x = scipy.signal.resample_poly(x, RATE // g, rate // g)
    return scipy.signal.sosfilt(scipy.signal.butter(2, 50, 'high', fs=RATE, output='sos'), x)


def pitches(x, low=65.0, high=1100.0, hop=480, size=2400):
    """Each hop's pitch in hertz, how clear it is, how loud it is."""
    out = []
    lags = np.arange(int(RATE / high), int(RATE / low))
    for at in range(0, len(x) - 2 * size, hop):
        a = x[at:at + 2 * size]
        n = 8192
        f = np.fft.rfft(a[:size], n)
        g = np.fft.rfft(a, n)
        c = np.fft.irfft(np.conj(f) * g, n)[lags]
        e = np.cumsum(np.concatenate([[0], a * a]))
        own = e[size] + 1e-9
        c = c / np.sqrt(own * (e[lags + size] - e[lags] + 1e-9))
        best = c.max()
        peaks = np.flatnonzero((c[1:-1] >= c[:-2]) & (c[1:-1] >= c[2:]) & (c[1:-1] > 0.92 * best)) + 1
        k = peaks[0] if len(peaks) else int(c.argmax())
        lag = float(lags[k])
        if 0 < k < len(c) - 1:
            u, v, w = c[k - 1], c[k], c[k + 1]
            lag += 0.5 * (u - w) / (u - 2 * v + w - 1e-12)
        out.append((RATE / lag, best, np.sqrt(own / size)))
    return np.array(out).reshape(-1, 3)


def harmonics(x, at, hz):
    """The partials round sample @at: their pitch, dB, and the dB of what lies between them."""
    n = int(6 * RATE / hz)
    if at + n > len(x):
        return None
    w = np.blackman(n)
    size = 32768
    s = np.abs(np.fft.rfft(x[at:at + n] * w, size)) * 2 / w.sum()
    count = int(min(20000, RATE / 2 - hz) / hz)
    k = np.arange(1, count + 1)
    bins = k * hz * size / RATE
    reach = max(1, int(0.18 * hz * size / RATE))
    level = np.array([s[max(0, int(b) - reach):int(b) + reach + 1].max() for b in bins])
    half = (k + 0.5) * hz * size / RATE
    thin = max(1, int(0.06 * hz * size / RATE))
    # between two partials, as the density a partial's window would read
    noise = np.array([np.sqrt(np.mean(s[max(0, int(b) - thin):int(b) + thin + 1] ** 2)) if b < len(s) - thin else 1e-7 for b in half])
    noise *= w.sum() / np.sqrt((w * w).sum()) / np.sqrt(RATE)   # amplitude per root hertz
    return k * hz, 20 * np.log10(level + 1e-7), 20 * np.log10(noise + 1e-9)


def onto_bands(hz, db):
    """Scattered points as one smooth curve over the bands: the middle of those near each, gaps drawn across."""
    where = np.interp(hz, HZ, np.arange(BANDS))
    out = np.full(BANDS, np.nan)
    for b in range(BANDS):
        near = np.abs(where - b) < 0.75
        if near.sum() >= 2:
            out[b] = np.median(db[near])
    good = np.flatnonzero(~np.isnan(out))
    out = np.interp(np.arange(BANDS), good, out[good])
    return scipy.ndimage.gaussian_filter1d(out, 0.6, mode='nearest')


def sung(files):
    points, tracks = {}, {}
    for v in VOWELS:
        rows, best = [], None
        for path in files[v]:
            x = load(path)
            p = pitches(x)
            loud = p[:, 2] > 0.18 * np.percentile(p[:, 2], 95)
            semis = 12 * np.log2(p[:, 0] / 440) + 69
            still = np.abs(semis - scipy.ndimage.median_filter(semis, 9)) < 0.4
            fine = loud & still & (p[:, 1] > 0.93)
            for i in np.flatnonzero(fine)[::2]:
                h = harmonics(x, i * 480, p[i, 0])
                if h is None:
                    continue
                power = 10 * np.log10(np.sum(10 ** (h[1] / 10)))
                rows.append((semis[i], h[0], h[1] - power, h[2] - power))
            # the longest still note, for how the voice wavers
            run = best_run(fine & (np.abs(np.gradient(scipy.ndimage.gaussian_filter1d(semis, 3))) < 0.12))
            if run and (best is None or run[1] - run[0] > best[1][1] - best[1][0]):
                best = (x, run, p, semis)
        points[v], tracks[v] = rows, best
    notes = np.concatenate([[r[0] for r in points[v]] for v in VOWELS])
    centres = np.percentile(notes, [15, 50, 85])
    env = np.zeros((ZONES, len(VOWELS), BANDS))
    air = np.zeros_like(env)
    for z in range(ZONES):
        for vi, v in enumerate(VOWELS):
            reach = 3.0
            while True:
                near = [r for r in points[v] if abs(r[0] - centres[z]) < reach]
                if len(near) >= 30 or reach > 40:
                    break
                reach += 1.0
            hz, db, noise = (np.concatenate([r[i] for r in near]) for i in (1, 2, 3))
            env[z, vi] = onto_bands(hz, db)
            air[z, vi] = onto_bands(hz + hz.min() * 0.5, noise)
    # the wavering, of the vowel held longest
    x, (a, b), p, semis = max((t for t in tracks.values() if t), key=lambda t: t[1][1] - t[1][0])
    shimmer, cents, level = [], [], []
    for i in range(a, b):
        h = harmonics(x, i * 480, p[i, 0])
        if h is None:
            break
        shimmer.append(onto_bands(h[0], h[1]))
        cents.append(semis[i] * 100)
        level.append(20 * np.log10(p[i, 2]))
    track = waver(np.array(shimmer), np.array(cents), np.array(level))
    print(f'  notes {notes.min():.0f} to {notes.max():.0f}, zones at {np.round(centres, 1)}, {len(notes)} frames; wavers over {(b - a) / 100:.1f} s')
    return centres, env, air, track, np.zeros(0)


def best_run(good):
    edges = np.flatnonzero(np.diff(np.concatenate([[0], good.astype(int), [0]])))
    runs = list(zip(edges[::2], edges[1::2]))
    return max(runs, key=lambda r: r[1] - r[0]) if runs else None


def waver(bands, cents, level):
    """FRAMES hundredths of a second that loop: what each band, the pitch and the level do beside their mean."""
    def still(y):   # without its slow drift, and there and back so that the end meets the start
        y = np.atleast_2d(y.T).T
        y = y - scipy.ndimage.gaussian_filter1d(y, 40, axis=0, mode='nearest')
        half = FRAMES // 2
        while len(y) < half + 1:
            y = np.concatenate([y, y[::-1]])
        from_ = (len(y) - half) // 2
        y = y[from_:from_ + half]
        return np.concatenate([y, y[::-1]])
    b = scipy.ndimage.gaussian_filter1d(scipy.ndimage.gaussian_filter1d(bands, 1.5, axis=0), 1.0, axis=1)
    return np.clip(still(b), -6, 6), np.clip(still(cents)[:, 0], -40, 40), np.clip(still(level)[:, 0], -6, 6)


def spectrum(x):
    """A stretch's mean spectrum over the bands, dB per root hertz."""
    f, p = scipy.signal.welch(x, RATE, nperseg=2048)
    keep = (f > 45) & (f < 21000)
    return onto_bands(f[keep], 10 * np.log10(p[keep] + 1e-16))


def loudest(x, seconds):
    """The evenest stretch of up to @seconds out of the longest one with no pause in it."""
    hop = 480
    e = 20 * np.log10(np.sqrt(np.convolve(x * x, np.ones(2400) / 2400, 'same')[::hop]) + 1e-6)
    a, b = best_run(scipy.ndimage.minimum_filter1d(e, 9) > np.percentile(e, 90) - 9)
    n = min(int(seconds * 100), b - a)
    at = min(range(a, b - n + 1), key=lambda i: e[i:i + n].std())
    return x[at * hop:(at + n) * hop]


def rough(files):
    env = {v: np.mean([spectrum(loudest(load(f), 1.5)) for f in files[v]], axis=0) for v in VOWELS if v in files}
    env = {v: e - e.max() for v, e in env.items()}
    env.setdefault('i', env['a']), env.setdefault('u', env['a'])
    env.setdefault('o', 0.5 * (env['a'] + env['u'])), env.setdefault('e', 0.5 * (env['a'] + env['i']))
    whole = max((loudest(load(f), 3.0) for f in files['a']), key=len)
    # its texture: the spectrum over the mean one, the slow level evened out
    own = spectrum(whole)
    size, hop = 1024, 256
    f, t, s = scipy.signal.stft(whole, RATE, 'hann', size, size - hop)
    s /= 10 ** (np.interp(f, HZ, own) / 20)[:, None]
    s[f < 50] = 0
    s[f > 20500] = 0
    _, y = scipy.signal.istft(s, RATE, 'hann', size, size - hop)
    y = y[size:len(whole) - size]   # its ends are the window's
    slow = np.sqrt(scipy.ndimage.gaussian_filter1d(y * y, 0.12 * RATE, mode='reflect')) + 1e-9
    y = y / slow
    fade = int(0.08 * RATE)
    ramp = np.sin(np.linspace(0, np.pi / 2, fade))
    loop = y[:-fade].copy()
    loop[:fade] = loop[:fade] * ramp + y[-fade:] * ramp[::-1]
    loop /= np.sqrt(np.mean(loop ** 2))
    e = np.stack([env[v] for v in VOWELS])
    p = pitches(whole)
    levels = 10 * np.log10(np.mean(loop[:len(loop) // 4800 * 4800].reshape(-1, 4800) ** 2, axis=1))
    print(f'  texture {len(loop) / RATE:.1f} s, crest {np.abs(loop).max():.1f}, a pitch of {np.median(p[:, 0]):.0f} Hz, {np.median(p[:, 1]):.2f} clear, tenths of a second within {levels.min():+.1f} and {levels.max():+.1f} dB')
    none = (np.zeros((FRAMES, BANDS)), np.zeros(FRAMES), np.zeros(FRAMES))
    return np.array([48.0, 60.0, 72.0]), np.stack([e] * ZONES), np.stack([e - 20] * ZONES), none, loop


def write(path, voice):
    centres, env, air, (bands, cents, level), texture = voice
    with open(path, 'wb') as f:
        f.write(struct.pack('<4s5I', b'TWV1', BANDS, ZONES, len(VOWELS), FRAMES, len(texture)))
        f.write(centres.astype('<f4').tobytes())
        for e in (env, air):
            f.write(np.clip(np.round(e * 100), -32000, 32000).astype('<i2').tobytes())        # hundredths of a dB
        for e, by in ((bands, 20), (cents, 3), (level, 20)):
            f.write(np.clip(np.round(e * by), -127, 127).astype('i1').tobytes())
        f.write(np.clip(np.round(texture * 2900), -32767, 32767).astype('<i2').tobytes())
        print(f'  {path}: {f.tell() / 1000:.0f} kB')


def main():
    if len(sys.argv) < 4 or sys.argv[1] not in ('sung', 'rough'):
        sys.exit(__doc__)
    files = {k: v.split(',') for k, v in (a.split('=', 1) for a in sys.argv[3:])}
    if missing := [v for v in (VOWELS if sys.argv[1] == 'sung' else 'a') if v not in files]:
        sys.exit('no recording of ' + ', '.join(missing))
    write(sys.argv[2], (sung if sys.argv[1] == 'sung' else rough)(files))


if __name__ == '__main__':
    main()
