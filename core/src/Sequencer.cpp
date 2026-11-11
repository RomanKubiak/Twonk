#include "Sequencer.hpp"

#include "Clock.hpp"

#include <algorithm>
#include <initializer_list>
#include <vector>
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
    for (int i = 0; i < poolSize; ++i)
        trackList.emplace_back("Track " + std::to_string(i + 1), 1, 1);

    // demo kit on the sampler tracks (the TR-808)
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
    resetLanes();
}

bool Sequencer::isActive(int track) const
{
    const std::vector<int>& l = lane(kindOf(track));
    return std::find(l.begin(), l.end(), track) != l.end();
}

int Sequencer::addTrack(Kind kind)
{
    for (int slot = 0; slot < capacity; ++slot) {
        const int track = trackOf(kind, slot);
        if (!isActive(track)) {
            lanes[kind == Kind::sampler ? 0 : 1].push_back(track);
            ++layoutCount;
            return track;
        }
    }
    return -1;
}

void Sequencer::removeTrack(int track)
{
    if (track < 0 || track >= poolSize)
        return;
    std::vector<int>& l = lanes[kindOf(track) == Kind::sampler ? 0 : 1];
    const auto it = std::find(l.begin(), l.end(), track);
    if (it == l.end())
        return;
    l.erase(it);
    Track& t = trackList[static_cast<std::size_t>(track)];
    for (int s = 0; s < Track::maxSteps; ++s)
        t.stepAt(s) = Track::Step{};
    ++layoutCount;
}

void Sequencer::setLane(Kind kind, const std::vector<int>& tracks)
{
    std::vector<int>& l = lanes[kind == Kind::sampler ? 0 : 1];
    l.clear();
    for (int track : tracks)
        if (track >= 0 && track < poolSize && kindOf(track) == kind && std::find(l.begin(), l.end(), track) == l.end())
            l.push_back(track);
    ++layoutCount;
}

void Sequencer::resetLanes()
{
    for (Kind kind : {Kind::sampler, Kind::drumSynth}) {
        std::vector<int> tracks;
        for (int slot = 0; slot < startTracks; ++slot)
            tracks.push_back(trackOf(kind, slot));
        setLane(kind, tracks);
    }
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
