/// @file
/// @brief The whole instrument: voices, the chain, and the output.
#pragma once

#include "Config.hpp"
#include "DelayLines.hpp"
#include "PolyChain.hpp"
#include "PpgTable.hpp"
#include "Voice.hpp"
#include "Wavetable.hpp"

#include <cstddef>
#include <cstdint>

namespace evolver {

/// @brief Everything above the voices: note routing, mixing and the delay.
///
/// One of these runs on the board. It owns the waveshape banks, because every
/// voice reads the same ones, and it owns the chain, because deciding whose
/// note it is has to happen before a voice sees it.
class Engine {
public:
    /// @brief Bring the engine up.
    /// @param fs sample rate in Hz.
    /// @note Fills the waveshape banks, which is slow; call it before audio
    ///       starts, never from the callback.
    void init(float fs);

    /// @brief Give one voice the memory its delay and feedback loops need.
    /// @param index which voice.
    /// @param feedbackLeft buffer for the left feedback loop.
    /// @param feedbackRight buffer for the right feedback loop.
    /// @param loopFrames how long each feedback buffer is.
    /// @param delayBuffer buffer for that voice's delay, which is mono.
    /// @param delayFrames how long the delay buffer is.
    /// @note The buffers must outlive the engine. Where they live is the
    ///       board's business - internal RAM, or PSRAM once it is fitted.
    void setVoiceMemory(int index, float* feedbackLeft, float* feedbackRight, int loopFrames,
                        float* delayBuffer, std::size_t delayFrames);

    /// @brief Hand the engine a block of external audio.
    /// @param left @ref audioBlock samples, or nullptr for none.
    /// @param right @ref audioBlock samples, or nullptr for none.
    /// @note The pointers are kept only for the next @ref renderBlock.
    void setExternalInput(const float* left, const float* right);

    /// @brief Describe this board's place in the chain.
    /// @param unitsAhead voices taken by the units upstream.
    void setChain(int unitsAhead) { chain.configure(unitsAhead, voiceCount); }

    /// @brief Handle a note-on.
    /// @param note MIDI note number.
    /// @param velocity MIDI velocity; zero is a note-off.
    void noteOn(std::uint8_t note, std::uint8_t velocity);

    /// @brief Handle a note-off.
    /// @param note MIDI note number.
    void noteOff(std::uint8_t note);

    /// @brief Silence every voice.
    void allNotesOff();

    /// @brief Render one block.
    /// @param[out] left receives @ref audioBlock samples.
    /// @param[out] right receives @ref audioBlock samples.
    /// @note Realtime-safe. Called from the audio interrupt.
    void renderBlock(float* left, float* right);

    /// @brief A voice, so a patch can be edited.
    /// @param index which voice.
    /// @return that voice, or voice 0 if @p index is out of range.
    Voice& voice(int index);

    /// @brief The Prophet VS waveshape bank, for loading dumps into.
    /// @return the bank.
    WaveBank& waveBank() { return bank; }

    /// @brief The PPG-style tables, for loading data into.
    /// @return the tables.
    PpgTable& ppgTables() { return ppg; }

    /// @brief How many voices are sounding.
    /// @return the count, for telemetry.
    int activeVoices() const;

private:
    float fs = 44100.0f;
    WaveBank bank;
    PpgTable ppg;
    Voice voices[voiceCount];
    PolyChain chain;
    const float* externalLeft = nullptr;
    const float* externalRight = nullptr;
    float masterLevel = 0.8f;

    float mixLeft[audioBlock] = {};
    float mixRight[audioBlock] = {};
};

}  // namespace evolver
