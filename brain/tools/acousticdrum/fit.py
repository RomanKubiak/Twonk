#!/usr/bin/env python3
"""Fit the ACOUSTIC drum model (src/DRUMS/ACOUSTICDRUM) to recordings of a real kit.

Reads the Open Source Drum Kit (Real Music Media, public domain; brain/samples/kits/osdk, fetched by
samples/tools/build_packs.py) and writes src/CELLS/cell/AcousticDrums.inc: for each drum its modes
(frequency, decay, phase, level at a soft, a middle and a hard hit), the noise the modes leave
(sixteen bands, each a fast and a slow decay) and how far its pitch falls after a hit. No recorded
sample is in it: about 700 numbers a drum.

How: the pitch glide of a head is found by bending time until the spectrum is at its sharpest; the
modes are picked one after the other as the damped sinusoid that takes most out of three hits at
once (matching pursuit), their levels solved together (least squares) on fifteen hits, and the
noise bands are fitted to the envelopes of what is left.

    python3 fit.py KIT_DIR OUT.inc [WAV_DIR]
      WAV_DIR  also write each drum, recorded then modelled, soft / middle / hard, to listen to
"""
import glob
import multiprocessing as mp
import os
import re
import sys
import warnings
from concurrent.futures import ProcessPoolExecutor

import numpy as np
import scipy.io.wavfile as wavfile
import scipy.optimize as so
import scipy.signal as ss

RATE = 48000
MODES = 64
BANDS = 16
CENTRES = 250.0 * (15000.0 / 250.0) ** (np.arange(BANDS) / (BANDS - 1))
WIDTHS = CENTRES * 0.30          # each band's two-pole stages, Hz
LN1000 = 6.907755

# name, recordings, seconds looked at, glide?, longest t60, and the recordings the modes come from
DRUMS = [
    ("KICK", "kick/kick", 1.1, True, 3.0, None),
    ("SNARE", "snare/snare-top", 0.45, True, 0.8, "snare/snare-top-off"),
    ("SNARE OFF", "snare/snare-top-off", 0.5, True, 1.0, None),
    ("SIDESTICK", "sidestick/sidestick", 0.35, False, 0.6, None),
    ("RIMSHOT", "rimshot/rimshot", 0.45, False, 0.8, "snare/snare-top-off"),
    ("HIGH TOM", "toms/small-tom", 1.2, True, 3.0, None),
    ("MID TOM", "toms/medium-tom", 1.3, True, 3.0, None),
    ("FLOOR TOM", "toms/large-tom", 1.7, True, 4.0, None),
    ("CLOSED HAT", "hihat/closed-hihat/chh", 0.6, False, 1.0, None),
    ("OPEN HAT", "hihat/half-open-hihat/hohh", 2.2, False, 5.0, None),
    ("RIDE", "ride/ride-mid-in", 4.0, False, 12.0, None),
    ("RIDE BELL", "ride/ride-bell", 4.0, False, 12.0, None),
    ("CRASH", "crash/crash", 4.0, False, 10.0, None),
]


def files(kit, stem):
    rx = re.compile(re.escape(os.path.basename(stem)) + r"(\d+)\.wav$")
    found = [(int(m.group(1)), f) for f in glob.glob(os.path.join(kit, stem) + "*.wav") if (m := rx.match(os.path.basename(f)))]
    return [f for _, f in sorted(found)]


def load(path, seconds):
    """Mono at RATE from the hit on, its peak at 1; and the peak it had."""
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        rate, d = wavfile.read(path)
    x = d.astype(float).mean(axis=1) / 2.0 ** 31
    x = ss.resample_poly(x, RATE, rate)
    peak = np.abs(x).max()
    at = max(0, int(np.argmax(np.abs(x) > 0.03 * peak)) - 8)
    x = x[at:at + int(seconds * RATE)]
    x = np.pad(x, (0, int(seconds * RATE) - len(x)))
    return x / peak, peak


def bend_time(x, b, tau, rate=RATE):
    """x with a pitch that starts (1 + b) up and falls by tau, made constant."""
    t = np.arange(len(x)) / rate
    return np.interp(t, t + b * tau * (1 - np.exp(-t / tau)), x)


def glide(x):
    """(b, tau) that make the spectrum of x sharpest."""
    low = ss.resample_poly(x, 1, 12)
    rate = RATE / 12
    low = ss.sosfilt(ss.butter(2, [35, 900], "band", fs=rate, output="sos"), low)
    t = np.arange(len(low)) / rate
    fade = np.exp(-t / 0.5)
    power = (low * fade) ** 2

    def sharp(p):
        b, tau = p
        if not (0 <= b < 0.4 and 0.02 < tau < 0.3):
            return 0.0
        y = np.abs(np.fft.rfft(bend_time(low, b, tau, rate) * fade, 8 * len(low))) ** 2
        longer = (power * (1 + b * np.exp(-t / tau))).sum() / power.sum()    # a stretched sound is sharper anyway
        return -(y ** 2).sum() / y.sum() ** 2 / longer
    best = min(((sharp((b, tau)), b, tau) for b in np.linspace(0, 0.3, 16) for tau in (0.025, 0.035, 0.05, 0.08, 0.12, 0.2)))
    r = so.minimize(sharp, best[1:], method="Nelder-Mead", options={"maxiter": 60})
    return max(0.0, float(r.x[0])), float(np.clip(r.x[1], 0.02, 0.3))


def pick_modes(signals, longest, count, start=None, tilt=0.7):
    """[(f, d)] of the damped sinusoids that take most out of the signals together."""
    n = len(signals[0])
    t = np.arange(n) / RATE
    size = 1 << int(np.ceil(np.log2(n)))
    freq = np.fft.rfftfreq(size, 1 / RATE)
    weight = np.where((freq > 28) & (freq < 14000), np.clip(freq / 200, 0.3, 40) ** tilt, 0)
    grid = LN1000 / np.geomspace(0.03, longest, 12)
    left = [x.copy() for x in signals]
    found = []
    deaf = np.zeros(len(freq), bool)       # where nothing more is to be had

    def energy(p, xs):
        f, d = p
        if f < 25 or not LN1000 / longest * 0.8 < d < LN1000 / 0.015:
            return 0.0
        m = min(n, int(9 / d * RATE) + 1)      # past -78 dB nothing is left of it
        atom = np.exp((-d - 2j * np.pi * f) * t[:m])
        return -sum(abs(np.dot(x[:m], atom)) ** 2 for x in xs) / (np.exp(-2 * d * t[:m]).sum())

    def refine(f, d, xs):
        r = so.minimize(lambda p: energy((f + p[0], d * np.exp(p[1])), xs), (0, 0), method="Nelder-Mead",
                        options={"maxiter": 50, "initial_simplex": [(0, 0), (0.3 * d / 6.28 + 0.2, 0), (0, 0.3)]})
        return f + r.x[0], d * np.exp(r.x[1])

    def subtract(xs, modes):
        """what is left of the signals without the modes, all solved together"""
        a, inverse = basis(modes, n)
        return [x - a @ (inverse @ (a.T @ x)) for x in xs]

    if start is not None:       # given modes: moved to where these signals have them
        for f, d in start:
            g, e = refine(f, d, signals)
            found.append((g, e) if abs(g - f) < 0.03 * f else (f, d))
        return found
    while len(found) < count:
        score = np.zeros((len(grid), len(freq)))
        for k, d in enumerate(grid):
            decay = np.exp(-d * t)
            norm = (decay ** 2).sum()
            for x in left:
                score[k] += np.abs(np.fft.rfft(x * decay, size)) ** 2 / norm
        score *= np.where(deaf, 0, weight)
        best = score.max(axis=0)
        taken = 0
        for i in np.argsort(-best)[:4000]:    # a few a round, far apart from each other
            f, d = freq[i], grid[score[:, i].argmax()]
            if taken and best[i] < 0.25 * top:
                break
            if any(abs(f - g) < max(0.06 * f, 3 * (d + e) / 6.28) for g, e in found[len(found) - taken:]):
                continue
            if taken == 0:
                top = best[i]
            f, d = refine(f, d, left)
            if any(abs(f - g) < 0.35 * (d + e) / 6.28 + 0.3 for g, e in found):     # a twin: no mode of its own
                deaf |= np.abs(freq - f) < 0.35 * d / 6.28 + 0.5
                continue
            found.append((f, d))
            taken += 1
            if taken == 6 or len(found) == count:
                break
        left = subtract(signals, found)
    return found


def basis(modes, n):
    t = np.arange(n) / RATE
    a = np.empty((n, 2 * len(modes)))
    for k, (f, d) in enumerate(modes):
        e = np.exp(-d * t)
        a[:, 2 * k] = e * np.cos(2 * np.pi * f * t)
        a[:, 2 * k + 1] = e * np.sin(2 * np.pi * f * t)
    g = a.T @ a
    return a, np.linalg.inv(g + np.diag(np.diag(g)) * 2e-2)     # a ridge: near twins do not grow against each other


def band_response(freq):
    """Power response of each synthesised noise band (two complex one-pole stages), its total 1."""
    out = np.empty((BANDS, len(freq)))
    for i in range(BANDS):
        r = np.exp(-np.pi * WIDTHS[i] / RATE)
        z = np.exp(2j * np.pi * (freq - CENTRES[i]) / RATE)
        h = np.abs(1 / (1 - r / z)) ** 4
        out[i] = h
    return out / out.sum(axis=1, keepdims=True)


PADDED = 4096            # the frames' FFT: fine enough that every band has bins of its own


def frames_of(x, frame):
    """The power spectra of frames a quarter apart, and their middles in seconds."""
    w = np.hanning(frame)
    idx = np.arange(0, len(x) - frame, frame // 4)
    p = np.abs(np.fft.rfft(x[idx[:, None] + np.arange(frame)] * w, PADDED, axis=1)) ** 2 / (w ** 2).sum() / (PADDED / 2)
    return (idx + frame / 2) / RATE, p    # white noise of variance v: v in all over the bins


def fit_noise(residuals, longest):
    """Per layer and band the amplitudes of a fast and a slow decay; the two t60s per band."""
    frame = 256 if longest < 5 else 1024
    freq = np.fft.rfftfreq(PADDED, 1 / RATE)
    edges = np.concatenate([[125], np.sqrt(CENTRES[1:] * CENTRES[:-1]), [19000]])
    power = []
    for layer in residuals:
        ps = [frames_of(x, frame) for x in layer]
        times = ps[0][0]
        each = [[p[:, (freq >= lo) & (freq < hi)].sum(axis=1) for lo, hi in zip(edges, edges[1:])] for _, p in ps]
        power.append(np.exp(np.mean(np.log(np.array(each) + 1e-14), axis=0)))
    grid = np.geomspace(0.012, longest, 14)
    slow = np.zeros((len(power), BANDS))
    fast = np.zeros((len(power), BANDS))
    t60s = np.zeros((BANDS, 2))
    step = np.unique(np.geomspace(1, len(times), 90).astype(int)) - 1
    for j in range(BANDS):
        best = (1e99,)
        for a in range(len(grid)):
            for b in range(a + 1, len(grid)):
                m = np.exp(-2 * LN1000 * times[step][:, None] / grid[[a, b]])
                err, cs = 0.0, []
                for p in power:
                    y = p[j][step]
                    floor = min(1.5 * np.median(p[j][-60:]), 2e-4 * p[j].max()) + 1e-12   # a cymbal still rings at the end
                    keep = y > 2 * floor
                    keep[:4] = True
                    y = np.maximum(y, floor)
                    w = 1 / np.sqrt(y)       # between plain and relative error
                    c, _ = so.nnls(m[keep] * w[keep, None] ** 2, np.ones(keep.sum()))
                    err += np.mean(np.log((m[keep] @ c + floor) / (y[keep] + floor)) ** 2)
                    cs.append(c)
                if err < best[0]:
                    best = (err, grid[a], grid[b], cs)
        t60s[j] = best[1:3]
        for layer, c in enumerate(best[3]):
            fast[layer, j], slow[layer, j] = c
    # what each band leaks into the others, taken out
    r = band_response(freq)
    window = np.abs(np.fft.fft(np.hanning(frame), PADDED)) ** 2       # and what the frame's window smears
    window = np.concatenate([window[-400:], window[:401]]) / window.sum()
    r = np.array([np.convolve(row, window, "same") for row in r])
    leak = np.array([[r[i, (freq >= lo) & (freq < hi)].sum() for i in range(BANDS)] for lo, hi in zip(edges, edges[1:])])
    for table in (fast, slow):
        for layer in range(len(power)):
            scale = table[layer] + 1e-3 * table[layer].max() + 1e-15
            table[layer] = so.nnls(leak / scale[:, None], table[layer] / scale)[0]
    return np.sqrt(fast), np.sqrt(slow), t60s


def noise_band(i, n, rng):
    r = np.exp(-np.pi * WIDTHS[i] / RATE)
    p = r * np.exp(2j * np.pi * CENTRES[i] / RATE)
    y = ss.lfilter([1], np.poly([p, p]), rng.standard_normal(n + 4000) + 0j)[4000:].real
    return y / y.std()


def synth(drum, layer, n, seed=1):
    """The model as the cell makes it, at one of the three layers."""
    rng = np.random.default_rng(seed)
    t = np.arange(n) / RATE
    b, tau = drum["bend"][layer], drum["tau"]
    u = t + b * tau * (1 - np.exp(-t / tau))
    out = np.zeros(n)
    for f, t60, phase, *levels in drum["modes"]:
        out += levels[layer] * np.exp(-LN1000 * t / t60) * np.cos(2 * np.pi * f * u + phase)
    for i in range(BANDS):
        env = drum["fast"][layer, i] * np.exp(-LN1000 * t / drum["t60s"][i, 0])
        env = np.hypot(env, drum["slow"][layer, i] * np.exp(-LN1000 * t / drum["t60s"][i, 1]))
        out += env * noise_band(i, n, rng)
    return out


def picture(x):
    """Third-octave levels over time, dB, 50 dB deep."""
    p = np.abs(ss.stft(x, RATE, nperseg=1024, noverlap=768)[2]) ** 2
    f = np.fft.rfftfreq(1024, 1 / RATE)
    e = np.geomspace(60, 16000, 25)
    b = np.array([p[(f >= lo) & (f < max(hi, lo + 47))].sum(axis=0) for lo, hi in zip(e, e[1:])])
    return 10 * np.log10(np.maximum(b, b.max() * 1e-5))


def trim_noise(drum, straight, longest):
    """The noise bands' levels set by ear, so to say: what the model plays against the recordings, early and late."""
    frame = 256 if longest < 5 else 1024
    freq = np.fft.rfftfreq(PADDED, 1 / RATE)
    edges = np.concatenate([[125], np.sqrt(CENTRES[1:] * CENTRES[:-1]), [19000]])
    still = dict(drum, bend=[0.0] * 3)      # the recordings have had their glide taken out

    def bands(x):
        times, p = frames_of(x, frame)
        return times, np.array([p[:, (freq >= lo) & (freq < hi)].sum(axis=1) for lo, hi in zip(edges, edges[1:])])
    for _ in range(3):
        for k, layer in enumerate(straight):
            target = np.exp(np.mean([np.log(bands(x)[1] + 1e-14) for x in layer], axis=0))   # one odd hit counts little
            times, now = bands(synth(still, k, len(layer[0]), seed=_ + 2))
            for i in range(BANDS):
                quick, slow = drum["t60s"][i]
                level = np.maximum(target[i], 1e-12)
                floor = min(2 * np.median(target[i][-60:]), 1e-4 * level.max())
                heard = level > 2 * floor
                early = heard & (times < 0.35 * quick + frame / RATE)
                late = heard & (times > 0.6 * quick) & (times < 0.6 * slow + frame / RATE)
                for part, when in (("fast", early), ("slow", late)):
                    if when.sum() > 3:
                        off = np.mean(np.log(level[when] / np.maximum(now[i][when], 1e-12)))
                        drum[part][k, i] *= np.clip(np.exp(0.5 * off), 0.6, 1.7)


def fit(job):
    kit, (name, stem, seconds, glides, longest, source) = job
    hits = sorted((load(f, seconds) for f in files(kit, stem)), key=lambda h: h[1])
    n = len(hits)
    layers = []
    for q in (0.12, 0.5, 0.9):
        at = int(np.clip(round(q * (n - 1)) - 2, 0, n - 5))
        layers.append(hits[at:at + 5])
    bends = [[glide(x) if glides else (0.0, 0.1) for x, _ in layer] for layer in layers]
    straight = [[bend_time(x, *b) for (x, _), b in zip(layer, bs)] for layer, bs in zip(layers, bends)]
    if source:
        theirs = sorted((load(f, seconds) for f in files(kit, source)), key=lambda h: h[1])
        theirs = [theirs[int(q * (len(theirs) - 1))][0] for q in (0.12, 0.5, 0.9)]
        theirs = [bend_time(x, *glide(x)) for x in theirs]
        modes = pick_modes([s[2] for s in straight], longest, MODES, pick_modes(theirs, longest, MODES))
    else:
        modes = pick_modes([s[2] for s in straight], longest, MODES, tilt=0.7 if longest < 5 else 0.25)   # a cymbal's top is the noise's
    a, inverse = basis(modes, len(straight[0][0]))
    levels, phases, residuals = [], None, []
    for layer in straight:
        c = np.array([(inverse @ (a.T @ x)) for x in layer])
        residuals.append([x - a @ k for x, k in zip(layer, c)])
        z = c[:, 0::2] - 1j * c[:, 1::2]          # cos(wt + phase) times |z|
        levels.append(np.median(np.abs(z), axis=0))
        phases = np.angle(z[2])                    # the last: the hard layer's middle hit
    fast, slow, t60s = fit_noise(residuals, longest)
    b = [float(np.median([p[0] for p in bs])) for bs in bends]
    tau = float(np.median([p[1] for p in bends[2]]))
    order = np.argsort([f for f, _ in modes])
    drum = {
        "name": name, "bend": b, "tau": tau,
        "modes": [(modes[k][0], LN1000 / modes[k][1], phases[k], *(lv[k] for lv in levels)) for k in order],
        "fast": fast, "slow": slow, "t60s": t60s, "peaks": [layer[2][1] for layer in layers],
    }
    trim_noise(drum, straight, longest)
    wav, report = [], []
    for k, layer in enumerate(layers):
        x = layer[2][0]
        y = synth(drum, k, len(x))
        p = picture(x)
        ours = np.sqrt(np.mean((p - picture(y)) ** 2))
        other = np.mean([np.sqrt(np.mean((p - picture(z)) ** 2)) for z, _ in (layer[1], layer[3])])
        kept = 1 - np.mean(residuals[k][2] ** 2) / np.mean(x ** 2)
        report.append(f"{ours:.1f}/{other:.1f} dB pk {np.abs(y).max():.2f} modes {100 * kept:.0f}%")
        wav += [x, np.zeros(RATE // 5), y, np.zeros(RATE // 3)]
    text = f"{name:11s} bend {b[0]:.3f} {b[1]:.3f} {b[2]:.3f} tau {tau:.3f} | " + " | ".join(report)
    return drum, np.concatenate(wav), text


def main():
    kit, out = sys.argv[1:3]
    wavs = sys.argv[3] if len(sys.argv) > 3 else None
    with ProcessPoolExecutor(7, mp_context=mp.get_context("fork")) as pool:
        done = []
        for drum, wav, text in pool.map(fit, [(kit, d) for d in DRUMS]):
            print(text, flush=True)
            done.append(drum)
            if wavs:
                os.makedirs(wavs, exist_ok=True)
                wavfile.write(os.path.join(wavs, drum["name"].lower().replace(" ", "-") + ".wav"), RATE,
                              (np.clip(0.8 * wav, -1, 1) * 32767).astype(np.int16))

    def row(values, digits=4):
        return ", ".join(f"{v:.{digits}g}f" if re.search(r"[.e]", f"{v:.{digits}g}") else f"{v:.{digits}g}.0f" for v in values)
    with open(out, "w") as f:
        f.write("// Written by tools/acousticdrum/fit.py from the Open Source Drum Kit (Real Music Media, public\n"
                "// domain). Do not edit: the drums in cell/AcousticDrums.hpp's order.\n")
        for d in done:
            f.write(f"{{\"{d['name']}\", {{{row(d['bend'], 3)}}}, {row([d['tau']], 3)},\n    {{\n")
            for m in d["modes"]:
                f.write(f"        {{{row([m[0]], 6)}, {row(m[1:3])}, {{{row(m[3:], 3)}}}}},\n")
            f.write("    },\n    {\n")
            for i in range(BANDS):
                f.write(f"        {{{row([CENTRES[i]], 5)}, {row(d['t60s'][i], 3)}, {{{row(d['fast'][:, i], 3)}}}, {{{row(d['slow'][:, i], 3)}}}}},\n")
            f.write("    }},\n")


if __name__ == "__main__":
    main()
