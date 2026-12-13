#!/usr/bin/env python3
"""brain/ctrlr6/xiao-synth/xiao-synth.json: the Seeed XIAO MIDI Synthesizer (Dream SAM2695), from the
SAM2695 datasheet's MIDI implementation (CC, RPN, GS NRPN 01xxh, Dream NRPN 37xxh, GS SysEx)."""
import json

params = []
def p(id, name, type, number=0, default=0, min=0, max=127, options=None, center=None, script=None, display=None, group=None):
    d = {"id": id, "name": name, "type": type}
    if type != "sysex" or number:
        d["number"] = number
    d["min"], d["max"], d["default"] = min, max, default
    if options: d["options"] = options
    if center is not None: d["center"] = center
    if script: d["script"] = script
    if display: d["display"] = display
    if group: d["group"] = group
    params.append(d)

def nrpn(msb, lsb): return msb * 128 + lsb

# ---- the part (one MIDI channel; channel 10 plays the drum sets) ----
p("bank", "Bank", "sysex", default=0, max=1, options=["GM", "MT-32"],
  script="return {0xB0 | channel, 0, value == 1 and 127 or 0}", group="PART")
p("volume", "Volume", "cc", 7, 100, group="PART")
p("expression", "Expression", "cc", 11, 127, group="PART")
p("pan", "Pan", "cc", 10, 64, center=64, group="PART")
p("modwheel", "Mod Wheel", "cc", 1, 0, group="PART")
p("porta_time", "Portamento Time", "cc", 5, 0, group="PART")
p("porta", "Portamento", "cc", 65, 0, max=1, options=["OFF", "ON"],
  script=None, group="PART")
params[-1]["type"] = "sysex"; params[-1].pop("number")
params[-1]["script"] = "return {0xB0 | channel, 65, value == 1 and 127 or 0}"
p("sustain", "Sustain", "sysex", default=0, max=1, options=["OFF", "ON"],
  script="return {0xB0 | channel, 64, value == 1 and 127 or 0}", group="PART")
p("mono", "Mono", "sysex", default=0, max=1, options=["OFF", "ON"],
  script="return {0xB0 | channel, value == 1 and 126 or 127, 0}", group="PART")
p("bend_range", "Bend Range", "rpn", 0, 2, max=24, display="return value .. ' st'", group="PART")
p("fine_tune", "Fine Tune", "rpn", 1, 64, center=64, display="return string.format('%+d c', math.floor((value - 64) * 100 / 64 + 0.5))", group="PART")
p("coarse_tune", "Coarse Tune", "rpn", 2, 64, center=64, display="return string.format('%+d st', value - 64)", group="PART")
p("reverb_send", "Reverb Send", "cc", 91, 40, group="PART")
p("chorus_send", "Chorus Send", "cc", 93, 0, group="PART")
# GS tone edits, relative to the sound (64: as it is)
for id, name, lsb in (("vib_rate", "Vibrato Rate", 0x08), ("vib_depth", "Vibrato Depth", 0x09), ("vib_delay", "Vibrato Delay", 0x0A),
                      ("cutoff", "Cutoff", 0x20), ("resonance", "Resonance", 0x21),
                      ("attack", "Attack", 0x63), ("decay", "Decay", 0x64), ("release", "Release", 0x66)):
    p(id, name, "nrpn", nrpn(0x01, lsb), 64, center=64, group="TONE")

# ---- the chip (one for all channels: these are global) ----
def fx(key, name, default, opts=("OFF", "ON"), max=1):
    p("fx_" + key, name, "sysex", default=default, max=max, options=list(opts),
      script=f"FX.{key} = value; return fxBits(channel)", group="EFFECTS")
fx("rev", "Reverb", 1)
fx("chr", "Chorus", 1)
fx("om", "Spatial", 1)
fx("eq", "Equalizer", 2, ("OFF", "2 BAND", "4 BAND"), 2)
fx("mic", "Mic In", 0)
fx("ech", "Mic Echo", 0)
p("reverb_type", "Reverb Type", "cc", 80, 4, max=7,
  options=["ROOM 1", "ROOM 2", "ROOM 3", "HALL 1", "HALL 2", "PLATE", "DELAY", "PAN DELAY"], group="EFFECTS")
p("chorus_type", "Chorus Type", "cc", 81, 2, max=7,
  options=["CHO 1", "CHO 2", "CHO 3", "CHO 4", "FDBK", "FLANGE", "SHORT", "FB DLY"], group="EFFECTS")
def gs(id, name, lsb, default, group="EFFECTS", **kw):
    p(id, name, "sysex", default=default, script=f"return gs(0x40, 0x01, 0x{lsb:02X}, value)", group=group, **kw)
gs("reverb_level", "Reverb Level", 0x33, 64)
gs("reverb_time", "Reverb Time", 0x34, 64)
gs("reverb_feedback", "Delay Feedback", 0x35, 0)
gs("chorus_level", "Chorus Level", 0x3A, 64)
gs("chorus_feedback", "Chorus Feedback", 0x3B, 8)
gs("chorus_delay", "Chorus Delay", 0x3C, 80)
gs("chorus_rate", "Chorus Rate", 0x3D, 3)
gs("chorus_depth", "Chorus Depth", 0x3E, 19)
eqdb = "return string.format('%+.1f dB', (value - 64) * 12 / 64)"
for id, name, lsb, d in (("eq_bass", "EQ Bass", 0x00, 0x60), ("eq_lowmid", "EQ Low Mid", 0x01, 0x40),
                         ("eq_highmid", "EQ High Mid", 0x02, 0x40), ("eq_treble", "EQ Treble", 0x03, 0x60)):
    p(id, name, "nrpn", nrpn(0x37, lsb), d, center=64, display=eqdb, group="EFFECTS")
for id, name, lsb, d, top in (("eqf_bass", "EQ Bass Freq", 0x08, 0x0C, 4700), ("eqf_lowmid", "EQ Low Mid Freq", 0x09, 0x1B, 4200),
                              ("eqf_highmid", "EQ High Mid Freq", 0x0A, 0x72, 4200), ("eqf_treble", "EQ Treble Freq", 0x0B, 0x40, 18750)):
    p(id, name, "nrpn", nrpn(0x37, lsb), d, display=f"return hz(value * {top} / 127)", group="EFFECTS")
p("spatial_volume", "Spatial Volume", "nrpn", nrpn(0x37, 0x20), 0, group="EFFECTS")
p("spatial_delay", "Spatial Delay", "nrpn", nrpn(0x37, 0x2C), 0x1D, group="EFFECTS")
p("spatial_input", "Spatial Input", "sysex", default=0, max=1, options=["STEREO", "MONO"],
  script="return nrpn37(channel, 0x2D, value == 1 and 127 or 0)", group="EFFECTS")
p("master_volume", "Master Volume", "nrpn", nrpn(0x37, 0x07), 127, group="MASTER")
p("gm_volume", "Synth Volume", "nrpn", nrpn(0x37, 0x22), 127, group="MASTER")
p("gm_pan", "Synth Pan", "nrpn", nrpn(0x37, 0x23), 64, center=64, group="MASTER")
p("clip", "Clipping", "sysex", default=0, max=1, options=["SOFT", "HARD"],
  script="return nrpn37(channel, 0x13, value == 1 and 127 or 0)", group="MASTER")
p("key_shift", "Key Shift", "sysex", default=64, min=40, max=88, center=64,
  script="return gs(0x40, 0x00, 0x05, value)", display="return string.format('%+d st', value - 64)", group="MASTER")
# the microphone input: where a second voice's audio (the mangler) can join the mix
p("mic_volume", "Mic Volume", "nrpn", nrpn(0x37, 0x24), 64, group="MIC IN")
p("mic_pan", "Mic Pan", "nrpn", nrpn(0x37, 0x26), 64, center=64, group="MIC IN")
p("echo_level", "Echo Level", "nrpn", nrpn(0x37, 0x28), 127, group="MIC IN")
p("echo_time", "Echo Time", "nrpn", nrpn(0x37, 0x29), 0x2B, display="return string.format('%d ms', math.floor(value * 380 / 127 + 0.5))", group="MIC IN")
p("echo_feedback", "Echo Feedback", "nrpn", nrpn(0x37, 0x2A), 0x42, group="MIC IN")
p("mic_post", "Mic Post FX", "sysex", default=0, max=1, options=["DRY", "EQ+SPATIAL"],
  script="return nrpn37(channel, 0x19, value == 1 and 127 or 0)", group="MIC IN")

lib = """-- GS SysEx (Roland address, checksum; the chip ignores the checksum but others will not)
function gs(a1, a2, a3, v)
  local sum = (a1 + a2 + a3 + v) % 128
  return {0xF0, 0x41, 0x00, 0x42, 0x12, a1, a2, a3, v & 0x7F, (128 - sum) % 128, 0xF7}
end
-- a Dream NRPN 37xxh
function nrpn37(channel, lsb, v)
  local st = 0xB0 | channel
  return {{st, 99, 0x37}, {st, 98, lsb}, {st, 6, v & 0x7F}}
end
-- NRPN 375Fh switches every effect at once: one byte of bits, shared by all channels (one chip),
-- so each switch keeps its bit here and sends the whole byte. Power-up: 3Bh.
FX = {rev = 1, chr = 1, om = 1, eq = 2, mic = 0, ech = 0}
function fxBits(channel)
  local eq = FX.eq == 2 and 3 or (FX.eq == 1 and 2 or 0)
  local bits = (FX.ech << 6) | (FX.rev << 5) | (FX.chr << 4) | (FX.om << 3) | (FX.mic << 2) | eq
  return nrpn37(channel, 0x5F, bits)
end
function hz(f)
  if f >= 1000 then return string.format('%.1f kHz', f / 1000) end
  return string.format('%d Hz', math.floor(f + 0.5))
end"""

def ctl(param, label, style, widget=None):
    c = {"param": param, "label": label, "style": style}
    if widget: c["widget"] = widget
    return c

INK, BG, ACC = "#e8f1ea", "#13201a", "#7bc043"   # the board's green
def panel(title, groups, width=1.0):
    return {"title": title, "width": width, "ink": INK, "background": BG, "accent": ACC, "groups": groups}
def group(title, controls): return {"title": title, "controls": controls}

pages = [
    {"name": "PART", "panels": [
        panel("PART", [
            group("SOUND", [ctl("bank", "BANK", "dark", "switch"), ctl("volume", "VOLUME", "silver"),
                            ctl("expression", "EXPR", "silver"), ctl("pan", "PAN", "white")]),
            group("PLAY", [ctl("modwheel", "MOD", "silver"), ctl("porta_time", "GLIDE", "blue"),
                           ctl("porta", "GLIDE", "dark", "switch"), ctl("sustain", "HOLD", "dark", "switch"),
                           ctl("mono", "MONO", "dark", "switch")]),
        ], 1.3),
        panel("TUNE / SENDS", [
            group("TUNE", [ctl("bend_range", "BEND", "white"), ctl("coarse_tune", "COARSE", "white"),
                           ctl("fine_tune", "FINE", "white")]),
            group("SENDS", [ctl("reverb_send", "REVERB", "brown"), ctl("chorus_send", "CHORUS", "brown")]),
        ], 0.8),
    ]},
    {"name": "TONE", "panels": [
        panel("FILTER / ENVELOPE", [
            group("FILTER", [ctl("cutoff", "CUTOFF", "red"), ctl("resonance", "RESO", "red")]),
            group("ENVELOPE", [ctl("attack", "ATTACK", "green"), ctl("decay", "DECAY", "green"),
                               ctl("release", "RELEASE", "green")]),
        ], 1.0),
        panel("VIBRATO", [
            group("VIBRATO", [ctl("vib_rate", "RATE", "blue"), ctl("vib_depth", "DEPTH", "blue"),
                              ctl("vib_delay", "DELAY", "blue")]),
        ], 0.6),
    ]},
    {"name": "FX", "panels": [
        panel("REVERB", [
            group("REVERB", [ctl("fx_rev", "ON", "dark", "switch"), ctl("reverb_type", "TYPE", "black"),
                             ctl("reverb_level", "LEVEL", "brown"), ctl("reverb_time", "TIME", "brown"),
                             ctl("reverb_feedback", "DLY FB", "brown")]),
        ], 1.0),
        panel("CHORUS", [
            group("CHORUS", [ctl("fx_chr", "ON", "dark", "switch"), ctl("chorus_type", "TYPE", "black"),
                             ctl("chorus_level", "LEVEL", "blue")]),
            group("MOTION", [ctl("chorus_rate", "RATE", "blue"), ctl("chorus_depth", "DEPTH", "blue"),
                             ctl("chorus_delay", "DELAY", "blue"), ctl("chorus_feedback", "FDBK", "blue")]),
        ], 1.0),
    ]},
    {"name": "EQ", "panels": [
        panel("EQUALIZER", [
            group("LEVEL", [ctl("fx_eq", "EQ", "black"), ctl("eq_bass", "BASS", "white"), ctl("eq_lowmid", "LO MID", "white"),
                            ctl("eq_highmid", "HI MID", "white"), ctl("eq_treble", "TREBLE", "white")]),
            group("FREQUENCY", [ctl("eqf_bass", "BASS", "silver"), ctl("eqf_lowmid", "LO MID", "silver"),
                                ctl("eqf_highmid", "HI MID", "silver"), ctl("eqf_treble", "TREBLE", "silver")]),
        ], 1.0),
    ]},
    {"name": "MASTER", "panels": [
        panel("MASTER", [
            group("OUTPUT", [ctl("master_volume", "MASTER", "silver"), ctl("gm_volume", "SYNTH", "silver"),
                             ctl("gm_pan", "PAN", "white"), ctl("clip", "CLIP", "dark", "switch"),
                             ctl("key_shift", "TRANSPOSE", "white")]),
        ], 1.2),
        panel("SPATIAL", [
            group("SPATIAL", [ctl("fx_om", "ON", "dark", "switch"), ctl("spatial_volume", "AMOUNT", "green"),
                              ctl("spatial_delay", "DELAY", "green"), ctl("spatial_input", "INPUT", "dark", "switch")]),
        ], 1.0),
    ]},
    {"name": "MIC IN", "panels": [
        panel("MIC IN", [
            group("INPUT", [ctl("fx_mic", "MIC", "dark", "switch"), ctl("mic_volume", "VOLUME", "red"),
                            ctl("mic_pan", "PAN", "white"), ctl("mic_post", "POST", "dark", "switch")]),
            group("ECHO", [ctl("fx_ech", "ECHO", "dark", "switch"), ctl("echo_level", "LEVEL", "brown"),
                           ctl("echo_time", "TIME", "brown"), ctl("echo_feedback", "FDBK", "brown")]),
        ], 1.0),
    ]},
]

# the whole synth on one page, for the big display (like the Evolver's PANEL): the small-screen
# pages' groups, three panels of them side by side
def groups_of(*names):
    out = []
    for pg in pages:
        for pn in pg["panels"]:
            for g in pn["groups"]:
                if g["title"] in names:
                    out.append(g)
    order = {n: i for i, n in enumerate(names)}
    return sorted(out, key=lambda g: order[g["title"]])
pages.insert(0, {"name": "PANEL", "panels": [
    panel("PART / TONE", groups_of("SOUND", "PLAY", "TUNE", "SENDS", "FILTER", "ENVELOPE", "VIBRATO"), 1.15),
    panel("EFFECTS", groups_of("REVERB", "CHORUS", "MOTION", "SPATIAL"), 1.0),
    panel("EQ / MASTER", groups_of("LEVEL", "FREQUENCY", "OUTPUT", "INPUT", "ECHO"), 1.0),
]})

doc = {
    "format": "ctrlr6", "version": 1,
    "device": {"id": "xiao-synth", "name": "XIAO Synth", "manufacturer": "Seeed Studio",
               "model": "XIAO MIDI Synthesizer (SAM2695)", "channel": 1, "programs": 128},
    "midi": {"parameters": params},
    "ui": {
        "targets": [{"name": "desktop", "width": 1920, "height": 1080, "capabilities": ["mouse", "keyboard", "hover"]},
                    {"name": "touch", "width": 1280, "height": 800, "capabilities": ["touch", "multitouch"]}],
        "resources": {"icon": "icon.svg"},
        "keyboard": True,
        "pages": pages,
    },
    "presets": [
        {"name": "INIT", "program": 0, "values": {}},
        {"name": "DRY", "values": {"fx_rev": 0, "fx_chr": 0, "fx_om": 0, "fx_eq": 0, "reverb_send": 0, "chorus_send": 0}, "whole": False},
        {"name": "SYNTH LEAD", "program": 81, "values": {"cutoff": 80, "resonance": 90, "attack": 50, "release": 60,
                                                         "vib_depth": 76, "vib_delay": 80, "porta_time": 20, "reverb_send": 30, "chorus_send": 20}},
        {"name": "WARM PAD", "program": 89, "values": {"attack": 90, "release": 96, "cutoff": 56, "reverb_send": 90, "chorus_send": 60}},
        {"name": "MANGLER ECHO", "values": {"fx_mic": 1, "fx_ech": 1, "mic_volume": 100, "echo_level": 90,
                                            "echo_time": 64, "echo_feedback": 80}, "whole": False},
    ],
    "hooks": {"lib": lib},
}
for pr in doc["presets"]:
    if pr.get("whole") is None:
        pass
out = "y:/Documents/DipTrace/Projects/Twonk/core/ctrlr6/xiao-synth/xiao-synth.json"
import os
os.makedirs(os.path.dirname(out), exist_ok=True)
with open(out, "w", newline="\n") as f:
    json.dump(doc, f, indent=2)
    f.write("\n")
print(len(params), "parameters")
