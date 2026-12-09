#pragma once

#include <cstdint>
#include <memory>

/// @file BlastDrum.hpp
/// @brief The BLAST drum model: one voice of the Twisted Electrons Blast Beats - an OPL3
///        (YMF262) rhythm instrument - with the device's effects.

/// @brief One drum voice played on its own emulated OPL3 (ymfm), in the chip's rhythm mode.
///
/// On the Blast Beats the drums are an OPL3's rhythm instruments and a microcontroller moves the
/// registers over time. So here: the chip makes the sound, the voice writes its registers. The
/// pitch fall, the multiplier fall and the effects step the F-number, MULT and TL registers about
/// once a millisecond, as the firmware does, so they keep the device's stepped, zipper character.
///
/// The instruments, and the operators the chip gives them:
///   - BD: channel 6, two-operator FM, the modulator with feedback.
///   - SD: operator 16; its phase is the noise and bit 8 of operator 13 (channel 7), so MULT,
///         which is set on operator 13, colours the snare as on the device.
///   - TOM: operator 14 on channel 8, a single operator.
///   - HAT: operator 13; its phase mixes the noise with operators 13 and 17 (channel 8): the
///          second operator's MULT and TUNE 2 move it.
///   - CYM: operator 17; its phase from operators 17 and 13 (TUNE 2 is channel 7's pitch).
///
/// The effects, per voice: tremolo and vibrato (eight shapes and two random ones), bend (the
/// tuning of the whole chip, both channels), drill (the key struck again within the step),
/// freeze (the firmware stops writing to the chip: the pitch, the LFOs and the key stay where they
/// are) and wiggle (a random move of the tone on each hit).
///
/// @note @ref hit and @ref process run on the audio thread and never allocate.
class BlastDrum {
public:
    /// @brief The rhythm instruments.
    enum Instrument : int { bassDrum, snare, tom, hat, cymbal, instrumentCount };

    static constexpr int lfoShapeCount = 10;  ///< Eight shapes, then stepped and smooth random.
    static constexpr int drillCount = 6;      ///< Drill choices: OFF, then 2, 3, 4, 6 and 8 hits a step.

    /// @brief The settings of a voice, mostly in the chip's own ranges.
    struct Settings {
        int instrument = bassDrum;  ///< @ref Instrument.
        int level = 63;             ///< Sounding operator's level, 0..63 (63 - TL).
        int wave = 0;               ///< Its waveform, 0..7.
        int mult = 1;               ///< Its MULT register, 0..15.
        float tuneHz = 147.0f;      ///< Its channel's frequency, where the fall starts (the device's: 2.1..48.5 Hz).
        float fall = 0.0f;          ///< Pitch fall, -1..1: as the device's FALL, a steady fall of the F-number
                                    ///< (negative: a rise), up to 2000 steps a second, stopping at 2.1 Hz (48.5 Hz).
        int attack = 0;             ///< 0..14: AR = 15 - attack.
        int decay = 8;              ///< 0..15: DR = 15 - decay; 15 never decays (held for the gate).
        int modLevel = 40;          ///< BD modulator level, 0..63.
        int modWave = 0;            ///< BD modulator waveform, 0..7.
        int modMult = 1;            ///< Second operator's MULT, 0..15.
        float modTuneHz = 300.0f;   ///< HAT and CYM: the second operator's channel frequency.
        float modFall = 0.0f;       ///< Multiplier fall of the second operator, -1..1 (negative: a rise),
                                    ///< up to 62.5 MULT steps a second.
        int modAttack = 0;          ///< BD modulator, as @ref attack.
        int modDecay = 10;          ///< BD modulator, as @ref decay.
        int feedback = 0;           ///< BD modulator feedback, 0..7.
        float bend = 0.0f;          ///< Tuning of the whole chip, semitones.
        float tremRate = 6.0f;      ///< Tremolo rate, Hz.
        float tremDepth = 0.0f;     ///< Tremolo depth, 0..1 (1: 24 dB).
        int tremShape = 0;          ///< Tremolo shape, 0..@ref lfoShapeCount - 1.
        float vibRate = 6.0f;       ///< Vibrato rate, Hz.
        float vibDepth = 0.0f;      ///< Vibrato depth, 0..1 (1: an octave either way).
        int vibShape = 0;           ///< Vibrato shape.
        int drill = 0;              ///< 0..@ref drillCount - 1.
        float freezeSeconds = 0.0f; ///< Time after the hit the firmware stops writing; 0: never.
        float wiggle = 0.0f;        ///< Random move of the tone per hit, 0..1.
    };

    /// @brief What the step that fires a hit changes.
    struct Hit {
        float level = 1.0f;      ///< Level in [0, 1], as attenuation of the sounding operator.
        float pitch = 0.0f;      ///< Pitch offset, semitones.
        float bright = 0.0f;     ///< Offset of the second operator's level, in [-1, 1].
        float decay = 0.0f;      ///< Offset of the decays, in [-1, 1].
        std::uint32_t gate = 0;  ///< Output frames before the key is released.
    };

    BlastDrum();
    ~BlastDrum();
    BlastDrum(const BlastDrum&) = delete;
    BlastDrum& operator=(const BlastDrum&) = delete;

    /// @brief Set the output sample rate, while the audio device is stopped.
    /// @param rate Output frames per second.
    void setSampleRate(unsigned int rate);

    /// @brief Take new settings while a sound plays (the next register update writes them). Audio thread.
    /// @param settings The voice's settings now.
    void update(const Settings& settings);

    /// @brief Key the instrument again with @p settings. Audio thread.
    /// @param settings The voice's settings.
    /// @param hit What the step changes.
    void hit(const Settings& settings, const Hit& hit);

    /// @brief Write @p frames samples of the voice into @p out (overwriting). Audio thread.
    /// @param out Where the mono samples go.
    /// @param frames How many.
    void process(float* out, unsigned int frames);

    /// @brief Whether the voice still makes sound.
    /// @return False once it has been silent for a while with its key released.
    bool sounding() const;

private:
    struct Impl;                 ///< The chip and the register state.
    std::unique_ptr<Impl> impl;  ///< Opaque.
};
