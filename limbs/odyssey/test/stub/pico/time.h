/// @file
/// @brief Host stub for the SDK's timer: the test drives the clock itself.
#pragma once
#include <cstdint>
extern std::uint32_t fakeUs;
inline std::uint32_t time_us_32() { return fakeUs; }
