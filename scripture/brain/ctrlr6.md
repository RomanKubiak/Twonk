# ctrlr6 device files

Each device lives in a directory of its own here: `<dir>/<name>.json`, plus any resources
(icons, images, waveforms) it names. Resource paths are relative to the JSON file and must
stay inside its directory. The CTRLR page lists every file it finds. An instance shows one page: the one named `PANEL`, else the first. The other pages stay in the file, for their parameters and the core's folders. ADD makes an instance,
and you can have as many instances of one device as you like.

```jsonc
{
  "format": "ctrlr6", "version": 1,
  "device": { "id": "evolver", "name": "Evolver", "manufacturer": "...", "model": "...",
              "channel": 1,          // default MIDI channel, 1-16
              "programs": 128 },     // program-change range (0: none)
  "midi": {
    "parameters": [
      { "id": "cutoff", "name": "Filter Cutoff",
        "type": "cc",                // cc | cc14 | nrpn | rpn | program | pitchbend | pressure | sysex
        "number": 74, "min": 0, "max": 127, "default": 64,
        "options": ["Off", "On"],    // optional: a name per value from min
        "center": 64 },              // optional: shown relative to it (+/-)

      // SysEx, static: hex bytes plus tokens
      { "id": "p5", "type": "sysex", "number": 5, "max": 100,
        "sysex": ["F0", "01", "20", "01", "01", "pp", "vl", "vh", "F7"] },

      // SysEx, by code: the body of a Lua function (value, channel 0-15, number)
      // returning one message {bytes...} or several {{...}, {...}}
      { "id": "both", "type": "sysex", "max": 120,
        "script": "return { {0xF0, 1, value & 0x0F, 0xF7}, {0xF0, 2, value >> 4, 0xF7} }" }
    ]
  },
  "ui": {
    "targets": [ { "name": "desktop", "width": 1920, "height": 1080, "capabilities": ["mouse"] } ],
    "resources": { "icon": "icon.svg" },
    "noteMaps": ["GM 808", "GM 909"],   // optional: which entry of a group's "notes" its title plays
    "keyboard": true,                   // optional: a keyboard under the panels
    "pages": [ { "name": "MAIN", "panels": [
      { "title": "FILTER", "width": 1.0,                       // width: its share of the row
        "ink": "#ececec", "background": "#19191b", "accent": "#d8402c",
        "groups": [ { "title": "LOWPASS", "notes": [36, 24],
          "controls": [ { "param": "cutoff", "label": "CUTOFF",
                          "widget": "knob",                    // knob | switch
                          "style": "red" } ] } ] } ] } ]       // silver black red blue green white dark brown evolver
  }
}
```

SysEx tokens:
- `ch`: the channel, 0-15.
- `pp`, `ppl`, `pph`: the parameter number, its low and high 7 bits.
- `vv`: the value, 7 bits.
- `vl`, `vh`: the low and high nibbles of the value.
- `v7l`, `v7h`: the low and high 7 bits of the value.

Scripts run in a Lua 5.4 sandbox with only base, math, string, table and utf8. They have no
io, os, require or load.

A parameter can name its folder in the core with `"group": "OSCILLATORS/OSC 1"`. The folder
goes under `CTRLR/<INSTANCE>/`. Without it, the folder is wherever the panel shows the parameter.

## Front-panel pages

A page with `"layout": "absolute"` is drawn like the hardware. Every position is in `design`
units, and the page is scaled to fit the screen. `../../brain/ctrlr6/evolver/evolver.json`'s PANEL page is an
example.

```jsonc
{ "name": "PANEL", "layout": "absolute", "design": [1900, 860], "cell": [76, 100],
  "background": "#2b3090",
  "theme": { "box": "#343cac", "edge": "#7e8aec", "print": "#f2f4ff", "dim": "#969edc",
             "accent": "#ffc85a", "lcd": "#1450c8", "lcdInk": "#bef5ff" },
  "elements": [
    { "type": "section", "rect": [176, 12, 316, 238], "title": "ENVELOPE 3", "id": "env3" },
    { "type": "knob", "pos": [564, 38], "param": "lfo_{lfo}_frequency", "label": "Frequency" },
    { "type": "knob", "pos": [1320, 38], "var": "misc", "min": 0, "max": 16, "options": ["..."] },
    { "type": "knob", "pos": [1441, 38], "id": "misc_value", "label": "Value" },   // bound by a hook
    { "type": "key", "pos": [538, 64], "var": "lfo", "value": 1, "led": "blue" },
    { "type": "key", "pos": [284, 278], "label": "Sync 2->1", "param": "sync_2_1" },
    { "type": "key", "pos": [822, 61], "label": "Send All", "action": "sendAll" },
    { "type": "key", "pos": [666, 140], "lit": "return ui.get('lfo') == 2", "tap": "ui.set('lfo', 2)" },
    { "type": "led", "pos": [40, 164], "var": "transpose", "value": -2, "label": "-2" },
    { "type": "text", "rect": [14, 132, 150, 18], "text": "TRANSPOSE", "size": 12, "align": "center", "colour": "dim" },
    { "type": "list", "rect": [1282, 146, 280, 96], "var": "misc", "items": ["..."], "rows": 6 },
    { "type": "display", "rect": [954, 42, 300, 90] },
    { "type": "keyboard", "rect": [14, 560, 1872, 290], "wheels": true, "when": { "var": "view", "in": [0] } }
  ] }
```

Element notes:
- A knob's `pos` uses the page's `cell` size. A knob given a `rect` instead takes that size, as the sequencer's step knobs do.
- `{var}` in a parameter id is replaced by that var's current value.
- `when` shows the element only while the var holds one of the listed values.

## Vars and hooks

```jsonc
"vars":  { "osc": 1, "mod": 1, "route": 1, "transpose": 0 },
"hooks": {
  "onLoad":  "function bindOsc() ... end\nbindOsc()",     // instance made, or back after a restart
  "onVar":   { "osc": "bindOsc()",
               "transpose": "local v = 36 + 12 * value\nmidi.send{0xF0,1,0x20,1,9,3,v & 15,(v >> 4) & 15,0xF7}" },
  "onParam": { "2_4_pole": "ui.label('lpf', value == 1 and 'LOW PASS FILTER - 4 POLE' or 'LOW PASS FILTER - 2 POLE')" }
}
```

Vars are the panel's own state, such as which oscillator the shared knobs edit. They are saved
with the instance.

What runs each hook:
- **`onLoad`** runs when an instance is made or restored. It sets up everything the vars and values imply: bindings, labels, what is shown.
- **`onVar`** runs when that var changes.
- **`onParam`** runs when that parameter changes, whoever changed it: a knob, a MIDI mapping, modulation or a session load.
- **A key's `tap` and `lit`** are scripts too.

All of a device's hooks share one Lua state, so functions defined in `onLoad` can be called by
the others.

What hooks can call:

| call | does |
|---|---|
| `ui.get(var)`, `ui.set(var, v)` | read and set a var (setting runs its `onVar`) |
| `ui.bind(id, param)` | point a knob at another parameter |
| `ui.label(id, text)` | relabel a knob, key or text, or retitle a section |
| `ui.show(id, bool)` | show or hide an element (overrides its `when`) |
| `ui.colour(id, "#rrggbb")` | recolour an element (a section's fill) |
| `ui.display(line, text)` | write line 1 or 2 of the display |
| `ui.page(name)` | turn to a page |
| `ui.channel()`, `ui.channel(n)` | the instance's MIDI channel; with a number, move it there |
| `param.get(id)`, `param.set(id, v)` | read and set the instance's parameters (`"program"` too) |
| `midi.send{bytes}` | send any message to the instance's MIDI OUT |

A script that runs more than about two million Lua instructions is stopped, and the error
appears in the top bar.

The test is `brain/test/test_ctrlr.cpp`. It loads every file here and checks the messages they
build. Running `make` in `brain/test` runs it with the others ([test.md](test.md)).

## Value display, looks, presets

- **`"display"`** on a parameter is a Lua body of `(value)` that returns the text to show. The
  Evolver's sequencer steps use it to show notes when their track drives an oscillator's
  frequency, `%` for levels, `L10`/`C`/`R10` for pan, and `RST`/`OFF` for 101 and 102.
- **`"hooks": { "lib": "..." }`** runs once when the file loads. Use it to define helpers that the
  display scripts and the other hooks share.
- **`"looks"`** lists the same panel in other colours, picked per instance with LOOK. Each look
  has a `name`, plus optional `background`, `theme` (over each front panel's own), `ink`,
  `panelBackground` and `accent` (over the plain pages), and `texture` (`"speckle"`). Hooks can
  read the current look with `ui.look()`.
- **`"presets"`** lists stored sounds: `{ "name", "program", "whole", "values": { "<param id>": v } }`.
  Parameters a preset doesn't name go to their defaults, unless `"whole": false` leaves them
  alone. SAVE writes the user's own presets in the same format to
  `<prefs>/ctrlr6-presets/<device id>.json`, outside this folder, so a deploy doesn't wipe them.
- **Front-panel elements:** `slider` (`param`, `cap`: blue/teal/salmon/yellow/grey/red, `bipolar`,
  `label`), `switch` (`param`, `label`), `title` (a module's name box, filled when the look's
  theme has `titleFill`) and `line`. `ui.dim(id, bool)` greys an element out.
- **In `"device"`:** `"port": "oddy" | "evo"` is where a new instance sends. Any other word
  picks the first MIDI device enabled in CONFIG > MIDI whose port name (or the name given it
  there) contains it, as both MIDI OUT and MIDI IN: `"prophet"` finds the prophet module.
  `"channelPerInstance": true` puts instance N on channel N.

`../../brain/ctrlr6/oddy/oddy.json` is generated from the firmware's tables by `brain/tools/oddy_ctrlr.cpp` (the
build line is at the top of that file). Run it again when ParamInfo.hpp or the presets change.
`test_ctrlr` checks every message it builds against `odyssey::sysexSet`.

`../../brain/ctrlr6/prophet-vs/prophet-vs.json` is generated by `limbs/prophet/tools/vs_ctrlr.cpp` from upstream
PicoFaceVS's parameter table (`limbs/prophet/build.sh panel`). It also writes `brain/test/prophet-vs-dump.txt`,
which `test_ctrlr` uses to check the panel's NRPNs and its dump reader against the firmware.

`../../brain/ctrlr6/xiao-synth/xiao-synth.json` is generated by `gen_xiao.py` beside it, from the
SAM2695 datasheet and the XIAO firmware's own controls ([../limbs/xiaosynth.md](../limbs/xiaosynth.md)).
Its hooks read the firmware's state dump back onto the panel; `test_ctrlr` checks them. A script
parameter may send nothing at its minimum: an action at rest, like its STORE switch.

The Doepfer panels (`mcv4`, `dark-energy-2`, `a190-5`, `maq16-3`) are generated by
`gen_doepfer.py` beside them, from the manuals. They are utility panels: each has the keyboard
with its arpeggiator, since the brain plays these devices, and presets store their setups.
- **MCV4, Dark Energy II:** set up in learn mode. Hold LEARN about a second, then change ONE
  setting on the panel. Each setting is a program change, the reference note (which also sets
  the channel) is a note, and CV4's source is a controller. Without LEARN, the MCV4 keeps a
  setting until power-off. The Dark Energy II's arpeggiator plays from CC 1 (tempo, 0 stops it),
  CC 0 (gate) and CC 2 (octaves). Its front panel can't be reached over MIDI, so its knobs are a
  sheet: parameters whose script returns `{{}}`. They send nothing and are stored in the preset.
- **A-190-5:** set up only from its own menu, so the setup is a sheet too. The panel uses that
  sheet to drive each voice's CV3, on that voice's channel, from the controller (or aftertouch)
  the voice was given.
- **MAQ16/3:** remote control on its remote channel (row 2's channel setting at power-up,
  16 here). A program change first selects the row, then the one that follows sets its on/off,
  mode, first and last step, or event. Notes switch steps on and off (note 36 + 16 x (row - 1) + step - 1), and CC 0-30
  set velocity, tempo, times and the program. The manual doesn't say how those values are
  scaled. DUMP asks it for all 30 presets. The panel doesn't send a dump back: the dump's layout
  isn't documented, and one of the wrong length can wipe the MAQ's memory.

`../../brain/ctrlr6/minibrute/minibrute.json` is generated by `gen_minibrute.py` beside it, which says where each message
comes from. The settings are the controllers of Arturia's manual. The SysEx is not published. The panel sends it only
after the synth's identity reply says MiniBrute, one question at a time, and stores only the five settings on which the known
descriptions agree. For the envelope's legato, the aftertouch curve and the audio threshold they contradict each other.
Everything that writes to the synth's memory is a key with a script, never a parameter, so that SEND ALL, a session, a
preset or a modulation cannot set it off.

`test_ctrlr` checks a parameter builds something at its maximum unless it is a sheet, a script
parameter that sends nothing at either end.

The code that reads these files is libctrlr, a library of its own: see [libctrlr.md](libctrlr.md).
