# A module that is a folder

The quickest way to a module of your own for the 99€ rack: a folder with a Faust program, and a panel in Lua if you want
one. Nothing is built on a computer and nothing in this repository changes. The brain compiles it, and again whenever you
save a file, while the rack plays. For people and for AI agents alike; the other ways are in [modular-module.md](modular-module.md).

    cells/99E/<name>/
        processor.dsp     the sound, in Faust. The only file it needs
        panel.lua         its face; without one the panel is laid out from what processor.dsp declares
        anything else     sounds (.wav), pictures (.png), libraries (.lib), C headers, text

## Your first one

1. Mount the brain's share ([share.md](../share.md)) and make the folder `CELLS/99E/hello`. (On the brain itself it is `~/twonk/cells/99E/hello`.)
2. Put this into `processor.dsp` there:

```faust
declare name "HELLO";
declare ins "in:audio, cv:cv";
declare outs "out:audio";
import("stdfaust.lib");
cutoff = hslider("[0]CUTOFF[unit:Hz][scale:log]", 800, 40, 12000, 1) : si.smoo;
process(in, cv) = in : fi.lowpass(4, min(16000, cutoff*pow(2, cv)));
```

3. On the 99€ page: **+ MODULE > FROM A FOLDER > HELLO**. It says COMPILING... the first time, some seconds on the brain, and plays.
4. Change the file and save it. The module changes while it plays; until the new one is ready the old one goes on.

A mistake is shown on the module ("LINE 6: SYNTAX ERROR"), and in full in `compiler.log` in its folder. The last program that worked plays on.

Three examples come with the rack, in `CELLS/99E-examples`: **fold** (only a processor.dsp), **euclid** (a face that draws and moves) and
**strikes** (sounds and a picture out of the folder). Copy one into `CELLS/99E` to change it: yours then takes the place of the example
of that name. Change nothing in `99E-examples` itself, an update writes it again.

![The three examples: FOLD, EUCLID and STRIKES](modular-folder/examples.png)

## processor.dsp

Any [Faust](https://faustdoc.grame.fr) program with up to 8 inputs, 8 outputs, 16 knobs and 4 bargraphs.

| In the program | In the rack |
|---|---|
| inputs and outputs of `process` | jacks, in volts: audio ±5 V, CV 0 to 10 V, 1 V per octave with 0 V = C2, a gate is high above 2 V. Outputs are held within ±12 V |
| `declare ins "in:audio, vel:cv=10";` | the inputs' names in order, what each is for (its colour: `audio`, `cv`, `gate`, `trigger`, `clock`), and the volts it has with nothing plugged in. All but the name can be left out |
| `declare outs "...";` | the same for the outputs |
| `declare name "...";` | its name; the folder's else |
| `hslider`, `vslider`, `nentry` | knobs. `[unit:Hz]`, `[scale:log]` are used |
| `[style:menu{'SINE':0;'SAW':1}]` | a switch of names |
| `button`, `checkbox` | a key that is on while it is held; a switch |
| `hbargraph`, `vbargraph` | a meter, and a number panel.lua can read |
| `soundfile("x[url:{'a.wav';'b.wav'}]", 2)` | sounds from the folder: 8 to 32 bit or float WAV up to 64 MB each, of one or two channels |
| `import("mine.lib")`, `ffunction(..., "mine.h", "")` | a Faust library, a C header from the folder |

- **Number the knobs**: `[0]CUTOFF`, `[1]RESONANCE`. Faust sorts them by name else, and a project keeps a knob by its place: add new ones at the end.
- A knob nobody has touched stands where the program has it. Two quick taps put it back there.
- Smooth what would click: `: si.smoo`.
- A number that is not finite is silenced, and the program begun again. A program that crashes (only C can) takes the rack down for a moment; it is
  then not started again until one of its files changes: IT TOOK THE RACK DOWN.
- The brain's Faust is 2.79. Faust there wants to *see* that a `soundfile`'s part is in range: `int : max(0) : min(2)`, last of all.

## panel.lua

It gives back a table. Everything in it can be left out.

```lua
return {
  name = "HELLO", hp = 6, colour = "green",            -- a colour's name or "#rrggbb"
  ins  = { ["in"] = { 60, 706 }, cv = { 150, 706 } },  -- where jacks are; those left out go to the foot
  outs = { out = { 104, 810 } },
  face = function(w, h)                                 -- what stands still: drawn once
    write("HELLO", 0, 90, w, 4, green, 0)
  end,
  draw = function(w, h)                                 -- every frame
    knob("CUTOFF", w / 2, 300, 50)
    rect(20, 440, (w - 40) * math.min(1, math.abs(volts("out")) / 5), 10, { colour = green, fill = true })
  end,
}
```

A module is 880 high (`H`) and `hp` x 34.8 wide (`W`). Its bar takes the first 34, Faust's logo is under it at the right.
Without `draw` the knobs are laid out for it, with `draw` only what it draws is there.

| Function | |
|---|---|
| `knob(name, x, y, r, colour, label)` | a knob, `name` as in processor.dsp. The last two can be left out; `label` false: no words |
| `switch(name, x, y, w, h, colour, label)` | a menu or a checkbox: a tap is the next one |
| `button(name, x, y, w, h, colour, label)` | on while it is held |
| `value(name)`, `share(name)`, `text(name)` | a knob's value as the program has it; its place, 0 to 1; as words. A menu's value is its number from 0 |
| `set(name, share)` | puts it somewhere, 0 to 1 |
| `meter(name)`, `volts(jack)`, `plugged(jack)` | a bargraph; what is on a jack; whether an input has a cable |
| `rect(x, y, w, h, o)`, `circle(x, y, r, o)` | `o`: `{ colour, fill, thick, glow, round }` |
| `line(x1, y1, x2, y2, colour, thick, glow)`, `path({x1, y1, x2, y2, ...}, colour, thick, glow)` | |
| `write(text, x, y, w, dot, colour, align, glow)` | words in square letters, 5 `dot`s high, their middle at `y`; `align` -1 left, 0 centre, 1 right |
| `pixels(rows, x, y, dot, colour, glow)` | `" X \nXXX"`: a small drawing |
| `image(file, x, y, dot)` | a PNG from the folder, each of its dots `dot` large: 8 bits, at most 512 x 512, best in `face` and with few colours |
| `read(file)` | a file of the folder as text, up to 1 MB |
| `tap(x, y, w, h)`, `over(x, y, w, h)`, `pointer()` | whether a finger came down there; is there; `x, y, held` |
| `tint(colour, alpha)`, `box(x, y, w, h, colour, lit)`, `frame()` | a colour made see-through; a frame; counts 60 a second |

The colours: `pink cyan blue violet red orange yellow green white dim night`. `name` is the folder's name, `slot` which of the eight it is in.
`math`, `string`, `table` are there, files, programs and the rest of the rack are not. Each module has its own copy of everything, so
two of one kind do not share variables.

A mistake in it is shown on the module and leaves the others alone. One call may run 300,000 steps.

## What there is of it

- Eight can be in the rack at once, of one kind or of several. A project remembers the folder's name (by a number, `modules.built/numbers.txt`):
  the folder has to be there on the brain that opens it.
- Knobs of these modules cannot be modulated from the MOD page. Give them an input for it.
- What the brain makes is in `~/twonk/modules.built`; it can be deleted at any time. A module that has been compiled is there at once at the next start.
- **On a computer**: `faust -lang cpp processor.dsp -o /dev/null` finds most mistakes.
  `TWONK_MODULES` and `TWONK_MODULES_BUILT` name other folders for the app and the tests.

## How it works

[Own.hpp](../../../brain/src/99E/MODULAR/Own.hpp): a thread of the rack's looks into the folders twice a second (`Depot`), compiles what is in the rack with
`faust -os` and `g++ -O3` in programs of their own, last in line for the processor, and loads the result; the audio's thread takes it between two blocks.
For the panel it writes a Lua table of the knobs and jacks. The panel's part is `own` in [panel.lua](../../../brain/src/99E/MODULAR/panel.lua), on `folder.*`
([cells.md](../cells.md)), which reads below the modules' folder and nowhere else. Tests: `folders()` in test_modular.cpp, "modules that are folders" in test_cellui.cpp.
