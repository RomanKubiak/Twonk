#pragma once

/// @file ChipCommon.hpp
/// @brief What the chip drivers share: resampling from a chip's own rate, note frequencies,
///        the software envelope and vibrato the simple chips are played with.

#include "Chip.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace chip {

/// @brief The frequency of MIDI note @p note (A4 = 69 = 440 Hz).
inline double noteHz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }

/// @brief A chip's own sample rate to the output's, by linear interpolation: plenty for
///        chips whose sound is mostly square edges and FM that never reached 20 kHz anyway.
struct Resampler {
    double step = 1.0;   ///< chip samples per output sample
    double phase = 1.0;  ///< where between prev and next the output is, 0..1
    /// The two chip samples the output is between.
    float prevL = 0, prevR = 0, nextL = 0, nextR = 0;
    /// @brief Both rates in Hz; it may change while playing.
    void configure(double chipRate, double outRate) { step = chipRate / outRate; }
    /// @brief Fill @p frames, calling @p pull(left, right) for each chip sample it needs.
    template <typename Pull>
    void run(float* left, float* right, unsigned int frames, Pull pull)
    {
        for (unsigned int i = 0; i < frames; ++i) {
            phase += step;
            while (phase >= 1.0) {
                phase -= 1.0;
                prevL = nextL;
                prevR = nextR;
                pull(nextL, nextR);
            }
            const float t = static_cast<float>(phase);
            left[i] = prevL + (nextL - prevL) * t;
            right[i] = prevR + (nextR - prevR) * t;
        }
    }
};

/// @brief An ADSR for chips that have only a volume register: run once per block, it gives
///        the level 0..1 the register is set to. Times are knob positions 0..31 (a curve from
///        1 ms to about 8 s), sustain 0..15.
struct SoftEnvelope {
    /// Where it is.
    enum Stage { off, attack, decay, sustain, release } stage = off;
    double level = 0.0;   ///< 0..1, after the last @ref run
    /// @brief The time knob position 0..31 stands for: 0 at once, 1 .. 31 about 1.3 ms .. 8 s.
    static double seconds(int position) { return position <= 0 ? 0.0 : 0.001 * std::pow(8000.0, position / 31.0); }
    /// @brief A key down starts the attack from the level it is at; up, the release.
    void gate(bool on) { stage = on ? attack : (stage == off ? off : release); }
    /// @brief Move on by @p dt seconds; @return the level.
    double run(double dt, int a, int d, int s, int r)
    {
        const double target = s / 15.0;
        switch (stage) {
        case off: level = 0.0; break;
        case attack: {
            const double t = seconds(a);
            level = t <= 0.0 ? 1.0 : level + dt / t;
            if (level >= 1.0) { level = 1.0; stage = decay; }
            break;
        }
        case decay: {
            const double t = seconds(d);
            level = t <= 0.0 ? target : level - dt / t * (1.0 - target + 1e-3);
            if (level <= target) { level = target; stage = sustain; }
            break;
        }
        case sustain: level = target; break;
        case release: {
            const double t = seconds(r);
            level = t <= 0.0 ? 0.0 : level - dt / t;
            if (level <= 0.0) { level = 0.0; stage = off; }
            break;
        }
        }
        return level;
    }
};

/// @brief A sine vibrato in semitones: rate 0..15 (0.5 .. 12 Hz), depth 0..15 (up to a semitone).
struct Vibrato {
    double phase = 0.0;   ///< 0..1, where in its cycle
    /// @brief Move on by @p dt seconds; @return the semitones to add.
    double run(double dt, int rate, int depth)
    {
        if (depth <= 0) return 0.0;
        phase += dt * (0.5 + rate * 0.77);
        phase -= std::floor(phase);
        return std::sin(phase * 6.283185307179586) * depth / 15.0;
    }
};

/// @brief Velocity as an attenuation in steps of a chip's total level (0.75 dB for most FM):
///        full velocity none, the softest about 24 dB.
inline int velocityAttenuation(int velocity, int maxSteps = 32)
{
    return (127 - std::clamp(velocity, 1, 127)) * maxSteps / 126;
}

/// @brief Which of the four operators are carriers in Yamaha's 8 algorithms (OPM / OPN / OPZ order).
inline bool isCarrier4(int algorithm, int op)
{
    static constexpr std::uint8_t masks[8] = {0x8, 0x8, 0x8, 0x8, 0xA, 0xE, 0xE, 0xF};
    return (masks[algorithm & 7] >> op) & 1;
}

/// @name The drivers, one maker per family, and each family's knobs and presets
/// Chip.cpp picks among them by @ref Type; a maker gets only types of its family.
/// @{
std::unique_ptr<Chip> makeYamaha(Type type);
std::unique_ptr<Chip> makeSid(Type type);
std::unique_ptr<Chip> makePsg(Type type);
std::unique_ptr<Chip> makeCasio(Type type);
std::unique_ptr<Chip> makeEsq1();
std::unique_ptr<Chip> makeSpeech(Type type);
const std::vector<ParamSpec>& speechParams(Type type);
const std::vector<Preset>& speechPresets(Type type);
const std::vector<ParamSpec>& esq1Params();
const std::vector<Preset>& esq1Presets();
const std::vector<ParamSpec>& casioParams(Type type);
const std::vector<Preset>& casioPresets(Type type);
const std::vector<ParamSpec>& yamahaParams(Type type);
const std::vector<ParamSpec>& sidParams();
const std::vector<ParamSpec>& psgParams(Type type);
const std::vector<Preset>& yamahaPresets(Type type);
const std::vector<Preset>& sidPresets();
const std::vector<Preset>& psgPresets(Type type);
/// @}

/// @brief The defaults of @p specs, as values.
inline std::vector<int> defaults(const std::vector<ParamSpec>& specs)
{
    std::vector<int> v;
    for (const ParamSpec& s : specs) v.push_back(s.def);
    return v;
}

}  // namespace chip
