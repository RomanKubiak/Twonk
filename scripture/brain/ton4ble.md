# TON4BLE: how the clips play

The page's manual is [ton4ble.md](../manual/ton4ble.md). This is what is under it.

| File | What it is |
|---|---|
| [Ton4ble.hpp](../../brain/src/TON4BLE/Ton4ble.hpp) | the clips, their launching, the songs, the session's lines. No screen, no app |
| [Ton4bleView.cpp](../../brain/src/TON4BLE/Ton4bleView.cpp) | the page: the grid, the editors, the timeline |
| [AppTon4ble.cpp](../../brain/src/CORE/AppTon4ble.cpp) | the instrument around it: where notes go, what curves turn, which sequencers wait |
| [test_ton4ble.cpp](../../brain/test/test_ton4ble.cpp) | what it promises |

## Time

A column is a list of spans in transport ticks (24 a beat): which clip, from when, to when. Starting a clip cuts the list
at the next line of the grid and puts a span there. Everything less than 0.14 s away is settled and no longer
changed, because the sequencers of the other pages already play up to 0.1 s ahead of the audio. While a clip is of a
source, it is a little more: a drum track's sixteenths are looked at half a step early.

`App::pumpClips` runs once a frame, before the other sequencers. A clip of notes is a `PolySeq` that is given the
transport shifted by the clip's start, so its first step is on the line. A clip that ends lets go of its notes a millisecond before the
line, and an off always goes to where its on went.

When the transport goes back to its start, what played begins again there.

## Sources

`Ton4ble::passes(key, tick)` says whether a source is heard at a tick. It is asked for each note on its way out:

| Key | Asked in |
|---|---|
| `notes:<kind>.<number>` | `NoteSources::play` |
| `roll:<voice>` | `SynthPlayer::pump` |
| `seq:<owner>` (`poly.1`, `chip.3`) | `App::PolyNotes` |
| `drums:<tab>` | `App::triggerSteps` |

The 303s, the MC-202 and the ACID synths' steps are held back in `App::holdSources` ([arrange.md](arrange.md)).

Note-offs always pass. A new kind of sequencer needs a key in `App::clipSources` and that question where it plays.

## Curves

A curve writes its value every frame: a parameter by its id, or a MIDI controller. The parameter's own value is kept and
put back at the end, and `Session::setStanding` gives the session that value while the curve runs. Of two curves on one knob, the
one in the column further right wins.

## The session

    ton4ble clip <column> <row> kind=NOTES then=0 times=1 to=engine:44 | <a PolySeq's settings>
    ton4ble clip <column> <row> kind=CURVE then=0 times=1 len=3 smooth=1 low=0 high=1 key=param:chip.1.p3 at=<64 x two hex digits>
    ton4ble song <number> <length in ticks> <column>:<row>:<from>:<to>:<offset>,...
    ton4ble set quant=3 empty=1 song=1 loop=0

Columns, rows and songs are counted from 1. `to=` is `engine:<n>` (numbered as a HIVE's targets), `kit:<tab>` or
`midi:<destination>:<channel>`. The settings are only written when they are not as new.

## Trying it without the instrument

    cd brain/test && make test_ton4ble && ./test_ton4ble

`TWONK_TON4BLE=grid` (or `notes`, `arp`, `curve`, `source`, `new`, `song`, `full`) fills the page for a screenshot. With
`TWONK_AUDIO=null` as well, a headless run has an audio engine that keeps time and is heard by no one, so the mixer's
meters show what would sound.
