# brain/src

One folder for each part of the application. A `.hpp` and its `.cpp` stand side by side. The folders named after a
page of the menu hold everything of that page: its engine, its view, its panels.

Inside them, each synth, machine, effect and sequencer has a folder of its own, its name in capitals: `MIXER/RIOT`,
`ACID/WASP`, `POLY/VALVE`, `DRUMS/TR707`. Everything of it is there: its DSP, its `main.cpp` where it runs as a cell (a
program of its own), its `panel.lua` and `presets.txt`, its place for a ROM ([ROMS.md](../ROMS.md)), and `upstream/`, the
code of others, as it came. The built cell has the name in small letters: `build/<target>/cells/riot`.

| Folder | What is in it |
|---|---|
| [CORE](CORE/) | The application: `App`, in one file for each of its concerns (`AppParameters.cpp`, `AppNotes.cpp`...), the parameter registry, what is in use and by which path, small containers, realtime helpers |
| [AUDIO](AUDIO/) | The audio engine and what works on samples: meters, resampling, headphones |
| [TRANSPORT](TRANSPORT/) | The clock, the transport line everything reads its time from, the bar at the top |
| [MIDI](MIDI/) | Ports, their coming and going, clock in and out, thru, monitor, controllers played live |
| [CONTROL](CONTROL/) | Hardware controls: GPIO and I2C, Bluetooth pads, Qwiic devices, incoming control changes |
| [NETWORK](NETWORK/) | Network settings, the jam session client |
| [SESSION](SESSION/) | Sessions saved and loaded, preferences |
| [UI](UI/) | The view interface, theme, screens, menu; [UI/Widgets](UI/Widgets/) has every control that is drawn |
| [CELLS](CELLS/) | Cells, the plugins that are processes: host, catalog, rack, panels. [CELLS/cell](CELLS/cell/) is what a cell and the core agree on, [CELLS/runtime](CELLS/runtime/) what each cell is linked with and the two kits its panel is drawn with |
| [DRUMS](DRUMS/) | DRUMS: the step sequencer, tracks, locks, groove, drum synths; a folder for each drum model and machine |
| [SAMPLER](SAMPLER/) | Sample packs and their player |
| [ACID](ACID/) | ACID: the page and its parts; a folder each for the TB-303, MC-202, Pro-One, Wasp, PIF, Laika, Lama, VCS3, MANGLER, AVR |
| [POLY](POLY/) | POLY: the page and its sequencer; a folder each for the M1, Virus C, VALVE, PRO-600, DEXED, JD-990 |
| [99E](99E/) | 99€: the page of the modular rack; the rack and its modules are in [99E/MODULAR](99E/MODULAR/) |
| [NOTES](NOTES/) | NOTES: the arpeggiator, the note recorder, where notes go; a folder each for the 1601, Schaltwerk, HIVE, Dark Time |
| [ROLL](ROLL/) | The piano roll, its patterns and tools |
| [ARRANGE](ARRANGE/) | ARRANGE: the whole song on tracks, its sound files, and the page |
| [TON4BLE](TON4BLE/) | TON4BLE: the grid of clips, its songs, and the page |
| [CHIP](CHIP/) | CHIP: sound chips and their editors |
| [LOOP](LOOP/) | LOOP: looper, loop files, recorder; the slicer in [LOOP/SLICER](LOOP/SLICER/) |
| [CTRLR](CTRLR/) | CTRLR: editors of the instruments outside, the Evolver's and the odyssey's links |
| [MOD](MOD/) | MOD: LFOs, envelopes, routes, the XY pad |
| [DRONE](DRONE/) | DRONE: drones, SWARM, PARTIALS |
| [MIXER](MIXER/) | MIX: channel strips, routing, the hardware mixer, the Tascam, external effects; the list of the insert effects (`Effects.hpp`), their presets, and a folder for each |
| [VJ](VJ/) | VJ: control of the picture on the C2, camera, video encoding |
| [CONFIG](CONFIG/) | CONFIG: settings, the state of the devices |
| [GAME](GAME/) | NEON SIEGE, the game in the CHIP page |

## Includes

The search path is this folder. A header is named with its folder, `#include "MIXER/ChannelMixer.hpp"`; from inside
that folder by its name alone, `#include "ChannelMixer.hpp"`. The second search path is `CELLS/`, for `cell/Abi.hpp`
and `runtime/Cell.hpp`, as every cell includes them. A header in a folder of its own is `"MIXER/EQ/Equalizer.hpp"`.

A new file goes into the folder of the page, or of the effect or synth, it belongs to and into the list in [CMakeLists.txt](../CMakeLists.txt).
If two pages use it, it belongs to neither: AUDIO, MIDI, CONTROL, UI or CORE.
