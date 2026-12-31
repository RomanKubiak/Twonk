#!/usr/bin/env python3
"""Writes presets.txt. The cell keeps frequencies, Q, ratios and times as 0 to 1 over their range; here they are as people
write them. Run it in this folder after a change."""
import math

def share(low, high, v): return math.log(v / low) / math.log(high / low)

SHAPES = "bell lowshelf highshelf lowcut highcut notch bandpass tilt flattilt allpass".split()
SLOPES = "6 12 18 24 30 36 48 72 96 wall".split()
PLACES = "stereo left right mid side".split()

def band(n, shape, freq, gain=0, q=None, slope=None, place=None, dyn=None, range=0, threshold=None, ratio=None, attack=None, release=None, below=False, key=False, level=False, knee=None, over=None):
    """threshold: dB from the average (the cell's AUTO) with a sign in front, as text; else dBFS."""
    b = f"b{n}."
    yield b + "on", 1
    if shape != "bell": yield b + "shape", SHAPES.index(shape)
    yield b + "freq", share(20, 20000, freq)
    if gain: yield b + "gain", gain
    if q is None and shape in ("lowcut", "highcut"): q = math.sqrt(0.5)
    if q: yield b + "q", share(0.1, 40, q)
    if slope: yield b + "slope", SLOPES.index(str(slope))
    if place: yield b + "place", PLACES.index(place)
    if dyn: yield b + "dynamic", {"dynamic": 1, "spectral": 2}[dyn]
    if range: yield b + "range", range
    if isinstance(threshold, str): yield b + "threshold", (float(threshold) + 30) * 1.5 - 90
    elif threshold is not None:
        yield b + "threshold", threshold
        yield b + "auto", 0
    if over is not None: yield b + "threshold", over / 24 * 90 - 90   # SPECTRAL: dB over what is round it
    if ratio: yield b + "ratio", share(1, 100, ratio)
    if knee is not None: yield b + "knee", knee
    if attack: yield b + "attack", share(0.05, 500, attack)
    if release: yield b + "release", share(5, 5000, release)
    if below: yield b + "trigger", 1
    if key: yield b + "key", 1
    if level: yield b + "mode", 0

PRESETS = [
    ("Flat", []),
    ("Clean Up", [band(1, "lowcut", 32, slope=24), band(2, "bell", 280, -2.5, 0.9), band(3, "highshelf", 9000, 2, 0.8)]),
    ("Kick And Click", [band(1, "lowcut", 28, slope=24), band(2, "bell", 58, 5, 1.2), band(3, "bell", 330, -5, 1.1), band(4, "bell", 3800, 4, 1.4)]),
    ("Snare Crack", [band(1, "lowcut", 90, slope=18), band(2, "bell", 200, 3, 1.2), band(3, "bell", 700, -3, 1.5), band(4, "bell", 4200, 4.5, 0.9), band(5, "highshelf", 9000, 2, 0.8)]),
    ("Hats Out Of The Way", [band(1, "lowcut", 420, slope=24), band(2, "bell", 7500, 0, 1.2, dyn="dynamic", range=-6, threshold="+2", ratio=4, attack=1, release=60)]),
    ("Drum Bus Open", [band(1, "bell", 60, 2.5, 0.8), band(2, "bell", 400, -3, 0.8), band(3, "highshelf", 7000, 3, 0.7)]),
    ("303 Tamed", [band(1, "lowcut", 38, slope=12), band(2, "bell", 1400, 0, 0.7, dyn="dynamic", range=-9, threshold="+3", ratio=4, attack=2, release=90), band(3, "highshelf", 6500, 0, 0.8, dyn="dynamic", range=-6, threshold="+2", ratio=3, attack=1, release=60)]),
    ("303 Vowel", [band(1, "bell", 620, 11, 5), band(2, "bell", 1750, 9, 6), band(3, "bell", 2900, 7, 7), band(4, "highcut", 7500, slope=12)]),
    ("Bass Steady", [band(1, "lowcut", 30, slope=24), band(2, "lowshelf", 110, 0, 0.8, dyn="dynamic", range=-7, threshold="+1", ratio=4, attack=12, release=140), band(3, "bell", 900, 2, 0.8)]),
    ("Mud Goes When It Comes", [band(1, "bell", 260, 0, 0.9, dyn="dynamic", range=-8, threshold="+1", ratio=4, attack=8, release=150)]),
    ("De-Ess", [band(1, "bell", 6800, 0, 1.6, dyn="dynamic", range=-12, threshold="+0", ratio=6, attack=0.5, release=50)]),
    ("Voice Forward", [band(1, "lowcut", 90, slope=18), band(2, "bell", 300, -2.5, 1), band(3, "bell", 3200, 3, 0.8), band(4, "bell", 6800, 0, 1.6, dyn="dynamic", range=-8, threshold="+1", ratio=5, attack=0.5, release=50), band(5, "highshelf", 11000, 2.5, 0.8)]),
    ("Make Room For The Key", [band(1, "bell", 90, 0, 0.7, dyn="dynamic", range=-10, threshold="+0", ratio=5, attack=3, release=120, key=True)]),
    ("Kick Digs The Pad", [band(1, "lowshelf", 220, 0, 0.8, dyn="dynamic", range=-14, threshold=-34, ratio=8, attack=2, release=180, key=True), band(2, "bell", 900, 0, 0.6, dyn="dynamic", range=-6, threshold=-34, ratio=8, attack=2, release=180, key=True)]),
    ("Quiet Air", [band(1, "highshelf", 7500, 0, 0.7, dyn="dynamic", range=7, threshold="-2", ratio=3, attack=20, release=200, below=True)]),
    ("Mono Lows Wide Highs", [band(1, "lowcut", 130, slope=24, place="side"), band(2, "highshelf", 5000, 4, 0.7, place="side"), band(3, "bell", 2500, 1.5, 0.7, place="mid")]),
    ("Left Right Comb", [band(n, "bell", f, 8 if n % 2 else -8, 4, place="left") for n, f in enumerate((300, 600, 1200, 2400, 4800), 1)]
        + [band(n, "bell", f, -8 if n % 2 else 8, 4, place="right") for n, f in enumerate((300, 600, 1200, 2400, 4800), 6)]),
    ("Telephone", [band(1, "lowcut", 380, slope=48), band(2, "highcut", 3300, slope=48), band(3, "bell", 1500, 6, 1.2)]),
    ("Brick Walls", [band(1, "lowcut", 180, slope="wall"), band(2, "highcut", 5200, slope="wall")]),
    ("Old Radio", [band(1, "lowcut", 260, slope=24), band(2, "bell", 850, 8, 2.2), band(3, "notch", 1600, q=3), band(4, "bell", 2300, 6, 3), band(5, "highcut", 4200, slope=36)]),
    ("Harmonic Ladder A", [band(n, "bell", 110 * n, 10 - n * 0.6, 14) for n in range(1, 11)]),
    ("Smile", [band(1, "lowshelf", 110, 5, 0.8), band(2, "bell", 800, -3, 0.6), band(3, "highshelf", 6500, 5, 0.8)]),
    ("Darker", [band(1, "flattilt", 900, -3)]),
    ("Brighter", [band(1, "flattilt", 900, 3)]),
    ("Resonances Out", [band(1, "bell", 2200, 0, 0.35, dyn="spectral", range=-9, over=5, attack=5, release=80)]),
    ("Soft Top Spectral", [band(1, "highshelf", 4500, 0, 0.7, dyn="spectral", range=-10, over=4, attack=2, release=60)]),
]

with open("presets.txt", "w") as f:
    f.write("# OPENFILTER's own presets, for the effect list. Written by presets.py: change them there.\n")
    for name, sets in PRESETS:
        f.write(f"preset {name}\n")
        for values in sets:
            for key, v in values: f.write(f"{key} {v:.4f}".rstrip("0").rstrip(".") + "\n")
