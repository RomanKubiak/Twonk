#include "Track.hpp"

#include <algorithm>
#include <utility>

Track::Track(std::string name, int sampleTrack, int output)
    : trackName(std::move(name))
{
    setSampleTrack(sampleTrack);
    setOutput(output);
}

bool Track::step(int index) const
{
    return index >= 0 && index < maxSteps && steps[index];
}

void Track::setStep(int index, bool on)
{
    if (index >= 0 && index < maxSteps)
        steps[index] = on;
}

void Track::toggleStep(int index)
{
    setStep(index, !step(index));
}

void Track::setLength(int length)
{
    stepCount = std::clamp(length, 1, maxSteps);
}

void Track::setDivision(int index)
{
    divisionIndex = std::clamp(index, 0, static_cast<int>(divisions.size()) - 1);
}

void Track::setSampleTrack(int track)
{
    sample = std::clamp(track, 1, 4096);
}

void Track::setOutput(int output)
{
    audioOutput = std::clamp(output, 1, 8);
}

void Track::updatePosition(int64_t tick, bool running)
{
    if (!running && tick == 0) {
        currentStep = -1;
        return;
    }
    currentStep = static_cast<int>((tick / divisions[divisionIndex].ticksPerStep) % stepCount);
}
