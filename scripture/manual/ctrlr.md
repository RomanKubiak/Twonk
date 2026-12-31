# CTRLR: editors for other instruments

The CTRLR page is a panel for the gear around Twonk. It shows a synth's controls on the big screen, sends every move
to it over MIDI, and stores the settings as presets. For instruments with few knobs of their own, or none, this is
the easiest way to make sounds.

Because each control is also a parameter of Twonk, an LFO can turn it, a MIDI knob can learn it and the session
remembers it.

![The CTRLR page](images/ctrlr.png)

## Quick start

1. Choose the device at the top left, for example EVOLVER, and tap + ADD.
2. Set MIDI OUT to the port the instrument is on, and CH to its channel.
3. Set MIDI IN to its port too, if it can send: then its own knobs move the panel.
4. Tap SEND ALL, so that the instrument matches the screen.
5. Turn something.

If a port is missing, switch it on in CONFIG > MIDI ([config.md](config.md)).

## The two rows

| Control | What it does |
|---|---|
| - ODDY + | the kind of device to add |
| + ADD | adds one. You can have several of the same, each on its own port or channel. It says FULL if there can be no more |
| tabs | the editors you have |
| REMOVE | takes away the one shown, **at once** |
| MIDI OUT | where it sends |
| CH | its MIDI channel |
| BANK, PROG | calls up a program in the instrument, if it has programs |
| MIDI CLOCK | sends the tempo to it |
| SEND ALL | sends every setting of the panel |
| LOOK | other colours, where the panel has them |
| MIDI IN | listens to the instrument |
| preset, LOAD | stored sounds; your own have a star. Choosing one does nothing until you tap LOAD |
| SAVE | stores the panel as a new preset |
| DEL | deletes one of your own |

## The devices

| Device | What it is | What you can do |
|---|---|---|
| ODDY | Twonk's own Odyssey voice board, two voices | every slider; eight presets |
| EVOLVER | the Dave Smith Evolver | the whole panel and its sequencer |
| PROPHET VS | Twonk's own vector synth module | oscillators, filter, envelopes, LFOs, modulation, arpeggiator; 100 presets |
| XIAO SYNTH | a small General MIDI synth board | sound, effects, equaliser, layers and drums; ten presets |
| BASS STATION RACK | Novation | filter, two envelopes, mod wheel and breath |
| D STATION | Novation, the DrumStation | the 808 and 909 sounds one by one; the group's title plays it |
| MINIBRUTE | Arturia MiniBrute and MiniBrute SE | its settings, channels, the SE's patterns, and a sheet for the front panel |
| MCV4 | Doepfer MIDI-to-CV converter | its set-up, and bend, controllers, sustain |
| DARK ENERGY II | Doepfer | its set-up, its arpeggiator, and a sheet for the front panel |
| A-190-5 | Doepfer four-voice MIDI-to-CV module | a sheet for its set-up, and the third CV of each voice |
| MAQ16/3 | Doepfer MIDI sequencer | rows, steps, events and times from the screen |

Many panels have a keyboard with the arpeggiator described in [chip.md](chip.md#the-keys-and-the-arpeggiator).

Some of the Doepfers can only be set up by hand:

- **MCV4 and Dark Energy II.** Hold LEARN on the device for about a second, then change *one* setting on the screen.
  Repeat for the next.
- **Sheets.** The Dark Energy's and the MiniBrute's own knobs and the A-190-5's menu cannot be reached over MIDI. On the screen they
  are a note to yourself: write down where the knobs are, and SAVE keeps it as a preset.

## The ODDY

The picture above is the ODDY's panel. The signal runs from left to right: noise and two oscillators, LFO, sample and
hold and the mixer on top; filter, drive, amplifier, envelopes, chorus, delay and output below.

| Section | What to know |
|---|---|
| VCO 1, VCO 2 | OCT and TUNE set the pitch, WAVE the waveform. FM moves the pitch, PWM the pulse width |
| SRC | under a modulation slider: what moves it. An envelope, the LFO, sample and hold, the keys, velocity or the wheel |
| SYNC | VCO 2 locks to VCO 1: sweep VCO 2's pitch for the tearing sound |
| LFO, SAMPLE / HOLD, RETRIG | free, or in time with the tempo when switched to MIDI |
| AUDIO MIXER | the levels, with a sub-oscillator and the ring modulator |
| FILTER | TYPE has three filters, one of 12 and two of 24 dB |
| DRIVE | MODEL: clipping, diode, germanium, RAT, MUFF or a wave folder |
| VCA, VOICE | the amplifier follows the ADSR or only the key; MONO, or DUO for two notes |
| BBD DELAY | ST is stereo, PP throws the echoes left and right |

Sliders that do nothing in the current setting are grey.

## The Evolver

![The Evolver's editor](images/ctrlr-evolver.png)

The panel follows the keyboard Evolver. It works with a real one, and with the Evolver board that Twonk can have inside.

Some knobs are shared. The keys with lamps beside them choose what they edit: which of four oscillators, four LFOs,
three delays or four modulators.

| Section | What it does |
|---|---|
| OSCILLATORS | 1 and 2 are analogue, 3 and 4 digital with 128 waves. 1 and 3 are on the left, 2 and 4 on the right. FM, Ring Mod and Shape Mod appear for 3 and 4. Sync 2->1 is for the analogue pair |
| the two small displays | the waves of oscillators 3 and 4 |
| NOISE, EXT IN | noise, and the sound at its input |
| LOW PASS FILTER | the 4 Pole key switches between 24 and 12 dB. L/R Split moves the two sides apart |
| AMP | the volume envelope; Out Spread places the two sides |
| HP FILTER | takes out the bottom |
| FEEDBACK | a tuned loop round the filters. Turn Level up carefully; Grunge makes it dirtier |
| DISTORTION, OUTPUT HACK | drive; fewer and fewer bits |
| DELAY | three echoes. Feedback 2 goes back through the filter |
| ENVELOPE 3 | a free envelope with a Destination |
| LFOs | Key Sync restarts the LFO with each note |
| MODULATORS | a Source, a Destination and an Amount. Misc has the fixed ones: Mod Wheel, Pressure, Velocity and so on |
| MISC PARAMS | what the instrument keeps in menus. Tap a line in the list, then change Value |
| TRANSPOSE | Down and Up, two octaves each way |
| Program -, Program + | the program before and after |
| MASTER VOL | the instrument's own volume |
| MIDI Sync: Core transport | its sequencer follows Twonk's start, stop and tempo |

**From the instrument to the screen.** With MIDI IN set, choosing a program asks the Evolver for its settings, and the
panel shows them. Without it, the panel cannot know what the program holds; SEND ALL would then replace it.

### Its sequencer

*Keys* and *16 x 4 Sequencer* change the lower half. The sequencer has four rows of sixteen steps. Each row has
its own destination: it need not be a pitch.

| Control | What it does |
|---|---|
| destination | what the row moves: an oscillator, the filter, a level, the tempo |
| steps | the values. Notes are shown as notes, levels as per cent |
| RST | ends the row here and starts over; rows can have different lengths |
| OFF | in row 1: a rest |
| Start / Stop, Reset | the Evolver's own buttons |
| BPM, Clock Divide | its tempo and step length, if it does not follow Twonk |

If the sequencer does not start, look at Trigger Select under MISC PARAMS.

## The MiniBrute

![The MiniBrute's settings](images/ctrlr-minibrute.png)

Its sound is analogue: **no knob or slider on it can be moved over MIDI.** What it does take is all here: notes,
the wheels, aftertouch, the tempo, and the settings that Arturia's own editor has. Three keys choose the page, and
*MiniBrute* or *MiniBrute SE* says which one you have.

Set MIDI OUT *and* MIDI IN to it. It needs both to answer.

### Settings

They work at once, and the MiniBrute forgets them when it is switched off.

| Control | What it does |
|---|---|
| NOTE PRIORITY | which of several held keys sounds: the last, the lowest, the highest |
| ENVELOPE LEGATO | ON: a note tied to the one before does not start the envelopes again |
| LFO KEY RETRIGGER | ON: the LFO starts over with each key |
| SYNC | its arpeggiator or sequencer follows MIDI clock, its own tempo, or whichever there is |
| ARPEGGIATOR HOLD | in HOLD, notes are played by pitch or in the order you played them, up to 16 |
| VELOCITY CURVE, AFTERTOUCH CURVE | how its keys answer your hand |
| AUDIO IN THRESHOLD | how loud the audio input must be to start a note |
| LOCAL KEYBOARD | OFF: its keys only send MIDI |
| SENDS ON CHANNEL | the channel of its own keys |
| LISTENS ON CHANNEL | the channel it answers to. The panel moves to it too |
| SEQUENCER | MiniBrute SE only: step size, gate length, how it starts, restarts and changes pattern |

**Read** gets five of them from the synth: both channels, note priority, LFO retrigger and velocity curve. **Store**
writes these five into it, so that they are still there after switching it off. It takes two taps, then the panel reads
them back and says whether they are right. The others can only be stored with Arturia's own software.

Tap *Read* before SEND ALL: otherwise SEND ALL replaces what you had with what the screen shows.

### Front Panel

![The MiniBrute's front panel](images/ctrlr-minibrute-front.png)

The MiniBrute has no memories. This page is where you write a sound down: set the knobs on the screen as they are on
the synth, and SAVE. To get the sound back, LOAD it and set the synth by the picture. BASIC PATCH is the first sound in
its manual, a good place to start.

### SE Patterns

![The SE's patterns](images/ctrlr-minibrute-patterns.png)

The six patterns of the MiniBrute SE, up to 64 steps each. A step turned fully left is a rest.

| Control | What it does |
|---|---|
| 1 to 6 | which pattern in the synth is meant |
| Read it | gets it from the synth |
| Store it | writes the steps you see over it: two taps |
| LENGTH | the number of steps |
| All rests, Octave -, Octave + | for the whole pattern |

SAVE keeps the pattern as a preset of the panel, so you can have as many as you like.

### Turning one into the other

A MiniBrute and a MiniBrute SE are the same inside. *Turn it into an SE* gives an original the step sequencer in place of its
arpeggiator, *Back to the original* takes it back. Two taps, then switch the synth off and on. It needs firmware 1.0.3.23 or
later; *Read* shows the version it reports. The arpeggiator's knobs then do what the SE's do, whatever is printed beside them.

*Read*, *Store* and these two first ask the synth who it is, and nothing is sent if the answer is not a MiniBrute.
Arturia has not published these messages: they were found out by others, and have not been tried from Twonk on a real
MiniBrute yet. The settings above them are Arturia's own.

## Typical uses

- **Move an outside synth.** In CONFIG > MOD, route PAD X1 to the Evolver's filter and play it from the
  [XY pad](mod.md#the-xy-pad).
- **Sequence it.** Choose it as the target on [NOTES](notes.md), or draw it in the [roll](roll.md) and tie its
  parameters to single notes.
- **Keep your setup.** Save a session: it has the editors' settings in it, ready for SEND ALL.

## Tips

- Nothing happens when you turn a knob: MIDI OUT is OFF, or the channel is wrong.
- After switching an instrument off and on, tap SEND ALL.
- To hear the instrument through Twonk, connect it to an input: see [mix.md](mix.md).

More: [the device panels](../brain/ctrlr6.md), [the Evolver board](../limbs/evolver.md), [the Odyssey board](../limbs/odyssey.md),
[the Prophet VS module](../limbs/prophet.md), [the XIAO synth](../limbs/xiaosynth.md).
