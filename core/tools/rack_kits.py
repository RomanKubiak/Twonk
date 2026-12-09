#!/usr/bin/env python3
"""Turn the Waldorf RackAttack's factory programs into ATTACK presets for DrumPresets.cpp.

    python3 core/tools/rack_kits.py resources/rack_attack_sounds.zip core/src

writes RackBasic.inc (the first presets) and RackKits.inc (the kits, at the table's end).

The zip holds Standard MIDI Files (some inside further zips) full of the device's SysEx dumps:

    F0 3E 11 <dev> 11 <bank> <prog> <name: 16 chars> ... F7          program (its name)
    F0 3E 11 <dev> 10 <bank> <sound 0..23> <108 data bytes> <sum> F7  sound

A program's 24 sounds follow its program dump; sound n plays key C1 + n, laid out as the GM drum
map (BD, RIM, SD, CLAP, ...). The sound data, as worked out from the factory sounds and the manual
(the bytes after the sound number, d[0] being the first data byte):

    d0 name (index into a fixed list)      d1..d13 osc 1: shape pitch fine start pitchmod pitchctl
                                                    src ctlsrc fm fmmod fmctl fmsrc fmctlsrc
    d16..d23 osc 2: shape pitch fine start pitchmod pitchctl src ctlsrc
    d26 mix 1  d27 mix 2  d28 ring  d29 crack mix  d30..d33 osc 2 mod, ctl, src, ctlsrc
    d36 crack speed  d37 crack length (1..49, 50 = inf)
    d38 filter type  d39 cutoff  d40 resonance  d41 drive  d42 keytrack
    d43..d46 cutoff mod 1: amount ctl src ctlsrc   d47..d50 cutoff mod 2
    d53 volume  d55 volume mod  d56 its source  d58 pan  d59..d62 pan mod ctl src ctlsrc
    d63..d67 envelope 1: attack decay sustain release shape   d69..d73 envelope 2
    d75..d78 LFO 1: speed shape sync one-shot   d79..d83 LFO 2: speed shape sync mod ctlsrc
    d89 transpose (64 = 0)

The presets go in table order: first the 23 old ATTACK presets' places (sessions store a preset's
index), each now a factory sound of its kind; then every factory sound, filed by kit. Sounds that
are the same as one already listed, are silent, or use the external input are left out.
"""
import io
import math
import sys
import zipfile

SLOTS = ["BD", "RIM", "SD", "CLAP", "SD 2", "TOM 1", "HH CL", "TOM 2", "HH PED", "TOM 3", "HH OP", "TOM 4",
         "TOM 5", "CRASH", "TOM 6", "RIDE", "CHINA", "BELL", "TAMB", "SPLASH", "COWBELL", "CRASH 2", "VIBRA", "RIDE 2"]
SHORT = ["BD", "RS", "SD", "CP", "S2", "T1", "CH", "T2", "PH", "T3", "OH", "T4",
         "T5", "CY", "T6", "RD", "CN", "BL", "TB", "SP", "CB", "C2", "VS", "R2"]
COLOR = ["colorKick", "colorSnare", "colorSnare", "colorClap", "colorSnare", "colorTom", "colorClosed", "colorTom",
         "colorClosed", "colorTom", "colorOpen", "colorTom", "colorTom", "colorOpen", "colorTom", "colorOpen",
         "colorOpen", "colorBell", "colorClosed", "colorOpen", "colorBell", "colorOpen", "colorOther", "colorOpen"]

# the data byte of each ATTACK parameter, in DrumSynth::Param order (raO1Shape .. raL2CtlSrc);
# then raTranspose from d89
FIELDS = [1, 2, 3, 4, 5, 6, 7, 8,          # osc 1
          9, 10, 11, 12, 13,               # FM
          16, 17, 18, 19, 20, 21, 22, 23,  # osc 2
          26, 27, 28, 30, 31, 32, 33, 29, 36, 37,  # mixer, crack
          38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50,  # filter
          53, 55, 56, 58, 59, 60, 61, 62,  # amplifier
          63, 64, 65, 66, 67, 69, 70, 71, 72, 73,  # envelopes
          75, 76, 77, 78, 79, 80, 81, 82, 83]       # LFOs
SHAPE1, SHAPE2 = 0, 13
EXTERNAL = (9, 10, 11)
NL = chr(10)


def vlq(d, i):
    v = 0
    while True:
        b = d[i]
        i += 1
        v = (v << 7) | (b & 127)
        if b < 128:
            return v, i


def sysex(data):
    """The SysEx messages of a Standard MIDI File, in order."""
    out = []
    i = 14
    while i + 8 <= len(data):
        n = int.from_bytes(data[i + 4:i + 8], "big")
        j, end, status = i + 8, i + 8 + n, 0
        while j < end:
            _, j = vlq(data, j)
            s = data[j]
            if s in (0xF0, 0xF7):
                length, k = vlq(data, j + 1)
                out.append(bytes([0xF0]) + data[k:k + length] if s == 0xF0 else data[k:k + length])
                j = k + length
            elif s == 0xFF:
                length, k = vlq(data, j + 2)
                j = k + length
            else:
                if s & 0x80:
                    status = s
                    j += 1
                j += 1 if (status & 0xF0) in (0xC0, 0xD0) else 2
        i = end
    return out


def midi_files(blob, path=""):
    """Every .mid in a zip, the zips inside it included, by name."""
    with zipfile.ZipFile(io.BytesIO(blob)) as z:
        for name in sorted(z.namelist()):
            if "__MACOSX" in name or name.endswith("/"):
                continue
            data = z.read(name)
            if name.lower().endswith(".zip"):
                yield from midi_files(data, path + name + "/")
            elif name.lower().endswith(".mid"):
                yield path + name, data


def kits(blob):
    """(kit name, [24 sound data or None]) for every program, the factory set first."""
    files = sorted(midi_files(blob), key=lambda f: (0 if "factory" in f[0] else 1 if "programs2a" in f[0] else 2, f[0]))
    for _, data in files:
        name, sounds = None, None
        for m in sysex(data):
            if len(m) < 6 or m[1] != 0x3E or m[2] != 0x11:
                continue
            if m[4] == 0x11:
                if name is not None:
                    yield name, sounds
                name = " ".join(m[8:24].decode("latin1").split())
                sounds = [None] * 24
            elif m[4] == 0x10 and sounds is not None and len(m) == 118:
                sounds[m[6]] = m[7:-2]
        if name is not None:
            yield name, sounds


def values(d):
    v = [d[f] for f in FIELDS]
    v[30] = max(1, v[30])  # crack length 0 counts as 1
    for i in (7, 12, 20, 27, 39, 43, 51, 70):  # the control sources: 0..5 (FM's byte also holds a 31)
        if v[i] > 5:
            v[i] = 0
    v.append(d[89] - 64)   # transpose
    return v


def audible(v):
    if v[44] == 0:  # volume
        return False
    if v[SHAPE1] in EXTERNAL or v[SHAPE2] in EXTERNAL:
        return False
    return v[21] > 0 or v[22] > 0 or v[23] > 0 or v[24] > 64


def hz(v, osc):
    base = SHAPE1 if osc == 0 else SHAPE2
    note = -120 + 2 * v[base + 1] + v[base + 2] / 64
    return 440 * 2 ** ((note - 69) / 12)


def decay_seconds(raw):
    return 0.045 * 2 ** ((raw - 32) / 10)


# The old ATTACK presets' places, each the first factory sound that fits (kit or None, slot or None, test).
LEGACY = [
    ("KICK", "BD", "colorKick", "909 Kit", 0, None),
    ("SNARE", "SD", "colorSnare", "909 Kit", 2, None),
    ("CLAP", "CP", "colorClap", "909 Kit", 3, None),
    ("CLOSED HAT", "CH", "colorClosed", "909 Kit", 6, None),
    ("OPEN HAT", "OH", "colorOpen", "909 Kit", 10, None),
    ("LOW TOM", "LT", "colorTom", "909 Kit", 5, None),
    ("HIGH TOM", "HT", "colorTom", "909 Kit", 11, None),
    ("COWBELL", "CB", "colorBell", "808 Kit", 20, None),
    ("PUNCH KICK", "PK", "colorKick", "Punchy Kit", 0, None),
    ("RIM", "RS", "colorSnare", "909 Kit", 1, None),
    ("CONGA", "CG", "colorTom", "Latin Kit", None,
     lambda v: v[SHAPE1] in (0, 1) and 150 < hz(v, 0) < 450 and decay_seconds(v[58]) < 0.6),
    ("CLAVE", "CL", "colorBell", None, None,
     lambda v: v[SHAPE1] in (0, 1) and hz(v, 0) > 1500 and v[58] < 45),
    ("SHAKER", "SH", "colorClosed", None, None,
     lambda v: v[SHAPE1] == 5 and v[57] > 5 and v[58] < 62 and v[31] == 3),
    ("CRASH", "CY", "colorOpen", "909 Kit", 13, None),
    ("ZAP", "ZP", "colorOther", None, None,
     lambda v: v[4] > 115 and v[SHAPE1] in (0, 1) and hz(v, 0) < 300 and v[21] > 0),
    ("FM PERC", "FM", "colorOther", None, None,
     lambda v: v[8] > 60 and v[SHAPE1] == 1 and v[SHAPE2] in (0, 1) and v[58] < 75),
    ("METAL HIT", "MT", "colorBell", None, None, lambda v: v[23] > 70),
    ("DIGI NOISE", "DN", "colorOther", None, None, lambda v: v[SHAPE1] == 4 and v[21] > 60),
    ("CRACKLE", "CR", "colorOther", None, None, lambda v: v[28] > 60 and v[30] >= 20),
    ("SUB DROP", "SB", "colorKick", None, 0, lambda v: v[SHAPE1] in (0, 1) and hz(v, 0) < 40 and v[58] > 75),
    ("PINK BURST", "PB", "colorClap", None, None, lambda v: v[SHAPE1] == 5 and v[1] < 80 and v[31] == 1),
    ("PULSE PERC", "PP", "colorBell", None, None, lambda v: v[SHAPE1] == 2 and v[31] == 1 and v[33] > 60),
    ("SAW TOM", "ST", "colorTom", None, None, lambda v: v[SHAPE1] == 3 and v[4] > 70 and v[58] < 85),
]


def c_string(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def line(name, short, color, group, v):
    return "        rack({}, {}, {}, {}, {{{}}}),".format(c_string(name), c_string(short), color, c_string(group),
                                                        ", ".join(str(x) for x in v))


def main():
    blob = open(sys.argv[1], "rb").read()
    found = []  # (kit, slot, values)
    seen = set()
    skipped = 0
    names = {}
    for kit, sounds in kits(blob):
        if kit.startswith("Ini Program") or kit.startswith("Random Program"):
            continue  # the blank program and a dice roll
        names[kit] = names.get(kit, 0) + 1
        if names[kit] > 1:
            kit = "{} {}".format(kit, names[kit])  # another kit of the same name
        for slot, d in enumerate(sounds):
            if d is None:
                continue
            v = values(d)
            key = tuple(v)
            if key in seen:
                continue
            seen.add(key)
            if not audible(v):
                skipped += 1
                continue
            found.append((kit, slot, v))

    head = ["// Generated by core/tools/rack_kits.py from resources/rack_attack_sounds.zip: do not edit.",
            "// The Waldorf RackAttack factory programs; see the script for the SysEx layout."]
    basic = head + ["// The old ATTACK presets' places (sessions store the index), each a factory sound of its kind:"]
    for name, short, color, kit, slot, test in LEGACY:
        pick = next((f for f in found if (kit is None or f[0] == kit) and (slot is None or f[1] == slot) and
                     (test is None or test(f[2]))), None)
        if pick is None:
            sys.exit("no factory sound for " + name)
        basic.append("        // " + name + ": " + pick[0] + " " + SLOTS[pick[1]])
        basic.append(line(name, short, color, "BASIC", pick[2]))
    every = head + ["// Every factory sound, by kit:"]
    for kit, slot, v in found:
        every.append(line(kit + " " + SLOTS[slot], SHORT[slot], COLOR[slot], kit, v))
    for name, lines in (("RackBasic.inc", basic), ("RackKits.inc", every)):
        with open(sys.argv[2] + "/" + name, "w", newline=NL) as f:
            f.write(NL.join(lines) + NL)
    print("rack_kits: {} sounds, {} silent or external left out".format(len(found), skipped), file=sys.stderr)


if __name__ == "__main__":
    main()
