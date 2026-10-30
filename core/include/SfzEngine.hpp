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

    /// @brief Load an SFZ instrument into a slot (control thread).
    /// @param slot    Slot index in [0, @ref slotCount).
    /// @param sfzPath Path to the .sfz file.
    /// @return @c true if the instrument loaded and was queued for the audio thread.
    ///
    /// Hot-swap safe: the file is loaded here, then handed to the audio thread through a lock-free
    /// queue; the audio thread swaps it in at a callback boundary and hands the old instrument back
    /// to be deleted here. The audio thread never touches an instrument being destroyed.
    bool loadInstrument(int slot, const std::string& sfzPath);

    /// @brief Install any queued instrument swaps. Realtime; audio thread only; call once at the
    ///        start of a callback, before @ref noteOn, so new notes reach the freshly loaded synth.
    void applyPendingLoads();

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
