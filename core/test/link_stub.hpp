#pragma once

#include <vector>

/// @brief One note message the stub link recorded.
struct StubEvent {
    bool on;
    int voice;
    int note;
    int velocity;
};

extern std::vector<StubEvent> stubEvents;
