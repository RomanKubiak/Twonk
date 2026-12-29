# VJ: the video

[Manual](README.md) · before: [the effects](inserts.md) · next: [CONFIG](config.md)

The pictures come from the **eyes**: a small computer of its own, called **C2** on the screen, with its own HDMI
output. The brain sends it the music and chooses what it draws.

![The VJ page](images/vj.png)

At the top right you see whether it is there: **C2 ONLINE** or **C2 OFFLINE**. Without it this page has nothing to set.

## Choosing a picture

A picture is made by a **shader**, a small program that draws it anew for every frame.

| Control | What it does |
|---|---|
| **SHADER - name +** | the shader that runs |
| **LIST** | all of them. The number in front of a name is how many frames a second it managed on average. A low one looks jerky |
| **GRABBER** | shows or hides the preview at the right |
| **EFFECTS** | the effects over the shader. A number says how many are on |
| **CAMERA** | the camera on the C2: AUTO, OFF, or one by name |

If a shader has an error, a line says so and the one before goes on.

## Its parameters

Each shader has up to eight. In the picture they are SPEED, BRIGHT and BEAT. The slider sets the value, and the mark on
it shows where it is now, with what moves it.

**MOD** beside a parameter lets the music move it.

![A shader parameter's modulation](images/vj-edit.png)

1. Tap **MOD** beside SPEED.
2. Tap **+ ADD SOURCE** and pick one, for example BASS or a drum track's HIT.
3. Set the amount. Right of the middle it pushes the value up, left of it down.

| Element | What it does |
|---|---|
| **BACK** | to all parameters |
| **BASE** | the value without modulation |
| the row of a source | its name (tap for another), how strong it is now, the amount from -100 % to +100 %, and **X** to take it out |
| **+ ADD SOURCE** | another one, up to eight |

| Kind of source | Examples |
|---|---|
| clock | a ramp over a beat or a bar, a pulse on each |
| audio | the level of the mix, its bass, middle and treble |
| sequencer | any hit, the hits of one drum track, the notes and accents of a 303 |
| the C2's touch screen | where the finger is, and whether it is down |
| controllers | sticks and buttons of a [gamepad](controllers.md#gamepads) |
| any knob | whatever moves on the brain, for example a filter's cutoff |

The brain remembers the sources for each shader.

For a start: the bass on brightness, and the snare on one effect.

## Effects

**EFFECTS** lists what can lie over any shader. The one at the top comes first.

| Effect | What it does |
|---|---|
| **PIXELATE** | large square pixels |
| **KALEIDO** | a kaleidoscope: the number of segments, and their turn |
| **MIRROR** | left to right (L>R), top to bottom (T>B), or both (QUAD) |
| **ZOOM** | nearer or farther, and turned |
| **WAVE** | the picture ripples |
| **VHS** | a worn tape: wear and lines |
| **NOISE** | grain |
| **SOLARIZE** | turns the brightness round past a threshold |
| **NEGATIVE** | turns all of it round |
| **POSTERIZE** | few steps of colour |
| **HUE** | shifts the colours |
| **LEVELS** | brightness and contrast |
| **CAMERA** | lays the camera over the shader. MIX is how much. With KEY up, only the bright parts of its picture show |

The name switches an effect on. **UP** and **DOWN** change the order. Each value has a slider and a **MOD** of its own.

If the picture gets jerky, move **VHS** to the top: what stands before it costs three times as much. With all of them
off they cost nothing.

## The preview

At the right is what the C2 shows. A **grabber**, a video capture stick on the brain's USB, gives it in full. Without
one you see a smaller picture that the C2 sends over the network. The pictures in this chapter were made without a
grabber, so their preview is empty.

| Control | What it does |
|---|---|
| **STATS** | the C2's figures over the preview |
| **C2 OSD** | the same figures on the C2's own screen. Leave it off for a show |
| **AUTO** | the shape of the preview: AUTO, 16:9, 4:3 or FRAME |
| **LUMA** and the bars | how dark and bright the grabbed picture is |

NO SIGNAL means the grabber works but gets only black: check the cable.

## Cameras

Plug a USB camera, a USB microscope or an analogue grabber into the **C2**, not into the brain. Then switch on the
CAMERA effect, or choose a shader that uses a camera.

One camera works at a time. **NO ROOM ON THE USB BUS** means that the C2's USB is too busy for this camera: unplug
something else from it. The choice of camera stays when you open another session.

## PARTIALS

The shader **PARTIALS** belongs to the drone of [the same name](drone.md). It draws the drone's partials as dots, and
with a grabber the drone listens to that picture. Whatever happens to the picture on its way then changes the sound.

## NEON SIEGE

A game, and a moving picture for the show. Choose it in the list of shaders.

It is played on the C2's touch screen. Warheads fall on six cities. Touch the sky, and the nearest battery fires there.
The burst takes with it whatever flies into it, and chains count more. Every 10 000 points a lost city is rebuilt.

Before **START** you can choose mods. They change the rules and the points:

| Mod | What it does |
|---|---|
| **BIG BLAST** | larger bursts, fewer points |
| **RAPID FIRE** | your shots fly twice as fast, fewer points |
| **SLOW SKY** | slower warheads, half the points |
| **HARDCORE** | faster warheads and less ammunition, twice the points |
| **IN KEY** | each burst plays a note of a scale, higher up the sky |

**PAUSE** and **QUIT** are on the screen too. The sound comes from the brain, on the
[GAME strip](mix.md#the-game-strip) of the mixer. Left alone at its title for 20 seconds, the game plays by itself,
silently. The EFFECTS lie over the game as over any shader. While it runs, the C2's touch screen does not move the
[XY pad](controllers.md#the-xy-pad).

## Streaming

The brain can send the mix, with or without the picture, to a streaming service. You set it up in
[CONFIG > NETWORK](config.md#live-stream). The picture comes from the grabber: without one the stream is black.

---

More: [the C2](../eyes/c2.md).
