# brain/src

One folder for each part of the application. A `.hpp` and its `.cpp` stand side by side. The folders named after a
page of the menu hold everything of that page: its engine, its view, its panels.

| Folder | What is in it |
|---|---|
| [CORE](CORE/) | The application: `App`, in one file for each of its concerns (`AppParameters.cpp`, `AppNotes.cpp`...), the parameter registry, what is in use and by which path, small containers, realtime helpers |
| [AUDIO](AUDIO/) | The audio engine and what works on samples: EQ, compressor, meters, resampling, headphones |
| [TRANSPORT](TRANSPORT/) | The clock, the transport line everything reads its time from, the bar at the top |
| [MIDI](MIDI/) | Ports, their coming and going, clock in and out, thru, monitor, controllers played live |
| [CONTROL](CONTROL/) | Hardware controls: GPIO and I2C, Bluetooth pads, Qwiic devices, incoming control changes |
| [NETWORK](NETWORK/) | Network settings, the jam session client |
| [SESSION](SESSION/) | Sessions saved and loaded, preferences |
| [UI](UI/) | The view interface, theme, screens, menu; [UI/Widgets](UI/Widgets/) has every control that is drawn |
| [CELLS](CELLS/) | Cells, the plugins that are processes: host, catalog, rack, panels, presets. [CELLS/cell](CELLS/cell/) is what a cell is built against |
| [DRUMS](DRUMS/) | DRUMS: the step sequencer, tracks, locks, groove, drum synths, drum machines |
| [SAMPLER](SAMPLER/) | Sample packs and their player |
| [ACID](ACID/) | ACID: TB-303s, MC-202, Pro-One, Wasp, PIF, Laika, Lama |
| [POLY](POLY/) | POLY: the page and its sequencer. The synths are cells, in [../cells](../cells/) |
| [99E](99E/) | 99€: the modular rack's page. The modules are in [../cells/modular](../cells/modular/) |
| [NOTES](NOTES/) | NOTES: the 1601, Schaltwerk, HIVE and Dark Time, the arpeggiator, the note recorder |
| [ROLL](ROLL/) | The piano roll, its patterns and tools |
| [CHIP](CHIP/) | CHIP: sound chips and their editors |
| [LOOP](LOOP/) | LOOP: looper, loop files, recorder, slicer |
| [CTRLR](CTRLR/) | CTRLR: editors of the instruments outside, the Evolver's and the odyssey's links |
| [MOD](MOD/) | MOD: LFOs, envelopes, routes, the XY pad |
| [DRONE](DRONE/) | DRONE: drones, SWARM, PARTIALS |
| [MIX](MIX/) | MIX: channel strips, routing, the hardware mixer, the Tascam, external effects |
| [VJ](VJ/) | VJ: control of the picture on the C2, camera, video encoding |
| [CONFIG](CONFIG/) | CONFIG: settings, the state of the devices |
| [GAME](GAME/) | NEON SIEGE, the game in the CHIP page |

## Includes

The search path is this folder. A header is named with its folder, `#include "MIX/ChannelMixer.hpp"`; from inside
that folder by its name alone, `#include "ChannelMixer.hpp"`. The second search path is `CELLS/`, for `cell/Abi.hpp`,
as every cell includes it.

A new file goes into the folder of the page it belongs to and into the list in [CMakeLists.txt](../CMakeLists.txt).
If two pages use it, it belongs to neither: AUDIO, MIDI, CONTROL, UI or CORE.
