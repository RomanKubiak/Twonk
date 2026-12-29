#pragma once

#include <algorithm>
#include <cmath>

/// @brief The controllers of a sampler track's values in its SFZ (App::writeTrackSfz).
namespace samplecc {
constexpr int reso = 71, release = 72, attack = 73, cutoff = 74, decay = 75, level = 76, sustain = 79;
inline int from(float normalized) { return std::clamp(static_cast<int>(std::lround(normalized * 127.0f)), 0, 127); }
}
