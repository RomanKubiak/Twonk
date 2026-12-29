# DRONE: three synths that hold

The DRONE page has three instruments for long sounds. Each has its own tab and can sound at the same time as the
others.

| Tab | What it is | For |
|---|---|---|
| DRONE | grains from a recording, or a wavetable | clouds, textures, frozen moments |
| SWARMATRON | eight oscillators moved together by a ribbon | swarms, sirens, sliding chords |
| PARTIALS | up to 128 pure tones that you shape as a spectrum | bells, organs, glassy pads |

You can turn all three on and leave them: they do not need the transport.

## DRONE

![The DRONE page](images/drone.png)

[![Listen: DRONE, grains of a table, then as a wavetable](sounds/drone-drone.avif)](sounds/drone-drone.webm)

Quick start: tap OFF so that it reads ON. It plays a built-in table at once. Then drag on the picture.

### GRAIN and WAVETABLE

- **GRAIN** plays many tiny pieces of the source, one over the other.
- **WAVETABLE** cuts the source into single waves and plays them as an oscillator. The scan moves through them.

### The choices

| Control | What it does |
|---|---|
| ON / OFF | sounds, with its ATTACK and RELEASE |
| GRAIN | the mode |
| source | one of six built-in tables, a loop from the [LOOP](loop.md) page, or LIVE INPUT |
| FIFTHS | the chord: UNISON, OCTAVES, FIFTHS, MINOR 7, MAJOR 7, SUS 4, OPEN, CLUSTER |
| 2 VOICES | how many notes of the chord sound, up to four |
| LOOP | how the scan moves: LOOP goes round, PING-PONG to and fro, DRIFT wanders, FREEZE stands still |
| SYNC | the scan crosses the source in a set time, from 8 bars to 1/4 |
| KEYS | notes play it. Off, it holds the pitch of NOTE |
| HANN | GRAIN: the shape of a grain. DECAY is struck, the others are softer |
| FREE | GRAIN: what PITCH SPREAD may land on: anything, semitones, notes of the chord, or octaves |
| frame size | WAVETABLE: how long a single wave is |

**LIVE INPUT** keeps the last eight seconds of the input and makes grains of them. FREEZE stops the recording, so
you can stay inside one moment.

### The picture

The orange line is the scan and the tinted band is where grains come from. The dots are the grains that sound.

| Gesture | What it does |
|---|---|
| tap | moves the scan there |
| drag sideways | moves POSITION |
| drag up or down | longer or shorter grains |
| two fingers, apart or together | more or less SCATTER |

### The knobs

| Knob | What it does |
|---|---|
| POSITION | where in the source it starts |
| SCAN | how fast it moves through, forwards or back; in the middle it stands still |
| SCATTER | how far from the scan the grains may come. In WAVETABLE it spreads the voices |
| SIZE | the length of a grain, 5 ms to 1 s |
| DENSITY | grains a second, 1 to 300 |
| JITTER | makes their timing uneven |
| PITCH SPREAD | random pitches, up to two octaves either way |
| REVERSE | how many grains play backwards |
| SKEW | moves the loudest point of a grain earlier or later |
| NOTE | the pitch, C1 to C7 |
| DETUNE | sets the voices apart, up to 50 cents |
| STEREO | spreads them left and right |
| TONE | takes away treble; OPEN takes none |
| LEVEL | the volume |
| ATTACK, RELEASE | 10 ms to 20 s |

**Recipes.** A cloud: long SIZE, high DENSITY, some SCATTER. Rain: SIZE near 10 ms, low DENSITY, full JITTER, PITCH
SPREAD on CHORD TONES. A frozen voice: LIVE INPUT, FREEZE, SCATTER low.

## The SWARM

![The SWARM](images/drone-swarm.png)

[![Listen: SWARM, eight oscillators drift apart and come back](sounds/drone-swarm.avif)](sounds/drone-swarm.webm)

After the Dewanatron Swarmatron. Eight oscillators play almost the same note. The upper ribbon moves them all; the
lower ribbon pulls them apart into a chord.

Quick start: turn the key at the right (it is the power switch; the blue lamp lights), then slide along the upper ribbon. Press LATCH to let
go of the ribbon and keep the sound.

| Control | What it does |
|---|---|
| upper ribbon | the pitch. Touching it starts the envelope |
| lower ribbon | the swarm: how far the eight are apart. It stays where you leave it |
| LATCH | holds the note when you lift your finger |
| the eight buttons on top | each voice on or off; lit is on |
| the eight small screws | fine tuning. Tap them to open eight knobs, 25 cents either way; tap outside to close |
| V | the volume |
| I | silence, while you hold it |
| W | saw or sine |
| C | fixed spreads in place of the lower ribbon: thirds, fifths, sixths or octaves |
| R (upper) | how far the lower ribbon can spread them |
| F (lower left) | the lowest pitch of the upper ribbon |
| R (lower right) | how many octaves the upper ribbon covers, ten at most |

The filter and the envelope are in the middle:

| Control | What it does |
|---|---|
| F | the lowest point of the filter |
| F/SW | how far it is open above that: the large knob |
| Q | resonance |
| D (beside N) | drive. With much Q it gets wild |
| N | how the envelope moves the filter, up or down; the middle is nothing |
| A, D, S, R | attack, decay, sustain, release |
| T, - + | the filter follows the pitch, by this much, up or down |
| X | swaps them: the lower ribbon moves the filter, and F/SW the spread |

A and B at the lower right choose what starts the envelope. The *trigger* here is a MIDI note, which also sets the pitch.

| A | B | What starts it |
|---|---|---|
| on | off | the ribbon or a note |
| off | off | the ribbon |
| on | on | a note |
| off | on | only both together |

The line at the bottom shows the pitch, the spread and the filter. If you see 0 Hz, nothing has been played yet.

**Try this:** C at its lowest, the lower ribbon at the left, LATCH on. Then slide the lower ribbon slowly to the right:
one note opens into eight.

## PARTIALS

![PARTIALS](images/drone-partials.png)

[![Listen: PARTIALS, a chord out of sines, STRETCH turning it to bells](sounds/drone-partials.avif)](sounds/drone-partials.webm)

PARTIALS builds a sound from pure tones, one for each harmonic. You set how loud they are as a whole shape.

Quick start: tap ON, then HOLD, then a few keys. With HOLD, a key stays until you touch it again.

The left picture is the spectrum: a bar for each partial, coloured by its note. The right one shows the same partials on a
spiral, one turn for each octave. The eyes can show that spiral too ([vj.md](vj.md)).

| SPECTRUM | What it does |
|---|---|
| PARTIALS | how many there are, 8 to 128 |
| TILT | how quickly they get quieter towards the top: left is bright, right is dull |
| ODD/EVEN | left: only odd ones, hollow like a clarinet. Right: only even ones |
| STRETCH | pulls the high ones out of tune, like a stiff string or a bell |
| COMB FREQ, COMB | takes out partials at regular distances, and how strongly |
| FORMANT, FORMANT AMT | a resonance that stays in place while the notes move, like a vowel |
| ENV>BRIGHT | the attack is brighter than what follows |
| VOLUME | the volume |

| MOTION | What it does |
|---|---|
| DAMP | the high partials die away first, as on a struck string |
| SHIMMER, SHIMMER RATE | each partial gets louder and softer on its own |
| VIBRATO, VIB RATE | all of them waver together |
| SPREAD | odd ones to one side, even ones to the other |
| FEEDBACK | how much the levels come from outside; see below |

ENVELOPE has ATTACK, DECAY, SUSTAIN and RELEASE. Eight notes can sound at once. The strip above the keys is the
arpeggiator, as in [chip.md](chip.md#the-keys-and-the-arpeggiator).

### Levels from a picture

With FEEDBACK up, something you can see sets the loudness of the partials.

- **LEVELS: VIDEO** reads the loudness back from the spiral on the eyes. It needs the eyes to show the partials and their picture
  to come back in through the video grabber. Effects that change that picture then change the sound.
- **LEVELS: THERMAL** takes a small thermal camera, if one is connected. Its picture has 64 points, one for each partial,
  the lowest at the bottom left. Warm places sound and cold ones are silent: move your hand in front of it. If FEEDBACK is
  at zero, choosing THERMAL turns it up.

The camera's picture is also at the top right of the page. Tap it to turn it round, if the camera is mounted sideways.

## Playing them from elsewhere

| Synth | Target of a sequencer | MIDI output |
|---|---|---|
| DRONE | DRONE; switch KEYS on | DRONE, channel 1 |
| SWARMATRON | SWARM; have A lit | DRONE, channel 2 |
| PARTIALS | PARTIALS | DRONE, channel 3 |

A MIDI keyboard plays the tab that is shown. The knobs of the grain DRONE can be moved sample by sample from the
[MOD](mod.md) page, even at the speed of a tone; a slow LFO on POSITION is a good start.

## Tips

- Give a drone a mixer strip with a filter and a long reverb, and it can carry a whole set.
- For a drone that never repeats, use DRIFT and a slow LFO with SMOOTH RND on SIZE.
- Grab a drone on the [LOOP](loop.md) page, send the loop back to DRONE, and do it again.

More: [the thermal camera](../brain/qwiic.md), [the eyes](../eyes/c2.md).
