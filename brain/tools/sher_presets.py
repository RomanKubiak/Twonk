#!/usr/bin/env python3
"""The SHER cell's presets: src/MIXER/SHER/upstream/sher_presets.h (with sher_keys.h) -> src/MIXER/SHER/presets.lua.

Upstream keeps 84 values a preset, its switches numbered from the top of the drawn switch. The cell has
its values under the same names, with ON as 1, the two inputs and outputs of a stereo track as one
choice (source), and without those that do nothing. What a preset leaves at its default is not written.
"""
import os
import re

here = os.path.dirname(os.path.abspath(__file__)) + "/../src/MIXER/SHER/"
keys = open(here + "upstream/sher_keys.h").read()
bank = open(here + "upstream/sher_presets.h").read()


def floats(text):
    return [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?(?:e[-+]?\d+)?(?=f)", text)]


names = [k.lower() for k in re.findall(r"K_(\w+)", keys[keys.index("enum {"):keys.index("};")]) if k != "COUNT"]
defaults = dict(zip(names, floats(re.search(r"KDEF\[K_COUNT\] = \{(.*?)\}", keys).group(1))))
order = [k.lower() for k in re.findall(r"K_(\w+)", re.search(r"FKEY\[NFV\] = \{(.*?)\}", bank).group(1))]
titles = re.findall(r'"([^"]*)"', re.search(r"FNAME\[NFACTORY\] = \{(.*?)\};", bank).group(1))
rows = [floats(r) for r in re.findall(r"^    \{(.*?)\},$", bank[bank.index("FVAL"):], re.M)]
assert len(titles) == len(rows) and all(len(r) == len(order) for r in rows)

on_is_zero = {"adsr_fast", "ar_on", "ar_fast", "audio_adsr", "audio_ar", "lfo_sync", "pre_eq", "power"}
nothing = {"a_rng", "d_rng", "r_rng", "cont_t", "voicing", "fm_bus", "am_bus"}   # no effect in the engine
merged = {"eco", "mono_in", "stereo_in", "stereo_out"}


def ours(v):
    out = {k: (1 - x if k in on_is_zero else x) for k, x in v.items() if k not in nothing | merged}
    out["fol_src"], out["trig_src"] = min(1, v["fol_src"]), min(1, v["trig_src"])   # one sidechain, not two buses
    if v["eco"] == 0:
        out["quality"] = 0
    out["source"] = 1 if v["stereo_in"] == 0 else 0
    if out["source"]:
        out["outputs"] = 0 if v["stereo_out"] == 1 else 1
    return out


base = ours({k: defaults[k] for k in order})
with open(here + "presets.lua", "w") as f:
    f.write("-- Made by tools/sher_presets.py from upstream/sher_presets.h (Copyright 2026 L'Cronx, PolyForm\n"
            "-- Noncommercial 1.0.0); do not edit. Each preset: what differs from the first, which is the defaults.\n"
            "local presets = {\n")
    for title, row in zip(titles, rows):
        v = ours(dict(zip(order, row)))
        f.write('  { "%s", { %s } },\n' % (title, ", ".join("%s = %g" % (k, x) for k, x in v.items() if abs(x - base[k]) > 1e-6)))
    f.write("}\n")
# the same for the effect list's preset picker (InsertPresets): the machine's settings are not the sound's
machine = {"gate", "quality", "power"}
with open(here + "presets.txt", "w") as f:
    f.write("# Made by tools/sher_presets.py from upstream/sher_presets.h (Copyright 2026 L'Cronx, PolyForm\n"
            "# Noncommercial 1.0.0); do not edit. A value not named is its default.\n")
    for title, row in zip(titles, rows):
        v = ours(dict(zip(order, row)))
        f.write("preset %s\n" % title)
        for k, x in v.items():
            if k not in machine and abs(x - base[k]) > 1e-6:
                f.write("%s %g\n" % (k, x))
print(len(titles), "presets")
