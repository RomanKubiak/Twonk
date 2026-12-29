# ACOUSTIC: a real kit, resynthesised (DRUMSYNTH model 7)

The thirteen drums of a recorded kit with no recording in them: each is what was measured on fifteen
hits of it, about 700 numbers, and can be tuned, resized, damped and struck like a drum rather than
a sample. The kit is the Open Source Drum Kit (Real Music Media, public domain).

## The sound

- **DRUM**: KICK, SNARE, SNARE OFF (wires off), SIDESTICK, RIMSHOT, HIGH, MID and FLOOR TOM, CLOSED
  and OPEN HAT, RIDE, RIDE BELL, CRASH.
- 64 **modes**: damped sines with their own frequency, decay and phase. A drum's pitch starts high and
  falls as the head's tension does (BEND).
- 16 **bands of noise** for what no mode explains, each with a quick part (the stroke) and a slow one
  (a snare's wires, a cymbal's wash).
- Every level was measured at a soft, a middle and a hard hit; a step's level blends them, so a soft
  hit is duller as well as quieter. HUMAN makes no two hits alike.

Half way (50 %) is as recorded for HARD, POSITION, STROKE, BEND, SIZE, SHELL, DECAY, WIRES and
W DECAY. SHELL, STROKE and WIRES are the levels of the modes, the quick and the slow noise: silent at
0, four times at 100 %. POSITION goes from the centre (the lowest mode) to the rim (the others). SIZE
is an octave either way, a larger drum also longer; TUNE moves the modes alone, and a cymbal's noise
with them. DAMP is a cloth on the head. RATTLE adds wires that buzz while the head moves, on any drum.

A step's CUTOFF moves HARD, its RESO the POSITION, its DECAY the decays, for that hit. A drum struck
again while it rings keeps half of its ringing, a cymbal most of it.

## How close

Levels in third octaves over time, model against recording, are 2 to 5 dB apart (RMS) for the
drums; two real hits of the same strength are 1 to 4 dB apart. For the hats and cymbals it is 3 to 8,
against 3 to 9. The soft hits and the snare's wires are the weakest part.

## The tables

`src/CELLS/cell/AcousticDrums.inc`, shared with the panel, is written by the fit (about a minute):

    python3 tools/acousticdrum/fit.py samples/kits/osdk src/CELLS/cell/AcousticDrums.inc WAV_DIR

WAV_DIR (optional) gets each drum recorded, then modelled, soft, middle and hard, to compare by ear.
Another kit needs only its file names in the list at the top of fit.py (at least five hits a drum).

## Cost

About 0.2 % of a core a voice on the server's Xeon; four modes or bands at once (vector extensions).

test_drum_cells: silent before the hit's frame, sounding after, stopping with its track; every preset
in range; a hard hit louder and brighter than a soft one; every drum rings out, sooner with less DECAY.
