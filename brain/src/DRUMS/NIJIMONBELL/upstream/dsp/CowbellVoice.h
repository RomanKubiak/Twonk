#pragma once

#include "State.h"

namespace nb
{
struct CowbellFrequencyPair
{
    float lowerHz = 0.0f;
    float upperHz = 0.0f;
};

class CowbellVoice
{
public:
    void prepare(double newSampleRate);
    void trigger(int midiNote, float velocity, ParameterValues values);
    float renderSample();
    bool isActive() const { return active; }
    float currentLevel() const { return level; }

    static CowbellFrequencyPair frequenciesForMidiNote(int midiNote);

private:
    double sampleRate = 48000.0;
    float incA = 0.0f;
    float incB = 0.0f;
    float widthA = 0.0f;
    float widthB = 0.0f;
    float bodyDecay = 0.0f;
    float transientDecay = 0.0f;
    float lowerMix = 0.0f;
    float upperMix = 0.0f;
    float interactionGain = 0.0f;
    float transientPairGain = 0.0f;
    float focusMix = 0.0f;
    float driveGain = 0.0f;
    float driveLevelComp = 0.0f;
    float driveBias = 0.0f;
    float driveTrim = 0.0f;
    float gritMix = 0.0f;
    float gritLevels = 0.0f;
    float dampCoeff = 0.0f;
    float outGain = 0.0f;
    float phaseA = 0.0f;
    float phaseB = 0.0f;
    float env = 0.0f;
    float bodyEnv = 0.0f;
    float ageSeconds = 0.0f;
    float velocityAmount = 0.0f;
    float filterZ1 = 0.0f;
    float filterZ2 = 0.0f;
    float filterB0 = 0.0f;
    // b1 is 0. not stored, not missed.
    float filterB2 = 0.0f;
    float filterA1 = 0.0f;
    float filterA2 = 0.0f;
    float postDamp = 0.0f;
    float level = 0.0f;
    bool active = false;
};
}
