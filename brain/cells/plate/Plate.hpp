#pragma once

#include <vector>

/// @file Plate.hpp
/// @brief The REVERB cell's tank (main.cpp runs it): Dattorro's plate.

namespace plate {

/// @brief The values, each in [0, 1], in this order.
enum Value { pDecay, pDamp, pPredelay, pSize, pMod, pMix, valueCount };
constexpr float maxPredelay = 0.1f;   ///< seconds at the top of PREDELAY

/// @brief A plate reverb after Jon Dattorro, "Effect Design, Part 1" (JAES, 1997).
///
/// The published figure-of-eight tank: a band-limited input through four diffusing
/// allpasses into two cross-coupled halves, each a modulated allpass, a delay, a damping
/// low-pass, a second allpass and another delay, with the output taken from seven taps
/// per side. The paper's lengths are for 29761 Hz and are scaled to the running rate.
/// The algorithm is published and free of licence terms; this is a plain implementation.
/// About fifty multiply-adds a sample, so it runs comfortably on a Pi 3.
class Plate {
public:
    /// @brief Allocate the delay lines for @p rate. Not on the audio thread.
    void prepare(float rate);
    void reset();   ///< @brief Silence the tank. Audio thread.
    /// @brief Add the reverb of a stereo block, in place.
    void process(float* left, float* right, unsigned int frames, const float* values);

private:
    /// @brief A delay line of a power-of-two length.
    struct Line {
        std::vector<float> data;
        unsigned int mask = 0, pos = 0;
        void allocate(unsigned int samples);
        void clear();
        void write(float x) { pos = (pos + 1) & mask; data[pos] = x; }
        float tap(unsigned int ago) const { return data[(pos - ago) & mask]; }
        float tapFrac(float ago) const;   ///< linear interpolation, for the modulated allpasses
    };
    /// @brief Dattorro's allpass: the line holds w = x + g * delayed, the output is delayed - g * w.
    static float allpass(Line& line, float x, float delayed, float g)
    {
        const float w = x + g * delayed;
        line.write(w);
        return delayed - g * w;
    }

    float rate = 48000.0f;
    float scale = 1.0f;     ///< this rate over the paper's 29761 Hz
    Line pre, in1, in2, in3, in4;
    Line ap1L, d1L, ap2L, d2L, ap1R, d1R, ap2R, d2R;
    float band = 0.0f, dampL = 0.0f, dampR = 0.0f;   ///< one-pole states
    float lfo = 0.0f;       ///< phase of the tank's modulation, 0..1
};

}  // namespace plate
