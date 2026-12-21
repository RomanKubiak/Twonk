#!/usr/bin/env python3
"""Write the ctrlr6 panels of four Doepfer devices: the MAQ16/3 sequencer, the Dark Energy II,
the A-190-5 MIDI-to-CV interface and the MCV4 MIDI-to-CV converter.

They are utility panels: what each device lets MIDI set up, from its manual (food/maq_man.pdf,
food/Dark_Energy_II_Manual.pdf, food/A190_5_man.pdf, food/MCV4_man.pdf), and each with the
keyboard and its arpeggiator, since the brain plays them. What a device takes only from its own
buttons is kept on the panel as a sheet (a parameter that sends nothing), so the panel's presets
store it too.

    python3 gen_doepfer.py      # writes maq16-3/, dark-energy-2/, a190-5/, mcv4/ beside it
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
NOTHING = "return {{}}"   # a parameter of the panel's own: it sends nothing

NOTE_LIB = """local names = {'C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'}
function noteName(n) return names[n % 12 + 1] .. tostring(n // 12 - 1) end
-- a program change by the manual's number, counted from 1
function pc(channel, n) return {0xC0 | channel, (n - 1) & 0x7F} end
"""

TARGETS = [
    {"name": "desktop", "width": 1920, "height": 1080, "capabilities": ["mouse", "keyboard", "hover"]},
    {"name": "touch", "width": 1280, "height": 800, "capabilities": ["touch", "multitouch"]},
]


def param(pid, name, script, lo=0, hi=127, default=0, options=None, display=None, ptype="sysex", number=None, center=None):
    p = {"id": pid, "name": name, "type": ptype, "min": lo, "max": hi, "default": default}
    if ptype == "sysex":
        p["script"] = script
    if number is not None:
        p["number"] = number
    if options:
        p["options"] = options
    if display:
        p["display"] = display
    if center is not None:
        p["center"] = center
    return p


def local(pid, name, lo=0, hi=127, default=0, options=None, display=None):
    """A setting the device takes from its own buttons: kept here, sent nowhere."""
    return param(pid, name, NOTHING, lo, hi, default, options, display)


def control(pid, label, style="silver", widget=None):
    c = {"param": pid, "label": label, "style": style}
    if widget:
        c["widget"] = widget
    return c


def switch(pid, label):
    return control(pid, label, widget="switch")


def device_file(dev_id, name, model, params, panels, lib, hooks=None, presets=None, vars_=None):
    d = {
        "format": "ctrlr6",
        "version": 1,
        "device": {"id": dev_id, "name": name, "manufacturer": "Doepfer", "model": model, "channel": 1, "programs": 0},
        "midi": {"parameters": params},
        "ui": {"targets": TARGETS, "resources": {"icon": "icon.svg"}, "keyboard": True,
               "pages": [{"name": "PANEL", "panels": panels}]},
        "hooks": dict({"lib": lib}, **(hooks or {})),
    }
    if presets:
        d["presets"] = presets
    if vars_:
        d["vars"] = vars_
    return d


def write(folder, data, icon):
    path = os.path.join(HERE, folder)
    os.makedirs(path, exist_ok=True)
    with open(os.path.join(path, folder + ".json"), "w", encoding="utf8", newline="\n") as f:
        json.dump(data, f, indent=1)
        f.write("\n")
    with open(os.path.join(path, "icon.svg"), "w", encoding="utf8", newline="\n") as f:
        f.write(icon)


def icon(body, background):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64">\n'
            f'<rect x="4" y="10" width="56" height="44" rx="3" fill="{background}"/>{body}\n</svg>\n')


def presets_of(params, *named):
    """Presets from (name, {id: value}) over every parameter's default."""
    out = []
    for name, values in named:
        v = {p["id"]: p["default"] for p in params}
        v.update(values)
        out.append({"name": name, "whole": True, "values": v})
    return out


# --- the learn-mode devices: MCV4 and Dark Energy II --------------------------------------------
# Both learn a setting from one message while LEARN is held (a second or so), store it and leave
# learn mode: one setting a press. Sent without LEARN, the program changes set it until power-off
# (the MCV4's manual says so; the Dark Energy II's does not say).

def learn_params(table, arp=False):
    """The settings both learn: by program change, the reference note and the CV4 controller."""
    ps = []
    for pid, name, numbers, options in table:
        script = "return pc(channel, ({%s})[value + 1])" % ", ".join(str(n) for n in numbers)
        ps.append(param(pid, name, script, 0, len(numbers) - 1, 0, options))
    # a note sets the channel (the one it comes on) and the note that gives 0 V
    ps.append(param("ref_note", "Reference Note", "return {{0x90 | channel, value, 100}, {0x80 | channel, value, 0}}",
                    0, 67, 36, display="return noteName(value)"))
    # a controller sets CV4's (any but 0 and 32); its value does not matter
    ps.append(param("cv4_cc", "CV4 Controller", "CV4CC = value\nif value == 32 then return {{}} end\nreturn {0xB0 | channel, value, 0}",
                    1, 127, 1, display="return value == 32 and '32 (NO)' or ('CC ' .. value)"))
    return ps


def play_params(cv2):
    """What drives the outputs while it plays."""
    ps = []
    if cv2 == "aftertouch":
        ps.append(param("cv2", "CV2 Aftertouch", "return {0xD0 | channel, value}"))
    ps.append(param("bend", "Pitch Bend", None, 0, 16383, 8192, ptype="pitchbend", center=8192))
    ps.append(param("cv3", "CV3 Volume", None, 0, 127, 100, ptype="cc", number=7))
    ps.append(param("cv4", "CV4 Controller", "return {0xB0 | channel, CV4CC, value}"))
    ps.append(param("sustain", "Sustain", "return {0xB0 | channel, 64, value * 127}", 0, 1, 0, ["OFF", "ON"]))
    ps.append(param("legato", "Legato", "return {0xB0 | channel, 68, value * 127}", 0, 1, 0, ["OFF", "ON"]))
    return ps


LEARN_LIB = NOTE_LIB + "CV4CC = 1   -- CV4's controller, as last set (see cv4_cc)\n"
LEARN_HOOKS = {"onLoad": "CV4CC = param.get('cv4_cc') or 1", "onParam": {"cv4_cc": "CV4CC = value"}}


def mcv4():
    table = [
        ("cv3_vel", "CV3 Velocity", [1, 2], ["VOLUME", "VOL x VEL"]),
        ("cv3_velmode", "CV3 Velocity Steps", [11, 12], ["127 STEPS", "2 STEPS"]),
        ("cv4_vel", "CV4 Velocity", [3, 4], ["CONTROL", "CTL x VEL"]),
        ("cv4_velmode", "CV4 Velocity Steps", [13, 14], ["127 STEPS", "2 STEPS"]),
        ("retrigger", "Retrigger", [5, 6], ["OFF", "ON"]),
        ("polarity", "Trigger Polarity", [7, 8], ["NORMAL", "INVERTED"]),
        ("assign", "Key Assign", [15, 16, 17, 18], ["HIGHEST", "LAST", "REFERENCE", "STACK"]),
        ("curve", "CV1 Characteristic", [19, 20], ["V/OCT", "HZ/V"]),
    ]
    params = learn_params(table) + play_params("aftertouch")
    accent, ink, bg = "#ffcc33", "#e6edfa", "#1d2a44"
    panels = [
        {"title": "SETUP - HOLD LEARN 1 S, THEN CHANGE ONE: STORED (WITHOUT LEARN: UNTIL POWER-OFF)", "width": 1.5,
         "ink": ink, "background": bg, "accent": accent, "groups": [
             {"title": "REFERENCE: CHANNEL, 0 V NOTE", "controls": [control("ref_note", "REF NOTE", "blue")]},
             {"title": "CV1", "controls": [switch("curve", "SCALE"), switch("assign", "KEY ASSIGN")]},
             {"title": "GATE", "controls": [switch("retrigger", "RETRIGGER"), switch("polarity", "POLARITY")]},
             {"title": "CV3 (VOLUME CC 7)", "controls": [switch("cv3_vel", "SOURCE"), switch("cv3_velmode", "VELOCITY")]},
             {"title": "CV4", "controls": [control("cv4_cc", "CONTROLLER", "blue"), switch("cv4_vel", "SOURCE"), switch("cv4_velmode", "VELOCITY")]},
         ]},
        {"title": "PLAY", "width": 1.0, "ink": ink, "background": bg, "accent": accent, "groups": [
            {"title": "CV1 BEND +/-1 OCT", "controls": [control("bend", "BEND", "white")]},
            {"title": "CV2 - CV4", "controls": [control("cv2", "CV2 AT", "red"), control("cv3", "CV3 VOL", "green"), control("cv4", "CV4", "blue")]},
            {"title": "GATE", "controls": [switch("sustain", "SUSTAIN"), switch("legato", "LEGATO")]},
        ]},
    ]
    presets = presets_of(params, ("FACTORY", {}))   # the manual's reset values (velocity off: not given)
    write("mcv4", device_file("mcv4", "MCV4", "MCV4 MIDI-to-CV converter", params, panels, LEARN_LIB, LEARN_HOOKS, presets),
          icon('<circle cx="18" cy="32" r="5" fill="#ffcc33"/><circle cx="32" cy="32" r="5" fill="#e6edfa"/><circle cx="46" cy="32" r="5" fill="#e6edfa"/>', "#1d2a44"))


def dark_energy():
    table = [
        ("cv3_vel", "CV3 Velocity", [1, 2], ["VOLUME", "VOL x VEL"]),
        ("cv4_vel", "CV4 Velocity", [3, 4], ["CONTROL", "CTL x VEL"]),
        ("retrigger", "Retrigger", [5, 6], ["OFF", "ON"]),
        # HIGHEST also stops the arpeggiator; the three arpeggiator modes start it
        ("assign", "Key Assign / Arpeggiator", [15, 16, 17, 18, 19, 20, 21],
         ["HIGHEST", "LAST", "REFERENCE", "STACK", "ARP NOTE", "ARP HOLD", "ARP OVERWRITE"]),
        ("arp_sync", "Arpeggiator Sync", [22, 23], ["INTERNAL", "MIDI CLOCK"]),
    ]
    params = learn_params(table) + play_params("bend")
    params[[p["id"] for p in params].index("retrigger")]["default"] = 1   # the reset list: on
    # the arpeggiator's own controllers (not stored by it)
    params += [
        param("arp_tempo", "Arp Tempo", None, 0, 127, 64, ptype="cc", number=1, display="return value == 0 and 'STOP' or tostring(value)"),
        param("arp_gate", "Arp Gate Length", None, 0, 127, 6, ptype="cc", number=0),
        param("arp_octave", "Arp Octaves", None, 0, 6, 1, ptype="cc", number=2),
    ]
    # the front panel, by hand: a sheet, so a sound can be stored and set again
    pos = "return string.format('%.1f', value / 10)"   # a knob: 0 to 10
    sheet = [
        ("vco_tune", "VCO Tune", None), ("vco_octave", "VCO Octave", ["DOWN", "0", "UP"]), ("vco_fm", "VCO FM", None),
        ("vco_fm_src", "VCO FM Source", ["LFO1", "OFF", "ADSR"]), ("vco_pw", "VCO PW", None), ("vco_pwm", "VCO PWM", None),
        ("vco_pwm_src", "VCO PWM Source", ["LFO2", "OFF", "ADSR"]), ("vco_shape", "VCO Shape", ["SAW", "OFF", "INV SAW"]),
        ("vcf_freq", "VCF Frequency", None), ("vcf_xfm", "VCF XFM", None), ("vcf_xfm_src", "VCF XFM Source", ["LFO2", "OFF", "ADSR"]),
        ("vcf_mode", "VCF Mode", None), ("vcf_res", "VCF Resonance", None), ("vcf_track", "VCF Track", ["HALF", "OFF", "FULL"]),
        ("vca_amp", "VCA Amp", None), ("vca_am", "VCA AM", None), ("vca_am_src", "VCA AM Source", ["LFO1", "OFF", "ADSR"]),
        ("adsr_a", "Attack", None), ("adsr_d", "Decay", None), ("adsr_s", "Sustain", None), ("adsr_r", "Release", None),
        ("adsr_range", "ADSR Range", ["LONG", "SHORT", "MEDIUM"]),
        ("lfo1_freq", "LFO1 Frequency", None), ("lfo1_range", "LFO1 Range", ["LOW", "AUDIO", "MEDIUM"]), ("lfo1_shape", "LFO1 Shape", ["TRI", "OFF", "SQUARE"]),
        ("lfo2_freq", "LFO2 Frequency", None), ("lfo2_range", "LFO2 Range", ["LOW", "AUDIO", "MEDIUM"]), ("lfo2_shape", "LFO2 Shape", ["TRI", "OFF", "SQUARE"]),
    ]
    for pid, name, options in sheet:
        if options:
            params.append(local(pid, name, 0, len(options) - 1, 1 if len(options) == 3 else 0, options))
        else:
            params.append(local(pid, name, 0, 100, 50, display=pos))
    accent, ink, bg = "#f0a020", "#f0f0f0", "#151515"
    k = lambda pid, label, style="silver": control(pid, label, style)
    panels = [
        {"title": "SETUP - HOLD LEARN (REAR) 1 S, THEN CHANGE ONE", "width": 1.0, "ink": ink, "background": bg, "accent": accent, "groups": [
            {"title": "CHANNEL = THIS PANEL'S, NOTE FOR 0 V", "controls": [k("ref_note", "REF NOTE", "red")]},
            {"title": "KEYS / ARPEGGIATOR", "controls": [switch("assign", "MODE"), switch("arp_sync", "ARP SYNC"), switch("retrigger", "RETRIG")]},
            {"title": "CV3, CV4", "controls": [switch("cv3_vel", "CV3"), k("cv4_cc", "CV4 CC", "red"), switch("cv4_vel", "CV4")]},
        ]},
        {"title": "PLAY", "width": 0.9, "ink": ink, "background": bg, "accent": accent, "groups": [
            {"title": "ARPEGGIATOR (CC 1, 0, 2)", "controls": [k("arp_tempo", "TEMPO", "red"), k("arp_gate", "GATE"), k("arp_octave", "OCTAVES")]},
            {"title": "CV2 BEND, CV3 VOL, CV4", "controls": [k("bend", "CV2 BEND", "white"), k("cv3", "CV3", "green"), k("cv4", "CV4", "blue")]},
            {"title": "GATE", "controls": [switch("sustain", "SUSTAIN"), switch("legato", "LEGATO")]},
        ]},
        {"title": "FRONT PANEL - BY HAND: A SHEET, STORED WITH THE PRESET", "width": 2.2, "ink": ink, "background": "#232323", "accent": accent, "groups": [
            {"title": "VCO", "controls": [k("vco_tune", "TUNE", "white"), switch("vco_octave", "OCTAVE"), k("vco_fm", "FM"), switch("vco_fm_src", "FM SRC"),
                                         k("vco_pw", "PW"), k("vco_pwm", "PWM"), switch("vco_pwm_src", "PWM SRC"), switch("vco_shape", "SHAPE")]},
            {"title": "VCF", "controls": [k("vcf_freq", "FREQ", "red"), k("vcf_xfm", "XFM"), switch("vcf_xfm_src", "XFM SRC"), k("vcf_mode", "MODE"),
                                         k("vcf_res", "RES", "red"), switch("vcf_track", "TRACK")]},
            {"title": "VCA", "controls": [k("vca_amp", "AMP"), k("vca_am", "AM"), switch("vca_am_src", "AM SRC")]},
            {"title": "ADSR", "controls": [k("adsr_a", "A", "blue"), k("adsr_d", "D", "blue"), k("adsr_s", "S", "blue"), k("adsr_r", "R", "blue"),
                                          switch("adsr_range", "RANGE")]},
            {"title": "LFO 1", "controls": [k("lfo1_freq", "FREQ", "green"), switch("lfo1_range", "RANGE"), switch("lfo1_shape", "SHAPE")]},
            {"title": "LFO 2", "controls": [k("lfo2_freq", "FREQ", "green"), switch("lfo2_range", "RANGE"), switch("lfo2_shape", "SHAPE")]},
        ]},
    ]
    presets = presets_of(params, ("FACTORY", {}))
    write("dark-energy-2", device_file("dark-energy-2", "Dark Energy II", "Dark Energy II", params, panels, LEARN_LIB, LEARN_HOOKS, presets),
          icon('<circle cx="20" cy="28" r="6" fill="#f0a020"/><circle cx="36" cy="28" r="6" fill="#f0f0f0"/><circle cx="50" cy="28" r="4" fill="#f0f0f0"/>'
               '<rect x="12" y="42" width="40" height="5" fill="#f0a020"/>', "#151515"))


def a190_5():
    # nothing to set by MIDI: the module's menu does it all (RETURN to edit, < > to change, SAVE in
    # the menu after the software version). The panel keeps the setup as a sheet, and drives each
    # voice's CV3 with what that voice was given, on its channel.
    modes = ["01 UNISON 1+2+3+4", "02 MONO/UNI 1+2;3+4", "03 MONO 1;2;3;4", "04 POLY 1-2-3-4", "05 POLY 1+2-3+4", "06 POLY 1-2-1;3-4-3"]
    params = [local("mode", "Mode", 0, len(modes) - 1, 0, modes)]
    cv3 = "return value == 128 and 'AFTERTOUCH' or ('CC ' .. value)"
    for v in range(1, 5):
        params += [
            local(f"v{v}_channel", f"Voice {v} Channel", 1, 16, v),
            local(f"v{v}_ref", f"Voice {v} Refnote", 0, 127, 36, display="return noteName(value)"),
            local(f"v{v}_retrig", f"Voice {v} Retrigger", 0, 50, 0, display="return value == 0 and 'OFF' or (value .. ' MS')"),
            local(f"v{v}_cv3src", f"Voice {v} CV3", 0, 128, 1, display=cv3),
        ]
    for v in range(1, 5):
        params.append(param(f"v{v}_cv3", f"Voice {v} CV3 Value",
                            f"local s, c = CV3SRC[{v}], CH[{v}] - 1\nif s == 128 then return {{0xD0 | c, value}} end\nreturn {{0xB0 | c, s, value}}"))
    lib = NOTE_LIB + "CH = {1, 2, 3, 4}   -- each voice's channel and CV3 source, as on the sheet\nCV3SRC = {1, 1, 1, 1}\n"
    on_load = "for v = 1, 4 do CH[v] = param.get('v' .. v .. '_channel') or v; CV3SRC[v] = param.get('v' .. v .. '_cv3src') or 1 end"
    on_param = {}
    for v in range(1, 5):
        on_param[f"v{v}_channel"] = f"CH[{v}] = value"
        on_param[f"v{v}_cv3src"] = f"CV3SRC[{v}] = value"
    accent, ink, bg = "#2a5bd7", "#141414", "#cfd2d4"
    panels = [{"title": "SETUP - ON THE MODULE: RETURN EDITS, < > CHANGE, SAVE IN THE MENU AFTER THE VERSION", "width": 2.2,
               "ink": ink, "background": bg, "accent": accent,
               "groups": [{"title": "MODE", "controls": [switch("mode", "MODE")]}] +
               [{"title": f"VOICE {v}", "controls": [control(f"v{v}_channel", "CHANNEL", "black"), control(f"v{v}_ref", "REFNOTE", "black"),
                                                       control(f"v{v}_retrig", "RETRIG", "black"), control(f"v{v}_cv3src", "CV3 FROM", "blue")]}
                for v in range(1, 5)]},
              {"title": "PLAY - CV3 OF EACH VOICE", "width": 0.8, "ink": ink, "background": bg, "accent": accent,
               "groups": [{"title": "CV3 (ROW D)", "controls": [control(f"v{v}_cv3", f"VOICE {v}", "blue") for v in range(1, 5)]}]}]
    presets = presets_of(params, ("4 VOICE POLY", {"mode": 3, "v1_channel": 1, "v2_channel": 1, "v3_channel": 1, "v4_channel": 1}),
                         ("4 X MONO", {"mode": 2}))
    write("a190-5", device_file("a190-5", "A-190-5", "A-190-5 MIDI/USB-to-CV/Gate interface", params, panels, lib,
                                {"onLoad": on_load, "onParam": on_param}, presets),
          icon('<rect x="14" y="18" width="36" height="12" fill="#2a5bd7"/>' +
               "".join(f'<circle cx="{16 + 11 * i}" cy="42" r="4" fill="#141414"/>' for i in range(4)), "#cfd2d4"))


def maq():
    # Remote control comes on its own channel (YY: set at power-up with CHANNEL held, row 2's
    # setting; 0 is off). A program change first selects the row the next ones change.
    events = [f"C{n}" for n in list(range(0, 20)) + list(range(64, 75)) + [84]] + \
             [f"NA{n}" for n in range(1, 6)] + [f"NR{n}" for n in range(1, 6)] + ["PIT", "PIP", "PI-", "PRG", "CN1", "AD1"]
    params = [
        param("remote_ch", "Remote Channel", "REMOTE = value - 1\nreturn {{}}", 1, 16, 16),
        param("tempo", "Tempo", "return {0xB0 | REMOTE, 3, value}", 0, 127, 64),
        param("dump", "Dump Request", "if value ~= 1 then return {{}} end\nreturn {0xF0, 0x00, 0x20, 0x20, 0x10, 0x00, 0x23, 0x00, 0x00, 0xF7}",
              0, 1, 0, ["-", "REQUEST"]),
    ]
    row = lambda r, n: f"return {{pc(REMOTE, {r}), pc(REMOTE, {n})}}"
    for r in range(1, 4):
        params += [
            param(f"r{r}_on", f"Row {r} On", f"return {{pc(REMOTE, {r}), pc(REMOTE, value == 1 and 4 or 5)}}", 0, 1, 1, ["OFF", "ON"]),
            param(f"r{r}_mode", f"Row {r} Mode", f"return {{pc(REMOTE, {r}), pc(REMOTE, 9 + value)}}", 0, 3, 0, ["FORWARD", "BACKWARD", "PENDULUM", "RANDOM"]),
            param(f"r{r}_first", f"Row {r} First Step", f"return {{pc(REMOTE, {r}), pc(REMOTE, 48 + value)}}", 1, 16, 1),
            param(f"r{r}_last", f"Row {r} Last Step", f"return {{pc(REMOTE, {r}), pc(REMOTE, 64 + value)}}", 1, 16, 16),
            param(f"r{r}_event", f"Row {r} Event", f"return {{pc(REMOTE, {r}), pc(REMOTE, 81 + value)}}", 0, len(events) - 1, events.index("NA1"), events),
            # the controllers' values: the manual does not say how they are scaled
            param(f"r{r}_vel", f"Row {r} Velocity", f"return {{0xB0 | REMOTE, {r - 1}, value}}", 0, 127, 100),
            param(f"r{r}_pos", f"Row {r} Step Position", f"return {{0xB0 | REMOTE, {3 + r}, value}}", 0, 127, 0),
            param(f"r{r}_gate", f"Row {r} Gate Time", f"return {{0xB0 | REMOTE, {6 + r}, value}}", 0, 127, 64),
            param(f"r{r}_note", f"Row {r} Note Time", f"return {{0xB0 | REMOTE, {9 + r}, value}}", 0, 127, 64),
            param(f"r{r}_prog", f"Row {r} Program", f"return {{0xB0 | REMOTE, {27 + r}, value}}", 0, 127, 0),
        ]
        for s in range(1, 17):   # a note on switches a step on, a note off off
            n = 36 + (r - 1) * 16 + (s - 1)
            params.append(param(f"r{r}_s{s}", f"Row {r} Step {s}",
                                f"if value == 1 then return {{0x90 | REMOTE, {n}, 100}} end\nreturn {{0x80 | REMOTE, {n}, 0}}", 0, 1, 1, ["OFF", "ON"]))
    lib = NOTE_LIB + "REMOTE = 15   -- the remote channel, 0-15 (see remote_ch)\n"
    hooks = {"onLoad": "REMOTE = (param.get('remote_ch') or 16) - 1",
             "onParam": {"remote_ch": "REMOTE = value - 1", "dump": "if value == 1 then param.update('dump', 0) end"}}
    accent, ink, bg = "#e04a2a", "#e8e8e8", "#1b1b1e"
    panels = [{"title": "MAQ16/3 - REMOTE", "width": 0.55, "ink": ink, "background": bg, "accent": accent, "groups": [
        {"title": "REMOTE CHANNEL (ROW 2'S AT POWER-UP)", "controls": [control("remote_ch", "CHANNEL", "red")]},
        {"title": "CLOCK", "controls": [control("tempo", "TEMPO")]},
        {"title": "ITS 30 PRESETS", "controls": [switch("dump", "SYSEX DUMP")]},
    ]}]
    styles = {1: "red", 2: "blue", 3: "green"}
    for r in range(1, 4):
        st = styles[r]
        panels.append({"title": f"ROW {r}", "width": 1.0, "ink": ink, "background": bg, "accent": accent, "groups": [
            {"title": "RUN", "controls": [switch(f"r{r}_on", "ROW"), switch(f"r{r}_mode", "MODE"), control(f"r{r}_first", "FIRST", st),
                                         control(f"r{r}_last", "LAST", st)]},
            {"title": "EVENT", "controls": [control(f"r{r}_event", "EVENT", st), control(f"r{r}_vel", "VELOCITY"), control(f"r{r}_prog", "PROGRAM")]},
            {"title": "TIME", "controls": [control(f"r{r}_gate", "GATE"), control(f"r{r}_note", "NOTE"), control(f"r{r}_pos", "POSITION")]},
            {"title": "STEPS 1-8", "controls": [switch(f"r{r}_s{s}", str(s)) for s in range(1, 9)]},
            {"title": "STEPS 9-16", "controls": [switch(f"r{r}_s{s}", str(s)) for s in range(9, 17)]},
        ]})
    presets = presets_of(params, ("PRESET 0 DEFAULTS", {}))
    write("maq16-3", device_file("maq16-3", "MAQ16/3", "MAQ16/3 MIDI analog sequencer", params, panels, lib, hooks, presets),
          icon("".join(f'<circle cx="{12 + 8 * i}" cy="{22 + 10 * j}" r="3" fill="{"#e04a2a" if i == j else "#e8e8e8"}"/>'
                       for j in range(3) for i in range(6)), "#1b1b1e"))


if __name__ == "__main__":
    mcv4()
    dark_energy()
    a190_5()
    maq()
