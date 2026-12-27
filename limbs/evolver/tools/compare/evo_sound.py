#!/usr/bin/env python3
"""How near do the factory programs sound? The real Evolver and the Teensy play the same programs, compared in thirds of an octave.

    evo_sound.py run HOST PART OUT       PART: held0 - held3 (64 programs, sixteen from each bank between the four, a key held twice, the
                                         sequencer stopped), seq0, seq1 (24 programs, the sequencer running under a key),
                                         parts0 (oscillators, levels, highpass), parts1 (feedback, distortion), parts2 (FM, ring, envelope
                                         times), parts3 (distortion on quiet sounds, highpass, the loop alone),
                                         parts4 (ring, low FM), parts5 (delay), parts6 (low cutoffs, split),
                                         parts7 (the filter singing: what moves its cutoff), parts8 (delay times),
                                         parts9 (what else moves the cutoff and the resonance): one setting at a time;
                                         why0, why1: the farthest programs with one section off at a time; about a minute each
    evo_sound.py analyse OUT...          one table of any number of runs, the farthest first
    evo_sound.py model OUT...            the same runs with the source as it stands now, rendered here, against the recorded unit

Every program is played twice, so that the unit is also compared with itself: programs whose LFOs run free or that drift do
not repeat, and no model could be nearer than that. Levels are against each unit's own mean over all programs (the two are
on different gains). Bands under the noise are left out. Wiring: evo_compare.py. Needs numpy.
"""
import glob
import json
import os
import subprocess
import sys
import wave
from concurrent.futures import ThreadPoolExecutor

import numpy as np

import evo_compare as ec
from evo_compare import EVO, TEENSY, RATE, Schedule

VOLUME = 65   # the Evolver's Master Volume for the run (evo_state.py puts it back): at 99 its loud programs clip the Tascam
TICK = 125 / 6   # ms: 120 a minute
EDGES = 1000 * 2 ** ((np.arange(-15, 14) - 0.5) / 3)   # thirds of an octave, 31 Hz to 16 kHz


def held(part):
    return [(b, 1 + 8 * k + 2 * part) for b in range(4) for k in (part % 4, part % 4 + 4, part % 4 + 8, part % 4 + 12)]


def sequenced(part):
    return [(b, p) for b in (0, 2, 3) for p in range(1 + 4 * part, 128, 32)]


class Play(Schedule):
    def select(self, bank, prog):
        self.both([0xB0, 32, bank], 0)
        self.both([0xC0, prog], 350)

    def take(self, bank, prog, take, on, gap, clock):
        t0 = round(self.t)
        self.t = t0
        if clock:
            for k in range(int(on / TICK)):
                self.events += [(round(t0 + k * TICK), port, [0xF8]) for port in (TEENSY, EVO)]
            self.events += [(t0 - 10, port, [0xFA]) for port in (TEENSY, EVO)]
        self.both([0x90, 48, 100], on)
        self.both([0xFC], 1)
        self.both([0x80, 48, 0], gap)
        self.segments.append({"test": "seq" if clock else "held", "label": f"{bank + 1}/{prog + 1}", "value": take, "on": t0, "off": t0 + on,
                              "end": self.t, "ports": [TEENSY, EVO], "metric": None})


SAW = {"Osc 1 Level": 100, "Osc 2 Level": 0}
DIG = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Osc 3 Level": 100, "Osc 3 Frequency": 36, "Osc 3 Fine Tune": 50, "Osc 4 Fine Tune": 50}
ATTACK = {**SAW, "VCA Env Attack": 50, "Velocity Destination": 53}


def stripped(part):
    """The programs that came out farthest, one section switched off at a time: where the difference goes, there it was."""
    off = [("as stored", {}), ("no LFOs", {f"LFO {k} Amount": 0 for k in (1, 2, 3, 4)}),
           ("no mod slots", {**{f"Mod {k} Amount": 99 for k in (1, 2, 3, 4)}, "Velocity Amount": 99}),
           ("no Env 3", {"Env 3 Amount": 99}), ("no delay", {f"Delay {k} Level": 0 for k in (1, 2, 3)}),
           ("no loop", {"Feedback Amount": 0}), ("no osc 3, 4", {"Osc 3 Level": 0, "Osc 4 Level": 0}),
           ("no FM, ring", {"FM 4 -> 3": 0, "FM 3 -> 4": 0, "Ring Mod 4 -> 3": 0, "Ring Mod 3 -> 4": 0}),
           ("filter plain", {"Resonance": 0, "Filter Env Amount": 99, "Filter Frequency": 100, "Filter L/R Split": 0, "Filter Audio Mod": 0})]
    which = [(3, 33), (3, 37), (3, 69), (0, 69), (0, 5), (2, 63), (1, 53)] if part == "why0" else \
            [(2, 107), (1, 117), (3, 1), (3, 21), (3, 101), (1, 43), (2, 1)]
    for bank, prog in which:
        for name, settings in off:
            yield bank, prog, name, settings


def singles(part):
    """One thing at a time from the plain program: (name, settings, what to print besides)."""
    if part == "parts0":
        c = [("saw 100", SAW), ("saw 50", {"Osc 1 Level": 50, "Osc 2 Level": 0}), ("both saws 100", {"Osc 1 Level": 100, "Osc 2 Level": 100}),
             ("osc 2 saw 100", {"Osc 1 Level": 0, "Osc 2 Level": 100}), ("pulse 52", {**SAW, "Osc 1 Shape": 52}), ("triangle", {**SAW, "Osc 1 Shape": 1})]
        c += [(f"osc 3 wave {w + 1}", {**DIG, "Osc 3 Shape": w}) for w in (0, 1, 2, 5, 11, 20, 32, 50, 65, 80, 95)]
        c += [(f"osc 3 wave 1 at {v}", {**DIG, "Osc 3 Shape": 0, "Osc 3 Level": v}) for v in (25, 50, 75)]
        c += [(f"osc 3 wave 12 at {v}", {**DIG, "Osc 3 Shape": 11, "Osc 3 Level": v}) for v in (25, 50)]
        c += [("osc 4 wave 12", {**DIG, "Osc 3 Level": 0, "Osc 4 Level": 100, "Osc 4 Shape": 11}), ("saw and osc 3 wave 12", {**DIG, "Osc 1 Level": 100, "Osc 3 Shape": 11}),
              ("noise", {"Osc 1 Level": 0, "Osc 2 Level": 0, "Noise Volume": 100}), ("noise, cutoff 50", {"Osc 1 Level": 0, "Osc 2 Level": 0, "Noise Volume": 100, "Filter Frequency": 50})]
        c += [(f"volume {v}", {**SAW, "Voice Volume": v}) for v in (40, 70, 100)]
        c += [(f"highpass {v}", {**SAW, "Highpass Filter": v}) for v in (20, 60, 90, 130)]
    elif part == "parts1":
        c = [("saw 100", SAW)]
        c += [(f"feedback {f} at {a}", {**SAW, "Feedback Frequency": f, "Feedback Amount": a}) for f in (0, 7, 24) for a in (20, 40, 60, 85, 100)]
        c += [(f"grunge, feedback 7 at {a}", {**SAW, "Feedback Frequency": 7, "Feedback Amount": a, "Grunge": 1}) for a in (33, 85)]
        c += [(f"distortion {v}", {**SAW, "Distortion": v}) for v in (1, 4, 30, 99, 130)]
    elif part == "parts3":
        quiet = {"Osc 1 Level": 30, "Osc 2 Level": 0, "Voice Volume": 100}
        c = [("saw 100", SAW), ("saw 30", quiet)]
        c += [(f"saw 30, distortion {v}", {**quiet, "Distortion": v}) for v in (1, 2, 3, 6, 10)]
        c += [(f"saw 100, distortion {v}", {**SAW, "Distortion": v}) for v in (2, 3, 10)]
        c += [(f"noise 40, distortion {v}", {"Osc 1 Level": 0, "Osc 2 Level": 0, "Noise Volume": 40, "Distortion": v}) for v in (0, 3)]
        c += [(f"low saw, highpass {v}", {**SAW, "Osc 1 Frequency": 12, "Highpass Filter": v}) for v in (0, 40, 60, 70, 80, 90, 99)]
        c += [(f"feedback {f} at {a}, no osc", {"Osc 1 Level": 0, "Osc 2 Level": 0, "Feedback Frequency": f, "Feedback Amount": a}) for f in (0, 7, 24) for a in (50, 56, 70, 100)]
        c += [(f"feedback 7 at {a}, saw 50", {"Osc 1 Level": 50, "Osc 2 Level": 0, "Feedback Frequency": 7, "Feedback Amount": a}) for a in (40, 85)]
    elif part == "parts4":
        two = lambda level, **o: {**DIG, "Osc 3 Level": level, "Osc 4 Frequency": 43, **o}
        c = [("saw 100", SAW)]
        c += [(f"ring 4>3 {v} at level {l}", two(l, **{"Ring Mod 4 -> 3": v})) for l in (50, 100) for v in (10, 25, 50, 75, 100)]
        c += [(f"ring 4>3 {v}, osc 4 wave 3", two(50, **{"Ring Mod 4 -> 3": v, "Osc 4 Shape": 2})) for v in (25, 100)]
        c += [(f"ring 3>4 {v}", {**DIG, "Osc 3 Level": 0, "Osc 4 Level": 50, "Osc 4 Frequency": 43, "Ring Mod 3 -> 4": v}) for v in (25, 50, 100)]
        c += [(f"low FM 4>3 {v}", {**DIG, "Osc 3 Level": 50, "Osc 3 Frequency": 12, "Osc 4 Frequency": 19, "FM 4 -> 3": v}) for v in (10, 30, 50, 80)]
        c += [(f"split {v}", {**SAW, "Osc 2 Level": 100, "Filter Frequency": 70, "Filter L/R Split": v}) for v in (0, 30, 65, 100)]
        c += [(f"audio mod {v}", {**SAW, "Osc 2 Level": 100, "Filter Frequency": 70, "Filter Audio Mod": v}) for v in (25, 70)]
    elif part == "parts5":
        blip = {**SAW, "VCA Env Decay": 20, "VCA Env Sustain": 0, "VCA Env Release": 20}
        c = [("saw 100", SAW), ("blip", blip)]
        c += [(f"blip, delay time {t}", {**blip, "Delay 1 Time": t, "Delay 1 Level": 100}) for t in (20, 60, 100, 110, 156)]
        c += [(f"blip, delay level {v}", {**blip, "Delay 1 Time": 100, "Delay 1 Level": v}) for v in (25, 50, 78)]
        c += [(f"blip, feedback 1 at {v}", {**blip, "Delay 1 Time": 80, "Delay 1 Level": 100, "Delay Feedback 1": v}) for v in (30, 64, 100)]
        c += [(f"blip, feedback 2 at {v}", {**blip, "Delay 1 Time": 80, "Delay 1 Level": 100, "Delay Feedback 2": v, "VCA Env Release": 60, "VCA Level": 50}) for v in (30, 70)]
        c += [(f"saw, delay time {t}", {**SAW, "Delay 1 Time": t, "Delay 1 Level": 100}) for t in (5, 20, 40, 60, 80, 100)]
        c += [(f"saw, delay 40, LFO to time {v}", {**SAW, "Delay 1 Time": 40, "Delay 1 Level": 100, "LFO 1 Frequency": 95, "LFO 1 Amount": v, "LFO 1 Destination": 28}) for v in (10, 40, 100)]
        c += [(f"saw, delay 80, Env 3 to time {v - 99}", {**SAW, "Delay 1 Time": 80, "Delay 1 Level": 100, "Env 3 Sustain": 100, "Env 3 Amount": v, "Env 3 Destination": 28}) for v in (79, 119, 149)]
        c += [(f"saw 60, distortion 20, delay", {"Osc 1 Level": 60, "Osc 2 Level": 0, "Distortion": 20, "Delay 1 Time": 60, "Delay 1 Level": 100})]
        c += [("noise, delay 100", {"Osc 1 Level": 0, "Osc 2 Level": 0, "Noise Volume": 60, "Delay 1 Time": 100, "Delay 1 Level": 100})]
        c += [("noise, delays 100, 50, 30", {"Osc 1 Level": 0, "Osc 2 Level": 0, "Noise Volume": 60, "Delay 1 Time": 100, "Delay 1 Level": 60, "Delay 2 Time": 50, "Delay 2 Level": 60, "Delay 3 Time": 30, "Delay 3 Level": 60})]
    elif part == "parts6":
        hiss = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Noise Volume": 100, "2/4 Pole": 1}
        c = [("noise open", hiss)]
        c += [(f"split {v}", {**hiss, "Filter Frequency": 60, "Filter L/R Split": v}) for v in (0, 5, 10, 20, 30, 50, 65, 100)]
        c += [(f"cutoff {v}", {**hiss, "Filter Frequency": v}) for v in (0, 20, 40)]
        c += [(f"cutoff 0, velocity {v}", {**hiss, "Filter Frequency": 0, "Filter Env Sustain": 100, "Filter Velocity": v}) for v in (30, 57, 100)]
        c += [(f"cutoff 0, key {v}", {**hiss, "Filter Frequency": 0, "Filter Key Amount": v}) for v in (14, 50, 100)]
        c += [(f"cutoff 0, env {v - 99}", {**hiss, "Filter Frequency": 0, "Filter Env Sustain": 100, "Filter Env Amount": v}) for v in (119, 139, 159, 198)]
        c += [(f"cutoff 0, env 60, resonance {v}", {**hiss, "Filter Frequency": 0, "Filter Env Sustain": 100, "Filter Env Amount": 159, "Resonance": v}) for v in (34, 70)]
        c += [(f"cutoff 0, env 60 at sustain {v}", {**hiss, "Filter Frequency": 0, "Filter Env Sustain": v, "Filter Env Decay": 25, "Filter Env Amount": 159}) for v in (50, 80)]
        c += [(f"cutoff 70, audio mod {v}", {**hiss, "Osc 1 Level": 60, "Osc 2 Level": 60, "Osc 1 Frequency": 12, "Osc 2 Frequency": 12, "Noise Volume": 0, "Filter Frequency": 70, "Filter Audio Mod": v}) for v in (0, 25, 70)]
        c += [(f"cutoff 0, vel 57, key 14, resonance 34", {**hiss, "Filter Frequency": 0, "Filter Env Sustain": 100, "Filter Velocity": 57, "Filter Key Amount": 14, "Resonance": 34})]
    elif part == "parts9":   # the singing filter again: transpose, LFOs and slots onto it, audio mod
        sing = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Resonance": 100, "2/4 Pole": 1, "Noise Volume": 5, "VCA Env Sustain": 100, "Filter Frequency": 40}
        slow = {**sing, "LFO 1 Frequency": 0, "LFO 1 Shape": 3, "LFO 1 Destination": 20, "Filter Frequency": 50}
        c = [("saw 100", SAW), ("sing 40", sing)]
        c += [(f"key 50, transpose {t}", {**sing, "Filter Key Amount": 50, "Key Off / Transpose": t}) for t in (0, 13, 49)]
        c += [(f"square LFO to cutoff {v}", {**slow, "LFO 1 Amount": v}) for v in (10, 60)]
        c += [(f"square LFO to split {v}", {**slow, "LFO 1 Amount": v, "LFO 1 Destination": 21}) for v in (10, 30)]
        c += [(f"Env 3 to split {v:+d}", {**sing, "Env 3 Amount": 99 + v, "Env 3 Destination": 21, "Env 3 Sustain": 100}) for v in (-20, 10, 30)]
        c += [(f"Env 3 to cutoff {v:+d}", {**sing, "Env 3 Amount": 99 + v, "Env 3 Destination": 20, "Env 3 Sustain": 100}) for v in (-20, 20, 40)]
        c += [(f"velocity to cutoff {v:+d}", {**sing, "Velocity Amount": 99 + v, "Velocity Destination": 20}) for v in (-20, 20, 60)]
        c += [("velocity by slot to cutoff +20", {**sing, "Mod 1 Source": 19, "Mod 1 Amount": 119, "Mod 1 Destination": 20})]
        c += [(f"Env 3 to resonance {v:+d}", {**sing, "Resonance": 50, "Env 3 Amount": 99 + v, "Env 3 Destination": 22, "Env 3 Sustain": 100}) for v in (20, 40, 60)]
        c += [(f"resonance {v}", {**sing, "Resonance": v}) for v in (40, 60, 70, 80, 85, 90, 95)]
        c += [(f"resonance 30, Env 3 {v:+d}", {**sing, "Resonance": 30, "Env 3 Amount": 99 + v, "Env 3 Destination": 22, "Env 3 Sustain": 100}) for v in (50, 60, 70, 80, 99)]
        c += [(f"resonance 50, Env 3 {v:+d}", {**sing, "Resonance": 50, "Env 3 Amount": 99 + v, "Env 3 Destination": 22, "Env 3 Sustain": 100}) for v in (45, 50, 55)]
        c += [(f"split 10, resonance {r}", {**sing, "Filter L/R Split": 10, "Resonance": r}) for r in (60, 80)]
    elif part == "parts8":   # noise through one tap: its autocorrelation is the delay's exact time
        hiss = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Noise Volume": 100, "VCA Env Sustain": 100, "Delay 1 Level": 100}
        moved = {**hiss, "Env 3 Destination": 28, "Env 3 Sustain": 100}
        c = [("saw 100", SAW)]
        c += [(f"delay {t}", {**hiss, "Delay 1 Time": t}) for t in (5, 15, 30, 50, 80, 90, *range(94, 113), 115)]
        c += [(f"delay {t}, Env 3 {v:+d}", {**moved, "Delay 1 Time": t, "Env 3 Amount": 99 + v}) for t in (50, 80) for v in (-50, -20, 5, 20, 50)]
        c += [(f"delay 80, slow LFO {v}", {**hiss, "Delay 1 Time": 80, "LFO 1 Frequency": 0, "LFO 1 Shape": 3, "LFO 1 Amount": v, "LFO 1 Destination": 28}) for v in (10, 40, 100)]
    elif part == "parts7":   # the filter singing: its pitch is the cutoff
        sing = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Resonance": 100, "2/4 Pole": 1, "Noise Volume": 5, "VCA Env Sustain": 100}
        up = {**sing, "Filter Frequency": 40, "Filter Env Sustain": 100}
        c = [("saw 100", SAW)]
        c += [(f"sing {v}", {**sing, "Filter Frequency": v}) for v in (60, 100)]
        c += [(f"sing 60, split {v}", {**sing, "Filter Frequency": 60, "Filter L/R Split": v}) for v in (5, 10, 20, 30, 45, 65)]
        c += [(f"sing 40, velocity {v}", {**up, "Filter Velocity": v}) for v in (15, 30, 45, 60)]
        c += [(f"sing, key {v}", {**sing, "Filter Frequency": 40 if v < 80 else 24, "Filter Key Amount": v}) for v in (25, 50, 65, 80, 100)]
        c += [(f"sing 40, env 40 at sustain {v}", {**up, "Filter Env Sustain": v, "Filter Env Decay": 5, "Filter Env Amount": 139}) for v in (10, 25, 40, 50, 65, 80, 90, 100)]
        c += [(f"saw, VCA sustain {v}", {**SAW, "VCA Env Decay": 5, "VCA Env Sustain": v}) for v in (10, 25, 50, 75, 90)]
        c += [(f"saw, VCA env amount {v}", {**SAW, "VCA Env Amount": v}) for v in (25, 50, 75)]
        c += [(f"saw, VCA velocity {v}", {**SAW, "VCA Env Amount": 20, "VCA Velocity": v}) for v in (25, 50, 100)]
        c += [(f"sing 60, Env 3 to cutoff 30 at sustain {v}", {**sing, "Filter Frequency": 60, "Env 3 Amount": 129, "Env 3 Destination": 20, "Env 3 Decay": 5, "Env 3 Sustain": v}) for v in (25, 50, 80)]
    else:
        c = [("saw 100", SAW)]
        c += [(f"FM 4>3 {v}", {**DIG, "Osc 4 Frequency": 55, "FM 4 -> 3": v}) for v in (10, 20, 30, 40, 50, 64, 80)]
        c += [(f"ring 4>3 {v}", {**DIG, "Osc 4 Frequency": 43, "Ring Mod 4 -> 3": v}) for v in (18, 40, 98)]
        c += [(f"velocity to attack {v - 99}", {**ATTACK, "Velocity Amount": v}) for v in (49, 79, 89, 99, 109, 119, 149, 179)]
        c += [(f"attack {v}", {**SAW, "VCA Env Attack": v}) for v in (20, 40, 60, 70, 80)]
        c += [(f"velocity to decay {v - 99}", {**SAW, "VCA Env Decay": 45, "VCA Env Sustain": 0, "Velocity Destination": 57, "Velocity Amount": v}) for v in (69, 89, 99, 109, 129)]
        c += [(f"velocity to release {v - 99}", {**SAW, "VCA Env Release": 45, "Velocity Destination": 61, "Velocity Amount": v}) for v in (79, 99, 119)]
    return c


def play(s, part):
    p = Play()
    p.t = s.t + 700   # a silence first: the noise
    clock = part.startswith("seq")
    p.one(EVO, ec.edit_buffer(ec.base_program())[:4] + [0x09, 2, VOLUME & 15, VOLUME >> 4, 0xF7], 50)
    if part.startswith("why"):
        for bank, prog, name, settings in stripped(part):
            p.both([0xB0, 32, bank], 0)
            p.both([0xC0, prog], 150)
            for k, v in settings.items():
                p.both(ec.param(k, v), 5)
            p.t += 60
            p.take(bank, prog, 0, 900, 150, False)
            p.segments[-1].update(test="one", label=f"{bank + 1}/{prog + 1} {name}")
            p.both([0xB0, 120, 0], 0)
        s.events += p.events
        s.segments += p.segments
        s.t = p.t
        return
    if part.startswith("parts"):
        for name, settings in singles(part):
            p.both(ec.edit_buffer(ec.base_program(**settings)), 300)
            on = 900 if part != "parts2" else 1100
            p.take(0, 0, 0, on, 350, False)
            p.segments[-1].update(test="one", label=name)
        s.events += p.events
        s.segments += p.segments
        s.t = p.t
        return
    for bank, prog in (sequenced if clock else held)(int(part[-1])):
        p.select(bank, prog)
        for take in (0, 1):
            p.take(bank, prog, take, 2000 if clock else 1200, 450, clock)
        p.both([0xB0, 120, 0], 0)
    s.events += p.events
    s.segments += p.segments
    s.t = p.t


def run(host, part, out):
    def fill(s):
        play(s, part)
    fill.__doc__ = part
    ec.TESTS[part] = fill
    ec.run(host, [part], out, after=lambda o: analyse([o]))


def bands(x):
    """Mean power of x (frames, 2 channels) in each band."""
    size = 8192
    win = np.hanning(size)[:, None]
    acc, n = 0, 0
    for a in range(0, len(x) - size + 1, size // 4):
        g = x[a:a + size]
        acc = acc + (np.abs(np.fft.rfft((g - g.mean(0)) * win, axis=0)) ** 2).sum(1)
        n += 1
    f = np.fft.rfftfreq(size, 1 / RATE)
    i = np.searchsorted(f, EDGES)
    return np.array([acc[a:max(b, a + 1)].sum() for a, b in zip(i[:-1], i[1:])]) / max(n, 1) / (win ** 2).sum() / size


def shape(x):
    """Level every 20 ms, dB."""
    n = len(x) // 960
    return 10 * np.log10((x[:n * 960] ** 2).reshape(n, -1).mean(1) + 1e-12)


def far(p, q, floor_p, floor_q):
    """dB between two spectra, the mean level apart: weighted by how much a band matters in p or q."""
    ok = (p > 4 * floor_p) & (q > 4 * floor_q)
    if ok.sum() < 3:
        return None, None
    a, b = 10 * np.log10(p[ok]), 10 * np.log10(q[ok])
    w = np.maximum(a - a.max(), b - b.max()) + 45   # a band 45 dB under the loudest counts nothing
    w = np.clip(w, 0, None)
    d = a - b
    mean = (w * d).sum() / w.sum()
    return float(np.sqrt((w * (d - mean) ** 2).sum() / w.sum())), float(mean)


def model(outs):
    """The runs again with the engine built from ../../src in the Teensy's place, in OUT-model."""
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.join(here, "..", "..")
    exe = os.path.join(outs[0], "evo_model")
    subprocess.run(["g++", "-O2", "-std=c++17", "-I", os.path.join(root, "include"), "-o", exe, os.path.join(here, "evo_model.cpp")]
                   + glob.glob(os.path.join(root, "src", "*.cpp")), check=True)
    made = []

    def one(out):
        to = out.rstrip("/") + "-model"
        os.makedirs(to, exist_ok=True)
        with open(os.path.join(out, "plan.json")) as f:
            plan = f.read()
        open(os.path.join(to, "plan.json"), "w").write(plan)
        subprocess.run([exe, os.path.join(out, "schedule.txt"), str(json.loads(plan)["duration"]), "226", os.path.join(to, "t.raw")], check=True)
        w = wave.open(os.path.join(out, "rec.wav"))
        a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 4).copy()
        t = np.fromfile(os.path.join(to, "t.raw"), np.int16).reshape(-1, 2)
        os.remove(os.path.join(to, "t.raw"))
        n = min(len(a), len(t))
        first = int((json.loads(plan)["segments"][0]["on"] - 400 + 226) * 48)
        hiss = np.resize(a[first - 300 * 48:first][:, [0, 2]], (n, 2))   # at the board's level (-22 dB) over its own noise
        a[:, [0, 2]] = 0
        a[:n, [0, 2]] = np.clip(t[:n] * 0.0794 + hiss, -32768, 32767).astype(np.int16)
        w = wave.open(os.path.join(to, "rec.wav"), "wb")
        w.setparams((4, 2, RATE, len(a), "NONE", ""))
        w.writeframes(a.tobytes())
        w.close()
        return to

    with ThreadPoolExecutor(4) as pool:
        made = list(pool.map(one, outs))
    analyse(made)


def tones(x):
    """The strongest four partials, Hz."""
    n = 1 << 17
    f = np.abs(np.fft.rfft(x * np.hanning(len(x)), n))
    out = []
    for _ in range(4):
        k = int(np.argmax(f))
        out.append(round(k * RATE / n))
        f[max(0, k - 60):k + 60] = 0
    return sorted(out)


def alone(takes, floor):
    """The table of a parts run, in its order; levels against the first case."""
    ref = None
    print("Teensy - Evolver, dB: spectrum | level | bands 31-125 160-630 800-3k 4k-16k | Evolver's level | L-R T / E | partials T / E | level every 100 ms T / E")
    for (_, label), t in takes.items():
        m, e = t["teensy"][0], t["evolver"][0]
        d, level = far(m["bands"], e["bands"], floor["teensy"], floor["evolver"])
        rms = [10 * np.log10(u["bands"].sum() + 1e-12) for u in (m, e)]
        ref = ref or rms
        diff = 10 * np.log10(np.maximum(m["bands"], 1e-12) / np.maximum(e["bands"], 1e-12)) - (ref[0] - ref[1])
        ok = (m["bands"] > 4 * floor["teensy"]) & (e["bands"] > 4 * floor["evolver"])
        tilt = [f"{diff[k:k + 7][ok[k:k + 7]].mean():5.1f}" if ok[k:k + 7].any() else "    -" for k in (0, 7, 14, 21)]
        far_ = "    -" if d is None else f"{d:5.1f}"
        print(f'{label:26s} {far_} {rms[0] - rms[1] - ref[0] + ref[1]:6.1f}  {" ".join(tilt)}  {rms[1] - ref[1]:6.1f}  L-R {m["pan"]:5.1f} / {e["pan"]:5.1f}  {m["tone"]} / {e["tone"]}')
        if "blip" in label or "attack" in label or "decay" in label or "release" in label:
            for u, v in (("T", m), ("E", e)):
                print("       ", u, *(round(v["shape"][k:k + 5].mean() - v["shape"].max()) for k in range(0, len(v["shape"]) - 4, 5)))


def analyse(outs):
    rows = []
    for out in outs:
        plan = json.load(open(os.path.join(out, "plan.json")))
        w = wave.open(os.path.join(out, "rec.wav"))
        a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 4) / 32768.0
        heard = {"teensy": a[:, [0, 2]], "evolver": a[:, [1, 3]]}
        first = plan["segments"][0]["on"]
        late = 226   # ms from message to recording, both units (evo_trigger.py)
        floor = {u: bands(x[int((first - 750 + late) * 48):int((first - 400 + late) * 48)]) for u, x in heard.items()}
        takes = {}
        for s in plan["segments"]:
            for u, x in heard.items():
                g = x[int((s["on"] + late) * 48):int((s["end"] + late) * 48)]
                on = int((s["off"] - s["on"]) * 48)
                lr = (g[:on] ** 2).mean(0)
                takes.setdefault((s["test"], s["label"]), {}).setdefault(u, []).append(
                    {"bands": bands(g[:on]), "shape": shape(g), "pan": 10 * np.log10((lr[0] + 1e-12) / (lr[1] + 1e-12)), "peak": np.abs(g).max(), "tone": tones(g[int(.25 * on):on, 0])})
        if plan["segments"][0]["test"] == "one":
            alone(takes, floor)
            continue
        for (test, label), t in takes.items():
            e, m = t["evolver"], t["teensy"]
            both = lambda v: (v[0]["bands"] + v[1]["bands"]) / 2
            d, level = far(both(m), both(e), floor["teensy"], floor["evolver"])
            itself, _ = far(e[0]["bands"], e[1]["bands"], floor["evolver"], floor["evolver"])
            cut = lambda v: np.maximum(v - v.max(), -30)
            env = float(np.sqrt(((cut(m[0]["shape"]) - cut(e[0]["shape"])) ** 2).mean()))
            env_self = float(np.sqrt(((cut(e[1]["shape"]) - cut(e[0]["shape"])) ** 2).mean()))
            db = lambda p: 10 * np.log10(np.maximum(p, 1e-12))
            diff = db(both(m)) - db(both(e)) - (level or 0)
            rows.append({"test": test, "program": label, "far": d, "itself": itself, "level": level, "env": env, "env_self": env_self,
                         "pan": float(m[0]["pan"] - e[0]["pan"]), "clip": bool(max(x["peak"] for x in e + m) > 0.98), "silent": [u for u in t if t[u][0]["peak"] < 0.004],
                         "tilt": [round(float(diff[k:k + 7].mean()), 1) for k in (0, 7, 14, 21)]})
    if not rows:
        return
    level = np.median([r["level"] for r in rows if r["level"] is not None])
    print("dB: spectrum Teensy - Evolver | Evolver twice | level | envelope | Evolver twice | L-R | bands 31-125 160-630 800-3k 4k-16k")
    for r in sorted(rows, key=lambda r: -(99 if r["far"] is None else r["far"])):
        f = lambda v: "   - " if v is None else f"{v:5.1f}"
        print(f'{r["test"]:5s}{r["program"]:>6s} {f(r["far"])} {f(r["itself"])}  {f(None if r["level"] is None else r["level"] - level)}  {f(r["env"])} {f(r["env_self"])}  {f(r["pan"])}  {r["tilt"]}'
              + (" CLIPS" if r["clip"] else "") + (f' silent: {r["silent"]}' if r["silent"] else ""))
    got = [r for r in rows if r["far"] is not None]
    if got:
        m = lambda k: np.median([r[k] for r in got if r[k] is not None])
        print(f'{len(rows)} programs; median: spectrum {m("far"):.1f} dB (the unit against itself {m("itself"):.1f}), envelope {m("env"):.1f} ({m("env_self"):.1f}); '
              f'level {level:.1f} dB, spread {np.std([r["level"] for r in got]):.1f}')
    json.dump(rows, open(os.path.join(outs[0], "sound.json"), "w"), indent=1)


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "run" and sys.argv[3] in ("held0", "held1", "held2", "held3", "seq0", "seq1", "parts0", "parts1", "parts2", "parts3", "parts4", "parts5", "parts6", "parts7", "parts8", "parts9", "why0", "why1"):
        run(*sys.argv[2:])
    elif len(sys.argv) > 2 and sys.argv[1] == "analyse":
        analyse(sys.argv[2:])
    elif len(sys.argv) > 2 and sys.argv[1] == "model":
        model(sys.argv[2:])
    else:
        print(__doc__)
