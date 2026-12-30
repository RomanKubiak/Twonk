#!/usr/bin/env python3
"""MACHINA's kits (src/DRUMS/MACHINA/kits.lua), played by its own drums: how loud, bright, long and high each track is.

    python3 tools/mdref/kits.py [KIT ...]      from brain/; needs g++, lua and numpy

A line a track: the drum, its peak in dB and its loudness (the loudest 100 ms, bass and extreme highs counting less) beside the
same track of the first kit, its middle frequency, how long until 40 dB down, and the pitch it settles on. "!" marks a track more
than 6.5 dB louder or 12 dB softer than the first kit's, over full scale, or shorter than 3 ms."""
import os, re, subprocess, sys, tempfile
import numpy as np

here = os.path.dirname(os.path.abspath(__file__))
machina = os.path.join(here, '../../src/DRUMS/MACHINA')
RATE = 44100
EFFECTS = 'amd amf eqf eqg fltf fltw fltq srr dist vol'.split()
GAIN = 1.4   # Describe.hpp: outputGain


def kits():
    """Every kit as sixteen (drum's name, knobs, effects, pan), as the panel loads them."""
    panel = open(os.path.join(machina, 'panel.lua')).read()
    drums = panel[panel.index('local drums = {'):panel.index('for _, d in ipairs(drums)')]
    first = re.findall(r'\{(\d+), \{([\d, ]+)\}, (-?\d+)\}', open(os.path.join(machina, 'Describe.hpp')).read())
    names = re.findall(r'\{(\d+), "([^"]+)"', open(os.path.join(machina, 'Models.hpp')).read())
    lua = drums + open(os.path.join(machina, 'kits.lua')).read() + '''
        local start = {} for _, d in ipairs(drums) do start[d[1]] = d[3] end
        for n = 2, #kits do
          assert(#kits[n] == 17, kits[n][1] .. " has " .. #kits[n] - 1 .. " tracks")
          print("kit", kits[n][1])
          for t = 1, 16 do
            local k = kits[n][t + 1]
            assert(start[k[1]], k[1])
            io.write(k[1], "|")
            for i = 1, 8 do io.write((k[2] and k[2][i] or start[k[1]][i] or 0), " ") end
            io.write("|") for id, v in pairs(k[3] or {}) do io.write(id, "=", v, " ") end
            print()
          end
        end'''
    out = subprocess.run(['lua', '-'], input=lua, capture_output=True, text=True)
    if out.returncode: sys.exit(out.stderr)
    all_ = [('TRX ROOM', [(names[int(m)][1], [int(x) for x in k.split(',')], {}, int(p)) for m, k, p in first])]
    for line in out.stdout.splitlines():
        if line.startswith('kit\t'): all_.append((line[4:], [])); continue
        drum, knobs, fx = line.split('|')
        fx = {a: int(b) for a, b in (x.split('=') for x in fx.split())}
        all_[-1][1].append((drum, [int(x) for x in knobs.split()], fx, fx.pop('pan', 0)))
    return all_, {n: int(m) for m, n in names}


def render(all_, number, where):
    program = os.path.join(where, 'render')
    subprocess.run(['g++', '-O2', '-std=c++20', '-I', machina, os.path.join(here, 'render.cpp'), '-o', program], check=True)
    plain = dict(amd=0, amf=0, eqf=64, eqg=64, fltf=0, fltw=127, fltq=0, srr=0, dist=0, vol=127)
    jobs = ''
    for n, (_, tracks) in enumerate(all_):
        for t, (drum, knobs, fx, _) in enumerate(tracks):
            assert not set(fx) - set(plain), fx
            values = knobs + [{**plain, **fx}[e] for e in EFFECTS]
            assert all(0 <= v <= 127 for v in values), (n, t, values)
            jobs += f'{n}_{t} {number[drum]} 3 ' + ' '.join(f'p{i}={v}' for i, v in enumerate(values)) + '\n'
    subprocess.run([program, where], input=jobs, text=True, check=True)
    return [[np.fromfile(f'{where}/{n}_{t}.f32', np.float32) * GAIN for t in range(16)] for n in range(len(all_))]


def measure(x):
    """Peak dB, loudness dB, middle frequency Hz, ms until 40 dB down, pitch Hz (0: none to speak of)."""
    peak = 20 * np.log10(np.abs(x).max() + 1e-9)
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    a = 12194**2 * f**4 / ((f**2 + 20.6**2) * np.sqrt((f**2 + 107.7**2) * (f**2 + 737.9**2)) * (f**2 + 12194**2) + 1e-30)
    X = np.fft.rfft(x)
    y = np.fft.irfft(X * np.sqrt(a * 1.26), len(x))   # half of the A curve: a drum is louder than a tone's curve has it
    n = RATE // 10
    s = np.concatenate([[0], np.cumsum(y.astype(np.float64)**2)])
    loud = 10 * np.log10((s[n:] - s[:-n]).max() / n + 1e-12)
    P = np.abs(X)**2
    half = f[np.searchsorted(np.cumsum(P), P.sum() / 2)]
    w = 441
    e = np.sqrt(np.mean(x[:len(x) // w * w].reshape(-1, w).astype(np.float64)**2, 1))
    long = (np.nonzero(e > e.max() * 0.01)[0][-1] + 1) * 10.0
    at = int(e.argmax()) * w + 2205
    z = x[at:at + 8192] * np.hanning(len(x[at:at + 8192]))
    Z = np.abs(np.fft.rfft(z, 65536))
    pitch = Z.argmax() * RATE / 65536 if Z.max() > 12 * np.sqrt(np.mean(Z**2)) else 0
    return peak, loud, half, long, pitch


if __name__ == '__main__':
    all_, number = kits()
    with tempfile.TemporaryDirectory() as where:
        sound = render(all_, number, where)
    base = [measure(x) for x in sound[0]]
    for n, (name, tracks) in enumerate(all_):
        if sys.argv[1:] and name not in sys.argv[1:]: continue
        print(name)
        for t, (drum, _, fx, pan) in enumerate(tracks):
            peak, loud, half, long, pitch = measure(sound[n][t])
            off = loud - base[t][1]
            bad = '!' if off > 6.5 or off < -12 or peak > 0 or long < 3 else ' '
            print(f' {bad}{t + 1:2} {drum}  {peak:6.1f} dB  loud {loud:6.1f} ({off:+5.1f})  {half:6.0f} Hz  {long:5.0f} ms  {"pitch %5.0f" % pitch if pitch else ""}')
