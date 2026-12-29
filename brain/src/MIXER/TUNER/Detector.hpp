#pragma once

#include <array>
#include <cstddef>
#include <vector>

/// @file Detector.hpp
/// @brief The TUNER insert's ear: the pitch of one string, to a fraction of a cent.

namespace tuner {

constexpr float lowest = 27.0f;      ///< Hz: under a five-string bass's low B (30.9).
constexpr float highest = 1400.0f;   ///< Hz: over a guitar's 24th fret (1319).

/// @brief Finds the pitch of a single note as it goes by.
///
/// The sound is brought down to about 12 kHz and compared with itself shifted (the normalised square
/// difference of McLeod's method): the first shift that fits nearly as well as the best is the
/// period. The period is then measured again over as many of its repeats as fit, which takes the
/// error of the coarse steps down with it. The work of a reading is spread over the blocks until
/// the next one, so no block is much longer than another.
class Detector {
public:
    /// @brief Before the first block; allocates. Clears the state.
    void prepare(float sampleRate);
    void reset();
    /// @brief Listen to a block: @p left and @p right are added. Realtime.
    void process(const float* left, const float* right, unsigned int frames);
    /// @brief The pitch in Hz, steadied over the last readings; 0 while there is none.
    float frequency() const { return shown; }
    /// @brief How well the last reading's periods fit each other, 0..1.
    float clarity() const { return fit; }

private:
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float run(float x);
        void lowpass(float hz, float q, float rate);
        void highpass(float hz, float q, float rate);
    };
    static constexpr int window = 1024;   ///< Samples compared at each shift, at the low rate.
    static constexpr int hop = 256;       ///< ... and between two readings.
    static constexpr int readings = 5;    ///< The median of these is taken.

    void begin();                  ///< Take the latest sound and start a reading over it.
    void finish();                 ///< All shifts are done: find the period.
    void take(float hz);           ///< A reading; 0 for none.
    float peakAt(int lag, float& height) const;   ///< The top of the parabola through a shift and its neighbours.

    float lowRate = 12000.0f;
    int every = 4, phase = 0;      ///< One sample kept of so many.
    Biquad under, over[2];
    std::vector<float> ring;       ///< The last sound at the low rate.
    std::size_t at = 0;
    int fresh = 0;
    std::vector<float> sound;      ///< The sound a reading is made of, in order.
    std::vector<double> energy;    ///< Its squares added up, sound[0] on.
    std::vector<float> likeness;   ///< By shift, -1..1.
    int lags = 0, next = -1;       ///< How many shifts; the one to work out next, -1 for no reading under way.

    std::array<float, readings> last{};
    int known = 0, missed = 0;
    float shown = 0.0f, fit = 0.0f;
};

}  // namespace tuner
