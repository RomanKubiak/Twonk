#pragma once

#include <cstdint>
#include <string>
#include <vector>

/// @file Png.hpp
/// @brief Small PNG pictures for the panels of cells (draw.image): 8 bits or fewer a channel, not interlaced.

/// @brief A picture unpacked, for draw.image.
struct Picture {
    int w = 0, h = 0;   ///< dots across and down
    std::vector<std::uint32_t> dots;   ///< 0xRRGGBBAA, row by row.
    static constexpr int most = 512;   ///< The longest side taken: each run of dots of one colour is drawn as a rectangle.
};

/// @brief The picture in @p bytes; one of no size, with @p why, if it cannot be read.
Picture readPng(const std::string& bytes, std::string& why);
