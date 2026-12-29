# MOD: making things move

Modulation turns knobs for you: an LFO opens a filter, a kick ducks a reverb, a finger on a pad bends everything at once.
There are two places for it.

| Place | Moves | From |
|---|---|---|
| the MOD page | values of effects, drones and some synths, very finely, up to the speed of a tone | four LFOs and four envelopes |
| CONFIG > MOD, also called ROUTES | almost any control in the instrument | the same LFOs and envelopes, plus the clock, the drums, the sound, the XY pad, controllers |

Use the MOD page for effects, and for anything fast. Use CONFIG > MOD for everything else.

## The MOD page

![The MOD page: LFOs, envelopes, routes](images/mod.png)

Quick start: make an LFO wobble an effect.

1. Put an effect on a strip of the [mixer](mix.md).
2. On MOD, set the first row under ROUTES from OFF to LFO 1.
3. In the next box choose the effect, then the value to move.
4. Drag the bar for the amount: right is plus, left is minus.
5. Turn RATE.

SOURCES on the left lists LFO 1-4 and ENV 1-4. The bars show what each gives now. Tap one to edit it.

### The LFOs

| Control | What it does |
|---|---|
| shape | SINE, TRIANGLE, SAW UP, SAW DOWN, SQUARE, PULSE, S&H (random steps), SMOOTH RND (a random curve) |
| SYNC | a cycle lasts a note value, 8/1 to 1/32, and stays locked to the beat |
| RATE | without SYNC: 0.01 Hz to 2 kHz |
| UNIPOLAR | only goes up from the setting, not up and down |
| RETRIG ON PLAY | starts from the same place each time you press play |
| PHASE | where in the cycle it begins. Two LFOs at 0° and 180° move against each other |
| WIDTH | how wide the PULSE is |

Above about 20 Hz an LFO no longer sounds like movement but like a new tone.

### The envelopes

An envelope runs through up to eight stages, each going to a level in a time of its own.

| Control | What it does |
|---|---|
| STAGES | how many, 1 to 8 |
| starts | MANUAL, PLAY, or again and again: from EVERY 1/16 to EVERY 4 BARS |
| LOOP, FROM | goes round, back to this stage |
| SYNC | the stages last note values rather than seconds |
| START | sets it off now |

| Each stage | What it does |
|---|---|
| LEVEL | where it goes |
| TIME | how long it takes, 1 ms to 10 s |
| curve | BEND, S-CURVE, STEP or HOLD |
| BEND | how curved the way is |

With PLAY and long times, one envelope can shape a whole build-up. With EVERY 1/8 it is a tremolo of any shape you draw.

### The routes

There are sixteen. Each has a source, a target, a value of that target, and an amount from -100 to +100 %.

The list of targets has what is in use: effects in the inserts, a strip's EQ and compressor while they are on, the grain drone, the
synths on the [POLY](poly.md) page, the drum machines and the [99€ rack](rack99.md). The knob itself stays where you set it; the
movement is added on top.

## CONFIG > MOD: routes to anything

![CONFIG > MOD: a route, its amount and its destination](images/config-mod.png)

| Control | What it does |
|---|---|
| + ADD | a new route, 32 at most |
| left box | the source |
| bar | the amount, -100 to +100 %. Below 0 % it works upside down. The thin line under it shows what the route gives now |
| right box | the destination |
| X | removes the route |

The same list is the ROUTES page on the small second screen and on the strip.

Here the destination *follows* the source, as if you turned the knob. At +50 % the source at its top puts the knob half way up; at
-50 % the knob rests at the top and the source pulls it half way down. It moves only when the source moves. A joystick at rest
therefore leaves the knob alone, and you can still turn it by hand.

| Source | What it gives |
|---|---|
| LFO 1-4, ENV 1-4 | from the MOD page |
| CLOCK | ramps, pulses and a sine on the beat and the bar, and whether it plays |
| AUDIO | the loudness of the mix, and of its bass, middle and treble |
| SEQUENCER | the hits and the position of each drum track |
| 303 | the notes, gates, accents and slides of the 303s |
| 1601 | its two rows and three gates, for each 1601 you have |
| XY PAD, TOUCH | the pad, below, and the touch screen of the eyes |
| controllers | game pads, joysticks and other hardware: see [controllers.md](controllers.md) |

## The picker

![A parameter picked by its path](images/picker.png)

Tap a source or a destination and the picker opens. There are thousands of parameters, so they are sorted as on a computer: folders
in columns, from left to right. A drum track's groove is DRUMS > TRK 1 BD > GROOVE.

| Control | What it does |
|---|---|
| a button with an arrow | opens the next column |
| a button without one | is a parameter: tapping it picks it |
| ALL > DRUMS > … | where you are. Tap a name to go back there |
| SEARCH | opens a keyboard. Type parts of the names in any order, such as *trk 3 pan* |
| OFF | no source, or no destination |
| CLOSE | leaves it as it was |

What *makes* a sound is under its page: DRUMS, ACID, POLY. What happens to it afterwards, the fader, sends, EQ and inserts, is
under MIXER.

**Only what is in use is listed.** That keeps the list short:

| You will find | once |
|---|---|
| an insert's knobs | an effect is in the insert |
| an EQ or a compressor | it is switched on |
| a bus | something is sent to it, or it has an effect |
| a 303 | you have changed something on it, or it plays |
| an input | you have turned it up or changed something on it |
| an outside instrument or a controller | it is connected |
| the settings of an LFO or envelope | it drives something |

So if you miss something, switch it on first. A route to something you have since removed is kept and still shows its path.

The same picker is used for a note's events in the [roll](roll.md) and for the routes of the [VJ](vj.md) page.

## The XY pad

![The strip screen: the XY PAD](images/strip-3.png)

The pad is a page of the strip and of the small second screen. Up to three fingers each move a point of their own: 1 is pink, 2
cyan and 3 lime. The touch screen of the eyes plays point 1 as well.

The pad makes no sound by itself. Route it in CONFIG > MOD or on the ROUTES page next to it. Each point gives four sources:

| Source | What it gives |
|---|---|
| PAD X1 | left to right |
| PAD Y1 | bottom to top |
| PAD TOUCH1 | on while you touch it |
| PAD TURN1 | how far the hexagon is turned. Draw circles to turn it, once round for each circle |

For the second and third finger the names end in 2 and 3. The numbers at the top right show all of them.

The mode decides what happens when you let go:

| Mode | What it does | Its knobs |
|---|---|---|
| HOLD | the point stays where it is | none |
| SPRING | it goes back to the middle | RETURN: how fast |
| BOUNCE | it flies on, spins, and bounces off the edges | GRAVITY, BOUNCE, FRICT, SPIN |
| KAOSS | the point stays, but TOUCH fades out | FADE: how slowly. HOLD keeps it up |

With BOUNCE at full and FRICT at zero the ball never stops: throw it once and it plays by itself.

RECORD / REPLAY repeats a movement:

| Control | What it does |
|---|---|
| REC | records all three points. With SYNC and the transport running, it waits for the bar |
| 1 BAR, 2, 4, 8 | the length |
| PLAY | plays the movement round and round. A finger on the pad takes its point over |
| SYNC | keeps it in step with the transport |
| CLEAR | forgets it |

The recording is saved with the session. FLIP turns the strip's picture the other way up.

## Typical uses

- **Ducking.** The hit of the kick's track to a reverb's level, at -60 %. Between hits the level is all the way up; each hit pulls it
  down by 60 % and it comes back as the hit dies away. Set how loud it is with the fader of its strip.
- **One finger, many changes.** PAD X1 to a filter, a reverb send and a drum's decay, each with its own amount.
- **Slow life.** Three LFOs without SYNC, below 0.1 Hz, on things you hardly notice.
- **A filter in time.** ENV 1 on EVERY BAR with SYNC, to the cutoff of a filter insert.

## Tips

- Nothing moves: look at the source's bar on the MOD page. If it is still, an envelope has not been started or the transport is stopped.
- To play a control from a MIDI knob you need no route. Let the knob learn it: see [controllers.md](controllers.md).

More: [modulation and the picker](../brain/modulation.md), [the screens and the pad](../brain/screens.md),
[Bluetooth controllers](../brain/controllers.md).
