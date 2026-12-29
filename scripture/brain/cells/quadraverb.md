# quadraverb: the QUADRAVERB insert

[![Listen: QUADRAVERB, its first program: EQ, chorus, delay and reverb](../../manual/sounds/fx-quadraverb.avif)](../../manual/sounds/fx-quadraverb.webm)

The Alesis QuadraVerb Plus in any insert slot (see [cells.md](../cells.md)): the unit's own firmware
(v2.03) run on lemus's model of its processor, effects chip and analog stages (AGPL-3.0). All of its eight
configurations, ninety programs, eight taps, eight MIDI modulators and its sampler.

**It needs the unit's ROM**, which is not in the repository: `brain/src/MIXER/QUADRAVERB/rom/qvv203.bin`
(65536 bytes, SHA-1 `5f97c5cb6b209643bed6ec4046662c87c317a9ee`). Without it the cell is not built and the
slot plays dry. See [ROMS.md](../../../brain/ROMS.md).

| Part | Where |
|---|---|
| The cell: keeping the firmware as the values are, MIX, resting | [main.cpp](../../../brain/src/MIXER/QUADRAVERB/main.cpp) |
| What it says it is | [Describe.hpp](../../../brain/src/MIXER/QUADRAVERB/Describe.hpp) |
| The unit's 143 controls: place in memory, page in each configuration, limits, texts | [Controls.hpp](../../../brain/src/MIXER/QUADRAVERB/Controls.hpp) |
| The unit | [upstream](../../../brain/src/MIXER/QUADRAVERB/upstream/VERSION.txt) |
| The panel, on the neon kit | [panel.lua](../../../brain/src/MIXER/QUADRAVERB/panel.lua), [neon.lua](../../../brain/src/CELLS/runtime/neon.lua) |
| 97 presets: the 90 programs and seven of ours | [presets.txt](../../../brain/src/MIXER/QUADRAVERB/presets.txt) |
| Tests | [test_quadraverb.cpp](../../../brain/test/test_quadraverb.cpp), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

## The values

A program holds everything, so each of the unit's controls rests at -1, "as the program has it"
(`cell::addFollowing`, ABI 13): a session keeps the program's number and only what was changed in it. In
the panel an unchanged one is dim and a changed one lit; two quick taps, or a tap on a lit choice, give it
back to the program, and RESET all of them. Another program gives all back too.

| Value | Does |
|---|---|
| PROGRAM, CONFIG | 0 to 89; the configuration, the program's unless picked |
| INPUT, OUTPUT | the unit's two pots |
| MIX, LEVEL | the insert's own: the unit against the dry sound, which is held back to be in phase with it; a gain after |
| DIRECT | KILLED: the unit's own direct signal is shut off, for a send bus |
| HISS | the noise of the unit's parts, off unless asked for (it costs 2 % of a core) |
| POWER | off: the dry sound |
| BEND, WHEEL, TOUCH, NOTE, VELOCITY, HIT | a keyboard's part, for the programs that listen to one. MIDI routed to the slot does it too |
| RECORD, PLAY / STOP | the sampler's, in SAMPLING (1.55 s) |

The first 64 values can be modulated by Twonk; an edit takes the firmware about 28 ms, so a fast
modulation arrives as steps.

## The firmware, as read off it running

The program being edited is 128 bytes of RAM at 0300h, then five for each tap at 0380h; the stored programs
are at 4E00h, 128 bytes each, the name at +6Ah. An edit goes in as the unit's own SysEx,
`F0 00 00 0E 02 01 function page v>>1 (v&1)<<6|v>>10 (v>>8&3)<<5 F7`, the value just as it stands in
memory, function and page being the front's keys and pages; which page a value is on depends on the
configuration and on the types picked (`quad::place`). The cell reads the memory back to know what the
program has, what still differs, and where the firmware clamped a value.

- A program change needs 90 ms, a configuration 200 ms. A new configuration resets the EQ and the
  modulators' targets: the firmware's doing.
- The longest delay depends on the configuration: 800 ms mono and 400 stereo; 1500 and 750 with GRAPHIC EQ or
  5 BAND EQ; 720 and 320 with the RESONATOR.
- With no sound coming the cell works on (`cell::Processor::idle`), so a program picked on a resting track
  is there, and shown, at once.

Load on the brain: 26 % of a core while it sounds, nothing once the tail is over (it rests).
Latency 69 samples at 44.1 kHz. Meters: `in`, `out`, `leds` (0 to 4), `clip`, `busy` (a program is
loading), `sampler` (0 ready, 1 waits for sound, 2 records, 3 plays, 4 stopped).

## The panel

The rack strip has the program on a display with < and >, the blocks that sound as lamps, and six knobs
([the rack strips](../cells.md#the-rack-strips)). The full view is GLITCH's neon pixels, not the unit's front: the signal's blocks in their order, as the configuration has
them; the one tapped opens all its values, with a picture of them - the reverb's tail with its predelay
and gate, the echoes in time left and right, the EQ's curve with a handle for each band (drag it), the
LEZLIE's rotors at their speed, the sidebands, the sample. The program's name opens the list of all ninety.
