#include "Sequencer.hpp"

#include "TRANSPORT/Clock.hpp"

#include <algorithm>
#include <initializer_list>
#include <vector>
#include <string>

/// @file Sequencer.cpp
/// @brief The lanes, and the position in them: see Sequencer.hpp.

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
    for (int i = 0; i < trackTotal; ++i)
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
    for (int slot = 0; slot < capacityOf(kind); ++slot) {
        const int track = trackOf(kind, slot);
        if (useTrack(track))
            return track;
    }
    return -1;
}

bool Sequencer::useTrack(int track)
{
    if (track < 0 || track >= trackTotal || isActive(track))
        return false;
    lanes[laneOf(kindOf(track))].push_back(track);
    displayOrder.push_back(track);
    ++layoutCount;
    return true;
}

void Sequencer::removeTrack(int track)
{
    if (track < 0 || track >= trackTotal)
        return;
    std::vector<int>& l = lanes[laneOf(kindOf(track))];
    const auto it = std::find(l.begin(), l.end(), track);
    if (it == l.end())
        return;
    l.erase(it);
    displayOrder.erase(std::remove(displayOrder.begin(), displayOrder.end(), track), displayOrder.end());
    Track& t = trackList[static_cast<std::size_t>(track)];
    for (int s = 0; s < Track::maxSteps; ++s)
        t.stepAt(s) = Track::Step{};
    t.locks().clear();
    ++layoutCount;
}

void Sequencer::setLane(Kind kind, const std::vector<int>& tracks)
{
    std::vector<int>& l = lanes[laneOf(kind)];
    l.clear();
    for (int track : tracks)
        if (track >= 0 && track < trackTotal && kindOf(track) == kind && std::find(l.begin(), l.end(), track) == l.end())
            l.push_back(track);
    syncOrder();
    ++layoutCount;
}

void Sequencer::setOrder(const std::vector<int>& tracks)
{
    displayOrder.clear();
    for (int track : tracks)
        if (track >= 0 && track < trackTotal && isActive(track) &&
            std::find(displayOrder.begin(), displayOrder.end(), track) == displayOrder.end())
            displayOrder.push_back(track);
    syncOrder();
    ++layoutCount;
}

void Sequencer::syncOrder()
{
    // out with what left its lane, then in with what joined one, kind by kind
    displayOrder.erase(std::remove_if(displayOrder.begin(), displayOrder.end(), [this](int t) { return !isActive(t); }),
                       displayOrder.end());
    for (const std::vector<int>& l : lanes)
        for (int track : l)
            if (std::find(displayOrder.begin(), displayOrder.end(), track) == displayOrder.end())
                displayOrder.push_back(track);
}

void Sequencer::resetLanes()
{
    for (Kind kind : {Kind::sampler, Kind::drumSynth}) {
        std::vector<int> tracks;
        for (int slot = 0; slot < startTracks; ++slot)
            tracks.push_back(trackOf(kind, slot));
        setLane(kind, tracks);
    }
    setLane(Kind::midi, {});   // a new set has no MIDI tracks: they are added as needed
    setLane(Kind::machine, {});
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
