#pragma once

#include <array>

/// @file LadderFilter.hpp
/// @brief The LADDER cell's filter (main.cpp runs it): JUCE 8's ladder, ported without the framework.

namespace ladder {

/// @brief The ladder filter of JUCE 8 (juce::dsp::LadderFilter), ported without the framework.
///
/// Same structure and constants as the original: four one-pole stages with a zero, tanh
/// saturation (a 128-point table) on the input and the resonance path, and 50 ms linear
/// smoothing of cutoff and resonance. Two channels.
class LadderFilter {
public:
    enum Mode { lp12, lp24, hp12, hp24, bp12, bp24, modeCount };

    void setSampleRate(float rate);
    void setMode(int mode);            ///< @brief Change the response; resets the state, as JUCE does.
    void setCutoff(float hz);          ///< @brief Cutoff in Hz.
    void setResonance(float amount);   ///< @brief Resonance in [0, 1].
    void setDrive(float drive);        ///< @brief Drive, >= 1.
    void reset();                      ///< @brief Clear the state; the smoothers jump to their targets.
    /// @brief A stereo block with the feedback loop and dry/wet mix, all state held in registers.
    ///        @p mono: the channels are identical, so the filter runs once. @p last and @p dc: the
    ///        loop's previous output and the DC taken out of it, per channel.
    void processBlock(float* left, float* right, unsigned int frames, bool mono, float feedback, float wet, float dcCoef,
                      std::array<float, 2>& last, std::array<float, 2>& dc);

private:
    /// @brief JUCE's SmoothedValue with linear steps.
    struct Smoothed {
        float current = 0.0f, target = 0.0f, step = 0.0f;
        int countdown = 0, steps = 0;
        void reset(float rate, float seconds);
        void setTarget(float value);
        void jump() { current = target; countdown = 0; }
        float next();
    };

    static float saturate(float x);  ///< @brief tanh from JUCE's 128-point table over [-5, 5].

    std::array<std::array<float, 5>, 2> state{};
    std::array<float, 5> mix{};   ///< Output weights of the input and the four stages (A in JUCE).
    float comp = 0.5f;            ///< Passband compensation of the resonance.
    int mode = -1;
    float cutoffScaler = 0.0f, cutoffHz = 200.0f, resonance = 0.0f;  // JUCE's defaults
    float drive = 1.2f, gain = 1.0f, drive2 = 1.0f, gain2 = 1.0f;
    float cutoffTransform = 0.0f, scaledResonance = 0.0f;
    Smoothed cutoffSmoother, resonanceSmoother;
};

}  // namespace ladder
