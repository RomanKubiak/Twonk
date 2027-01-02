# Twonk: the user manual

Twonk is a live instrument: drums, basslines, synthesizers, a modular rack, a looper, a mixer with effects, and
pictures that follow the music, on one touch screen.

It is made of several machines. The **brain** is the one in front of you: its screen has everything, and it sequences, plays and mixes.
The **eyes** are a second computer that draws the video, and the **limbs** are the synth modules and outboard instruments that the brain plays.

You can do everything in this manual with the brain alone, except where it says otherwise.

A dark picture with a pink triangle is a sound example: tap it to hear it. An effect is heard without it first, then with it.

## Chapters

| Chapter | Page of the screen | What is in it |
|---|---|---|
| [README](README.md) | | this page: the screen, the gestures, the first ten minutes, sessions |
| [drums](drums.md) | DRUMS | kits, drum synths, drum machines, steps, groove, parameter locks |
| [acid](acid.md) | ACID | four 303s; an MC-202 and other mono synths to add |
| [poly](poly.md) | POLY | the big synths: M1, VIRUS C, VALVE, PRO-600, DEXED, JD-990 |
| [rack99](rack99.md) | 99€ | the modular rack |
| [notes](notes.md) | NOTES | the melodic sequencers |
| [roll](roll.md) | NOTES | the piano roll |
| [ton4ble](ton4ble.md) | TON4BLE | clips started on the beat, sets of them, songs recorded from playing them |
| [arrange](arrange.md) | ARRANGE | the whole song on tracks: clips, sound files, events, curves |
| [chip](chip.md) | CHIP | the sound chips |
| [loop](loop.md) | LOOP | recording and slicing loops |
| [ctrlr](ctrlr.md) | CTRLR | panels for outboard instruments |
| [drone](drone.md) | DRONE | drones |
| [mod](mod.md) | MOD | what moves by itself: LFOs, envelopes, controllers |
| [mix](mix.md) | MIX | strips, sends, groups, routing |
| [inserts](inserts.md) | MIX | the effects, one by one |
| [vj](vj.md) | VJ | the video |
| [config](config.md) | CONFIG | audio, MIDI, network, the look of the screen |
| [lan-audio](lan-audio.md) | CONFIG | the sound over the network to a computer with Linux or Windows |
| [controllers](controllers.md) | | MIDI and game controllers |

## The screen

Three parts are always there: the bar at the top, the position bar under it, and the tabs at the bottom. The page you
chose is in between.

![The screen, with the DRUMS page](images/drums.png)

### The top bar

From left to right:

| Element | What it does |
|---|---|
| play / pause | starts the music, or holds it where it is. Lit while it plays |
| stop | stops and goes back to the beginning |
| LOOP / SONG | what PLAY plays: everything round and round, or the song of the [ARRANGE](arrange.md) page |
| folder | opens a session |
| disk | saves the session. Lit while something is still being written: wait until it goes dark before you switch off |
| tempo | drag sideways: 40 to 300 BPM, in whole numbers. It does not jump to your finger |
| **SYNC** | whose clock counts |
| cards | the devices that are there now |
| at the right | PLAYING, PAUSED or STOPPED, and the position as bar, beat and sixteenth: 006.4.4 |

**SYNC** has three settings:

| Setting | What it means |
|---|---|
| **INT** | the brain's own tempo |
| **MIDI** | the brain follows a MIDI clock. You can choose it once a clock comes in. It says LOCK when it follows and WAIT when it does not. The tempo field then shows the tempo of the clock |
| **EXT** | not in use yet, always grey |

The **cards** show what is connected. A card is only there while its device is. You can hide each one in
[CONFIG](config.md) > UI.

| Card | What it shows |
|---|---|
| CPU | how busy the brain is, its temperature, the memory in use. The first line turns red from 70 °C. The bolt is yellow when the brain slowed itself down, red when it is too hot or its power supply is too weak |
| ODDY, EVO, PROPHET, XIAO | the synth modules: how busy they are, and how many voices sound |
| NET | other machines in the network that share the tempo |
| LIVE | the state of the live stream |

If the sound crackles, look at the CPU card first. Every synth and effect that you switch off or remove makes room.

### The position bar

Its four sections are the four pages of 16 steps of a pattern. The filled part moves with the music. On DRUMS the orange
frame is the page that you see. Tap a section to see another.

### The tabs

A tap opens a page. A tap on the tab of the page you are on takes it back to its start, for example out of a list or
an effect.

## Gestures

These are the same on all pages.

| Gesture | What it does |
|---|---|
| **tap** | a button works when you lift the finger. If you slide off before that, nothing happens |
| **drag a knob** | up for more, down for less. It moves from where it stands, it does not jump. On the dark, pixelled panels right is also more, and left less |
| **drag a fader** | the same: it moves with the finger and does not jump |
| **a horizontal slider** | goes to your finger at once. Those that have a middle stick a little there |
| **- name +** | the two ends step through the choices. A tap on the name opens the whole list |
| **drag a list** | scrolls it. So does the page of drum tracks |
| **double tap** | on the dark, pixelled panels (POLY, 99€, the drum machines, the effects) it puts a knob back to its default. The plain knobs and the mixer's faders do not have this |
| **hold** | about half a second. A step opens its menu; the hexagon of a drum track asks whether to remove the track; the name of a lock lane removes the lane |
| **two or more fingers** | each further finger can hold another knob or fader, so you can open a filter and turn up a delay together. Keyboards take chords |
| **two fingers on a step** | on DRUMS: moves the step in time |
| **two fingers on the piano roll** | moves the view; pinch to zoom |

**Small changes.** There is no fine mode. Drag slowly and not far: the value follows the way your finger goes, not its
speed.

**Lists.** A list of sounds, models or destinations fills most of the page. **SORT** orders it by A-Z, by CATEGORY, or in its OWN order, and
remembers that. Where there are several categories they stand at the left. **CLOSE**, or a tap outside, closes the list.

**Asking twice.** Buttons that throw something away, such as REMOVE, ask once more before they do it.

## The first ten minutes

You need the brain, and headphones or speakers. Start from nothing: tap the **folder**, then **EMPTY**. What was there
before is kept under AUTOSAVE.

### 1. A beat

1. On **DRUMS** tap **+ TAB** and choose a kit, for example TR-808. It lays out one track for each sound.
2. Tap play.
3. On the track of the bass drum tap steps 1, 5, 9 and 13.
4. On the closed hat put a finger on step 1 and drag to the right: that fills all the steps.
5. On the snare or clap tap steps 5 and 13.
6. Tap the hexagon of the hat track. Under GROOVE tap the long button, choose a preset for closed hats, and set AMOUNT
   to taste. Tap the hexagon again to close.
7. Hold a step of the hat, and drag **VEL** down in the menu that opens. Tap outside.

### 2. An acid line

1. Go to **ACID**. There are four 303s. On the panel of number 1 tap **POWER**.
2. Tap **RANDOM**, then **APPLY** so that it is lit. A line plays.
3. Tap **NEXT SEED** until you like it. Then tap APPLY again to switch it off, so that the line stays.
4. Turn **CUTOFF** and **RESO**. You can hold both at once, one with each hand.

### 3. An effect

1. Go to **MIX** and drag the strips to the left until you see **303-1**.
2. Tap **FX** on that strip, then **+ ADD EFFECT**.
3. Choose **SPACE** at the left, then **DELAY**, then one of its presets. A tap puts it in and you hear it.
4. Tap **CLOSE**. Turn the MIX knob of the delay, then CLOSE again to go back to the strips.
5. Balance the 303 against the drums with the faders.

### 4. Save it

1. Tap the **disk**.
2. Type a name, or keep the one it suggests.
3. Tap **SAVE**.

From here: put a filter on the drums ([MIX](mix.md)), let something move by itself ([MOD](mod.md)), add chords
([POLY](poly.md)).

## Sessions

A session is the whole state of the brain: patterns, sounds, mixer, effects, synths.

### Saving

![A session saved under a name](images/session.png)

| Element | What it does |
|---|---|
| list at the left | the sessions there are. Tap one to take its name |
| name | up to 24 characters. It suggests the next free one, such as SESSION-01 |
| keyboard | letters, digits, `-` and `_`. **DEL** takes off the last character |
| **SAVE** | saves. For a name that is already there it says **OVERWRITE** |
| **CANCEL** | back, without saving |

### Opening

| Element | What it does |
|---|---|
| **SESSIONS** | what you saved, with date and time |
| **AUTOSAVE** | what the brain saved by itself |
| **EMPTY** | starts from nothing |

A file marked DAMAGED cannot be opened. NO STORAGE AVAILABLE means that the brain finds no place to save to.

### What is saved by itself

The brain saves every 30 seconds if something has changed, and also when it is shut down and before it opens another session. It
keeps the last 20 states. When you switch it on, the last one is there again.

So if you opened the wrong session, or tapped EMPTY too soon: folder, **AUTOSAVE**, and take the newest. An autosave is
replaced in time, so give a name to anything you want to keep.

### What EMPTY does

| Page | After EMPTY |
|---|---|
| DRUMS | no tracks |
| ACID | the four 303s are there, switched off, without a pattern. The synths you added are gone |
| POLY, 99€ | nothing |
| NOTES | no sequencers |
| everything else | at its defaults |

The tempo and the settings of your outboard instruments stay.

More: [all technical documentation](../README.md) · [MIDI devices and clock](../brain/midi.md) · [the eyes](../eyes/c2.md)
