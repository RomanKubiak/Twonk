# CONFIG: the settings

[Manual](README.md) · before: [VJ](vj.md) · next: [controllers](controllers.md)

What belongs to the machine and not to a session: sound card, MIDI devices, storage, network, the look of the screen.
What you set here stays when you open another session. The exception is **MOD**: its routes are part of the session.

**REFRESH** at the right looks for devices again.

## AUDIO

![CONFIG > AUDIO](images/config-audio.png)

The picture was made without a sound card, so the engine is stopped and its rows are grey.

| Element | What it does |
|---|---|
| **ENGINE** | the sample rate and the number of channels, or STOPPED |
| **OUTPUT** | the interface that plays |
| **INPUT** | the one that records. SAME AS OUTPUT is right for most. Each input is a strip on the [mixer](mix.md). Inputs 1 and 2 also feed the looper and the modulation |
| **SAMPLE RATE** | 96 kHz needs about twice the processor time of 48 kHz |
| **BUFFER** | how much sound is worked out at a time. Smaller answers faster under your fingers, larger is safer. The line under it says how late you hear things |
| **BLUETOOTH** | [headphones](controllers.md#bluetooth-headphones) that play the master too. **PAIR NEW** looks for some |
| **MIXER** | whether the [hardware mixer](mix.md#the-mxr-tab) is connected |
| **INPUTS** | for each pair: **STEREO** makes one strip of the two, **2 x MONO** gives each its own |

If the sound crackles, make BUFFER larger. If playing feels late, make it smaller.

## MIDI

![CONFIG > MIDI](images/config-midi.png)

Plug in a device, and it appears by itself, with a row of buttons. The picture has none.

| Side | Button | What it does |
|---|---|---|
| | **NAME** | gives the device a name of yours. DEFAULT gives back its own |
| **OUT** | **ENABLED** | the device can be chosen wherever there is a MIDI OUT |
| | **CLOCK OUT** | it gets the brain's clock, start and stop. ENABLED has to be on too |
| **IN** | **ENABLED** | the brain listens to it |
| | **CONTROL** | its controllers move [some drum values](controllers.md#knobs-and-faders) |
| | **CLOCK IN** | the brain follows its clock. Only one device can have this |
| | **PLAY** | its keys, pitch bend and mod wheel [play the instrument on the screen](controllers.md#keys-and-pads) |

| Under the devices | What it does |
|---|---|
| **CLOCK OUT TO ALL** | the clock to every enabled output |
| **CLOCK WHILE STOPPED** | keeps the clock ticking between songs. Some devices need that to hold their tempo |
| **CLOCK NOW**, **CLOCK IN** | the tempo that really goes out, to whom, and the one that comes in |

To follow another machine, switch **CLOCK IN** on at its row. **SYNC** in the top bar goes to MIDI, and says LOCK once the clock
arrives. Tap **INT** to go back to your own tempo. If the clock is lost, the song goes on at the last tempo.

**MIDI MONITOR** shows every message that comes in: the first place to look when a keyboard is silent. **STATUS** adds the
messages about devices, **CLOCK** adds clock ticks, **PAUSE** holds the list, **CLEAR** empties it. PLUGGED IN and UNPLUGGED
tell you of a bad cable.

## CONTROL

![CONFIG > CONTROL](images/config-control.png)

| Tab | What is there |
|---|---|
| **INPUTS** | the touch screens, and small boards that are wired to the brain: a slider, inputs for knobs and voltages, and voltage outputs. For each input you move the knob to its lowest point and tap **MIN**, then to its highest and tap **MAX**. **R** forgets both |
| **GPIO** | the pins of the brain's 40-pin connector, for builders. Tap a pin to see what holds it |
| **BLUETOOTH** | [gamepads](controllers.md#gamepads) and [headphones](controllers.md#bluetooth-headphones). The devices in the picture are made up |

## LOCATIONS

![CONFIG > LOCATIONS](images/config-locations.png)

**MEDIA** is where sessions, autosaves, loops, looper racks and drum packs are kept: inside the brain (APP DATA
FOLDER) or on a USB drive. If the drive is missing, the page says so, and the brain keeps things inside until it is
back. Drum packs from a new place are there from the next start. PLUGINS has no use yet.

## UI

![CONFIG > UI](images/config-ui.png)

| Element | What it does |
|---|---|
| **THEME** | LIGHT or DARK |
| **FONT** | the letters of the screen |
| **KEYBOARD** | note names on every key of the keyboards on the screen, or only on the Cs |
| **TOP BAR** | which cards may show at the top. A dark button is on |

### The cards of the top bar

A card shows only while its device is there.

| Card | What it says |
|---|---|
| **CPU** | the brain's load, its temperature and the memory in use. The bolt warns: yellow, it had to slow down; red, it is too hot or its power supply is too weak. A faint bolt means it happened earlier |
| **ODDY** | the odyssey module: load, voices, memory |
| **EVO** | the Evolver module: load now and at most, and the voices of its two halves. **!** means that one of its audio boards does not answer |
| **PROPHET** | the prophet module: load now and at most, and voices |
| **XIAO** | the XIAO synth is there |
| **NET** | the loop server: whether you lead the tempo (LEAD) or follow (SYNC), how many are on, and the delay. A tap uploads the last loop |
| **LIVE** | only while you stream: the time, the rate it is sent at, and the speed. Under 1.0x the stream cannot keep up |

## MOD

![CONFIG > MOD: a route, its amount and its destination](images/config-mod.png)

A route lets one thing move another: a gamepad's stick a filter, an LFO a send.

1. Tap **+ ADD**.
2. Tap the left field and pick a source. OFF means that there is none yet.
3. Set the amount, from -100 % to +100 %.
4. Tap the right field and pick what it moves. In the picture that is the GROOVE of drum track 1.

**X** takes a route away. The lists go by the path to each knob, and **SEARCH** finds words in it, for example
`trk 3 pan`. They show only what is in use. The [MOD chapter](mod.md) has the LFOs, the envelopes and more on routes.

## NETWORK

![CONFIG > NETWORK](images/config-network.png)

### LOOP SERVER

Several brains can play together through a server on the network. The one that came first leads the tempo, the others follow, and all can
pass loops round. The server runs on another computer, and whoever set it up gives you what to enter.

| Element | What it does |
|---|---|
| **ADDRESS**, **PORT**, **USER**, **PASSWORD** | tap a field, type, **SAVE** |
| **CONNECT** | joins, and does so again at every start until you tap **DISCONNECT** |
| the line under it | ONLINE, whom you follow, who is on and how long a message takes |

### LOOP

| Element | What it does |
|---|---|
| **RECORD LOOPS** | keeps the last whole loop of the mix while the music plays. It says RECORDING LOOPS while it is on |
| **- 4 BARS +** | how long a loop is |
| **UPLOAD LAST LOOP** | sends it to the server |
| **UPLOAD EVERY LOOP** | sends each one as it is finished |

### LAN AUDIO

Sends the mix, as it goes to the speakers, to a computer on the same network: to record it there, or to hear it on the
computer's speakers. It is not compressed (24 bits), takes 2.5 Mbit/s, and arrives some 25 ms later. Use a cable: over Wi-Fi it crackles.

On a computer with Linux and PipeWire:

1. Copy [listen.sh](../../brain/tools/lan-audio/listen.sh) there and run it. It plays what arrives until you press CTRL+C.
2. On the brain tap **TO COMPUTER** and type that computer's address. `hostname -I` shows it there.
3. Tap **SEND THE MASTER**. It goes on after the next start too, until you tap **STOP SENDING**.

| On the computer | What it does |
|---|---|
| `listen.sh` | plays it |
| `listen.sh --source` | does not play it, but makes a source called **Twonk** that a recorder or a DAW can take |
| `listen.sh --install` (also with `--source`) | the same from every login on; `--remove` ends that |
| `--latency 40` | waits longer before playing, when it crackles. 20 (ms) is what it starts with |
| `--rate 44100` | when the brain does not run at 48 kHz: the line under the button says what it runs at |

| If | then |
|---|---|
| it says NOTHING LISTENS THERE YET | `listen.sh` does not run, or the address is another computer's |
| it says SENDING and you hear nothing | the computer's firewall keeps it out: let UDP port 5004 in |
| several computers should hear it | send to an address that begins with 239, as 239.10.10.10, and run `listen.sh --group 239.10.10.10` on each |

Other programs take it too, as RTP with L24: [what it sends](../brain/lan-audio.md).

### LIVE STREAM

| Element | What it does |
|---|---|
| **SERVICE** | YouTube, Twitch, Kick, Facebook, a server of your own, or sound only (ICECAST) |
| **URL** | where it goes. It is filled in for the large services. Where it says HOST, put in the server |
| **STREAM KEY** | the secret from the service's page. The line under it says where to find it. Never show it: whoever has it can stream in your name |
| **ENCODE ON** | THE CORE is the brain itself. THE BUILD HOST is another computer that takes the work off it |
| **VJ PICTURE + SOUND** / **SOUND ONLY** | what is sent |
| **PI H.264 ENCODER** / **X264 (CPU)** | who makes the video. Keep the first: the second takes much processor time from the music |
| the two numbers | the quality of picture and sound, in kbit/s. The upload of your network has to be faster than both together |
| **GO LIVE** / **STOP STREAM** | starts and ends it |

The picture is the one from the [grabber](vj.md#the-preview). Without a grabber the stream is black.

With **THE BUILD HOST** there is one more choice: **THIS CORE** sends what this brain plays, **THE SESSION** the sound of all the
brains on the loop server, mixed there, with the picture of this one.

## CELLS

![CONFIG > CELLS](images/config-cells.png)

Most synths and effects run as programs of their own, called cells. If one of them stops, the rest plays on, and it is started again.
Meanwhile an effect lets the plain sound through.

| Element | What it does |
|---|---|
| **RUNNING** | which ones run and where. RESTARTS counts how often one had to be started again, MISSED how often it was not ready in time |
| **RESTART** | starts them again. Try it when an effect hangs |
| **AVAILABLE** | everything that is installed. **RESCAN** looks again |
| **NO DELAY** / **1 BLOCK DELAY** | whether the brain waits for that program. NO DELAY is right for playing. If MISSED keeps growing for one, 1 BLOCK DELAY gives it more time, and its sound comes one buffer later. An insert that misses again and again goes over by itself: the list then says IT KEPT MISSING |

---

More: [MIDI](../brain/midi.md), [modulation](../brain/modulation.md), [cells](../brain/cells.md),
[the loop server](../telepathy.md).
