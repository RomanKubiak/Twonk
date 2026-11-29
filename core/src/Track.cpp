#include "Track.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

Track::Track(std::string name, int sampleTrack, int output)
    : trackName(std::move(name))
{
    setSampleTrack(sampleTrack);
    setOutput(output);
}

namespace {
int clampIndex(int index) { return std::clamp(index, 0, Track::maxSteps - 1); }
}

bool Track::Step::tweaked() const
{
    return level != 1.0f || pitch != 0 || cutoff != 0.0f || reso != 0.0f || decay != 0.0f || ratchet != 1 ||
           inputMod != 0 || inputModDepth != 1.0f || nudge != 0.0f;
}

void Track::Step::resetSettings()
{
    const bool wasOn = on;
    *this = Step{};
    on = wasOn;
}

bool Track::step(int index) const
{
    return index >= 0 && index < maxSteps && steps[static_cast<std::size_t>(index)].on;
}

void Track::setStep(int index, bool on)
{
    if (index >= 0 && index < maxSteps)
        steps[static_cast<std::size_t>(index)].on = on;
}

const Track::Step& Track::stepAt(int index) const
{
    return steps[static_cast<std::size_t>(clampIndex(index))];
}

Track::Step& Track::stepAt(int index)
{
    return steps[static_cast<std::size_t>(clampIndex(index))];
}

void Track::clampStep(int index)
{
    Step& s = stepAt(index);
    s.level = std::clamp(s.level, 0.0f, 1.0f);
    s.pitch = std::clamp(s.pitch, -12, 12);
    s.cutoff = std::clamp(s.cutoff, -1.0f, 1.0f);
    s.reso = std::clamp(s.reso, -1.0f, 1.0f);
    s.decay = std::clamp(s.decay, -1.0f, 1.0f);
    s.ratchet = std::clamp(s.ratchet, 1, maxRatchet);
    s.inputMod = std::clamp(s.inputMod, 0, inputModCount - 1);
    s.inputModDepth = std::clamp(s.inputModDepth, 0.0f, 1.0f);
    s.nudge = std::clamp(s.nudge, -0.5f, 0.5f);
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
