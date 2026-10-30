#pragma once

#include "Track.hpp"

#include <cstdint>
#include <vector>

class Sequencer {
public:
    static constexpr int stepsPerBeat = 4;
    static constexpr int beatsPerBar = 4;
    static constexpr int stepsPerPage = 16;
    static constexpr int pageCount = Track::maxSteps / stepsPerPage;

    Sequencer();

    std::vector<Track>& tracks() { return trackList; }

    void update(int64_t tick, bool running);

    // Global position in 1/16 steps from the transport start, -1 while stopped
    int64_t globalStep() const { return currentGlobalStep; }
    int bar() const;
    int beat() const;
    int sixteenth() const;

    int page() const { return currentPage; }
    void setPage(int page);

private:
    std::vector<Track> trackList;
    int64_t currentGlobalStep = -1;
    int currentPage = 0;
};
