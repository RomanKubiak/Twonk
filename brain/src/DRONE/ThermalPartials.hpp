#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

/// @file ThermalPartials.hpp
/// @brief The thermal camera's picture as PARTIALS' levels.

/// @brief Turns 8 x 8 temperatures into 64 levels, 0 (the room) to 1 (the warmest).
///
/// The room is the picture's lower quarter: followed down within half a second and up over half
/// a minute, so a hand held still stays warm. Anything within @ref dead degrees of it is silent
/// (the sensor's own noise), and at least @ref leastSpan degrees make the full level, so a room
/// with nothing warm in it stays quiet instead of being blown up. Partial 1 is the bottom left
/// of the picture, 8 the bottom right, 64 the top right.
class ThermalPartials {
public:
    static constexpr int side = 8, count = side * side;   ///< pixels, and so partials
    /// Degrees C: over the room and still silent, and the least that spans the levels.
    static constexpr float dead = 0.75f, leastSpan = 4.0f;
    using Picture = std::array<float, count>;   ///< a value a pixel, row by row from the top left

    /// @brief The picture's pixel (row 0 on top) a partial (0 the first) takes its level from.
    static constexpr int pixelOf(int partial) { return (side - 1 - partial / side) * side + partial % side; }

    /// @brief One of the eight ways to look at a picture: @p way 0-3 quarter turns clockwise,
    ///        4-7 the same mirrored left to right.
    static Picture turned(const Picture& in, int way)
    {
        Picture out{};
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x) {
                int sx = way & 4 ? side - 1 - x : x, sy = y;
                for (int t = 0; t < (way & 3); ++t) {   // back through each clockwise turn
                    const int from = sx;
                    sx = sy;
                    sy = side - 1 - from;
                }
                out[static_cast<std::size_t>(y * side + x)] = in[static_cast<std::size_t>(sy * side + sx)];
            }
        return out;
    }

    /// @brief A new picture (in degrees C), @p dt seconds after the last: the levels it asks for.
    void picture(const Picture& t, float dt)
    {
        Picture sorted = t;
        std::nth_element(sorted.begin(), sorted.begin() + count / 4, sorted.end());
        const float low = sorted[count / 4];
        const float high = *std::max_element(t.begin(), t.end());
        if (!started) {
            started = true;
            floorC = low;
            spanC = leastSpan;
        }
        floorC += (low - floorC) * (1.0f - std::exp(-dt / (low < floorC ? 0.5f : 30.0f)));
        const float span = std::max(leastSpan, high - floorC);
        spanC += (span - spanC) * (span > spanC ? 1.0f : 1.0f - std::exp(-dt / 5.0f));
        for (int k = 0; k < count; ++k)
            want[static_cast<std::size_t>(k)] =
                std::clamp((t[static_cast<std::size_t>(pixelOf(k))] - floorC - dead) / (spanC - dead), 0.0f, 1.0f);
    }

    /// @brief @p dt seconds on: the levels glide to the last picture's (it is ten a second).
    void step(float dt)
    {
        const float k = 1.0f - std::exp(-dt / 0.08f);
        for (std::size_t i = 0; i < now.size(); ++i) {
            now[i] += (want[i] - now[i]) * k;
            if (now[i] < 0.001f) now[i] = 0.0f;
        }
    }

    /// @brief 0..1; @p partial from 0, past the last one 0.
    float level(int partial) const { return partial < count ? now[static_cast<std::size_t>(partial)] : 0.0f; }
    float room() const { return floorC; }   ///< what counts as nothing there, degrees C
    void reset() { *this = ThermalPartials(); }   ///< no picture yet: the next one sets the room

private:
    Picture want{}, now{};
    float floorC = 0.0f, spanC = leastSpan;
    bool started = false;
};
