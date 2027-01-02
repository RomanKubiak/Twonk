# POLY: the big synths

[Manual](README.md) · before: [ACID](acid.md) · next: [99€](rack99.md)

POLY is for chords, pads, keys and big sounds. There are seven synths to choose from. You can have up to four on the page, of any kind, also the same
one several times. Each has its own sequencer, and its own strip on the [mixer](mix.md).

## Starting from an empty project

An empty page says: Nothing here.

1. Tap **+ ADD** and choose a synth. VALVE, PRO-600 and DEXED always work. The others need files, see the table.
2. Play the keyboard at the bottom. With another finger you can turn the knobs at the same time.
3. Choose a sound: tap the name at the top, or the page PRESETS, PROGRAMS or VOICES.

| Synth | What it is | Notes at once | Needs files | How heavy |
|---|---|---|---|---|
| **M1** | Korg M1: samples, house pianos and organs | | yes | a quarter of a processor core |
| **VIRUS C** | Access Virus C: modern virtual analogue | 1 to 16, you choose | yes | the heaviest, up to nearly a whole core |
| **VALVE** | our own, with vacuum tubes | 2 | no | |
| **PRO-600** | six Pro-Ones, played like a Prophet-600 | 6 | no | a fifth of a core |
| **DEXED** | a DX7: FM | 16 | no | light |
| **PPG WAVE** | PPG Wave 2.3: wavetables, glassy and digital, from the early eighties | 8 | yes | light |
| **JD-990** | Roland JD-990: four layers and many effects | | yes | half a core |

The files are the memory of the original instruments. They are not part of the brain and have to be put on it once. The
pages linked at the end say which ones.

Watch the CPU card in the top bar when you add a second heavy synth. A synth that is silent for some seconds rests, and costs almost
nothing.

## The page

| Element | What it does |
|---|---|
| tabs | one for each synth here |
| **+ ADD** | the list of synths |
| **REMOVE** | takes the synth away, with its settings and its sequence. It asks once more |
| **KEYS** | the keyboard under the panel |
| **SEQUENCER** | the sequencer under the panel |

Tap the lit one of KEYS and SEQUENCER again, and the panel gets the whole page.

A MIDI keyboard plays the synth that you see.

### What the panels share

| Gesture or element | What it does |
|---|---|
| drag a knob | up or right for more |
| two quick taps on a knob | back to what the program has |
| drag the corner of an envelope | sideways the time, up and down the level |
| **TURN SOMETHING** | this field shows in large letters what you are turning |
| **LEVEL** | the volume of the synth |
| **OUT**, **VOICES**, **LOAD** | how loud it is, how many voices sound, how much it has to do |

On the M1, the VIRUS C and the JD-990 a program stays as it was made. The brain only keeps what you changed.

### The keyboard

Beside the keys are the **PITCH** wheel and the **MOD** wheel. `<` and `>` move the keyboard. The row over the keys is the same
arpeggiator as on [ACID](acid.md#the-keyboard-and-its-arpeggiator).

## M1

![The M1](images/poly-m1.png)

[![Listen: M1, Piano, Organ 2, Universe](sounds/poly-korgm1.avif)](sounds/poly-korgm1.webm)

The Korg M1 with its own system. For the house piano, organ, choirs, strings and dreamy pads.

| Element | What it does |
|---|---|
| program name | tap for the 100 programs. `<` and `>` go to the next |
| **RESET** | shown when you changed something: brings the program back |
| **OSCILLATORS** | SINGLE, DOUBLE (two sounds on top of each other) or DRUMS (a drum kit) |
| **VOICES** | POLY or MONO |
| **HOLD** | notes go on after you let go |
| **OSC 1**, **OSC 2** | chooses the one you edit |
| **LINK** | what you turn changes both |

| Page | What is on it |
|---|---|
| **SOUND** | the sample, its octave, level, and with DOUBLE the interval, DETUNE and STARTS LATER |
| **PITCH** | the pitch envelope |
| **FILTER** | CUTOFF, how far the ENVELOPE opens it, and how both follow keys and velocity |
| **AMP** | the volume and its envelope |
| **ENVELOPES** | the three side by side. The quickest page to change a sound |
| **MG** | two LFOs, one for the pitch, one for the filter |
| **CONTROL** | what aftertouch and joystick do |
| **EFFECTS** | two effects, one after the other (SERIAL) or side by side (PARALLEL). A dim one cannot be used together with the other |
| **PLAY** | the joystick, touch, and the MIDI channel |

**BOTH**, at the foot, has the value you touched last, for the two oscillators next to each other.

The M1's filter has no resonance. For squelch take another synth, or put a filter on its strip.

## VIRUS C

![The VIRUS C](images/poly-virus.png)

[![Listen: VIRUS C, a bass, a pad and a lead](sounds/poly-virusc.avif)](sounds/poly-virusc.webm)

The Access Virus C with its own system: 768 programs, from basses to wide pads.
It takes about seven seconds until it can play. That is normal.

| Element | What it does |
|---|---|
| program name | tap for the list |
| **KEYS** | POLY, four kinds of MONO, or HOLD |

| Page | What is on it |
|---|---|
| **OSC** | two main oscillators and OSC 3 with the SUB. SHAPE goes from a wave to saw to pulse; WAVE is which wave. SYNC, FM, RING MOD |
| **MIXER** | the balance of the oscillators, noise, UNISON (several voices on a key), volume, pan, GLIDE |
| **FILTER** | two filters, each LP, HP, BP or BS. ROUTING puts them in a row or side by side. SATURATION between them adds dirt |
| **ENVELOPES** | one for the filter, one for the volume |
| **LFO** | three, with their fixed targets and one more of your choice |
| **MATRIX** | connects a source, such as the wheel, with what it should move |
| **EFFECTS** | delay or reverb, CHORUS, PHASER, DISTORTION, ANALOG BOOST, EQUALIZER |
| **ARP** | its own arpeggiator, with patterns, length and swing. The clock is TWONK'S or ITS OWN |
| **PLAY** | wheels, MIDI channel, and KEYS AT ONCE |

**KEYS AT ONCE** is how many notes may sound, 6 at first. Set it lower if LOAD goes into the red. When it gets too much, the oldest note
stops.

## VALVE

![The VALVE](images/poly-valve.png)

[![Listen: VALVE, Triode Acid, Glass Lead, Old Tubes](sounds/poly-valve.avif)](sounds/poly-valve.webm)

An instrument of our own: two tube oscillators and a sub, a ring modulator, noise, a tube filter and a tube amplifier. Warm to
broken, and never quite clean. It plays two notes: with DUO the lower key has oscillator 1 and the sub, the upper one oscillator 2.

| Page | What is on it |
|---|---|
| **PRESETS** | 45 sounds in nine kinds, your own, and MORPH |
| **SOUND** | the main page: OSC 1 and 2 (from SAW to PULSE), SUB, RING, MIXER, FILTER (12 or 24 dB), VCA |
| **WARP** | folds the waves and lets the oscillators bend each other: FOLD, FM, CROSS |
| **MOTION** | what moves pitch, filter and volume: two LFOs, three envelopes, noise, the oscillators |
| **POWER** | the supply of the tubes. Turn SUPPLY down and it starves; SAG lets it give way under load; HEATERS cools the tubes |
| **TUBES** | which tube is in which socket. A tap opens the choice |
| **PLAY** | DUO or MONO, when the envelopes start, bend, touch, MIDI channel |

On **PRESETS**:

| Control | What it does |
|---|---|
| a preset | a tap sets it. Below it you read what it shows and how to play it, with up to three knobs worth turning |
| **PUT BACK** | takes back what you turned |
| **INIT** | the plain synth |
| **SAVE AS** | keeps your sound under a name |
| **MINE / FACTORY** | your sounds, or the ones it came with |
| **A**, **B**, **MORPH** | two sounds. Tap B, choose a preset, then drag MORPH from A to B |
| **SWAP** | changes A and B over |

To change the character without programming, go to TUBES. With AS DRAWN the parts around the tube stay, and you hear the difference between tubes
most. MATCHED fits them to the new tube, which is cleaner and safer.

## PRO-600

![The PRO-600](images/poly-pro600.png)

[![Listen: PRO-600, Six Hundred, String Machine, Sync Lead](sounds/poly-pro600.avif)](sounds/poly-pro600.webm)

Six voices of the [PRO-ONE](acid.md#pro-one), laid out like a Prophet-600. For brass, strings, soft pads and thick unison basses.

| Section | What it does |
|---|---|
| **OSCILLATOR A**, **B** | FREQ, PULSE WIDTH, and waves that can be on together. A has SYNC. B has FINE, LO FREQ and NO KEYS |
| **MIXER** | from A to B. In the middle both are full |
| **FILTER** | CUTOFF, RESONANCE, ENV AMT, its envelope, and how it follows the KEYBOARD: OFF, HALF, FULL |
| **AMPLIFIER** | the envelope of the volume, to turn or to drag |
| **POLY-MOD** | in each voice the filter envelope and OSC B move FREQ A, PW A or the FILTER. For bells, growls, sync sweeps |
| **LFO-MOD** | one LFO for all. INITIAL AMT is always there, the MOD wheel adds to it |
| **GLIDE** | the glide between notes |
| **VOICES** | POLY. UNISON: all six on one key. CHORD: a chord from one key |
| **ARPEGGIATE** | UP, UP-DN, ASSIGN (in the order you played) |

**Programs.** There are a hundred, 00 to 99; the first sixty have factory sounds. Tap two digits to load one, or use the page **PROGRAMS**. To save, tap **RECORD**, then two
digits. Over a sound of your own it asks for the number again. ERASE brings the factory sound back.

**A chord of your own.** Hold it in POLY, go to **MORE**, and tap TAKE THE KEYS HELD. Then switch to CHORD.

MORE also has the settings of the voices, the arpeggiator, touch and wheels. **SPREAD** there makes the six voices differ as in an old
instrument. At 0 they are all the same.

## DEXED

![The DEXED](images/poly-dexed.png)

[![Listen: DEXED, electric piano, brass, steel drum](sounds/poly-dexed.avif)](sounds/poly-dexed.webm)

A Yamaha DX7 with a panel for a finger. For electric pianos, bells, basses and glassy pads. It brings 1056 voices.

FM in two lines: six operators each make a sine. Those marked **HEARD** are what you hear, those marked **BENDS** change the tone of others: turn up a
BENDS for a brighter, harder sound.

| Page | What is on it |
|---|---|
| **PLAY** | the operators as a picture (tap one to open it), their levels as faders, and the controls over every voice |
| **OPERATOR** | one operator: its envelope, how its level goes along the keyboard, its tuning. COPY and PASTE carry it to another |
| **LFO** | the LFO, how far it reaches each operator, the pitch envelope |
| **VOICES** | the cartridges with their voices, and MINE |
| **SETUP** | the engine, the keys, and what wheel, aftertouch, breath and foot move |

| On PLAY | What it does |
|---|---|
| **ALGORITHM** | how the operators are connected. Tap for all 32 |
| **BRIGHT** | all the BENDS at once. The first knob to try |
| **ATTACK**, **DECAY**, **RELEASE** | all operators at once, over whichever voice |
| **FEEDBACK** | from a sine towards noise |
| **CUTOFF**, **RESONANCE** | a low-pass filter that a DX7 does not have. OPEN: it is out of the way |
| **WIDTH** | spreads the notes from left to right |
| **UNISON**, **DETUNE** | two to four voices a key, and how far they are apart |
| **GLIDE** | the glide |
| **KEYS** | POLY or MONO |
| **KEEP** | saves the sound under MINE |

A knob that is dim is as the voice has it. One you turned is lit. If you have DX7 cartridges as files, they can be put on the brain and are then
under VOICES, see its technical page.

## PPG WAVE

![The PPG WAVE](images/poly-ppg.png)

[![Listen: PPG WAVE, programs 43, 76, 20](sounds/poly-ppg.avif)](sounds/poly-ppg.webm)

The PPG Wave 2.3, with its original software inside. Its sound is a *wavetable*: 64 waves in a row. An envelope walks through them while you hold a
key, so the tone keeps changing. For glassy pads, hard digital basses, bells and choirs.

On the left is the wavetable, with the first wave in front. When you play, the blue and the pink line show where each voice is.
**Drag up or down in it** to choose the wave a note starts from. **-** and **+** at the top change the table. Under it are the two waves that sound now.

| Page | What is there |
|---|---|
| **PANEL** | three envelopes to drag, and the knobs. ENV 1 moves the waves and the filter, ENV 2 the loudness, ENV 3 the pitch and the sub waves |
| **DIGITAL** | what moves what: tap a field to switch it on. Under it, how much the key and the bender do |
| **TUNING** | KEYB MODE, DETUNE, the pitch of each voice, OCTAVE, TUNE, STEREO |
| **PROGRAMS** | the 100 factory sounds |
| **PLAY** | bender, wheel, touch, MIDI channel, and a keyboard |

Good to know:

- The sounds have only numbers. The word says how they speak: PLUCK dies away, SWELL comes slowly, HELD stays, KEY is between. **T** is the
  wavetable, and a **+** says that one key plays several voices.
- TOUCH sounds (51 and 53) are silent until you press into the key. Without such a keyboard turn up TOUCH on the page PLAY.
- **KEYB MODE**: POLY 8X1 plays eight notes. MONO 1X8 puts all eight voices on one key. Give them different SEMITONES and some DETUNE for a huge sound.
- **SUB WAVES**: OFFSET lets the second oscillator run ahead of the first, DIRECT holds it still, ENV 3 moves it, OFF silences it.
- **MHZ** on TUNING: 1.5 is the original. 3 and 6 make fast envelopes smoother.
- A new program takes a moment: it computes its waves.

## JD-990

![The JD-990](images/poly-jd990.png)

[![Listen: JD-990, Fantasia 990, Slow Sync Lead, Killer Pad](sounds/poly-jd990.avif)](sounds/poly-jd990.webm)

The Roland JD-990 with its own system: 192 programs. Up to four tones on top of each other, each with a wave, a filter and three envelopes. For
wide, moving, layered sounds.

| Element | What it does |
|---|---|
| program name | tap for the list |
| **A**, **B**, **C**, **D** | the four tones. Tap one to edit it; **ON** switches it |
| **LINK** | what you turn changes all four |
| **ANALOG OUT** | the colour of the original's output |
| **PALETTE** | the value you touched last, for the four tones side by side |
| **195 OF 195 WAVES** | how many of its waves are there. With other files it may be fewer, and some tones are silent |

| Page | What is on it |
|---|---|
| **WAVE** | the waves by name, and how two tones work on each other |
| **PITCH**, **FILTER**, **AMP** | each with its envelope. In FILTER drag the curve: sideways the cutoff, up the resonance |
| **ENVELOPES** | all three side by side. The other tones are thin lines behind |
| **LFO**, **CONTROL** | two LFOs; what the wheel and the like move |
| **KEYS** | which keys and velocities each tone answers to: for splits and layers |
| **PATCH** | glide, solo, bend, equaliser |
| **FX A**, **FX B** | the two groups of effects. The arrows change their order, a tap on a name switches one |
| **PLAY** | wheels and MIDI channel |

To thin out a busy program, switch tones off one by one. It breaks up for a moment when you change the program, so do that between two parts.

The JD-990 can also be an effect on a mixer strip, see [inserts](inserts.md).

## The sequencer

![The keyboard and the sequencer under a POLY synth](images/poly-seq.png)

Each synth has one. It has four lanes, so chords of up to four notes, and up to 64 steps. A note is a bar as long as it sounds.
**FULL** gives it the whole page.

### Writing chords

1. Tap **SEQUENCER**. **WRITE** must be lit.
2. Tap the number of a step, or drag along the numbers for longer notes.
3. Play the keys below. They sound, and stand on the step. Tap a key again to take it out.
4. With **NEXT** lit it goes on by itself when you let go of the keys. So you write chord after chord.
5. Tap **PLAY** so that it is lit, then play in the top bar.

| Control | What it does |
|---|---|
| **WRITE / LISTEN** | LISTEN: the keys only play |
| a bar's end | drag for longer or shorter |
| a bar's middle | drag for earlier or later |
| **LINK** | lit: both do it to all notes that start together |
| **LASTS** `-` `+` | the length of the chosen steps, without dragging |
| **ONE KEY** `<` `>` | MAJOR, MINOR, SEVENTH and more: one key writes the whole chord. **INV** turns it over |
| **VEL** | how hard |
| **-12**, **-1**, **+1**, **+12** | transposes the chosen steps |
| **DELETE**, **COPY**, **PASTE** | the chosen steps. PASTE moves on, so you can paste again and again |
| **X2** | doubles the pattern. Then change the second half |
| **CLEAR** | empties it. Tap twice |
| **UNDO** | takes back the last 32 changes, one by one |

### Playing

| Control | What it does |
|---|---|
| **PLAY** | lit: it plays |
| **TRANSPORT / ALWAYS** | with the transport only, or also while that stands |
| **1/16** `<` `>` | how long a step is |
| **32 STEPS** `-` `+` | the length. A tap on the number goes to 16, 32, 48, 64 |
| **SEE 16**, **1 OF 2**, **FOLLOW** | how many steps you see, which ones, and whether they go along with the music |
| **FORWARD** `<` `>` | FORWARD, BACK, PINGPONG, RANDOM |
| **GATE** | how much of its last step a note sounds. FULL: right up to the next |

With FULL there is also the row to record a MIDI keyboard, as on [ACID](acid.md#recording-from-a-midi-keyboard).

## Tips

- Set the step to 1/4 for slow chords: 16 steps are then four bars.
- For chords longer or more complex than four notes, use the piano roll in [NOTES](roll.md), with the synth as its target.
- A light synth and a good reverb often do the work of a heavy one.
- The LFOs of the brain can move many of these knobs too, see [MOD](mod.md). On the M1, the VIRUS C and the JD-990 fast movements come in steps.

More: [the sequencer](../brain/sequencers.md) · [arpeggiator](../brain/arp.md) · [M1](../brain/cells/korgm1.md) ·
[VIRUS C](../brain/cells/virusc.md) · [VALVE](../brain/cells/valve.md) · [PRO-600](../brain/cells/pro600.md) ·
[DEXED](../brain/cells/dexed.md) · [PPG WAVE](../brain/cells/ppg.md) · [JD-990](../brain/cells/jd990.md)
