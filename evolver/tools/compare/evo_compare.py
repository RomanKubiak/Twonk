#!/usr/bin/env python3
"""Compare the real Evolver with the Teensy's instance A by recording both on the core.

    evo_compare.py run HOST [--tests a,b,...] [--out DIR]    play the tests, record, analyse
    evo_compare.py analyse DIR                                analyse a recording again

Wiring (2026-11-27): the core's USB audio input 1 = Teensy instance A (one output of its
shield), input 2 = the Evolver's LEFT output. MIDI: the Teensy on "Teensy MIDIx4 MIDI 1",
the Evolver on the ESI RoMIO's MIDI 2 (its MIDI IN); both on channel 1. The app holds the
audio input and the MIDI ports, so the groovecan service is stopped for the run and started
again after.

Both units get the same base program (an edit-buffer dump, from the parameter defaults in
include/ProgramSpec.hpp with one saw on each voice path and everything else off), then the
same parameter changes and notes. Output Pan is St1, so the Evolver's left output carries the
left path only (osc 1 and 3); osc 1 and osc 2 are set alike, so whichever Teensy output is
on input 1 carries the same sound.

What is compared is measured features over each note's steady part (level, spectral
centroid, roll-off, the strongest peak, a third-octave spectrum), not samples: the analog
parts of the hardware never match a model sample for sample. Python standard library only.
"""
import cmath
import json
import math
import os
import re
import struct
import subprocess
import sys
import time
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
RATE = 48000

# ---------------------------------------------------------------- the program
def spec_defaults():
    src = open(os.path.join(ROOT, "include", "ProgramSpec.hpp")).read()
    rows = re.findall(r'\{"([^"]+)",\s*"[^"]*",\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*Kind::', src)
    assert len(rows) >= 128, len(rows)
    return [(name, int(lo), int(hi), int(df)) for name, lo, hi, df in rows[:128]]

SPEC = spec_defaults()
NUM = {name: i for i, (name, _, _, _) in enumerate(SPEC)}

def base_program(**over):
    p = [df for (_, _, _, df) in SPEC]
    settings = {
        "Osc 1 Shape": 0, "Osc 2 Shape": 0,          # saw
        "Osc 1 Level": 50, "Osc 2 Level": 50, "Osc 3 Level": 0, "Osc 4 Level": 0,
        "Osc 1 Fine Tune": 50, "Osc 2 Fine Tune": 50,
        "Filter Frequency": 164, "Filter Env Amount": 99, "Resonance": 0, "Filter Key Amount": 0,
        "Filter Velocity": 0, "Filter Audio Mod": 0, "Filter L/R Split": 0, "2/4 Pole": 1,
        "VCA Level": 0, "VCA Env Amount": 100, "VCA Env Attack": 0, "VCA Env Decay": 50,
        "VCA Env Sustain": 100, "VCA Env Release": 10, "VCA Velocity": 0,
        "Output Pan": 0, "Voice Volume": 80,
        "Feedback Amount": 0, "Grunge": 0, "Delay 1 Level": 0, "Delay 2 Level": 0, "Delay 3 Level": 0,
        "Delay Feedback 1": 0, "Delay Feedback 2": 0, "Output Hack": 0, "Input Hack": 0,
        "Distortion": 0, "Highpass Filter": 0, "Noise Volume": 0, "Ext In Volume": 0,
        "Osc Slop": 0, "Osc 1 Glide": 0, "Osc 2 Glide": 0, "Osc 3 Glide": 0, "Osc 4 Glide": 0,
        "Sync 2->1": 0, "FM 4 -> 3": 0, "FM 3 -> 4": 0, "Ring Mod 4 -> 3": 0, "Ring Mod 3 -> 4": 0,
        "LFO 1 Amount": 0, "LFO 2 Amount": 0, "LFO 3 Amount": 0, "LFO 4 Amount": 0,
        "Env 3 Amount": 99, "Trigger Select": 0,
        "Seq 1 Destination": 0, "Seq 2 Destination": 0, "Seq 3 Destination": 0, "Seq 4 Destination": 0,
    }
    for name in ("Mod 1 Amount", "Mod 2 Amount", "Mod 3 Amount", "Mod 4 Amount", "In Peak Amount",
                 "In Env Follower Amt", "Velocity Amount", "Mod Wheel Amount", "Pressure Amount",
                 "Breath Amount", "Foot Ctrl Amount"):
        settings[name] = 99   # bipolar zero
    settings.update(over)
    for name, v in settings.items():
        p[NUM[name]] = v
    return p + [0] * 64   # 64 sequencer steps

def pack(data):
    out = []
    for i in range(0, len(data), 7):
        chunk = data[i:i + 7]
        out.append(sum(((b >> 7) & 1) << j for j, b in enumerate(chunk)))
        out += [b & 0x7F for b in chunk]
    return out

def edit_buffer(program):
    return [0xF0, 0x01, 0x20, 0x01, 0x03] + pack(program) + [0xF7]

def seqstep(step, value):
    """A Sequence Parameter message: step 0 - 63 (row x 16 + column) to value."""
    return [0xF0, 0x01, 0x20, 0x01, 0x08, step, value & 0x0F, (value >> 4) & 0x0F, 0xF7]

def param(name, value):
    n = NUM[name]
    return [0xF0, 0x01, 0x20, 0x01, 0x01, n, value & 0x0F, (value >> 4) & 0x0F, 0xF7]

# ---------------------------------------------------------------- the tests
TEENSY, EVO = 0, 1
NOTE, VEL = 48, 100
RESTORE = {EVO: (3, 15), TEENSY: (0, 0)}   # (bank 0-3, program 0-127) to leave each unit on

class Schedule:
    def __init__(self):
        self.events, self.t, self.segments = [], 500, []
    def both(self, msg, dt=0):
        self.events.append((self.t, TEENSY, msg))
        self.events.append((self.t, EVO, msg))
        self.t += dt
    def one(self, port, msg, dt=0):
        self.events.append((self.t, port, msg))
        self.t += dt
    def note(self, test, label, value, on_ms, gap_ms, ports=(TEENSY, EVO), key=NOTE, metric=None, vel=VEL):
        for p in ports:
            self.events.append((self.t, p, [0x90, key, vel]))
        start = self.t
        self.t += on_ms
        for p in ports:
            self.events.append((self.t, p, [0x80, key, 0]))
        self.segments.append({"test": test, "label": label, "value": value, "on": start, "off": self.t,
                              "ports": list(ports), "end": self.t + gap_ms, "metric": metric})
        self.t += gap_ms
    def base(self, **over):
        self.both(edit_buffer(base_program(**over)), 350)   # 226 bytes: 72 ms on DIN, then settle

TESTS = {}
def test(fn):
    TESTS[fn.__name__] = fn
    return fn

@test
def channels(s):
    """Which input is which, and each unit's latency: a note to one unit, then the other."""
    s.base(**{"Filter Frequency": 120})
    s.note("channels", "evolver", 1, 600, 600, ports=(EVO,))
    s.note("channels", "teensy", 2, 600, 600, ports=(TEENSY,))

def sweep(s, name, label, param_name, values, on=800, gap=400, **base):
    s.base(**base)
    for v in values:
        s.both(param(param_name, v), 80)
        s.note(name, label, v, on, gap)

@test
def pitch(s):
    """Osc 1 + 2 Frequency 0 - 72 at the same key: the oscillators' pitch scale."""
    s.base()
    for v in range(0, 73, 12):
        s.both(param("Osc 1 Frequency", v), 0)
        s.both(param("Osc 2 Frequency", v), 80)
        s.note("pitch", "Osc Frequency", v, 700, 300)

@test
def transpose(s):
    """Key Off / Transpose at the same key and oscillator frequency."""
    sweep(s, "transpose", "Key Off / Transpose", "Key Off / Transpose", [0, 1, 13, 25, 37, 49, 61, 73], on=700, gap=300)

@test
def init(s):
    """The factory init program (bank 4, program 128) on both: one held note."""
    s.both([0xB0, 32, 3], 0)
    s.both([0xC0, 127], 400)
    s.note("init", "init program", 128, 1500, 1000)

@test
def cutoff(s):
    """Filter frequency 0 - 164, resonance 0: where the saw's harmonics go."""
    sweep(s, "cutoff", "Filter Frequency", "Filter Frequency", list(range(0, 165, 12)) + [164])

@test
def cutoff_res(s):
    """The same with resonance 70: the resonant peak should follow the cutoff."""
    sweep(s, "cutoff_res", "Filter Frequency (res 70)", "Filter Frequency", list(range(0, 165, 12)) + [164],
          Resonance=70)

@test
def selfosc4(s):
    """No oscillators, 4 pole: resonance 0 - 100, where the filter starts to sing on its own."""
    sweep(s, "selfosc4", "Resonance (4 pole, no osc, cutoff 70)", "Resonance", list(range(0, 101, 10)), on=1000, gap=500,
          **{"Osc 1 Level": 0, "Osc 2 Level": 0, "Filter Frequency": 70, "2/4 Pole": 1})

@test
def selfosc2(s):
    """No oscillators, 2 pole."""
    sweep(s, "selfosc2", "Resonance (2 pole, no osc, cutoff 70)", "Resonance", list(range(0, 101, 10)), on=1000, gap=500,
          **{"Osc 1 Level": 0, "Osc 2 Level": 0, "Filter Frequency": 70, "2/4 Pole": 0})

@test
def resonance(s):
    """A saw through cutoff 60, resonance 0 - 100: the peak's height."""
    sweep(s, "resonance", "Resonance (saw, cutoff 60)", "Resonance", list(range(0, 101, 10)),
          **{"Filter Frequency": 60})

@test
def selfosc_cutoff(s):
    """Resonance 100, no oscillators: the self-oscillation's pitch against the cutoff."""
    sweep(s, "selfosc_cutoff", "Filter Frequency (res 100, no osc)", "Filter Frequency", list(range(20, 165, 12)),
          on=900, gap=400, **{"Osc 1 Level": 0, "Osc 2 Level": 0, "Resonance": 100})

SINGING = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Resonance": 100, "2/4 Pole": 1}   # the filter as a probe: it sings at its cutoff

@test
def envamt(s):
    """Filter Env Amount 99 - 198 (0 - +99) with the envelope held at full (sustain 100), the
    filter singing at cutoff 30: its pitch says how far the envelope moves the cutoff."""
    sweep(s, "envamt", "Filter Env Amount (sustain 100, cutoff 30, singing)", "Filter Env Amount",
          list(range(99, 199, 11)) + [198], on=900, gap=400,
          **SINGING, **{"Filter Frequency": 30, "Filter Env Attack": 0, "Filter Env Decay": 0, "Filter Env Sustain": 100})

@test
def cutoff_low(s):
    """Filter Frequency 32 - 104, resonance 0, under a 131 Hz saw (Key Off / Transpose 1, three
    octaves down), 4 pole (values: the cutoff) and 2 pole (1000 + cutoff): the low end of the
    scale, where the C6 note of the cutoff test hears nothing."""
    for two in (0, 1):
        s.base(**{"Key Off / Transpose": 1, "Osc 2 Level": 0, "Filter Env Amount": 99, "2/4 Pole": 1 - two})
        for v in range(32, 105, 8):
            s.both(param("Filter Frequency", v), 80)
            s.note("cutoff_low", "Filter Frequency under a 131 Hz saw (res 0)", v + 1000 * two, 700, 250)

# Filter Velocity, Filter Env Amount (+), Filter Key Amount, note velocity
FVEL = [(0, 0, 0, 100), (100, 0, 0, 100), (0, 2, 0, 100), (100, 2, 0, 100), (0, 10, 0, 100), (100, 10, 0, 100),
        (100, 10, 0, 30), (0, 0, 14, 100), (100, 0, 14, 100), (0, 2, 14, 100), (100, 2, 14, 100), (100, 2, 14, 30)]

@test
def filter_vel2(s):
    """Filter Velocity against a small Filter Env Amount and Filter Key Amount, cutoff 56 under a
    131 Hz saw, the envelope held at full (values: the index into FVEL)."""
    s.base(**{"Key Off / Transpose": 1, "Osc 2 Level": 0, "Filter Frequency": 56, "Filter Env Sustain": 100,
              "Filter Env Decay": 0, "Filter Env Attack": 0})
    s.both(param("Filter Frequency", 56), 300)
    for i, (fv, env, key, vel) in enumerate(FVEL):
        s.both(param("Filter Velocity", fv), 20)
        s.both(param("Filter Env Amount", 99 + env), 20)
        s.both(param("Filter Key Amount", key), 60)
        s.note("filter_vel2", f"Filter Velocity {fv}, env +{env}, key {key}, velocity {vel}", i, 700, 250, vel=vel)

# Osc 1 Level, Osc 2 Level, Filter Frequency, 2/4 Pole
DRIVE = [(50, 0, 56, 1), (100, 0, 56, 1), (100, 100, 56, 1), (50, 0, 72, 1), (100, 0, 72, 1), (100, 100, 72, 1),
         (50, 0, 56, 0), (100, 100, 56, 0), (100, 100, 164, 1)]

@test
def filter_drive(s):
    """How hard the oscillators drive a nearly closed filter: one saw at 50, one at 100, two at 100
    (detuned 6 cents) under cutoffs 56 and 72, 4 and 2 pole, a 131 Hz note (values: the index
    into DRIVE) - does the filter add harmonics of its own when driven?"""
    s.base(**{"Key Off / Transpose": 1, "Osc 2 Fine Tune": 53, "Filter Env Amount": 99})
    s.both(param("Filter Frequency", 56), 300)
    for i, (l1, l2, cut, pole) in enumerate(DRIVE):
        s.both(param("Osc 1 Level", l1), 20)
        s.both(param("Osc 2 Level", l2), 20)
        s.both(param("2/4 Pole", pole), 20)
        s.both(param("Filter Frequency", cut), 60)
        s.note("filter_drive", f"Osc levels {l1}/{l2}, cutoff {cut}, {4 if pole else 2} pole", i, 700, 250)

@test
def pulse_dc(s):
    """A pulse's DC: Osc 1 Shape 5, 15, 30, 52 (square) alone under an open filter, a 131 Hz note,
    the amplifier's attack 0 (values: the shape) and 40 (1000 + shape) - does the unit carry the
    narrow pulse's DC through to its output as low-frequency energy, as its envelope moves it?"""
    for slow in (0, 1):
        s.base(**{"Key Off / Transpose": 1, "Osc 2 Level": 0, "Osc 1 Level": 70, "VCA Env Attack": 40 * slow})
        for w in (5, 15, 30, 52):
            s.both(param("Osc 1 Shape", w), 80)
            s.note("pulse_dc", "Osc 1 pulse width (amplifier attack 0 / 40)", w + 1000 * slow, 1200, 600)

@test
def keyamt(s):
    """Filter Key Amount 0 - 100, each at C3 and C5, the filter singing at cutoff 60: the pitch
    difference between the two keys (24 semitones apart) is how much the cutoff tracks."""
    s.base(**SINGING, **{"Filter Frequency": 60})
    for v in range(0, 101, 25):
        s.both(param("Filter Key Amount", v), 80)
        s.note("keyamt", "Filter Key Amount at C3", v, 800, 300, key=48)
        s.note("keyamt5", "Filter Key Amount at C5", v, 800, 400, key=72)

@test
def fbamount(s):
    """Feedback Amount 0 - 100 at Feedback Frequency 24, no oscillators, filter open: where the
    tuned loop starts to sing on its own and how loud."""
    sweep(s, "fbamount", "Feedback Amount (freq 24, no osc)", "Feedback Amount", list(range(0, 101, 10)), on=900, gap=400,
          **{"Osc 1 Level": 0, "Osc 2 Level": 0, "Feedback Frequency": 24, "Voice Volume": 20})

@test
def fbfreq(s):
    """Feedback Frequency 0 - 48 at amount 80, no oscillators: the loop's pitch scale."""
    sweep(s, "fbfreq", "Feedback Frequency (amount 80, no osc)", "Feedback Frequency", list(range(0, 49, 6)), on=900, gap=400,
          **{"Osc 1 Level": 0, "Osc 2 Level": 0, "Feedback Amount": 80, "Voice Volume": 20})

@test
def fbprog(s):
    """Feedback on a saw (osc 50) at amount 0 - 100, frequency 24: what it does to a playing voice."""
    sweep(s, "fbprog", "Feedback Amount (freq 24, saw)", "Feedback Amount", list(range(0, 101, 20)), on=900, gap=400,
          **{"Feedback Frequency": 24, "Voice Volume": 20})

def timed(s, name, label, param_name, values, metric, on, gap, **base):
    s.base(**base)
    for v in values:
        s.both(param(param_name, v), 80)
        s.note(name, label, v, on, gap, metric=metric)

@test
def vca_attack(s):
    """VCA Env Attack 0 - 90: the time from 10 % to 90 % of the note's peak."""
    timed(s, "vca_attack", "VCA Env Attack", "VCA Env Attack", list(range(0, 91, 10)), "attack", 3000, 500)

@test
def vca_decay(s):
    """VCA Env Decay 0 - 90 with sustain 0: the time from the peak down 20 dB."""
    timed(s, "vca_decay", "VCA Env Decay (sustain 0)", "VCA Env Decay", list(range(0, 91, 10)), "decay", 3000, 400,
          **{"VCA Env Sustain": 0})

@test
def vca_release(s):
    """VCA Env Release 0 - 90: the time from note off down 20 dB."""
    timed(s, "vca_release", "VCA Env Release", "VCA Env Release", list(range(0, 91, 10)), "release", 500, 3000)

@test
def delay_sync(s):
    """Delay 1 Time 151 - 166 (synced) at Program Tempo 120, Clock Divide 16ths (a step 125 ms):
    a 20 ms blip, then the time to its first echo."""
    timed(s, "delay_sync", "Delay 1 Time synced (tempo 120, 16ths)", "Delay 1 Time", list(range(151, 167)), "echo", 20, 2200,
          **{"Delay 1 Level": 100, "Delay Feedback 1": 0, "VCA Env Release": 0, "Program Tempo": 120,
             "Program Clock Divide": 6})

@test
def lfo_rate(s):
    """LFO 1 Frequency 30 - 150 on the VCA (triangle, amount 100): the wobble's rate."""
    timed(s, "lfo_rate", "LFO 1 Frequency (on the VCA)", "LFO 1 Frequency", list(range(30, 151, 20)), "lfo", 2500, 300,
          **{"LFO 1 Destination": 24, "LFO 1 Amount": 100, "LFO 1 Shape": 0})

@test
def lfo_sync(s):
    """Synced LFO 1 on the VCA (triangle, amount 100), Program Tempo 120, Clock Divide 16ths:
    Frequency 152 - 156 (values: the setting), then 153 and 154 at tempo 60 (1000 + setting) - the
    wobble's rate against the steps."""
    lfo = {"LFO 1 Destination": 24, "LFO 1 Amount": 100, "LFO 1 Shape": 0, "Program Clock Divide": 6}
    for slow, tempo, values in ((0, 120, (152, 153, 154, 155, 156)), (1, 60, (153, 154))):
        s.base(**lfo, **{"Program Tempo": tempo})
        for v in values:
            s.both(param("LFO 1 Frequency", v), 80)
            s.note("lfo_sync", f"LFO 1 synced (tempo {tempo})", v + 1000 * slow, 3000, 300, metric="lfo")

@test
def lfo_sync_pitch(s):
    """Synced LFO 1 on OscAll Freq (amount 30), the sequencer stopped: each shape (values: shape x
    10 + 0 for 152, + 1 for 156) - where does a synced LFO stand when its clock does not run?
    Then the same LFO free at 0 (values 100 + shape), for its phase at a note's start."""
    for shape in range(5):
        s.base(**{"LFO 1 Destination": 5, "LFO 1 Amount": 30, "LFO 1 Shape": shape, "LFO 1 Frequency": 152})
        s.note("lfo_sync_pitch", "Synced LFO 1 on pitch, stopped", shape * 10, 800, 250)
        s.both(param("LFO 1 Frequency", 156), 80)
        s.note("lfo_sync_pitch", "Synced LFO 1 on pitch, stopped", shape * 10 + 1, 800, 250)
        s.both(param("LFO 1 Frequency", 0), 80)
        s.note("lfo_sync_pitch", "Synced LFO 1 on pitch, stopped", 100 + shape, 800, 250)

@test
def lfo_vca(s):
    """LFO 1 (square, slow: 0.5 Hz) on the VCA with the amplifier's envelope out of the way
    (amount 0): VCA Level 0 / 50 and LFO amount 25 / 50 / 100 (values: level x 1000 + amount),
    then the envelope back at full with level 0 (values 5000 + amount) - what the VCA destination
    adds to, and how much."""
    for env, level in ((0, 0), (0, 50), (100, 0)):
        s.base(**{"VCA Env Amount": env, "VCA Level": level, "LFO 1 Destination": 24, "LFO 1 Shape": 3,
                  "LFO 1 Frequency": 63})
        for a in (25, 50, 100):
            s.both(param("LFO 1 Amount", a), 80)
            s.note("lfo_vca", "LFO 1 square on the VCA", (5000 if env else level * 20) + a, 2400, 300)

@test
def lfo_vca_shape(s):
    """LFO 1 amount 100 on the VCA, the envelope out of the way (amount 0, level 0): each shape
    at a slow rate (values: shape) and a very slow one (10 + shape: frequency 10, a 15 s cycle)
    - does the VCA follow the LFO, or only its average?"""
    s.base(**{"VCA Env Amount": 0, "VCA Level": 0, "LFO 1 Destination": 24, "LFO 1 Amount": 100})
    for slow, f in ((0, 63), (1, 10)):
        s.both(param("LFO 1 Frequency", f), 40)
        for shape in range(5):
            s.both(param("LFO 1 Shape", shape), 80)
            s.note("lfo_vca_shape", "LFO 1 on the VCA by shape", 10 * slow + shape, 2400, 300)

@test
def lfo_hz(s):
    """LFO 1 triangle on OscAll Freq (amount 20) at Frequency 0 - 150: the vibrato's rate, read
    from the pitch track (tools/compare/lfo_track.py)."""
    s.base(**DIGITAL3, **{"LFO 1 Destination": 5, "LFO 1 Amount": 20, "LFO 1 Shape": 0})   # a sine, for a clean pitch track
    for v in (0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 110):
        s.both(param("LFO 1 Frequency", v), 80)
        s.note("lfo_hz", "LFO 1 Frequency (vibrato)", v, 9000 if v < 20 else 4000, 250)

@test
def delay_time(s):
    """Delay 1 Time 90 - 150 at level 100 (below 94 the steps are tuned semitones, under 31 ms,
    too short to tell from the blip): a 20 ms blip, then the time to its first echo."""
    timed(s, "delay_time", "Delay 1 Time", "Delay 1 Time", list(range(90, 151, 6)), "echo", 20, 1500,
          **{"Delay 1 Level": 100, "Delay Feedback 1": 0, "VCA Env Release": 0})

@test
def lfo_level(s):
    """LFO 1 Frequency 30 - 150 on OscAll Level (triangle, amount 100): the wobble's rate."""
    timed(s, "lfo_level", "LFO 1 Frequency (on OscAll Level)", "LFO 1 Frequency", list(range(30, 151, 20)), "lfo", 2500, 300,
          **{"LFO 1 Destination": 10, "LFO 1 Amount": 100, "LFO 1 Shape": 0})

@test
def delay_level(s):
    """Delay 1 Level 10 - 100 (time 126, about 500 ms): the echo's level against the blip's, dB."""
    timed(s, "delay_level", "Delay 1 Level (time 126)", "Delay 1 Level", list(range(10, 101, 10)), "echo_db", 20, 900,
          **{"Delay 1 Time": 126, "Delay Feedback 1": 0, "VCA Env Release": 0})

@test
def delay_fb1(s):
    """Delay Feedback 1 10 - 100 (tap 1 at level 100, time 102, about 40 ms): how much each echo
    is below the one before, dB."""
    timed(s, "delay_fb1", "Delay Feedback 1 (level 100, time 108)", "Delay Feedback 1", list(range(10, 101, 10)), "echo_ratio",
          20, 1200, **{"Delay 1 Time": 108, "Delay 1 Level": 100, "VCA Env Release": 0})

@test
def delay_fb2(s):
    """Delay Feedback 2 10 - 100 (back into the filter; tap 1 at level 100, time 108, Feedback 1 0):
    how much each echo is below the one before, dB."""
    timed(s, "delay_fb2", "Delay Feedback 2 (level 100, time 108)", "Delay Feedback 2", list(range(10, 101, 10)), "echo_ratio",
          20, 1200, **{"Delay 1 Time": 108, "Delay 1 Level": 100, "Delay Feedback 1": 0, "VCA Env Release": 0})

@test
def fb_open(s):
    """The two delay feedbacks with the amplifier held open (VCA Level 100): an Env 3 blip on
    Osc 1 Level is the only source, Delay 1 at level 100, time 108; Feedback 2 0 - 100 with
    Feedback 1 at 0 (values 0 - 100), then at 57 (values 1000 - 1100) - does the loop through the
    filter sustain, and how loud?"""
    for fb1 in (0, 57):
        s.base(**{"Osc 1 Level": 0, "Osc 2 Level": 0, "VCA Level": 100, "Env 3 Destination": 6,
                  "Env 3 Amount": 199, "Env 3 Attack": 0, "Env 3 Decay": 10, "Env 3 Sustain": 0,
                  "Delay 1 Time": 108, "Delay 1 Level": 100, "Delay Feedback 1": fb1})
        for v in (0, 20, 40, 60, 80, 100):
            s.both(param("Delay Feedback 2", v), 80)
            s.note("fb_open", f"Delay Feedback 2 (open VCA, Feedback 1 {fb1})", v + 1000 * (fb1 > 0), 2000, 600)

@test
def fb_key(s):
    """The tuned loop (frequency 24, amount 80, no oscillators) played at keys 36, 48 and 60
    (values: the key), then at key 48 with Key Off (value 0): does its pitch follow the keys?"""
    loop = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Feedback Frequency": 24, "Feedback Amount": 80, "Voice Volume": 20}
    s.base(**loop)
    for k in (36, 48, 60):
        s.note("fb_key", "Feedback loop pitch by key (freq 24)", k, 900, 400, key=k)
    s.base(**loop, **{"Key Off / Transpose": 0})
    s.note("fb_key", "Feedback loop pitch by key (freq 24)", 0, 900, 400)

@test
def fb_low(s):
    """The loop at Feedback Frequency 0 through bank 1 program 4's filter (2 pole, 121, its filter
    envelope, an Env 3 blip of noise; values 50 - 100: the amount), then through an open 4-pole
    filter (values 1050 - 1100) - which harmonic of the 33 Hz loop sings?"""
    blip = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Feedback Frequency": 0, "Voice Volume": 100,
            "Env 3 Destination": 11, "Env 3 Amount": 198, "Env 3 Attack": 0, "Env 3 Decay": 17, "Env 3 Sustain": 0}
    for open_, f in ((0, {"Filter Frequency": 121, "2/4 Pole": 0, "Filter Env Decay": 38, "Filter Env Sustain": 46,
                          "Filter Env Release": 15}), (1, {})):
        s.base(**blip, **f)
        for a in (50, 54, 60, 70, 80, 100):
            s.both(param("Feedback Amount", a), 80)
            s.note("fb_low", "Feedback Frequency 0 (prog 4 filter / open)", a + 1000 * open_, 1200, 500)

@test
def fb_vol(s):
    """Where the loop starts to sing against Voice Volume: Feedback Frequency 24 (values: amount
    40 - 60 + 1000 x volume step) at Voice Volume 20, 60, 100, then Feedback Frequency 0 and 12 at
    volume 20 (values 4000 + amount, 5000 + amount). Does the volume sit inside the loop?"""
    loop = {"Osc 1 Level": 0, "Osc 2 Level": 0}
    for i, vol in enumerate((20, 60, 100)):
        s.base(**loop, **{"Feedback Frequency": 24, "Voice Volume": vol})
        for a in (40, 44, 48, 52, 56, 60):
            s.both(param("Feedback Amount", a), 80)
            s.note("fb_vol", "Feedback Amount by Voice Volume", 1000 * i + a, 900, 400)
    for j, f in ((4, 0), (5, 12)):
        s.base(**loop, **{"Feedback Frequency": f, "Voice Volume": 20})
        for a in (40, 44, 48, 52, 56, 60):
            s.both(param("Feedback Amount", a), 80)
            s.note("fb_vol", "Feedback Amount by Voice Volume", 1000 * j + a, 1200, 400)

@test
def shapes(s):
    """Osc 1 + 2 Shape through an open filter: saw (0), triangle (1), saw/tri (2), then pulse
    widths 3 - 102."""
    s.base()
    for v in (0, 1, 2, 3, 10, 25, 40, 52, 65, 80, 95, 102):
        s.both(param("Osc 1 Shape", v), 0)
        s.both(param("Osc 2 Shape", v), 80)
        s.note("shapes", "Osc 1/2 Shape", v, 800, 300)

HELD_SQUARE = {"LFO 1 Shape": 3, "LFO 1 Frequency": 0}   # a square at 30 s a cycle, restarted by each note: a constant

@test
def lfo_pitch(s):
    """LFO 1 (square at frequency 0, key synced: one value for the whole note) on OscAll Freq,
    amount 0 - 100: the pitch it moves the oscillators to."""
    s.base(**HELD_SQUARE, **{"LFO 1 Destination": 5})
    for a in range(0, 101, 10):
        s.both(param("LFO 1 Amount", 100 + a if a else 0), 80)
        s.note("lfo_pitch", "LFO 1 Amount on OscAll Freq (held square)", a, 800, 300)

@test
def lfo_filter(s):
    """LFO 1 held the same way on the Filter, the filter singing at cutoff 60: how far it moves the cutoff."""
    s.base(**HELD_SQUARE, **SINGING, **{"LFO 1 Destination": 20, "Filter Frequency": 60})
    for a in range(0, 101, 10):
        s.both(param("LFO 1 Amount", 100 + a if a else 0), 80)
        s.note("lfo_filter", "LFO 1 Amount on Filter (held square, singing)", a, 900, 300)

@test
def modwheel(s):
    """Mod 1: the mod wheel (at full, CC 1 = 127) on OscAll Freq, amount 99 - 198 (0 - +99): the pitch."""
    s.base(**{"Mod 1 Source": 15, "Mod 1 Destination": 5})
    s.both([0xB0, 1, 127], 50)
    for a in (0, 5, 10, 20, 30, 40, 50, 60, 80, 99):
        s.both(param("Mod 1 Amount", 99 + a), 80)
        s.note("modwheel", "Mod 1 Amount (mod wheel full, OscAll Freq)", a, 800, 300)
    s.both([0xB0, 1, 0], 50)

@test
def velocity(s):
    """VCA Velocity 100: notes at velocity 16 - 127, the level each gives."""
    s.base(**{"VCA Velocity": 100})
    for v in (16, 32, 48, 64, 80, 96, 112, 127):
        s.note("velocity", "Note velocity (VCA Velocity 100)", v, 700, 300, vel=v)

TRIANGLES = {"Osc 1 Shape": 1, "Osc 2 Shape": 1}   # clean zero crossings for pitch tracking

@test
def lfo_depth(s):
    """LFO 1 triangle at about 1 Hz (frequency 56) on OscAll Freq, amount 0 - 100: half the pitch
    swing it causes, semitones."""
    timed(s, "lfo_depth", "LFO 1 Amount on OscAll Freq (triangle ~1 Hz)", "LFO 1 Amount", [0, 5, 10, 20, 30, 50, 75, 100],
          "pitch_swing", 2500, 300, **TRIANGLES, **{"LFO 1 Destination": 5, "LFO 1 Frequency": 56, "LFO 1 Shape": 0})

@test
def lfo_cutoff(s):
    """LFO 1 triangle at about 1 Hz on the Filter, the filter singing at cutoff 70: half the swing of
    its pitch, semitones (how far the LFO moves the cutoff)."""
    timed(s, "lfo_cutoff", "LFO 1 Amount on Filter (singing, ~1 Hz)", "LFO 1 Amount", [0, 5, 10, 20, 30, 50],
          "pitch_swing", 2500, 300, **SINGING, **{"Filter Frequency": 70, "LFO 1 Destination": 20, "LFO 1 Frequency": 56,
                                                  "LFO 1 Shape": 0})

@test
def pitchbend(s):
    """The pitch wheel at full up (E0 7F 7F) at Pitch Wheel Range 0 - 12: the pitch."""
    s.base()
    for r in (0, 2, 5, 7, 12):
        s.both(param("Pitch Wheel Range", r), 30)
        s.both([0xE0, 0x7F, 0x7F], 50)
        s.note("pitchbend", "Pitch Wheel Range (wheel full up)", r, 700, 200)
        s.both([0xE0, 0x00, 0x40], 100)

@test
def pressure(s):
    """Pressure Amount 99 - 198 on OscAll Freq with channel pressure at full: the pitch."""
    s.base(**{"Pressure Destination": 5})
    for a in (0, 5, 10, 20, 40):
        s.both(param("Pressure Amount", 99 + a), 30)
        s.both([0xD0, 127], 50)
        s.note("pressure", "Pressure Amount (full pressure, OscAll Freq)", a, 700, 200)
        s.both([0xD0, 0], 100)

@test
def highpass(s):
    """Highpass Filter 0 - 99 (before the lowpass) and 100 - 199 (after the amplifier) on a C3 saw
    (osc frequency 0), lowpass open: level and brightness."""
    s.base(**{"Osc 1 Frequency": 0, "Osc 2 Frequency": 0})
    for v in (0, 11, 22, 33, 44, 55, 66, 77, 88, 99, 111, 133, 155, 177, 199):
        s.both(param("Highpass Filter", v), 80)
        s.note("highpass", "Highpass Filter (C3 saw)", v, 700, 300)

@test
def highpass_mod(s):
    """Env 3 held at full on the highpass (Highpass Filter 1, a 131 Hz saw): Env 3 Amount +5 -
    +99 (values: the amount) - how far a unit of modulation moves the highpass."""
    s.base(**{"Key Off / Transpose": 1, "Osc 2 Level": 0, "Highpass Filter": 1, "Env 3 Destination": 23,
              "Env 3 Attack": 0, "Env 3 Decay": 0, "Env 3 Sustain": 100})
    for a in (0, 5, 10, 20, 35, 50, 75, 99):
        s.both(param("Env 3 Amount", 99 + a), 80)
        s.note("highpass_mod", "Env 3 (held) on the highpass", a, 700, 250)

@test
def highpass_lfo(s):
    """LFO 1 key-synced (amount 100 + a), slow (frequency 10), on the highpass from step 1, a 131 Hz
    saw: square (values: a) and triangle (1000 + a) - the square's first half and the triangle's
    rise, against Env 3 on the same (highpass_mod)."""
    for tri in (0, 1):
        s.base(**{"Key Off / Transpose": 1, "Osc 2 Level": 0, "Highpass Filter": 1, "LFO 1 Destination": 23,
                  "LFO 1 Shape": 0 if tri else 3, "LFO 1 Frequency": 10})
        for a in (10, 25, 50, 75):
            s.both(param("LFO 1 Amount", 100 + a), 80)
            s.note("highpass_lfo", "LFO 1 key synced on the highpass", 1000 * tri + a, 900, 250)
        s.both(param("LFO 1 Frequency", 90), 40)   # free and quick (8 Hz): whatever its phase, it moves
        for a in (25, 50):
            s.both(param("LFO 1 Amount", a), 80)
            s.note("highpass_lfo", "LFO 1 free (8 Hz) on the highpass", 2000 + 1000 * tri + a, 900, 250)
        if False:
            s.note("highpass_lfo", "LFO 1 key synced on the highpass", 1000 * tri + a, 900, 250)

@test
def highpass_lfo_depth(s):
    """LFO 1 reverse saw key synced (it starts each note at its top), slow (frequency 10), on the
    highpass from step 1 under a 131 Hz saw: amounts 5 - 50 (values: the amount) - how far an LFO
    moves the highpass, against Env 3 (highpass_mod)."""
    s.base(**{"Key Off / Transpose": 1, "Osc 2 Level": 0, "Highpass Filter": 1, "LFO 1 Destination": 23,
              "LFO 1 Shape": 1, "LFO 1 Frequency": 10})
    for a in (5, 10, 20, 35, 50):
        s.both(param("LFO 1 Amount", 100 + a), 80)
        s.note("highpass_lfo_depth", "LFO 1 reverse saw (key synced) on the highpass", a, 700, 250)

@test
def cutoff_mod(s):
    """Env 3 held at full on the Filter (the filter singing at cutoff 70, no oscillators): Env 3
    Amount +5 - +40 (values: the amount) - the singing pitch shows how far a unit of modulation
    moves the cutoff, against the LFO on it (lfo_cutoff: half the swing at amount a)."""
    s.base(**SINGING, **{"Filter Frequency": 70, "Env 3 Destination": 20, "Env 3 Attack": 0, "Env 3 Decay": 0,
                         "Env 3 Sustain": 100})
    for a in (0, 5, 10, 20, 30, 40):
        s.both(param("Env 3 Amount", 99 + a), 80)
        s.note("cutoff_mod", "Env 3 (held) on the Filter, singing", a, 800, 250)

@test
def env3_dests(s):
    """Env 3 held at full on other destinations, amounts +10 / +25 / +50 (values: destination x 100
    + amount, 0 the destination at rest): Osc 1 width (13) on a 10 % pulse, Osc 1 level (6) from
    20, the feedback loop's frequency (26) singing at 12, resonance (22) from 40 at cutoff 80,
    and pan (25) - how far a unit of modulation moves each."""
    held = {"Env 3 Attack": 0, "Env 3 Decay": 0, "Env 3 Sustain": 100}
    cases = [
        (13, {"Osc 1 Shape": 13, "Osc 2 Level": 0}),
        (6, {"Osc 1 Level": 20, "Osc 2 Level": 0}),
        (26, {"Osc 1 Level": 0, "Osc 2 Level": 0, "Feedback Frequency": 12, "Feedback Amount": 80, "Voice Volume": 20}),
        (22, {"Osc 2 Level": 0, "Filter Frequency": 80, "Resonance": 40}),
        (25, {"Osc 2 Level": 0}),
    ]
    for dest, base in cases:
        s.base(**held, **base, **{"Env 3 Destination": dest})
        for a in (0, 10, 25, 50):
            s.both(param("Env 3 Amount", 99 + a), 80)
            s.note("env3_dests", f"Env 3 (held) on destination {dest}", dest * 100 + a, 900, 250)

@test
def env3_dests2(s):
    """Env 3 held at full on more destinations, amounts +10 / +25 / +50 (values: destination x 100
    + amount): noise level (11) with the oscillators off, FM 4 -> 3 (16) on osc 3's sine, and
    Filter Env Amount (48) with the filter singing at 60 and its envelope held at full, amount 0
    (+10 on top of the parameter: 99 + 10 = 109)."""
    held = {"Env 3 Attack": 0, "Env 3 Decay": 0, "Env 3 Sustain": 100}
    cases = [
        (11, {"Osc 1 Level": 0, "Osc 2 Level": 0}),
        (16, dict(DIGITAL3, **{"Osc 4 Frequency": 55})),
        (48, dict(SINGING, **{"Filter Frequency": 60, "Filter Env Amount": 109, "Filter Env Attack": 0,
                              "Filter Env Decay": 0, "Filter Env Sustain": 100})),
    ]
    for dest, base in cases:
        s.base(**held, **base, **{"Env 3 Destination": dest})
        for a in (0, 10, 25, 50):
            s.both(param("Env 3 Amount", 99 + a), 80)
            s.note("env3_dests2", f"Env 3 (held) on destination {dest}", dest * 100 + a, 900, 250)

@test
def env3_dests3(s):
    """Env 3 held at full on: LFO 1 frequency (38) - vibrato at 50 (2.4 Hz), read with
    lfo_track.py; LFO 1 amount (43) - vibrato at 70 amount 10; Feedback Amount (27) - the loop at
    frequency 24, amount 40 (silent); Ring Mod 4 -> 3 (18) on osc 3's sine. Amounts +10 / +25 /
    +50 (values: destination x 100 + amount)."""
    held = {"Env 3 Attack": 0, "Env 3 Decay": 0, "Env 3 Sustain": 100}
    vib = dict(DIGITAL3, **{"LFO 1 Destination": 5, "LFO 1 Shape": 0})
    cases = [
        (38, dict(vib, **{"LFO 1 Frequency": 50, "LFO 1 Amount": 20}), 3000),
        (43, dict(vib, **{"LFO 1 Frequency": 70, "LFO 1 Amount": 10}), 2000),
        (27, {"Osc 1 Level": 0, "Osc 2 Level": 0, "Feedback Frequency": 24, "Feedback Amount": 40, "Voice Volume": 20}, 1200),
        (18, dict(DIGITAL3, **{"Osc 4 Frequency": 43}), 900),
    ]
    for dest, base, on in cases:
        s.base(**held, **base, **{"Env 3 Destination": dest})
        for a in (0, 10, 25, 50):
            s.both(param("Env 3 Amount", 99 + a), 80)
            s.note("env3_dests3", f"Env 3 (held) on destination {dest}", dest * 100 + a, on, 250)

@test
def env_rate(s):
    """Env 3 held at full on Env 2 (VCA) Rate (53), the VCA decaying (decay 60, sustain 0): amounts
    -50 / -25 / 0 / +25 / +50 (values: 100 + amount) - how a rate modulation stretches the stages."""
    s.base(**{"VCA Env Decay": 60, "VCA Env Sustain": 0, "Env 3 Destination": 53, "Env 3 Attack": 0,
              "Env 3 Decay": 0, "Env 3 Sustain": 100})
    for a in (-50, -25, 0, 25, 50):
        s.both(param("Env 3 Amount", 99 + a), 80)
        s.note("env_rate", "Env 3 (held) on the VCA envelope's rate", 100 + a, 3000, 300, metric="decay")

@test
def filter_vel(s):
    """Filter Velocity 100, Filter Env Amount +40 (139) from cutoff 40 held (sustain 100): notes at
    velocity 16 - 127, the brightness each gives."""
    s.base(**{"Filter Velocity": 100, "Filter Env Amount": 139, "Filter Frequency": 40, "Filter Env Sustain": 100,
              "Filter Env Decay": 0})
    for v in (16, 32, 64, 96, 127):
        s.note("filter_vel", "Note velocity (Filter Velocity 100, env +40)", v, 700, 300, vel=v)

@test
def dist_low(s):
    """Distortion 0 - 20 in small steps (volume 20, saw through cutoff 100): where the drive starts."""
    sweep(s, "dist_low", "Distortion 0 - 20 (volume 20)", "Distortion", [0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20],
          **{"Filter Frequency": 100, "Voice Volume": 20})

@test
def glide(s):
    """Osc 1 + 2 Glide 0 - 100: C3 held, C4 played over it (legato), the ms to cover 90 % of the
    octave. Triangles for clean pitch tracking."""
    s.base(**TRIANGLES, **{"Osc 1 Frequency": 0, "Osc 2 Frequency": 0})
    for g in (0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100):
        s.both(param("Osc 1 Glide", g), 0)
        s.both(param("Osc 2 Glide", g), 80)
        for p in (TEENSY, EVO):
            s.events.append((s.t, p, [0x90, 48, VEL]))
        s.t += 500
        start = s.t
        for p in (TEENSY, EVO):
            s.events.append((s.t, p, [0x90, 60, VEL]))
        s.t += 2500
        for p in (TEENSY, EVO):
            s.events.append((s.t, p, [0x80, 60, 0]))
            s.events.append((s.t, p, [0x80, 48, 0]))
        s.segments.append({"test": "glide", "label": "Osc 1/2 Glide (C3 to C4 legato)", "value": g, "on": start, "off": s.t,
                           "ports": [TEENSY, EVO], "end": s.t + 300, "metric": "glide"})
        s.t += 400

DIGITAL3 = {"Osc 1 Level": 0, "Osc 2 Level": 0, "Osc 3 Level": 50, "Osc 4 Level": 0}   # osc 3 alone, 4 running silent

@test
def fm43(s):
    """FM 4 -> 3, 0 - 100: oscillator 3 (sine, wave 1) alone, 4 (sine, an octave and a fifth up) modulating it."""
    sweep(s, "fm43", "FM 4 -> 3", "FM 4 -> 3", [0, 5, 10, 20, 30, 50, 70, 100], **DIGITAL3, **{"Osc 4 Frequency": 55})

@test
def ring43(s):
    """Ring Mod 4 -> 3, 0 - 100: oscillator 3 alone, 4 a fifth above."""
    sweep(s, "ring43", "Ring Mod 4 -> 3", "Ring Mod 4 -> 3", [0, 10, 25, 50, 75, 100], **DIGITAL3, **{"Osc 4 Frequency": 43})

@test
def sync21(s):
    """Sync 2 -> 1 off / on with osc 2 an octave and a fifth below osc 1 (osc 1 alone sounding):
    then osc frequency 1 swept 36 - 60 under sync."""
    s.base(**{"Osc 2 Level": 0, "Osc 2 Frequency": 17})
    s.note("sync21", "Sync off (osc 1 at 36)", -1, 700, 300)
    s.both(param("Sync 2->1", 1), 80)
    for f in (36, 42, 48, 54, 60):
        s.both(param("Osc 1 Frequency", f), 80)
        s.note("sync21", "Osc 1 Frequency under sync (osc 2 at 17)", f, 700, 300)

@test
def noise(s):
    """Noise Volume 0 - 100, oscillators off, filter open: the level law."""
    sweep(s, "noise", "Noise Volume", "Noise Volume", [0, 10, 20, 30, 40, 50, 60, 80, 100],
          **{"Osc 1 Level": 0, "Osc 2 Level": 0})

@test
def env3(s):
    """Env 3 Amount 99 - 198 on OscAll Freq, held at full (sustain 100): the pitch."""
    s.base(**{"Env 3 Destination": 5, "Env 3 Sustain": 100, "Env 3 Decay": 0, "Env 3 Attack": 0})
    for a in (0, 5, 10, 20, 40, 60):
        s.both(param("Env 3 Amount", 99 + a), 80)
        s.note("env3", "Env 3 Amount (held, OscAll Freq)", a, 700, 300)

@test
def seq_stopped(s):
    """Seq 1 Destination OscAll Freq, the sequencer stopped: step 1 of row 1 set to 0 - 100, one
    note each - does a stopped sequencer apply its step, and how far does a step move the pitch?"""
    s.base(**{"Seq 1 Destination": 5})
    for v in (0, 6, 12, 24, 48, 100):
        s.both(seqstep(0, v), 80)
        s.note("seq_stopped", "Seq 1 step 1 value (stopped, OscAll Freq)", v, 700, 300)

@test
def seq_step2(s):
    """The same with step 1 at 0 and step 2 set: which step does a stopped sequencer hold?"""
    s.base(**{"Seq 1 Destination": 5})
    s.both(seqstep(0, 0), 50)
    for v in (0, 12, 24):
        s.both(seqstep(1, v), 80)
        s.note("seq_step2", "Seq 1 step 2 value (step 1 at 0, stopped)", v, 700, 300)

@test
def digital(s):
    """Oscillators 3 and 4 alone (level 50), waveshapes 1 - 95 through an open filter: the dumped
    shapes should give the same spectrum on both."""
    s.base(**{"Osc 1 Level": 0, "Osc 2 Level": 0, "Osc 3 Level": 50, "Osc 4 Level": 50})
    for v in (0, 1, 2, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 94):
        s.both(param("Osc 3 Shape", v), 0)
        s.both(param("Osc 4 Shape", v), 80)
        s.note("digital", "Osc 3/4 Shape (waveshape number - 1)", v, 800, 300)

@test
def osclevel(s):
    """Oscillator level 0 - 100 into an open filter: the mixer and VCA gain law."""
    s.base()
    for v in range(0, 101, 10):
        s.both(param("Osc 1 Level", v), 0)
        s.both(param("Osc 2 Level", v), 80)
        s.note("osclevel", "Osc 1+2 Level", v, 700, 300)

@test
def distortion(s):
    """Distortion 0 - 199 on a saw through cutoff 100, Voice Volume 20 so the unit's output does
    not clip the core's input (at 80 it reached 0 dBFS)."""
    sweep(s, "distortion", "Distortion (volume 20)", "Distortion", list(range(0, 200, 20)) + [199],
          **{"Filter Frequency": 100, "Voice Volume": 20})

def programs(s, name, bank, progs):
    for prog in progs:
        s.both([0xB0, 32, bank], 0)
        s.both([0xC0, prog], 400)
        s.note(name, f"Bank {bank + 1} program", prog + 1, 1500, 1200)

# one parameter changed at a time from a factory program, to find what makes it sound as it does
VARY = [None, ("Feedback Amount", 0), ("Env 3 Amount", 99), ("2/4 Pole", 1), ("Filter Frequency", 164),
        ("Feedback Amount", 60), ("Feedback Frequency", 12), ("Voice Volume", 20), ("Filter Env Amount", 99),
        ("Key Off / Transpose", 37), ("Feedback Amount", 50), ("Filter Frequency", 80)]

def vary(s, name, bank, prog, changes=VARY):
    for i, change in enumerate(changes):
        s.both([0xB0, 32, bank], 0)
        s.both([0xC0, prog], 400)
        if change:
            s.both(param(*change), 80)
        s.note(name, f"Bank {bank + 1} program {prog + 1}: " + (f"{change[0]} {change[1]}" if change else "as stored"), i, 1500, 800)

@test
def vary_b1p4(s):
    """Bank 1 program 4 (the tuned loop at Feedback Frequency 0, amount 54) with one parameter
    changed at a time (values: the index into VARY, 0 as stored)."""
    vary(s, "vary_b1p4", 0, 3)

@test
def vary_b2p9(s):
    """Bank 2 program 9 (strong 25 - 100 Hz on the unit, none on the model) with one parameter
    changed at a time (values: the index, 0 as stored)."""
    vary(s, "vary_b2p9", 1, 8, [None, ("Grunge", 0), ("Feedback Amount", 0), ("Output Hack", 0), ("Distortion", 0),
                                ("Delay 1 Level", 0), ("Delay Feedback 2", 0), ("Delay Feedback 1", 0),
                                ("Key Off / Transpose", 37), ("Filter L/R Split", 0), ("Osc Slop", 0), ("Mod 1 Amount", 99)])

@test
def vary_b2p11(s):
    """Bank 2 program 11 (two saws at 131 Hz; the unit has more of the second harmonic) with one
    parameter changed at a time."""
    vary(s, "vary_b2p11", 1, 10, [None, ("Delay 1 Level", 0), ("Delay 2 Level", 0), ("Env 3 Amount", 99), ("Osc Slop", 0),
                                  ("Output Pan", 0), ("Highpass Filter", 0), ("Filter Velocity", 0), ("Osc 2 Level", 0),
                                  ("Osc 1 Level", 0), ("Filter Env Amount", 99), ("Filter Key Amount", 0)])

@test
def vary_b2p15(s):
    """Bank 2 program 15 (two saws and two digital waves; the unit's spectrum peaks an octave up)
    with one parameter changed at a time."""
    vary(s, "vary_b2p15", 1, 14, [None, ("Osc 1 Level", 0), ("Osc 2 Level", 0), ("Osc 3 Level", 0), ("Osc 4 Level", 0),
                                  ("Delay 1 Level", 0), ("Output Pan", 0), ("Highpass Filter", 0), ("Distortion", 0),
                                  ("Osc Slop", 0), ("Filter Env Amount", 99), ("Resonance", 0)])

@test
def vary_b2p9b(s):
    """Bank 2 program 9 again, the oscillators this time (the unit keeps a 23 Hz series under its
    note through every other change)."""
    vary(s, "vary_b2p9b", 1, 8, [None, ("Osc 1 Level", 0), ("Osc 2 Level", 0), ("Osc 3 Level", 0), ("Osc 4 Level", 0),
                                 ("LFO 3 Amount", 0), ("LFO 4 Amount", 0), ("Osc 3 Shape", 1), ("Velocity Amount", 99),
                                 ("Osc 1 Glide", 0), ("VCA Env Attack", 0), ("LFO 1 Amount", 0)])

@test
def vary_b1p3(s):
    """Bank 1 program 3 (synced LFO 1, a sawtooth, amount 93 on the highpass; LFO 2 synced on
    Delay 1 time) with one parameter changed at a time."""
    vary(s, "vary_b1p3", 0, 2, [None, ("LFO 1 Amount", 0), ("Highpass Filter", 0), ("LFO 1 Frequency", 100),
                                ("LFO 1 Shape", 0), ("LFO 1 Amount", 30), ("LFO 2 Amount", 0), ("Feedback Amount", 0),
                                ("Delay 1 Level", 0), ("LFO 1 Frequency", 156), ("Program Tempo", 30), ("In Peak Amount", 99)])

@test
def vary_b1p8(s):
    """Bank 1 program 8 (synced LFO 2, a reverse saw at 50 on the highpass) with one parameter
    changed at a time - around the synced LFO."""
    vary(s, "vary_b1p8", 0, 7, [None, ("LFO 2 Amount", 0), ("LFO 2 Frequency", 100), ("LFO 2 Frequency", 156),
                                ("LFO 2 Shape", 0), ("LFO 2 Shape", 2), ("LFO 2 Shape", 3), ("LFO 2 Amount", 150),
                                ("Trigger Select", 0), ("Program Tempo", 250), ("Highpass Filter", 0), ("FM 4 -> 3", 0)])

@test
def input_check(s):
    """WIRING: the Teensy's output into the Evolver's input, the Evolver's L / R out to the core's
    IN 1 / IN 2 (the "teensy" column is then the Evolver's LEFT, "evolver" its RIGHT). The Teensy
    plays a saw; the Evolver passes only its external input (oscillators off, Ext In Volume 100,
    the filter open), in each input mode (values: the mode)."""
    s.one(TEENSY, edit_buffer(base_program(**{"Osc 2 Level": 0})), 350)
    for mode in range(4):   # stereo, left to both, right to both, left audio / right control
        s.one(EVO, edit_buffer(base_program(**{"Osc 1 Level": 0, "Osc 2 Level": 0, "Ext In Volume": 100, "Ext In Mode": mode})), 350)
        s.note("input_check", "Ext In Mode (Teensy saw into the Evolver)", mode, 900, 300)
    s.one(EVO, edit_buffer(base_program(**{"Osc 1 Level": 0, "Osc 2 Level": 0, "Ext In Volume": 0})), 350)
    s.note("input_check", "Ext In Volume 0 (the floor)", 9, 900, 300)

@test
def wire_check(s):
    """WIRING (2026-11-29): the Evolver's L / R out into the Teensy's line in, the Teensy's out to
    the core's IN 1 / IN 2 ("teensy" column = the Teensy's LEFT out, "evolver" its RIGHT).
    1xx: the Evolver plays a saw (St1: osc 1 on its left, osc 2 an octave up on its right), the
    Teensy passes its external input alone, per Ext In Mode (values 100 + mode); 200: the Teensy's
    own saw, the Evolver silent; 300: the Evolver playing, the Teensy's input at 0 (the leak)."""
    evo_saws = base_program(**{"Osc 2 Frequency": 36, "Output Pan": 0})
    s.one(EVO, edit_buffer(evo_saws), 350)
    for mode in range(4):
        s.one(TEENSY, edit_buffer(base_program(**{"Osc 1 Level": 0, "Osc 2 Level": 0, "Ext In Volume": 100, "Ext In Mode": mode})), 350)
        s.note("wire_check", "the Evolver through the Teensy's input", 100 + mode, 1500, 300)
    s.one(EVO, edit_buffer(base_program(**{"Osc 1 Level": 0, "Osc 2 Level": 0})), 350)
    s.one(TEENSY, edit_buffer(base_program(**{"Osc 2 Level": 0})), 350)
    s.note("wire_check", "the Teensy's own saw", 200, 1500, 300)
    s.one(EVO, edit_buffer(evo_saws), 350)
    s.one(TEENSY, edit_buffer(base_program(**{"Osc 1 Level": 0, "Osc 2 Level": 0, "Ext In Volume": 0})), 350)
    s.note("wire_check", "the Evolver, the Teensy's input at 0", 300, 1500, 300)

# Filter Audio Mod's base: two saws, a low cutoff, each filter its own side (Output Pan St1)
AUDIO_MOD = {"Filter Frequency": 60, "Resonance": 0, "Filter Env Amount": 99, "Output Pan": 0}

PAN_BASE = {"Key Off / Transpose": 1, "Osc 2 Level": 0, "Filter Env Amount": 99, "Filter Frequency": 120}

@test
def pan_out(s):
    """Output Pan 0 - 6 (St1 St2 St3 mono rs3 rs2 rs1) with osc 1 alone - the left filter's
    signal only - 131 Hz saw (values: the setting), L and R of the Evolver."""
    s.one(EVO, edit_buffer(base_program(**PAN_BASE)), 350)
    for v in range(7):
        s.one(EVO, param("Output Pan", v), 80)
        s.note("pan_out", "Output Pan, osc 1 alone (L and R)", v, 700, 250, ports=(EVO,))

@test
def pan_mod(s):
    """Pan modulation from velocity (Velocity Destination 25 Pan, velocity 100), amount -99 .. +99,
    under Output Pan mono and St1, osc 1 alone (values: setting * 1000 + amount + 99)."""
    for op in (3, 0):
        s.one(EVO, edit_buffer(base_program(**dict(PAN_BASE, **{"Output Pan": op, "Velocity Destination": 25}))), 350)
        for amt in (0, 33, 66, 99, 132, 165, 198):
            s.one(EVO, param("Velocity Amount", amt), 80)
            s.note("pan_mod", "Pan from velocity (L and R)", op * 1000 + amt, 700, 250, ports=(EVO,))

HP_LIFT = {"Key Off / Transpose": 1, "Osc 2 Level": 0, "Env 3 Attack": 0, "Env 3 Decay": 0, "Env 3 Sustain": 100}

@test
def hp_lift(s):
    """Where the highpass's lift with modulation comes from (highpass_mod: Env 3 +5 on Highpass
    Filter 1 plays 3 dB over +0), 131 Hz saw, Evolver alone. Values: static Highpass Filter 0 - 11
    (v); Env 3 held on the highpass at Highpass Filter 0 (1000 + amount), 1 (2000 + amount) and
    20 (3000 + amount); Env 3 +5 / +10 on no destination (4005, 4010) and the VCA (5005, 5010)."""
    s.one(EVO, edit_buffer(base_program(**HP_LIFT)), 350)
    for v in (0, 1, 2, 3, 5, 8, 11):
        s.one(EVO, param("Highpass Filter", v), 80)
        s.note("hp_lift", "static Highpass Filter", v, 700, 250, ports=(EVO,))
    for k, hp in ((1, 0), (2, 1), (3, 20)):
        s.one(EVO, edit_buffer(base_program(**dict(HP_LIFT, **{"Highpass Filter": hp, "Env 3 Destination": 23}))), 350)
        for amt in (0, 1, 2, 3, 5, 7, 10, 15, 20):
            s.one(EVO, param("Env 3 Amount", 99 + amt), 80)
            s.note("hp_lift", "Env 3 held on the highpass", k * 1000 + amt, 700, 250, ports=(EVO,))
    for k, dest in ((4, 0), (5, 24)):
        s.one(EVO, edit_buffer(base_program(**dict(HP_LIFT, **{"Highpass Filter": 1, "Env 3 Destination": dest}))), 350)
        for amt in (0, 5, 10):
            s.one(EVO, param("Env 3 Amount", 99 + amt), 80)
            s.note("hp_lift", "Env 3 held, no destination / VCA", k * 1000 + amt, 700, 250, ports=(EVO,))

@test
def hp_lift2(s):
    """hp_lift finer and twice over (is it repeatable?): static Highpass Filter 0 - 12 (pass * 10000
    + v), Env 3 held +0 - +20 on Highpass Filter 1 (pass * 10000 + 1000 + amount)."""
    for rep in (0, 1):
        s.one(EVO, edit_buffer(base_program(**HP_LIFT)), 350)
        for v in range(13):
            s.one(EVO, param("Highpass Filter", v), 80)
            s.note("hp_lift2", "static Highpass Filter", rep * 10000 + v, 600, 200, ports=(EVO,))
        s.one(EVO, edit_buffer(base_program(**dict(HP_LIFT, **{"Highpass Filter": 1, "Env 3 Destination": 23}))), 350)
        for amt in range(21):
            s.one(EVO, param("Env 3 Amount", 99 + amt), 80)
            s.note("hp_lift2", "Env 3 held on the highpass", rep * 10000 + 1000 + amt, 600, 200, ports=(EVO,))

@test
def audio_mod2(s):
    """Filter Audio Mod 0 - 100 under a 131 Hz pair of saws (Key Off / Transpose 1), cutoff 30, 60
    and 90, resonance 0, 4 pole (values: cutoff * 1000 + amount), L and R of the Evolver alone."""
    for cut in (30, 60, 90):
        s.one(EVO, edit_buffer(base_program(**dict(AUDIO_MOD, **{"Key Off / Transpose": 1, "Filter Frequency": cut}))), 350)
        for a in (0, 25, 50, 75, 100):
            s.one(EVO, param("Filter Audio Mod", a), 80)
            s.note("audio_mod2", "Filter Audio Mod under 131 Hz (L and R)", cut * 1000 + a, 900, 300, ports=(EVO,))

@test
def audio_mod(s):
    """WIRING: the Evolver's L / R out on IN 1 / IN 2 (the "teensy" column its LEFT). Filter Audio
    Mod 0 - 100 on two saws through a low cutoff (60): osc 1 moves the left filter, osc 2 the
    right - how bright each side gets. The Evolver alone plays; compare with the model rendered
    on the host (model_probe)."""
    s.one(EVO, edit_buffer(base_program(**AUDIO_MOD)), 350)
    for a in (0, 20, 40, 60, 80, 100):
        s.one(EVO, param("Filter Audio Mod", a), 80)
        s.note("audio_mod", "Filter Audio Mod (L and R of the Evolver)", a, 900, 300, ports=(EVO,))

@test
def factory(s):
    """Bank 1 programs 1 - 16 (sequencer programs, Key Off; the sequencer stopped): a held note each."""
    programs(s, "factory", 0, range(16))

@test
def keyboard(s):
    """Bank 2 programs 1 - 24 - the keyboard bank, no sequences: a held note each."""
    programs(s, "keyboard", 1, range(24))

DEFAULT_TESTS = ["channels", "init", "pitch", "transpose", "envamt", "keyamt", "cutoff", "cutoff_low", "cutoff_res", "selfosc4", "selfosc2", "resonance", "selfosc_cutoff",
                 "osclevel", "distortion", "fbamount", "fbfreq", "fbprog",
                 "vca_attack", "vca_decay", "vca_release", "lfo_level", "lfo_sync", "lfo_sync_pitch", "lfo_vca", "lfo_vca_shape", "lfo_hz", "delay_time", "delay_sync", "delay_level", "delay_fb1", "delay_fb2", "shapes", "lfo_depth", "lfo_cutoff", "modwheel", "pitchbend", "pressure", "velocity", "highpass", "highpass_mod", "highpass_lfo", "highpass_lfo_depth", "cutoff_mod", "env3_dests", "env3_dests2", "env3_dests3", "env_rate", "filter_vel", "filter_vel2", "filter_drive", "pulse_dc", "dist_low", "glide", "fm43", "ring43", "sync21", "noise", "env3", "seq_stopped", "seq_step2", "fb_open", "fb_key", "fb_low", "fb_vol", "vary_b1p4", "vary_b2p9", "vary_b2p11", "vary_b2p15", "vary_b2p9b", "vary_b1p3", "vary_b1p8", "digital", "factory", "keyboard"]

# ---------------------------------------------------------------- running it
REMOTE = r'''
set -u
cd /tmp/evocmp
gcc -O2 -Wall -o evo_play evo_play.c -lasound || exit 1
TEENSY=$(amidi -l | awk '/Teensy MIDIx4 MIDI 1/{print $2; exit}')
EVO=$(amidi -l | awk '/ROMIO MIDI 2/{print $2; exit}')
[ -n "$TEENSY" ] && [ -n "$EVO" ] || { echo "ports: teensy=$TEENSY evolver=$EVO"; amidi -l; exit 1; }
was=0
systemctl is-active -q groovecan && was=1 && sudo systemctl stop groovecan && sleep 1.5
# the Evolver's main (global) parameters, kept to put back: Master Transpose shifts every note
python3 -I - "$EVO" > main.txt <<"PY"
import os, select, subprocess, sys, time
port = sys.argv[1]
card = port.split(":")[1].split(",")[0]
fd = os.open(f"/dev/snd/midiC{card}D0", os.O_RDONLY | os.O_NONBLOCK)
subprocess.run(["amidi", "-p", port, "-S", "F0 01 20 01 0E F7"])
buf, end = bytearray(), time.monotonic() + 1.5
while time.monotonic() < end:
    if select.select([fd], [], [], 0.05)[0]:
        try: buf += os.read(fd, 4096)
        except BlockingIOError: pass
i = buf.find(b"\xf0\x01\x20\x01\x0f")
if i >= 0:
    nib = list(buf[i + 5:buf.find(b"\xf7", i)])
    print(" ".join(str(nib[2 * k] | (nib[2 * k + 1] << 4)) for k in range(len(nib) // 2)))
PY
MAIN=$(cat main.txt)
echo "evolver main parameters: $MAIN"
TRANSPOSE=$(echo "$MAIN" | awk '{print $4}')
put_main() { amidi -p "$EVO" -S "F0 01 20 01 09 $(printf '%02X %02X %02X' $1 $(($2 & 15)) $(($2 >> 4))) F7"; }
[ -n "$TRANSPOSE" ] && [ "$TRANSPOSE" != 36 ] && put_main 3 36 && echo "master transpose $TRANSPOSE -> 36 for the run"
trap '[ -n "$TRANSPOSE" ] && put_main 3 $TRANSPOSE; [ $was = 1 ] && sudo systemctl start groovecan' EXIT
arecord -q -D hw:CODEC -c 2 -r 48000 -f S16_LE -d DURATION rec.wav &
REC=$!
sleep 0.3
./evo_play schedule.txt "$TEENSY" "$EVO"
wait $REC
echo "recorded $(stat -c %s rec.wav) bytes; teensy $TEENSY evolver $EVO"
'''

def run(host, names, out):
    s = Schedule()
    s.one(TEENSY, [0xB0, 102, 0], 0)   # the poly link off: the unit is one mono voice, so instance A plays every note
    s.both([0xB0, 123, 0], 0)   # all notes off: nothing left sounding from before
    s.both([0xB0, 121, 0], 200)
    for n in names:
        TESTS[n](s)
        s.t += 500
    s.one(TEENSY, [0xB0, 102, 127], 0)   # the poly link back on
    for port, (bank, prog) in RESTORE.items():   # back where they were
        s.one(port, [0xB0, 32, bank], 0)
        s.one(port, [0xC0, prog], 0)
    s.t += 300
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "schedule.txt"), "w") as f:
        for t, port, msg in sorted(s.events, key=lambda e: (e[0], e[1])):
            f.write(f"{t} {port} " + " ".join(f"{b:02X}" for b in msg) + "\n")
    duration = int(s.t / 1000) + 3
    json.dump({"segments": s.segments, "tests": names, "duration": duration,
               "base": base_program(), "when": time.strftime("%Y-%m-%d %H:%M")},
              open(os.path.join(out, "plan.json"), "w"), indent=1)
    print(f"{len(s.events)} messages, {len(s.segments)} notes, {duration} s")
    subprocess.run(["ssh", host, "mkdir -p /tmp/evocmp"], check=True)
    subprocess.run(["scp", "-q", os.path.join(HERE, "evo_play.c"), os.path.join(out, "schedule.txt"),
                    f"{host}:/tmp/evocmp/"], check=True)
    r = subprocess.run(["ssh", host, "bash -s"], input=REMOTE.replace("DURATION", str(duration)), text=True)
    if r.returncode:
        sys.exit("the run failed")
    subprocess.run(["scp", "-q", f"{host}:/tmp/evocmp/rec.wav", os.path.join(out, "rec.wav")], check=True)
    analyse(out)

# ---------------------------------------------------------------- measuring
def read_wav(path):
    w = wave.open(path)
    assert w.getnchannels() == 2 and w.getsampwidth() == 2, "2-channel 16-bit"
    raw = w.readframes(w.getnframes())
    v = struct.unpack("<%dh" % (len(raw) // 2), raw)
    return [x / 32768.0 for x in v[0::2]], [x / 32768.0 for x in v[1::2]]

def fft(x):
    n = len(x)
    a = [complex(v) for v in x]
    j = 0
    for i in range(1, n):   # bit reversal
        bit = n >> 1
        while j & bit:
            j ^= bit
            bit >>= 1
        j |= bit
        if i < j:
            a[i], a[j] = a[j], a[i]
    size = 2
    while size <= n:
        w = cmath.exp(-2j * math.pi / size)
        half = size // 2
        tw = [w ** k for k in range(half)]
        for start in range(0, n, size):
            for k in range(half):
                u = a[start + k]
                t = a[start + k + half] * tw[k]
                a[start + k] = u + t
                a[start + k + half] = u - t
        size *= 2
    return a

N = 8192
HANN = [0.5 - 0.5 * math.cos(2 * math.pi * i / (N - 1)) for i in range(N)]

def spectrum(x):
    """Mean power spectrum of the frames that fit in x (8192, half overlapping)."""
    acc, frames = [0.0] * (N // 2), 0
    for s in range(0, max(1, len(x) - N + 1), N // 2):
        seg = x[s:s + N]
        if len(seg) < N:
            seg = seg + [0.0] * (N - len(seg))
        m = sum(seg) / N
        f = fft([(v - m) * h for v, h in zip(seg, HANN)])
        for k in range(N // 2):
            acc[k] += abs(f[k]) ** 2
        frames += 1
        if frames >= 3:
            break
    return [a / frames for a in acc]

BANDS = [25 * 2 ** (i / 3) for i in range(30)]   # third octaves, 25 Hz - 12.7 kHz

def features(x):
    if not x:
        return None
    rms = math.sqrt(sum(v * v for v in x) / len(x)) + 1e-12
    p = spectrum(x)
    hz = RATE / N
    lo = int(30 / hz)
    total = sum(p[lo:]) + 1e-30
    centroid = sum(k * hz * p[k] for k in range(lo, len(p))) / total
    run, roll = 0.0, 0
    for k in range(lo, len(p)):
        run += p[k]
        if run >= 0.85 * total:
            roll = k
            break
    peak = max(range(lo, len(p)), key=lambda k: p[k])
    # the peak's prominence: its power over the median of the spectrum around it, dB
    around = sorted(p[max(lo, peak - 200):peak + 200])
    prominence = 10 * math.log10(p[peak] / (around[len(around) // 2] + 1e-30))
    bands = []
    for f0 in BANDS:
        a, b = int(f0 / 2 ** (1 / 6) / hz), int(f0 * 2 ** (1 / 6) / hz) + 1
        bands.append(10 * math.log10(sum(p[a:b]) / total + 1e-15))
    fine = peak
    if lo < peak < len(p) - 1 and p[peak - 1] > 0 and p[peak + 1] > 0:
        a, b, c = (math.log(p[peak - 1]), math.log(p[peak]), math.log(p[peak + 1]))
        den = a - 2 * b + c
        if den < 0:
            fine = peak + 0.5 * (a - c) / den
    return {"rms_db": 20 * math.log10(rms), "centroid": centroid, "rolloff": roll * hz,
            "peak": peak * hz, "pitch": fine * hz, "prominence": prominence, "bands": bands}

def envelope(x, a, b, frame=240):
    return [math.sqrt(sum(v * v for v in x[i:i + frame]) / frame) for i in range(max(0, a), max(0, b) - frame, frame)]

def timing(x, on, off, end, metric, noise):
    """A timing measure in ms (or Hz for "lfo") over a note: on/off/end are sample indices."""
    fr = 240 / RATE * 1000   # ms a frame
    env = envelope(x, on - RATE // 20, end)
    if not env:
        return None
    lead = RATE // 20 // 240   # frames before the note-on
    peak = max(env)
    if peak < 4 * noise:
        return None
    if metric == "attack":
        t10 = next((i for i, v in enumerate(env) if v >= 0.1 * peak), None)
        t90 = next((i for i, v in enumerate(env) if v >= 0.9 * peak), None)
        return None if t10 is None or t90 is None else (t90 - t10) * fr
    if metric == "decay":
        ip = env.index(peak)
        t = next((i for i in range(ip, len(env)) if env[i] <= peak * 0.1), None)
        return None if t is None else (t - ip) * fr
    if metric == "release":
        k = lead + int((off - on) / 240)
        if k >= len(env):
            return None
        ref = max(env[max(0, k - 4):k + 1])
        t = next((i for i in range(k, len(env)) if env[i] <= ref * 0.1), None)
        return None if t is None else (t - k) * fr
    if metric == "lfo":
        a, b = lead + int(0.3 * RATE / 240), lead + int((off - on) / 240) - 2
        seg = env[a:b]
        if len(seg) < 10:
            return None
        m = sum(seg) / len(seg)
        ups = [i for i in range(1, len(seg)) if seg[i - 1] < m <= seg[i]]
        if len(ups) < 2:
            return 0.0
        return (len(ups) - 1) / ((ups[-1] - ups[0]) * fr / 1000)
    if metric == "glide":   # ms from the second note until the pitch is 90 % of the way (in semitones)
        frame, hop = int(0.02 * RATE), int(0.005 * RATE)
        track = []
        for i in range(on - int(0.2 * RATE), off - frame, hop):
            seg = x[i:i + frame]
            m = sum(seg) / len(seg)
            ups = [k for k in range(1, len(seg)) if seg[k - 1] < m <= seg[k]]
            track.append((i, (len(ups) - 1) / ((ups[-1] - ups[0]) / RATE) if len(ups) >= 3 else None))
        before = [f for i, f in track if i < on - frame and f]
        after = [f for i, f in track if i > off - int(0.3 * RATE) and f]
        if not before or not after:
            return None
        f0, f1 = sorted(before)[len(before) // 2], sorted(after)[len(after) // 2]
        target = math.log2(f0) + 0.9 * (math.log2(f1) - math.log2(f0))
        for i, f in track:
            if i >= on and f and (math.log2(f) - target) * (1 if f1 > f0 else -1) >= 0:
                return (i + frame / 2 - on) / RATE * 1000
        return None
    if metric == "pitch_swing":   # half the swing of the pitch over the steady part, semitones
        a, b = on + int(0.3 * RATE), off - int(0.05 * RATE)
        frame = int(0.04 * RATE)
        pitches = []
        for i in range(a, b - frame, frame // 2):
            seg = x[i:i + frame]
            m = sum(seg) / len(seg)
            ups = [k for k in range(1, len(seg)) if seg[k - 1] < m <= seg[k]]
            if len(ups) >= 3:
                pitches.append((len(ups) - 1) / ((ups[-1] - ups[0]) / RATE))
        if len(pitches) < 4:
            return None
        pitches.sort()
        lo, hi = pitches[len(pitches) // 20], pitches[-1 - len(pitches) // 20]   # the 5 % at either end aside
        return 6.0 * math.log2(hi / lo)
    if metric in ("echo_db", "echo_ratio"):
        blip_end = lead + int((off - on) / 240) + 4
        blip = max(env[:blip_end]) if env[:blip_end] else 0
        tail = env[blip_end:]
        if not tail or blip <= 0 or max(tail) < 3 * noise:
            return None
        i1 = blip_end + tail.index(max(tail))
        if metric == "echo_db":
            return 20 * math.log10(env[i1] / blip)
        d = i1 - lead   # frames from the blip to the first echo: the next is as far again
        window = env[i1 + d // 2:i1 + d + d // 2]
        if not window or max(window) < 2 * noise:
            return None
        return 20 * math.log10(max(window) / env[i1])
    if metric == "echo":   # the strongest level after the blip has died away, ms after the blip's start
        blip_end = lead + int((off - on) / 240) + 4
        tail = env[blip_end:]
        if not tail or max(tail) < 4 * noise:
            return None
        return (blip_end + tail.index(max(tail)) - lead) * fr
    return None

def onset(x, start, end, floor):
    """The first sample from start where the 5 ms level rises above floor."""
    w = 240
    for i in range(start, min(end, len(x) - w), w // 2):
        if math.sqrt(sum(v * v for v in x[i:i + w]) / w) > floor:
            return i
    return None

def analyse(out):
    plan = json.load(open(os.path.join(out, "plan.json")))
    ch = read_wav(os.path.join(out, "rec.wav"))
    segs = plan["segments"]
    # which input is which, and each unit's offset (its latency plus arecord's start), from the
    # channels test: the Evolver-only note shows on one input, the Teensy-only note on the other
    unit_ch, offset = {"teensy": 0, "evolver": 1}, {"teensy": 0, "evolver": 0}   # input 1 Teensy, input 2 Evolver
    probe = {s["label"]: s for s in segs if s["test"] == "channels"}
    first = min(s["on"] for s in segs) if segs else 1000
    q0, q1 = int(max(0, first - 300) * RATE / 1000), int(first * RATE / 1000)   # the 300 ms before the first note
    noise = [math.sqrt(sum(v * v for v in c[q0:q1]) / max(1, q1 - q0)) for c in ch]
    if probe:
        for unit in ("evolver", "teensy"):
            s = probe[unit]
            a, b = int(s["on"] * RATE / 1000), int(s["off"] * RATE / 1000)
            level = [math.sqrt(sum(v * v for v in c[a:b + RATE // 2]) / max(1, b + RATE // 2 - a)) for c in ch]
            louder = 0 if level[0] / (noise[0] + 1e-9) > level[1] / (noise[1] + 1e-9) else 1
            if louder != unit_ch[unit]:
                print(f"warning: the {unit}-only note was clearer on input {louder + 1}; keeping input {unit_ch[unit] + 1}")
            c = ch[unit_ch[unit]]
            o = onset(c, max(0, a - RATE // 10), b + RATE // 2, max(4 * noise[unit_ch[unit]], 0.003))
            offset[unit] = (o - a) / RATE * 1000 if o is not None else 0
            if not -100 < offset[unit] < 1000:
                print(f"warning: {unit} onset {offset[unit]:.0f} ms looks wrong; using 0")
                offset[unit] = 0
    print("inputs:", unit_ch, "offsets ms:", {k: round(v, 1) for k, v in offset.items()},
          "noise floor dBFS:", [round(20 * math.log10(n + 1e-9), 1) for n in noise])
    results = []
    for s in segs:
        if s["test"] == "channels":
            continue
        r = {k: s[k] for k in ("test", "label", "value")}
        metric = s.get("metric")
        for unit in ("teensy", "evolver"):
            c = ch[unit_ch[unit]]
            if metric:
                on = int((s["on"] + offset[unit]) * RATE / 1000)
                off = int((s["off"] + offset[unit]) * RATE / 1000)
                end = int((s["end"] + offset[unit]) * RATE / 1000)
                r[unit] = {"timing": timing(c, on, off, end, metric, noise[unit_ch[unit]])}
                continue
            a = int((s["on"] + offset[unit] + 250) * RATE / 1000)
            b = int((s["off"] + offset[unit] - 40) * RATE / 1000)
            r[unit] = features(c[a:b])
        results.append(r)
        if metric:
            unit_of = {"lfo": "Hz", "echo_db": "dB", "echo_ratio": "dB", "pitch_swing": "st", "glide": "ms"}.get(metric, "ms")
            fmt = lambda v: "   -  " if v is None else f"{v:7.1f}"
            print(f'{s["test"]:15s} {s["value"]:4d}  {metric}: t {fmt(r["teensy"]["timing"])} {unit_of}   e {fmt(r["evolver"]["timing"])} {unit_of}')
        else:
            print(f'{s["test"]:15s} {s["value"]:4d}  ' + "  ".join(
                f'{u[0]}: {r[u]["rms_db"]:6.1f} dB {r[u]["centroid"]:7.0f} Hz pk {r[u]["peak"]:6.0f} ({r[u]["prominence"]:4.1f})'
                for u in ("teensy", "evolver")))
    json.dump({"inputs": unit_ch, "offsets": offset, "noise": noise, "results": results},
              open(os.path.join(out, "results.json"), "w"), indent=1)
    report(out, plan, results, unit_ch, offset)

# ---------------------------------------------------------------- the report
COL = {"teensy": "#2b7bb9", "evolver": "#d4572a"}

def chart(title, xs, series, ylabel, logy=False, w=560, h=260):
    pad = 46
    ys = [v for s in series.values() for v in s if v is not None and (v > 0 or not logy)]
    if not ys:
        return ""
    f = (lambda v: math.log10(max(v, 1e-9))) if logy else (lambda v: v)
    lo, hi = f(min(ys)), f(max(ys))
    if hi - lo < 1e-9:
        hi = lo + 1
    x0, x1 = min(xs), max(xs) if max(xs) > min(xs) else min(xs) + 1
    X = lambda x: pad + (x - x0) / (x1 - x0) * (w - pad - 12)
    Y = lambda y: h - 30 - (f(y) - lo) / (hi - lo) * (h - 50)
    out = [f'<svg viewBox="0 0 {w} {h}" class="chart"><text x="{pad}" y="14" class="t">{title}</text>']
    for i in range(5):
        v = lo + (hi - lo) * i / 4
        yv = 10 ** v if logy else v
        yy = h - 30 - (h - 50) * i / 4
        out.append(f'<line x1="{pad}" x2="{w - 12}" y1="{yy}" y2="{yy}" class="g"/>'
                   f'<text x="{pad - 4}" y="{yy + 4}" class="a" text-anchor="end">{yv:.0f}</text>')
    for x in xs:
        out.append(f'<text x="{X(x)}" y="{h - 14}" class="a" text-anchor="middle">{x}</text>')
    out.append(f'<text x="{w - 12}" y="{h - 2}" class="a" text-anchor="end">{ylabel}</text>')
    for unit, vals in series.items():
        pts = " ".join(f"{X(x):.1f},{Y(v):.1f}" for x, v in zip(xs, vals) if v is not None)
        out.append(f'<polyline points="{pts}" fill="none" stroke="{COL[unit]}" stroke-width="2"/>')
        for x, v in zip(xs, vals):
            if v is not None:
                out.append(f'<circle cx="{X(x):.1f}" cy="{Y(v):.1f}" r="3" fill="{COL[unit]}"><title>{unit} {x}: {v:.1f}</title></circle>')
    out.append("</svg>")
    return "".join(out)

def report(out, plan, results, unit_ch, offset):
    by = {}
    for r in results:
        by.setdefault(r["test"], []).append(r)
    html = ["<!doctype html><meta charset=utf-8><title>Evolver vs Teensy</title><style>",
            "body{font:14px system-ui,sans-serif;margin:24px;background:#fafafa;color:#222}",
            ".chart{width:560px;max-width:100%;background:#fff;border:1px solid #ddd;margin:6px}",
            ".t{font-size:13px;font-weight:600}.a{font-size:10px;fill:#555}.g{stroke:#eee}",
            "table{border-collapse:collapse;font-size:12px}td,th{border:1px solid #ddd;padding:3px 6px;text-align:right}",
            "h2{margin-top:32px}.k span{display:inline-block;width:12px;height:12px;margin:0 4px 0 12px}</style>",
            f"<h1>Evolver (hardware) vs Teensy instance A</h1><p>{plan['when']} &middot; inputs {unit_ch} &middot; "
            f"offsets ms {({k: round(v) for k, v in offset.items()})}</p>",
            f'<p class=k><span style="background:{COL["evolver"]}"></span>Evolver<span style="background:{COL["teensy"]}"></span>Teensy</p>']
    for name in plan["tests"]:
        rs = by.get(name)
        if not rs:
            continue
        doc = (TESTS[name].__doc__ or "").strip()
        xs = [r["value"] for r in rs]
        get = lambda key: {u: [r[u][key] if r[u] else None for r in rs] for u in ("evolver", "teensy")}
        html.append(f"<h2>{name}: {rs[0]['label']}</h2><p>{doc}</p>")
        if "timing" in (rs[0]["evolver"] or {}):
            html.append(chart("measured", xs, get("timing"), "Hz" if "lfo" in name else "ms", logy=True))
            continue
        html.append(chart("level", xs, get("rms_db"), "dBFS"))
        html.append(chart("spectral centroid", xs, get("centroid"), "Hz", logy=True))
        html.append(chart("85% roll-off", xs, get("rolloff"), "Hz", logy=True))
        html.append(chart("strongest peak", xs, get("peak"), "Hz", logy=True))
        html.append(chart("peak prominence", xs, get("prominence"), "dB"))
        if name in ("factory", "keyboard", "digital", "shapes"):   # how far apart each spectrum is, level aside
            html.append("<table><tr><th>program</th><th>level E</th><th>level T</th><th>spectrum distance dB</th></tr>")
            for r in rs:
                if r["evolver"] and r["teensy"]:
                    d = math.sqrt(sum((a - b) ** 2 for a, b in zip(r["evolver"]["bands"], r["teensy"]["bands"])) / len(BANDS))
                    html.append(f"<tr><td>{r['value']}</td><td>{r['evolver']['rms_db']:.1f}</td>"
                                f"<td>{r['teensy']['rms_db']:.1f}</td><td>{d:.1f}</td></tr>")
            html.append("</table>")
    open(os.path.join(out, "report.html"), "w").write("\n".join(html))
    print("report:", os.path.join(out, "report.html"))

if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "run":
        host = sys.argv[2]
        names = DEFAULT_TESTS
        if "--tests" in sys.argv:
            names = sys.argv[sys.argv.index("--tests") + 1].split(",")
        out = sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else \
            os.path.join(ROOT, "compare", time.strftime("%Y%m%d-%H%M%S"))
        run(host, names, out)
    elif len(sys.argv) >= 3 and sys.argv[1] == "analyse":
        analyse(sys.argv[2])
    else:
        print(__doc__)
