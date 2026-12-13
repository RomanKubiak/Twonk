/// @file
/// @brief The synth engine: voices, global effects, mixer and MIDI clock.
#pragma once

#include <array>
#include <cstdint>

#include "Bbd.hpp"
#include "Chorus.hpp"
#include "Command.hpp"
#include "Config.hpp"
#include "Mixer.hpp"
#include "SpscQueue.hpp"
#include "Voice.hpp"

namespace odyssey {

/// @brief Owns @ref voiceCount voices, the stereo chorus and BBD delay, the
/// mixer, and the MIDI-clock state used for LFO sync and MIDI retrigger.
///
/// Control events (from Midi / Link) call @ref noteOn etc. on core 0; audio is
/// produced by @ref renderBlock on core 1, from the I2S DMA IRQ.
///
/// Nothing is applied on the calling core: every control method only posts a
/// @ref Command to a lock-free queue, and @ref renderBlock drains it before it
/// renders. So the voices, patches and clock state are touched by core 1 alone,
/// and a note-on can no longer be rendered half-applied. The cost is that
/// events land on a block boundary (1.3 ms at 64 frames), which the MIDI clock
/// works around by carrying its own arrival timestamp.
///
/// @note The telemetry getters are read from core 0 while core 1 writes them.
/// Those are single words holding a count or a level, so a stale read is the
/// worst case and is harmless.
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
    ///
    /// Timestamped as it is posted, so the tempo estimate keeps its accuracy
    /// even though the pulse is not applied until the next block.
    void clockTick();
    /// @brief MIDI start / continue.
    void clockStart();
    /// @brief MIDI stop.
    void clockStop();

    /// @brief Render @ref audioBlock frames into @p left / @p right.
    /// @param[out] left left output block (normalised).
    /// @param[out] right right output block (normalised).
    void renderBlock(float* left, float* right);

    /// @brief Read a voice's patch, to confirm what the board actually holds.
    /// @param voice voice index; clamped into range.
    const Patch& voicePatch(int voice) const {
        const int i = voice < 0 ? 0 : (voice >= voiceCount ? voiceCount - 1 : voice);
        return voices[static_cast<std::size_t>(i)].patch();
    }
    float masterLevel() const { return master; }        ///< master output level
    float delayReturnLevel() const { return delayReturn; }  ///< delay send return
    const Chorus& chorusUnit() const { return chorus; } ///< the chorus, read-only
    const Bbd& delayUnit() const { return bbd; }        ///< the BBD delay, read-only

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
    void setTestTone(float amplitude);

    /// @brief Absolute peak of the last rendered block, 0..1.
    float outputPeak() const { return peak; }
    /// @brief Blocks rendered since start. The I2S clock paces this, so the host
    /// can check the real frame rate: blocks/s * audioBlock should be sampleRate.
    std::uint32_t blocksRendered() const { return blocks; }
    /// @brief Tempo detected from the MIDI clock, in BPM (0 if not running).
    ///
    /// The quarter-note phase advances @c clockInc per sample and wraps once
    /// per quarter note, so this is that rate expressed in beats per minute.
    float tempoBpm() const {
        return clockRunning ? clockInc * static_cast<float>(sampleRate) * 60.0f : 0.0f;
    }

    /// @brief Control events dropped because the queue was full.
    ///
    /// Should stay at zero: the queue holds far more than a block's worth of
    /// MIDI. A non-zero value means control is arriving faster than the audio
    /// core drains it, and notes or parameter edits have been lost.
    std::uint32_t droppedCommands() const { return dropped; }

private:
    void post(const Command& cmd);
    void drain();                   ///< apply every queued command (core 1)
    void apply(const Command& cmd);

    void applyNoteOn(std::uint8_t chan, std::uint8_t note, std::uint8_t vel);
    void applyNoteOff(std::uint8_t chan, std::uint8_t note);
    void applyBend(std::uint8_t chan, std::int16_t bend);
    void applyCc(std::uint8_t chan, std::uint8_t cc, std::uint8_t val);
    void applyParam(std::uint8_t voice, std::uint16_t param, std::uint16_t value);
    void applyClockTick(std::uint32_t atUs);
    void setGlobal(std::uint16_t param, std::uint16_t value);

    /// Control from core 0, applied on core 1. Sized so a full MIDI burst - a
    /// bulk patch dump is the worst case - fits between two blocks.
    SpscQueue<Command, 512> commands;
    std::uint32_t dropped = 0;      ///< writes that found the queue full (core 0)

    std::array<Voice, voiceCount> voices;
    Chorus chorus;
    Bbd bbd;

    float master = 0.8f;
    float delayReturn = 0.0f;   ///< delay send return level (bbd runs fully wet)

    bool clockRunning = false;
    std::uint32_t clockPulses = 0;      ///< 24 ppqn
    std::uint32_t clockPulse = 0;       ///< the pulse it is on, 0 .. divisionCycle - 1
    float pulseFrac = 0.0f;             ///< how far towards the next pulse, 0..1
    float clockInc = 0.0f;              ///< per-sample advance
    std::uint32_t lastPulseUs = 0;      ///< arrival of the last clock pulse
    bool havePulse = false;             ///< whether lastPulseUs means anything yet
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

    // per-block scratch: the stage buses and the clock position (in pulses) per sample
    std::array<float, audioBlock> busL{}, busR{}, busChorus{}, busDelay{}, clockAt{};
    std::array<float, audioBlock> voiceBuf{};   ///< one voice's block before mixing
    std::array<float, audioBlock> delayR{};     ///< the delay's right channel (busDelay is its left)
};

}  // namespace odyssey
