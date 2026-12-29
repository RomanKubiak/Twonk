# glitch: the GLITCH insert

[![Listen: GLITCH, Slice Salad](../../manual/sounds/fx-glitch.avif)](../../manual/sounds/fx-glitch.webm)

A pattern of 32 steps on the transport (see [cells.md](../cells.md)): each step passes the sound or
breaks it one of thirteen ways. The idea is Illformed's Glitch; the effects here are written anew, the
per-effect filter, pan, mix and gain of the original left out, and the panel is its own.

| Part | Where |
|---|---|
| The cell: values, texts, meters | [brain/src/MIXER/GLITCH/main.cpp](../../../brain/src/MIXER/GLITCH/main.cpp) |
| The sequencer and the effects: `glitch::Glitcher` | [brain/src/MIXER/GLITCH/Glitcher.hpp](../../../brain/src/MIXER/GLITCH/Glitcher.hpp), [Glitcher.cpp](../../../brain/src/MIXER/GLITCH/Glitcher.cpp) |
| CRUSH's converter: ALIENATOR's `alien::Unit` | [brain/src/MIXER/ALIENATOR/Alienator.hpp](../../../brain/src/MIXER/ALIENATOR/Alienator.hpp) |
| DRIVE's pedals: the odyssey board's `odyssey::Drive` and the Pro-One's `ToneBender`, as in the DRIVE insert | [limbs/odyssey/include/Drive.hpp](../../../limbs/odyssey/include/Drive.hpp), [brain/src/MIXER/DRIVE/ToneBender.hpp](../../../brain/src/MIXER/DRIVE/ToneBender.hpp) |
| BBD, SPRING, DROP: the engines of the inserts of those names | [BucketBrigade.hpp](../../../brain/src/MIXER/BBD/BucketBrigade.hpp), [Spring.hpp](../../../brain/src/MIXER/SPRING/Spring.hpp), [DropShifter.hpp](../../../brain/src/MIXER/DROP/DropShifter.hpp) |
| The panel | [brain/src/MIXER/GLITCH/panel.lua](../../../brain/src/MIXER/GLITCH/panel.lua) |
| Tests | [test_glitch.cpp](../../../brain/test/test_glitch.cpp) (the packing, the timing, each effect, RANDOM and AMOUNT, the pads, the cell against the sequencer), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

It describes itself as `glitch`, a stereo pair in and out, and adds no delay. With nothing to do (an
empty step, SEQ off, AMOUNT or MIX at 0) the sound passes to the bit, once a SPRING has rung out.

## The pattern

Neighbouring steps with the same effect are one **block**: TAPE STOP slows down over all of it,
RETRIG repeats its beginning until its end. A step can also begin a new block after the same effect.
The steps are counted from the transport's beat 0, so a pattern stays in place when the song is
located; stopped, the transport's beat counts on and the pattern with it.

| Value | Does |
|---|---|
| SEQ | the pattern on or off; the pads play either way |
| PATTERN | A to D, kept with the session. A breaks the ends of its bars, B never rests, C is random all along, D is empty |
| STEP, LENGTH | a step's length: 1/32, 1/16, 1/8T, 1/8; how many of the 32 are used |
| AMOUNT | the chance that a block is played at all |
| SEED | the dice of AMOUNT, RANDOM and SHUFFLE. The same seed gives the same choices at the same place of the song |
| SMOOTH | the crossfade where blocks and slices meet, 0.5 to 20 ms |
| SHAPE | to the left each block fades out, to the right it swells |
| MIX, LEVEL | the glitched sound against the input; its level (what passes by is not touched) |

## The effects

A slice's length is a choice of steps: 4, 2, 1, 1/2, 1/3, 1/4, 1/6, 1/8. STOP, RETRIG, SHUFFLE, REVERSE, ECHO and STRETCH read one
history of the input (about 11 s at 48 kHz), at another place, speed or direction, so only the effect that
sounds costs anything.

| | Effect | Values |
|---|---|---|
| 1 | STOP: the tape slows to a stop, then silence | STOP: how much of the block that takes; SPIN UP: how much of its end it takes to get going again |
| 2 | RING: times a sine | FREQ 20 Hz to 5 kHz; SWEEP: up to three octaves either way over the block |
| 3 | RETRIG: the block's first slice again and again | REPEAT: the slice; PITCH: semitones more each time, as tape, so a faster one comes round sooner; DECAY: quieter each time |
| 4 | SHUFFLE: slices drawn from the past | SLICE; REACH: how many slices back at most |
| 5 | REVERSE: each slice, what came before it backwards | SLICE; SPEED 50 to 200 % |
| 6 | CRUSH: ALIENATOR's converter without its filter | RATE 100 Hz to 48 kHz; BITS; MODE as there |
| 7 | GATE | PULSE: a slice; WIDTH: how much of it is open |
| 8 | ECHO: up to 12 echoes of what came before, also from before the block; cut off at its end | TIME: a slice; FEEDBACK. The sum is scaled by its power, so it does not get loud |
| 9 | STRETCH: slower at the same pitch, in overlapping grains | STRETCH 1 to 8 times; GRAIN 10 to 200 ms |
| J | DRIVE: one of seven pedals, their levels matched to the input's within a decibel or two at the default DRIVE | MODEL: CLIP, DIODE, GERM, RAT, MUFF, FOLD, TBEND; DRIVE; TONE |
| K | BBD: a bucket-brigade delay of 1024 stages, empty at the block's start and cut off at its end | TIME 0.5 ms to 1 s (short: a flanger; long: a dark echo); DEPTH: how far its clock swings, once round in the block, so the pitch bends and comes back; REGEN |
| L | SPRING: the block passes as it is and goes into a spring tank, which **rings on after the block** | LENGTH 20 to 200 ms; DECAY 0.3 to 10 s; SPLASH: how loud |
| M | DROP: the lo-fi pitch shifter | DROP -24 to +12 semitones; GLIDE: how much of the block it takes to get there (0: at once) |
| R | RANDOM: one of the thirteen for each block | |

There is one spring tank for all blocks: a new SPRING block adds to what still rings. SHAPE does not touch it.
The tank stops once it has been silent for a third of a second. The rest of these engines' values are fixed
(`Glitcher::render`, `Glitcher::splashOver`); their own inserts have them all.

STRETCH does not line its grains up with the wave: a steady tone flutters, as on old samplers.

## The panel

Drawn whole in Lua, everything in square pixels (`draw.pixels`, see [Panels](../cells.md#panels)). The
diagonal streaks flash at each step an effect plays, in its colour.

- **The steps**, two rows of sixteen, are painted with the chosen effect: a stroke is one new block, also
  right beside another of the same effect. A stroke that begins on a step that already has the chosen
  effect takes steps out.
- **A pad** per effect: its upper part chooses the effect, to paint with and to set; **HOLD**, its lower
  part, plays it while touched, at once, over whatever the pattern does, and a finger may slide from
  one to the next. ERASE and RANDOM paint only.
- **The bars**: dragged sideways, the whole width the whole range; a choice also by tapping its box. Two
  quick taps put a bar back to what a fresh cell has.
- `<` and `>` move the pattern by a step, ROLL draws a new one, COPY puts it in the next letter and goes
  there, CLEAR empties it. There is no undo: COPY first.

Its rack strip ([the rack strips](../cells.md#the-rack-strips)) has the pattern too, painted the same way, the effects' pads, SEQ, the
pattern's letter, STEP and ROLL, and the whole's values. What each effect does is set in the full view.

## What is kept

A cell has at most 96 values, so a pattern's steps are packed, four to a value: `a.1` to `d.8`, each the
four steps' codes in base 30 (0 through, 1 to 13 the effects, 14 random, 15 more for a new block), the
first the lowest. That is under a million, as a session writes six digits. Their text is the steps as
characters, `..33`: 1 to 9 and J to M the effects, R random, lower case (a to m, r) where a new block begins.
They stand after everything else, as modulating one makes no sense. HOLD is a value too (0 none, 1 to 13),
so it can be learnt like any other.

The meters `effect` and `step` are what sounds (0 to 13, after RANDOM has drawn) and the step it is at.

## Cost

Measured on the Pi 4: the cell takes about 1 % of a core, 0.6 % passing the sound; each effect held: ECHO 1.3 %, DRIVE 0.9 %,
BBD 2.0 %, SPRING 1.5 %, DROP 1.3 %. The cell holds about 11 MB. A frame of the panel
takes 2.2 ms of Lua at 1650 x 650 (T-RESONATOR 1.2, ALIENATOR 0.3), which is why its colours, words and
parameter descriptions are kept between frames.
