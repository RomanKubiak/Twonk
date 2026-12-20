#pragma once

#include "CowbellVoice.h"
#include <array>
#include <atomic>

namespace nb
{
class CowbellEngine
{
public:
    void prepare(double sampleRate);
    void setParameters(ParameterValues values);
    void noteOn(int midiNote, float velocity);
    void render(float* left, float* right, int numSamples);

    float leftMeter() const { return meterL.load(std::memory_order_relaxed); }
    float rightMeter() const { return meterR.load(std::memory_order_relaxed); }
    bool clipped() const { return clipFlag.load(std::memory_order_relaxed); }
    void clearClip() { clipFlag.store(false, std::memory_order_relaxed); }

private:
    // mono-ish. 4 slots "just in case".
    static constexpr int maxVoices = 4;
    std::array<CowbellVoice, maxVoices> voices {};
    ParameterValues params {};
    double currentSampleRate = 48000.0;
    std::atomic<float> meterL { 0.0f };
    std::atomic<float> meterR { 0.0f };
    std::atomic<bool> clipFlag { false };
    float peakHold = 0.0f;
    float holdTime = 0.0f;
};
}
