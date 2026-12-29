# Developer guide

For whoever adds to Twonk's code for the first time. Each page builds one small thing from start to end; the examples
were built, tested and photographed as they stand here (2026-12-29), and each is also a patch to start from.

| I want to | Page |
|---|---|
| understand what runs where | below |
| add a page to the brain's screen, or a parameter | [page.md](page.md) |
| add an insert effect, a synth or a drum machine | [insert.md](insert.md) |
| add a module to the 99€ rack, in C++, Faust or Lua | [modular.md](modular.md) |
| change the firmware of a limb | [firmware.md](firmware.md) |
| test, look at and deploy what I did | [testing.md](testing.md) |
| document it, and make the wiki | [wiki.md](wiki.md) |

![MIX with an effect on every kind of strip](../manual/images/mix.png)

## What runs where

    brain   Raspberry Pi 4     the app: screen, sequencers, audio, MIDI. Effects and most synths are
                               processes of their own beside it, the cells
    eyes    ODROID-C2          c2app: shaders on a screen, told by the brain over the network what to do
    limbs   microcontrollers   synths and the mixer, on the brain's USB: MIDI, and audio from the mixer
    body                       boards and front panel

A sound's way through the brain:

    steps, keys, MIDI in ──▶ synths, samples, chips, loops ──▶ mixer strip: EQ, COMP, inserts, fader ──▶ buses, outputs
                                     (cells)                                      (cells)

## The four kinds of thread

What may be done depends on the thread. Every class says in its comment which functions are whose.

| Thread | Does | May not |
|---|---|---|
| Control (the main one) | the screen, touch, applying parameters, starting and stopping cells | take longer than a frame: it draws 60 a second |
| Audio callback | a block of 5 to 11 ms, everything heard | allocate, lock, open files, print, wait (except for a cell, up to a deadline) |
| A cell's realtime thread | one insert's or synth's block, in its own process | the same |
| Others (MIDI hub, network, supervisor...) | one service each | touch what belongs to another thread, unless its comment allows it |

Between them go atomics and the one-writer one-reader queue [SpscQueue.hpp](../../brain/src/CORE/SpscQueue.hpp).

## The three ideas to know

**A parameter is the only state a control has.** `params.add("wasp.1.cutoff", ...)` makes it; the screen, a MIDI controller,
the modulation and a session all set the same [`Parameter`](../../brain/src/CORE/Parameters.hpp), from any thread. The app notices
the change and hands it on (`App::applyParameter`, `App::sendToEngine`). So a new control gets saving, MIDI, modulation and a
place in the lists for nothing.

**A cell is a plugin that is a process.** It may crash, hang or be late, and the brain plays on. Its values, texts and panel
come from the cell itself; the brain holds no list of them. [cells.md](../brain/cells.md) has every detail.

**What is not loaded is not there.** An empty project runs no cell, and pages and lists show only what the session has.

## Where the code is

[brain/src](../../brain/src/README.md) has a folder for each page and service; its page tells which. The rest:

| | |
|---|---|
| `brain/src/MIXER/<NAME>/`, `ACID/`, `POLY/`, `DRUMS/`... | an effect, a synth, a machine: its DSP, `main.cpp`, `panel.lua`, `presets.txt` |
| `brain/src/CELLS/runtime/` | what each cell is linked with, and the two kits panels are drawn with |
| `brain/test/` | the tests |
| `brain/ctrlr6/` | editors of outside instruments, as JSON files |
| `eyes/c2/`, `eyes/shaders/` | the visualizer and its shaders |
| `limbs/<name>/` | firmware |
| `scripture/` | all documentation |

## The first hour

    git clone --recurse-submodules ... && cd Twonk        # scripture/clone.md
    brain/build.sh host                                   # the desktop build, in a container: podman is all it needs
    brain/build.sh screenshot --view MIX --loop-demo      # brain/build/screenshot.png: no screen needed
    cd brain/test && make run-test_mixer                  # one test

Then change something you can see, and make the picture again. How things are named and commented:
[STYLE_STATE.md](../STYLE_STATE.md).
