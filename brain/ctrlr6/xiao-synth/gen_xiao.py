#!/usr/bin/env python3
"""brain/ctrlr6/xiao-synth/xiao-synth.json: the Seeed XIAO MIDI Synthesizer (Dream SAM2695), from the
SAM2695 datasheet's MIDI implementation (CC, RPN, GS NRPN 01xxh and 18h-1Exxh, Dream NRPN 37xxh, GS
SysEx) and the twonk firmware's own controls (limbs/xiaosynth/firmware: NRPN 70xxh, SysEx F0 7D 58).

    python3 gen_xiao.py      (writes xiao-synth.json next to this file)
"""
import json
import os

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
def switch(id, name, script, default=0, options=("OFF", "ON"), group=None):
    p(id, name, "sysex", default=default, max=len(options) - 1, options=list(options), script=script, group=group)

NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
note_display = "return noteName(value)"
st_display = "return string.format('%+d st', value - 64)"

# ---- the part (one MIDI channel; channel 10 plays the drum sets) ----
switch("bank", "Bank", "return {0xB0 | channel, 0, value == 1 and 127 or 0}", options=("GM", "MT-32"), group="PART")
p("volume", "Volume", "cc", 7, 100, group="PART")
p("expression", "Expression", "cc", 11, 127, group="PART")
p("pan", "Pan", "cc", 10, 64, center=64, group="PART")
p("modwheel", "Mod Wheel", "cc", 1, 0, group="PART")
p("porta_time", "Portamento Time", "cc", 5, 0, group="PART")
switch("porta", "Portamento", "return {0xB0 | channel, 65, value == 1 and 127 or 0}", group="PART")
switch("sustain", "Sustain", "return {0xB0 | channel, 64, value == 1 and 127 or 0}", group="PART")
switch("mono", "Mono", "return {0xB0 | channel, value == 1 and 126 or 127, 0}", group="PART")
switch("rhythm", "Part Mode", "return gs(0x40, 0x10 | part(channel), 0x15, value)", options=("SOUND", "DRUMS"), group="PART")
p("vel_depth", "Velocity Depth", "sysex", default=64, script="return gs(0x40, 0x10 | part(channel), 0x1A, value)", group="PART")
p("vel_offset", "Velocity Offset", "sysex", default=64, center=64, script="return gs(0x40, 0x10 | part(channel), 0x1B, value)", group="PART")
p("bend_range", "Bend Range", "rpn", 0, 2, max=24, display="return value .. ' st'", group="PART")
p("fine_tune", "Fine Tune", "rpn", 1, 64, center=64, display="return string.format('%+d c', math.floor((value - 64) * 100 / 64 + 0.5))", group="PART")
p("coarse_tune", "Coarse Tune", "rpn", 2, 64, center=64, display=st_display, group="PART")
p("reverb_send", "Reverb Send", "cc", 91, 40, group="PART")
p("chorus_send", "Chorus Send", "cc", 93, 0, group="PART")
# GS tone edits, relative to the sound (64: as it is)
for id, name, lsb in (("vib_rate", "Vibrato Rate", 0x08), ("vib_depth", "Vibrato Depth", 0x09), ("vib_delay", "Vibrato Delay", 0x0A),
                      ("cutoff", "Cutoff", 0x20), ("resonance", "Resonance", 0x21),
                      ("attack", "Attack", 0x63), ("decay", "Decay", 0x64), ("release", "Release", 0x66)):
    p(id, name, "nrpn", nrpn(0x01, lsb), 64, center=64, group="TONE")

# ---- drums: the kit, and each instrument of it (GS NRPN 18h-1Eh, the note in the LSB) ----
KITS = [("STANDARD", 0), ("POWER", 16), ("BRUSH", 40), ("ORCHESTRA", 48), ("CM-64", 127)]
p("kit", "Drum Kit", "sysex", default=0, max=len(KITS) - 1, options=[k for k, _ in KITS],
  script="return {0xC0 | channel, KITS[value + 1]}", group="DRUMS")
p("drum_note", "Drum Note", "sysex", default=36, min=27, max=87, display=note_display,
  script="DRUM_NOTE = value\nreturn {0xF0, 0x7D, 0x58, 0x05, channel, value, 0xF7}", group="DRUMS")   # heard as chosen
DRUM_PARAMS = [("drum_pitch", "Pitch", 0x18, 64), ("drum_level", "Level", 0x1A, 127), ("drum_pan", "Pan", 0x1C, 64),
               ("drum_reverb", "Reverb", 0x1D, 64), ("drum_chorus", "Chorus", 0x1E, 0)]
for id, name, msb, d in DRUM_PARAMS:
    p(id, "Drum " + name, "sysex", default=d, center=64 if msb in (0x18, 0x1C) else None,
      display=st_display if msb == 0x18 else None,
      script=f"return drumNrpn(channel, 0x{msb:02X}, value)", group="DRUMS")

# ---- scale tuning (GS 40 1p 40, twelve values at once) ----
for i, n in enumerate(NOTES):
    p(f"scale_{i + 1}", "Scale " + n, "sysex", default=64, center=64,
      display="return string.format('%+d c', value - 64)", script=f"return scaleTune(channel, {i + 1}, value)", group="SCALE")

# ---- the modulation matrix (GS 40 2p xx): what each source does ----
DEST = [("pitch", "Pitch", 0, 0x40, st_display), ("tvf", "Cutoff", 1, 0x40, None), ("amp", "Amp", 2, 0x40, None),
        ("rate", "LFO Rate", 3, 0x40, None), ("lfo_pitch", "LFO Pitch", 4, 0x00, None), ("lfo_tvf", "LFO Cutoff", 5, 0x00, None),
        ("lfo_amp", "LFO Amp", 6, 0x00, None)]
SOURCES = [("mod", "Mod Wheel", 0x00, {"lfo_pitch": 0x0A}, ()), ("bend", "Bend", 0x10, {}, ("pitch", "rate")),
           ("caf", "Aftertouch", 0x20, {}, ("rate",)), ("cc1", "CC1", 0x40, {}, ("rate",)), ("cc2", "CC2", 0x50, {}, ("rate",))]
for src, sname, base, defaults, skip in SOURCES:
    for key, dname, off, d, disp in DEST:
        if key in skip: continue
        d = defaults.get(key, d)
        center = 64 if d == 0x40 else None
        p(f"{src}_{key}", f"{sname} {dname}", "sysex", default=d, center=center, display=disp,
          script=f"return gs(0x40, 0x20 | part(channel), 0x{base + off:02X}, value)", group="MOD")
p("cc1_number", "CC1 Number", "sysex", default=0x10, max=0x5F, display="return 'CC ' .. value",
  script="return gs(0x40, 0x10 | part(channel), 0x1F, value)", group="MOD")
p("cc2_number", "CC2 Number", "sysex", default=0x11, max=0x5F, display="return 'CC ' .. value",
  script="return gs(0x40, 0x10 | part(channel), 0x20, value)", group="MOD")

# ---- the chip (one for all channels: these are global) ----
def fx(key, name, default, opts=("OFF", "ON"), max=1):
    p("fx_" + key, name, "sysex", default=default, max=max, options=list(opts),
      script=f"FX.{key} = value; return fxBits(channel)", display="return fxText(value, '" + key + "')", group="EFFECTS")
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
def gs_global(id, name, lsb, default, group="EFFECTS", **kw):
    p(id, name, "sysex", default=default, script=f"return gs(0x40, 0x01, 0x{lsb:02X}, value)", group=group, **kw)
gs_global("reverb_level", "Reverb Level", 0x33, 64)
gs_global("reverb_time", "Reverb Time", 0x34, 64)
gs_global("reverb_feedback", "Delay Feedback", 0x35, 0)
gs_global("chorus_level", "Chorus Level", 0x3A, 64)
gs_global("chorus_feedback", "Chorus Feedback", 0x3B, 8)
gs_global("chorus_delay", "Chorus Delay", 0x3C, 80)
gs_global("chorus_rate", "Chorus Rate", 0x3D, 3)
gs_global("chorus_depth", "Chorus Depth", 0x3E, 19)
p("all_reverb", "Reverb Send (all)", "nrpn", nrpn(0x37, 0x15), 64, group="EFFECTS")
p("all_chorus", "Chorus Send (all)", "nrpn", nrpn(0x37, 0x16), 64, group="EFFECTS")
eqdb = "return string.format('%+.1f dB', (value - 64) * 12 / 64)"
for id, name, lsb, d in (("eq_bass", "EQ Bass", 0x00, 0x60), ("eq_lowmid", "EQ Low Mid", 0x01, 0x40),
                         ("eq_highmid", "EQ High Mid", 0x02, 0x40), ("eq_treble", "EQ Treble", 0x03, 0x60)):
    p(id, name, "nrpn", nrpn(0x37, lsb), d, center=64, display=eqdb, group="EFFECTS")
for id, name, lsb, d, top in (("eqf_bass", "EQ Bass Freq", 0x08, 0x0C, 4700), ("eqf_lowmid", "EQ Low Mid Freq", 0x09, 0x1B, 4200),
                              ("eqf_highmid", "EQ High Mid Freq", 0x0A, 0x72, 4200), ("eqf_treble", "EQ Treble Freq", 0x0B, 0x40, 18750)):
    p(id, name, "nrpn", nrpn(0x37, lsb), d, display=f"return hz(value * {top} / 127)", group="EFFECTS")
p("spatial_volume", "Spatial Volume", "nrpn", nrpn(0x37, 0x20), 0, group="EFFECTS")
p("spatial_delay", "Spatial Delay", "nrpn", nrpn(0x37, 0x2C), 0x1D, group="EFFECTS")
switch("spatial_input", "Spatial Input", "return nrpn37(channel, 0x2D, value == 1 and 127 or 0)", options=("STEREO", "MONO"), group="EFFECTS")
# where the post effects (spatial + EQ) apply
switch("gm_post", "Synth Post FX", "return nrpn37(channel, 0x18, value == 1 and 127 or 0)", default=1, options=("DRY", "EQ+SPATIAL"), group="EFFECTS")
switch("fx_post", "Rev/Cho Post FX", "return nrpn37(channel, 0x1A, value == 1 and 127 or 0)", default=1, options=("DRY", "EQ+SPATIAL"), group="EFFECTS")
p("master_volume", "Master Volume", "nrpn", nrpn(0x37, 0x07), 127, group="MASTER")
p("gm_volume", "Synth Volume", "nrpn", nrpn(0x37, 0x22), 127, group="MASTER")
p("gm_pan", "Synth Pan", "nrpn", nrpn(0x37, 0x23), 64, center=64, group="MASTER")
switch("clip", "Clipping", "return nrpn37(channel, 0x13, value == 1 and 127 or 0)", options=("SOFT", "HARD"), group="MASTER")
p("key_shift", "Key Shift", "sysex", default=64, min=40, max=88, center=64,
  script="return gs(0x40, 0x00, 0x05, value)", display=st_display, group="MASTER")
p("master_tune", "Master Tune", "sysex", default=100, max=200, center=100,
  script="return masterTune(value)", display="return string.format('%+d c', value - 100)", group="MASTER")
# the microphone input: where a second voice's audio (the mangler) can join the mix
p("mic_volume", "Mic Volume", "nrpn", nrpn(0x37, 0x24), 64, group="MIC IN")
p("mic_pan", "Mic Pan", "nrpn", nrpn(0x37, 0x26), 64, center=64, group="MIC IN")
p("echo_level", "Echo Level", "nrpn", nrpn(0x37, 0x28), 127, group="MIC IN")
p("echo_time", "Echo Time", "nrpn", nrpn(0x37, 0x29), 0x2B, display="return string.format('%d ms', math.floor(value * 380 / 127 + 0.5))", group="MIC IN")
p("echo_feedback", "Echo Feedback", "nrpn", nrpn(0x37, 0x2A), 0x42, group="MIC IN")
switch("mic_post", "Mic Post FX", "return nrpn37(channel, 0x19, value == 1 and 127 or 0)", options=("DRY", "EQ+SPATIAL"), group="MIC IN")
# the triple echo's three taps, each placed left-right (default: left, centre, right)
for id, name, lsb, d in (("echo_m_r", "Echo Main R", 0x34, 127), ("echo_m_l", "Echo Main L", 0x35, 127),
                         ("echo_1_r", "Echo Tap 1 R", 0x30, 0), ("echo_1_l", "Echo Tap 1 L", 0x31, 0),
                         ("echo_2_r", "Echo Tap 2 R", 0x32, 0), ("echo_2_l", "Echo Tap 2 L", 0x33, 0)):
    p(id, name, "nrpn", nrpn(0x37, lsb), d, group="MIC IN")

# ---- the firmware's own: layers (NRPN 70xxh on the channel they set) and the state ----
FW = 0x70
p("layer_mode", "Layer Mode", "nrpn", nrpn(FW, 0), 0, max=3, options=["OFF", "UNISON", "LAYER", "SPLIT"], group="LAYER")
p("layer_partner", "Layer Channel", "nrpn", nrpn(FW, 1), 15, max=15, display="return 'CH ' .. (value + 1)", group="LAYER")
p("layer_program", "Layer Program", "nrpn", nrpn(FW, 2), 0, display="return tostring(value + 1)", group="LAYER")
p("layer_detune", "Detune", "nrpn", nrpn(FW, 3), 8, max=64, display="return string.format('%d c', math.floor(value * 100 / 64 + 0.5))", group="LAYER")
p("layer_transpose", "Layer Transpose", "nrpn", nrpn(FW, 4), 64, min=40, max=88, center=64, display=st_display, group="LAYER")
p("layer_level", "Layer Level", "nrpn", nrpn(FW, 5), 127, group="LAYER")
p("layer_spread", "Stereo Spread", "nrpn", nrpn(FW, 6), 0, max=64, group="LAYER")
p("layer_split", "Split Point", "nrpn", nrpn(FW, 7), 60, display=note_display, group="LAYER")
p("vel_curve", "Velocity Curve", "nrpn", nrpn(FW, 8), 0, max=3, options=["LINEAR", "SOFT", "HARD", "FIXED"], group="LAYER")
def action(id, name, script):
    p(id, name, "sysex", default=0, max=1, options=["-", name.split()[-1].upper()], script=f"if value ~= 1 then return {{{{}}}} end\n{script}", group="MEMORY")
action("fw_read", "Read State", "return {0xF0, 0x7D, 0x58, 0x01, channel, 0xF7}")
p("fw_slot", "Slot", "sysex", default=0, max=7, display="return tostring(value + 1)", script="SLOT = value\nreturn {0xF0, 0x7D, 0x58, 0x06, value, 0xF7}", group="MEMORY")   # is it used?
action("fw_store", "Store Slot", "return {0xF0, 0x7D, 0x58, 0x10, SLOT, 0xF7}")
action("fw_recall", "Recall Slot", "return {0xF0, 0x7D, 0x58, 0x11, SLOT, 0xF7}")
action("fw_init", "Init All", "return {0xF0, 0x7D, 0x58, 0x12, 0xF7}")

# the GS addresses the panel shows, for what the firmware reports back
gs_global_map = {f"64:1:{int(s['script'].split('0x')[3].split(',')[0], 16)}": s["id"]
                 for s in params if s.get("script", "").startswith("return gs(0x40, 0x01")}
gs_global_map["64:0:5"] = "key_shift"
gs_part_map = {}
for s in params:
    sc = s.get("script", "")
    for block in ("0x10", "0x20"):
        if sc.startswith(f"return gs(0x40, {block} | part(channel), "):
            off = int(sc.split(", ")[2], 16)
            gs_part_map[f"{int(block, 16)}:{off}"] = s["id"]

def lua_table(d): return "{" + ", ".join(f"['{k}'] = '{v}'" for k, v in d.items()) + "}"

lib = """-- GS SysEx (Roland address, checksum; the chip ignores the checksum but others will not)
function gsn(a1, a2, a3, data)
  local m = {0xF0, 0x41, 0x00, 0x42, 0x12, a1, a2, a3}
  local sum = a1 + a2 + a3
  for _, v in ipairs(data) do m[#m + 1] = v & 0x7F; sum = sum + (v & 0x7F) end
  m[#m + 1] = (128 - sum % 128) % 128
  m[#m + 1] = 0xF7
  return m
end
function gs(a1, a2, a3, v) return gsn(a1, a2, a3, {v}) end
-- a channel's GS part: part 0 is channel 10, the drums; then channels 1-9, then 11-16
function part(channel)
  if channel == 9 then return 0 elseif channel < 9 then return channel + 1 end
  return channel
end
-- a Dream NRPN 37xxh
function nrpn37(channel, lsb, v)
  local st = 0xB0 | channel
  return {{st, 99, 0x37}, {st, 98, lsb}, {st, 6, v & 0x7F}}
end
-- NRPN 375Fh switches every effect at once: one byte of bits, shared by all channels (one chip),
-- so each switch keeps its bit here and sends the whole byte. Each effect costs voices (datasheet 5).
FX = {rev = 1, chr = 1, om = 1, eq = 2, mic = 0, ech = 0}
function fxBits(channel)
  local eq = FX.eq == 2 and 3 or (FX.eq == 1 and 2 or 0)
  local bits = (FX.ech << 6) | (FX.rev << 5) | (FX.chr << 4) | (FX.om << 3) | (FX.mic << 2) | eq
  return nrpn37(channel, 0x5F, bits)
end
function voices()
  local v = 64 - 13 * FX.rev - 3 * FX.chr - FX.om - FX.mic - 3 * FX.ech
  if FX.eq == 1 then v = v - 4 elseif FX.eq == 2 then v = v - 8 end
  return v
end
local FX_NAMES = {rev = {'OFF', 'ON'}, chr = {'OFF', 'ON'}, om = {'OFF', 'ON'}, eq = {'OFF', '2 BAND', '4 BAND'}, mic = {'OFF', 'ON'}, ech = {'OFF', 'ON'}}
function fxText(value, key) return FX_NAMES[key][value + 1] .. string.format(' (%d V)', voices()) end
function hz(f)
  if f >= 1000 then return string.format('%.1f kHz', f / 1000) end
  return string.format('%d Hz', math.floor(f + 0.5))
end
local NOTE_NAMES = {'C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'}
function noteName(v) return NOTE_NAMES[v % 12 + 1] .. (v // 12 - 1) end
-- drums: the instrument being edited, and what was set for each (to show it again)
KITS = {""" + ", ".join(str(n) for _, n in KITS) + """}
DRUM_NOTE = 36
DRUM = {}
DRUM_IDS = {[0x18] = 'drum_pitch', [0x1A] = 'drum_level', [0x1C] = 'drum_pan', [0x1D] = 'drum_reverb', [0x1E] = 'drum_chorus'}
DRUM_DEFAULT = {[0x18] = 64, [0x1A] = 127, [0x1C] = 64, [0x1D] = 64, [0x1E] = 0}
function drumNrpn(channel, msb, v)
  DRUM[DRUM_NOTE] = DRUM[DRUM_NOTE] or {}
  DRUM[DRUM_NOTE][msb] = v
  local st = 0xB0 | channel
  return {{st, 99, msb}, {st, 98, DRUM_NOTE}, {st, 6, v & 0x7F}}
end
function showDrum()
  local d = DRUM[DRUM_NOTE] or {}
  for msb, id in pairs(DRUM_IDS) do param.update(id, d[msb] or DRUM_DEFAULT[msb]) end
end
-- scale tuning: all twelve go in one message
SCALE = {64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64}
function scaleTune(channel, i, v)
  SCALE[i] = v
  return gsn(0x40, 0x10 | part(channel), 0x40, SCALE)
end
-- master tune: -100.0 to +100.0 cents as four nibbles around 0400h (0.1 cent each)
function masterTune(v)
  local d = 0x400 + (v - 100) * 10
  return gsn(0x40, 0x00, 0x00, {(d >> 12) & 15, (d >> 8) & 15, (d >> 4) & 15, d & 15})
end
SLOT = 0
-- what the firmware reports back (its dump, F0 7D 58 ...): GS addresses -> parameters
GS_GLOBAL = """ + lua_table(gs_global_map) + """
GS_PART = """ + lua_table(gs_part_map) + """
function gsIn(b)
  local a1, a2, a3 = b[6], b[7], b[8]
  local n = #b - 10
  if a1 ~= 0x40 or n < 1 then return end
  if a2 == 0x00 and a3 == 0x00 and n == 4 then
    local d = (b[9] << 12) | (b[10] << 8) | (b[11] << 4) | b[12]
    param.update('master_tune', math.floor((d - 0x400) / 10 + 100.5))
    return
  end
  local id = GS_GLOBAL[a1 .. ':' .. a2 .. ':' .. a3]
  if id then param.update(id, b[9]) return end
  local block, p = a2 & 0xF0, a2 & 0x0F
  if (block ~= 0x10 and block ~= 0x20) or p ~= part(ui.channel() - 1) then return end
  if block == 0x10 and a3 == 0x40 and n == 12 then
    for i = 1, 12 do SCALE[i] = b[8 + i]; param.update('scale_' .. i, b[8 + i]) end
    return
  end
  id = GS_PART[block .. ':' .. a3]
  if id then param.update(id, b[9]) end
end
"""

on_load = """DRUM_NOTE = param.get('drum_note')
SLOT = param.get('fw_slot')
for i = 1, 12 do SCALE[i] = param.get('scale_' .. i) end
FX = {rev = param.get('fx_rev'), chr = param.get('fx_chr'), om = param.get('fx_om'), eq = param.get('fx_eq'), mic = param.get('fx_mic'), ech = param.get('fx_ech')}
showDrum()"""

on_sysex = """local b = bytes
if b[2] == 0x7D and b[3] == 0x58 then
  if b[4] == 0x04 and #b >= 9 and b[5] == ui.channel() - 1 then
    param.update('bank', b[6] >= 64 and 1 or 0)
    param.update('mono', b[7])
    param.update('porta', b[8])
  end
  return
end
if b[2] == 0x41 and b[4] == 0x42 and b[5] == 0x12 and #b >= 11 then gsIn(b) end"""

on_nrpn = """local msb, lsb, v = bytes[1], bytes[2], bytes[3]
if msb == 0x37 then
  if lsb == 0x5F then
    FX = {ech = (v >> 6) & 1, rev = (v >> 5) & 1, chr = (v >> 4) & 1, om = (v >> 3) & 1, mic = (v >> 2) & 1,
          eq = (v & 3) == 3 and 2 or ((v & 3) == 2 and 1 or 0)}
    for k, x in pairs(FX) do param.update('fx_' .. k, x) end
  else
    local sw = ({[0x13] = 'clip', [0x19] = 'mic_post', [0x2D] = 'spatial_input', [0x18] = 'gm_post', [0x1A] = 'fx_post'})[lsb]
    if sw then param.update(sw, v >= 64 and 1 or 0) end
  end
elseif DRUM_IDS[msb] then
  DRUM[lsb] = DRUM[lsb] or {}
  DRUM[lsb][msb] = v
  if lsb == DRUM_NOTE then param.update(DRUM_IDS[msb], v) end
end"""

on_param = {
    "drum_note": "DRUM_NOTE = value\nshowDrum()",
    "fw_slot": "SLOT = value",
    "fw_read": "if value == 1 then param.update('fw_read', 0) end",
    "fw_store": "if value == 1 then param.update('fw_store', 0) end",
    "fw_recall": "if value == 1 then param.update('fw_recall', 0) end",
    "fw_init": "if value == 1 then param.update('fw_init', 0) end",
}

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
            group("VELOCITY", [ctl("vel_depth", "DEPTH", "green"), ctl("vel_offset", "OFFSET", "green"),
                               ctl("vel_curve", "CURVE", "black")]),
        ], 1.0),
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
    {"name": "MOD", "panels": [
        panel("MOD WHEEL / BEND", [
            group("MOD WHEEL", [ctl(f"mod_{k}", lbl, "blue") for k, lbl in
                                (("pitch", "PITCH"), ("tvf", "CUTOFF"), ("amp", "AMP"), ("rate", "LFO RATE"),
                                 ("lfo_pitch", "VIBRATO"), ("lfo_tvf", "WAH"), ("lfo_amp", "TREMOLO"))]),
            group("BEND", [ctl(f"bend_{k}", lbl, "white") for k, lbl in
                           (("tvf", "CUTOFF"), ("amp", "AMP"), ("lfo_pitch", "VIBRATO"), ("lfo_tvf", "WAH"), ("lfo_amp", "TREMOLO"))]),
            group("AFTERTOUCH", [ctl(f"caf_{k}", lbl, "red") for k, lbl in
                                 (("pitch", "PITCH"), ("tvf", "CUTOFF"), ("amp", "AMP"),
                                  ("lfo_pitch", "VIBRATO"), ("lfo_tvf", "WAH"), ("lfo_amp", "TREMOLO"))]),
        ], 1.0),
        panel("ASSIGNABLE", [
            group(name, [ctl(f"{src}_number", "CC#", "black")] + [ctl(f"{src}_{k}", lbl, "green") for k, lbl in
                         (("pitch", "PITCH"), ("tvf", "CUTOFF"), ("amp", "AMP"),
                          ("lfo_pitch", "VIBRATO"), ("lfo_tvf", "WAH"), ("lfo_amp", "TREMOLO"))])
            for src, name in (("cc1", "CC1"), ("cc2", "CC2"))
        ], 1.0),
    ]},
    {"name": "DRUMS", "panels": [
        panel("DRUMS", [
            group("KIT", [ctl("rhythm", "MODE", "dark", "switch"), ctl("kit", "KIT", "black")]),
            group("INSTRUMENT", [ctl("drum_note", "NOTE", "black"), ctl("drum_pitch", "PITCH", "white"),
                                 ctl("drum_level", "LEVEL", "silver"), ctl("drum_pan", "PAN", "white"),
                                 ctl("drum_reverb", "REVERB", "brown"), ctl("drum_chorus", "CHORUS", "brown")]),
        ], 1.0),
    ]},
    {"name": "SCALE", "panels": [
        panel("SCALE TUNING", [group("SCALE", [ctl(f"scale_{i + 1}", n, "white") for i, n in enumerate(NOTES)])], 1.0),
    ]},
    {"name": "FX", "panels": [
        panel("REVERB", [
            group("REVERB", [ctl("fx_rev", "ON", "dark", "switch"), ctl("reverb_type", "TYPE", "black"),
                             ctl("reverb_level", "LEVEL", "brown"), ctl("reverb_time", "TIME", "brown"),
                             ctl("reverb_feedback", "DLY FB", "brown"), ctl("all_reverb", "ALL SEND", "brown")]),
        ], 1.0),
        panel("CHORUS", [
            group("CHORUS", [ctl("fx_chr", "ON", "dark", "switch"), ctl("chorus_type", "TYPE", "black"),
                             ctl("chorus_level", "LEVEL", "blue"), ctl("all_chorus", "ALL SEND", "blue")]),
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
                             ctl("key_shift", "TRANSPOSE", "white"), ctl("master_tune", "TUNE", "white")]),
        ], 1.2),
        panel("SPATIAL", [
            group("SPATIAL", [ctl("fx_om", "ON", "dark", "switch"), ctl("spatial_volume", "AMOUNT", "green"),
                              ctl("spatial_delay", "DELAY", "green"), ctl("spatial_input", "INPUT", "dark", "switch")]),
            group("ROUTING", [ctl("gm_post", "SYNTH", "dark", "switch"), ctl("fx_post", "REV/CHO", "dark", "switch")]),
        ], 1.0),
    ]},
    {"name": "MIC IN", "panels": [
        panel("MIC IN", [
            group("INPUT", [ctl("fx_mic", "MIC", "dark", "switch"), ctl("mic_volume", "VOLUME", "red"),
                            ctl("mic_pan", "PAN", "white"), ctl("mic_post", "POST", "dark", "switch")]),
            group("ECHO", [ctl("fx_ech", "ECHO", "dark", "switch"), ctl("echo_level", "LEVEL", "brown"),
                           ctl("echo_time", "TIME", "brown"), ctl("echo_feedback", "FDBK", "brown")]),
        ], 1.0),
        panel("ECHO TAPS", [
            group("TAPS", [ctl("echo_1_l", "1 L", "white"), ctl("echo_1_r", "1 R", "white"), ctl("echo_m_l", "MAIN L", "white"),
                           ctl("echo_m_r", "MAIN R", "white"), ctl("echo_2_l", "2 L", "white"), ctl("echo_2_r", "2 R", "white")]),
        ], 0.8),
    ]},
    {"name": "LAYER", "panels": [
        panel("LAYER", [
            group("LAYER", [ctl("layer_mode", "MODE", "black"), ctl("layer_partner", "CHANNEL", "black"),
                            ctl("layer_program", "PROGRAM", "black"), ctl("layer_split", "SPLIT", "white")]),
            group("BLEND", [ctl("layer_detune", "DETUNE", "blue"), ctl("layer_transpose", "TRANSPOSE", "white"),
                            ctl("layer_level", "LEVEL", "silver"), ctl("layer_spread", "SPREAD", "green")]),
        ], 1.2),
        panel("MEMORY", [
            group("MEMORY", [ctl("fw_read", "READ", "dark", "switch"), ctl("fw_slot", "SLOT", "black"),
                             ctl("fw_store", "STORE", "dark", "switch"), ctl("fw_recall", "RECALL", "dark", "switch"),
                             ctl("fw_init", "INIT", "dark", "switch")]),
        ], 0.8),
    ]},
]

# the whole synth on one page, for the big display (like the Evolver's PANEL): the small-screen
# pages' groups, four panels of them side by side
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
    panel("PART / TONE", groups_of("SOUND", "PLAY", "TUNE", "SENDS", "VELOCITY", "FILTER", "ENVELOPE", "VIBRATO"), 1.15),
    panel("EFFECTS", groups_of("REVERB", "CHORUS", "MOTION", "SPATIAL", "ROUTING"), 1.0),
    panel("EQ / MASTER", groups_of("LEVEL", "FREQUENCY", "OUTPUT", "INPUT", "ECHO"), 1.0),
    panel("LAYER / DRUMS", groups_of("LAYER", "BLEND", "KIT", "INSTRUMENT", "MEMORY"), 1.0),
]})

doc = {
    "format": "ctrlr6", "version": 1,
    "device": {"id": "xiao-synth", "name": "XIAO Synth", "manufacturer": "Seeed Studio",
               "model": "XIAO MIDI Synthesizer (SAM2695)", "channel": 1, "programs": 128,
               "port": "XIAO"},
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
        {"name": "SUPERSAW", "program": 81, "values": {"layer_mode": 1, "layer_detune": 24, "layer_spread": 40, "cutoff": 76,
                                                       "chorus_send": 50, "reverb_send": 40}, "whole": False},
        {"name": "PIANO + STRINGS", "program": 0, "values": {"layer_mode": 2, "layer_program": 48, "layer_level": 80,
                                                             "layer_spread": 20, "vel_curve": 1}, "whole": False},
        {"name": "BASS | PIANO", "program": 0, "values": {"layer_mode": 3, "layer_program": 33, "layer_split": 55,
                                                          "layer_transpose": 52}, "whole": False},
        {"name": "AFTERTOUCH SWELL", "values": {"caf_amp": 96, "caf_lfo_pitch": 30, "mod_lfo_pitch": 40}, "whole": False},
        {"name": "ARABIC MAQAM", "values": {"scale_5": 50, "scale_12": 50}, "whole": False},
    ],
    "hooks": {"lib": lib, "onLoad": on_load, "onSysex": on_sysex, "onNrpn": on_nrpn, "onParam": on_param},
}
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "xiao-synth.json")
with open(out, "w", newline="\n") as f:
    json.dump(doc, f, indent=2)
    f.write("\n")
print(len(params), "parameters ->", out)
