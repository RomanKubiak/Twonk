# CHIP: sound chips

The CHIP page has eight slots, and each holds one sound chip from an old computer, console, keyboard or arcade
machine. Every slot is a synth of its own with a strip on the [mixer](mix.md). Use them for bleeps, thin
basses, glassy FM keys, and voices that talk.

![The CHIP page](images/chip.png)

## Quick start

1. Tap one of the SLOTS, 1 to 8. A slot lights while it sounds.
2. Choose a chip. Its first preset is loaded with it.
3. Play the keys at the bottom.
4. Choose another preset, or change the knobs.

To play a slot from elsewhere, choose CHIP 1 to 8 as the target of a sequencer, or CHIP as the MIDI output, with
the slot's number as the channel.

## The chips

[![Listen: OPL3, Brass, Bell](sounds/chip-opl3.avif)](sounds/chip-opl3.webm)

[![Listen: OPM, E.Piano, Bass](sounds/chip-opm.avif)](sounds/chip-opm.webm)

[![Listen: OPN2, Bass, Brass](sounds/chip-opn2.avif)](sounds/chip-opn2.webm)

[![Listen: OPZ, Bell, Organ](sounds/chip-opz.avif)](sounds/chip-opz.webm)

[![Listen: SID 6581, Pwm Lead, Arp Chord, Acid Bass](sounds/chip-sid6581.avif)](sounds/chip-sid6581.webm)

[![Listen: AY-3-8910, Buzz Bass, Arp Lead](sounds/chip-ay.avif)](sounds/chip-ay.webm)

[![Listen: SN76489, Pluck](sounds/chip-sn76489.avif)](sounds/chip-sn76489.webm)

[![Listen: NES 2A03, Thin Lead, Tri Bass](sounds/chip-nes.avif)](sounds/chip-nes.webm)

[![Listen: GAME BOY, Pulse+Wave, Wave Bass](sounds/chip-gameboy.avif)](sounds/chip-gameboy.webm)

[![Listen: POKEY, Pure 16 Bit, Grit 8 Bit](sounds/chip-pokey.avif)](sounds/chip-pokey.webm)

[![Listen: SCC, Organ, Brass](sounds/chip-scc.avif)](sounds/chip-scc.webm)

[![Listen: CZ, Strings 1+1', Reso Bass, Ring Bell](sounds/chip-cz.avif)](sounds/chip-cz.webm)

[![Listen: MT-65, Elec Organ, Mandolin, Vibraphone](sounds/chip-mt65.avif)](sounds/chip-mt65.webm)

[![Listen: ESQ-1, a program of its own](sounds/chip-esq1.avif)](sounds/chip-esq1.webm)

[![Listen: SP0256-AL2, Word Per Key](sounds/chip-sp0256.avif)](sounds/chip-sp0256.webm)

**FM chips** make sound with sines that bend each other. They are good for bells, electric pianos, hard basses
and brass.

| Chip | Known from | Voices |
|---|---|---|
| OPL3 | Sound Blaster cards | 18 |
| OPLL | the YM2413: fifteen fixed instruments and one of your own | 9 |
| OPM | the DX21 and the X68000 | 8 |
| OPN2 | the Mega Drive | 6 |
| OPZ | the TX81Z and the DX11, with eight waveforms | 8 |
| OPQ | the PSR-60 and PSR-70 | 8 |

**Computer and console chips** are simple and direct.

| Chip | Known from | Character |
|---|---|---|
| SID 6581 | Commodore 64 | three voices and a rough, dark filter |
| SID 8580 | the later Commodore 64C | the same with a cleaner filter |
| AY-3-8910 | Amstrad CPC, ZX Spectrum, Atari ST | square waves, noise, a buzzing envelope |
| SN76489 | Master System, BBC Micro | square waves and noise |
| NES 2A03 | the NES | two pulses, a triangle, noise |
| GAME BOY | the Game Boy | two pulses, a small wavetable, noise |
| POKEY | Atari computers | gritty distortions |
| SCC | Konami's MSX games | five wavetable voices |

**Keyboards.**

| Chip | Known from | Character |
|---|---|---|
| CZ | the CZ-101 | phase distortion: 8 voices, or 4 doubled ones |
| MT-65 | a home keyboard | 8 voices of soft organs and plucks |
| ESQ-1 | the whole ESQ-1, running its own software | digital waves into filters, 8 voices |

**Speech chips.** Each note says a word.

| Chip | What it says |
|---|---|
| SP0256-AL2 | words from a list |
| VOTRAX SC-01 | words, in another voice |
| TMS5220 | phrases from the pinball machine Zankor, in English or Italian |

The ESQ-1 and the speech chips need files with the original machine's memory. If they are not on your instrument,
those chips stay silent.

## The FM editors

An FM voice is made of operators. A carrier is heard; a modulator changes the tone of the one after it.

| Control | What it does |
|---|---|
| ALGORITHM | how the four operators are connected |
| FEEDBACK | roughens the first operator, up to noise |
| MULT | the operator's pitch as a multiple of the note. Whole numbers are in tune, odd mixes ring like bells |
| LEVEL | how strong it is. **0 is the loudest**, larger is quieter, as on the real chips |
| AR, D1R, D2R, RR | attack, two decays and release speeds; D1L is the level where the second decay takes over. On some chips they are DR, SR and SL |
| KEY SCL | higher notes have shorter envelopes |
| DETUNE, DT2 | small and large detuning |
| LFO RATE, LFO WAVE, PM / AM | vibrato and tremolo |
| WAVE (OPZ, OPL3) | the operator's waveform |

The OPL3 has just two operators, MODULATOR and CARRIER, and CONNECT chooses FM or both side by side (AM). The OPLL has an
INSTRUMENT to choose, a VOLUME, and CUSTOM settings for its own instrument.

To brighten a sound, turn a modulator's LEVEL towards 0. To shorten it, raise a carrier's decay.

## The console chips' editors

These share VOLUME, VIB RATE and VIB DEPTH for vibrato, and ATTACK, DECAY, SUSTAIN and RELEASE. Each adds what its chip
can do:

| Chip | Controls of its own |
|---|---|
| AY-3-8910 | MIXER: tone, noise or both. HW ENVELOPE: the buzzing hardware envelope, and ENV OCTAVE. STEREO: MONO or ABC, a channel left, middle and right |
| SN76489 | MODE: tone, white noise or periodic noise |
| NES 2A03 | MODE: which of its channels play. DUTY: how thin the pulse is. NOISE: long or short |
| GAME BOY | MODE, DUTY, its stepped envelope, the WAVE and its level, and two kinds of noise |
| POKEY | DISTORTION, and RESOLUTION: more voices, or fewer that are better in tune |
| SCC | WAVE, and another wave for voices 4 and 5 |

## The SID editor

The three voices are set apart: choose VOICE 1, 2 or 3 first.

| Tab | What is in it |
|---|---|
| VOICE | waveforms, PULSE WIDTH, tuning, GLIDE and the envelope. SYNC and RING make harsh and bell-like tones from two voices |
| WAVETABLE | up to eight steps that run through waveforms, pulse widths and pitches at RATE. This is how one voice plays a chord or a drum |
| MODULATION | an LFO for the pitch and one for the pulse width, each with shape, rate, depth and delay |
| GLOBAL | the filter: which voices go through it, low, band or high pass, CUTOFF, RESONANCE and its movement. POLY or UNISON |

ARP CHORD, C64 DRUM and PWM LEAD are good presets to take apart.

## The CZ editor

| Control | What it does |
|---|---|
| LINE SELECT | one line, the other, or both. Two lines sound fuller but halve the voices |
| RING, NOISE | need two lines |
| DETUNE | sets the second line against the first |
| DCO, DCW, DCA | pitch, brightness and volume, for each line |
| WAVE FORM | two of eight waves, played in turn |
| KEY FOLLOW | how the note changes brightness and volume |
| ENV | an envelope of eight steps. Drag a point up or down for its level, sideways for its speed. SUS marks where it holds, END where it stops |

DCW takes the place of a filter: its envelope is the one that makes the sound open and close.

## The MT-65

You mix two waves, A and B. CYCLES, MIRROR and INVERT change their shape. ATTACK, DECAY, D2 SLOW and ENV SPEED
set the volume; A FADES IN and B FADES OUT move from one wave to the other. MANDOLIN repeats the note, and there are SUSTAIN
and REVERB.

## The ESQ-1

| View | What it is |
|---|---|
| PANEL | the machine's own front: the display with its soft keys, the DATA slider and the page buttons. It works as the real one does |
| EDITOR | the same sound as faders: three oscillators, filter, amplifier, four envelopes, three LFOs |
| BANKS | sounds from files. Tap a bank to load it into the machine, then tap a sound to play it |

## The speech chips

| Control | What it does |
|---|---|
| WORD or PHRASE | what is said |
| NOTES PICK | FIXED: always this word. BY NOTE: each key another word. NEXT: the next word each time |
| PITCH TRACK | how far the voice follows the keys |
| TUNE | the voice up or down, 12 semitones |

Set NOTES PICK to BY NOTE and play it from the [piano roll](roll.md) to put words where you want them.

## The keys and the arpeggiator

Two octaves of keys; < and > move them. The strip above them is the same on every keyboard of the instrument.

| Control | What it does |
|---|---|
| ARP | plays the held notes one after the other |
| LATCH | a key stays down until it is touched again |
| SYNC / FREE | in time with the transport, or at a speed of its own, 0.1 to 30 Hz |
| step | the length of a note, 4/1 to 1/64T |
| UP … | the order: UP, DOWN, UP-DN, DN-UP, CONVERGE, DIVERGE, THIRDS, PEDAL, WALK, RANDOM, PLAYED |
| SCALE | OFF plays the notes you hold. A scale runs up from the lowest key |
| OCT | over 1 to 4 octaves |

The settings are saved with the session. The notes left latched are not.

## GAME SFX

![GAME SFX, the sounds of NEON SIEGE](images/chip-game.png)

GAME SFX, beside the slots, holds the nine sounds of the game NEON SIEGE. They are also a small effects machine that you
can play by hand: touch a pad to hear it and to edit it.

| Pad | When the game plays it |
|---|---|
| LAUNCH, BLAST | you fire; it explodes |
| INCOMING, SPLIT | something comes down; it breaks into several |
| CITY LOST | a city is hit |
| WAVE, BONUS | a new wave; points at its end |
| EMPTY | there is nothing left to fire |
| GAME OVER | the end |

| Knob | What it does |
|---|---|
| WAVE | sine, square, saw, triangle or noise |
| PITCH, SWEEP | where it starts, and how far it slides |
| TIME, ATTACK, DECAY | how long it is, and how it comes and goes |
| NOISE, TONE | adds noise; bright or dull |
| CRUSH | makes it coarse |
| WARBLE, REPEAT | wobbles it; plays it several times |
| LEVEL | its volume |

You hear a change when you let go of the knob. The graph shows the pitch and the level over time. TEST plays the
sound again and RESET brings back the original.

The sounds have a mixer strip called GAME, which shows up once one has played. Put effects on it, or grab it on the
[LOOP](loop.md) page.

## NEON SIEGE

NEON SIEGE is an arcade game that runs on the screen of the eyes, the separate visual unit with its own touch
screen. On the [VJ](vj.md) page, choose *neon siege* in the list of shaders, and play it with your fingers on
that screen. 

- Things fall on six cities. Touch the sky to fire there; the blast takes out whatever flies into it.
- Three batteries have ten rounds each per wave, seven with HARDCORE.
- A blast that sets off others is worth more. What is left at the end of a wave, rounds and cities, gives a bonus.
- Every 10 000 points a lost city is rebuilt.
- From wave 2 some split, from wave 3 there are bombers, and from wave 5 some swerve.

On the title you can switch on changes, which also change the points:

| Change | What it does | Points |
|---|---|---|
| BIG BLAST | larger explosions | x 0.75 |
| RAPID FIRE | faster shots | x 0.75 |
| SLOW SKY | everything falls more slowly | x 0.5 |
| HARDCORE | fewer rounds, and harder | x 2 |
| IN KEY | the blasts are notes of a scale | no change |

START begins and AGAIN starts over; PAUSE and QUIT are there while you play. The best score is not kept when the unit is
switched off. Left alone, the title plays a silent demo after a while. While the game runs, that screen does not play the [XY pad](mod.md#the-xy-pad).

The VJ page's effects work on the game's picture too, and with IN KEY it can be part of a set: GAME on a mixer strip,
a delay on it, and somebody defending six cities in time.

## Tips

- Chips are thin on purpose. Two slots with the same notes an octave apart, panned left and right, fill a mix.
- The slot's strip takes insert effects: see [inserts.md](inserts.md).
- Fast arpeggios on a SID or an AY, at 1/32 or 1/64, are the sound of game music. Hold a chord and switch ARP on.

More: [the arpeggiator](../brain/arp.md), [the eyes](../eyes/c2.md).
