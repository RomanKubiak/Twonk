#!/usr/bin/env python3
"""minibrute.json: the Arturia MiniBrute and MiniBrute SE - everything they take over MIDI.

    python3 gen_minibrute.py      (writes minibrute.json next to this file)

Where the messages come from:
- the settings' controllers (CC 102-117, 122): Arturia's MiniBrute Connection and MiniBrute SE
  Connection manuals, "Changing parameters via MIDI CCs". Heard at once, gone at power-off.
- the settings' SysEx (written to its memory, and read back) and the SE's patterns: not published.
  F0 00 20 6B 04 01 <count> <01 write, 00 read> <number> [value] F7, as seen between Arturia's editor and
  the synth: HelgeSverre/minibrute-editor (MiniBrute), matraszek.dev/files/microbrust_sysex.pdf and
  dagargo/microdude (MicroBrute, the same scheme with 05 for 04). Used here only for the five settings
  these agree on; for the envelope's legato, the aftertouch curve and the audio threshold they do not.
- the change between MiniBrute and SE: hackabrute.yusynth.net, published there with Arturia's leave.

The front panel sends and takes nothing: it is a sheet, stored with the presets, for a synth without memory.
"""
import json
import os

NOTHING = "return {{}}"
params, elements = [], []


# ---------------------------------------------------------------- parameters

def add(pid, name, ptype, group, lo=0, hi=127, default=0, **more):
    params.append({"id": pid, "name": name, "type": ptype, "min": lo, "max": hi, "default": default, "group": group,
                   **{k: v for k, v in more.items() if v is not None}})


def setting(pid, name, cc, options, values, group="SETTINGS", default=0):
    """A setting by its controller: the middle of the range the manual gives for each choice."""
    add(pid, name, "sysex", group, 0, len(options) - 1, default, options=options,
        script="return {0xB0 | channel, %d, ({%s})[value + 1]}" % (cc, ", ".join(map(str, values))))


def sheet(pid, name, group, default=0, options=None, lo=0, hi=100, display="return string.format('%.1f', value / 10)", center=None):
    if options:
        add(pid, name, "sysex", group, 0, len(options) - 1, default, options=options, script=NOTHING)
    else:
        add(pid, name, "sysex", group, lo, hi, default, display=display, center=center, script=NOTHING)


THIRDS, HALVES = [20, 62, 106], [0, 127]
setting("note_priority", "Note Priority", 111, ["LAST", "LOW", "HIGH"], THIRDS)
setting("legato", "Envelope Legato", 109, ["OFF", "ON"], HALVES)
setting("lfo_retrig", "LFO Key Retrigger", 110, ["OFF", "ON"], HALVES)
setting("velocity_curve", "Velocity Curve", 112, ["LINEAR", "LOG", "ANTI-LOG"], THIRDS)
setting("aftertouch_curve", "Aftertouch Curve", 116, ["EXPONENTIAL", "LOG", "LINEAR"], THIRDS, default=2)
setting("audio_threshold", "Audio In Threshold", 115, ["LOW", "MEDIUM", "HIGH"], THIRDS, default=1)
setting("sync", "Sync Source", 108, ["AUTO", "INTERNAL", "EXTERNAL"], THIRDS)
setting("arp_hold", "Arpeggiator Hold Order", 117, ["BY PITCH", "AS PLAYED"], HALVES)
setting("local", "Local Keyboard", 122, ["OFF", "ON"], HALVES, default=1)
add("send_channel", "Send Channel", "cc", "SETTINGS", 1, 16, 1, number=103)
setting("seq_retrig", "Seq Retrigger", 104, ["RESET", "LEGATO", "NONE"], THIRDS, "SE SEQUENCER")
setting("seq_play", "Seq Play", 105, ["HOLD", "NOTE ON"], HALVES, "SE SEQUENCER")
setting("seq_next", "Next Sequence", 106, ["AT THE END", "AT ONCE, RESET", "AT ONCE, GO ON"], THIRDS, "SE SEQUENCER")
setting("seq_step", "Step Size", 107, ["1/4", "1/8", "1/16", "1/32"], [15, 45, 75, 110], "SE SEQUENCER", 2)
setting("seq_gate", "Gate Length", 113, ["SHORT", "MEDIUM", "LONG"], THIRDS, "SE SEQUENCER", 1)
setting("seq_advance", "Step On", 114, ["CLOCK", "GATE / TAP"], HALVES, "SE SEQUENCER")
add("bend", "Pitch Bend", "pitchbend", "PLAY", 0, 16383, 8192, center=8192)
add("mod_wheel", "Mod Wheel", "cc", "PLAY", number=1)
add("aftertouch", "Aftertouch", "pressure", "PLAY")

# the front panel
PM = "return string.format('%+.1f', (value - 50) / 5)"      # -10 to +10, 0 in the middle
F = "FRONT PANEL"
for pid, name, options, default in (
        ("sub_wave", "Sub Wave", ["SQUARE", "SINE"], 0), ("sub_octave", "Sub Octave", ["-1", "-2"], 0),
        ("filter_mode", "Filter Mode", ["LP", "BP", "HP", "NOTCH"], 0), ("env_speed", "Env Speed", ["FAST", "SLOW"], 0),
        ("lfo_wave", "LFO Wave", ["SINE", "TRIANGLE", "SAW", "SQUARE", "S & H", "GLIDING"], 0),
        ("lfo_clock", "LFO Clock", ["FREE", "ARPEG/SEQ"], 0), ("vib_wave", "Vibrato Wave", ["TRILL UP", "SINE", "TRILL DOWN"], 1),
        ("wheel_to", "Mod Wheel To", ["CUTOFF", "VIBRATO", "LFO AMT"], 1), ("touch_to", "Aftertouch To", ["CUTOFF", "OFF", "VIBRATO"], 1),
        ("arp", "Arpeggiator", ["HOLD", "ON", "OFF"], 2), ("arp_octaves", "Arp Octaves", ["1", "2", "3", "4"], 0),
        ("arp_mode", "Arp Mode", ["UP", "DOWN", "UP/DOWN", "RANDOM"], 0),
        ("arp_step", "Arp Step", ["1/4", "1/8", "1/16", "1/4T", "1/8T", "1/16T"], 0),
        ("arp_swing", "Arp Swing", ["1 (50%)", "2", "3", "4", "5", "6 (75%)"], 0),
        ("seq", "Sequencer", ["PLAY", "OFF", "RECORD"], 1), ("seq_pattern", "Seq Pattern", list("123456"), 0),
        ("seq_mode", "Seq Mode", ["FORWARD", "REVERSE", "ALTERNATE", "OCTAVE UP", "OCTAVE DOWN", "RANDOM"], 0),
        ("seq_swing", "Seq Swing", ["1 (50%)", "2", "3", "4 (75%)"], 0),
        ("seq_length", "Seq Gate Length", ["SHORT", "MEDIUM", "LONG", "HOLD"], 1),
        ("octave", "Octave", ["-2", "-1", "0", "+1", "+2"], 2), ("gate_source", "Gate Source", ["KBD", "AUDIO IN", "HOLD"], 0)):
    sheet(pid, name, F, default, options)
for pid, name, default in (
        ("ultrasaw_rate", "Ultrasaw Rate", 0), ("ultrasaw_amt", "Ultrasaw Amount", 0), ("metalizer", "Metalizer", 0),
        ("sub_level", "Sub Level", 0), ("saw_level", "Saw Level", 0), ("square_level", "Square Level", 100), ("tri_level", "Triangle Level", 0),
        ("noise_level", "Noise Level", 0), ("audio_level", "Audio In Level", 0), ("cutoff", "Cutoff", 100), ("resonance", "Resonance", 0),
        ("f_attack", "Filter Attack", 0), ("f_decay", "Filter Decay", 0), ("f_sustain", "Filter Sustain", 0), ("f_release", "Filter Release", 0),
        ("a_attack", "Amp Attack", 0), ("a_decay", "Amp Decay", 0), ("a_sustain", "Amp Sustain", 100), ("a_release", "Amp Release", 0),
        ("lfo_rate", "LFO Rate", 0), ("vib_rate", "Vibrato Rate", 0), ("bend_range", "Bend Range", 0), ("glide", "Glide", 0),
        ("brute", "Brute Factor", 0), ("volume", "Master Volume", 50)):
    sheet(pid, name, F, default)
for pid, name in (("pw_env", "PW Env Amount"), ("metal_env", "Metalizer Env Amount"), ("f_env", "Filter Env Amount"), ("lfo_pwm", "LFO to PWM & Metal"),
                  ("lfo_pitch", "LFO to Pitch"), ("lfo_filter", "LFO to Filter"), ("lfo_amp", "LFO to Amp"), ("fine_tune", "Fine Tune")):
    sheet(pid, name, F, 50, display=PM, center=50)
sheet("pulse_width", "Pulse Width", F, 50, lo=50, hi=90, display="return value .. ' %'")
sheet("kbd_track", "Kbd Tracking", F, 0, hi=200, display="return value .. ' %'")
sheet("tempo", "Tempo", F, 120, lo=30, hi=260, display="return value .. ' BPM'")

# the SE's pattern shown: written to the synth by its key alone
sheet("pattern_length", "Pattern Length", "SE PATTERN", 16, lo=1, hi=64, display="return value .. (value == 1 and ' STEP' or ' STEPS')")
for i in range(1, 65):
    sheet(f"step_{i}", f"Step {i}", "SE PATTERN", 48, hi=126, display="return noteName(value)")   # 0: a rest


# ---------------------------------------------------------------- the Lua

LIB = r"""local names = {'C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'}
function noteName(n) return n == 0 and 'REST' or names[n % 12 + 1] .. tostring(n // 12 - 1) end
-- the settings written to its memory: the numbers and values every source gives alike
STORED = {{0x05, 'rx'}, {0x07, 'send_channel'}, {0x0B, 'note_priority'}, {0x0F, 'lfo_retrig'}, {0x11, 'velocity_curve'}}
LAST = {rx = 16, send_channel = 15, note_priority = 2, lfo_retrig = 1, velocity_curve = 2}
S = {}   -- each instance's talk with its synth: count, known (it said it is a MiniBrute), job
function st()
  local k = ui.instance()
  if not S[k] then S[k] = {count = 0} end
  return S[k]
end
function count()
  local s = st()
  s.count = (s.count + 1) & 0x7F
  return s.count
end
function arturia(...) midi.send{0xF0, 0x00, 0x20, 0x6B, 0x04, 0x01, count(), ...} end
function say(t) ui.display(2, t) end

function settingOf(id)
  if id == 'rx' then return ui.get('rx') - 1 end
  return param.get(id) - (id == 'send_channel' and 1 or 0)
end
function takeSetting(id, v)
  if v > LAST[id] then return end
  if id == 'rx' then
    ui.set('rx', v + 1)
    if v < 16 then ui.channel(v + 1) end
  else
    param.update(id, v + (id == 'send_channel' and 1 or 0))
  end
end

-- the pattern on the wire: a rest is 7F, 0 the end
function wireStep(i)
  if i > param.get('pattern_length') then return 0 end
  local v = param.get('step_' .. i)
  return v == 0 and 0x7F or v
end
function writePattern(p)
  local n = param.get('pattern_length')
  for from = 0, n > 32 and 32 or 0, 32 do
    local m = {0xF0, 0x00, 0x20, 0x6B, 0x04, 0x01, count(), 0x23, 0x3A, p, from, math.min(32, n - from)}
    for i = 1, 32 do m[#m + 1] = wireStep(from + i) end
    m[#m + 1] = 0xF7
    midi.send(m)
  end
end
function dimSteps()
  local n = param.get('pattern_length')
  for i = 1, 64 do ui.dim('step' .. i, i > n) end
end

-- one question at a time: the next goes out when the answer is in
function ask()
  local j = st().job
  if j.kind == 'read' or j.kind == 'store' then
    local e = STORED[j.at]
    if j.kind == 'store' then arturia(0x01, e[1], settingOf(e[2]), 0xF7) end
    arturia(0x00, e[1] + 1, 0xF7)
  else
    arturia(0x03, 0x3B, j.pattern, (j.at - 1) * 32, 0x20, 0xF7)
  end
end
function begin(kind)
  local s = st()
  s.job = {kind = kind, at = 1, bad = 0, pattern = ui.get('pattern') - 1, got = {}}
  ui.set('arm', 0)
  if kind == 'pstore' then writePattern(s.job.pattern) end
  say(({read = 'Reading its settings ...', store = 'Storing the settings ...', pread = 'Reading pattern ', pstore = 'Storing pattern '})[kind]
      .. ((kind == 'pread' or kind == 'pstore') and (ui.get('pattern') .. ' ...') or ''))
  ask()
end
-- its own messages go to nothing but a MiniBrute: first it is asked who it is
function talk(kind)
  local s = st()
  s.job, s.waiting = nil, kind
  s.known = false
  say('No answer yet: MIDI IN and MIDI OUT both set to it?')
  midi.send{0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7}
end
-- a key that writes: the first tap arms it, the second does it
function twice(n, what, kind)
  if ui.get('arm') ~= n then
    ui.set('arm', n)
    say('Tap again to ' .. what)
  else
    ui.set('arm', 0)
    talk(kind)
  end
end
function disarm() ui.set('arm', 0) end

function answered(b)
  local s = st()
  if b[2] == 0x7E and b[4] == 0x06 and b[5] == 0x02 and #b >= 17 then
    if b[6] ~= 0x00 or b[7] ~= 0x20 or b[8] ~= 0x6B then return end
    s.known = b[9] == 0x04 and b[10] == 0x00 and b[11] == 0x01
    local version = b[13] .. '.' .. b[14] .. '.' .. b[15] .. '.' .. b[16]
    ui.label('firmware', s.known and ('MINIBRUTE, FIRMWARE ' .. version) or 'NOT A MINIBRUTE')
    local w = s.waiting
    s.waiting = nil
    if not s.known then say('That is another Arturia: nothing sent') return end
    if w == 'se' then midi.send{0xF0, 0x00, 0x20, 0x6B, 0x04, 0x01, 0x75, 0x01, 0x3E, 0x01, 0xF7}
    elseif w == 'original' then midi.send{0xF0, 0x00, 0x20, 0x6B, 0x04, 0x01, 0x46, 0x01, 0x3E, 0x00, 0xF7}
    elseif w then begin(w) return end
    if w == 'se' or w == 'original' then
      ui.set('model', w == 'se' and 1 or 0)
      say('Sent. Switch the MiniBrute off and on')
    end
    return
  end
  if b[2] ~= 0x00 or b[3] ~= 0x20 or b[4] ~= 0x6B or b[5] ~= 0x04 or not s.job then return end
  local j = s.job
  if (j.kind == 'read' or j.kind == 'store') and b[8] == 0x01 and #b >= 11 then
    local e = STORED[j.at]
    if b[9] ~= e[1] then return end
    if j.kind == 'read' then takeSetting(e[2], b[10])
    elseif b[10] ~= settingOf(e[2]) then j.bad = j.bad + 1 end
    j.at = j.at + 1
    if j.at <= #STORED then ask() return end
    s.job = nil
    if j.kind == 'read' then say('Read: channels, priority, LFO retrigger, velocity')
    elseif j.bad == 0 then say('Stored, and read back the same')
    else say(j.bad .. ' of ' .. #STORED .. ' read back different') end
  elseif (j.kind == 'pread' or j.kind == 'pstore') and b[8] == 0x23 and b[9] == 0x3A and #b >= 45 then
    if b[10] ~= j.pattern or b[11] ~= (j.at - 1) * 32 then return end
    for i = 1, 32 do j.got[(j.at - 1) * 32 + i] = b[12 + i] end
    j.at = j.at + 1
    if j.at <= 2 then ask() return end
    s.job = nil
    local n = 0
    while n < 64 and j.got[n + 1] ~= 0 do n = n + 1 end
    if j.kind == 'pread' then
      if n == 0 then say('Pattern ' .. (j.pattern + 1) .. ' is empty') return end
      param.update('pattern_length', n)
      for i = 1, n do param.update('step_' .. i, j.got[i] == 0x7F and 0 or j.got[i]) end
      dimSteps()
      say('Pattern ' .. (j.pattern + 1) .. ': ' .. n .. ' steps')
    else
      local same = n == param.get('pattern_length')
      for i = 1, n do same = same and j.got[i] == wireStep(i) end
      say(same and 'Stored, and read back the same' or 'It read back different')
    end
  end
end

function layout()
  local se = ui.get('model') == 1
  for _, id in ipairs(SEQ_ONLY) do ui.dim(id, not se) end
  ui.dim('c_arp_hold', se)
  ui.label('logo2', se and 'SE' or '')
end
SEQ_ONLY = {'c_seq_retrig', 'c_seq_play', 'c_seq_next', 'c_seq_step', 'c_seq_gate', 'c_seq_advance'}
"""

HOOKS = {
    "lib": LIB,
    "onLoad": "local s = st()\ns.job, s.waiting, s.known = nil, nil, false\nui.set('arm', 0)\nlayout()\ndimSteps()",
    "onSysex": "answered(bytes)",
    "onVar": {"model": "layout()", "view": "disarm()", "pattern": "disarm()"},
    "onParam": {"pattern_length": "dimSteps()"},
}


# ---------------------------------------------------------------- the page

def el(kind, view=None, model=None, **k):
    """An element of the page; of one view, or of the front panel of one model."""
    if model is not None:   # one var to look at: the views are 0-2, the front panel's model part is shown by its own
        k["when"] = {"var": "model", "in": [model]}
    elif view is not None:
        k["when"] = {"var": "view", "in": [view]}
    elements.append({"type": kind, **k})


def section(x, y, w, h, title, view=None):
    el("section", view, rect=[x, y, w, h], title=title)


def choice(x, y, w, pid, label, view=None, **k):
    el("choice", view, rect=[x, y, w, 38], param=pid, label=label, **k)


def knob(x, y, pid, label, view=None, style="black"):
    el("knob", view, pos=[x, y], param=pid, label=label, style=style)


def key(x, y, label, view=None, **k):
    el("key", view, pos=[x, y], label=label, **k)


def text(x, y, w, t, view=None, size=11, colour="dim", align="left", **k):
    el("text", view, rect=[x, y, w, size + 6], text=t, size=size, colour=colour, align=align, **k)


# the strip on top
text(20, 12, 210, "MINIBRUTE", size=32, colour="print")
text(222, 12, 40, "", size=32, colour="accent", id="logo2")
for i, name in enumerate(("Settings", "Front Panel", "SE Patterns")):
    key(300 + 140 * i, 34, name, var="view", value=i)
key(760, 22, "MiniBrute", var="model", value=0)
key(760, 48, "MiniBrute SE", var="model", value=1)
el("display", rect=[960, 12, 918, 48])

# view 0: the settings
section(14, 74, 1120, 200, "SETTINGS   -   AT ONCE, AND FORGOTTEN WHEN IT IS SWITCHED OFF", 0)
CW, CX, CY = 204, 220, 74
for i, (pid, label) in enumerate((("note_priority", "NOTE PRIORITY"), ("legato", "ENVELOPE LEGATO"), ("lfo_retrig", "LFO KEY RETRIGGER"),
                                  ("sync", "SYNC"), ("arp_hold", "ARPEGGIATOR HOLD"),
                                  ("velocity_curve", "VELOCITY CURVE"), ("aftertouch_curve", "AFTERTOUCH CURVE"), ("audio_threshold", "AUDIO IN THRESHOLD"),
                                  ("local", "LOCAL KEYBOARD"), ("send_channel", "SENDS ON CHANNEL"))):
    choice(30 + CX * (i % 5), 122 + CY * (i // 5), CW, pid, label, 0, id="c_" + pid)
section(14, 284, 1120, 104, "LISTENS ON CHANNEL   -   THIS PANEL GOES ALONG", 0)
for n in range(1, 18):
    c = n - 1
    key(44 + 122 * (c % 9), 324 + 38 * (c // 9), str(n) if n < 17 else "All", 0, var="rx", value=n,
        tap=f"midi.send{{0xB0 | (ui.channel() - 1), 102, {n}}}\nui.set('rx', {n})" + (f"\nui.channel({n})" if n < 17 else ""))
section(14, 398, 1120, 166, "SEQUENCER   -   MINIBRUTE SE", 0)
for i, (pid, label) in enumerate((("seq_step", "STEP SIZE"), ("seq_gate", "GATE LENGTH"), ("seq_play", "PLAY"),
                                  ("seq_retrig", "RETRIGGER"), ("seq_next", "NEXT SEQUENCE"), ("seq_advance", "STEP ON"))):
    choice(30 + CX * (i % 5), 446 + CY * (i // 5), CW, pid, label, 0, id="c_" + pid)
section(1144, 74, 742, 200, "PLAY", 0)
for i, (pid, label, style) in enumerate((("bend", "BEND", "white"), ("mod_wheel", "MOD WHEEL", "blue"), ("aftertouch", "AFTERTOUCH", "blue"))):
    knob(1190 + 130 * i, 118, pid, label, 0, style)
text(1590, 130, 290, "FROM ITS OWN KEYS TOO,", 0)
text(1590, 148, 290, "WHEN MIDI IN IS SET", 0)
section(1144, 284, 742, 104, "ITS MEMORY", 0)
key(1176, 324, "Read", 0, tap="disarm()\ntalk('read')")
key(1300, 324, "Store", 0, lit="return ui.get('arm') == 1", tap="twice(1, 'store five settings in the synth', 'store')")
text(1440, 312, 440, "FIVE SETTINGS: BOTH CHANNELS, NOTE PRIORITY,", 0)
text(1440, 330, 440, "LFO RETRIGGER, VELOCITY CURVE", 0)
text(1160, 356, 700, "TAP READ: WHO IS THERE?", 0, size=13, colour="accent", id="firmware")
section(1144, 398, 742, 166, "MINIBRUTE OR SE   -   THE SAME SYNTH INSIDE", 0)
key(1176, 444, "Turn it into an SE: sequencer", 0, lit="return ui.get('arm') == 2", tap="twice(2, 'make it an SE', 'se')", size=18)
key(1176, 484, "Back to the original: arpeggiator", 0, lit="return ui.get('arm') == 3", tap="twice(3, 'make it the original', 'original')", size=18)
text(1160, 522, 700, "KEPT IN THE SYNTH. NEEDS FIRMWARE 1.0.3.23 OR LATER; THE PRINT ON ITS PANEL STAYS", 0)

# view 1: the front panel, a sheet
V = 1
section(14, 74, 392, 242, "OSCILLATOR", V)
for i, (pid, label) in enumerate((("ultrasaw_rate", "US RATE"), ("ultrasaw_amt", "US AMOUNT"), ("pulse_width", "PULSE WIDTH"), ("pw_env", "PW ENV"),
                                  ("metalizer", "METALIZER"), ("metal_env", "METAL ENV"), ("fine_tune", "FINE TUNE"), ("glide", "GLIDE"))):
    knob(26 + 92 * (i % 4), 100 + 106 * (i // 4), pid, label, V)
section(416, 74, 420, 242, "MIX", V)
for i, (pid, label) in enumerate((("sub_level", "SUB"), ("saw_level", "SAW"), ("square_level", "SQUARE"), ("tri_level", "TRI"),
                                  ("noise_level", "NOISE"), ("audio_level", "AUDIO"))):
    el("slider", V, rect=[422 + 42 * i, 98, 42, 212], param=pid, cap="grey", label=label)
choice(684, 130, 142, "sub_wave", "SUB WAVE", V)
choice(684, 200, 142, "sub_octave", "SUB OCTAVE", V)
section(846, 74, 560, 242, "FILTER", V)
for i, (pid, label) in enumerate((("cutoff", "CUTOFF"), ("resonance", "RESONANCE"), ("f_env", "ENV AMT"), ("kbd_track", "KBD TRACK"))):
    knob(856 + 86 * (i % 2), 100 + 106 * (i // 2), pid, label, V)
choice(1036, 130, 128, "filter_mode", "MODE", V)
choice(1036, 200, 128, "env_speed", "ENV SPEED (BOTH)", V)
section(1416, 74, 240, 242, "AMPLIFIER", V)
for i, c in enumerate("adsr"):
    pid = {"a": "attack", "d": "decay", "s": "sustain", "r": "release"}[c]
    el("slider", V, rect=[1182 + 54 * i, 98, 52, 212], param="f_" + pid, cap="blue", label=c.upper())
    el("slider", V, rect=[1428 + 54 * i, 98, 52, 212], param="a_" + pid, cap="blue", label=c.upper())
section(1666, 74, 220, 242, "OUTPUT", V)
knob(1684, 100, "brute", "BRUTE", V, "red")
knob(1784, 100, "volume", "VOLUME", V)
choice(1684, 236, 184, "gate_source", "GATE SOURCE (REAR)", V)
section(14, 326, 560, 238, "LFO", V)
for i, (pid, label) in enumerate((("lfo_rate", "RATE"), ("lfo_pwm", "PWM & METAL"), ("lfo_pitch", "PITCH"), ("lfo_filter", "FILTER"), ("lfo_amp", "AMP"))):
    knob(30 + 106 * i, 352, pid, label, V)
choice(30, 496, 250, "lfo_wave", "WAVE", V)
choice(300, 496, 250, "lfo_clock", "CLOCK", V)
section(584, 326, 200, 238, "VIBRATO", V)
knob(646, 352, "vib_rate", "RATE", V)
choice(600, 496, 168, "vib_wave", "WAVE", V)
section(794, 326, 330, 238, "CONTROLS", V)
knob(812, 352, "bend_range", "BEND RANGE", V)
choice(930, 384, 176, "octave", "OCTAVE", V)
choice(812, 496, 140, "wheel_to", "MOD WHEEL", V)
choice(966, 496, 140, "touch_to", "AFTERTOUCH", V)
section(1134, 326, 752, 238, "ARPEGGIATOR / SEQUENCER", V)
knob(1150, 352, "tempo", "TEMPO", V)
# which of the two the knobs are depends on the model: bound by a hook, as an element looks at one var
ARP = [("arp", "ARPEGGIATOR"), ("arp_octaves", "OCTAVES"), ("arp_mode", "MODE"), ("arp_step", "STEP"), ("arp_swing", "SWING")]
SEQ = [("seq", "SEQUENCER"), ("seq_pattern", "PATTERN"), ("seq_mode", "MODE"), ("seq_length", "GATE LENGTH"), ("seq_swing", "SWING")]
for i, (pid, label) in enumerate(ARP):
    x, y = ((1270 + 206 * i, 384) if i < 3 else (1270 + 206 * (i - 3), 496))
    choice(x, y, 190, pid, label, V, id=f"arpseq{i + 1}")
text(1300, 336, 570, "THESE SEND NOTHING: A NOTE OF WHERE THE KNOBS ARE. SAVE KEEPS IT", V, align="left")
HOOKS["lib"] += "function bindArp()\n  local se = ui.get('model') == 1\n" + "".join(
    f"  ui.bind('arpseq{i + 1}', se and '{SEQ[i][0]}' or '{ARP[i][0]}')\n  ui.label('arpseq{i + 1}', se and '{SEQ[i][1]}' or '{ARP[i][1]}')\n"
    for i in range(5)) + "end\n"
HOOKS["onVar"]["model"] = "layout()\nbindArp()"
HOOKS["onLoad"] += "\nbindArp()"

# view 2: the SE's patterns
V = 2
section(14, 74, 1872, 60, "", V)
text(30, 95, 100, "PATTERN", V, size=13, colour="print")
for n in range(1, 7):
    key(140 + 80 * (n - 1), 104, str(n), V, var="pattern", value=n)
key(650, 104, "Read it", V, tap="disarm()\ntalk('pread')")
key(780, 104, "Store it", V, lit="return ui.get('arm') == 4", tap="twice(4, 'write over pattern ' .. ui.get('pattern'), 'pstore')")
choice(990, 90, 160, "pattern_length", "", V)
text(920, 95, 70, "LENGTH", V, size=13, colour="print")
key(1190, 104, "All rests", V, tap="disarm()\nfor i = 1, 64 do param.set('step_' .. i, 0) end")
key(1330, 104, "Octave -", V, tap="disarm()\nfor i = 1, 64 do local v = param.get('step_' .. i) if v > 12 then param.set('step_' .. i, v - 12) end end")
key(1470, 104, "Octave +", V, tap="disarm()\nfor i = 1, 64 do local v = param.get('step_' .. i) if v > 0 and v <= 114 then param.set('step_' .. i, v + 12) end end")
text(1600, 95, 280, "FULLY LEFT: A REST", V, size=11)
for r in range(4):
    y = 140 + 107 * r
    section(14, y, 1872, 102, "", V)
    for c in range(16):
        n = r * 16 + c + 1
        el("knob", V, rect=[18 + 116.5 * c, y + 9, 116, 84], param=f"step_{n}", label=str(n), id=f"step{n}", style="blue" if c % 4 == 0 else "black")

el("keyboard", rect=[14, 574, 1872, 278], wheels=True)

device = {
    "format": "ctrlr6", "version": 1,
    "device": {"id": "minibrute", "name": "MiniBrute", "manufacturer": "Arturia", "model": "MiniBrute, MiniBrute SE", "channel": 1, "programs": 0,
               "port": "minibrute"},
    "midi": {"parameters": params},
    "vars": {"view": 0, "model": 0, "rx": 1, "arm": 0, "pattern": 1},
    "ui": {
        "targets": [{"name": "desktop", "width": 1920, "height": 1080, "capabilities": ["mouse", "keyboard", "hover"]},
                    {"name": "touch", "width": 1280, "height": 800, "capabilities": ["touch", "multitouch"]}],
        "resources": {"icon": "icon.svg"},
        "pages": [{"name": "PANEL", "layout": "absolute", "design": [1900, 860], "cell": [84, 104], "background": "#131417",
                   "theme": {"box": "#1d1f24", "edge": "#565c68", "print": "#f0f2f5", "dim": "#9aa2b0", "accent": "#5fb4ff",
                             "lcd": "#0d2b44", "lcdInk": "#c4e8ff"},
                   "elements": elements}],
    },
    "looks": [
        {"name": "BRUTE", "ink": "#f0f2f5", "panelBackground": "#131417", "accent": "#5fb4ff"},
        {"name": "NEON", "background": "#07060f", "ink": "#e8f6ff", "panelBackground": "#07060f", "accent": "#ff2bd6",
         "theme": {"box": "#0e0b1e", "edge": "#7a2bff", "print": "#e8f6ff", "dim": "#8f86c8", "accent": "#ff2bd6", "lcd": "#0a0718", "lcdInk": "#25f4ee"}},
    ],
    "hooks": HOOKS,
    # the manual's first sound (3.1): the front panel alone, the settings stay as they are
    "presets": [{"name": "BASIC PATCH", "whole": False, "values": {p["id"]: p["default"] for p in params if p["group"] == F}}],
}
here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "minibrute.json"), "w", encoding="utf8", newline="\n") as f:
    json.dump(device, f, indent=1)
    f.write("\n")
print(len(params), "parameters,", len(elements), "elements")
