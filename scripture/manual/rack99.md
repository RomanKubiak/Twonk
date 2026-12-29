# 99€: the modular rack

[Manual](README.md) · before: [POLY](poly.md) · next: [NOTES](notes.md)

The 99€ page is a modular synthesizer. You put modules side by side and connect them with cables. A cable carries
sound, a control voltage, a gate, a trigger or a clock, and any output goes into any input. Use it for sounds the other
pages do not have, as an effect for a mixer strip, or to send notes to other instruments.

The rack is part of the project: a session keeps its modules, cables and knobs.

## Starting from an empty project

An empty project has no rack. The page then shows one button, **SWITCH THE RACK ON**.

![The 99€ page before there is a module](images/rack99-empty.png)

1. Tap **SWITCH THE RACK ON**. The rack is there, with nothing in it.
2. Tap **PATCHES** and choose **MONO SYNTH**.
3. Tap **KEYS** and play.

For a patch that sounds without playing, choose one whose line says NOTHING NEEDED, for example DRONE or BUBBLES.

## The bar at the top

| Control | What it does |
|---|---|
| **+ MODULE** | the list of modules. A tap puts one at the end of the last row, or in a new row when that one is full |
| **PATCHES** | the ready-made patches and your own |
| **KEYS** | opens a keyboard at the foot of the page. It plays MIDI channel 1 of the rack. Tap again to close it |
| **CABLES** | dims the cables, to reach the knobs under them |
| **ZOOM** | goes through 1X (a row fills the page), 1.5X, 2X and 0.5X (two rows in sight) |
| the long field | tells you what to do next, or what the patch needs |
| **POWER OFF** | takes the rack away with its patch. It asks once more: SURE? Save the patch first if you want it back |

If more fits in the rack than on the screen, scroll with the bars at the right and at the foot, or drag an empty part of
a panel.

## Patches

![The list of patches](images/rack99-patches.png)

[![Listen: ACID BOX, a saw, a filter, an envelope and their cables](sounds/rack99-acid.avif)](sounds/rack99-acid.webm)

[![Listen: STRING IN A HALL, noise in a bucket brigade, and a reverb](sounds/rack99-string.avif)](sounds/rack99-string.webm)

[![Listen: A BUG IN THE ROOM, a woggle bug wanders about, nobody plays](sounds/rack99-bug.avif)](sounds/rack99-bug.webm)

A patch replaces the whole rack. Two things stay, because they belong to the project: which mixer strips the rack
listens to, and where CV > MIDI sends its notes.

The line under each name says what the patch needs:

| It says | What to do |
|---|---|
| NOTHING NEEDED | it plays by itself |
| PRESS PLAY | it follows the transport |
| PLAY IT: 99€ 1 | open KEYS, or choose 99€ 1 as the target of a sequencer on [NOTES](notes.md) |
| A STRIP TO IN A, SEND A STRIP TO 99€ A | it is an effect: choose a mixer strip at IN A of the AUDIO I/O module |

**SAVE THIS ONE** keeps the rack as it is under a name of yours. Your patches are in the same list, each with **ERASE**.
**CLEAR THE RACK** takes everything out. Both ERASE and CLEAR THE RACK ask before they do it.

| Kind | Patches |
|---|---|
| To play | FM VOICE, CHIMES, BASS DRUM, MONO SYNTH, ACID BOX, SYNC LEAD, SCREAMING 35, PLUCKED STRING, DIRTY ECHO, STRING IN A HALL, VACTROL BONGOS, THE BORG SCREAM |
| By themselves | GEIGER COUNTER, TWO BOXES, DRONE, BUBBLES, LISSAJOUS, JAR OF ORE, TEN STEPS, A BUG IN THE ROOM, SUBURBAN LINE, ROUND THE CLOCK, CHANCE IN TUNE |
| With the transport | CLOCKWORK |
| Effects for a strip | FREQUENCY SHIFTER, RING MODULATOR, ONE LINE OF THE SPECTRUM, BOXCAR, BBD FLANGER, SHIMMER |

## Modules and cables

![The rack with the MONO SYNTH patch](images/rack99.png)

### Moving modules

| To | Do this |
|---|---|
| move a module | drag it by its bar. A white line shows where it will go. Below the last row it starts a new one |
| move it one place | `<` and `>` on its bar |
| take it out | tap its **X** twice |

There can be four rows.

### Cables

| To | Do this |
|---|---|
| connect | drag from one jack to another, from either end. Or tap one jack, then the other |
| move a cable | pull it out of the input and let it go on another input |
| unplug | pull it out of the input and let it go anywhere else. Or tap the input and choose **UNPLUG** |

An input takes one cable. An output can feed as many as you like. To bring several signals into one input, put a MIXER
in between.

The colour of a cable tells you what its output is meant for. It is only a hint.

| Colour | Meant for |
|---|---|
| pink | sound |
| blue | control voltage (CV) |
| yellow | gate: on for as long as a key is down |
| orange | trigger: a short pulse |
| green | clock |

A cable gets brighter with its voltage. An output's jack turns red for a positive voltage and blue for a negative one,
so you can see where something moves.

### Knobs

Drag a knob up or to the right for more, down or to the left for less. Two quick taps put it back where it began.
Fields with a name and a value, such as RANGE on the VCO, step through their choices or open a list.

### Voltages worth knowing

| Signal | Volts |
|---|---|
| sound | about -5 to +5 |
| an envelope, a velocity | 0 to 10 |
| pitch | 1 volt an octave; 0 volts is C2 |
| a trigger or a clock | counts once it rises past 1 or 2 volts, by module |

## The modules

There is a fixed number of each. The number is in the second column.

### In and out

| Module | | What it is for |
|---|---|---|
| **AUDIO I/O** | 1 | the way in from the mixer and out to it |
| **MIDI > CV** | 2 | turns notes into pitch, gate and velocity; also gives the transport's clock |
| **CV > MIDI** | 1 | plays other instruments from the rack |
| **MULT** | 4 | one signal to three outputs, twice. With nothing in IN B, IN A goes to all six |
| **SCOPE** | 2 | draws what is in a cable, two channels |

**AUDIO I/O.** Under FROM THE MIXER, IN A to D each listen to a mixer strip that you pick. Under TO THE MIXER, OUT 1 to 4
are stereo. While a cable is in one, it has a strip of its own on [MIX](mix.md): 99€ OUT 1 and so on. One cable alone feeds
both sides. Every input and output has a gain. DC lets a steady voltage through, AC keeps it back: leave it at AC for sound.

**MIDI > CV.** MODE decides how notes are shared out:

| MODE | What you get |
|---|---|
| POLY 4 | four voices in turn. A fifth note takes the oldest |
| MONO X4 | four channels, a voice each |
| POLY 2+2 | two channels, two voices each |
| UNISON | all four outputs on the last key. The one for a mono synth |
| DRUMS | four notes, each a trigger on its own gate |
| CTRL | four controllers as voltages |

CLOCK, RESET and RUN follow the brain's transport; the CLOCK field sets the note length. On the NOTES page the targets
99€ 1 to 4 are channels 1 to 4. A keyboard gets here through ROUTING, where 99€ is a destination.

**CV > MIDI.** A gate plays the voltage beside it as a note. PLAYS chooses the instrument. Set SENDS to CTRL to send the
four voltages as controllers instead.

### A subtractive synth

| Module | | What it is for |
|---|---|---|
| **VCO** | 3 | oscillator with SAW, PULSE, TRI, SINE and a SUB an octave down; FM, pulse width, sync |
| **CLASSIC VCO** | 2 | oscillator with an envelope and an amplifier built in: a gate alone makes a note |
| **WAVEFORM CITY** | 2 | the same, with 256 waveforms in 16 banks to sweep through or to bend another sound with |
| **VCF** | 2 | low-pass, band-pass and high-pass filter. It sings at high RESONANCE, in tune with V/OCT |
| **FILTERS** | 2 | six other filters to pick at MODEL: two Moog ladders, a diode ladder, Korg 35 low- and high-pass, Oberheim |
| **OMNI FILTER** | 2 | a filter that goes from low-pass to high-pass by a voltage; also a phaser |
| **BORG FILTERS** | 2 | two filters that open and close softly, good for plucked and struck sounds; an LFO for each |
| **ADSR** | 3 | envelope from a gate |
| **ENVELATOR** | 2 | two envelopes of a rise and a fall. They can repeat, and so be LFOs |
| **LFO** | 2 | slow waves, sample and hold, noise. FAST takes it into the range of notes |
| **VCA** | 3 | an amplifier that a voltage opens |
| **MIXER** | 2 | four into one, for sound or voltages |
| **MIXOLATOR** | 2 | mixes, pans, crossfades or ring-modulates, twice |

### Sequencers and chance

| Module | | What it is for |
|---|---|---|
| **BABY 10** | 1 | ten steps, one knob each. It runs by itself, or from a cable in CLOCK |
| **SEQUANTIZER** | 2 | eight steps, in volts or in semitones, with slide and eight orders to play them in |
| **JAG** | 2 | a joystick. Around it are eight points that give a voltage as it comes near |
| **WOGGLE BUG** | 2 | random voltages: stepped, smooth, and one that swings after each step |
| **DECAY** | 2 | chance from a model of a radioactive sample and a Geiger tube: clicks, voltages, patterns |

### Effects and odd ones

| Module | | What it is for |
|---|---|---|
| **BBD** | 2 | bucket-brigade delay: flanger, dirty echo, plucked strings |
| **FV-1** | 2 | 16 effects of a pedal chip: reverbs, echo, flanger, pitch shifter and more. Tap the display for the list |
| **COLLIDE 4** | 2 | filter, oscillator and detector in one: frequency shifting, ring modulation, ringing percussion |
| **BXR** | 2 | arithmetic on two signals: add, subtract, multiply, divide, then distort |

## Patching a voice from nothing

This is the shortest synth that works.

1. **+ MODULE**: add MIDI > CV, VCO, VCF, ADSR, VCA and AUDIO I/O.
2. On MIDI > CV set MODE to UNISON.
3. CV1 to the VCO's V/OCT. GATE1 to the ADSR's GATE.
4. SAW to the VCF's IN. LP 24 to the VCA's IN.
5. ENV to the VCA's CV, and also to the VCF's FM 1. Turn up FM 1.
6. The VCA's OUT to OUT 1 of AUDIO I/O.
7. Open **KEYS** and play. Then turn CUTOFF and RESONANCE.

## Using the rack as an effect

1. Add AUDIO I/O and, say, a BBD.
2. At IN A pick the strip you want to hear through it.
3. IN A to the BBD's IN, and its MIX output to OUT 1.
4. On [MIX](mix.md) balance the strip against 99€ OUT 1. The rack hears the strip after its inserts but before its fader,
   so you can pull the strip down and keep only the effect.

## Modules of your own

You can add a module without changing the instrument itself. A module is a folder with a small program for its sound,
and a drawing of its panel if you want one. You put the folder on the brain over the network, then take it from
**+ MODULE > FROM A FOLDER**. When you change the file, the module changes while it plays. Three examples come with the
rack: FOLD, EUCLID and STRIKES.

The guide, with a first module in a few lines: [A module that is a folder](../brain/cells/modular-folder.md).

The FAUST sign at the top right of a module means that its sound can be replaced by a file of your own in the same way.
The FV-1 also takes programs written for that chip. Both are described in the [rack's technical page](../brain/cells/modular.md).

## Tips

- Nothing to hear? Look for a cable in AUDIO I/O, then at the strip 99€ OUT 1 on MIX. Follow the cables back: a dim cable carries
  nothing.
- Put a SCOPE on a cable that you do not understand.
- The sound that comes in from the mixer is a tiny moment late. That is not heard on its own, but it can thin out a sound
  that you mix with the original.
- For random notes that stay in a scale, look at the patch CHANCE IN TUNE: a WOGGLE BUG goes through the scales in BANK 15
  of a WAVEFORM CITY. WAVE chooses the scale.

More: [the rack in detail, every module](../brain/cells/modular.md) · [a module that is a folder](../brain/cells/modular-folder.md) ·
[writing a module](../brain/cells/modular-module.md) · [routing](../brain/routing.md)
