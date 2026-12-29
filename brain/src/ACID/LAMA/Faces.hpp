#pragma once

#include "UI/Widgets/Neon.hpp"

/// @file Faces.hpp
/// @brief The pictures of the ACID LAMA's recorded singers. Nobody's portrait: the voices' owners look like none of them.

namespace lama {
/// @brief What a picture moves by.
struct Moment {
    int who;                                     ///< Lama::Who, from soprano
    float vowel, pitch, level, open, third;      ///< as LamaPanel's
    int trick;                                   ///< Lama::Trick
    bool blink;
};
/// @brief Draw one, @p cx its middle, @p top its top, @p s the scale (1: 770 tall).
void someone(const widgets::Neon& ui, const Moment& now, float cx, float top, float s);
}  // namespace lama
