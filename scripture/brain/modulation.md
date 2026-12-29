# Modulation, and picking a parameter

CONFIG > MOD (and ROUTES on a second screen or the strip) has the routes: a source, an amount from
-100 % to +100 %, a destination. The MOD page has the LFOs, the envelopes and the routes that reach the
effects sample by sample.

## The browser

Tap a source or a destination. The list opens as columns, one for each level of the path:

    MIXER > TRK 3 BD > FX1 RIOT > SQUEEZE RATIO
    DRUMS > TRK 9 BD > SOUND > OSC 2 > SHAPE
    ACID > WASP > FILTER CUTOFF
    MOD > LFO 1

A folder opens the next column; the path at the top goes back. SEARCH finds words anywhere in a path:
`trk 3 pan`. The same browser picks the event a note of the roll holds and the source of a VJ route,
there with what each source gives now.

What a strip has - fader, sends, EQ, inserts - is under MIXER; what makes the sound is under its page.

## Only what is in use

| Listed while | |
|---|---|
| a track, a loop rack, a chip, a drone, a synth, a drum machine | it is there |
| an insert | an effect is in it |
| an EQ or a compressor | it is on; its ON is always there |
| a bus | something is sent to it, or it holds an effect |
| a 303 | anything on it was set, or it sounds |
| an audio input | it was turned up, or anything else on it was set |
| an LFO's or envelope's settings | it drives something; as a source it is always there |
| an Evolver, a CTRLR editor, the US-16x08, the hardware controls | it is connected |
| the picture | the C2 is online: the shader's values, the effects that are on |

A drum synth shows the values of the model it plays. A route to something that has gone keeps running and
shows its path.

## In the code

| | |
|---|---|
| `InUse` | The rule. An id sits in places, each inside the one before (`track.3`, `track.3.fx1`); all have to be in use. |
| `ParamPath` | An id's path. |
| `AppPaths.cpp` | What the app knows of each place, the names, and the four lists. |
| `widgets::openPaths`, `pathChoice` | The browser. |

A new family of parameters needs a line in `App::placeInUse` if it is not always there, and one in
`families` (ParamPath.cpp) for its page. Test: `make run-test_paths`. `TWONK_PATHS=1 ./build.sh screenshot`
prints the lists.
