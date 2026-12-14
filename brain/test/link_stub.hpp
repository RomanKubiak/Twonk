#pragma once

#include "Proto.hpp"

#include <cstdint>
#include <vector>

/// @brief One note message the stub link recorded.
struct StubEvent {
    bool on;
    int voice;
    int note;
    int velocity;
};

extern std::vector<StubEvent> stubEvents;

/// @brief One parameter message the stub link recorded.
struct StubParam {
    int voice;
    odyssey::Param param;
    std::uint16_t raw;
};

extern std::vector<StubParam> stubParams;
