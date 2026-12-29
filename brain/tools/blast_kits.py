#!/usr/bin/env python3
"""Turn the drum kits of a Twisted Electrons Blast Beats SD card into drum synth presets.

    python3 brain/tools/blast_kits.py food/blastbeats-factory-card.zip > brain/src/DRUMS/BLAST/BlastKits.inc

Reads /KITS/BANKn/DRUMn.BB straight from the card's zip and prints one BLAST preset per voice of
each kit (KICK, SNARE, TOM, C.HAT, O.HAT, CYMBAL) as make(...) lines for DrumPresets.cpp. A voice
that sounds the same as one already printed, is turned off (volume 0..2) or cannot sound (a
cymbal on wave 3) is left out. Song folders (/SONGS/.../KITS) are not read.

The file (from the firmware, R2 6.x): the kit's RAM image, 36 bytes then 4 more.
    byte 0      the chip's register 0xBD as it was (which drums were keyed): not a setting
    bytes 1-35  fader positions 0..15, for MIDI CC 20-54 (the firmware stores CC value >> 3)
    bytes 36-38 the hats' MULT, TUNE and FALL (CC 55-57, added later); byte 39 unused
    the rest of the 512 bytes is whatever the write buffer held before

How the firmware turns a position v into the chip's registers, with the factory settings
(safe envelope ranges and faster pitch fall on, octave in the middle):
    volume      TL = 63 - 4v
    wave        v >> 1 (TOM and HAT ignore v > 13; the snare plays 2 for 3..5)
    feedback    v >> 1
    mult        BD: map(v, 0..15 -> 1..15); TOM: v; SD (operator 13, shared with the hats): 1..15
    attack      AR = map(15 - v, 0..15 -> 4..9)
    decay       RR = map(15 - v, 0..15 -> 4..9) BD, 6..10 SD / TOM / CYM; the hats 6..12 closed,
                and (that >> 1) + 2 open; DR and SL stay 0, so the sound decays at RR from its peak
    tune        pitch = 64v, F-number = pitch / 2 on block 0 (2.1..48.5 Hz on the channel)
    fall        pitch += [-20 -13 -9 -6 -4 -2 -1 0 0 1 2 4 6 9 13 20][v] every 5 ms, kept in 90..4023
    BD mod mult (64v kept >= 90, moved by its fall) / 64 - 1
The hats and the cymbal have no pitch of their own: their operators sit on the snare's channel
(7) and the tom's (8), at wherever those pitches have come to rest. The hats' TUNE sets the
cymbal operator's MULT, which in practice stays 15.
"""

import math
import sys
import zipfile

CHIP_RATE = 14318181.0 / 288.0
HZ_PER_FNUM = CHIP_RATE / 1048576.0
FALL_STEPS = [-20, -13, -9, -6, -4, -2, -1, 0, 0, 1, 2, 4, 6, 9, 13, 20]


def safe_map(x, low, high):
    """Arduino's map(x, 0, 15, low, high), as the firmware's safe envelope ranges use it."""
    return low + (x * (high - low)) // 15


def tune_hz(v):
    """The channel frequency of TUNE v: F-number 32v, never under 45 (pitch is kept >= 90)."""
    return max(32 * v, 45) * HZ_PER_FNUM


def fall(v):
    """FALL v as the drum synth's FALL (-1..1, above 0 a fall), at the same speed."""
    steps = FALL_STEPS[v]
    return round(-math.copysign(math.sqrt(abs(steps) / 20.0), steps), 3) if steps else 0.0


def resting_hz(tune, fall_v):
    """Where a channel's pitch rests between its own hits: it ran to an end, or stays put."""
    steps = FALL_STEPS[fall_v]
    if steps < 0:
        return 45 * HZ_PER_FNUM
    if steps > 0:
        return 1023 * HZ_PER_FNUM
    return tune_hz(tune)


def attack(v):
    return 15 - safe_map(15 - v, 4, 9)


def decay(v, low, high):
    return 15 - safe_map(15 - v, low, high)


def wave_upto13(v):
    return v >> 1 if v <= 13 else 0


def snare_wave(v):
    w = min(v >> 1, 7)
    return 2 if 3 <= w <= 5 else w


def voices(b):
    """The kit's six voices as (name, short, colour, [(param, value)]) in the drum synth's terms."""
    # operator 13 (the hats' operator, the snare's phase): the hats' MULT once the kit has one
    op13_mult = b[36] if b[36] else min(max(b[19], 1), 15)
    hat_wave = wave_upto13(b[26])
    sd_rest, tom_rest = resting_hz(b[17], b[18]), resting_hz(b[27], b[28])
    closed_rr = safe_map(15 - b[35], 6, 12)
    common = [("model", "blast")]

    kick = common + [
        ("bbInstrument", "bd"), ("bbLevel", 4 * b[1]), ("bbWave", b[2] >> 1), ("bbFeedback", b[3] >> 1),
        ("bbMult", 1 + (b[4] * 14) // 15), ("bbTune", tune_hz(b[5])), ("bbFall", fall(b[6])),
        ("bbAttack", attack(b[7])), ("bbDecay", decay(b[8], 4, 9)),
        ("bbModLevel", 4 * b[9]), ("bbModWave", b[10] >> 1), ("bbModMult", max(b[11], 1) - 1),
        ("bbModFall", fall(b[12])), ("bbModAttack", attack(b[13])), ("bbModDecay", decay(b[14], 4, 9))]
    snare = common + [
        ("bbInstrument", "sd"), ("bbLevel", 4 * b[15]), ("bbWave", snare_wave(b[16])), ("bbMult", op13_mult),
        ("bbTune", tune_hz(b[17])), ("bbFall", fall(b[18])), ("bbAttack", attack(b[20])), ("bbDecay", decay(b[21], 6, 10))]
    tom = common + [
        ("bbInstrument", "tom"), ("bbLevel", 4 * b[23]), ("bbWave", wave_upto13(b[25])), ("bbMult", b[29]),
        ("bbTune", tune_hz(b[27])), ("bbFall", fall(b[28])), ("bbAttack", attack(b[31])), ("bbDecay", decay(b[34], 6, 10))]
    hat = common + [
        ("bbInstrument", "hat"), ("bbLevel", 4 * b[24]), ("bbWave", hat_wave), ("bbMult", op13_mult),
        ("bbTune", sd_rest), ("bbFall", 0.0), ("bbModMult", 15), ("bbModTune", tom_rest), ("bbAttack", attack(b[32]))]
    cymbal = common + [
        ("bbInstrument", "cym"), ("bbLevel", 4 * b[22]), ("bbWave", hat_wave), ("bbMult", 15),
        ("bbTune", tom_rest), ("bbFall", 0.0), ("bbModMult", op13_mult), ("bbModTune", sd_rest),
        ("bbAttack", attack(b[30])), ("bbDecay", decay(b[33], 6, 10))]
    return [
        ("KICK", "BD", "colorKick", kick),
        ("SNARE", "SD", "colorSnare", snare),
        ("TOM", "TM", "colorTom", tom),
        ("C.HAT", "CH", "colorClosed", hat + [("bbDecay", 15 - closed_rr)]),
        ("O.HAT", "OH", "colorOpen", hat + [("bbDecay", 15 - ((closed_rr >> 1) + 2))]),
        ("CYMBAL", "CY", "colorBell", cymbal),
    ]


# what every BLAST preset sets, so nothing falls back to the parameters' own defaults
EVERY = {"bbLevel": 0, "bbWave": 0, "bbMult": 1, "bbTune": 4.0, "bbFall": 0.0, "bbAttack": 4, "bbDecay": 8,
         "bbModLevel": 0, "bbModWave": 0, "bbModMult": 1, "bbModTune": 4.0, "bbModFall": 0.0, "bbModAttack": 4,
         "bbModDecay": 8, "bbFeedback": 0}


def value_text(value):
    if isinstance(value, str):
        return value
    if isinstance(value, float):
        text = "%.3g" % value if abs(value) < 100 else "%.1f" % value
        return (text if "." in text else text + ".0") + "f"
    return "%d.0f" % value


def main():
    card = zipfile.ZipFile(sys.argv[1])
    print("// Generated by brain/tools/blast_kits.py from the Blast Beats factory SD card: the drum kits")
    print("// in /KITS, one preset per voice (BBbank.kit). Do not edit; run the script again.")
    seen = set()
    for bank in range(1, 11):
        for kit in range(1, 11):
            name = "KITS/BANK%d/DRUM%d.BB" % (bank, kit)
            try:
                data = card.read(name)
            except KeyError:
                continue
            for voice, short, color, settings in voices(data):
                values = dict(EVERY)
                values.update(dict(settings))
                if values["bbLevel"] <= 8:
                    continue  # the kit has this voice turned off, or as good as (volume 0..2)
                if values["bbInstrument"] == "cym" and values["bbWave"] == 3:
                    continue  # the cymbal's phase is only ever 1/4 or 3/4 of a cycle: wave 3 is silent there
                key =tuple(sorted((k, round(v, 3) if isinstance(v, float) else v) for k, v in values.items()))
                if key in seen:
                    continue
                seen.add(key)
                order = ["model", "bbInstrument"] + [k for k in EVERY if k in values]
                body = ", ".join("{S::%s, %s}" % (k, value_text(values[k])) for k in order)
                print('make("BB%d.%d %s", "%s", %s, {%s}),' % (bank, kit, voice, short, color, body))


if __name__ == "__main__":
    main()
