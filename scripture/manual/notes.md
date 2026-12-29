# NOTES: the sequencers

The NOTES page holds everything that makes notes by itself: the piano roll and four kinds of step
sequencer. Each one can play any synth in the instrument. You can have several of the same kind, all
running at once.

A new session has only the piano roll, which has a chapter of its own: [roll.md](roll.md).

## Adding and removing

![The NOTES page's sequencers](images/notes-add.png)

| Control | What it does |
|---|---|
| tabs at the top | one for each sequencer, numbered by kind: 1601 1, HIVE 2 |
| + ADD | shows the list of sequencers; tap one to add it |
| REMOVE | takes away the sequencer shown; tap it twice |

| Sequencer | Good for |
|---|---|
| ROLL | melodies, chords and long phrases drawn by hand; there is only one |
| 1601 | analogue-style bass lines and arpeggios: sixteen sliders and three rows of gates |
| SCHALTWERK | pattern music with eight tracks, stored patterns and songs |
| HIVE | drum rhythms and odd metres that come from rules rather than from drawing |
| DARK TIME | hands-on step lines, with steps you can skip, stop at or jump to |

Everything you add is saved with the session.

## Getting a sound

A new sequencer plays nothing: its target is OFF. To hear it:

1. Add the sequencer.
2. Set what it plays. Tap the name between - and + to see the whole list.
3. Switch the sequencer on with its own start button.
4. Press play in the top bar.

The list has the synths that are there now: the ODDY voices, the Evolvers, the 303s, the CHIP slots, the
three drones, the synths loaded on the [ACID](acid.md) and [POLY](poly.md) pages, the SLICER, the
[99€ rack](rack99.md) and insert effects that take notes. If a synth is missing from the list, load it first.

## KEYS: playing a sequencer from a keyboard

Every one of the four has a KEYS row. With it, a key starts the sequence and sets its pitch, so one line
can follow your chords.

| Control | What it does |
|---|---|
| OFF | the keyboard does not touch the sequencer |
| GATE | it plays while the key is held |
| LATCH | a key starts it, and it goes on after you let go |
| ONCE | a key plays it through one time |
| AT ONCE … 2 BARS | how long a key waits, so that the start is in time; 1/16 at first. A key that is slightly late still counts for the beat just gone |
| RESTART / RUN ON | a new key starts from the first step, or carries on from where it is |
| ONE FOR ALL / A KEY EACH | one key starts all the rows, or each row has a key of its own |
| TRANSPOSE | the key moves the pitch; C4 is no change |
| ANY CH / CH 1-16 | the MIDI channel it listens to |
| THIS PAGE / EVERY PAGE | it answers only while its tab is shown, or always |
| lamps | one for each row: blinking while it waits, lit while it plays |

The transport has to run. A key held before you press play starts with it. While KEYS is on and the tab is
shown, the keyboard plays the sequencer and not a synth directly.

If the row says *no keyboard is listened to*, turn on PLAY for your keyboard in CONFIG > MIDI
([config.md](config.md)).

## REC: recording into the steps

The 1601, the Schaltwerk, the Dark Time and the roll can be filled from a keyboard. The HIVE cannot: it makes
its own rhythms.

| Control | What it does |
|---|---|
| STEP | each key goes into the next step; the transport can stand still |
| REALTIME | play along, and each note goes to the nearest step. If the transport is stopped, your first key starts it |
| ONE VOICE / TWO VOICES | record one row, or two at once |
| ROW A, TRACK 1, ROW 1-8 … | which row or track is recorded |
| REST | STEP only: leaves the step silent |
| TIE | STEP only: holds or repeats the last note into this step |
| BACK | STEP only: goes back one |
| CLEAR | empties the row; tap it again at SURE? |

A red blinking cursor shows the step that is next. If you hear nothing, read the line that starts with
*not heard:*. It gives the reason, for example that the output is OFF.

Only one sequencer records at a time, and leaving the page ends it. The 1601, the Schaltwerk and the Dark Time
have no note lengths of their own, so TIE repeats the note there.

## The 1601

![The 1601](images/notes-1601.png)

After the ARP 1601: sixteen sliders that set pitches, and rows of buttons that decide which steps sound.

| Control | What it does |
|---|---|
| sliders | the pitch of each stage. The note name is shown once the output plays something |
| GATE ASSIGN, BUS 1 / 2 / 3 | cells over every slider. An output sounds on the stages lit in the bus it listens to. Bus 1 is lit everywhere at first |
| 16/1 – 8/2 | one run of sixteen, or two rows of eight side by side |
| SEQUENTIAL – RANDOM | the stages in order, or in any order |
| STAGES | how many stages are used before it goes round |
| CLOCK | the length of a stage, 1/32 to 1/4, with triplets |
| SKIP / OFF / RESET | what bus 3 does besides: its stages are left out, nothing, or its stages send the run back to the first |
| START / STOP | RUN: lit, it plays along with the transport |
| STEP | goes on one stage, while it and the transport run |
| RESET | the first stage comes next |

Below are the two outputs, A and B. Each has:

| Control | What it does |
|---|---|
| target | the synth it plays |
| GATED BY | which gate bus decides when it sounds |
| RANGE | the lowest note, and how many octaves the slider covers. It starts at C2 and 2 octaves |

A small RANGE makes the sliders easier to set. Changing RANGE keeps the notes you have, where they fit.
In 16/1 both outputs read the same slider: give A and B different gate buses and different synths for a line
that is shared between two sounds.

The two rows and the three gates can also be used as modulation sources: see [mod.md](mod.md).

**Recording.** TWO VOICES switches to two rows of eight. A note outside RANGE makes the range wider.

## The Schaltwerk

![The Schaltwerk](images/notes-schaltwerk.png)

After the Doepfer Schaltwerk: eight tracks of sixteen steps, 128 patterns and sixteen songs. It opens with a
beat on every quarter of track 1, but with every track's target OFF.

### The front

| Control | What it does |
|---|---|
| Start | from the top. It then waits for the transport, if that is stopped |
| Stop | stops. Pressed again, it also lets go of held notes |
| Cont. | goes on from where it stopped |
| Tempo | shows the tempo. Pressed again it switches MASTER TEMPO: off, each pattern brings its own tempo |
| 1-32 and A-D | the pattern: 32 in each of four banks |
| 1-2, 1-4 | links the pattern with its neighbours into a longer one |
| SA / SB, S1-S8 | the songs. Tap the lit one again to leave song mode |
| On | the track sounds, or is muted |
| Sel | the track that the cards edit |
| steps | on or off. A white frame marks the step that plays; the shaded part is the range that runs |
| Clipboard | puts the pattern aside; again brings it back. It blinks while something is in it |
| OK | carries out a tool that is blinking |

A pattern you choose while it runs blinks and waits until track 8 comes round. Track 8 is the master track: its
length decides when patterns change.

### The menus

Press a menu button for its first card, and again for the next. On a card, tap a value to pick it. Then turn
DATA by dragging up and down, or drag across the card.

| Button | What is in it |
|---|---|
| Chn Event | the synth the track plays, the channel it listens on, and what a step sends: a note, or a controller, aftertouch or pitch bend |
| Note | the track's note, and an offset for each step |
| Veloc. | the track's velocity, and a scale for each step |
| Timing | step time, gate time and a start delay |
| Run Mode | the first and last step, the direction, and octaves. A shorter range on one track makes it drift against the others |
| Effects | arpeggiator, step record, overdub, transpose, gater and chord trigger |
| Edit Mode | edit one track or several; what the On buttons do: mute, solo, all but one |
| Track Tools, Patt. Tools, Song Tools | copy, exchange and clear; for patterns and songs also STORE |
| Song Sequ. | the song's steps: a pattern, how often it repeats, or a jump |
| Remote | changing patterns and songs from MIDI |
| Sync | whether Cont. goes on or starts over |

The effects are fed with notes sent to SCHALTWERK as a MIDI destination. Gater and chord trigger cannot be used
together on one track.

**Store your work.** You edit a copy of the pattern. Use STORE in Patt. Tools before you call up another one, or
the changes are lost.

## The HIVE

![The HIVE](images/notes-hive.png)

A rhythm machine made of octagons. The outer sides of the shape are the steps, so joining octagons makes the
rhythm longer. Each octagon makes its own rhythm and plays its own sound.

| Joined octagons | Steps |
|---|---|
| one | 8 |
| two | 14 |
| three in a row | 20 |
| four in a square | 20 |

Tap beside an octagon to add one (eight at most), or tap an octagon to edit it. It flashes as it plays.

| Control along the top | What it does |
|---|---|
| +0 STEPS | adds steps to the round or takes them away, 16 either way |
| 1/16 | the length of a step |
| ODD / TWOS | how the round is divided into groups. It decides which steps are heavy |

| Control for an octagon | What it does |
|---|---|
| target | a synth, a sampler track or a drum-synth track |
| MUTE, REMOVE | silences it, or takes it away |
| HIVE / SYNC / FREE | steps with the hive, at its own note value, or at its own tempo of 20 to 400 BPM |
| ROT | turns the rhythm round, a step at a time |
| LOGIC | mixes its rhythm with those of the octagons it touches: OWN, AND, OR, XOR, NOT. It says ALONE if it touches none |
| VEL, ACC | the velocity, and how much the heavy steps stand out |
| NOTE, GATE | for a synth: which note, and how long |

The rhythm comes from one of five generators:

| Generator | What it plays |
|---|---|
| EUCLID | PULSES hits, spread as evenly as possible |
| METRIC | the heaviest steps of the metre; TOP says how many |
| INDISP | the steps the metre can least do without; TOP says how many |
| BITWISE | patterns from binary arithmetic; turn A and B until you like one |
| MODULO | steps picked by a multiplication that wraps round; try A and B |

**Try this:** one octagon on a kick with EUCLID and 3 pulses, a second joined to it on a hi-hat with EUCLID and 9,
and a third with LOGIC on XOR, playing a rim. Then turn ROT while it runs.

## The Dark Time

![The Dark Time](images/notes-darktime.png)

After the Doepfer Dark Time: two rows of eight knobs, each with two switches. Tap the upper, middle or lower
part of a switch to set it.

| Switch under each knob | What it does |
|---|---|
| Skip / Off / On | the step is left out / is a silent step / plays |
| Stop / Cont. / Jump | the row halts after this step / goes on / the row jumps here on the next clock |

| Control | What it does |
|---|---|
| Transpose 1-8, 9-16 | moves a row an octave up or down |
| Range 1V / 2V / 5V | the knobs cover one, two or five octaves |
| Quantize | Off: every semitone. Scale: minor pentatonic. On: major |
| Direction | Up, Random or Down, for each row |
| Link | 2x(1-8): two rows side by side. 1-16: one line of sixteen, played by the first row's target |
| Sync | Transport: in time with the instrument. Internal: at its own speed |
| Clock | the step's note value with Transport; the speed, 0.25 to 40 Hz, with Internal |
| Pulsewidth | how long a note lasts. Fully up, it runs into the next |
| Start/Stop | on while the red lamp is lit |
| Cont. | lets a halted row go on |
| Reset, Step | back to the first step; one step on |

Along the bottom: what each row plays, the ROOT note its knobs start from, and the VELOCITY.

**Recording.** This sets Range to 5V and switches Quantize and Transpose off, so every key can be stored. TWO
VOICES unlinks the rows.

## Tips

- Two sequencers can play the same synth. A Dark Time on the bass notes and a 1601 with few gates on the high
  ones makes one line that keeps changing.
- Different lengths are the easiest way to long variations: 16 stages against a HIVE of 14.
- A sequencer's settings are parameters like any other. An LFO can turn them, and a MIDI knob can learn them:
  see [mod.md](mod.md) and [controllers.md](controllers.md).

More: [the sequencers](../brain/sequencers.md), [recording](../brain/recording.md).
