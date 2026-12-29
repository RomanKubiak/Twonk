#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "runtime/Limiter.hpp"

/// @file Resonator.hpp
/// @brief The T-RESONATOR insert: two ladder filters and two delay lines woven into one feedback
///        network, after the Jomox T-Resonator's manual (food/T-ResonatorE.pdf).

namespace tres {

/// @brief The values, in the cell's order. 1 is the left filter and delay, 2 the right.
enum Param : int {
    pGain, pIntensity, pLfoRate, pEnv1, pEnv2, pCutoff1, pCutoff2, pFeedback1, pFeedback2, pMix21, pMix12, pFm21, pFm12,
    pProgram, pPara1, pPara2, pDelayIn1, pDelayIn2, pDelayFb1, pDelayFb2, pOn, pComp, pLevel, pMix, paramCount
};

/// @brief The delay section's programs.
enum Program : int { chorus, flanger, waveguide1, waveguide2, delay1, delay2, reverb1, reverb2, programCount };

/// @brief The values a fresh cell has: two open low-passes, Delay II ready behind DELAY IN.
constexpr std::array<float, paramCount> defaults = {0.5f, 0.0f, 0.4f, 0.0f, 0.0f, 0.75f, 0.75f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                    0.0f, 5.0f, 0.6f, 0.5f, 0.0f, 0.0f,  0.0f,  0.0f, 1.0f, 0.3f, 0.0f, 1.0f};

float gainDb(float value);                      ///< @brief GAIN: -24 .. +24 dB.
float lfoHz(float value);                       ///< @brief LFO RATE: 0.15 .. 22 Hz.
float cutoffHz(float value);                    ///< @brief CUTOFF: 20 Hz .. 18 kHz.
enum class Unit : int { hertz, milliseconds, seconds, share };   ///< What a program's PARA is in.
/// @brief What PARA @p which (0, 1) at @p value is under @p program, and its unit.
float paraValue(int program, int which, float value, Unit& unit);

/// @brief A delay line of any length, read between its samples.
class Line {
public:
    void allocate(std::size_t samples);
    void clear();
    void write(float x) { data[at++ & mask] = x; }
    /// @brief The sample written @p ago writes ago (1: the last).
    float read(float ago) const
    {
        const std::size_t whole = static_cast<std::size_t>(ago);
        const float t = ago - static_cast<float>(whole);
        const float a = data[(at - whole) & mask], b = data[(at - whole - 1) & mask];
        return a + (b - a) * t;
    }

private:
    std::vector<float> data = std::vector<float>(2, 0.0f);
    std::size_t mask = 1, at = 0;
};

/// @brief One transistor ladder, 24 dB an octave, its four stages each saturating.
///
/// The loop is closed within the sample for the normal resonance. FEEDBACK the other way round, and
/// everything from the other filter, comes from the sample before (at four times the sample rate).
/// What goes back is taken after a coupling capacitor: so the positive feedback cannot lock up at DC
/// but swings, slowly, below the cutoff.
struct Ladder {
    std::array<float, 4> s{};   ///< the stages
    float low = 0.0f;           ///< what the capacitor holds back
    float out = 0.0f;           ///< the last sample out, behind the capacitor
    /// @brief One sample: @p x the input with all that is fed in, @p g the cutoff (the integrators'
    ///        gain), @p k the resonance (0 up), @p leak the capacitor's.
    void tick(float x, float g, float k, float leak);
};

/// @brief The whole box, stereo. No allocation after prepare.
class Resonator {
public:
    void prepare(float sampleRate);   ///< @brief Size the lines and clear everything. Allocates.
    void reset();
    /// @brief Process a stereo block in place; @p values holds @c paramCount of them.
    void process(float* left, float* right, unsigned int frames, const float* values);

    /// @brief What the block showed: for the panel.
    struct Shown {
        float up = 0.0f, down = 0.0f;   ///< the modulation's swing either way, 0..1
        float in = 0.0f;                ///< the input's peak after GAIN
        float reduction = 1.0f;         ///< the compressor's and limiter's lowest gain
    };
    const Shown& shown() const { return now; }

private:
    static constexpr int pipes = 6, tank = 8;

    struct Pipe {
        Line line;
        float damp = 0.0f, length = 0.0f;
    };
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };

    static constexpr unsigned int most = 256;   ///< the longest block done at once
    void part(float* left, float* right, unsigned int frames, const float* values);
    void setDecay(float seconds);
    void modulation(float x, float intensity, float rateHz);
    void delays(float inL, float inR, int which, float a, float b);
    float pipe(int index, float in, float length, float back);
    void reverb(float inL, float inR, float highPass, float lowPass, bool large, float& outL, float& outR);

    float rate = 48000.0f;
    int over = 4;                     ///< the filters run this many times as fast
    std::array<float, paramCount> v{};   ///< the values where the last block ended
    bool fresh = true;
    int program = 5;                  ///< running
    float programFade = 1.0f;         ///< it fades out before another comes in
    std::array<Ladder, 2> filters{};
    std::array<float, 2> lastIn{};    ///< the filters' inputs a sample ago
    std::array<Biquad, 3> decimate{}; ///< back down to the sample rate, each filter
    std::array<std::array<std::array<float, 2>, 3>, 2> decimated{};
    std::array<float, 2> back{};      ///< the filters' outputs, for DELAY FEEDBACK
    std::array<float, 2> wet{};       ///< the delay section's outputs
    std::array<Line, 2> lines;        ///< the two long delays
    std::array<float, 2> lengths{};   ///< as long as they are now, gliding
    std::array<Pipe, pipes> guides;
    std::array<Line, tank> tankLines;
    std::array<float, tank> tankLow{}, decay{};
    std::array<float, 2> tankHigh{};  ///< the reverb's high-pass
    float sweep = 0.0f;               ///< the chorus's and flanger's own LFO, 0..1
    float depth = 0.0f;               ///< their depth, gliding
    float envelope = 0.0f, slow = 0.0f;   ///< the follower, and a slower one behind it
    int hush = 0;                     ///< frames until the LFO may start again
    float phase = 0.0f;               ///< the LFO's, 0..1
    float mod = 0.0f;                 ///< the modulation now, -1..1
    std::uint32_t seed = 1;
    float level = 0.0f;               ///< the compressor's detector
    cell::Limiter limiter;
    float on = 1.0f;                  ///< the bypass, fading
    Shown now;
};

}  // namespace tres
