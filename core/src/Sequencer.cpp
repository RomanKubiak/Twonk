#include "Sequencer.hpp"

#include "Clock.hpp"

#include <algorithm>
#include <initializer_list>
#include <string>

namespace {

// 1/16 steps at 24 PPQN
constexpr int ticksPerGlobalStep = Clock::ppqn / Sequencer::stepsPerBeat;

void setSteps(Track& track, std::initializer_list<int> indices)
{
    for (int index : indices)
        track.setStep(index, true);
}

}

Sequencer::Sequencer()
{
    // Demo kit on the TR-808 block of the Teensy sample set (slots 1..116)
    trackList.emplace_back("Kick", 1, 1);
    trackList.emplace_back("Snare", 26, 2);
    trackList.emplace_back("Clap", 52, 3);
    trackList.emplace_back("Closed HH", 69, 5);
    trackList.emplace_back("Open HH", 72, 5);
    trackList.emplace_back("Low Tom", 59, 4);
    trackList.emplace_back("Hi Tom", 54, 4);
    trackList.emplace_back("Cowbell", 100, 7);

    setSteps(trackList[0], {0, 4, 8, 12});
    setSteps(trackList[1], {4, 12});
    setSteps(trackList[2], {12, 15});
    setSteps(trackList[3], {0, 2, 4, 6, 8, 10, 12, 14});
    setSteps(trackList[4], {6, 14});
    setSteps(trackList[5], {10, 11});
    setSteps(trackList[6], {13});
    // cowbell: 12 steps of 1/8 triplets, drifts against the 16-step lanes
    trackList[7].setLength(12);
    trackList[7].setDivision(3);
    setSteps(trackList[7], {0, 3, 5, 8});

    // the drum synth tracks start out empty, so the sampler's demo pattern is not doubled
    for (int i = 1; i <= drumSynthTracks; ++i)
        trackList.emplace_back("Drum " + std::to_string(i), 1, 1);
}

void Sequencer::update(int64_t tick, bool running)
{
    currentGlobalStep = (running || tick > 0) ? tick / ticksPerGlobalStep : -1;
    for (Track& track : trackList)
        track.updatePosition(tick, running);
}

int Sequencer::bar() const
{
    return currentGlobalStep < 0 ? 1 : static_cast<int>(currentGlobalStep / (stepsPerBeat * beatsPerBar)) + 1;
}

int Sequencer::beat() const
{
    return currentGlobalStep < 0 ? 1 : static_cast<int>(currentGlobalStep / stepsPerBeat % beatsPerBar) + 1;
}

int Sequencer::sixteenth() const
{
    return currentGlobalStep < 0 ? 1 : static_cast<int>(currentGlobalStep % stepsPerBeat) + 1;
}

void Sequencer::setPage(int page)
{
    currentPage = std::clamp(page, 0, pageCount - 1);
}
