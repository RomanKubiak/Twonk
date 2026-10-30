#pragma once

#include <array>
#include <cstdint>
#include <string>

// One sequencer lane. Every track runs its own step position from the global tick, so tracks
// with different lengths and clock divisions drift against each other (polymeter).
class Track {
public:
    static constexpr int maxSteps = 64;

    struct Division {
        const char* label;
        int ticksPerStep;
    };
    static constexpr std::array<Division, 6> divisions{{
        {"1/32", 3}, {"1/16T", 4}, {"1/16", 6}, {"1/8T", 8}, {"1/8", 12}, {"1/4", 24},
    }};
    static constexpr int defaultDivision = 2;

    Track(std::string name, int sampleTrack, int output);

    const std::string& name() const { return trackName; }

    bool step(int index) const;
    void setStep(int index, bool on);
    void toggleStep(int index);

    int length() const { return stepCount; }
    void setLength(int length);

    int division() const { return divisionIndex; }
    void setDivision(int index);
    const char* divisionLabel() const { return divisions[divisionIndex].label; }

    bool isMuted() const { return muted; }
    void setMuted(bool mute) { muted = mute; }

    // Teensy sample slot and output (1..8) the step triggers
    int sampleTrack() const { return sample; }
    void setSampleTrack(int track);
    int output() const { return audioOutput; }
    void setOutput(int output);

    void updatePosition(int64_t tick, bool running);
    // -1 while the transport is stopped
    int position() const { return currentStep; }

private:
    std::string trackName;
    std::array<bool, maxSteps> steps{};
    int stepCount = 16;
    int divisionIndex = defaultDivision;
    bool muted = false;
    int sample = 1;
    int audioOutput = 1;
    int currentStep = -1;
};
