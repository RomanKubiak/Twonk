#pragma once

#include <array>
#include <cstddef>
#include <vector>

/// @file DropShifter.hpp
/// @brief The DROP insert's pitch shifter: a delay line read at another speed, spliced as it runs.

/// @brief A drop-tune pedal's pitch shifter, lo-fi on purpose.
namespace drop {

/// @brief The values, in the cell's order.
enum Param : int { pShift, pFine, pStep, pOn, pGlide, pWindow, pSplice, pRate, pBits, pTone, pMix, paramCount };

constexpr float minShift = -24.0f, maxShift = 12.0f;   ///< SHIFT's range, semitones.
constexpr float maxGlide = 2.0f;                        ///< GLIDE's longest, seconds for the whole way.
constexpr float minWindow = 10.0f, maxWindow = 100.0f;  ///< WINDOW's range, ms.
constexpr float minRate = 2.0f, maxRate = 48.0f;        ///< RATE's range, kHz (the top: no crush).
constexpr float minBits = 4.0f, maxBits = 16.0f;        ///< BITS' range (the top: no crush).

/// @brief The values a fresh cell has: an octave down, on, through a 24 kHz 12-bit converter.
constexpr std::array<float, paramCount> defaults = {-12.0f, 0.0f, 0.0f, 1.0f, 0.0f, 40.0f, 0.0f, 24.0f, 12.0f, 0.7f, 1.0f};

/// @brief TONE's corner in Hz: 400 Hz to 16 kHz.
float toneHz(float tone);

/// @brief The shifter, stereo: both channels read and spliced alike, so the image holds.
///
/// The input goes through a crude converter (RATE, BITS) into a delay line. A read head goes
/// through it at the pitch's speed; slower than the writing, it falls behind, and once it is a
/// WINDOW late it jumps ahead with a short crossfade (the other way for a shift up). SMART looks for
/// the jump after which the wave goes on as it was (the best correlation), RAW jumps a whole window
/// each time, whatever is there, and warbles as the first harmonizers did.
///
/// No allocation after prepare.
class Shifter {
public:
    void prepare(float sampleRate);   ///< @brief Size the line and clear it. Allocates.
    void reset();                     ///< @brief Clear the line; the pitch starts where it is set.
    /// @brief Process a stereo block in place; @p v holds @ref paramCount values.
    void process(float* left, float* right, unsigned int frames, const float* v);
    float semitones() const { return at; }   ///< @brief The pitch now, as GLIDE moves it.
    unsigned int splices() const { return spliceCount; }   ///< @brief Jumps since prepare, for the tests.

private:
    float read(const std::vector<float>& line, float delay) const;
    float match(float from, float to, int length) const;
    float findJump(float least, float most, bool ahead) const;
    void splice(float jump, int fadeFrames);

    std::array<std::vector<float>, 2> lines;
    std::vector<float> coarse;        ///< both channels, summed over four frames: the search's first look
    std::size_t mask = 0, coarseMask = 0;
    std::size_t write = 0;            ///< frames written (the newest is write - 1)
    float coarseSum = 0.0f;
    float rate = 48000.0f;
    float head = 0.0f;                ///< the read head, frames behind the newest
    float oldHead = 0.0f;             ///< the head being left, while a splice fades
    int fade = 0, fadeLength = 1;     ///< frames of the fade left, and its length
    float at = 0.0f;                  ///< the pitch now, semitones
    bool started = false;
    float through = 1.0f;             ///< how much of the input passes by untouched (1: no shift at all)
    int still = 0;                    ///< frames with no shift
    float clock = 1.0f;               ///< the converter's: a new sample at 1
    std::array<float, 2> held{};
    std::array<std::array<float, 2>, 2> low{};   ///< TONE's two poles, per channel
    unsigned int spliceCount = 0;
};

}  // namespace drop
