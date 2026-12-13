/// @file
/// @brief The mixer's sound: 32 channel strips - 16 analogue inputs and the core's 16 USB
///        channels - (EQ, compressor, fader, pan, four sends), a stereo delay, a reverb, two aux
///        sends for outboard effects, and 32 outputs (16 analogue, 16 to the core over USB) that
///        each play any of them. No Arduino in it: it builds and is tested on the host.
#pragma once

#include "MixerSpec.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace gmix {

/// @brief An RBJ biquad, direct form 1 transposed.
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;
    void lowShelf(float fs, float hz, float db);
    void highShelf(float fs, float hz, float db);
    void peak(float fs, float hz, float db, float q);
    void lowpass(float fs, float hz);
    float process(float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

/// @brief A feed-forward compressor: peak detector, soft knee of 6 dB, in the log domain.
struct Compressor {
    float threshold = -18, ratio = 3, makeup = 1;
    float attack = 0, release = 0;   ///< one-pole coefficients
    float env = 0;                   ///< the gain reduction now, dB (<= 0)
    void set(float fs, float thresholdDb, float ratioIn, float attackMs, float releaseMs, float makeupDb);
    float gainFor(float level);      ///< the gain for one sample's absolute level
};

/// @brief The stereo delay, on memory the board hands it (PSRAM on a Teensy 4.1).
class Delay {
public:
    void init(float fs, float* left, float* right, std::size_t frames);
    void set(float timeLms, float timeRms, float feedback, float dampHz, bool pingPong);
    void process(float inL, float inR, float& outL, float& outR);
    std::size_t frames() const { return length; }
private:
    float fs = 48000;
    float* lineL = nullptr;
    float* lineR = nullptr;
    std::size_t length = 0, write = 0;
    float readL = 1, readR = 1;          ///< delay in samples, smoothed toward the target
    float targetL = 1, targetR = 1;
    float feedback = 0;
    bool pingPong = false;
    Biquad dampL, dampR;
    float tap(const float* line, float delay) const;
};

/// @brief The reverb: an eight-line feedback delay network with a Householder matrix, a damping
///        filter in every line and a predelay. Its memory is its own (internal RAM).
class Reverb {
public:
    static constexpr int lines = 8;
    static constexpr int maxLine = 5200;      ///< the longest line at size 1, 48 kHz
    static constexpr int maxPredelay = 4800;  ///< 100 ms at 48 kHz
    void init(float fs);
    void set(float size, float decaySeconds, float dampHz, float predelayMs, float width);
    void process(float inL, float inR, float& outL, float& outR);
private:
    float fs = 48000;
    std::array<int, lines> length{};
    std::array<int, lines> pos{};
    std::array<float, lines> gain{};
    std::array<Biquad, lines> damp{};
    float width = 1;
    int predelay = 0, prePos = 0;
    float mem[lines][maxLine] = {};
    float pre[maxPredelay] = {};
};

/// @brief One parameter change on its way to the audio thread.
struct Change { std::uint8_t target, index; std::uint16_t raw; };

class Mixer {
public:
    static constexpr int maxBlock = 128;

    /// @param delayL,delayR the delay's memory, @p delayFrames each (nullptr: no delay).
    /// @param fs the sample rate in Hz.
    /// @param delayFrames the length of each delay buffer, in frames.
    void init(float fs, float* delayL, float* delayR, std::size_t delayFrames);

    /// @brief A change from another thread (the MIDI loop): applied at the next block.
    /// @return false if the queue was full (the change is lost).
    bool post(std::uint8_t target, std::uint8_t index, int raw);
    /// @brief A change applied now (same thread as @ref process, or before it starts).
    void apply(std::uint8_t target, std::uint8_t index, int raw);
    /// @brief The 14-bit value a parameter holds.
    int raw(std::uint8_t target, std::uint8_t index) const;

    /// @brief One block: @p in[stripCount][frames] to @p out[outputCount][frames], frames <= @ref maxBlock.
    void process(const float* const* in, float* const* out, int frames);

    // meters: peaks since last read, 0..1+; read and cleared from the other thread
    float inputPeak(int ch) { return take(inPeak[ch]); }
    float outputPeak(int o) { return take(outPeak[o]); }
    float gainReduction(int ch) const { return channels[ch].comp.env; }   ///< dB, <= 0

private:
    struct Channel {
        float gain = 1, panL = 0.7071f, panR = 0.7071f;
        bool mute = false, solo = false, invert = false, eqOn = false, compOn = false, pre = false;
        Biquad low, mid, high;
        Compressor comp;
        std::array<float, sendCount> send{};
        // smoothed, so a fader moves without zipper noise
        float gainNow = 1, panLNow = 0.7071f, panRNow = 0.7071f;
        std::array<float, sendCount> sendNow{};
    };
    void refreshChannel(int ch);
    void refreshBus(std::uint8_t target);
    static float take(std::atomic<float>& peak) { return peak.exchange(0.0f, std::memory_order_relaxed); }

    float fs = 48000;
    std::array<Channel, stripCount> channels{};
    std::array<std::array<std::uint16_t, inputParamCount>, stripCount> inRaw{};
    std::array<std::uint16_t, delayParamCount> delayRaw{};
    std::array<std::uint16_t, reverbParamCount> reverbRaw{};
    std::array<std::uint16_t, masterParamCount> masterRaw{};
    std::array<std::array<std::uint16_t, outputParamCount>, outputCount> outRaw{};
    Delay delay;
    Reverb reverb;
    float delayReturn = 1, delayToReverb = 0, reverbReturn = 1;
    float mainGain = 1, aux1Gain = 1, aux2Gain = 1;
    std::array<std::uint8_t, outputCount> outSourceOf{};
    std::array<float, outputCount> outGainOf{};
    bool anySolo = false;
    // the queue from the MIDI loop
    static constexpr int queueSize = 256;
    std::array<Change, queueSize> queue{};
    std::atomic<std::uint32_t> head{0}, tail{0};
    std::array<std::atomic<float>, stripCount> inPeak{};
    std::array<std::atomic<float>, outputCount> outPeak{};
    // work buffers
    float direct[stripCount][maxBlock] = {};
    float post_[stripCount][maxBlock] = {};
    float bus[8][maxBlock] = {};   ///< mainL, mainR, aux1, aux2, delayL, delayR, reverbL, reverbR
};

}  // namespace gmix
