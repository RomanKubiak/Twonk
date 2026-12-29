# spring: the SPRING insert

[![Listen: SPRING, Surf Drip on a guitar](../../manual/sounds/fx-spring.avif)](../../manual/sounds/fx-spring.webm)

The SPRING insert type runs through this cell (see [cells.md](../cells.md)): a spring reverb
tank of four dispersive springs (after Välimäki, Parker & Abel, and the structure of ÆLAPSE's
springs), each a delay loop through a chain of allpasses that gives every hit its chirp. Until
2026-12-14 it ran inside the core (`fx::Slot`); the tank moved into the cell unchanged.

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/SPRING/main.cpp](../../../brain/src/MIXER/SPRING/main.cpp) |
| The tank: `spring::Tank` | [brain/src/MIXER/SPRING/Spring.hpp](../../../brain/src/MIXER/SPRING/Spring.hpp), [Spring.cpp](../../../brain/src/MIXER/SPRING/Spring.cpp) |
| Tests | [test_spring.cpp](../../../brain/test/test_spring.cpp) (the tank on the bench: decay, length, stability, cost), [test_spring_cell.cpp](../../../brain/test/test_spring_cell.cpp) (the cell against the tank, SHAKE) |

It describes itself as `reverb`, a stereo pair in and out, and has a rack strip and a full view
([panel.lua](../../../brain/src/MIXER/SPRING/panel.lua), [the rack strips](../cells.md#the-rack-strips)).
Both draw the three springs and have KNOCK.

## Values

| Value | Group | What it does |
|---|---|---|
| LENGTH | SPRINGS | The springs' delay, 20 .. 200 ms (SCATTER spreads the four apart) |
| DECAY | SPRINGS | RT60, 0.3 .. 10 s |
| DAMP | SPRINGS | The band the springs pass, 500 Hz .. 12 kHz; the loop runs at the rate it needs, so a lower DAMP costs less |
| SHAPE | SPRINGS | The chirp: the allpasses' coefficient, -0.75 .. +0.75 (none at half way) |
| SCATTER, CHAOS | SPRINGS | How far apart the springs' lengths are, and how much they wander |
| DRIVE, PREDELAY | IN | Into the springs (-6 .. +24 dB, soft-clipped), and before them (0 .. 200 ms) |
| SHAKE | IN | A button: pressed, it knocks the tank |
| TONE, WIDTH, MIX | OUT | A tilt (±9 dB), the springs spread to stereo, and the wet share |

## Presets

[presets.txt](../../../brain/src/MIXER/SPRING/presets.txt) is embedded in the cell. It lists:
- tanks long and short: LONG TANK 3-SPRING, AMP COMBO, SMALL BOX, LONG STUDIO TANK;
- driven ones: SURF DRIP, DUB SPRING, KICK THE TANK (press SHAKE with it);
- a few that are no tank at all: DARK WASH, CHIRPLESS ROOM, REVERSE CHIRP.

Every value is worked out through the tank's mappings (Spring.cpp): a 37 ms LENGTH, a 3 s
DECAY, and so on. `test_spring_cell` checks each value is in its knob's range and runs each
preset on a burst of noise for 4 s. `test_insert_presets` checks every id is one the cell has.

## Meters

`in` and `out`: the peaks of both channels since the core last took them.

## Sessions from before the cell

A session saved with the old SPRING brings the insert type back, as the cell with its defaults:
the old slot's twelve values are not carried over.
