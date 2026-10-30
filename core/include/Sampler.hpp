#pragma once

#include "Sample.hpp"

#include <array>

/// @file Sampler.hpp
/// @brief Polyphonic one-shot sample playback engine.

/// @brief Fixed-pool polyphonic sampler: a bank of sample slots played by a pool of voices.
///
/// @ref setSample and @ref setOutputSampleRate run on the control thread before playback.
/// @ref noteOn, @ref noteOff and @ref render are called only from the audio callback, so they take
/// no locks and allocate nothing - safe on the realtime thread.
class Sampler {
public:
    static constexpr int slotCount = 16;   ///< Number of sample slots.
    static constexpr int voiceCount = 16;  ///< Maximum simultaneous voices (polyphony).

    /// @brief Set the audio output rate so playback pitch is correct (control thread).
    /// @param rate Output sample rate in Hz.
    void setOutputSampleRate(unsigned int rate);

    /// @brief Load a sample into a slot (control thread; the slot must be idle).
    /// @param slot   Slot index in [0, @ref slotCount).
    /// @param sample Sample to move in.
    void setSample(int slot, Sample sample);

    /// @brief Trigger a slot on a free (or stolen) voice. Realtime; audio thread only.
    /// @param slot          Slot to play.
    /// @param velocity      Gain in [0, 1].
    /// @param pitch         Playback rate multiplier (1.0 = original pitch); the "tune" control.
    /// @param decaySeconds  Extra per-note exponential amp decay; large = the sample's own decay.
    void noteOn(int slot, float velocity, float pitch, float decaySeconds = 100.0f);

    /// @brief Release any voices currently playing a slot. Realtime; audio thread only.
    /// @param slot Slot to release.
    void noteOff(int slot);

    /// @brief Mix all active voices into an interleaved output buffer. Realtime; audio thread only.
    /// @param output     Interleaved output, @p frameCount * @p channels floats, pre-silenced.
    /// @param frameCount Frames to render.
    /// @param channels   Interleaved channel count (the mono voices are spread across them).
    void render(float* output, unsigned int frameCount, unsigned int channels);

private:
    /// @brief Amplitude stage of a voice.
    enum class Stage { idle, attack, playing, release };

    /// @brief One playing instance of a sample.
    struct Voice {
        int slot = -1;              ///< Slot being played, or -1 when idle.
        double position = 0.0;      ///< Read position in source frames.
        double step = 1.0;          ///< Source frames advanced per output frame.
        float gain = 0.0f;          ///< Velocity gain.
        float envelope = 0.0f;      ///< Current amplitude envelope level.
        float envelopeStep = 0.0f;  ///< Per-frame envelope increment for the current stage.
        float decayEnv = 1.0f;      ///< Per-note "decay" amp multiplier (the synth decay control).
        float decayCoef = 1.0f;     ///< Per-frame multiplier applied to @ref decayEnv.
        Stage stage = Stage::idle;  ///< Current amplitude stage.
        unsigned int age = 0;       ///< Allocation order, for voice stealing.

        bool active() const { return stage != Stage::idle; }
    };

    /// @brief Find an idle voice, or steal the oldest active one.
    Voice& allocateVoice();

    std::array<Sample, slotCount> slots;   ///< Sample bank (control thread owns the buffers).
    std::array<Voice, voiceCount> voices;  ///< Voice pool.
    unsigned int outputSampleRate = 48000; ///< Output rate for pitch conversion.
    unsigned int ageCounter = 0;           ///< Monotonic counter stamping voice allocations.
};
