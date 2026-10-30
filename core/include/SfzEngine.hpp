#pragma once

#include <memory>
#include <string>

/// @file SfzEngine.hpp
/// @brief SFZ sample playback (liquidsfz), one instrument per slot.

/// @brief Polyphonic SFZ sample engine: one liquidsfz synth per instrument slot.
///
/// The hand-rolled @ref Sampler stays the synthesized-drum engine; this is the parallel sample
/// engine, so a track can be synth- or sample-sourced and the two are summed in the callback.
/// @ref setOutputSampleRate and @ref loadInstrument run on the control thread; @ref noteOn,
/// @ref noteOff and @ref render are called only from the audio callback.
class SfzEngine {
public:
    static constexpr int slotCount = 16;  ///< Instrument slots (one SFZ each).

    SfzEngine();
    ~SfzEngine();
    SfzEngine(const SfzEngine&) = delete;
    SfzEngine& operator=(const SfzEngine&) = delete;

    /// @brief Set the output sample rate (control thread, before loading).
    void setOutputSampleRate(unsigned int rate);

    /// @brief Load an SFZ instrument into a slot (control thread; not realtime-safe).
    /// @param slot    Slot index in [0, @ref slotCount).
    /// @param sfzPath Path to the .sfz file.
    /// @return @c true if the instrument loaded.
    /// @warning Not safe to call on a slot that the audio thread is currently playing; load while
    ///          that slot is idle (hot-swap during playback is a later refinement).
    bool loadInstrument(int slot, const std::string& sfzPath);

    /// @brief Whether a slot has a loaded instrument.
    bool loaded(int slot) const;

    /// @brief Trigger a note on a slot's instrument. Realtime; audio thread only.
    void noteOn(int slot, int key, int velocity);

    /// @brief Release a note on a slot's instrument. Realtime; audio thread only.
    void noteOff(int slot, int key);

    /// @brief Mix all loaded instruments into the interleaved output. Realtime; audio thread only.
    /// @param output     Interleaved output, @p frameCount * @p channels floats.
    /// @param frameCount Frames to render.
    /// @param channels   Interleaved channel count (liquidsfz is stereo; L/R go to channels 0/1).
    void render(float* output, unsigned int frameCount, unsigned int channels);

private:
    struct Impl;                            ///< Hides the liquidsfz types from the header.
    std::unique_ptr<Impl> impl;             ///< Opaque per-slot synth state.
    unsigned int outputSampleRate = 48000;  ///< Output rate applied to new synths.
};
