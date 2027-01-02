# ACID: basslines and mono synths

[Manual](README.md) · before: [DRUMS](drums.md) · next: [POLY](poly.md)

ACID is for one note at a time: basslines, leads, squelches. Four TB-303s are always here. You can add an MC-202 and seven kinds of
other synth, up to four of each. Every one has its own sequencer and its own strip on the [mixer](mix.md).

![Four 303s, each with its own pattern](images/acid.png)

## Starting from an empty project

After EMPTY the four 303s are there, but switched off and without a pattern.

1. On the panel of 303-1 tap **POWER**. Its lamp lights.
2. Tap a key on the small keyboard: the note goes into step 1, and step 2 is next. Tap more keys.
3. Press play in the top bar.
4. Turn **CUTOFF**, **RESO** and **ENV MOD** while it plays.

If you would rather not write a line, tap **RANDOM**, then **APPLY**.

## The tabs

| Element | What it does |
|---|---|
| **303 x4** | the instruments that are always there |
| **+ ADD** | the list of synths to add. One you add is switched on at once |
| lamp on an added synth's tab | lit: it is on |
| **REMOVE** | takes the added synth away with all its settings. It asks once more |
| **KEYS**, **SEQUENCER** | what is under an added synth: a keyboard or its step sequencer |

A synth that is switched off costs no computing time. Switch off or remove what you do not use.

## The 303s

[![Listen: TB-303, a pattern while CUTOFF and ENV MOD turn](sounds/acid-303.avif)](sounds/acid-303.webm)

### The head of a panel

| Control | What it does |
|---|---|
| **303-1** FOCUS | shows this one alone, larger. The row above it then goes to the others, or back to **ALL FOUR**. All four keep playing |
| **PURE** | the TB-303 as Roland made it |
| **DEVILFISH** | the same with the controls of the Devil Fish modification |
| **MODDEDOUT** | the TD-3-MO: those controls, plus LEVEL, SUB OSC and a WAVE switch that can be OFF |
| **MIDI OUT**, **CH** | also sends the line to another instrument |
| **LOOK** | a light or a dark panel. The sound stays the same |
| **MUTE** | silences it. The sequencer runs on |
| **POWER** | on or off |
| **RUN** | lit while its sequencer runs. It starts and stops with the transport |

### The sound

| Control | What it does |
|---|---|
| **TUNING** | the pitch of the whole instrument, 400 to 480 Hz for the A |
| **CUTOFF** | how bright it is |
| **RESO** | stresses the cutoff: the squelch |
| **ENV MOD** (ENVELOPE on the MODDEDOUT) | how far each note opens the filter |
| **DECAY** | how fast the filter closes again |
| **ACCENT** | how much an accented step stands out, in level and in brightness |
| **WAVEFORM** | saw or square |
| **VOLUME**, **LEVEL**, **PAN** | the instrument's own volume, then its level and place in the mix |
| **SHUFFLE** | delays every second step, up to a triplet feel |

DEVILFISH and MODDEDOUT have more:

| Control | What it does |
|---|---|
| **DRIVE** | distortion after the filter |
| **N. DECAY** | how fast the filter closes on normal notes. DECAY is then how fast the volume fades |
| **A. DECAY** | the same on accented notes. Short for a snap |
| **TRACKING** | the cutoff follows the note, so high notes stay bright |
| **SOFT ATK** | a softer start of normal notes |
| **SLIDE** | how long a slide takes. On a 303 it is 60 ms |
| **FILTER FM** | the oscillator shakes the filter: rough and metallic |
| **FILTER IN** | the audio input goes through the filter too |
| **SWEEP SPEED**, **ACC SWEEP** | how fast, and how far, accents in a row push the filter up |
| **HI RES** | resonance up to where the filter sings by itself |
| **MUFFLER** | rounds off the peaks, softly (1) or more (2) |
| **ACCENT** (red button) | every note is accented while you hold it. For playing live |
| **SUB OSC**, **LEVEL** | MODDEDOUT only: a square an octave below, and the output level |

### The pattern

| Control | What it does |
|---|---|
| **STEPS**, **RANDOM** | what is shown below |
| **1** to **8** | eight patterns for each 303. A tap changes over |
| **COPY**, **PASTE** | also from one 303 to another |
| **LEN** | 1 to 16 steps. Lines of different length run against each other |
| **TR** | moves the whole pattern, up to 12 semitones up or down |

Under STEPS:

1. Tap a step to choose it. The frame shows which one it is.
2. Tap a key. The note is written, and the next step is chosen.
3. Use the buttons for the rest.

| Button | What it does to the chosen step |
|---|---|
| **DOWN**, **UP** | an octave lower or higher |
| **ACCENT** | louder and brighter |
| **SLIDE** | glides into the next note without a new start |
| **TIE** | the note before goes on through this step |
| **REST** | lit: the step is silent |
| **CLEAR** | empties the whole pattern, at once |
| **< STEP**, **STEP >** | one step back or on |

On a step you see its note, DN or UP, and A and S for accent and slide.

### RANDOM

![The random page of the 303s](images/acid-random.png)

RANDOM makes a pattern from a few settings. The line along the top is the pattern it would write: orange is an accent, blue
underneath is a slide. The same settings and the same seed always give the same pattern.

| Control | What it does |
|---|---|
| **SCALE** | the notes it may use. Tap them on or off |
| **DOWN**, **MID**, **UP** | the octaves it may use |
| **NOTE** | how often a step gets a new note |
| **GATE** | how many steps play. Low leaves room |
| **SLIDE**, **ACCENT** | how many slides and accents |
| **ROOT** | the note that the line centres on |
| **NEXT SEED**, **PREV SEED** | another pattern with the same settings |
| **FIX SCALE** | moves the notes you have already to the nearest in the scale |
| **APPLY** | a switch. While lit, the pattern at the top is written into the steps, and again at every change |

When you like a pattern, switch APPLY off. Then go to STEPS and change what you want by hand.

## The MC-202

![The MC-202](images/acid-mc202.png)

[![Listen: MC-202, square and sub, gliding](sounds/acid-mc202.avif)](sounds/acid-mc202.webm)

One voice with a warm filter, and a sequencer that knows the length of each note instead of a grid of steps. Good for long
notes, slow lines and rhythms that the 303 cannot play. Add it with **+ ADD**: it comes switched on, with a short line to
start from. There can be one. **POWER** at the left switches it off and on; **REMOVE** takes it away with its sequence.

### The sound

| Section | Controls |
|---|---|
| **LFO** | RATE, and DELAY: how long it takes to come in after a note |
| **VCO** | MOD (vibrato), RANGE (16' is lowest, 2' highest), PULSE WIDTH, moved by the LFO, by hand (MAN) or by the envelope (ENV) |
| **SOURCE MIXER** | PULSE, SAW, SUB OSC. The switch: the sub one or two octaves down, or two down with a narrow pulse (PW) |
| **VCF** | FREQ, RES (it sings near the top), ENV, MOD (the LFO), KYBD (follows the keys) |
| **VCA** | ENV: the volume follows the envelope. GATE: full on while the key is down |
| **ENV** | A, D, S, R: attack, decay, sustain, release |
| knobs | TUNE, PORTAMENTO (glide), TEMPO, ACCENT (how strong), VOLUME |

### Writing notes

There are two channels. CH-1 plays the synth, CH-2 is sent out as MIDI. **SYNTH** changes the two over.

1. Tap **EDIT**.
2. Play keys. Each key adds a note, an eighth long.
3. Tap a note in the strip, or use **< STEP** and **STEP >**, to go back to one.
4. Set its length and its other values with the buttons below.

| Button | What it does to the note at the cursor |
|---|---|
| **1** to **1/16T** | how long the note takes until the next one. T is a triplet |
| **REST**, **STACC**, **NON LEG**, **LEGATO**, **TIE** | how much of that time it sounds: none, a quarter, half, three quarters, all |
| **ACC** | accent |
| **PORTA** | glides into this note |
| **DEL**, **INS** | takes the note out, or puts one in |
| **CLEAR CH** | empties the channel, at once |

| Button | What it does |
|---|---|
| **CH-1 / CH-2** | which channel you see and edit |
| **PLAY / EDIT** | in PLAY the keys only play, in EDIT they also write |
| **TRANSPORT / OWN** | runs with the brain, or by itself at its TEMPO knob |
| **START**, **CONT/STOP** | for OWN |
| **CYCLE** | goes round and round |
| **ACC VCA / ACC VCF+VCA** | accents are louder only, or brighter too |

## The synths to add

### PRO-ONE

![The PRO-ONE](images/acid-proone.png)

[![Listen: PRO-ONE, a bass, then a lead with the oscillators in sync](sounds/acid-proone.avif)](sounds/acid-proone.webm)

The Sequential Pro-One, simulated circuit by circuit. Two oscillators, a singing filter, and modulation that can be as fast as
sound. For big basses, sync leads and strange effects.

| Section | What it does |
|---|---|
| **OSCILLATOR A**, **B** | FREQUENCY, OCTAVE, waveforms that can be on together, PULSE WIDTH. A can SYNC to B. B can go down to LO FREQ and leave the keyboard (KYBD off), as a second LFO |
| **MIXER** | OSC A, OSC B, NOISE/EXT. It plays noise here; there is no external input yet |
| **GLIDE** | RATE. AUTO: only between notes that you play tied |
| **FILTER** | CUTOFF, RESONANCE, ENV AMOUNT, KYBD AMOUNT and an envelope |
| **AMPLIFIER** | the envelope of the volume |
| **LFO/CLOCK** | FREQUENCY and waveforms. It also drives the arpeggiator and the small sequencer |
| **MODULATION** | FROM the filter envelope, OSC B and the LFO, each with an AMOUNT and a ROUTE: WHEEL (only as far as the mod wheel is up) or DIRECT. TO: five switches choose what those two routes move |
| **SEQUENCER** | the Pro-One's own: two memories. RECORD, play notes, then PLAY |
| **ARPEGGIATE** | UP, OFF, UP/DOWN |
| **MODE** | RETRIG starts the envelopes at each key, REPEAT starts them with the LFO, DRONE holds the sound |
| **MODS** | what the original did not have: OSC A from saw to triangle, WHITE, PINK or RED noise, other LFO shapes, resonance as a destination, the filter envelope upside down, the clock from TEMPO |

### WASP

![The WASP](images/acid-wasp.png)

[![Listen: WASP, its dirty filter at work](sounds/acid-wasp.avif)](sounds/acid-wasp.webm)

The EDP Wasp of 1978: thin, buzzing, with a dirty filter. For leads that cut through.

| Section | What it does |
|---|---|
| **KEYBOARD** | BEND, TUNE, GLIDE |
| **OSCILLATORS** | two: FT. is the octave, then OFF, SAW or PULSE (SQUARE for the second). WIDTH % is for the first, PITCH detunes the second |
| **CONTROL OSC.** | the LFO: FREQ., its shape, PITCH MOD. for vibrato. NOISE SIGNAL mixes noise into the sound |
| **FILTER** | FREQ., Q, and LO, BAND or HI. CONTROL: how far the control oscillator (OSC) and envelope (ENV) move it, up or down |
| **ENVELOPE GENERATORS** | the upper is the volume, the lower moves the filter and can start late (DELAY). SUSTAIN or DELAY all the way left is REPEAT: it goes round |
| **OUTPUT** | VOLUME |

### PIF

![The PIF](images/acid-pif.png)

[![Listen: PIF, a tune with VIBRATO](sounds/acid-pif.avif)](sounds/acid-pif.webm)

A Soviet toy organ of the 1980s, as it was: 24 keys, one note, no envelope. Its lettering is Russian where the screen has the
letters.

| Control | What it does |
|---|---|
| **ВКЛ.** (ON) | on |
| **ВИБР.** (VIBR.) | a slow vibrato |
| **ШУМ** (NOISE) | lets its own hum and hiss be heard |
| **М–1**, **1–2**, **2–3** | three registers an octave apart. Use them together or alone |
| **VOLUME**, **TONE** | level and brightness |

It wants an effect. Try it into a spring reverb or a distortion.

### LAIKA

![The LAIKA](images/acid-laika.png)

[![Listen: LAIKA, a sequence, then sample and hold in the filter](sounds/acid-laika.avif)](sounds/acid-laika.webm)

An invented instrument: the sections of an ARP Odyssey, built from the parts of the PIF. The deepest of the five.

| Section | What it does |
|---|---|
| switches at the left | ВКЛ. (on), **DUO**: two keys held play one oscillator each, ШУМ (its own noise) |
| **TRANSPOSE** | octaves |
| **VCO 1**, **VCO 2** | COARSE, FINE, two FM knobs, WIDTH and PWM. The switch under a knob chooses what moves it. VCO 2 can sync |
| **LFO** | FREQ |
| **S/H MIXER** | INPUT 1 and 2 are what is sampled, LAG rounds off the steps |
| **MIXER** | noise or ring modulator (NS / RING), VCO 1, VCO 2 |
| **VCF**, **HPF** | low-pass filter with FREQ, RES, KYBD, MOD, ENV, then a high-pass |
| **VCA** | GAIN keeps it open, ENV lets the envelope open it |
| **AR**, **ADSR** | two envelopes |
| **VOLUME**, **PORTAMENTO** | level and glide |

### ACID LAMA

![The ACID LAMA](images/acid-lama.png)

A singing monk, and six other singers. The keys give the note, and a finger on the pad gives note and vowel together. There
are 25 presets: `<` and `>` go through them, and a tap on the name puts a changed one back.

At the foot of the picture you choose who sings. The monk is made by calculation, the others from recordings of real voices:

| Singer | Sounds best |
|---|---|
| **MONK** | everywhere |
| **SOPRANO**, **ALTO** | with OCTAVE at +1, or on the upper keys |
| **TENOR**, **BASS** | in the middle and on the low keys |
| **GROWLER** | a death growl. The key makes it deeper or higher, it has no clear note |
| **SCREAMER** | a black metal shriek, likewise |

![The growler](images/acid-lama-growler.png)

[![Listen: ACID LAMA, the monk](sounds/acid-lama.avif)](sounds/acid-lama.webm)

[![Listen: THE SINGERS, soprano, tenor, growler, screamer](sounds/acid-lama-singers.avif)](sounds/acid-lama-singers.webm)

Beside the name is what a note begins with: **VOWEL** (nothing), **LA**, **BA** or **MA**. With CHOIR at 6 and LA you have a choir's
"la la la". All other controls work the same for every singer.

| Part | What it does |
|---|---|
| the picture's foot | who sings, and VOWEL, LA, BA or MA |
| the pad | across is the pitch, up is the vowel: OOH, OH, AH, EH, EE |
| **SCALE**, **SPAN** | the notes of the pad, and one to three octaves. FREE slides without steps |
| **OCTAVE**, **WHEEL** | the octave, and whether the pitch wheel moves the vowel or the pitch |
| **THROAT** | HEAD (from a giant to a child), BREATH, THROAT (how hard they press), GLIDE, VIBR, V RATE |
| **CHANT** | the vowel moves by itself: how far, how fast, in time with the CLOCK, in which SHAPE |
| **BROTHERS** | CHOIR adds more of the same singer, DETUNE and SPREAD keep them apart |
| **THE NOTE** | attack, decay, sustain, release |
| **ACID** | WAVE adds an oscillator an octave down. Then a filter with its own envelope, and DRIVE |
| **GLITCH** | cuts the voice into pieces and repeats, reverses or crushes some. FREEZE holds one |
| **SPACE** | CHORUS, and ECHO with TIME, CLOCK and BACK (how often it comes back) |
| **OUT** | VOLUME. The button says AWAKE or ASLEEP: that is the power switch |

### VCS3

![The VCS3, its pins lit by what goes through them](images/acid-vcs3.png)

After the EMS synthesizer of 1969. Nothing in it is joined to anything until you put a **pin** in the board: each row is
something that comes out, each column a place it can go. It makes basses and leads, and also wind, sirens and machines that play by
themselves. There are 22 presets: `<` and `>` go through them, and a tap on the name puts a changed one back.

A first sound of your own:

1. Go to the last preset, **ALL PINS OUT**. It is silent.
2. Tap the hole where row **OSC1 RAMP** meets column **H** (the filter).
3. Pin **FILTER** to **B** (output 1). Now it drones.
4. Pin **IN1 KEYS** to **I** (oscillator 1's frequency). Now the keys play it.
5. Take the pin out of FILTER and B. Put one from **FILTER** to **D** (the envelope shaper) and one from **ENV SIGNL** to **B**. Now
   each key starts and ends a note.

| On the board | What it does |
|---|---|
| a tap on a hole | puts a pin in, or takes it out |
| drawing a pin | moves it to another hole. Let go off the board to take it out |
| **FULL**, **35 %**, **8 %** | which pin you put in: how much it lets through. Use the weak ones for vibrato |
| a lit row | something is coming out of it. The light goes on up the column from each pin |

| Part | What it does |
|---|---|
| **OSCILLATOR 1, 2, 3** | FREQ, SHAPE and a level for each of two waves. The third is slow and good for moving things. Tap the number under a FREQ dial to put it on the nearest note |
| **FILTER / OSCILLATOR** | FREQ and RESPONSE. Far to the right it whistles by itself, and the keys can play that too: pin IN1 KEYS to N |
| **RING MOD** | multiplies what is in E and F: bells and robots |
| **ENVELOPE SHAPER** | ATTACK, ON, DECAY, and OFF: how long until it starts again by itself. At the end it is MANUAL and waits for a key |
| **TRAPEZOID**, **SIGNAL** | the shaper as a voltage (row 11, for the filter for example) and the sound that went through it (row 12) |
| **REVERBERATION** | a spring. MIX from dry to all spring |
| **NOISE GENERATOR** | COLOUR from low to high |
| **INPUT LEVEL** | 1 is the keys: IN TUNE at 5, other positions stretch the octaves. 2 is how hard you play |
| **OUTPUT FILTER**, **MUTE** | tone and mute for the two outputs |
| the meter | shows what is pinned to column A |
| **ATTACK**, the stick | the red button starts the shaper. The stick moves what rows 15 and 16 are pinned to, as far as RANGE says |
| **CH.1**, **CH.2** | level and place of the two outputs |
| the top | OCTAVE, TRIGGER (whether a slide starts a new note), WHEEL TO, GLIDE, DRIFT (how far it goes out of tune), VOLUME |

It may go on sounding when no key is held. That is how it is pinned: turn VOLUME down, tap MUTE or take the pin out of B and C.

![The VCS3 over its sequencer](images/acid-vcs3-sequencer.png)

[![Listen: VCS3, in circles, tin bells, a UFO](sounds/acid-vcs3.avif)](sounds/acid-vcs3.webm)

### MANGLER

![The MANGLER: its formula, the sound it makes and the bytes it writes](images/acid-mangler.png)

**Bytebeat**: a line of arithmetic that you hear. `t` counts up, thousands of times a second, and the last eight bits of the
result are the sound. `t` alone is a saw. `t*(t>>10&42)` is a tune that nobody wrote. It drones by itself as soon as you add it, and
turning **P** and **Q** changes the numbers inside the formula.

There are 33 presets. The first nine are classics, as they are. Those after them keep the brain's tempo. From **ACID SAW** to
**ARPEGGIO CHIP** they are for the keys, in tune. The last four are noise.

To write a formula of your own:

1. Tap the formula. The keys below become the letters it can have.
2. Write. Every change is heard as soon as it is a formula. While it is not one yet, the frame is red, the top says why, and the
   last good one plays on.
3. **DONE** closes the keys. **AS IT WAS** brings back the formula you started from.

A USB keyboard types into it too, with the arrows, ENTER (DONE) and ESC (AS IT WAS).

![Writing a formula](images/acid-mangler-write.png)

| In a formula | |
|---|---|
| `t` | the time, in samples |
| `p`, `q` | the big knobs, 0 to 255 |
| `c` | 0 in the left ear, 1 in the right: `t*(3+c)` is another note on each side |
| `+ - * / %` | sums; `%` is what is left of a division |
| `& \| ^ ~` | bit by bit: and, or, either, not |
| `<< >>` | bits moved left (twice as much) and right (half). `t>>10` counts slowly: that is where the tunes come from |
| `< > <= >= == !=` | 1 when it is so, else 0: `((t&255)>p)*255` is a pulse as wide as P says |

| Part | What it does |
|---|---|
| **LOOP** | takes the last piece that played, as long as ITS LENGTH says, and repeats it. ON BEAT waits for a round number of `t` |
| **T RUNS** | RATE: samples a second. CLOCK: AS IS, IN TUNE (`t` is a C when you play one) or TEMPO (4096 of `t` are a beat). SPEED and OCTAVE in semitones and octaves. SMOOTH rounds the steps. RESTART: which key starts `t` over |
| **PITCH** | shifts the pitch without the speed. SNAP puts it on the nearest note |
| **OCTAVES BELOW** | the formula again, a square wave, or the shifter, one or two octaves down |
| **FM OF T** | shakes the time itself. FOLLOWS makes the shaking a multiple of the note |
| **KEYS** | THEY ARE: DRONE plays always and a key changes the note; GATE plays only while a key is held |
| **SHAPER**, **FILTER**, **RING**, **COMPRESSOR**, **CRUSH** | the way out: seven kinds of distortion, a filter with an envelope, a ring modulator, a compressor, fewer samples and fewer bits |
| **SPACE** | WIDTH apart, R LATER delays the right ear, PAN |

The left screen shows what comes out and the note it found. The right one shows what the formula writes, 256 values in a column, with
a line where `t` is now: a melody looks like a row of blocks.

![The MANGLER over its sequencer](images/acid-mangler-sequencer.png)

[![Listen: MANGLER, a tune of 42, an acid line, stairs](sounds/acid-mangler.avif)](sounds/acid-mangler.webm)

### AVR

![The AVR: the chip with its legs and its RAM, what comes out, and what its knobs do](images/acid-avr.png)

**An Arduino that plays.** The brain runs a whole ATmega328P, the chip of the Arduino Uno and Nano, in software. You give it a
program, a `.hex` file, and what the program does to its pins is what you hear. Eleven programs come with it, with 33 presets. Your own
run as well.

**The program** is the yellow name at the top. Its arrows go to the next one. Tap the name for the whole list.

![The programs to choose from](images/acid-avr-programs.png)

[![Listen: AVR, a chip's organ, its acid box, its drums, its strings](sounds/acid-avr.avif)](sounds/acid-avr.webm)

#### Your own programs

1. Write a sketch for the **Arduino Uno** or **Nano** that makes sound on a pin.
2. In the Arduino IDE: **Sketch > Export Compiled Binary**. The `.hex` is then in the sketch's folder, under `build`. Take the one
   without `with_bootloader` in its name.
3. Put it into the folder `AVR` of the [brain's network share](../brain/share.md). It is in the list two seconds later.

Save it again and the chip restarts with the new one. A file that cannot be read is red, and the chip says why when you choose it. There
is room for 48. A program made for another chip (Mega, Leonardo, ESP, Pico) does not run.

#### The chip

| | |
|---|---|
| its legs | brighter the more of the time they are at 5 volts. Blue is an input, orange an output, pink one that a timer drives, yellow is where you listen |
| tap D0 to D13 | connects the leg: **LOW** to ground, **HIGH** to 5 volts, or back to nothing. For programs that have buttons |
| the window | its 2048 bytes of memory. What changes glows |
| **RESET** | the button every board has |
| ITS SERIAL PORT | what the program prints |

#### The knobs and wires

| Part | What it does |
|---|---|
| **A0 TO A7** | eight knobs on the analog inputs. Over them: what this program uses them for |
| **CRYSTAL** | the speed of the chip. WARP turns it from there while it plays: everything gets higher and faster. KEYS WARP lets the keys do that, so that a program that knows nothing of notes can be played |
| **JACK** | which pins you hear. AUTO finds them, and RESET lets it look again. RC is the resistor and capacitor after the pin: lower is softer, NONE lets the whistle of the PWM through |
| **WIRES FROM THE KEYS** | MIDI TO D0: the keys as MIDI, into its serial port. GATE TO: a pin is HIGH (or LOW) while a key is held. PITCH TO and VELOCITY TO: voltages on an analog input, a volt an octave |
| **CLOCK** | the brain's tempo as pulses on a pin |
| **FILTER** | low, band or high pass after the jack, with an envelope |
| **VCA** | GATE: OPEN hears the chip all the time, KEYS only while a key is held. RESET ON: a key also restarts the chip |
| **BEND** | FLIPS: bits in the memory change by themselves. Sooner or later the program loses its mind. RESET brings it back |

If you choose your own program and hear nothing: set **JACK** to the pin your sketch uses, **GATE** to OPEN, and look whether that leg is lit.
If the keys do nothing: most sketches do not listen to MIDI. Turn **KEYS WARP** on, or send the pitch to the input the sketch reads.

![The AVR over its sequencer](images/acid-avr-sequencer.png)

## The keyboard and its arpeggiator

Under **KEYS** the synth has a keyboard, with `<` and `>` to move it. The row above is an arpeggiator. The same row is over the
other keyboards of the brain.

Use several fingers: hold a key with one and turn a knob, or move a stick, with another. It does not matter which goes down first.
Where the synth plays one note at a time, the key touched last is heard.

| Control | What it does |
|---|---|
| **ARP** | plays the held notes one after the other |
| **LATCH** | a key you touch stays. Touch it again to let go |
| **SYNC / FREE** | in time with the brain, or at a rate of its own |
| **1/16** ... | the length of a step. D is dotted, T a triplet |
| **UP** ... | the order: UP, DOWN, both ways, outside in, inside out, thirds, pedal, walk, random, as played |
| **SCALE** | OFF plays only the notes you hold. With a scale it runs through it from there |
| **OCT** | 1 to 4 octaves |

## The step sequencer

The eight synths to add share a sequencer: 16 steps with a knob each, and three pages (A, B, C) of those knobs. A page can play the pitch, or
move any other knob of the synth. The LAMA, the VCS3, the MANGLER and the AVR draw theirs as bars, and the labels differ a little.

| Control | What it does |
|---|---|
| **PAGES** A B C | shows a page; beside it where the page goes, and how much, up or down |
| the step's knob | its value on this page |
| **SKIP / OFF / ON** | leaves the step out, or keeps it silent, or plays it |
| **STOP / CONT / JUMP** | STOP: it plays this step and waits. CONT: goes on. JUMP: goes to this step at once, for playing live |
| **CLOCK** | the note length, or the speed when FREE |
| **WIDTH** (PULSE WIDTH on the PRO-ONE) | how long each note is |
| **TRANSPOSE**, **RANGE** | an octave up or down, and how far the pitch knobs reach: 1, 2 or 5 octaves |
| **QUANTIZE** | OFF, SEMI (semitones) or SCALE |
| **DIR** | UP, DOWN, PENDULUM, RANDOM |
| **LENGTH** | 1 to 16 steps |
| **START**, **RESET**, **STEP** | runs it, goes to the first step, goes one step on |

A line at the right says what it is doing. PLAYS THE VOICE: a page goes to the pitch, and the keys transpose. MODULATION ONLY: you play the notes and the
sequencer moves the knobs.

A good start is A on the pitch and B on the filter's cutoff.

### Recording from a MIDI keyboard

The row **REC** is under the sequencer.

| Control | What it does |
|---|---|
| **STEP** | each key you play goes into the step under the red cursor. REST leaves one empty, TIE holds the last note, BACK goes one back |
| **REALTIME** | play along. The first key starts the transport if it stands |
| **ONE VOICE / TWO VOICES** | two keys at once go into two pages, one for each oscillator. Not on the PIF, which has only one voice |

If it says "no keyboard is listened to", turn PLAY on for your keyboard in [CONFIG](config.md) > MIDI. A MIDI keyboard plays the
synth whose tab you see.

## Tips

- Slide and accent on the same step is the classic acid sound. A few accents do more than many.
- Two 303s with LEN 16 and LEN 12 make a line that takes three bars to come round.
- Send a 303's line to another synth with MIDI OUT, and mix the two.
- To move a cutoff slowly over many bars, use [MOD](mod.md).

More: [the 303s' patterns](../brain/tb303.md) · [arpeggiator](../brain/arp.md) · [recording](../brain/recording.md) ·
[PRO-ONE](../brain/cells/proone.md) · [WASP](../brain/cells/wasp.md) · [PIF](../brain/cells/pif.md) ·
[LAIKA](../brain/cells/laika.md) · [ACID LAMA](../brain/cells/lama.md) · [VCS3](../brain/cells/vcs3.md) · [MANGLER](../brain/cells/mangler.md) · [AVR](../brain/cells/avr.md)
