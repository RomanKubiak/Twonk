/// @file
/// @brief The synth engine: voices, global effects, mixer and MIDI clock.
#pragma once

#include <array>
#include <cstdint>

#include "Bbd.hpp"
#include "Chorus.hpp"
#include "Config.hpp"
#include "Mixer.hpp"
#include "Voice.hpp"

namespace odyssey {

/// @brief Owns @ref voiceCount voices, the stereo chorus and BBD delay, the
/// mixer, and the MIDI-clock state used for LFO sync and MIDI retrigger.
///
/// Control events (from Midi / Link) call @ref noteOn etc.; audio is produced by
/// @ref renderBlock, called from the I2S DMA IRQ.
///
/// @warning Control methods run on core 0 and @ref renderBlock on core 1; see
/// the note on @ref Voice about the (currently lock-free) handoff.
class Engine {
public:
    /// @brief Build the voices and effects; allocate the delay in PSRAM.
    void init();

    /// @brief Start a note on every voice listening to @p chan.
    /// @param chan MIDI channel.
    /// @param note MIDI note number.
    /// @param vel velocity (0 behaves as note-off).
    void noteOn(std::uint8_t chan, std::uint8_t note, std::uint8_t vel);

    /// @brief Release a note on every voice listening to @p chan.
    /// @param chan MIDI channel.
    /// @param note MIDI note number.
    void noteOff(std::uint8_t chan, std::uint8_t note);

    /// @brief Apply a control-change message.
    /// @param chan MIDI channel.
    /// @param cc controller number.
    /// @param val controller value, 0..127.
    void controlChange(std::uint8_t chan, std::uint8_t cc, std::uint8_t val);

    /// @brief Apply a pitch-bend message.
    /// @param chan MIDI channel.
    /// @param bend signed bend, -8192..8191.
    void pitchBend(std::uint8_t chan, std::int16_t bend);

    /// @brief Set a parameter by (voice, id, 0..65535) - used by the bulk link.
    /// @param voice voice index, or @ref globalVoice.
    /// @param param a @ref Param value.
    /// @param value 0..65535 scaled to the parameter's range.
    void setParam(std::uint8_t voice, std::uint16_t param, std::uint16_t value);

    /// @brief One MIDI clock pulse (24 ppqn).
    void clockTick();
    /// @brief MIDI start / continue.
    void clockStart();
    /// @brief MIDI stop.
    void clockStop();

    /// @brief Render @ref audioBlock frames into @p left / @p right.
    /// @param[out] left left output block (normalised).
    /// @param[out] right right output block (normalised).
    void renderBlock(float* left, float* right);

    /// @brief Rough DSP load, 0..100%.
    std::uint32_t loadPercent() const { return load; }
    /// @brief Number of voices sounding in the last block.
    std::uint32_t activeVoices() const { return activeCount; }
    /// @brief Share of real time the voices took in the last block, 0..100+%.
    std::uint32_t voicePercent() const { return voiceLoad; }
    /// @brief Share the chorus took.
    std::uint32_t chorusPercent() const { return chorusLoad; }
    /// @brief Share the BBD delay took.
    std::uint32_t delayPercent() const { return delayLoad; }
    /// @brief Replace the output with a 1 kHz sine of @p amplitude (0 = off).
    ///
    /// A known signal straight into the I2S, bypassing the voices and effects,
    /// so the DAC and the analogue path can be checked against a level the
    /// firmware chose exactly.
    void setTestTone(float amplitude) { testTone = amplitude; }

    /// @brief Absolute peak of the last rendered block, 0..1.
    float outputPeak() const { return peak; }
    /// @brief Blocks rendered since start. The I2S clock paces this, so the host
    /// can check the real frame rate: blocks/s * audioBlock should be sampleRate.
    std::uint32_t blocksRendered() const { return blocks; }

private:
    void setGlobal(std::uint16_t param, std::uint16_t value);

    std::array<Voice, voiceCount> voices;
    Chorus chorus;
    Bbd bbd;

    float master = 0.8f;
    float delayReturn = 0.0f;   ///< delay send return level (bbd runs fully wet)

    bool clockRunning = false;
    std::uint32_t clockPulses = 0;      ///< 24 ppqn
    float clockPhase = 0.0f;            ///< quarter-note phase 0..1
    float clockInc = 0.0f;              ///< per-sample advance
    std::uint32_t clockSamples = 0;     ///< samples since last pulse (for tempo)
    std::array<bool, voiceCount> shPending{};
    std::array<bool, voiceCount> retrigPending{};

    std::uint32_t load = 0;
    std::uint32_t voiceLoad = 0;
    std::uint32_t chorusLoad = 0;
    std::uint32_t delayLoad = 0;
    std::uint32_t activeCount = 0;
    std::uint32_t blocks = 0;
    float peak = 0.0f;
    float testTone = 0.0f;      ///< test-tone amplitude, 0 = off
    float tonePhase = 0.0f;     ///< its phase, in turns

    // per-block scratch: the stage buses and the clock phase per sample
    std::array<float, audioBlock> busL{}, busR{}, busChorus{}, busDelay{}, clockAt{};
    std::array<float, audioBlock> voiceBuf{};   ///< one voice's block before mixing
    std::array<float, audioBlock> delayR{};     ///< the delay's right channel (busDelay is its left)
};

}  // namespace odyssey
