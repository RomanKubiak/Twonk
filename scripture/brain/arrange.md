# ARRANGE: how the song plays

The page's manual is [arrange.md](../manual/arrange.md). This is what is under it.

| File | What it is |
|---|---|
| [Arrange.hpp](../../brain/src/ARRANGE/Arrange.hpp) | the song: tracks, clips, events, curves, and its way along the transport. No screen, no app |
| [ClipAudio.hpp](../../brain/src/ARRANGE/ClipAudio.hpp) | the sound files, read on a thread of their own |
| [ArrangeView.cpp](../../brain/src/ARRANGE/ArrangeView.cpp) | the page: tools, ruler, tracks, what a finger does |
| [ArrangeEdit.cpp](../../brain/src/ARRANGE/ArrangeEdit.cpp) | the page's lower half: the editors |
| [AppArrange.cpp](../../brain/src/CORE/AppArrange.cpp) | the instrument around it |
| [test_arrange.cpp](../../brain/test/test_arrange.cpp) | what it promises |

## Two kinds of time

The transport's tick only ever grows, and everything in the instrument keeps time by it. So the song does not move it.
`Arrange` keeps segments: "from transport tick *t* on, the song is at tick *s*, going round from *a* to *b*".
`songAt(tick)` is the way from one to the other, and a cycle is arithmetic in it. A sequencer elsewhere hears nothing of the
cycle and goes straight on, which is why a cycle over whole bars stays in step.

As on [TON4BLE](ton4ble.md), what is less than 0.14 s away is settled. A cycle moved or switched on takes effect after that,
and does not cut notes.

PLAY begins at the cursor because the transport then starts *at that tick* (`Transport::setStart`); MIDI clock followers get
SONG POSITION and CONTINUE. To go elsewhere while it plays, `App::locate` stops for one frame, so every sequencer hears of it.

## Who plays what

`App::pumpArrange` runs once a frame, before the sequencers, and queues 60 ms ahead of the audio:

| What | How |
|---|---|
| notes, MIDI events | `Arrange::Ports`, the same ways out as the TON4BLE clips, with the audio frame |
| sound files | `Engine::clipSampler`, a second `NoteSampler`, into the LOOP racks' mixer tracks |
| curves, VALUE | the parameter, once a frame |
| sequencers | `Arrange::passes(key, tick)`, asked together with TON4BLE's in `App::heardAt` |

The keys are those of TON4BLE, and these, which both pages have:

| Key | How it is held back |
|---|---|
| `tb303:<n>` | `Tb303::setWindow`: the ticks in which its steps are heard. Outside them each is a rest. It plays in the audio thread, so it is told ahead, also before PLAY |
| `mc202:1` | its transport stands |
| `run:<synth>.<n>` | the synth's `sqrun` switch, 20 ms early. The session keeps the switch as it stood |

Starting in the middle, or at a cycle's return, `chase` sends the last controller of each number, program, bend and value from before, and strikes the
notes that are under way.

## The session

    arrange set cycle=1 rest=1 a=<tick> b=<tick> cursor=<tick>
    arrange marker at=<tick> name=DROP
    arrange track kind=0 hue=2 to=engine:44 draws=seq:poly.1
    arrange clip kind=0 from=<tick> len=<ticks> off=<ticks> content=<ticks> notes=<at>:<length>:<pitch>:<velocity>,...
    arrange clip kind=1 from= len= key=drums:MAIN
    arrange clip kind=2 from= len= key=@/loops/take.wav beats=16 into= around=1 gain=-3 in= out=
    arrange event at=<tick> what=5 a= b= key=F0%207E... v=
    arrange points <at>:<value>:<bend>:<hold>,...

Clips, events and points belong to the track line before them. `@` in a file's name is the media folder. SONG or LOOP is the
parameter `transport.song`, so it can be a MIDI control's target too.

## Trying it without the instrument

    cd brain/test && make test_arrange && ./test_arrange

`TWONK_ARRANGE=song` (or `new`, `track`, `pattern`, `notes`, `full`, `audio`, `event`, `curve`, `point`, `marker`, `empty`) fills the page for a
screenshot. Add `TWONK_AUDIO=null --play --set transport.song=1` and the song runs against an engine heard by no one.
