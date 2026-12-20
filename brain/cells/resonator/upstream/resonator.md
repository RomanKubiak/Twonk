# Resonator (Rings)

Resonator is Mutable Instruments Rings as an audio effect that also
takes MIDI. It is also built a second time as **Resonator Instrument**
(see below). The DSP is upstream's `rings/dsp` used unchanged (`Part`,
`StringSynthPart` and `Strummer`); `plugins/resonator/resonator.cpp`
does what the hardware's `cv_scaler.cc`, `ui.cc` and `rings.cc` do
around it.

## Running the DSP

- Rings renders 24 frames at a time at **48 kHz** (`dsp/dsp.h`). At a
  48 kHz host nothing is resampled (latency: one block); at other rates
  `mb_resample` converts the input and output, and the latency grows by
  the two converters.
- Knobs and CVs are read once per block, as `CvScaler::Read`: the same
  laws (quadratic bipolar attenuverters, quartic for FM), the same
  per-channel low-pass coefficients, the FM slew, the Frequency
  quantizer with hysteresis and the chord hysteresis.
- The output is clipped to full scale as the codec does, then mixed by
  the Stereo knob; the host gets a safety clip and subnormals flushed.

## The IN jack

The plugin's stereo input, summed to mono, is the IN jack. On the
hardware, an unpatched IN switches Rings to its internal exciter (a
noise burst on each strum, with a different excitation filter). In a
DAW "patched" isn't visible, so the IN jack on the panel steps through
three modes (also the Input parameter):

- **Auto** (default): patched while the input has signal (above the
  firmware's noise gate in the last 2 s), the internal exciter
  otherwise. So the plugin works as an effect on an audio track, and
  as an instrument on a MIDI-only track, with no setting. Plugin-only.
- **Patched**: always the audio input, as with a cable in.
- **Unplugged**: always the internal exciter; the input is ignored.

Input Gain (-24..+12 dB) sits in the strip. The firmware's noise gate
is kept.

## Resonator Instrument

Many hosts (Ableton, Cubase, Studio One…) sort plugins by their
category: an effect only goes on audio tracks and an instrument only
on MIDI tracks. Reaper and FL Studio let either go anywhere. Resonator
is categorised as an effect (VST3 `Fx`, CLAP `audio-effect`), so in the
strict hosts it couldn't be played as an instrument, although the IN
jack's Auto mode makes it work as one.

Tagging one plugin as both was not safe: hosts that see `Instrument`
can treat it as an instrument only, which would stop it going on an
audio track. So the same code is built twice:
`plugins/resonator_instrument/` has only a `DistrhoPluginInfo.h` (its
own name, IDs and instrument categories) and a `CMakeLists.txt` that
builds `plugins/resonator/`'s sources with it. Nothing else differs,
so any change to Resonator applies to both. Keep the two
`DistrhoPluginInfo.h` files identical apart from names, IDs and
categories.

## MIDI, strum and pitch

- Two MIDI switches, lit labels under their jacks, on by default and
  independent: **MIDI Pitch** (under V/OCT) lets notes and pitch bend
  set the pitch; **MIDI Strum** (under STRUM) lets notes strum. Both
  off, the plugin ignores MIDI, so it can sit after a synth on a MIDI
  track as a plain effect. With MIDI Pitch off, V/Oct counts as
  unplugged when its jack is, so input onsets strum, as on the module;
  MIDI Strum still strums on each note, at the knob's pitch.
- A note sets V/Oct (C4 = 0 V, plus the jack) and, with **MIDI Strum**
  on (default), strums. The strummer ignores strums closer than 10 ms
  (`rings.cc`), so MIDI strums are queued 10 ms apart: a chord becomes
  a very fast strum instead of losing notes. Each strum takes the next
  voice, as the hardware's polyphony does.
- With MIDI Strum off, a note only sets the pitch; with the Strum jack
  unplugged too, Rings strums by itself on a change of note (or on
  input onsets), as the hardware with only V/Oct patched.
- The Strum jack strums on rising edges above 1 V.
- With MIDI Pitch on, V/Oct always counts as patched (MIDI sets the pitch). Frequency is
  always quantized to semitones: noon is the MIDI note, ±30 semitones
  around it. The hardware's unquantized Frequency (V/Oct unplugged) is
  not reachable. Pitch bend is ±2 semitones. The total pitch (Frequency,
  V/Oct, MIDI, FM) is kept within C-1..C9: Rings reads it from a table
  without a bounds check, and the plugin can reach further than the
  hardware's jacks (an out-of-range read hung clap-validator on Windows).
- Note-offs do nothing: Rings has no gate; strings ring until damped.

## Tuning marks

Arcs outside Structure's rosette show where it sounds in tune for the
current model (and, for sympathetic strings, polyphony): green where the
note is in tune, blue where it is in tune but heard octaves away (with a
label). The settings button (the cog under the title strip, at the right edge) hides either
kind; both are hidden, non-automatable parameters saved with the
project. Off in the string synth. From the firmware's
tables and renders of A2 and A3:

- **Modal:** no stiffness from 0.250 to 0.297 (`lut_stiffness` is zero),
  within 5 cents from 0.245 to 0.32. Higher up, the stretched partials
  land on harmonics again: 1, 3, 6, 10 at 0.812; 1, 4, 9, 16 at about
  0.90 to 0.93, where the fourth partial (two octaves up) is louder than
  the fundamental at high Brightness (blue, "+2 oct"); 1, 5, 12, 22 at
  0.9715.
- **String, String and Reverb:** no dispersion from 0.24 to 0.26; below,
  the curved bridge drifts a few cents sharp (16 cents at A1 at 0);
  above, the allpass sharpens quickly (+4 cents at 0.27, +25 at 0.30).
  Marked 0.18 to 0.27.
- **Sympathetic strings:** where every string is within 5 cents of an
  octave or fifth of the note (`Squash` flattens the steps of
  `ComputeSympatheticStringsNotes`), by polyphony. Below about 0.14 a
  string sits at the tonic alone, which MIDI does not move.
- **FM:** the flat steps of `lut_fm_frequency_quantizer` at whole-number
  ratios (1, 2, 3, 4, 5, 8), and 0.5 and 2.25, harmonic one and two
  octaves down.
- **Quantized sympathetic strings:** always in tune.

## Polyphony, models and the easter egg

As the hardware's buttons: Polyphony steps 1, 2, 4 (3 is the long
press, in the right-click menu); Model steps modal, sympathetic
strings, string. The three bonus models (FM voice, quantized
sympathetic strings, string and reverb: the Model button's long press)
are in its right-click menu. LEDs as the hardware's (not the colour-
blind mode): green, yellow, red, the bonus settings pulsing; a strum
blinks the polyphony LED off.

**String Synth** (strip box) is the hardware's easter egg (a long press
with the knobs set just so): a polyphonic string synth whose effect the
Model setting picks (formant, chorus, reverb, and their variants).

Calibration and the normalization probe are dropped.

## Inputs as voltages

Every CV jack is a -5..+5 V parameter; 0 V exactly is unplugged (it
matters for Strum). The ADC reads the jacks inverted with 0 V at the
calibration offset. Checked 2026-12-06: the offset default (0.505: a
10 V reference through 120k into 20k feedback) and the schematic's 100k
CV inputs make a volt 0.0606 of the ADC's range (0.2 per volt at a full
attenuverter, as Physical Synth); it was 0.1424, from the V/Oct stage. FM is
48 semitones per ADC unit × the FM attenuverter (±3.3, quartic).

## Outputs

Where the ODD and EVEN jacks were: **Stereo** (from ODD + EVEN on both
channels, which is what the hardware's ODD jack carries alone, to left ODD, right EVEN; default full stereo) and **Volume**
(audio taper, full is the module's level).

## Panel

Hole positions are from `rings/hardware_design/panel/rings.ai` (the
red circles in its vector data). The legend icons beside the LEDs and
the rosettes are our own.
