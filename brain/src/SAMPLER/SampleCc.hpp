#pragma once

#include <algorithm>
#include <cmath>

/// @file SampleCc.hpp
/// @brief The controllers a sampler track's SFZ listens to.

/// @brief The controllers of a sampler track's values in its SFZ (App::writeTrackSfz).
namespace samplecc {
/// RESO's controller; the others are those of the values they are named after.
constexpr int reso = 71, release = 72, attack = 73, cutoff = 74, decay = 75, level = 76, sustain = 79;   ///< SUSTAIN's.
/// @brief A value of 0 to 1 as a controller's 0 to 127.
inline int from(float normalized) { return std::clamp(static_cast<int>(std::lround(normalized * 127.0f)), 0, 127); }
}
