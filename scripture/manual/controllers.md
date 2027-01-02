# Controllers, screens and other hardware

[Manual](README.md) · before: [CONFIG](config.md)

What you can plug in or connect besides the touch screen, and what it gives you.

## MIDI controllers

Plug a keyboard or a controller into USB. It appears in [CONFIG > MIDI](config.md#midi), where each device has its
switches.

### Keys and pads

A keyboard plays **the instrument on the screen**: the 303 you look at, the synth on POLY, the chip, the drone. On DRUMS its notes
play the tracks of the kit tab. Pitch bend, mod wheel and the other controllers go the same way. Change the page, and
the keyboard plays something else. A note you hold still ends where it began.

- **PLAY** in CONFIG > MIDI switches this off for a device.
- To tie a keyboard to one instrument, whatever the screen shows, patch it on [MIX > ROUTING > MIDI](mix.md#midi).

### A computer's keyboard

Plug one into USB; there is nothing to switch on.

| Key | What it does |
|---|---|
| letters, digits | **write**, whenever a name, a search or the [MANGLER](acid.md#mangler)'s formula is open. ENTER is SAVE or DONE, ESC is CANCEL |
| Z S X D C V G B H N J M | otherwise they **play** the instrument on the screen: the row from Z is an octave, black keys above |
| Q 2 W 3 E R 5 T 6 Y 7 U | the octave over it. Both rows go on a little to the right |
| PAGE UP, PAGE DOWN | an octave higher or lower |
| SPACE | play and stop |
| F1 to F12 | the first twelve pages of the bottom bar |
| CTRL+Q | leaves the program |

Letters are those of a US keyboard. The piano goes by where a key lies, so it is the same on any. It plays at one strength. What it plays can be recorded like any other keyboard's.

### Knobs and faders

There is no MIDI learn: you cannot assign a controller by touching a knob on the screen and turning one on the
device. With **CONTROL** on in CONFIG > MIDI, these controllers have a fixed job:

| Controller | What it moves |
|---|---|
| CC 20 to 27 | the filter cutoff of drum tracks 1 to 8, when they play samples |
| CC 30 to 37 | the decay of the same tracks |

Three effects take controllers through a line on ROUTING: [DELAY](inserts.md#delay), [RIOT](inserts.md#riot) and
[ENDLESS](inserts.md#endless). For everything else use a gamepad or the XY pad, and a route.

### Over Bluetooth

A phone, a tablet or a computer can connect to the brain as to a Bluetooth MIDI device. Look for it in an app for
Bluetooth MIDI, not in the phone's own settings. It drives the same fixed controllers as above.

## Recording what you play

Under many sequencers there is a **REC** strip: in [ACID](acid.md) (Pro-One, Wasp, PIF, Laika) and in
[NOTES](notes.md) (the piano roll, 1601, Schaltwerk, Dark Time). One records at a time.

| Button | What it does |
|---|---|
| **STEP** | each key goes on the step with the red cursor, which then moves on. The music need not run. **REST** leaves a step empty, **TIE** holds the note one step longer, **BACK** goes back |
| **REALTIME** | the first key starts the music if it stands. Each key goes to the nearest step |
| **ONE VOICE**, **TWO VOICES**, **POLY** | one lane, two lanes (the lower key on the first), or whole chords, on the piano roll only |
| lane | where ONE VOICE writes |

| It says | What to do |
|---|---|
| *no keyboard is listened to* | switch **PLAY** on for your keyboard in CONFIG > MIDI |
| *not heard: ...* | the notes are recorded, but nothing plays them. The rest of the line says why |

To record sound instead of notes, go to [LOOP](loop.md).

## Gamepads

Game controllers, joysticks and small remotes for VR glasses work over Bluetooth: PlayStation, Xbox, Switch, 8BitDo and many
others. The hand controllers of Quest, Index, Gear VR and Daydream do not.

1. Go to [CONFIG > CONTROL](config.md#control) > **BLUETOOTH**.
2. Hold the button of the controller that pairs it, until it blinks.
3. Tap **SCAN**, then **PAIR** on its card. If it is not in the list, tap **SHOW ALL DEVICES**.

From then on it connects by itself when you switch it on. **DISCONNECT** lets it go, and **FORGET**, tapped twice, unpairs it.

At the right you see its controls move. Each can move a knob on the brain: pick it as a source in [CONFIG > MOD](config.md#mod), or for a
picture on [VJ](vj.md#its-parameters).

| Control | What it gives |
|---|---|
| sticks | the middle is half. Right and up is more |
| triggers | from nothing to full |
| buttons | off or on |
| D-pad | three positions each way |
| **TILT** | how the controller is held |
| **TURN** | how fast it is turned |
| **MOVE** | for remotes that act as a mouse: where it was moved to |

A route from a controller that is switched off waits for it and says NOT CONNECTED.

Try: right trigger to the cutoff of a filter on the master, 100 %. Tilt to SEND A of the snare.

## Bluetooth headphones

They play the master, besides the normal outputs.

1. Go to [CONFIG > AUDIO](config.md#audio) and tap **PAIR NEW**.
2. Hold the pairing button of the headphones until they blink.
3. Tap **SCAN**, then **PAIR** on their card. They play at once.

**LEVEL** is for them alone, and starts at 50 %. **NONE** in CONFIG > AUDIO stops playing to them.

Bluetooth is late, by about a fifth of a second. The page says by how much. Use them to listen to a mix, not to play. If **GAPS** goes up, you are too far
away or the radio is crowded. The brain still needs its sound card: without one there is no sound here either.

## The strip screen

A long, low touch screen of 8.8 inches beside the main one. It has pages of its own, so it can stay on the mixer
while you work elsewhere. If it is the only screen, it shows everything.

| Button | What it does |
|---|---|
| **MIXER**, **DRUMS**, **ROUTES**, **XY PAD** | the pages. It remembers the last one |
| **LIGHT** | how bright it is: 100, 50, 25 or 10 %. It only shows where the screen allows it |
| **FLIP** | turns the picture round, for a screen that is mounted the other way up |

### MIXER

![The strip screen: MIXER](images/strip-0.png)

The same strips as on [MIX](mix.md), for fingers: pan at the top, a wide fader, **M** for mute, **S** for solo, **FX** for the effects.
At the right the outputs and the master, whose **A** to **D** open the buses and **R** resets the meters. EQ and compressor are on the strip's FX page here.

### DRUMS

![The strip screen: DRUMS](images/strip-1.png)

The tracks and steps of [DRUMS](drums.md). Scroll for more.

### ROUTES

![The strip screen: ROUTES](images/strip-2.png)

The routes of [CONFIG > MOD](config.md#mod). **+ ADD** makes one.

### The XY pad

![The strip screen: the XY PAD](images/strip-3.png)

Up to three fingers at once, each with a point of its own: 1 pink, 2 cyan, 3 lime. A point gives four sources for routes: **PAD X**, **PAD Y**,
**PAD TOUCH** (a finger is down) and **PAD TURN**. Circle with the finger and the point turns. Nothing happens until you make a route, for example from PAD X1 to a cutoff.

| Mode | When you let go |
|---|---|
| **HOLD** | the point stays |
| **SPRING** | it goes back to the middle. **RETURN** is how fast |
| **BOUNCE** | it flies on and bounces off the walls. **GRAVITY** pulls it down, **BOUNCE** is how much speed a wall gives back, **FRICT** slows it, **SPIN** is how much a wall turns it |
| **KAOSS** | the touch fades out over **FADE**. **HOLD** keeps it on |

| RECORD / REPLAY | What it does |
|---|---|
| **REC** | records what your fingers do |
| **PLAY** | plays it round and round |
| **SYNC** | keeps it in time with the music, over **1 BAR**, **2**, **4** or **8** |
| **CLEAR** | throws it away |

## The small screen

A second screen of 5 inches, 800 by 480, has two of these pages: **ROUTES** and **XY PAD**. The touch screen of the
[C2](vj.md) plays point 1 of the XY pad as well.

## Small boards

| Board | What it gives |
|---|---|
| a display with four characters | shows in turn the load of the brain, its temperature and the memory in use |
| a thermal camera of 8 by 8 points | a small picture on [DRONE](drone.md). In PARTIALS, set LEVELS to THERMAL, and your hands play the partials they cover |
| a slider, inputs for voltages and outputs for voltages | sources for routes, or places for them to go. You see them in [CONFIG > CONTROL](config.md#control) > INPUTS |

The display and the camera can be plugged in and out while the brain runs.

## The limbs: synth modules

Synths on boards of their own. They connect by USB, and play out of their own audio outputs: lead these into inputs of the interface or the
[hardware mixer](mix.md#the-mxr-tab).

| Module | What it is | What you get |
|---|---|---|
| **odyssey** (ODDY) | four voices after the ARP Odyssey, with a sub oscillator, distortion, delay and chorus | one instrument for each voice, or chords |
| **Evolver** (EVO) | two mono voices after the Dave Smith Evolver, with the factory programs | it can stand beside a real one and share its programs |
| **prophet** (PROPHET) | eight voices after the Prophet VS: four waves each, blended into one another | chords, splits and layers, an arpeggiator |
| **XIAO synth** (XIAO) | a small General MIDI synth, 64 voices, with drums | many ordinary sounds at once |

Each has a card in the [top bar](config.md#the-cards-of-the-top-bar) and a panel on [CTRLR](ctrlr.md). Switch **ENABLED** on under OUT for it in CONFIG > MIDI if it does not turn up in a
list of destinations. CTRLR has panels for some bought instruments too.

There are two more machines: the [hardware mixer](mix.md#the-mxr-tab) and the [C2](vj.md), which draws the video.

## Files: samples, cartridges, own modules

The brain has a shared folder on your network, called **twonk**. Open it from a computer as you open any network folder (SMB). Whoever
set the brain up knows its address and has the password. The brain does not show up by itself in the list of
network places.

| Folder | What to put in | When it is there |
|---|---|---|
| **LOOPS** | `.wav` files for the looper and the slicer, also one folder down | after a few seconds |
| **DX7** | `.syx` cartridges for [DEXED](poly.md) | after a few seconds |
| **FV-1** | programs for the FV-1 module of the [99€ rack](rack99.md): `.spn`, `.bin`, `.hex` | after a few seconds |
| **CELLS** | only its folder **99E**, for modules of your own. Leave the rest alone | after a second |
| **SLICER** | the slicer's sample and slices as they are now | only when the brain starts |

You can copy while you play: the music goes first. LOOPS and SLICER are on the USB drive, so they are empty while it is unplugged.

Take care who gets the password: what is in CELLS runs as a program on the brain.

---

More: [Bluetooth controllers](../brain/controllers.md), [headphones](../brain/headphones.md), [screens](../brain/screens.md),
[recording](../brain/recording.md), [small boards](../brain/qwiic.md), [the share](../brain/share.md),
[your own 99€ module](../brain/cells/modular-folder.md), [odyssey](../limbs/odyssey.md), [Evolver](../limbs/evolver.md),
[prophet](../limbs/prophet.md), [XIAO synth](../limbs/xiaosynth.md).
