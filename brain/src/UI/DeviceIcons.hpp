#pragma once

#include "imgui.h"

/// @file DeviceIcons.hpp
/// @brief Small flat pictures of the machines the transport bar reports on, drawn as shapes (no
///        image files): the look of a flat icon set - rounded solid shapes in a few plain colours,
///        no outlines - after photos of the real things.

namespace icons {

/// @brief What to draw.
enum class Device {
    pi,        ///< this machine: the Raspberry Pi's board
    chip,      ///< the CPU: a chip and its pins
    ram,       ///< memory: a module, its chips and contacts
    odyssey,   ///< the ARP Odyssey: black, orange panel, keys
    evolver,   ///< the desktop Evolver: blue, its knobs, the red display
    prophet,   ///< the Prophet VS: long and black, its blue line, keys
    xiao,      ///< the XIAO synth: a white card, its four coloured keys
    network,   ///< the loop server: a globe and the players around it
    live,      ///< the stream: on air
    throttle,  ///< the Pi held back: a bolt
};

/// @brief The picture's width over its height.
float aspect(Device d);

/// @brief Draw @p d centred in the box @p min - @p max, as large as fits at its aspect.
/// @param dl where it is drawn.
/// @param d which device.
/// @param min the box's top left corner, pixels.
/// @param max its bottom right one.
/// @param alpha its opacity (faded under text over it).
void draw(ImDrawList* dl, Device d, ImVec2 min, ImVec2 max, float alpha = 1.0f);

/// @brief A bolt in @p colour, for the throttle mark (its colour says what holds).
void bolt(ImDrawList* dl, ImVec2 min, ImVec2 max, ImU32 colour);

}  // namespace icons
