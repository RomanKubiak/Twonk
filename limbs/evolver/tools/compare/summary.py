"""A quick read of a comparison run without the HTML report.

    python3 summary.py RUN_DIR [TEST ...]

For each segment of the named tests (all if none): the level each instrument played at (the
Teensy's with the inputs' fixed offset added back, so the two read alike), the level in six
slices through the note (what moves), and for the factory and keyboard banks the spectral
distance and the worst programs.
"""
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import evo_compare as e

OFFSET = 11.8   # dB the Teensy's input reads below the Evolver's for the same level


def db(seg):
    return 20 * math.log10(math.sqrt(sum(v * v for v in seg) / max(1, len(seg))) + 1e-9)


def main():
    run = sys.argv[1]
    want = set(sys.argv[2:])
    plan = json.load(open(os.path.join(run, "plan.json")))
    results = json.load(open(os.path.join(run, "results.json")))["results"]
    ch = e.read_wav(os.path.join(run, "rec.wav"))
    banks = {}
    for s, r in zip([x for x in plan["segments"] if x["test"] != "channels"], results):
        if want and s["test"] not in want:
            continue
        if s["test"] in ("factory", "keyboard"):
            E, T = r["evolver"], r["teensy"]
            d = math.sqrt(sum((x - y) ** 2 for x, y in zip(E["bands"], T["bands"])) / len(E["bands"]))
            banks.setdefault(s["test"], []).append((d, s["value"], T["rms_db"] + OFFSET - E["rms_db"]))
            continue
        a, b = int((s["on"] + 300) * 48), int((s["off"] - 20) * 48)
        q = max(1, (b - a) // 6)
        sl = lambda c, off: [round(db(c[a + i * q:a + (i + 1) * q]) + off) for i in range(6)]
        print(f'{s["test"]:16s} {s["value"]:5d}  t {sl(ch[0], OFFSET)}  e {sl(ch[1], 0)}')
    for name, rows in banks.items():
        ds = sorted(x[0] for x in rows)
        print(f"{name}: median distance {ds[len(ds) // 2]:.1f} dB; worst (distance / level T-E):",
              " ".join("p%d %.0f/%+.0f" % (v, d, l) for d, v, l in sorted(rows, reverse=True)[:6]))


if __name__ == "__main__":
    main()
