# DRUMS: the drum tracks

[Manual](README.md) · before: [the front page](README.md) · next: [ACID](acid.md)

DRUMS is the step sequencer for everything that is hit. A row is a track, a hexagon is a step. A track plays a sample,
a synthesised drum, one voice of a drum machine, or a note to another instrument.

![The DRUMS page: a kit's tracks, sixteen steps each](images/drums.png)

## Starting from an empty project

After **EMPTY** (see [sessions](README.md#sessions)) there are no tracks.

1. Tap **+ TAB**. The page ADD A DRUM TAB opens.
2. Tap a kit, for example TR-808. Each of its sounds gets a track.
3. Tap some steps, and press play.

For single tracks instead of a kit, stay on **MAIN**, tap **+ ADD TRACK** and choose SAMPLER, DRUMSYNTH or MIDI.

## What is on the page

| Element | What it does |
|---|---|
| tabs at the top | **MAIN** has your single tracks. Each kit or machine has a tab of its own. **+ TAB** adds one |
| big hexagon at the left | the track: its number, its sound and its kit. Tap: its page opens under it. Tap again: closed. Hold: remove the track |
| the sixteen hexagons | the steps of the bar you see, shaded beat by beat |
| **+ ADD TRACK** | a new track. On the tab of an empty kit it takes the next sound |
| position bar | the four sections are the four pages of 16 steps. Tap one to see it. The one in the orange frame is shown |

What a step shows:

| You see | It means |
|---|---|
| a coloured hexagon | it plays. The stronger the colour, the louder |
| a small hexagon | it lies past the track's length and is not played |
| a hexagon in pieces | STUTTER: it repeats |
| a ring around it | it was moved in time, or it is the one playing now |

There is room for 64 sampler tracks, 16 drum synth tracks and 16 MIDI tracks. A track can have 64 steps.

## Steps

| Gesture | What happens |
|---|---|
| tap | the step goes on or off |
| drag sideways | paints: every step you cross becomes what the first one became. You can go over other tracks too |
| drag up or down | scrolls the page |
| hold | opens the step's menu |
| hold, then a second finger on the same step | moves it earlier or later, by up to half a step. It snaps to ON GRID |

### The step's menu

![A step's menu](images/drums-step.png)

Each petal is a value for this step alone. Drag it up or down. Tap it to put it back. A tap in the middle switches the step
on or off, and a tap outside closes the menu.

| Petal | What it does |
|---|---|
| **VEL** | how hard, 0 to 100 %. Use it for accents and ghost notes |
| **PITCH** | up to 12 semitones up or down |
| **CUT** | the filter, against the track's setting |
| **RESO** | the resonance, against the track's setting |
| **DECAY** | longer or shorter than the track |
| **STUTTER** | the hit repeated, 1 to 16 times within the step |

The row **INPUT** underneath mixes the step with the audio input. RING L and RING R multiply the two, which sounds metallic.
AM L and AM R let the input shape the volume. DEPTH is how much. The tracks of machines do not have this row.

## A track's page

![A sampled track opened: its sound, filter and envelope](images/drums-track.png)

These are on the page of nearly every track:

| Control | What it does |
|---|---|
| **LEN** | how many steps the track has, 1 to 64 |
| **DIVISION** | how long a step is: 1/32 to 1/4, with triplets (T). Tracks with other lengths or divisions run against each other |
| **MUTE** | silences the track. Its steps stay |
| **OUT** | a number from 1 to 8 that is kept with the track. To send a track to an output, use its strip on [MIX](mix.md) |
| **MIDI OUT** | also sends each hit as a note: destination, channel (CH) and note. OFF: nothing is sent |
| **+ PARAMETER LOCK** | adds a lane that changes one value step by step, see [below](#parameter-locks) |

### Sampler tracks

| Control | What it does |
|---|---|
| machine button | the kit the sound is from |
| sound button | the sound. A tap in the list puts it on the track and plays it. The list stays open, so you can try several |
| **VELOCITY** | the level of the whole track, 0 to 127 |
| **FILTER** | OFF, LP (takes away the highs), HP (the lows), BP (both) |
| **CUTOFF**, **RESO** | where the filter works, and how much it stresses that point |
| **ATTACK**, **DECAY**, **SUSTAIN**, **RELEASE** | the volume over time. A short DECAY makes a sound tight |

## Kits

![A new kit tab](images/drums-tabs.png)

**+ TAB** lists, from the top: **EMPTY (CUSTOM)**, the drum machines with their own outputs, then the kits with the number
of their sounds. If packs of old drum machines are installed, their makers are listed at the left.

A kit takes one sampler track for each sound. The tracks are put into a group on the mixer that carries the kit's name. If
there are not enough free tracks, a message says so. The remaining sounds can still be chosen on any of its tracks.

![The picker of kits](images/drums-machines.png)

At the top of a kit's tab:

| Button | What it does |
|---|---|
| **SAVE AS PACK** | saves the kit under a name. It is then in the list like the others |
| **REMOVE TAB** | takes the kit away, with its tracks, steps and mixer settings. It asks first: KEEP or REMOVE |

To build a kit of your own, choose EMPTY (CUSTOM), add tracks, pick their sounds, then SAVE AS PACK.

A MIDI keyboard or pads play the tracks of the tab you are looking at.

## Groove

The GROOVE part of a track's page makes a stiff pattern move. It changes level, decay, tone and timing around the bar, and
leaves the steps themselves alone.

| Control | What it does |
|---|---|
| the long button | the presets, by the sound they are meant for: any, closed hat, open hat and ride, kick, snare and clap, percussion |
| **AMOUNT** | how much of it all, up to 150 % |
| **LEVEL**, **DECAY**, **TONE**, **TIME** | how much each of the four takes part. DECAY and TONE can also go the other way |
| **HUMANIZE** | small differences by chance |
| **LOOP** | after how many bars those repeat: 1, 2, 4, or NEVER |
| **DICE** | other chances |
| **MAKE-UP** | brings back the level that the groove takes, up to 6 dB |
| **SWING** | delays every second step, 50 to 75 %. 66 % is a triplet feel. It also works with the groove OFF |

The bars show one bar of groove: the height is the level, the width the decay, the place the timing. On a sampler track TONE is only heard
with the FILTER on. On a MIDI track the level becomes velocity, the decay the length of the note, and TONE controller 74.

Start with a preset on the closed hat, at 60 % or so. That does more than swing on everything.

## Parameter locks

A parameter lock gives a value of the sound another setting on chosen steps: the filter opens on step 7, the snare is longer
once a bar.

![The list of what can be locked](images/drums-locks.png)

1. Open the track's page and tap **+ PARAMETER LOCK**.
2. **LOCK WHAT?** lists the values. Choose one.
3. A lane appears under the track, with as many steps as the track.

| On the lane | What it does |
|---|---|
| tap a step | the lock on or off. It takes the value you used last |
| drag up or down | the value |
| drag sideways | paints |
| hold a step | VALUE and STUTTER for this step. Tap VALUE for the setting the track has now, STUTTER for 1 |
| tap the lane's name | lock something else |
| hold the lane's name | remove the lane |

| Track | What can be locked |
|---|---|
| sampler | SOUND, VELOCITY, CUTOFF, RESO, ATTACK, DECAY, SUSTAIN, RELEASE |
| drum synth | every control of its model |
| a machine's | every control of the machine, and VELOCITY |
| MIDI | none |

Good to know:

- A lock also works on a step without a hit. It then changes what is still ringing.
- SOUND on a sampler track plays another sample on that step: one track, several drums.
- With two lanes on the same value the lower one wins.
- The locks of a muted track do not run.
- Mixer faders cannot be locked. Use [MOD](mod.md) for those.

## Drum synth tracks

A drum synth track makes its sound instead of playing a sample, so every part of it can be turned.

![A drum synth track opened](images/drums-synth.png)

**MODEL** chooses the synth and **PRESET** a sound to start from. The preset list plays each one as you tap it and stays
open. CUSTOM means that the model was changed and no preset fits.

![The drum synth's models](images/drums-models.png)

| Model | What it is | Good for |
|---|---|---|
| **ATTACK** | two oscillators, ring modulation, noise, filter, two envelopes, two LFOs | electronic drums of any kind |
| **BLAST** | two operators of FM, as on an old sound card | hard, cheap, digital drums |
| **GEONKICK** | a kick drum laboratory with three oscillators | kicks: 102 presets |
| **WEIRD** | one oscillator and noise | odd percussion |
| **BELL** | the cowbell of an 808 | cowbells, and what they become with DRIVE |
| **MESH** | a model of something struck or bowed | drums, bars, plates, bowls that do not exist |
| **ACOUSTIC** | a real drum kit, rebuilt so that it can be changed | natural kicks, snares, toms, cymbals |

### ATTACK

[![Listen: ATTACK, electronic drums out of oscillators](sounds/drums-attack.avif)](sounds/drums-attack.webm)

| Box | Controls |
|---|---|
| **OSCILLATOR 1**, **2** | SHAPE: triangle, sine, square, saw, sample and hold, noise, or a sampled hat or crash. PITCH, DETUNE, and START, where the wave begins (PEAK gives a click). P MOD with P SRC: how much and by what the pitch moves. An envelope here makes the drop of a kick or tom |
| **FM** | oscillator 2 bends oscillator 1: metallic sounds |
| **MIXER** | OSC 1, OSC 2 and RING, the two multiplied |
| **CRACK** | repeats the start of the sound a few times, with SPEED and LENGTH. This is what makes a clap |
| **FILTER** | TYPE, CUTOFF, RESO, DRIVE, KEYTRK. Two CUTOFF MODs move it |
| **AMP** | VOLUME, its modulation, and TRANSP, which transposes the sound |
| **ENVELOPE 1**, **2** | ATTACK, DECAY, SUSTAIN, RELEASE, SHAPE. Number 2 is the volume |
| **LFO 1**, **2** | SPEED, SHAPE, SYNC to the tempo, ONE SHOT: once for each hit |
| **PAN** | left and right |

### The others

[![Listen: BLAST, two operators of FM](sounds/drums-blast.avif)](sounds/drums-blast.webm)

[![Listen: GEONKICK, kicks and bells](sounds/drums-geonkick.avif)](sounds/drums-geonkick.webm)

[![Listen: WEIRD, a beat of one oscillator and noise](sounds/drums-weird.avif)](sounds/drums-weird.webm)

[![Listen: BELL, the cowbell and what became of it](sounds/drums-bell.avif)](sounds/drums-bell.webm)

[![Listen: MESH, marimba, tom, steel tongue, a singing bowl](sounds/drums-mesh.avif)](sounds/drums-mesh.webm)

[![Listen: ACOUSTIC, a real kit, rebuilt](sounds/drums-acoustic.avif)](sounds/drums-acoustic.webm)

- **BLAST**: INSTRUMENT chooses BD, SD, TOM, HAT or CYM. OPERATOR is the sound, with WAVE, LEVEL, MULT, TUNE, FALL (the drop in
  pitch), ATTACK and DECAY. TREMOLO and VIBRATO move it. DRILL repeats it up to eight times. BEND, FREEZE and WIGGLE are for
  playing with while it runs.
- **GEONKICK**: pages MAIN and OSC 1 to 3. The curves of volume and pitch come with the preset; begin there.
- **BELL**: BITE is the stroke at the start, DECAY its length, then TONE, DRIVE, GAIN and TUNE.
- **MESH**: EXCITER is what hits it: STICK, MALLET, HAND, BRUSH or BOW. BODY is what is hit: MEMBRANE, TOM, BAR, MARIMBA, PLATE, BELL,
  BOWL or BLOCK. HARD and POSITION change the stroke, FREQ, DECAY and DAMP the body. The MESH part adds a second surface that rings with
  it.
- **ACOUSTIC**: DRUM chooses one of 13. Every knob at 50 % is the drum as it was recorded. SIZE, SHELL and DAMP change the drum, WIRES
  and RATTLE the snare, HUMAN makes no two hits alike.

## MIDI tracks

![A MIDI track opened](images/drums-midi.png)

A MIDI track makes no sound of its own. It plays a drum or a note of another instrument. It is teal in the list, and shows its
note and where it goes.

| Control | What it does |
|---|---|
| **VELOCITY** | how hard |
| **GATE** | how long the note is held |
| **MIDI OUT** | the destination, the channel and the note |

The destinations are the instruments that are switched on in [CONFIG](config.md) > MIDI. LEN, DIVISION and GROOVE work as on every
track. Parameter locks do not.

## The drum machines

Under **THE UNIT ITSELF, ITS OUTPUTS ON THE MIXER** the list + TAB has whole drum machines. There can be one of each. One that is here
already says HERE. A machine's tab has its panel on top and a track for each voice under it. Its outputs are strips on the
[mixer](mix.md), in a group of its own.

| Machine | Tracks | Sound | Needs files |
|---|---|---|---|
| **TR-707** | 15 | the Roland's own | yes |
| **HR-16:B** | 16 | the Alesis's own | yes |
| **R-100** | 24 | the Kawai's own | yes |
| **RY30** | 24 | the Yamaha's own | yes |
| **MACHINA** | 16 | synthesised | no |

Four of them play the memory of the original machine. Those files are not part of the instrument and must be put on it once.
The pages linked at the end say which ones.

The steps work as everywhere. PITCH, DECAY, CUT and RESO in a step's menu act on that hit only. CUT below the middle takes away highs, above it
lows. The page of a machine's track has VELOCITY, **HIT** (plays it), LEN, MUTE, DIVISION, MIDI OUT and GROOVE. Every
control of the machine can be locked.

### TR-707

![The TR-707](images/tr707.png)

[![Listen: TR-707, a house beat with its cowbell and toms](sounds/drums-tr707.avif)](sounds/drums-tr707.webm)

The display lights what plays on each sixteenth. Each of the ten faders is an output with its own mixer strip: BASS, SNARE, LOW, MID, HIGH,
RIM, CLAP, HAT, RIDE, CRASH. TRIM sets them all, from -24 to +12 dB.

Sounds that share an output cut each other, as on the original: the two basses, the two snares, rim shot and cowbell, clap and
tambourine, the hats.

### HR-16:B

![The HR-16:B](images/hr16b.png)

[![Listen: HR-16:B, an electro beat](sounds/drums-hr16b.avif)](sounds/drums-hr16b.webm)

| Control | What it does |
|---|---|
| the 16 pads | a tap chooses a pad and plays it. The rest of the panel is about that pad |
| `-` sound `+` | one of 47 sounds. Tap the name for the list |
| **OUT 1**, **OUT 2** | which of the two stereo strips it goes to. All start on OUT 1 |
| **TUNE** | 32 steps, from an octave down to nearly an octave up |
| **PAN** | seven places |
| **LEVEL**, **TRIM** | the pad's level, the machine's level |

The three hats cut each other.

### R-100

![The R-100](images/r100.png)

[![Listen: R-100, a latin groove](sounds/drums-r100.avif)](sounds/drums-r100.webm)

The sounds stand in eight columns of three. A column shares one voice, so its three sounds cut each other.

| Control | What it does |
|---|---|
| **OUTPUT** | INDIV: the column's own output, OUT 1 to 8. STEREO: the stereo mix. BOTH: both |
| **TUNE** | 16 semitones |
| **PAN** | in the stereo mix only |
| **LEVEL** | the level |
| **SENS** | how much the velocity matters, 0 to 15 |
| **TRIM** | the level of the whole machine |

### RY30

![The RY30](images/ry30.png)

[![Listen: RY30, a slow break with congas](sounds/drums-ry30.avif)](sounds/drums-ry30.webm)

| Control | What it does |
|---|---|
| the pads | two banks of twelve, A to L. A tap chooses and plays |
| `-` voice `+` | one of 96 voices. Tap the name for the list |
| **KIT** `<` `>` | one of 12 factory kits, for the bank of the chosen pad. A star means it was changed; a tap on its name restores it |
| **STEREO**, **INDIV 1**, **INDIV 2** | the output |
| **PITCH** | two octaves up or down |
| **PAN**, **DECAY**, **FILTER**, **BAL**, **LEVEL** | the pad's sound. BAL is the balance of its two parts |
| **TRIM** | the level of the whole machine |

The names of the tracks stay those of the first kit, whatever you load.

### MACHINA

![The MACHINA](images/machina.png)

Sixteen tracks, each with one of 24 synthesised drums in three families: TRX, analogue style (cyan); EFM, frequency modulation (pink); GND, the bare
elements (yellow). It needs no files.

| Control | What it does |
|---|---|
| **KIT** `<` `>` | the next kit. A tap on its name opens the list of all sixteen. A kit sets all 16 tracks. YOURS: changed since |
| the drum's name | the list of drums for this track |
| **DRUM** | up to eight knobs, those of the drum: PTCH pitch, DEC decay, RAMP and RDEC the drop in pitch and its speed, NOIS noise, CLIP and more |
| **EFFECTS** | for each track: AMD, AMF tremolo; EQF, EQG one band of equaliser; FLTF, FLTW, FLTQ the filter; SRR a lower sample rate |
| **OUT** | DIST distortion, VOL, PAN, the output (MAIN or C to F) and TRIM |

| Kit | What it is |
|---|---|
| **TRX ROOM**, **ACID HOUSE**, **JUNGLE** | analogue style: plain, punchy with a clap in a room, tight and high |
| **SLOW BOOM**, **DEEP SEA** | long and low; soft and dark |
| **WAREHOUSE**, **RUST**, **BROKEN DAC** | hard and driven; ring modulation and dirt; a low sample rate |
| **FM GARAGE**, **GLASS BELLS** | frequency modulation: drums; things that ring |
| **ELECTRO ZAP**, **TIN TOYS** | laser toms and cowbell; an old game console |
| **MINIMAL DUST**, **LO-FI TAPE**, **DEEP FILTER** | clicks and air; the top gone; filters on everything |
| **HAND DRUMS** | congas, claves and shakers |

![MACHINA's kits](images/machina-kits.png)

[![Listen: MACHINA, the kit TRX ROOM; the sample rate falls at the end](sounds/drums-machina.avif)](sounds/drums-machina.webm)

[![Listen: MACHINA, eight of its kits](sounds/drums-machina-kits.avif)](sounds/drums-machina-kits.webm)

Every kit has the bass drum on 1, the snare on 2, the hats on 5 and 6 and the toms on 9 to 11, so change kits while a pattern plays.

The PITCH of a step turns PTCH. Drums without that knob, such as the clap and the hats, ignore it. MACHINA is made for parameter locks: put lanes on
PTCH, DEC and SRR.

## Tips

- Give the hats 12 or 15 steps and leave the kick at 16. The pattern takes several bars to come round.
- STUTTER on a lock lane makes the value jump within a step.
- To play along by hand, open the tab of the kit and use a MIDI controller.
- Effects for the drums are on [MIX](mix.md). A kit is a group there, so one effect can work on all of it.
- To record the pattern as sound, see [LOOP](loop.md).

More: [groove](../brain/groove.md) · [parameter locks](../brain/locks.md) · [packs of vintage machines](../brain/samples/vintage.md) ·
[TR-707](../brain/cells/tr707.md) · [HR-16:B](../brain/cells/hr16b.md) · [R-100](../brain/cells/r100.md) ·
[RY30](../brain/cells/ry30.md) · [MACHINA](../brain/cells/machina.md)
