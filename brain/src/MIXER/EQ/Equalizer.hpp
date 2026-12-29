#pragma once

#include <array>
#include <cstddef>

/// @file Equalizer.hpp
/// @brief The console EQ: the channel strip's (in the core, Effects.hpp) and the EQ cell's
///        (src/MIXER/EQ), one source for both.

namespace fx {

/// @brief The EQ's values, each in [0, 1], in this order.
enum EqValue { eqLow, eqMid, eqMidFreq, eqHigh, eqLowCut, eqHighCut, eqValueCount };

/// @brief A biquad filter section (RBJ cookbook), two channels, transposed direct form II.
struct Biquad {
    /// @brief The coefficients, divided by a0 (so there is no a0).
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    /// @brief The filter's memory, one of each for left and right.
    std::array<float, 2> z1{}, z2{};
    bool active = false;  ///< Off: the section passes the signal untouched and costs nothing.
    /// @brief Clear the memory; the coefficients stay.
    void reset() { z1.fill(0.0f); z2.fill(0.0f); }
};

/// @brief A console EQ: low shelf, mid bell, high shelf, low cut and high cut.
class Equalizer {
public:
    /// @brief The rate in Hz; every section is worked out again at the next @ref configure.
    void setSampleRate(float rate) { sampleRate = rate; cached.fill(-1.0f); }
    /// @brief Take the @c eqValueCount values (recomputes only what changed).
    void configure(const float* values);
    /// @brief Clear the sections' memory and forget the values, so the next @ref configure takes all of them.
    void reset();
    /// @brief Filter a block in place. Audio thread, after @ref configure.
    void process(float* left, float* right, unsigned int frames);

private:
    std::array<Biquad, 5> sections{};  ///< Low cut, low shelf, mid, high shelf, high cut.
    std::array<float, eqValueCount> cached{};
    float sampleRate = 48000.0f;
};

/// @brief The defaults: flat, both cuts out of the way.
constexpr float eqDefaults[eqValueCount] = {0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 1.0f};
/// @brief Value @p value of EQ value @p which as short text ("+3.0dB", "1.2k", "OFF").
void eqText(int which, float value, char* out, std::size_t size);

}  // namespace fx
