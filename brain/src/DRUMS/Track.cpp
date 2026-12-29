#include "Track.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

/// @file Track.cpp
/// @brief Steps, swing and the position of one track: see Track.hpp.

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

Track::Step Track::playing(int index, std::int64_t tick) const
{
    Step s = stepAt(index);
    if (!grooveSettings.on()) return s;
    const groove::Point p = groove::at(grooveSettings, index, tick, divisions[static_cast<std::size_t>(divisionIndex)].ticksPerStep);
    s.level *= p.level;
    s.decay = std::clamp(s.decay + p.decay, -1.0f, 1.0f);
    s.cutoff = std::clamp(s.cutoff + p.tone, -1.0f, 1.0f);
    s.nudge = std::clamp(s.nudge + p.time, -0.5f, 0.5f);
    return s;
}

Track::Step Track::playingNow(int index) const
{
    return playing(index, passTick + static_cast<std::int64_t>(index) * divisions[static_cast<std::size_t>(divisionIndex)].ticksPerStep);
}

float Track::grooveGain() const
{
    if (!grooveSettings.on() || grooveSettings.v[groove::makeup] < 0.5f) return 1.0f;
    float plain = 0.0f, with = 0.0f;
    for (int i = 0; i < stepCount; ++i) {
        const Step& s = steps[static_cast<std::size_t>(i)];
        if (!s.on) continue;
        const float level = s.level * groove::shaped(grooveSettings, i, divisions[static_cast<std::size_t>(divisionIndex)].ticksPerStep).level;
        plain += s.level * s.level;
        with += level * level;
    }
    return with > 0.0f ? std::clamp(std::sqrt(plain / with), 1.0f, 2.0f) : 1.0f;
}

void Track::updatePosition(int64_t tick, bool running)
{
    if (!running && tick == 0) {
        currentStep = -1;
        passTick = 0;
        return;
    }
    currentStep = static_cast<int>((tick / divisions[divisionIndex].ticksPerStep) % stepCount);
    passTick = tick - tick % (static_cast<int64_t>(divisions[divisionIndex].ticksPerStep) * stepCount);
}
