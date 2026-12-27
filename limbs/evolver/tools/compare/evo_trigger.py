#!/usr/bin/env python3
"""When does each Evolver trigger? The real one and the Teensy, the same keys and the same clock, blip by blip.

    evo_trigger.py run HOST PART OUT     PART: modes0, modes1, modes2, keys, gates (each about a minute); ALONE=1: the Teensy only
    evo_trigger.py analyse OUT

A short decaying sound, so that every trigger is one blip, and Seq 1 on the pitch, so that each says which step it
is. For every Trigger Select: a key with the sequencer stopped; the sequencer started with no key; keys down, over
one another and up while it runs; the sequencer stopped under a held key. Then Key Mode, and how long a step's gate is.
The blips of both units are listed by time and pitch and paired. Wiring and ports: evo_compare.py. Needs numpy.
"""
import json
import os
import sys
import wave

import numpy as np

import evo_compare as ec
from evo_compare import EVO, TEENSY, RATE, Schedule, base_program, edit_buffer, param

MODES = ["All", "Seq", "MIDI", "MIDI Rst", "Combo", "Combo Rst", "Ext Env", "Ext Env Rst", "Ext Seq", "Ext Seq Rst", "Seq Once",
         "Seq Once Rst", "Ext Once", "Key Step"]
KEYMODES = ["Low", "Low Retrig", "High", "High Retrig", "Last", "Last Retrig"]
TICK = 125 / 6   # ms: 120 a minute
REST, RESET = 102, 101
ROW = [0, 6, 12, 18, REST, 24, 30, 36, RESET] + [0] * 7   # eight steps, the fifth a rest

BLIP = {"Osc 1 Level": 100, "Osc 2 Level": 100, "Osc 1 Shape": 1, "Osc 2 Shape": 1, "Voice Volume": 100,
        "VCA Env Attack": 0, "VCA Env Decay": 38, "VCA Env Sustain": 0, "VCA Env Release": 38,
        "Program Clock Divide": 2, "Program Tempo": 120, "Seq 1 Destination": 5, "Key Off / Transpose": 1}


class Play(Schedule):
    """Keys at given times over a running MIDI clock."""
    def program(self, **over):
        p = base_program(**{**BLIP, **over})
        p[128:144] = ROW
        self.both(edit_buffer(p), 420)
        self.anchor = self.t

    def at(self, ms, *msg):
        for port in (TEENSY, EVO):
            self.events.append((round(self.anchor + ms), port, list(msg)))

    def case(self, name, ms, start=None, stop=None, keys=()):
        """keys: (note, down, up); start, stop: the sequencer's; ms: the case's length."""
        self.anchor = round(self.anchor)
        if start is not None:   # the clock runs a little before, so that the units are on it
            for k in range(int((ms - start + 150) / TICK)):
                self.at(start - 150 + k * TICK, 0xF8)
            self.at(start - TICK / 2, 0xFA)
        if stop is not None:
            self.at(stop - TICK / 2, 0xFC)
        for note, down, up in keys:
            self.at(down, 0x90, note, 100), self.at(up, 0x80, note, 0)
        self.at(ms - 1, 0xFC), self.at(ms, 0xB0, 123, 0)
        self.segments.append({"test": name, "label": name, "value": 0, "on": self.anchor, "off": self.anchor + ms, "end": self.anchor + ms,
                              "ports": [TEENSY, EVO], "metric": None})
        self.t = self.anchor + ms + 350
        self.anchor = self.t


def modes(s, which):
    for m in which:
        s.program(**{"Trigger Select": m})
        s.case(f"{MODES[m]}: a key, stopped", 900, keys=[(48, 100, 500)])
        s.case(f"{MODES[m]}: started, no key", 2300, start=200)
        s.case(f"{MODES[m]}: keys while it runs", 5600, start=200, keys=[(48, 830, 2080), (55, 1580, 3060), (48, 3830, 5000)], stop=4700)


def keys(s):
    for trigger in (2, 0):
        for m, name in enumerate(KEYMODES):
            s.program(**{"Trigger Select": trigger, "Key Mode": m, "VCA Env Sustain": 40, "VCA Env Decay": 30})
            s.case(f"Key Mode {name} ({MODES[trigger]})", 2500,
                   keys=[(48, 100, 2300), (55, 500, 900), (43, 1300, 1700)])


def gates(s):
    for div in (0, 1, 2, 3, 4, 6, 8, 10):
        s.program(**{"Trigger Select": 1, "Program Clock Divide": div, "VCA Env Sustain": 100, "VCA Env Release": 0, "VCA Env Decay": 0})
        s.case(f"gate, Clock Divide {div}", 3000, start=200)
    s.program(**{"Trigger Select": 0, "VCA Env Sustain": 100, "VCA Env Release": 0})
    s.case("gate, All, a key held", 3000, start=200, keys=[(48, 700, 2000)])


PARTS = {"modes0": lambda s: modes(s, range(0, 5)), "modes1": lambda s: modes(s, range(5, 10)), "modes2": lambda s: modes(s, range(10, 14)),
         "keys": keys, "gates": gates}


def run(host, part, out):
    def fill(s):   # the first blip tells each unit's delay
        p = Play()
        p.t = s.t
        p.program(**{"Trigger Select": 2})
        p.case("sync", 900, keys=[(60, 100, 300)])
        PARTS[part](p)
        s.events += p.events
        s.segments += p.segments
        s.t = p.t
    fill.__doc__ = part
    ec.TESTS[part] = fill
    ec.run(host, [part], out, after=analyse)


def blips(x, fs=RATE):
    """[(ms, Hz, dB)]: each jump of the level, its pitch just after; and the level itself, a value a ms."""
    n = len(x) // 48
    y = x[:n * 48].reshape(n, 48)
    e = np.sqrt(np.convolve((y * y).mean(axis=1), np.ones(4) / 4, "same"))
    noise = max(np.percentile(e, 5), 1e-5)
    # the rise over 6 ms, against what was there
    rise = np.zeros(n)
    rise[3:-6] = e[9:] / (e[:-9] + 2.5 * noise)
    peak = e.max()
    found, k = [], 3
    while k < n - 60:
        if rise[k] > 1.5 and e[k:k + 12].max() > max(0.12 * peak, 4 * noise):
            top = k + int(np.argmax(rise[k:k + 14]))
            seg = x[(top + 12) * 48:(top + 62) * 48]
            found.append((top, pitch(seg, fs), 20 * np.log10(e[top:top + 20].max())))
            k = top + 25
        else:
            k += 1
    return found, e


def pitch(seg, fs):
    seg = (seg - seg.mean()) * np.hanning(len(seg))
    f = np.fft.rfft(seg, 1 << 16)
    ac = np.fft.irfft(np.abs(f) ** 2)[:int(fs / 30)]
    lo = int(fs / 2500)
    neg = np.argmax(ac < 0)
    if neg == 0 or neg >= len(ac) - 2:
        return 0.0
    k = max(lo, neg) + int(np.argmax(ac[max(lo, neg):]))
    return fs / k


def lengths(e):
    """[(ms, ms)]: where the level is up and how long, for the gates."""
    on = e > 0.3 * e.max()
    edges = np.flatnonzero(np.diff(on.astype(int)))
    runs, start = [], 0 if on[0] else None
    for k in edges:
        if on[k + 1]:
            start = k + 1
        elif start is not None:
            runs.append((start, int(k + 1 - start)))
            start = None
    return [(int(a), b) for a, b in runs if b > 4]


def analyse(out):
    plan = json.load(open(os.path.join(out, "plan.json")))
    w = wave.open(os.path.join(out, "rec.wav"))
    a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, w.getnchannels()) / 32768.0
    heard = {"teensy": a[:, 0], "evolver": a[:, 1]}
    cut = lambda u, s, off: heard[u][int((s["on"] + off) * 48):int((s["end"] + off + 300) * 48)]
    offset, silent = {}, []
    for u in heard:
        b, _ = blips(cut(u, plan["segments"][0], 0))
        if not b or np.abs(cut(u, plan["segments"][0], 0)).max() < 60 / 32768:
            silent.append(u)
            continue
        offset[u] = b[0][0] - 100
    print("behind the message, ms:", offset, " silent:", silent)
    bad, results = 0, []
    for s in plan["segments"][1:]:
        got = {}
        for u in offset:
            b, e = blips(cut(u, s, offset[u]))
            got[u] = {"blips": [(int(t), round(float(f), 1), round(float(d), 1)) for t, f, d in b if t < s["end"] - s["on"] + 60]}
            if s["test"].startswith("gate"):
                got[u]["gates"] = lengths(e)
        same, notes = None, []
        if len(got) == 2:
            t, e = got["teensy"], got["evolver"]
            left = list(t["blips"])
            same = True
            for x in e["blips"]:
                m = min(left, key=lambda y: abs(y[0] - x[0]), default=None)
                if m is None or abs(m[0] - x[0]) > 25:
                    same = False
                    notes.append(f"only the Evolver at {x[0]} ({x[1]:.0f} Hz)")
                    continue
                left.remove(m)
                if x[1] and m[1] and abs(12 * np.log2(m[1] / x[1])) > 0.7:
                    same = False
                    notes.append(f"at {x[0]}: Evolver {x[1]:.0f} Hz, Teensy {m[1]:.0f}")
            for y in left:
                same = False
                notes.append(f"only the Teensy at {y[0]} ({y[1]:.0f} Hz)")
            bad += not same
        results.append({"case": s["test"], "same": same, "notes": notes, **got})
        print(("  same  " if same else "  DIFF  " if same is False else "        ") + s["test"])
        for u in got:
            if not same:
                print(f"            {u:8s}", " ".join(f"{t}:{f:.0f}" for t, f, _ in got[u]["blips"]))
            if "gates" in got[u]:
                print(f"            {u:8s} up", " ".join(f"{t}+{n}" for t, n in got[u]["gates"]))
        for n in notes:
            print("            ", n)
    json.dump({"offset": offset, "results": results}, open(os.path.join(out, "triggers.json"), "w"), indent=1, default=float)
    print(f"{bad} of {len(results)} differ" if len(offset) == 2 else "one unit only: nothing to compare")


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "run" and sys.argv[3] in PARTS:
        run(*sys.argv[2:])
    elif len(sys.argv) == 3 and sys.argv[1] == "analyse":
        analyse(sys.argv[2])
    else:
        print(__doc__)
