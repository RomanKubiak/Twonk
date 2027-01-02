# The effects

[Manual](README.md) · before: [MIX](mix.md) · next: [VJ](vj.md)

Every strip, group, input and bus, and the master too, takes up to eight effects, one after the other. This chapter is about each
of them. How they sit in a strip is in [MIX](mix.md#the-effects-of-a-strip).

| Category | Effects |
|---|---|
| FILTER | [FILTER](#filter), [EQ](#eq), [PULTEQ](#pulteq), [OPENFILTER](#openfilter), [SHER](#sher) |
| DYNAMICS | [COMP](#comp), [STARDUST](#stardust), [2K2M](#2k2m), [3630](#3630), [BBE 362](#bbe-362), [RIOT](#riot), [ENDLESS](#endless), [FCOMP](#fcomp) |
| DRIVE | [DRIVE](#drive), [OPENRIG](#openrig), [2K2DRIVE](#2k2drive), [METASONIX](#metasonix) |
| MODULATION | [VACMOD](#vacmod), [PS-101](#ps-101), [CHORUZ](#choruz), [DING DONG](#ding-dong) |
| SPACE | [REVERB](#reverb), [BBD](#bbd), [SPRING](#spring), [QUADRAVERB](#quadraverb), [LEX 224](#lex-224), [DELAY](#delay), and [JD-990](poly.md) |
| RESONATORS | [T-RESONATOR](#t-resonator), [RESONATOR](#resonator), [COMB](#comb) |
| LO-FI | [ALIENATOR](#alienator), [DROP](#drop) |
| GLITCH | [GRAINS](#grains), [GLITCH](#glitch) |
| UTILITY | [TUNER](#tuner), and [EXTERNAL](mix.md#outboard-effects) with the units on your desk |

JD-990 is a synth that can also stand in a strip. Set its INPUT to INTO EFFECTS, and the strip runs through its
effects.

## Putting an effect in

![The picker of effects and their presets](images/mix-pick.png)

1. On [MIX](mix.md) tap **FX** on a strip, then **+ ADD EFFECT**.
2. Tap a category, then an effect.
3. Tap a preset, or **DEFAULT** for the effect as it comes. It is in, and the picker closes.

To change it later, tap its name. **EMPTY** takes it out.

### Presets

The window with the preset's name opens the list, and **<** **>** step through it. A **\*** after the name means that you have changed
something since.

To keep a sound, open the picker, tap **SAVE THIS SLOT'S SETTINGS AS A PRESET**, type a name and tap **SAVE**. Your own presets stand
after those that came with the effect, marked \*, and **DEL** removes one. They can be used in every session. What
you do not save as a preset is still kept in the session.

### Two sizes

**RACK** is a narrow panel with the knobs you need most, and three fit on the page. **FULL** is the whole panel, with everything.
The pictures here show the full one. Two quick taps put most knobs back to their default.

### What the names mean

These are in most effects and mean the same everywhere, so the tables leave them out:

| Control | What it does |
|---|---|
| **MIX** | the effect against the plain sound. In the middle you hear both |
| **LEVEL**, **OUTPUT**, **GAIN** at the end | the level after the effect |
| **INPUT** | the level into it. More makes compressors and distortions work harder |

### Listening to another track

COMP, 2K2M, 3630, RIOT, FCOMP, OPENFILTER, SHER, PS-101, CHORUZ, 2K2DRIVE, DING DONG
and METASONIX can follow another track. Patch it on
[ROUTING](mix.md#sidechains).

### If it gets too much

Each effect uses processor time. Watch the CPU card at the top of the screen. The heavy ones are METASONIX, SHER and 2K2DRIVE. One reverb on a
bus costs less than the same reverb on six strips.

## FILTER

![FILTER](images/fx-filter.png)

[![Listen: FILTER, the ladder, its cutoff turned up and down](sounds/fx-filter.avif)](sounds/fx-filter.webm)

Five classic filter circuits behind one cutoff. Take it to darken, thin out, or sweep.

| Control | What it does |
|---|---|
| **CUTOFF** | where it cuts, 20 Hz to 20 kHz |
| **RESO** | a peak at the cutoff. High up, it whistles |
| **MODEL** | LADDER is round, POLIVOKS rough, SALLEN biting, SVF clean, TB-303 acid |
| **MODE** | for LADDER: lets the lows (LP), the highs (HP) or a band (BP) through. 24 cuts more steeply than 12 |
| **OUTPUT**, **LP > BP** | for POLIVOKS: low-pass, band, or a mix of both |
| **SVF MODE** | for SVF: LP, HP, BP, NOTCH (cuts a hole), BP NORM |
| **DRIVE** | pushes the filter until it gets dirty |
| **FEEDBACK** | leads its output back in, for more dirt |

Start from *Ladder Warm Low Pass*, *Telephone* or *Thin the Lows*. For lines: *Acid Line*, *Polivoks Scream*. Let an LFO move
CUTOFF, see [MOD](mod.md).

More: [filter](../brain/cells/filter.md).

## EQ

![EQ](images/fx-eq.png)

[![Listen: EQ, Small Speaker](sounds/fx-eq.avif)](sounds/fx-eq.webm)

An equaliser with a picture of its curve, like the one in the strip, but you can put it anywhere in the chain.

| Control | What it does |
|---|---|
| **LOW** | the lows, 15 dB up or down |
| **MID**, **MID FREQ** | the middle, and where it is |
| **HIGH** | the highs |
| **LOW CUT**, **HIGH CUT** | take away everything below or above |

Use it before a distortion to choose what gets dirty. Start from *Clean Up the Lows*, *Kick: Weight and Click*,
*Snare: Body and Crack*, *Take Out the Box*.

More: [eq](../brain/cells/eq.md).

## PULTEQ

![PULTEQ](images/fx-pulteq.png)

[![Listen: PULTEQ, The Low Trick](sounds/fx-pulteq.avif)](sounds/fx-pulteq.webm)

The studio equalizer from the fifties that people run things through just because it sounds good. Its curves are wide and gentle: turn
it further than you would another.

| Control | What it does |
|---|---|
| **LOW** **BOOST**, **ATTEN**, **HZ** | more or less of the lows, from 20, 30, 60 or 100 Hz down |
| **HIGH** **BOOST**, **HZ** | more of the highs, round the frequency you pick |
| **BANDWIDTH** | how wide that boost is. Wider is also softer |
| **HIGH CUT** **ATTEN**, **HZ** | takes the top off. Everything gets a little quieter with it, as on the real one |
| **OUT**, **STEREO**, **M/S** | no EQ, both sides alike, or the middle and the sides each with settings of their own. **MID** and **SIDE** over the picture pick whose knobs you see |
| **DRIVE** | the tube glows: warm at 3, rough at 10. It works with the EQ OUT too |
| **SAMPLING** | 4X keeps a hot tube smooth in the highs, 1X costs least |

**The trick**: turn LOW BOOST and LOW ATTEN up together. The bottom gets heavier and the mud over it goes. Try it on a kick or a bass at 60 Hz: the
preset *The Low Trick*. *Vocal Air* opens a voice, *Wide Air* brightens only the sides of a mix.

More: [pulteq](../brain/cells/pulteq.md).

## OPENFILTER

![OPENFILTER](images/fx-openfilter.png)

[![Listen: OPENFILTER, 303 Vowel](sounds/fx-openfilter.avif)](sounds/fx-openfilter.webm)

The equalizer for exact work: up to sixteen bands, put on the curve with a finger, with the sound drawn behind it. Each band can also
move with the music: down when its part gets too loud, up when it is too quiet. The white line is what the filters really do, and it
moves with them. The violet hill is the sound that comes out, the thin line the sound that goes in.

**On the curve**

| Do this | And |
|---|---|
| tap an empty place | a band is made there. At the far left or right it is a cut, next to that a shelf, else a bell |
| drag a band | its frequency and its gain. Cuts and others without a gain get their Q instead |
| hold it and put a second finger down | fingers apart makes it wide, together narrow |
| two quick taps on it | takes it away |
| tap **12 DB** in the corner | shows 6, 12 or 30 dB up and down |

The row under the curve has the sixteen bands. Tap one to have it in hand; the knobs below are then its own.

| Control | What it does |
|---|---|
| the ten shapes | bell, shelves, cuts, notch, band pass, tilts, and all pass, which turns the phase only |
| **FREQ**, **GAIN**, **Q** | where, how much, how narrow |
| **SLOPE** | how steep a cut or shelf is. WALL is for cuts |
| **STEREO** to **SIDE** | the band works on both sides, on one, on the middle or on what differs between left and right |
| **ON**, **LISTEN**, **REMOVE** | off and on again; hear only the band's part of the sound; take it away |

**DYNAMICS** makes the band in hand move:

| Control | What it does |
|---|---|
| **STILL**, **DYNAMIC**, **SPECTRAL** | as it is set; the whole band moves; each pitch in it by itself, which finds the ones that ring |
| **RANGE** | how far it goes at most. The shaded hill shows it. Without a RANGE nothing moves |
| **THRESHOLD** | from how loud on. AUTO counts from how loud it is on the whole, FIXED in dB |
| **RATIO**, **KNEE**, **ATTACK**, **RELEASE** | as on a compressor |
| **ABOVE**, **BELOW** | moves when it is too loud, or when it is too quiet |
| **OWN**, **SIDECHAIN** | goes by its own sound or by another track |
| **LEVEL**, **RESONANCE** | SPECTRAL only: by how loud a pitch is, or by how far it sticks out of what is round it |

**UNIT** is for all of it:

| Control | What it does |
|---|---|
| **QUALITY** | ZERO DELAY for playing. NATURAL is truer in the top octave, LINEAR leaves the phase alone. Both come later: the display at the top right says by how much, and what it costs |
| **LINEAR: HOW FINE** | finer lows, and later |
| **LOOKAHEAD** | the dynamics act before the sound comes. As much later |
| **AUTO LEVEL** | keeps it about as loud: by the curve, or by listening |
| **SCALE** | all gains together. 0 % is flat, below that upside down |
| **BALANCE**, **INVERT** | left against right; the polarity turned over |
| **DELTA** | hear only what the equalizer changes |

For a kick that has to come through a pad: put it on the pad, take the preset *Kick Digs The Pad*, and patch the kick as its
sidechain. *De-Ess* tames an S, *303 Tamed* a sharp resonance.

SPECTRAL and LINEAR come tens of milliseconds late and use the most processor time. Use them on tracks that play along, not on what you
play live.

More: [openfilter](../brain/cells/openfilter.md).

## SHER

![SHER](images/fx-sher.png)

[![Listen: SHER, Break Pump](sounds/fx-sher.avif)](sounds/fx-sher.webm)

After the Sherman Filterbank 2: two filters that the sound itself plays. A loud hit opens the envelopes, and these move
the filters. For wild basses, pumping loops and noises you did not plan.

It has very many knobs. Start with a preset and turn only the filters' **FREQ** and **RESO**, and **ENV**. **DICE** throws new
settings, **INIT** clears them.

| Part | What it does |
|---|---|
| **INPUT**, **HI BOOST / HI CUT** | how hard it is driven, and with how many highs |
| **FREQ**, **RESO**, **ENV** | for each filter: the cutoff, the peak, and how far the envelope moves it |
| **SHAPE** | from low-pass over band to high-pass |
| **HARMONICS** | locks filter 2 to a multiple of filter 1. FREE leaves it alone |
| **PAR <> SER** | the filters side by side, or one after the other |
| **ADSR / FOLLOW** | an envelope that starts at each hit, or one that follows the loudness |
| **AR** | the envelope that opens the sound |
| **LFO SPEED**, **DEPTH** | a slow or fast movement of the filters |
| **FM**, **AM** | the sound shakes the cutoff or the loudness: rough to metallic |
| **TRIG**, **HIT** | how loud a sound has to be to start the envelopes, and a key to start them by hand |
| **MOTION** | the envelope moves the LFO. **LFO SYNC** ties it to the tempo |
| **CHARACTER** | CLEAN, MEASURED or AGED, or noise and hum by hand |
| **PRE EQ** | three bands before the filters |
| **OUT** | levels, width, **SAFETY** (a limit on the level: leave it on), and **QUALITY** |

If a quiet track stays silent: turn **TRIM** up, **TRIG** down, or switch **AR** off. Presets: *SHERMAN CLASSIC*, *ACID BASS*,
*KICK THUMP*, *BREAK PUMP*, *LFO WOBBLE*, *FOLLOW ME*. It takes less processor time with QUALITY at LOW and SOURCE at
MONO.

More: [sher](../brain/cells/sher.md).

## COMP

![COMP](images/fx-comp.png)

[![Listen: COMP, Pumping](sounds/fx-comp.avif)](sounds/fx-comp.webm)

A clean compressor. It turns down what is loud, so that the rest can come up.

| Control | What it does |
|---|---|
| **THRESH** | how loud a sound has to be before it acts |
| **RATIO** | how firmly it acts |
| **ATTACK** | slow lets the hit through, fast flattens it |
| **RELEASE** | how soon it lets go. In time with the music, it pumps |
| **SIDECHAIN** | INTERNAL, or EXTERNAL: it listens to another track |
| **MAKEUP** | gives back the level |

The display shows the curve and the gain taken away. Start from *Gentle Glue* on a group, *Snap* on a snare, *Bass Leveller*, or
*Sidechain Duck* for a bass under a kick.

More: [comp](../brain/cells/comp.md).

## STARDUST

![STARDUST](images/fx-stardust_lpd.png)

[![Listen: STARDUST, Crushed Bands](sounds/fx-stardust_lpd.avif)](sounds/fx-stardust_lpd.webm)

A finisher for a whole mix, after a mastering plugin of 2005 by Arguru. It lifts lows and highs, widens, and compresses.

| Part | What it does |
|---|---|
| **BASS ENHANCER** | lifts the lows around **FREQ** (50 to 150 Hz) by **GAIN**. **Q** is how narrow |
| **TREBLE ENHANCER** | the same for the air, 10 to 15 kHz |
| **PHASE ROT** | turns the phase of the lift: a softer hit. OFF or 2 to 8 poles |
| **STEREO WIDE**, **DELAY** | makes the picture wider |
| **MULTIBAND** | a compressor in eight bands. It evens out the tone |
| **WIDEBAND** | a compressor for all of it, up to LIMITER |

**THRESH** at 0.00 dB means that a compressor does nothing. It has no limiter at the very end: watch the level. Start from *Mix
Polish* or *Loud and Flat* on the master, *Drum Bus Weight* on a group, *Wide Pad*.

More: [stardust](../brain/cells/stardust_lpd.md).

## 2K2M

![2K2M](images/fx-tube2k2m.png)

[![Listen: 2K2M, Drum Bus Grit](sounds/fx-tube2k2m.avif)](sounds/fx-tube2k2m.webm)

A valve compressor for drums, built round a Soviet 2K2M tube. It is thick, slow to let go and pleasantly dirty.

| Control | What it does |
|---|---|
| **THRESH** | how much it compresses |
| **ATTACK**, **RELEASE** | 3 to 53 ms, 50 ms to 1 s |
| **DRIVE** | how hard the output tube is pushed |
| **TONE** | CLEAN or CRUNCH |
| **BIAS** | how the first tube is set. Away from the usual it starves and rasps |
| **SC** | INT, or EXT: it listens to another track |
| **SC HPF** | keeps the lows out of what it listens to, under 90 or 270 Hz, so that the kick does not push everything down |
| **STEREO** | MONO, LINKED (both sides together) or DUAL (each for itself) |
| **METER** | what the needle shows: IN, OUT, or GR, the gain taken away |

Start from *Drum Bus Grit*, *Bass Hold* or *Smash, in Parallel*. *Just the Tubes* is dirt without compression.

More: [2k2m](../brain/cells/tube2k2m.md).

## 3630

![3630](images/fx-comp3630.png)

[![Listen: 3630, Drum Smash](sounds/fx-comp3630.avif)](sounds/fx-comp3630.webm)

The Alesis 3630, the cheap grey compressor behind much French house. Two channels, each with a compressor and a gate.

| Control | What it does |
|---|---|
| **THRESHOLD**, **RATIO** | where it starts, and how firmly |
| **ATTACK**, **RELEASE** | how fast. They work with the detector on PEAK only |
| **DETECTOR** | RMS is smooth, PEAK quick |
| **KNEE** | SOFT starts gently, HARD at once |
| **GATE THR**, **GATE RATE** | silences what is below the threshold, and how fast it shuts |
| **OUTPUT** | 24 dB up or down |
| **STEREO LINK** | channel A sets both sides. Leave it on for stereo sounds |
| **SIDECHAIN** | listens to another track |
| **LEVEL** | -10 dBV drives it harder than +4 dBu |

Start from *French Pump* on the whole mix, *Bus Glue* on drums, *Noise Gate* on a noisy input, *Duck by Sidechain*.

More: [3630](../brain/cells/comp3630.md).

## BBE 362

![BBE 362](images/fx-bbe362.png)

[![Listen: BBE 362, Loudness Smile](sounds/fx-bbe362.avif)](sounds/fx-bbe362.webm)

The Sonic Maximizer. Two knobs that make dull sounds fresh.

| Control | What it does |
|---|---|
| **LO CONTOUR** | more weight at the bottom |
| **PROCESS** | more brightness at the top, the more the louder it gets |
| **FUNCTION** | BYPASS or PROCESS, to compare |
| **INPUT**, **OUTPUT** | the levels. **CLIP** lights when it is too hot |

Use it on old samples and dark synths. A little is enough. Start from *Gentle Lift*, *Drum Bus* or *Synth Sheen*.

More: [bbe362](../brain/cells/bbe362.md).

## RIOT

![RIOT](images/fx-riot.png)

[![Listen: RIOT, Break Smasher](sounds/fx-riot.avif)](sounds/fx-riot.webm)

A drum compressor with teeth: it squeezes, shapes the hit, distorts and pumps, all in one.

| Control | What it does |
|---|---|
| **SENS** | how soon it takes hold |
| **RATIO** | from nothing to LIMIT. Past that is **NUKE**: loud hits come out quieter than the room between them |
| **ATTACK**, **RELEASE** | how fast. With **SYNC** the release is a note length |
| **KEY LOW** | it hears less of the lows, so the kick does not push the rest down |
| **SIDECHAIN** | EXT listens to another track |
| **PUNCH**, **BODY** | the hit and its tail, more or less of each |
| **GATE** | cuts the tail |
| **BITE** | distortion that grows with the squeeze |
| **CRUSH** | the same with bits and samples |
| **WEIGHT**, **AT** | a lift in the lows, and where |
| **TONE** | darker or sharper |
| **PUMP**, **EVERY** | ducks in time with the music while it plays, without a sidechain |
| **AUTO**, **GAIN** | gives the level back by itself, or by hand |
| **CLIP** | a soft ceiling |

Start from *Glue the Kit* and *Kick Stays Free* on a drum group, *Break Smasher* on a loop, *808 Weight*, *Pump Four* on a
pad.

More: [riot](../brain/cells/riot.md).

## ENDLESS

![ENDLESS](images/fx-endless.png)

[![Listen: ENDLESS, Long Lead on a guitar](sounds/fx-endless.avif)](sounds/fx-endless.webm)

A sustainer. It hears the notes you play and holds them, for seconds or for ever. For guitars, leads and chords, not for
drums.

| Control | What it does |
|---|---|
| **LENGTH** | how long a note takes to die, 1 second to 2 minutes, then ENDLESS |
| **RING** | how much of the held note you hear |
| **BLOOM** | how slowly it swells |
| **DAMP** | the highs die first |
| **SENSE** | how quiet a tone it still takes |
| **NEW NOTES** | SWAP: a new note replaces the last. STACK: they pile up |
| **HOLD**, **CLEAR** | freezes what sounds now, so that you can play over it. Lets it all go |
| **OCT DOWN**, **OCT UP** | ghosts an octave below and above |
| **DRIFT**, **WIDTH** | makes it wander, and wide |
| **SUSTAIN**, **ATTACK** | a sustain pedal on your playing, and how much of the pick comes through |
| **GATE**, **HEAT**, **TONE** | silences hiss, adds overdrive, sets the brightness |

Start from *Long Lead*, *Magnet Bow*, *Frozen Chord* or *Bass Drone*.

More: [endless](../brain/cells/endless.md).

## FCOMP

![FCOMP](images/fx-fcomp.png)

[![Listen: FCOMP, FET 76 All Buttons Room](sounds/fx-fcomp.avif)](sounds/fx-fcomp.webm)

Fourteen compressors in one: tap a model at the left, and the panel becomes that one, with its own knobs and buttons and set as it
starts. What a model does not have is not there. Grey boxes are what its circuit fixes.

| Model | Try it on |
|---|---|
| **CLEAN** | anything: it does exactly what you set |
| **BUS G**, **BUS 25** | drums together, a whole mix: they glue |
| **FET 76** | voice, snare, bass: quick and bright. **ALL** is the famous abuse |
| **OPTO 2A**, **OPTO 3A**, **OPTO TUBE 1B** | voice, bass, pads: slow and smooth, few knobs |
| **MU 67**, **MU MASTERING** | a mix, strings: tubes that hold it gently |
| **DIODE 609**, **DIODE 54** | drums, guitars: thick, with a limiter behind |
| **OCTO** | from hardly there to **NUKE**, with distortion |
| **CONSOLE E** | single drums, voice: snappy |
| **BRICKWALL** | the end of a mix: nothing gets over CEILING |

The pictures, from the left: what comes out for what goes in, with a dot where your sound is; the last seconds, with what was taken
away hanging from the top; and the needle, how many decibels go now.

| Control | What it does |
|---|---|
| **THRESHOLD** (or **INPUT**, **PEAK RED.**) | where it starts, or how hard you push into it |
| **RATIO**, **KNEE**, **RANGE** | how much it holds back, how softly it begins, the most it may take |
| **ATTACK**, **RELEASE**, **HOLD** | how fast it grabs, lets go, and how long it waits before that |
| **LOOKAHEAD** | sees peaks coming. The track is then 5 or 20 ms late |
| **SC HIGH-PASS**, **SC TILT** | what it listens to: without the lows a kick does not push the rest down |
| **EXT KEY**, **LISTEN** | listens to another track; lets you hear what it listens to |
| **STEREO LINK**, **STEREO MODE** | both sides together or each alone; or middle and sides |
| **VOICE**, **DRIVE** | the colour of its circuit, and how much |
| **MAKEUP** (or **GAIN**, **OUTPUT**), **AUTO MAKEUP** | makes up for the lost level |
| **MIX** | under 100 % the plain sound comes through beside it; some models go over 100 % |
| **DELTA** | hear only what is taken away |
| **QUALITY** | HQ is the cleanest and costs most |

Two quick taps on a knob put it where that model starts. Each model has presets, by its name: *FET 76 Vocal Grab*, *BUS G Drum Bus Snap*.

More: [fcomp](../brain/cells/fcomp.md).

## DRIVE

![DRIVE](images/fx-drive.png)

[![Listen: DRIVE, Muff Wall on a guitar](sounds/fx-drive.avif)](sounds/fx-drive.webm)

Seven distortions behind the same knobs.

| Control | What it does |
|---|---|
| **MODEL** | CLIP is hard, DIODE and GERM softer, RAT rough, MUFF a wall of fuzz, FOLD folds the wave and rings, TBEND an old fuzz |
| **DRIVE** | how much |
| **TONE** | dark to bright |
| **GATE** | silences the noise between notes |
| **LO CUT**, **HI CUT** | takes away lows and highs |

Use LO CUT on a bass and mix the plain sound back in, so that it keeps its bottom. Start from *Germanium Warmth*,
*Rat*, *Muff Wall*, *Wavefolder*, or *Drum Crunch, in Parallel*.

More: [drive](../brain/cells/drive.md).

## OPENRIG

![OPENRIG](images/fx-openrig.png)

[![Listen: OPENRIG, Tight Metal on a guitar](sounds/fx-openrig.avif)](sounds/fx-openrig.webm)

Three guitar pedals in a row: green, then drive, then black. Tap the round footswitch of each to switch it on. At the start
only the black one is.

| Pedal | Controls |
|---|---|
| **GREEN** | an overdrive: **DRIVE**, **TONE**, **TIGHT** (less lows), **LEVEL**, and three **VOICING**s: CLASSIC, FAT, ASYMMETRIC |
| **DRIVE** | **DRIVE**, **TONE**, **BASS**, **LEVEL**, and a **MODE** from BOOST over OVERDRIVE and DISTORTION to FUZZ |
| **BLACK** | a distortion: **DIST**, **TONE**, **LEVEL**, and **DIODES**: SILICON, LED (louder, more open) or NONE |

**INPUT** gives more dirt without much more level. The display on a pedal steps through that pedal's own presets.

Start from *Classic Green*, *Tight Metal* (green into black), *Black Box*, or *Bass Fuzz, in Parallel*.

More: [openrig](../brain/cells/openrig.md).

## 2K2DRIVE

![2K2DRIVE](images/fx-tube2k2drive.png)

[![Listen: 2K2DRIVE, Crunch](sounds/fx-tube2k2drive.avif)](sounds/fx-tube2k2drive.webm)

A distortion pedal with one Soviet valve at 150 volts. Turned up it goes from warm over crunch to a squashed fuzz. A lamp beside a
light-sensitive resistor can turn the drive for you, so that loud playing distorts more.

| Control | What it does |
|---|---|
| **INPUT** | how hot the sound goes in. Turn it down for a loud track that should stay clean |
| **DRIVE** | how hard the valve is pushed. On the last stretch it chokes: the sound gets smaller and rougher |
| **FOLLOW** | the loudness lights the lamp, and the lamp adds drive |
| **CV** | lights the lamp by hand, or from a [modulation](mod.md) |
| **RED**, **GREEN**, **BLUE** | the lamp's colour. Green acts most and quickest, red is softer, blue is weak and slow |
| **TRACK**, **SIDE** | what the lamp follows: this track, or another one |
| **SCREEN** | how the valve is fed. Low starves it: earlier and more crooked distortion |
| **TREBLE**, **LOW**, **GAIN** | the tone and the level behind the valve |
| **MONO**, **STEREO** | one pedal or two. MONO takes half the processor time |

The pictures show the lamps, the valve and its voltages as they move. Start from *Edge of Breaking Up*, *Crunch* or *Fuzz on One Pentode*, *Drum
Dirt* on drums, *Snap Green* for hits that bite.

More: [2k2drive](../brain/cells/tube2k2drive.md).

## METASONIX

![METASONIX](images/fx-metasonix.png)

[![Listen: METASONIX, TX-2 Ream Scream](sounds/fx-metasonix.avif)](sounds/fx-metasonix.webm)

Four valve boxes by Metasonix, made to abuse sound. The panel is in Russian, with English under it. The names are the maker's.

| Unit | What it is | Its knobs |
|---|---|---|
| **TX-1 Agonizer** | a distortion that chokes | LEVEL, GRIND, STRANGLE, POUND, SUCKBASS |
| **TX-2 Butt Probe** | a distortion that can howl by itself | LEVEL, REAM, SCREW, FIST |
| **TM-1** | a waveshaper and ring modulator | LEVEL, PULSE TUNE, BEAM SCREEN, CARRIER TUNE, CARRIER LEVEL, RANGE. The carrier is its own, or another track |
| **TM-7 Scrotum Smasher** | a fuzz that sputters | SCROTUM, MEGA SCROTUM, SCROTUM UP YA ASS, DOUBLE SCROTUM, SMASH |

| For all | What it does |
|---|---|
| **B+** | the voltage of the valves. Low starves them |
| **CV**, **CV JACK** | a control voltage: none, from a knob, or from another track |
| **OUTPUTS** | both jacks, or one of them |

Do not try to work out the knobs: take a preset and turn one. They act on one another. *TX-1 Suckbass Fuzz* suits a bass, *TM-1 Ring
Mod* a drum loop, *TM-7 Smash* anything you no longer need. Each unit takes much processor time, so use one or
two.

More: [metasonix](../brain/cells/metasonix.md).

## VACMOD

![VACMOD](images/fx-vacmod.png)

[![Listen: VACMOD, Bell Ring on electric piano](sounds/fx-vacmod.avif)](sounds/fx-vacmod.webm)

A valve ring modulator: it multiplies two sounds, for bells, robots and tremolo. A small square-wave synth, the Atari Punk
Console (APC), is built in.

| Control | What it does |
|---|---|
| **CARRIER** | what it multiplies with: the left side of the sound, or a **SINE** |
| **MODULATOR** | the right side of the sound, or the APC, free or in step |
| **SINE FREQ** | the pitch of the sine. Low is a tremolo, high a bell |
| **CAR LEVEL**, **BALANCE** | how much carrier, and how much of it leaks through |
| **DRIVE**, **CLIP** | how hard, and what clips: CLEAN, SILICON, SCHOTTKY |
| **FEEDBACK** | leads the output back in |
| **PITCH**, **PULSE** | the two knobs of the APC |
| **PLAYED**, **GATE / HOLD**, **BEND** | the APC follows notes, patched on [ROUTING](mix.md#midi) |

The result is mono. Start from *Slow Wobble*, *Bell Ring*, *Robot Voice* or *Atari Punk*.

More: [vacmod](../brain/cells/vacmod.md).

## PS-101

![PS-101](images/fx-ps101.png)

[![Listen: PS-101, Tape Flange Sweep](sounds/fx-ps101.avif)](sounds/fx-ps101.webm)

After the Eventide Instant Phaser of 1971, the first phaser in a rack. It sounds like tape flanging.

| Control | What it does |
|---|---|
| **FUNCTION** | what moves it: MANUAL (you), OSCILLATOR (by itself), ENVELOPE (the loudness), REMOTE (a [route](mod.md)) |
| **MANUAL** | the position, by hand |
| **OSCILLATOR** | the speed, 0.1 to 10 Hz |
| **THRESHOLD**, **RELEASE** | for the envelope: how loud a sound opens it fully, and how fast it falls back |
| **DEPTH** | right: the deepest notches. Left: only the shifted sound, which wobbles in pitch |
| **ENV FROM** | the envelope follows this track, or another |
| **OUTPUTS** | MAIN+AUX makes a wide picture from one unit. TWO UNITS gives each side its own |
| **EFFECT** | OUT or IN, to compare |

Start from *Tape Flange Sweep* on a whole mix or hats, *Drum Bus Follower*, *Vibrato*, *Pseudo Stereo*.

More: [ps101](../brain/cells/ps101.md).

## CHORUZ

![CHORUZ](images/fx-choruz.png)

[![Listen: CHORUZ, Talking Flanger](sounds/fx-choruz.avif)](sounds/fx-choruz.webm)

A chorus, ensemble and flanger that listens: play louder or higher, and it moves differently. For guitars, basses, leads and
pads.

In the middle of the panel is the patch bay. **Pull a cable** from DYN (how loud you play) or PITCH (how high) to MIX, RATE, DEPTH or
FEEDBACK. A tap on a jack goes through DYN, PITCH and no cable. The bar beside it says how far the cable moves the knob: right is up,
left is down.

| Control | What it does |
|---|---|
| **CHOR**, **ENS**, **FLAN** | one voice, three voices, or the jet sound |
| **SHAPE** | how it swings: SAW, SINE, RAMP |
| **RATE**, **SYNC** | how fast. With SYNC in lengths of notes, always the same way in the bar |
| **DEPTH**, **FEEDBACK**, **WIDTH** | how far it swings, how much it whistles, how wide it is |
| **THRESHOLD** | how loud you play before DYN does something: the yellow line. **SET LEVEL**: play your loudest, then tap it |
| **FAST**, **RISE**, **GATE** | DYN follows you, climbs while you stay loud, or is all or nothing |
| **RELEASE** | right: DYN stays up for a while. Left: it falls sooner |
| **SIDECHAIN** | EXT: DYN and PITCH listen to another track |
| **NOTE**, **AIM**, **CENTRE** | PITCH answers to one note, or turned further to those around, above or below it. **SET NOTE**: play the note, then tap it |
| **TONE** | PITCH answers to bright sounds instead |
| **V/OCT** | PITCH follows the note like a keyboard on a modular |
| **RAMP** | PITCH glides |
| **SUM**, **EXT**, **ALT** | what the cables do: add, start or stop a second wobble, or go between two settings |
| **INTO**, **WET**, **MIX** | how the effect is mixed in. INTO lets it ring on |
| **WANDER**, **BIT ROT**, **STARVE**, **HUM**, **SHORT** | faults, for when it sounds too good |

Start from *Slow Eighties* or *Wide Ensemble* on a pad, *Loud Is Dry* on a lead, *Bar Sweep* on hats, *Only This Note* on a bassline.

More: [choruz](../brain/cells/choruz.md).

## DING DONG

![DING DONG](images/fx-dingdong.png)

[![Listen: DING DONG, Church Bells on electric piano](sounds/fx-dingdong.avif)](sounds/fx-dingdong.webm)

A ring modulator with two transformers and four diodes, as in the radios and studios of the fifties. It multiplies your sound by a
second tone, the carrier. What you played is gone, and bells, robots and broken radios come out.

| Control | What it does |
|---|---|
| **OSC**, **NOTE**, **SIDE** | the carrier: a tone of its own, a tone that follows the notes you play, or another track |
| **FREQ** | the tone's pitch with OSC. Very low it is a tremolo |
| **INTERVAL** | semitones away from the note, with NOTE. 12 and 19 stay in tune |
| **GLIDE** | how slowly the pitch moves |
| **WAVE** | the tone's shape: SINE is clear, SQUARE harsh |
| **SPREAD** | a different pitch left and right |
| **SIGNAL**, **CARRIER** | how hard each goes into the diodes. A weak carrier rasps |
| **DIODES** | 1N34A is the old, soft one. BAT46 is cleaner. 1N4148 lets only loud sounds through |
| **MISMATCH**, **NULL** | with diodes that are not alike, the carrier leaks through as a quiet tone. NULL finds the quietest point |

With NOTE the notes come from the track's own synth. With SIDE and no cable it is silent. Start from *Church Bells* on a piano, *Robot at
the Door* on a voice, *Gong* on drums, *Follow the Keys* on a synth.

More: [dingdong](../brain/cells/dingdong.md).

## REVERB

![REVERB](images/fx-plate.png)

[![Listen: REVERB, Cathedral](sounds/fx-plate.avif)](sounds/fx-plate.webm)

A plate reverb, from a small room to a cathedral. The one to begin with.

| Control | What it does |
|---|---|
| **PREDELAY** | the gap before the reverb, up to 100 ms. It keeps the sound itself clear |
| **DECAY** | how long it rings |
| **DAMP** | how fast the highs die: a darker room |
| **SIZE** | how large the room is |
| **MOD** | makes the tail move a little |

On a bus use *All Wet, for a Send*. In a strip: *Drum Room*, *Vocal Plate*, *Snare Splash*, *Long Hall*, *Endless Pad*.

More: [reverb](../brain/cells/plate.md).

## BBD

![BBD](images/fx-bbd.png)

[![Listen: BBD, Juno-106 Chorus I+II](sounds/fx-bbd.avif)](sounds/fx-bbd.webm)

A delay made of a chain of capacitors, as in old chorus and echo boxes. Short it is a chorus or a flanger, long a dark
echo.

| Control | What it does |
|---|---|
| **TIME** | 0.5 ms to 1 s |
| **STAGES** | the length of the chain. Fewer make a long delay darker and rougher |
| **FEEDBACK** | repeats, either way up. Left of the middle sounds hollow |
| **AGE**, **DRIVE** | an old chip, and a hot one |
| **RATE**, **DEPTH**, **SPREAD** | the movement: how fast, how far, and how different on both sides |
| **TONE** | the highs |

Start from *Juno-106 Chorus I* on pads, *Jet Flanger*, *Vibrato*, *Slapback*, *Dark Echo*.

More: [bbd](../brain/cells/bbd.md).

## SPRING

![SPRING](images/fx-spring.png)

[![Listen: SPRING, Surf Drip on a guitar](sounds/fx-spring.avif)](sounds/fx-spring.webm)

A spring reverb, as in a guitar amplifier: it splashes and drips.

| Control | What it does |
|---|---|
| **DRIVE** | how hard the springs are hit |
| **PREDELAY** | the gap before it, up to 200 ms |
| **KNOCK** | kicks the tank: thunder on a button |
| **LENGTH** | the length of the springs. Long ones drip slower |
| **DECAY**, **DAMP** | how long it rings, and how dark |
| **SHAPE** | the chirp of the springs. In the middle there is none |
| **SCATTER**, **CHAOS** | how different the springs are in length, and how much they wander |
| **TONE**, **WIDTH** | bright or dark, narrow or wide |

Start from *Surf Drip* on a guitar, *Dub Spring* on a snare or a chord, *Amp Combo*, *Kick The Tank*.

More: [spring](../brain/cells/spring.md).

## QUADRAVERB

![QUADRAVERB](images/fx-quadraverb.png)

[![Listen: QUADRAVERB, its first program: EQ, chorus, delay and reverb](sounds/fx-quadraverb.avif)](sounds/fx-quadraverb.webm)

The Alesis Quadraverb of the late eighties, with its 90 programs. Up to four effects at once: EQ, pitch, delay and
reverb. It needs the unit's own ROM, which has to be installed in the brain.

| Control | What it does |
|---|---|
| **<** program **>** | steps through the programs. A tap on the name opens the list |
| the blocks | EQ, pitch, delay, reverb and so on. Tap one for its values |
| the configuration | which effects are in it. LEZLIE is a rotating speaker, RING and RESO are strange, SAMPLING plays 1.55 seconds back |
| **DIRECT** | KILLED leaves only the effect. Use that on a bus |
| **HISS** | the noise of the real one |
| **RESET** | the program as it was |

Values you changed are lit. Two quick taps on one give it back to the program. Choosing a program gives all of them back.

Start from *10 SMALL ROOM*, *23 SML TIGHT GATE* on a snare, *34 CHORUS ROOM*, *38 LOOSE LEZLIE* on an organ. *Send Hall* and *Send Plate* are for
a bus.

More: [quadraverb](../brain/cells/quadraverb.md).

## LEX 224

![LEX 224](images/fx-lex224.png)

[![Listen: LEX 224, 07 Concert Hall](sounds/fx-lex224.avif)](sounds/fx-lex224.webm)

The Lexicon 224 and 224XL, the large studio reverbs of around 1980. Long, soft and wide. It needs the units' own ROMs, which have to be
installed in the brain.

| Control | What it does |
|---|---|
| the program keys | halls, plates, rooms, and some echoes |
| **PAGE** and six faders | the values of the program, such as **BASS** and **MID** (how long lows and middle ring), **CROSSOVER** (where they meet), **TREBLE DECAY**, **DEPTH** (near or far) and **PREDELAY** |
| **SPACE** | runs the machine slower: longer and darker |
| **DIRT** | makes it coarser |
| **MODULATION** | movement in the tail |
| **DECAY OPT** | a switch of the original, for the decay. Try both |
| **SPILLOVER**, **SPILL** | the old tail rings on when you change the program, and how long |
| **LEFT FROM**, **RIGHT FROM** | which of the machine's four outputs you hear on each side |
| **DARK HALL** | only for that program. RUNAWAY lets it grow without end |

Two quick taps on a fader give it back to the program. Start from *07 CONCERT HALL* on pads, *02 VOCAL PLATE*, *SNARE PLATE 224*, *FROZEN LAKE*.
It suits a bus.

More: [lex224](../brain/cells/lex224.md).

## DELAY

![DELAY](images/fx-delay.png)

[![Listen: DELAY, Dub Echo](sounds/fx-delay.avif)](sounds/fx-delay.webm)

Four echoes at once, each with its own time, place and filter, up to 40 seconds of memory.

| For all | What it does |
|---|---|
| **FREE / SYNC** | times in milliseconds, or in notes |
| **TIME** | all four together, from a quarter to four times as long |
| **TAPE / FADE**, **GLIDE** | whether a new time bends the pitch or fades over, and how slowly |
| **SEND** | how much goes in. Pull it down and the echoes go on alone |
| **FEEDBACK** | how often they come again. Over 100 % they grow |
| **CROSS** | swaps the sides at each repeat |
| **LOW CUT**, **HIGH CUT**, **DRIVE** | each repeat gets thinner, darker, dirtier |
| **FREEZE** | what is in it goes round for ever |
| **RATE**, **DEPTH**, **PHASE**, **LFO > CUT** | an LFO on the times and on the filters |
| **CUTOFF**, **RESO** | the filters of all four |
| **SPREAD**, **DUCK** | wider, and quieter while you play |

| For each **TAP** | What it does |
|---|---|
| **TAP n** | on or off |
| **OFF LOW BAND HIGH NTCH** | its filter |
| **TIME**, **LEVEL**, **PAN** | when, how loud, where |
| **FEED** | how much of it goes round again |
| **CUTOFF**, **RESO**, **MOD** | its own filter values, and how much the LFO moves it |

Start from *Dotted Eighth*, *Ping Pong*, *Dub Echo*, *Worn Tape*, *Slapback*, *Wide Doubler*, *Ducked Lead*. MIDI controllers can play it:
patch them on [ROUTING](mix.md#midi). CC 64, a pedal, is FREEZE.

More: [delay](../brain/cells/delay.md).

## T-RESONATOR

![T-RESONATOR](images/fx-tresonator.png)

[![Listen: T-RESONATOR, Filters Talking](sounds/fx-tresonator.avif)](sounds/fx-tresonator.webm)

After the Jomox T-Resonator: two filters and two delays that feed each other. It turns a beat into pipes, basses and
voices. Many settings sound without any input. Side 1 is left, side 2 right.

| Control | What it does |
|---|---|
| **GAIN** | into it |
| **CUTOFF** | the filter of each side |
| **FEEDBACK** | right: resonance, and past half a whistle. Left: a deep, unstable bass |
| **MIX 2-1, 1-2** | sends one filter into the other |
| **FM 2-1, 1-2** | one filter shakes the other's cutoff: rough and wild |
| **DELAY IN** | how much of the delay you hear. At 0 it is out |
| **DELAY FB** | feeds the filters back into the delay |
| **PROGRAM** | what the delay is: chorus, flanger, two sorts of pipes (WAVE), two delays, two reverbs. The two **DELAY** knobs mean something else in each |
| **ENV-LFO**, **LFO RATE**, **ENV AMT** | a movement of the cutoffs, from the loudness or by itself |
| **ON** | the foot switch |
| **COMP** | evens it out |

Turn slowly: small steps change much. A limiter keeps it from getting too loud. Start from *Filtered Echo*, *Pipes*,
*Deep Drum Bass* or *Reverb with Teeth*.

More: [tresonator](../brain/cells/tresonator.md).

## RESONATOR

![RESONATOR](images/fx-resonator.png)

[![Listen: RESONATOR, Glass Marimba, struck by drums](sounds/fx-resonator.avif)](sounds/fx-resonator.webm)

After Rings by Mutable Instruments: the sound strikes strings, bars or bells that are not there. A dry click becomes a marimba.

| Control | What it does |
|---|---|
| the six models | MODAL (bars and bells), SYMPATH (strings that ring along), STRING, FM, SYMP QNT (tuned to chords), STR+VERB. **SYNTH** turns it into a string machine |
| **FREQUENCY** | the pitch, in semitones |
| **STRUCTURE** | what it is made of. In the SYMP models, the chord |
| **BRIGHTNESS**, **DAMPING** | bright or dark, long or short |
| **POSITION** | where it is struck |
| **STRIKE** | strikes it once |
| **STRUM ON THE BEAT** | strikes it each bar, half, quarter, eighth or sixteenth while the music plays |
| **VOICES** | how many notes may ring at once, 1 to 4 |
| **MIDI PITCH**, **MIDI STRUM** | notes from [ROUTING](mix.md#midi) set the pitch and strike it |
| **IN** | AUDIO: your sound strikes it. EXCITER: its own does. AUTO: yours while there is some |

Start from *Glass Marimba* on a hat, *Sympathetic Sitar*, *Chord Pad*, *Beat Pluck 1/8*. Tune FREQUENCY to your song.

More: [resonator](../brain/cells/resonator.md).

## COMB

![COMB](images/fx-comb.png)

[![Listen: COMB, Tuned E3 Drone](sounds/fx-comb.avif)](sounds/fx-comb.webm)

A very short delay that rings at a pitch. Simple, and cheap.

| Control | What it does |
|---|---|
| **FREQ** | the pitch |
| **NOTES** | FREQ stays on the notes of the scale. ANY PITCH lets it go anywhere |
| **FEEDBACK** | how sharply it rings |
| **MODE** | FWD: soft, hollow. BACK: rings like a string |

Start from *Metallic Snare Ring*, *Karplus Pluck A2*, *Tuned E3 Drone*, *Hollow Pad Color*. Let an LFO move FREQ for a flanger.

More: [comb](../brain/cells/comb.md).

## ALIENATOR

![ALIENATOR](images/fx-alienator.png)

[![Listen: ALIENATOR, Stepped Rate](sounds/fx-alienator.avif)](sounds/fx-alienator.webm)

After the Frostwave Sonic Alienator: an old 12-bit converter with its wires crossed.

| Control | What it does |
|---|---|
| **INPUT DRIVE** | how hard it is fed |
| **SAMPLE RATE** | from clean down to 100 Hz: whistling, then gravel |
| **MODE** | what goes wrong with the bits. MAG takes the small ones away, BIN one of them, FOLD folds the wave, SWAP mixes them up |
| **BITS** | how many are left, or which one is hit. You can tap the lamps too |
| **CUTOFF**, **RESO**, **ORIENTATION** | a filter before (PRE) or after (POST) the damage |
| **RHYTHM**, **PERIOD** | BLINK switches the damage on and off in time |
| **DEPTH**, **TARGET**, **SHAPE**, **LENGTH** | an LFO in time with the music, on rate, cutoff, bits or drive |

Start from *Twelve Bit Sampler* on drums, *Old Sampler, Pitched Down*, *Eight Bit Console*, *Acid Bits*, or *Dust, in
Parallel* for only a little.

More: [alienator](../brain/cells/alienator.md).

## DROP

![DROP](images/fx-drop.png)

[![Listen: DROP, Octave Down on a guitar](sounds/fx-drop.avif)](sounds/fx-drop.webm)

A pitch pedal: whole chords down two octaves or up one, rough on purpose.

| Control | What it does |
|---|---|
| **SHIFT**, **FINE** | semitones, and hundredths of one |
| **STEP** | SEMI: whole semitones. FREE: anywhere between |
| **DROP** | the foot switch |
| **GLIDE** | how long an octave takes. With it, the switch makes dives |
| **WINDOW** | short is tight and rough, long smooth and late |
| **SPLICE** | SMART hides the seams. RAW warbles |
| **RATE**, **BITS** | an old converter. OFF for clean |
| **TONE** | the highs |

Start from *Octave Down*, *Sub Under It* on a bass, *Power Chord*, *Detune*, *Slow Whammy Dive*, *Demon* on a voice. Put DROP on a gamepad's button with a
[route](config.md#mod).

More: [drop](../brain/cells/drop.md).

## GRAINS

![GRAINS](images/fx-grains.png)

[![Listen: GRAINS, Octave Shimmer](sounds/fx-grains.avif)](sounds/fx-grains.webm)

It keeps the last ten seconds and plays them back as a cloud of small pieces, from anywhere, at any pitch, backwards or
frozen.

| Control | What it does |
|---|---|
| **DENSITY** | how many pieces |
| **CHANCE**, **JITTER** | how many are left out, and how uneven they come |
| **SYNC**, **NOTE**, **RHYTHM** | the pieces come on the beat instead |
| **MUTE** | no new ones |
| **POSITION** | how far back they are taken from |
| **DRIFT** | spreads that place out |
| **FREEZE** | stops recording: the same ten seconds stay |
| **LENGTH**, **LEN RND** | how long a piece is, and how different |
| **SHAPE** | plucked, bell-like or swelling |
| **SPREAD**, **VOL RND** | left and right, loud and soft |
| **PITCH**, **PITCH RND**, **REVERSE** | higher or lower, scattered, and how many go backwards |
| **GAIN**, **FEEDBACK** | the level in, and the cloud fed into itself |

Start from *Soft Cloud* or *Octave Shimmer* on pads, *Sixteenth Stutter* on drums, *Two Bars Ago*. A slow LFO on POSITION walks through the past.

More: [grains](../brain/cells/grains.md).

## GLITCH

![GLITCH](images/fx-glitch.png)

[![Listen: GLITCH, Slice Salad](sounds/fx-glitch.avif)](sounds/fx-glitch.webm)

A pattern of up to 32 steps that breaks the sound in time with the music, one way for each step.

1. Tap an effect's pad to choose it.
2. Paint steps with it, two rows of sixteen. One stroke is one block: TAPE STOP takes all of it to stop.
3. Paint over a block with the same effect to take it out.

To play by hand, hold **HOLD** under a pad. It works at once, over the pattern.

| Pad | What it does |
|---|---|
| **STOP** | the tape stops |
| **RING** | multiplies with a tone |
| **RETRIG** | repeats the beginning |
| **SHUFFLE** | pieces of the past in disorder |
| **REVERSE** | backwards |
| **CRUSH** | bits and samples |
| **GATE** | chops |
| **ECHO** | echoes, cut off at the end of the block |
| **STRETCH** | slower, at the same pitch |
| **DRIVE**, **BBD**, **SPRING**, **DROP** | small versions of the effects of that name |
| **RANDOM** | a different one each time |
| **ERASE** | takes steps out |

| Control | What it does |
|---|---|
| **SEQ** | the pattern on or off |
| **A** to **D** | four patterns |
| **<** **>** | moves the pattern by a step |
| **ROLL** | throws a new one. There is no undo: **COPY** the old one first |
| **CLEAR** | empties it |
| the bars of the effect | its two or three settings, for example REPEAT, PITCH and DECAY |
| **STEP**, **LENGTH** | how long a step is, and how many are used |
| **AMOUNT** | the chance that a block is played. Turn it down for a rare surprise |
| **SEED** | which chances come out. The same number gives the same choices at the same place |
| **SMOOTH** | softens the seams |
| **SHAPE** | left: blocks fade out. Right: they swell |

Start from *Retrig at the Bar's End*, *Tape Stop Every Two*, *Gate Chop*, *Everything, Sometimes*. It is good on a drum group, and
on the master if you dare.

More: [glitch](../brain/cells/glitch.md).

## TUNER

![TUNER](images/fx-tuner.png)

A tuner for a guitar or a bass on an input strip. The sound goes through untouched.

| Control | What it does |
|---|---|
| **<** tuning **>** | STANDARD, HALF DOWN, DROP D, open tunings, seven strings, basses, or CHROMATIC for any note |
| **- A4 +** | the pitch of A, 440 Hz as a rule. A tap on it goes back there |
| **AUTO**, or a string | it finds the string itself, or listens for that one only |
| **MUTE** | nobody hears you tune |

Cyan is flat: tune up. Pink is sharp: tune down. When the string is right the note is whole and green, and it stands still.
Start from *Guitar* or *Guitar, Muted while Tuning*.

More: [tuner](../brain/cells/tuner.md).
