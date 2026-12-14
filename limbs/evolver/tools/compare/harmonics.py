"""Harmonic levels (dB, 1 - N of the note's fundamental) of each segment of a run, one input.

    python3 harmonics.py RUN_DIR TEST [CHANNEL=0] [F0=130.81] [N=10]
"""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import evo_compare as e

run, test = sys.argv[1], sys.argv[2]
chan = int(sys.argv[3]) if len(sys.argv) > 3 else 0
f0 = float(sys.argv[4]) if len(sys.argv) > 4 else 130.81
n = int(sys.argv[5]) if len(sys.argv) > 5 else 10
plan = json.load(open(os.path.join(run, "plan.json")))
ch = e.read_wav(os.path.join(run, "rec.wav"))
fs = 48000
x = ch[chan]
print("value   " + " ".join("%6d" % (h + 1) for h in range(n)))
for s in plan["segments"]:
    if s["test"] != test:
        continue
    a = int((s["on"] + 300) * fs / 1000)
    b = int((s["off"] - 50) * fs / 1000)
    seg = x[a:b]
    m = len(seg)
    row = []
    for h in range(1, n + 1):
        w = 2 * math.pi * f0 * h / fs
        re = sum(v * math.cos(w * i) * (0.5 - 0.5 * math.cos(2 * math.pi * i / m)) for i, v in enumerate(seg))
        im = sum(v * math.sin(w * i) * (0.5 - 0.5 * math.cos(2 * math.pi * i / m)) for i, v in enumerate(seg))
        row.append(20 * math.log10(math.hypot(re, im) * 4 / m + 1e-9))
    print("%6s  " % s["value"] + " ".join("%6.1f" % r for r in row))
