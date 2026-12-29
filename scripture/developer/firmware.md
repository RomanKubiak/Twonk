# The limbs' firmware

A limb is a microcontroller on the brain's USB. It is a MIDI device by the maker "twonk"; the brain finds it by its product
name.

| Limb | Board | Built with | Flash the one on the brain |
|---|---|---|---|
| [odyssey](../limbs/odyssey.md) | RP2350B | Pico SDK, in podman | `limbs/odyssey/flash.sh atom@twonk` |
| [prophet](../limbs/prophet.md) | RP2350 with a touch screen | the same | `limbs/prophet/flash.sh atom@twonk` |
| [evolver](../limbs/evolver.md) | Teensy 4.0 | PlatformIO | `limbs/evolver/build.sh upload-on atom@twonk teensy40` |
| [xiaosynth](../limbs/xiaosynth.md) | XIAO ESP32-S3 | PlatformIO | `limbs/xiaosynth/build.sh flash-on atom@twonk` |
| [mixer](../brain/mixer.md) | Teensy 4.1 | PlatformIO | see its page |

**Several Teensys may be on the brain. Check which one you are flashing**, by its serial number: `ls /dev/serial/by-id`.

## How they are built up

The same three layers in each:

1. **DSP and engine, without any hardware.** Plain C++ that also compiles on the desktop, so the tests run the very same sources
   (`limbs/<name>/test`, `make`).
2. **The board**: audio out, USB, screen. Thin, as it can only be tried on the board.
3. **A table of the parameters that the brain compiles too.** [ParamInfo.hpp](../../limbs/odyssey/include/ParamInfo.hpp) of the odyssey,
   [ProgramSpec.hpp](../../limbs/evolver/include/ProgramSpec.hpp) of the Evolver. So the two cannot disagree on an id or a range.

![The Evolver's editor, made from that table](../manual/images/ctrlr-evolver.png)

## Example: another parameter for the odyssey

A BIAS for the drive, from the firmware to the screen.

1. **The id**, in [Proto.hpp](../../limbs/odyssey/include/Proto.hpp): `driveBias` right before `count`. Never in the middle: the ids are in
   sessions and on the wire.
2. **The table**, in [ParamInfo.hpp](../../limbs/odyssey/include/ParamInfo.hpp), beside the drive's others:
   `{Param::driveBias, "BIAS", ParamKind::continuous, -1.0f, 1.0f, "", nullptr, 0.0f},`
3. **The patch**: `float bias = 0.0f;` in the drive's settings in [Patch.hpp](../../limbs/odyssey/include/Patch.hpp).
4. **Where it arrives**: a case in [Engine.cpp](../../limbs/odyssey/src/Engine.cpp) beside `Param::driveTone`.
5. **Where it sounds**: [Drive.cpp](../../limbs/odyssey/src/Drive.cpp).
6. **The test**: `cd limbs/odyssey/test && make`. `test_params` goes over the whole table, `test_drive` measures the drive.
7. **The brain** sees it in the table after its next build. A control on the editor's page is a line in the device file,
   `brain/ctrlr6/oddy/` ([ctrlr6.md](../brain/ctrlr6.md)).

This one is described, not built: unlike the other pages' examples it is no patch.

## Rules

- **The audio interrupt or core** allocates nothing and waits for nothing. What arrives by USB goes through a queue
  ([SpscQueue.hpp](../../limbs/odyssey/include/SpscQueue.hpp)) and is applied between two blocks.
- **Measure the load on the board** with all voices sounding; each limb reports it over MIDI, and CONFIG > MIDI shows it.
- **Keep the way back**: a firmware that can be told over USB to go into its loader needs no button. All of these can.
- `float`, not `double`, in the sample loop: the chips compute only `float` in hardware, or `double` at half the speed.

## A new limb

Its own folder under `limbs/`, a page in `scripture/limbs/`, a line in [codebases.md](../codebases.md). The maker's name "twonk" and a
product name of its own in the USB descriptors, a USB id that is free (codebases.md has the list). For the brain, a device file in
`brain/ctrlr6/`: a new editor needs no C++.
