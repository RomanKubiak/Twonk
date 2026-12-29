#pragma once

#include <algorithm>
#include <array>
#include <cmath>

/// @file Limiter.hpp
/// @brief A stereo limiter for cells that can get loud on their own.

namespace cell {

/// @brief Holds a stereo signal under full scale, @ref lookahead frames late.
///
/// The gain is down before a peak comes out, stays while it passes and comes back in a tenth of a
/// second. Nothing under the ceiling is touched but by the delay.
class Limiter {
public:
    static constexpr unsigned int lookahead = 96;   ///< Its delay, frames (2 ms at 48 kHz).
    static constexpr float ceiling = 0.98f;   ///< The level nothing goes above, linear.

    /// @brief For @p sampleRate in Hz. Clears the state.
    void prepare(float sampleRate)
    {
        up = 1.0f - std::exp(-1.0f / (0.1f * sampleRate));
        down = 1.0f - std::exp(-5.0f / static_cast<float>(lookahead));
        reset();
    }
    /// @brief Empties the delay and lets the gain go.
    void reset()
    {
        ahead = {};
        at = held = 0;
        gain = hold = 1.0f;
    }
    /// @brief One block, in place. @return the lowest gain of the block.
    float process(float* left, float* right, unsigned int frames)
    {
        float least = 1.0f;
        for (unsigned int i = 0; i < frames; ++i) {
            const float peak = std::max(std::fabs(left[i]), std::fabs(right[i]));
            const float want = peak > ceiling ? ceiling / peak : 1.0f;
            if (want < hold) hold = want, held = lookahead;
            else if (held > 0) --held;
            else hold += (want - hold) * up;
            gain += (hold - gain) * (hold < gain ? down : up);
            least = std::min(least, gain);
            float& l = ahead[0][at];
            float& r = ahead[1][at];
            const float outL = std::clamp(l * gain, -1.0f, 1.0f), outR = std::clamp(r * gain, -1.0f, 1.0f);
            l = left[i];
            r = right[i];
            left[i] = outL;
            right[i] = outR;
            at = at + 1 == lookahead ? 0 : at + 1;
        }
        return least;
    }

private:
    std::array<std::array<float, lookahead>, 2> ahead{};
    unsigned int at = 0, held = 0;       ///< the place in it; frames until the loudest peak is out
    float gain = 1.0f, hold = 1.0f;      ///< the gain, and the one that peak needs
    float up = 0.0f, down = 0.0f;
};

}  // namespace cell
