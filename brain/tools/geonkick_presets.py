#!/usr/bin/env python3
"""Turn geonkick's factory presets into GEONKICK drum synth presets.

    python3 -I brain/tools/geonkick_presets.py PATH/TO/geonkick/presets brain

Reads the preset packs (geonkick/presets/*.tar, *.tar.xz, straight from the archives) and writes
two files under the brain directory given:

    src/DRUMS/GEONKICK/GeonkickKits.inc         one make(...) preset per .gkick for DrumPresets.cpp: the values
                                 the knobs hold (DrumSynth gk.*), and SHAPE, the preset's number
    src/DRUMS/GEONKICK/Shapes.inc    what the knobs do not hold, for the cell to load by SHAPE: every
                                 envelope, the envelopes' apply types, FM amounts, noise seeds,
                                 sampled oscillators and whether the output is tuned

A preset is loaded as upstream's own app loads one (src/InstrumentState.cpp, parseKickObject and
parseOscillatorObject): a key that is missing leaves geonkick's default.

Left out:
  - the AVL-Drumkit pack: sixteen four-second recordings played back (12 MB), a sampler rather than
    synthesis, and too big to lock into every drum voice's cell;
  - the kits (.gkit): each pack's kit holds the same instruments as its .gkick files;
  - the compressor (a preset's "compressor"): the DSP geonkick ships has none.

Every pack carries its licence in its README; the packs, authors and licences are listed in
src/DRUMS/GEONKICK/README.md.
"""

import base64
import json
import math
import os
import re
import sys
import tarfile

SKIP = {"AVL-Drumkit"}

GROUPS = {
    "DigitalSamba": "DIGITAL SAMBA",
    "DSoS": "DSOS",
    "GeonkickBells": "GEONKICK BELLS",
    "HaraldReveryKicks": "HARALD REVERY",
    "SPKickPresetsVol1": "SP KICKS VOL 1",
    "TimeKit": "TIME KIT",
    "ToniLinkTechnoKicks": "TONI LINK TECHNO",
    "UnfaTutorial": "UNFA TUTORIAL",
}

# DrumSynth's GEONKICK rows, by their place in src/DRUMS/GEONKICK's order (Geonkick::Layout)
G_LENGTH, G_AMP, G_LIMITER, G_FLT_ON, G_FLT_TYPE, G_FLT_CUT, G_FLT_Q = range(7)
G_DIST_ON, G_DIST_DRIVE, G_DIST_IN, G_DIST_OUT, G_PLAYBACK, G_HUM_VEL, G_HUM_TIME = range(7, 14)
G_DIST_TYPE, G_SHAPE = 14, 15
LAYER_BASE, LAYER_STRIDE = 16, 4
OSC_BASE, OSC_STRIDE = 28, 16
O_ON, O_WAVE, O_AMP, O_FREQ, O_PHASE, O_PITCH, O_DENSITY = range(7)
O_FLT_ON, O_FLT_TYPE, O_FLT_CUT, O_FLT_Q, O_DIST_ON, O_DIST_DRIVE, O_FM = range(7, 14)

# geonkick_envelope_type
AMPLITUDE, FREQUENCY, CUTOFF, DRIVE, VOLUME, PITCH, QFACTOR, DENSITY = range(8)
KICK = 9   # an envelope's owner: the kick, not an oscillator


def colour_and_short(name):
    n = name.lower()
    if "clap" in n:
        return "colorClap", "CP"
    if "snare" in n:
        return "colorSnare", "SD"
    if any(k in n for k in ("open", "hhopen", "swish")):
        return "colorOpen", "OH"
    if any(k in n for k in ("hat", "hh", "shaker")):
        return "colorClosed", "HH"
    if any(k in n for k in ("cymbal", "crash", "ride")):
        return "colorOpen", "CY"
    if any(k in n for k in ("bell", "anvil")):
        return "colorBell", "BL"
    if "tom" in n:
        return "colorTom", "TM"
    if any(k in n for k in ("kick", "808", "surdo")):
        return "colorKick", "BD"
    letters = re.sub(r"[^A-Za-z0-9]", "", name).upper()
    return "colorOther", (letters[:2] or "GK")


def display_name(pack, stem):
    words = re.sub(r"(?<=[a-z])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])|(?<=[A-Za-z])(?=\d)|(?<=\d)(?=[A-Za-z])", " ", stem)
    name = re.sub(r"\s+", " ", words.replace("-", " ").replace("_", " ")).upper().strip()
    name = name.replace("DN B ", "DNB ")
    if name.isdigit() and pack == "ToniLinkTechnoKicks":
        name = "KICK " + name
    if pack == "HaraldReveryKicks":   # B-Kick: the note it is tuned to
        name = name.replace(" SHARP", "#")
    return name


def num(x):
    text = repr(float(x))
    if "e" in text or "inf" in text or "nan" in text:
        text = "%.9g" % x
        if "." not in text and "e" not in text:
            text += ".0"
    return text + "f"


def read_packs(root):
    packs = []
    for file in sorted(os.listdir(root)):
        if not re.search(r"\.tar(\.xz)?$", file):
            continue
        with tarfile.open(os.path.join(root, file)) as tar:
            members = sorted((m for m in tar.getmembers() if m.isfile() and m.name.endswith(".gkick")),
                             key=lambda m: m.name.lower())
            for m in members:
                parts = m.name.strip("./").split("/")
                pack = parts[0]
                if pack in SKIP:
                    continue
                stem = os.path.splitext(parts[-1])[0]
                packs.append((pack, stem, json.loads(tar.extractfile(m).read().decode("utf-8"))))
    natural = lambda text: [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", text.lower())]
    packs.sort(key=lambda p: (GROUPS.get(p[0], p[0]), natural(p[1])))
    return packs


def points(value):
    out = []
    for p in value or []:
        if isinstance(p, list) and len(p) >= 2:
            out.append((float(p[0]), float(p[1]), bool(p[2]) if len(p) > 2 else False))
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    root, brain = sys.argv[1], sys.argv[2]
    presets = read_packs(root)

    make_lines, shape_lines, env_lines, point_lines, samples = [], [], [], [], []
    point_count = 0

    def envelope(owner, kind, apply, pts):
        nonlocal point_count
        if not pts:
            return 0
        env_lines.append("    {%d, %d, %d, %d, %d}," % (owner, kind, apply, point_count, len(pts)))
        for x, y, c in pts:
            point_lines.append("    {%s, %s, %s}," % (num(x), num(y), "true" if c else "false"))
        point_count += len(pts)
        return 1

    for number, (pack, stem, d) in enumerate(presets, start=1):
        k = d.get("kick", {})
        s = {}   # control -> value, in the parameter's own unit
        amp = k.get("ampl_env", {})
        if "length" in amp:
            s[G_LENGTH] = amp["length"] / 1000.0
        if "amplitude" in amp:
            s[G_AMP] = amp["amplitude"]
        if "limiter" in k:
            s[G_LIMITER] = k["limiter"]
        flt = k.get("filter", {})
        s[G_FLT_ON] = 1 if flt.get("enabled") else 0
        if "type" in flt:
            s[G_FLT_TYPE] = flt["type"]
        if "cutoff" in flt:
            s[G_FLT_CUT] = flt["cutoff"]
        if "factor" in flt:
            s[G_FLT_Q] = flt["factor"]
        dist = k.get("distortion", {})
        s[G_DIST_ON] = 1 if dist.get("enabled") else 0
        if "drive" in dist:
            s[G_DIST_DRIVE] = dist["drive"]
        if "in_limiter" in dist:
            s[G_DIST_IN] = dist["in_limiter"]
        for key in dist:   # "volume" and "out_limiter" are the same thing; the later one wins
            if key in ("volume", "out_limiter"):
                s[G_DIST_OUT] = dist[key]
        s[G_DIST_TYPE] = dist.get("type", 1)   # upstream's app: soft clipping (tanh) when unsaid
        if k.get("noteOffEnabled"):
            s[G_PLAYBACK] = 1
        if isinstance(k.get("playbackMode"), int):
            s[G_PLAYBACK] = k["playbackMode"]
        s[G_HUM_VEL] = 0
        s[G_HUM_TIME] = 0
        s[G_SHAPE] = number
        on_layers = set(k.get("layers", []))
        amps = k.get("layers_amplitude", [1.0, 1.0, 1.0])
        for layer in range(3):
            s[LAYER_BASE + layer * LAYER_STRIDE] = 1 if layer in on_layers else 0
            s[LAYER_BASE + layer * LAYER_STRIDE + 1] = amps[layer] if layer < len(amps) else 1.0

        env_first = len(env_lines)
        envs = 0
        envs += envelope(KICK, AMPLITUDE, -1, points(amp.get("points")))
        envs += envelope(KICK, CUTOFF, flt.get("apply_type", 0), points(flt.get("cutoff_env")))
        envs += envelope(KICK, QFACTOR, -1, points(flt.get("qfactor_env")))
        envs += envelope(KICK, DRIVE, -1, points(dist.get("drive_env")))
        envs += envelope(KICK, VOLUME, -1, points(dist.get("volume_env")))

        fm_k, seeds, sample_of = [], [], []
        for i in range(9):
            o = d.get("osc%d" % i, {})
            base = OSC_BASE + i * OSC_STRIDE
            s[base + O_ON] = 1 if o.get("enabled") else 0
            if "function" in o:
                s[base + O_WAVE] = o["function"]
            oa = o.get("ampl_env", {})
            if "amplitude" in oa:
                s[base + O_AMP] = oa["amplitude"]
            of = o.get("freq_env", {})
            if "amplitude" in of:
                s[base + O_FREQ] = of["amplitude"]
            if "phase" in o:
                s[base + O_PHASE] = (o["phase"] / (2.0 * math.pi)) % 1.0
            op = o.get("pitchshift_env", {})
            if "amplitude" in op:
                s[base + O_PITCH] = op["amplitude"]
            on = o.get("noise_density_env", {})
            if "amplitude" in on:
                s[base + O_DENSITY] = on["amplitude"]
            of2 = o.get("filter", {})
            s[base + O_FLT_ON] = 1 if of2.get("enabled") else 0
            if "type" in of2:
                s[base + O_FLT_TYPE] = of2["type"]
            if "cutoff" in of2:
                s[base + O_FLT_CUT] = of2["cutoff"]
            if "factor" in of2:
                s[base + O_FLT_Q] = of2["factor"]
            od = o.get("distortion", {})
            s[base + O_DIST_ON] = 1 if od.get("enabled") else 0
            if "drive" in od:
                s[base + O_DIST_DRIVE] = od["drive"]
            s[base + O_FM] = 1 if o.get("is_fm") else 0

            envs += envelope(i, AMPLITUDE, -1, points(oa.get("points")))
            envs += envelope(i, FREQUENCY, of.get("apply_type", 0), points(of.get("points")))
            envs += envelope(i, PITCH, -1, points(op.get("points")))
            envs += envelope(i, DENSITY, -1, points(on.get("points")))
            envs += envelope(i, CUTOFF, of2.get("apply_type", 0), points(of2.get("cutoff_env")))
            envs += envelope(i, QFACTOR, -1, points(of2.get("qfactor_env")))
            envs += envelope(i, DRIVE, -1, points(od.get("drive_env")))
            envs += envelope(i, VOLUME, -1, points(od.get("volume_env")))
            fm_k.append(float(o["fm_k"]) if "fm_k" in o else 1.0)
            seeds.append(int(o.get("seed", 100)))   # a fresh oscillator's
            if o.get("sample"):
                sample_of.append(len(samples))
                samples.append(o["sample"])
            else:
                sample_of.append(-1)

        shape_lines.append("    {%d, %d, %s, {%s}, {%s}, {%s}},  // %d %s / %s" % (
            env_first, envs, "true" if k.get("tuned_output", False) else "false",
            ", ".join(num(x) for x in fm_k), ", ".join("%du" % x for x in seeds), ", ".join(str(x) for x in sample_of),
            number, GROUPS.get(pack, pack), stem))

        name = display_name(pack, stem)
        colour, short = colour_and_short(name)
        settings = ", ".join("{gk(%d), %s}" % (c, num(v)) for c, v in sorted(s.items()))
        make_lines.append('geonkick("%s", "%s", %s, "%s", {%s}),' % (name, short, colour, GROUPS.get(pack, pack), settings))

    with open(os.path.join(brain, "src", "GeonkickKits.inc"), "w", newline="\n") as out:
        out.write("// Generated by brain/tools/geonkick_presets.py from geonkick's factory preset packs\n")
        out.write("// (geonkick/presets/*.tar*): one GEONKICK preset per .gkick, its SHAPE the cell's\n")
        out.write("// src/DRUMS/GEONKICK/Shapes.inc entry. The packs' licences: src/DRUMS/GEONKICK/README.md.\n")
        out.write("// Do not edit; run the script again.\n")
        out.write("\n".join(make_lines) + "\n")

    with open(os.path.join(brain, "cells", "geonkick", "Shapes.inc"), "w", newline="\n") as out:
        out.write("// Generated by brain/tools/geonkick_presets.py from geonkick's factory preset packs\n")
        out.write("// (geonkick/presets/*.tar*): what a preset sets beyond the knobs, by SHAPE (1-based;\n")
        out.write("// 0 is geonkick's defaults). The packs' licences: src/DRUMS/GEONKICK/README.md.\n")
        out.write("// Do not edit; run the script again.\n\n")
        out.write("const ShapePoint shapePoints[] = {\n" + "\n".join(point_lines) + "\n};\n\n")
        out.write("// owner (0..8 an oscillator, 9 the kick), geonkick_envelope_type, apply type (-1 as it is),\n")
        out.write("// first point, points\n")
        out.write("const ShapeEnvelope shapeEnvelopes[] = {\n" + "\n".join(env_lines) + "\n};\n\n")
        out.write("// first envelope, envelopes, tuned output, FM amount, seed and sample (-1 none) per oscillator\n")
        out.write("const Shape shapeTable[] = {\n" + "\n".join(shape_lines) + "\n};\n\n")
        out.write("// the sampled oscillators: 32-bit floats, little-endian, in base64 as the presets keep them\n")
        out.write("const char* const shapeSamples[] = {\n")
        for sample in samples:
            out.write('    "' + sample + '",\n')
        if not samples:
            out.write("    nullptr,\n")
        out.write("};\n")

    print("%d presets, %d envelopes, %d points, %d samples" % (len(presets), len(env_lines), point_count, len(samples)),
          file=sys.stderr)


if __name__ == "__main__":
    main()
