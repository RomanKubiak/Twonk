#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

/// @file ExternalLoop.hpp
/// @brief The EXTERNAL insert: a slot's signal out to an effect on the desk and back in.
///
/// The slot's signal goes to outputs of the interface (or of the twonk mixer), through whatever is
/// plugged in there, and comes back on inputs. That takes a round trip: MEASURE sends a click and
/// times it, and the dry signal is then held back by as much, so the two are in step in a mix.

namespace external {

/// @brief A slot's settings, each a parameter "<slot>.ext.<key>".
enum Field {
    on,         ///< Off: the signal passes as if the slot were empty.
    sendTo,     ///< Where it goes: a ChannelMixer output code, 0 (the master there) is OFF here.
    backFrom,   ///< Where it comes back, see @ref backName; 0 OFF.
    sendGain,   ///< dB
    backGain,   ///< dB
    mix,        ///< 0 the signal itself, 1 only what comes back
    latency,    ///< The round trip in ms.
    early,      ///< Play a drum track's steps ahead by the round trip, so what comes back is on the beat.
    device,     ///< The device (ExternalDevices) the settings came from, 0 none; nothing to the loop itself.
    fieldCount
};

/// @brief What a setting is called and may be.
struct FieldInfo {
    const char* key;   ///< In the parameter's id.
    const char* label;   ///< On the panel.
    /// The lowest value, the highest, a knob's step ...
    float min, max, step, def;   ///< ... and the value it starts at.
};
const FieldInfo& info(int field);

/// Input channels of the interface a return can come from ...
constexpr int deviceInputs = 16, mixerInputs = 16;   ///< ... and of the twonk mixer. As ChannelMixer::inputTracks and mxrTracks.
/// 0 OFF; 1 - 16 one input, 17 - 24 a pair; 25 - 40 one of the twonk mixer's channels, 41 - 48 a pair.
constexpr int backCodes = 1 + (deviceInputs + mixerInputs) * 3 / 2;
const char* backName(int code);

/// @brief The input channels of a return (from @ref deviceInputs up the mixer's). One input: both the same.
struct Channels {
    /// From 0; -1: OFF ...
    int left = -1, right = -1;   ///< ... and the right one.
};
Channels backChannels(int code);

/// @brief What MEASURE found.
enum Result { pending = -100, noReturn = -1, tooNoisy = -2 };   ///< 0 and up: frames

/// @brief One slot's loop. Set from any thread, run on the audio thread; nothing allocated after the start.
class Loop {
public:
    static constexpr int maxLatencyMs = 500;   ///< The longest round trip the dry signal can be held back by.

    Loop();
    void setRate(float hz);                         ///< @brief While the audio is stopped.
    /// @brief Set @ref Field @p field, brought within its range; one there is not is ignored. Any thread.
    void set(int field, float value);
    float get(int field) const { return values[static_cast<std::size_t>(field)].load(std::memory_order_relaxed); }   ///< @brief As set. Any thread.
    void clear() { clearing.store(true, std::memory_order_release); }   ///< @brief The slot is another's now.

    /// @brief One block: @p left and @p right are replaced by what the slot gives, @p outLeft and
    ///        @p outRight are what to send. @p inLeft and @p inRight came back (null: nothing does).
    void process(float* left, float* right, unsigned int frames, const float* inLeft, const float* inRight, float* outLeft, float* outRight);

    /// @brief Time the round trip: a moment of silence, then of listening to the noise there is, then a click. Any thread.
    void measure() { result.store(pending), wanted.store(true, std::memory_order_release); }
    bool measuring() const { return result.load() == pending; }   ///< @brief Whether MEASURE is still under way.
    int measured() const { return result.load(); }  ///< @brief A @ref Result or frames.
    float takePeak(bool back) { return (back ? backPeak : sendPeak).exchange(0.0f); }   ///< @brief Since it was last asked.

private:
    struct Ramp {
        float now = 0.0f;
        bool fresh = true;
    };
    float ramp(Ramp& r, float to, unsigned int frames);
    void listen(unsigned int frames, const float* inLeft, const float* inRight, float* outLeft, float* outRight);

    std::array<std::atomic<float>, fieldCount> values;
    std::atomic<bool> clearing{false}, wanted{false};
    std::atomic<int> result{noReturn};
    std::atomic<float> sendPeak{0.0f}, backPeak{0.0f};

    float rate = 48000.0f;
    std::vector<float> dryLeft, dryRight;   ///< the dry signal on its way
    std::size_t at = 0;
    Ramp active, sending, coming, wet;
    // MEASURE: first the loop runs empty, then the noise, then the click, then until it comes back or long enough
    bool running = false;
    unsigned int clock = 0;
    float noise = 0.0f;
};

}  // namespace external
