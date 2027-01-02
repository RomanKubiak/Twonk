# MIX: the mixer

[Manual](README.md) · before: [MOD](mod.md) · next: [the effects](inserts.md)

Everything that sounds ends up here. Each sound has a strip, the strips go to groups and buses, and all of it goes to
the master and out. The page has four tabs: **MIX**, **MXR**, **TASCAM** and **ROUTING**.

![The mixer](images/mix.png)

Tap the lit **MIX** tab at the foot of the screen to come back to the strips from an effects page.

## The strips

From left to right: the inputs, the instrument's own sounds, the outputs, and at the right end **MIX**, the master. When
a section does not fit, it scrolls with the bar under it.

Only what is in use has a strip. Add a drum track or switch on a chip, and its strip is there. Take it away, and the
strip goes too. The four 303s and **GAME** are always there.

| Colour of the name | What it is |
|---|---|
| the colour of its kit | a drum track |
| silver | a 303 |
| green-blue | a rack of the looper |
| purple | a sound chip |
| dark teal | a drone |
| slate blue | an input |
| green | a channel of the hardware mixer (MXR) |
| hot pink | GAME |
| one you choose | a group |

The cap of the fader tells you too: white for a sound, yellow for a group, blue for an input, green for an output,
pink for GAME, red for the master.

## One strip, from top to bottom

| Control | What it does |
|---|---|
| name | what the strip is |
| **IN TRIM** (red) | the level as it comes in, 20 dB up or down. Use it to feed the effects and the compressor more or less |
| **Ø** | turns the phase round. Try it when two layered drums sound thin together |
| **PAN** (blue) | left to right |
| **SEND A** to **D** (black) | how much goes to each of the four buses |
| **POST / PRE** | beside each send. POST: the send follows the fader. PRE: it does not, so the echo stays when you pull the fader down |
| **FX** | opens the strip's effects |
| **<** **>** | opens the equaliser at the left and the compressor at the right. **>** **<** closes them |
| **SOLO** | you hear this strip and the others in solo, nothing else |
| **CUT** | silences the strip |
| **PRESET** | keeps this strip's settings, or loads others |
| fader | from OFF to +6 dB. It sticks a little at 0 |
| meter | left and right. Red is over 0, and the highest value stays lit a moment |

Knobs turn as you drag up or down. Several fingers move several faders at once. A touch never makes a fader jump.

The sound goes through a strip in this order: trim and phase, effects, equaliser, compressor, PRE sends, fader and
pan, POST sends. Then it goes to its group, to an output, or to the master.

### The equaliser

**EQ** switches it on. While it is off it uses no processor time.

| Control | What it does |
|---|---|
| **HP** | takes away the lows, up to 1 kHz. Fully left is off. Good on most things that are not a kick or a bass |
| **LP** | takes away the highs, down to 1 kHz. Fully right is off |
| **HF GAIN** | the highs, from about 8 kHz, 15 dB up or down |
| **MF GAIN**, **FREQ** | the middle, 15 dB up or down, and where: 100 Hz to 10 kHz |
| **LF GAIN** | the lows, under about 120 Hz, 15 dB up or down |

### The compressor

**DYN** switches it on. It evens out loud and soft.

| Control | What it does |
|---|---|
| **THRESHOLD** | how loud a sound has to be before it is turned down |
| **RATIO** | how firmly |
| **ATTACK** | how soon it takes hold, up to 100 ms. Slower lets the hit through |
| **RELEASE** | how soon it lets go, 5 ms to 2 s |
| **MAKEUP** | gives back the level it took, up to 40 dB |
| **MIX** | how much of the compressed sound you hear beside the plain one |

The lamps show how much it takes away: 3, 6, 10, 14 and 20 dB.

## The buses A to D

A bus is one set of effects for many sounds: one reverb for the whole kit, say.

1. On the **MIX** strip tap **FX A**.
2. Tap **+ ADD EFFECT** and choose a reverb. Set its MIX to 100 %, or take a preset made for a send, such as
   *All Wet, for a Send* of [REVERB](inserts.md#reverb).
3. Close the page, and turn up **SEND A** on the strips that should have it.

**RETURN** on the bus's page is its level in the mix. A bus goes to the master unless you patch it elsewhere on
[ROUTING](#routing).

## The master

| Control | What it does |
|---|---|
| **FX** | effects on the whole mix |
| **FX A** to **D** | the pages of the buses |
| **RESET** | sets the loudness reading and the meters back |
| **GROUP** | makes groups, see below |
| red fader | the level of everything |

It says **NO DEVICE** when there is no audio interface to play on.

## Groups

A group is one fader, one EQ and one set of effects for several strips. There can be eight.

1. Tap **GROUP** on the MIX strip.
2. Tap the names of the strips. Those you picked get a yellow ring.
3. Tap **NEW GRP**. The group stands in front of its strips, in a frame of its colour.
4. Tap **DONE**.

| On a group | What it does |
|---|---|
| its name | opens a page to type a name (16 characters) and choose one of 12 colours |
| **FOLD** / **OPEN** | hides its strips, or shows them again |
| **UNGRP** | takes the group apart. It asks **SURE?** first |

While you pick strips, **UNGRP** takes them out of their group. A group cannot be in another group. SOLO on a
group lets its strips through.

## Inputs and outputs

An **input** strip appears for each input of the audio interface, IN 1 and so on. Two inputs can be one stereo strip: you
choose that in [CONFIG > AUDIO](config.md#audio). The fader of an input starts at OFF, so that no microphone is suddenly
in the speakers.

With a Tascam US-16x08, the EQ and the compressor of an input strip are those in the Tascam itself.

An **output** strip, OUT 1/2 to OUT 7/8, says under its name what it carries: MAIN, PHONES, a number of DIRECT strips,
HW MIX, or - for nothing. It has a **CUT** and a fader.

## The GAME strip

The pink strip carries the sounds of [NEON SIEGE](vj.md#neon-siege), the game on the video screen. You can mix it,
put effects on it and record it like any other. Its sounds are set on [CHIP](chip.md), under GAME SFX.

## Strip presets

![A strip's presets](images/mix-presets.png)

**PRESET** on a strip opens the list. A tap on a name loads it on this strip. To keep the strip as it is, type a name
(24 characters) and tap **SAVE**. **DELETE** takes the chosen one away.

A preset holds level, pan, trim, phase, the amounts of the sends, EQ, compressor, and which effects are in the strip.
It does **not** hold how those effects are set, nor PRE and POST. Keep an effect's settings as a preset
[of the effect](inserts.md#presets). Strip presets do not belong to a session: any strip in any session can load them.

## The effects of a strip

![A strip's effects](images/mix-fx.png)

**FX** opens a page with the strip's inserts, up to eight, one after the other from top to bottom. Buses, groups,
inputs and the master have the same page.

| Element | What it does |
|---|---|
| **PRE**, **POST** (at the top) | the level before and after the effects. Use them to check that an effect does not just make things louder |
| **+ ADD EFFECT** | the next free place. A tap opens the picker |
| **- NAME +** | steps to another effect. A tap on the name opens the picker |
| **UP**, **DOWN** | the order. The settings, the preset's name and the modulation move along |
| the window with a preset's name | opens the list of presets. **<** and **>** step through them |
| **FULL** / **RACK** | the effect's large panel, or the narrow one. Three narrow ones fit on the page |
| **EMPTY** | takes the effect out |
| **SC** and a name | the track that the effect listens to, see [sidechains](#sidechains) |
| **SEND A** to **D** (at the foot) | the strip's sends. On a bus **RETURN** is here instead |
| **CLOSE** | back to the strips |

The order matters. A drive before a reverb gives a clean room round a dirty sound. After it, the room itself is dirty.

The effects are in [their own chapter](inserts.md).

## ROUTING

![ROUTING](images/mix-routing.png)

Here you patch with cables. **Drag from a jack to a jack to connect them. Tap a jack to pull its cable.** You can start at
either end, and the jacks that can take the cable are ringed.

### AUDIO

| Box | What you patch |
|---|---|
| strips and buses | where each goes: the master (as it comes), one output, or a stereo pair |
| **EFFECTS** | the effects that listen to another track (SIDECHAIN FROM), the [outboard loops](#outboard-effects) (SEND TO, RETURN FROM), and what the [99€ rack](rack99.md) hears at IN A to D |
| **MASTER** | **MAIN** goes to the output pair of your speakers. **MASTER ON PHONES 1/2** puts the master on the headphones as well |
| **OUT 1/2** to **7/8** | a **STEREO** jack for a pair, or two single ones |
| **CORE / MIX L / MIX R** | what an output of the Tascam plays: the brain, or one side of the Tascam's own mix |
| **TASCAM HW MIX** | **MONITOR MIXER** plays the inputs as they are mixed in the interface, with no delay |
| **TWONK MIXER** | the channels of the hardware mixer, when it is connected |

Send a kick to its own output, and you can record it separately elsewhere, or put it through an outboard compressor.

With a US-16x08 its box has **HW MUTE**, **DSP BYPASS** (passes its EQs and compressors by), **BUSS OUT** and
**HW MIX LEVEL**.

### Sidechains

A sidechain lets an effect on one track listen to another. The usual use: the bass ducks under the kick.

1. Put [COMP](inserts.md#comp) on the bass, preset *Sidechain Duck*.
2. On **ROUTING**, drag from the kick's jack to the SIDECHAIN FROM jack of that COMP.

Patching also switches the effect to its external input. If you pull the cable, the effect hears silence and does
nothing: set it back to INTERNAL. It hears the other track before its fader, so you can turn the kick down and it
still works.

These can do it: COMP, 2K2M, 3630, RIOT, FCOMP, OPENFILTER, SHER, PS-101, CHORUZ, 2K2DRIVE, DING DONG and METASONIX.

### MIDI

![ROUTING, its MIDI side](images/mix-routing-midi.png)

| Side | What is there |
|---|---|
| left | where notes come from: MIDI inputs, the sequencers on [NOTES](notes.md), voices of the [piano roll](roll.md), drum tracks, the 303s, and the 99€ rack's CV to MIDI. **- CH +** is the MIDI channel |
| middle | the effects that can be played. VACMOD, RESONATOR, SHER and JD-990 take notes. DELAY, RIOT and ENDLESS take controllers |
| right | what can be played: the brain's synths and chips, the synth modules, other MIDI devices |

A destination with several voices asks which one you mean. A MIDI input that is patched here goes there only, and no
longer plays the instrument on the screen.

## Outboard effects

**EXTERNAL**, under UTILITY in the picker, puts a real effect unit into a strip. Eight can be in use at once. It does
not work on the input that the unit comes back on.

| Control | What it does |
|---|---|
| **SEND TO**, **RETURN FROM** | the output to the unit and the input it comes back on. **ROUTING...** takes you to the cables |
| **ON** | off passes the unit by |
| **SEND**, **RETURN** | the two levels |
| **MIX** | the unit against the plain sound |
| **MEASURE** | sends a click and measures the **ROUND TRIP**. Let the unit pass the plain sound while you do it |
| **PLAY STEPS EARLY** | plays a drum track earlier by that time, up to 80 ms, so that it is not late |
| **NAME AND SAVE** | keeps it as one of the EFFECTS ON THE DESK. It is then in the picker by its name |

Keep the fader of the input that the unit comes back on down, or you hear it twice.

## The MXR tab

![The MXR tab: the hardware mixer](images/mix-mxr.png)

This is a separate hardware mixer with 16 inputs and 16 outputs, and a delay and a reverb of its own. It mixes without
delay and works by itself. The line at the top tells you its state. In the picture it is not connected.

| Tab | What is there |
|---|---|
| **INPUTS** | what is plugged into it |
| **CORE** | what comes from the brain: the strips you sent to it on ROUTING |
| **OUTPUTS** | what each output plays, and at what level: the main mix, AUX, delay, reverb, or one strip before or after its fader. The same for what goes back to the brain, where it arrives on the MXR strips |
| **EFFECTS** | the settings of the delay and the reverb, and the levels of MAIN, AUX 1 and AUX 2 |

Tap the name of a strip for its panel: preamp, level, pan and phase, a three-band EQ, a compressor, and sends to the
delay, the reverb and two AUX outputs.

**STORE** keeps the settings in the mixer for the next time it is switched on. It is lit when something has changed since.

## The TASCAM tab

![The TASCAM tab: the US-16x08](images/mix-tascam.png)

The mixer inside a Tascam US-16x08. Its strips IN 1 to 16 have pan, solo, cut and a fader, and **HW MIX** is their sum.

Use it to hear yourself with no delay while you play or sing. You hear it only on outputs that are set to MIX L or
MIX R on ROUTING.

---

More: [the mixer](../brain/mixer.md), [routing](../brain/routing.md), [external effects](../brain/external.md).
