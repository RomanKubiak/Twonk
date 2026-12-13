/// @file
/// @brief The voice patch: every parameter of one ARP-Odyssey-style voice.
///
/// Signal flow (modelled on the ARP Odyssey Mk-III):
///
///   VCO1 -+        +- ring mod -+
///   VCO2 -+ mixer -+           +-> VCF (24 dB/oct LP, self-osc) -> HPF -> VCA
///   SUB  -+        +- noise ----+            ^cutoff      gain^
///   NOISE+                                   |             |
///                                        mod matrix   ADSR / gate
///
///   VCA -> drive (per voice) -> output route (L / R / stereo), level, pan,
///          chorus send, delay send.
///
/// The SUB oscillator is an addition to the Odyssey: a square paired to VCO1 at
/// -1 or -2 octaves, carrying VCO1's pitch modulation.
#pragma once

#include <array>
#include <cstdint>

#include "Config.hpp"

namespace odyssey {

/// @brief Oscillator waveform.
enum class OscWave : std::uint8_t { saw = 0, pulse = 1, tri = 2, sine = 3 };

/// @brief LFO waveform.
enum class LfoWave : std::uint8_t { sine = 0, tri = 1, square = 2, saw = 3, sampleHold = 4 };

/// @brief LFO timebase: free-running or locked to the MIDI clock.
enum class LfoSync : std::uint8_t { free = 0, midi = 1 };

/// @brief Sample & hold clock source.
enum class ShClock : std::uint8_t { lfo = 0, kbd = 1, midi = 2 };

/// @brief Modulation sources available to the mod matrix.
enum class ModSrc : std::uint8_t {
    adsr = 0, ar, lfo, lfoSq, sh, kbd, velo, wheel, count
};

/// @brief Modulation destinations available to the mod matrix.
enum class ModDst : std::uint8_t {
    vco1Pitch = 0, vco2Pitch, vco1Pwm, vco2Pwm, cutoff, vca, lfoRate, count
};

/// @brief Envelope / S&H retrigger behaviour relative to MIDI.
enum class RetrigMode : std::uint8_t { note = 0, midi = 1 };

/// @brief Per-voice distortion model.
enum class DriveModel : std::uint8_t {
    none = 0, clip, diode, germanium, rat, bigMuff, fold
};

/// @brief One VCO. The Odyssey morphs saw<->pulse via @ref mix.
struct OscPatch {
    float tune = 0.0f;      ///< semitones relative to the played note
    std::int8_t octave = 0; ///< -2..+2 octave switch
    OscWave wave = OscWave::saw;
    float mix = 0.0f;       ///< 0 = saw, 1 = pulse
    float pw = 0.5f;        ///< pulse width 0.05..0.95
    bool sync = false;      ///< hard-sync to VCO1 (VCO2 only)
    bool lfoMode = false;   ///< run in LFO range (VCO2 only)
};

/// @brief Sub oscillator: square paired to VCO1 at -1 or -2 octaves.
struct SubPatch {
    std::int8_t octave = -1;
    float level = 0.0f;
};

/// @brief Which filter the instrument was built with.
///
/// The service manual puts it plainly for the Odyssey-II: "Uses 24db/octave filter in
/// place of 12db/octave". The Mk I had the two-pole 4023, which is the one usually
/// called the most ARP-sounding of them; the Mk II had the 4035 ladder, which loses low
/// end as resonance comes up the way a transistor ladder does; the Mk III's 4075 keeps
/// more of it. The 4023 and 4075 modules are potted, so the first is modelled from its
/// slope and the last two differ by how much they give the bass back.
enum class VcfType : std::uint8_t {
    twelve = 0,   ///< 4023, two poles
    ladder,       ///< 4035, four poles, thins out with resonance
    arp4075,      ///< 4075, four poles, keeps its low end
};

/// @brief VCF settings (a low-pass that self-oscillates, plus a static HPF).
struct FilterPatch {
    VcfType type = VcfType::ladder;  ///< which filter; the four-pole is what we had
    float cutoff = 4000.0f; ///< Hz
    float reso = 0.2f;      ///< 0..1 (>~0.9 self-oscillates)
    float kbdTrack = 0.5f;  ///< keyboard tracking of cutoff, 0..1
    float hpf = 0.0f;       ///< static high-pass corner, Hz (0 = bypass)
};

/// @brief ADSR envelope (seconds; @ref sustain in 0..1).
struct AdsrPatch {
    float attack = 0.005f;
    float decay = 0.15f;
    float sustain = 0.7f;
    float release = 0.2f;
};

/// @brief AR gate generator (seconds).
struct ArPatch {
    float attack = 0.005f;
    float release = 0.2f;
};

/// @brief LFO settings; @ref div selects a MIDI-clock division when synced.
struct LfoPatch {
    float rateHz = 5.0f;
    LfoSync sync = LfoSync::free;
    std::uint8_t div = 8;       ///< a synced cycle: index into divisionPulses (8: a quarter note)
    LfoWave wave = LfoWave::sine;
};

/// @brief Sample & hold settings.
struct ShPatch {
    ModSrc source = ModSrc::lfo;
    ShClock clock = ShClock::lfo;
    std::uint8_t div = 2;       ///< on the MIDI clock: index into divisionPulses (2: a bar)
    // the S&H mixer: what is sampled is the sum of these
    float vco1Level = 0.0f;     ///< VCO1 ...
    bool vco1Square = false;    ///< ... its square, or its saw
    float noiseLevel = 0.0f;    ///< the noise generator
    float modLevel = 1.0f;      ///< the SOURCE switch's modulation source (as before the mixer)
    /// @brief OUTPUT LAG, as the panel calls it: 0 steps, 1 wanders.
    ///
    /// A slew on the held value. Without it the sample & hold is a staircase;
    /// with it the steps lean into each other and it drifts instead, which is
    /// what the slider is there for.
    float lag = 0.0f;
};

/// @brief One mod-matrix routing: @ref src drives @ref dst by a bipolar depth.
struct ModSlot {
    ModSrc src = ModSrc::lfo;
    ModDst dst = ModDst::vco1Pitch;
    float depth = 0.0f;
};

/// @brief MIDI-driven retrigger settings.
struct RetrigPatch {
    RetrigMode mode = RetrigMode::note;
    std::uint8_t div = 2;       ///< index into divisionPulses (2: a bar)
};

/// @brief Per-voice distortion settings.
struct DrivePatch {
    DriveModel model = DriveModel::none;
    float drive = 0.0f;     ///< 0..1 input gain into the shaper
    float tone = 0.5f;      ///< 0..1 post tone tilt
    float level = 1.0f;     ///< 0..1 make-up / output level
};

/// @brief Output routing and effect sends.
struct OutPatch {
    OutRoute route = OutRoute::stereo;
    float level = 0.8f;
    float pan = 0.0f;       ///< -1..1 (used when route = stereo)
    float chorusSend = 0.0f;
    float delaySend = 0.0f;
};

/// @brief The full parameter set for one voice (sane sawtooth by default).
struct Patch {
    std::uint8_t midiChan = 0;  ///< the channel this voice listens to
    OscPatch vco1{};
    OscPatch vco2{};
    SubPatch sub{};
    float mixVco1 = 0.7f;
    float mixVco2 = 0.0f;
    float noiseLevel = 0.0f;
    bool noisePink = false;
    float ringLevel = 0.0f;
    FilterPatch filter{};
    bool vcaAdsr = true;        ///< VCA follows the ADSR (else a plain gate)
    /// @brief Duophonic, as the Odyssey was: two held keys drive the two VCOs.
    ///
    /// VCO1 takes the lowest key and VCO2 the highest, through one filter, one
    /// envelope and one VCA. With a single key held both follow it, so a patch
    /// voiced for one note still detunes normally. Off, the voice is
    /// monophonic with last-note priority.
    bool duo = false;
    AdsrPatch adsr{};
    ArPatch ar{};
    LfoPatch lfo{};
    ShPatch sh{};
    std::array<ModSlot, modSlots> mods{};
    RetrigPatch retrig{};
    DrivePatch drive{};
    OutPatch out{};
};

}  // namespace odyssey
