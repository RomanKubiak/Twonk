#pragma once

#include <array>
#include <string>

/// @file FxLines.hpp
/// @brief The MIDI lines to the insert effects: FX 1, FX 2...
///
/// An insert cell that takes MIDI is on a line of its own ("<slot>.<key>.midi.line", given by
/// CellRack and kept by the session). The line is a MIDI destination (MidiHub::fxOut) and a target of
/// the sequencers (Seq1601::fx1), so notes go to that one effect, on any channel.
namespace fxlines {
constexpr int count = 16;   ///< How many lines there are.

/// @brief What is on each line now ("RESONATOR"), "" for nothing. The control thread, only.
inline std::array<std::string, count>& effects()
{
    static std::array<std::string, count> names;
    return names;
}
/// @brief "FX 3", or with what is on it "FX 3 RESONATOR".
inline const char* name(int line)
{
    static std::array<std::string, count> shown;
    const std::size_t i = static_cast<std::size_t>(line < 0 ? 0 : line >= count ? count - 1 : line);
    shown[i] = "FX " + std::to_string(i + 1) + (effects()[i].empty() ? "" : " " + effects()[i]);
    return shown[i].c_str();
}
/// @brief Whether an effect is on @p line; false for a line there is not. The control thread, only.
inline bool used(int line) { return line >= 0 && line < count && !effects()[static_cast<std::size_t>(line)].empty(); }
}  // namespace fxlines
