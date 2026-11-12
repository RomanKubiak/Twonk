#pragma once

#include "OdysseyLink.hpp"
#include "ParamInfo.hpp"

#include <array>
#include <cstdint>

/// @file SynthPatches.hpp
/// @brief The odyssey patches the Core holds.

/// @brief One patch per odyssey voice, plus the globals they share.
///
/// The Core is the owner of these, not the board: a board that has just been plugged in is
/// sitting on its own defaults, and a session should bring its sounds back. Values are kept
/// as they go over the wire - 0..65535 per parameter - so nothing is lost or re-rounded
/// between the editor, the file and the board.
class SynthPatches {
public:
    static constexpr int voiceCount = OdysseyLink::voiceCount;

    /// @brief Start every voice on what a freshly booted board holds.
    SynthPatches();

    /// @brief The stored wire value for @p id on @p voice (globals ignore @p voice).
    std::uint16_t raw(int voice, odyssey::Param id) const;

    /// @brief Store a wire value. Globals are stored once and shared.
    void set(int voice, odyssey::Param id, std::uint16_t value);

    /// @brief Send every voice's patch and the globals.
    void pushAll(OdysseyLink& link) const;

    /// @brief Send the patches if the board needs them. Call once per frame.
    ///
    /// A board that has just been plugged in is sitting on its own defaults, and a session
    /// load replaces every patch at once; single edits send themselves as they happen. This
    /// belongs in the frame loop rather than in the editor, because the board has to be
    /// right whether or not anyone is looking at the synth screen.
    void syncTo(OdysseyLink& link);

    /// @brief Put every parameter back to its default.
    void reset();

    /// @brief Counts bulk changes - a reset, and so a session load.
    ///
    /// Single edits send themselves as they happen, but a whole patch set arriving at once
    /// does not, so the view watches this and pushes everything when it moves.
    unsigned generation() const { return bulkGeneration; }

    /// @brief Position of @p id in @ref odyssey::paramInfoTable, or -1.
    static int indexOf(odyssey::Param id);

    /// @brief Whether @p id is a global, shared by every voice.
    static bool isGlobal(odyssey::Param id);

    /// @brief Raw access for serialisation: one voice's values, table order.
    const std::array<std::uint16_t, odyssey::paramInfoCount>& voiceValues(int voice) const;
    /// @brief Raw access for serialisation: the global values, table order.
    const std::array<std::uint16_t, odyssey::paramInfoCount>& globalValues() const;

private:
    std::array<std::array<std::uint16_t, odyssey::paramInfoCount>, voiceCount> perVoice{};
    std::array<std::uint16_t, odyssey::paramInfoCount> shared{};
    unsigned bulkGeneration = 0;
    bool sentToBoard = false;       ///< whether this connection has had the patches
    unsigned sentGeneration = 0;    ///< the generation it was sent
};
