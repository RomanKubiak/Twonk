# resonator: the RESONATOR insert

[![Listen: RESONATOR, Glass Marimba, struck by drums](../../manual/sounds/fx-resonator.avif)](../../manual/sounds/fx-resonator.webm)

Mutable Instruments Rings in any insert slot (see [cells.md](../cells.md)), as Little Fish Audio's
Resonator plugin plays it: what comes in rings the strings or the modes, or its own exciter plays them.
GPL-3.0-or-later, in its own process, like OPENRIG
([README](../../../brain/src/MIXER/RESONATOR/README.md)).

| Part | Where |
|---|---|
| The cell: Rings run in its 24-frame blocks at 48 kHz, the controls, MIX, STRUM, STRIKE | [brain/src/MIXER/RESONATOR/main.cpp](../../../brain/src/MIXER/RESONATOR/main.cpp) |
| Rings, stmlib and the plugin's resampler, unchanged | [brain/src/MIXER/RESONATOR/upstream/](../../../brain/src/MIXER/RESONATOR/upstream/) |
| The panel | [brain/src/MIXER/RESONATOR/panel.lua](../../../brain/src/MIXER/RESONATOR/panel.lua) |
| Its presets | [brain/src/MIXER/RESONATOR/presets.txt](../../../brain/src/MIXER/RESONATOR/presets.txt) |
| Tests | [test_resonator.cpp](../../../brain/test/test_resonator.cpp), the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

| Value | Does |
|---|---|
| FREQUENCY | the pitch, in semitones, 30 each way from C4 (or the MIDI note) |
| STRUCTURE, BRIGHTNESS, DAMPING, POSITION | the module's four knobs; STRUCTURE also picks the chord in the sympathetic models |
| MODEL | MODAL, SYMPATHETIC, STRING, then the bonus three: FM, SYMP. QUANT., STRING+VERB |
| POLYPHONY | 1 to 4 voices: each strum takes the next |
| STRING SYNTH | the module's easter egg: a string synth, MODEL picking its effect (FORMANT, CHORUS, REVERB, FORMANT 2, ENSEMBLE, REVERB 2) |
| IN | AUTO: the input plays it while it has sound (2 s after it stops), the exciter otherwise. AUDIO: always the input. EXCITER: never |
| IN GAIN | -24 to +12 dB |
| STEREO, VOLUME | ODD and EVEN on both sides to left and right; VOLUME as the module's level at full |
| MIX | added here: the dry, held back as long as the wet is late (0.5 ms at 48 kHz, 1.7 ms at 44.1), to the sample |
| MIDI PITCH, MIDI STRUM | notes on its line, patched on MIX > ROUTING ([routing.md](../routing.md)), set the pitch and strum, 10 ms apart, as the plugin. Off by default: as an insert it hears onsets in the input |
| STRUM | added here: a strum on every bar, half, quarter, eighth or sixteenth while the transport runs |
| STRIKE | added here: a strum when it goes down |

The meters: `in`, `out`, `strum` (1 when it strummed since the last reading), `patched` (the input plays
it) and `pitch` (the note, as a MIDI number).

Left out: the CV jacks and attenuverters (the mod matrix moves the knobs), the plugin's tuning marks.

## The panel

GLITCH's neon in square pixels. The six models across the top (SYNTH turns them into the string synth's
effects); the strings, one for each voice, shaking with what comes out, the mark where POSITION strikes
them, and the note; the five knobs as bars (dragged sideways; two quick taps for the default); PLAY with a
big STRIKE pad, STRUM ON THE BEAT, VOICES and the MIDI switches; IN; OUT with the meters.

Its rack strip ([the rack strips](../cells.md#the-rack-strips)) has the model, VOICES, the strings, STRIKE, STRUM, the five knobs, VOLUME and
MIX; the rest is in the full view.

## Presets

Thirteen, made here (the plugin has none): in `presets.txt`, offered when the effect is chosen.
