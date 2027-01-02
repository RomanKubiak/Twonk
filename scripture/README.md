# Twonk documentation

Everything written about the project lives here, in folders that mirror the repository.
Generated documentation goes here too: `doxygen` in the repository root writes the C++ API
reference to [api/](api/) (not kept in git).

## To play it, to work on it

- [manual/](manual/README.md) — the user manual, page by page, with pictures
- [developer/](developer/README.md) — the developer guide: a page, an insert, a module, a firmware, step by step
- The wiki has both, all of the below and the code's reference: [developer/wiki.md](developer/wiki.md) makes it

## General

- [STYLE_STATE.md](STYLE_STATE.md)
- [codebases.md](codebases.md)
- [clone.md](clone.md)

## brain/ — the core

- [brain/ctrlr6.md](brain/ctrlr6.md) — the device file format
- [brain/libctrlr.md](brain/libctrlr.md) — the device file loader as a library (static and shared)
- [brain/arp.md](brain/arp.md) — the on-screen keyboards' arpeggiator: steps, modes, scales
- [brain/controllers.md](brain/controllers.md) — Bluetooth game controllers: pairing them, and what they give the MOD page
- [brain/headphones.md](brain/headphones.md) — the master in Bluetooth headphones: pairing, latency, BlueALSA
- [brain/lan-audio.md](brain/lan-audio.md) — the master over the network to a computer: what is sent ([how to set it up](manual/lan-audio.md))
- [brain/qwiic.md](brain/qwiic.md) — the thermal camera (PARTIALS' levels) and the small I2C display
- [brain/routing.md](brain/routing.md) — ROUTING: sidechains, sends and notes patched to the effects, strips to the outputs
- [brain/midi.md](brain/midi.md) — MIDI devices plugged in and out, and the clock out
- [brain/modulation.md](brain/modulation.md) — modulation routes, the browser that picks a parameter by its path, and what it lists
- [brain/mixer.md](brain/mixer.md)
- [brain/mixer/usbaudio.md](brain/mixer/usbaudio.md)
- [brain/os.md](brain/os.md)
- [brain/share.md](brain/share.md)
- [brain/ui-speed.md](brain/ui-speed.md) — what the interface costs, and how to measure it
- [brain/samples/osdk.md](brain/samples/osdk.md)
- [brain/samples/vintage.md](brain/samples/vintage.md) — drum packs of 232 vintage machines from a sample collection
- [brain/samples/flstudio.md](brain/samples/flstudio.md) — drum packs from an FL Studio installation, and the pickers that file them
- [brain/screens.md](brain/screens.md) — the main screen, the small panel and the 8.8" DSI strip
- [brain/sd.md](brain/sd.md)
- [brain/cells.md](brain/cells.md) — plugins as processes of their own (memfd, futex, pidfd)
- [brain/cells/modular.md](brain/cells/modular.md) — the 99€ page's modular rack
- [brain/cells/modular-folder.md](brain/cells/modular-folder.md) — your own module for it: a folder with a Faust program and a panel in Lua, which the brain compiles
- [brain/cells/modular-module.md](brain/cells/modular-module.md) — writing a module for it, in C++ or in Faust and Lua: a guide with examples, testing and deploying
- [brain/test.md](brain/test.md) — the host tests, built and run in parallel
- [brain/tb303.md](brain/tb303.md) — the 303s' patterns and their RANDOM page
- [brain/locks.md](brain/locks.md): parameter locks, lanes under a drum track that hold a value for a step
- [brain/cells/stardust_lpd.md](brain/cells/stardust_lpd.md) — the STARDUST insert
- [brain/tools/ble-midi.md](brain/tools/ble-midi.md)

## eyes/ — video

- [eyes/c2.md](eyes/c2.md)

## limbs/ — modules

- [limbs/evolver.md](limbs/evolver.md)
- [limbs/evolver/program-parameters.txt](limbs/evolver/program-parameters.txt)
- [limbs/odyssey.md](limbs/odyssey.md)
- [limbs/odyssey/](limbs/odyssey/): pcm5102-wiring.svg, the ARP Odyssey service manual, 4027.pdf
- [limbs/prophet.md](limbs/prophet.md)
- [limbs/prophet/roms.md](limbs/prophet/roms.md)
- [limbs/xiaosynth.md](limbs/xiaosynth.md)

## body/ — hardware

- [body/hardware.md](body/hardware.md)
- [body/hardware/fv1_send.md](body/hardware/fv1_send.md)
- [body/hardware/io16.md](body/hardware/io16.md) — the mixer's jack board: 16 mono ins, 16 mono outs, ribbons to the 8x8 boards
- [body/hardware/mono_line_input.svg](body/hardware/mono_line_input.svg) — a mono line input, jack to the 8x8 board
- [body/hardware/mono_line_output.svg](body/hardware/mono_line_output.svg) — a mono line output, 8x8 board to jack
