# A module for the 99€ rack

![The rack with SLEW and FOLD, the two examples](../brain/cells/modular-module/slew-and-fold.png)

Three ways, from the quickest to the most powerful:

| Way | You write | Build | Guide |
|---|---|---|---|
| A folder on the brain | a Faust program and a Lua panel | none: the brain compiles it | [modular-folder.md](../brain/cells/modular-folder.md) |
| Faust in the rack | a `.dsp` file and a Lua panel | yes | [modular-module.md](../brain/cells/modular-module.md), route C |
| Native | a C++ class and a Lua panel | yes | [modular-module.md](../brain/cells/modular-module.md), route B |

![Modules from folders](../brain/cells/modular-folder/examples.png)

- Take a **folder** for a sound that is a formula, a filter, an oscillator, and to try an idea.
- Take **native** for logic, timing, MIDI, files.
- Lua only draws and moves values. The sound is Faust's or C++'s.

## The shortest one there is

A folder with two files on the brain, `~/twonk/cells/99E/gain/`. `processor.dsp`:

```faust
gain = hslider("gain", 0.5, 0, 1, 0.001);
process = *(gain);
```

and a panel, `panel.lua`, as [modular-folder.md](../brain/cells/modular-folder.md) shows. Save, and the module is in the ADD list. A mistake in
either is shown on the module, with its line.

What each guide goes through step by step: volts and gates, the four lists a module is made of, why a number may never be
reused, tests, deploying. How the rack is played: [modular.md](../brain/cells/modular.md).
