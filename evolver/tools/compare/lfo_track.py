"""The rate of a vibrato in a comparison run: each segment's pitch tracked in 10 ms frames
(zero crossings, interpolated), then the strongest periodicity of that track (autocorrelation).

    python3 lfo_track.py RUN_DIR [TEST]
"""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import evo_compare as e

def track(x, rate=48000, frame=480):
    out = []
    for s in range(0, len(x) - frame, frame):
        seg = x[s:s + frame]
        ups = [i - seg[i] / (seg[i + 1] - seg[i]) for i in range(len(seg) - 1) if seg[i] < 0 <= seg[i + 1] and seg[i + 1] != seg[i]]
        out.append((len(ups) - 1) * rate / (ups[-1] - ups[0]) if len(ups) > 2 else 0.0)
    return out

def clean(tr):
    # past the onset (the first 30 frames), and frames a crossing count got wrong held at the last good one
    tr = tr[30:]
    med = sorted(tr)[len(tr) // 2] if tr else 0.0
    out, last = [], med
    for v in tr:
        last = v if 0.5 * med < v < 2.0 * med else last
        out.append(last)
    return out

def rate(tr, fps=100.0):
    tr = clean(tr)
    m = sum(tr) / len(tr)
    d = [v - m for v in tr]
    energy = sum(v * v for v in d) or 1e-9
    ac = [sum(d[i] * d[i + lag] for i in range(len(d) - lag)) / energy for lag in range(len(d) // 2)]
    # the first peak after the autocorrelation first goes negative
    lag = next((k for k in range(1, len(ac)) if ac[k] < 0), None)
    if lag is None:
        return None
    best = max(range(lag, len(ac)), key=lambda k: ac[k])
    return fps / best if ac[best] > 0.2 else None

if __name__ == "__main__":
    run = sys.argv[1]
    want = sys.argv[2] if len(sys.argv) > 2 else None
    plan = json.load(open(os.path.join(run, "plan.json")))
    ch = e.read_wav(os.path.join(run, "rec.wav"))
    for s in plan["segments"]:
        if want and s["test"] != want:
            continue
        a, b = int((s["on"] + 200) * 48), int((s["off"] - 20) * 48)
        res = []
        for c in ch:
            tr = track(c[a:b])
            r = rate(tr)
            c2 = clean(tr)
            res.append("%6s Hz (pitch %4.0f - %4.0f)" % ("-" if r is None else "%.2f" % r, min(c2), max(c2)))
        print(s["test"], s["value"], " t", res[0], "  e", res[1])
