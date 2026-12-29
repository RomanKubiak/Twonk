# lama: the ACID LAMA

A singing monk on the ACID page: one voice that sings vowels, played on the keys or with a finger on his pad, and put
through what the rest of the page is for. [Lama.hpp](../../../brain/src/ACID/LAMA/Lama.hpp),
[Lama.cpp](../../../brain/src/ACID/LAMA/Lama.cpp), his face [LamaPanel.cpp](../../../brain/src/ACID/LAMA/LamaPanel.cpp), the process
[main.cpp](../../../brain/src/ACID/LAMA/main.cpp). It is one of the
[instrument cells](../cells.md#instruments-abi-10): up to four, `lama.1.*` to `lama.4.*`, each with a mixer track (ACID
LAMA, ACID LAMA 2...) and a MIDI OUT destination.

The idea is AudioNerdz's [Delay Lama](https://www.kvraudio.com/product/delay_lama_by_audionerdz) of 2002: a monk over a
pad, along it the pitch and up it the vowel, a glide, a head to size, and an echo. The echo's two times (310 ms left,
398 ms right) and the vowels' range (OOH to EE) are after Jonathan Taylor's study of it,
[MonkSynth](https://github.com/JonET/monksynth) (MIT). The code and the picture are our own; nothing of either is in here.

## The sound

- **The voice.** Formant wave functions: at each period of the pitch, a burst for each of five formants. The vowel goes
  through OOH, OH, AH, EH, EE without steps. HEAD moves the formants together, from a giant's to a child's; THROAT is how
  hard he presses, BREATH the air beside it.
- **GLIDE** is a time for an octave, so a far note takes longer. One note at a time: a key let go of goes back to the one
  still held.
- **CHANT** moves the vowel by itself, in time or free: SINE, SAW, STEPS (vowel to vowel), DICE.
- **BROTHERS** are up to six of him, out of tune with each other and spread across the sides.
- **ACID.** A saw or a square an octave down beside the voice (WAVE), then a resonant low-pass with its own envelope, and
  a drive, for all of it.
- **GLITCH** cuts what he sings into pieces of the beat and does something to some of them: repeats, plays backwards,
  crushes, slows as a tape that is stopped, chops. FREEZE holds the piece of that moment until it is let go.
- **SPACE**: a chorus, and the echo, its time free or a division of the tempo (then the right is a dotted one).

The pitch wheel opens the vowel, as the original's did (WHEEL: PITCH makes it bend two semitones). The mod wheel is the
vibrato. Fourteen presets, on the panel's `<` and `>`; the name touched puts a changed one back.

## The panel

He is drawn as he sings: the mouth has the vowel's shape and opens with the level, the brows and the head rise with the
pitch, the note is lit on his halo, rings go out with each one, his third eye opens as the filter does. A piece the
glitch box works on slips his picture the same way.

On the pad SCALE lays the notes on a scale (from C) and SPAN is its width, one to three octaves; FREE slides between them.

SEQUENCER is the one the Pro-One, the Wasp and the PIF have ([StepSeq.hpp](../../../brain/src/NOTES/StepSeq.hpp)): three
pages of sixteen values, here PITCH, VOWEL and CUTOFF to begin with, drawn as bars. DICE THE PAGE throws new ones, on a
pitch page out of a minor chord and its neighbours.

## Tests

`make test_lama` in `brain/test`: the vowels' formants, glide, pad, wheel, filter, echo times, the glitch box, every
control's ends, the presets' loudness. `make test_synth_cell`: the cell against the same class, sample for sample.
`TWONK_ACID_LAMA=1 TWONK_LAMA_DEMO=2 ./build.sh screenshot --view ACID` draws him singing with no sound running (the last
digit the vowel, 0 to 4; the one before it the glitch, 1 to 5); `TWONK_LAMA_SEQ=1` shows the sequencer.
