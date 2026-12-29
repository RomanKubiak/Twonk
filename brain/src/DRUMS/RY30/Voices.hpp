#pragma once

/// @file Voices.hpp
/// @brief What the RY30's firmware tells its tone generator for each of the 96 preset voices, as the build
///        writes it down (capture/capture.cpp) and the cell plays it: a table made from the unit's own program
///        ROM, so no more in the repository than that is.
#include <cstdint>

namespace ry {

constexpr int voices = 96, velocities = 127, banks = 12, bankPads = 12;

/// @brief The registers of one channel (upstream tg.h), as they stand at its key-on.
struct Wave {
    std::uint8_t used;
    std::uint8_t pitch[2];       ///< D0, D1
    std::uint8_t wave[12];       ///< D2 to DD
    std::uint8_t page, mode[4], control[4];   ///< E0; E2 and E3 at each stage of E1
    std::uint8_t cutoff[2], target[2], rate;  ///< EA to ED, EF
    std::uint8_t eg[8];          ///< F0 to F7
    std::uint8_t level[4];       ///< F8 (individual), F9, FA (left), FB (right)
};
struct Voice {
    char name[8];                ///< Filled up with spaces.
    std::uint8_t poly, group;    ///< Its hits ring on together; the group (1 to 7) whose voices cut each other.
    std::uint16_t bends;         ///< How many steps its pitch envelope takes,
    std::uint32_t firstBend;     ///< ... from which.
    Wave hits[velocities][2];    ///< By velocity, from 1.
};
/// @brief A step of a pitch envelope: at @p frame after the key-on this is the pitch register at velocity 100.
struct Bend {
    std::uint32_t frame;
    std::uint16_t pitch[2];
};
struct Table {
    char magic[8];               ///< "RY30 1"
    std::uint32_t bends;         ///< How many Bends come after the table.
    std::uint8_t bank[banks][bankPads];   ///< The factory's pad banks: a voice for each pad, A to L.
    char bankName[banks][10];
    Voice voice[voices];
};

}  // namespace ry
