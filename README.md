# Twonk

A live electronic instrument built from several machines: a touch-screen core that sequences,
mixes and plays, the synth and effects modules it drives, a video side that follows the music,
and the boards and panels it is built from.

| Folder | What it is |
|---|---|
| [brain/](brain/) | The core (Raspberry Pi 4): the touch UI, sequencer and audio/MIDI engine, its OS image, the mixer firmware ([brain/mixer/](brain/mixer/)), the sample packs ([brain/samples/](brain/samples/)), the Ctrlr device files ([brain/ctrlr6/](brain/ctrlr6/)) and their loader as a library ([brain/libctrlr/](brain/libctrlr/)) |
| [eyes/](eyes/) | Video: the shader visualizer on the ODROID-C2 ([eyes/c2/](eyes/c2/)), the shaders ([eyes/shaders/](eyes/shaders/)); the core's side of it is [brain/src/VJ/](brain/src/VJ/) |
| [limbs/](limbs/) | The microcontroller modules and outboard: Evolver, odyssey, prophet, mangler, XIAO synth, the Teensy sound engine |
| [body/](body/) | Hardware: the KiCad boards ([body/hardware/](body/hardware/)) and the front panel ([body/frontpanel/](body/frontpanel/)) |
| [food/](food/) | Inputs the code is generated from or loads: the machines' ROMs, SysEx banks, kit archives |
| [scripture/](scripture/) | All documentation: [scripture/README.md](scripture/README.md) is the index |

How to play it: [the user manual](scripture/manual/README.md). How to work on it: [the developer guide](scripture/developer/README.md).

How to clone it, and what is not in git: [scripture/clone.md](scripture/clone.md). How each part builds:
[scripture/codebases.md](scripture/codebases.md).
