# lama: the ACID LAMA

[![Listen: ACID LAMA, the monk](../../manual/sounds/acid-lama.avif)](../../manual/sounds/acid-lama.webm)

[![Listen: THE SINGERS, soprano, tenor, growler, screamer](../../manual/sounds/acid-lama-singers.avif)](../../manual/sounds/acid-lama-singers.webm)

A singing monk on the ACID page, and six singers made from recordings: one voice that sings vowels, played on the keys or with a finger on his pad, and put
through what the rest of the page is for. [Lama.hpp](../../../brain/src/ACID/LAMA/Lama.hpp),
[Lama.cpp](../../../brain/src/ACID/LAMA/Lama.cpp), the recorded singers
[Voices.cpp](../../../brain/src/ACID/LAMA/Voices.cpp), his face [LamaPanel.cpp](../../../brain/src/ACID/LAMA/LamaPanel.cpp) and theirs
[Faces.cpp](../../../brain/src/ACID/LAMA/Faces.cpp), the process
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
- **SAYS** begins each note with an L, a B or an M: the mouth is shut for 50 to 85 ms (a table of what that takes off at each
  frequency), then opens in 30 to 45 ms. A held note that goes to another says it again.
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
vibrato. Twenty-five presets, on the panel's `<` and `>`; the name touched puts a changed one back.

## The recorded singers

SINGER puts another in the monk's place: SOPRANO, ALTO, TENOR, BASS, GROWLER, SCREAMER. Only the voice changes. The
glide, the choir, CHANT, the acid part, the glitch box and the echo are the same for all of them, and so are the knobs.

Nothing is played back. What is kept of a person is a file of 17 kB (a rough voice: 280 kB) in
[voices/](../../../brain/src/ACID/LAMA/voices/README.md), where their sources and licences (CC BY 4.0) are too:

- **the envelope** of the spectrum, 64 bands spaced as the ear has them, for each of the five vowels at a low, a middle and a
  high part of the person's range, and the same of the breath between the partials;
- **the wavering** of the envelope, the pitch and the level over two seconds of a held note;
- for the growler and the screamer, **the texture**: under three seconds of the sound, its vowel and its level evened out.

`lama::Throat` sings with it. Every 256 samples the envelope of that moment (vowel, pitch, HEAD, THROAT, SAYS) becomes a
minimum-phase impulse by way of the cepstrum, and each cycle of the pitch adds that impulse where the monk adds his
grain. The breath is noise, and a rough voice its texture, read at the speed of the key and filtered by the same envelope in
overlapping frames: the key moves the growl, the vowel stays where it is. The transforms cost the same for one singer as
for a choir of six.

Against the recordings, dry, on one note each: the sung envelopes agree within 1.3 to 3.2 dB (rms, up to 8 kHz), the rough ones
within 0.8 to 2.7 dB, the pitch within a tenth of a semitone. On the Pi 4 a sung voice takes 7 % of a
core and six of them 8 %, a rough one 4 to 5 % (the monk: 2 %, six of him 5 %).

### A singer of your own

    brain/tools/voices.py sung  brain/src/ACID/LAMA/voices/NAME.voice a=a1.wav,a2.wav e=... i=... o=... u=...
    brain/tools/voices.py rough brain/src/ACID/LAMA/voices/NAME.voice a=a.wav i=i.wav u=u.wav

Dry recordings of one person, held or slow notes, an octave and a half or more of each vowel for `sung`; `rough` needs three
seconds of an "ah", the other two if there are any. It needs numpy and scipy. To replace a singer, use that one's file name and
build. To add one: `TWONK_VOICE` and `Voice::of` in Voices.cpp, `Voice::count`, `Lama::Who`, the name in
`Lama::positionName`, and a `Look` and the cases of a picture in Faces.cpp.

## The panel

Who sings and what they say are chosen at the foot of the picture. Each has a face of their own, nobody's portrait.

He is drawn as he sings: the mouth has the vowel's shape and opens with the level, the brows and the head rise with the
pitch, the note is lit on his halo, rings go out with each one, his third eye opens as the filter does. A piece the
glitch box works on slips his picture the same way.

On the pad SCALE lays the notes on a scale (from C) and SPAN is its width, one to three octaves; FREE slides between them.

SEQUENCER is the one the Pro-One, the Wasp and the PIF have ([StepSeq.hpp](../../../brain/src/NOTES/StepSeq.hpp)): three
pages of sixteen values, here PITCH, VOWEL and CUTOFF to begin with, drawn as bars. DICE THE PAGE throws new ones, on a
pitch page out of a minor chord and its neighbours.

## Tests

`make test_lama` in `brain/test`: each singer's pitch, vowels, head, consonant and rest, the vowels' formants, glide, pad, wheel, filter, echo times, the glitch box, every
control's ends, the presets' loudness. `make test_synth_cell`: the cell against the same class, sample for sample.
`TWONK_ACID_LAMA=1 TWONK_LAMA_DEMO=2 ./build.sh screenshot --view ACID` draws him singing with no sound running (the last
digit the vowel, 0 to 4; the one before it the glitch, 1 to 5, and before that the singer, 1 to 6: `502` is the growler on an AH); `TWONK_LAMA_SEQ=1` shows the sequencer.
