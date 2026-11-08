#pragma once

#include "Track.hpp"

#include <cstdint>
#include <vector>

/// @brief The set of tracks and the global song position.
///
/// Advances every @ref Track from the transport tick and exposes the paged position for the UI.
class Sequencer {
public:
    static constexpr int stepsPerBeat = 4;                        ///< 1/16 steps per beat.
    static constexpr int beatsPerBar = 4;                         ///< Beats per bar (4/4).
    static constexpr int stepsPerPage = 16;                       ///< Steps shown on one page.
    static constexpr int pageCount = Track::maxSteps / stepsPerPage;  ///< Pages to cover a track.
    static constexpr int samplerTracks = 8;                       ///< The first tracks play samples.
    static constexpr int drumSynthTracks = 8;                     ///< The tracks after them play the drum synth.

    Sequencer();

    /// @brief The mutable list of tracks.
    std::vector<Track>& tracks() { return trackList; }
    /// @brief The tracks, read-only.
    const std::vector<Track>& tracks() const { return trackList; }

    /// @brief Advance all tracks and the global position.
    /// @param tick    Current transport tick (24 PPQN).
    /// @param running Whether the transport is playing.
    void update(int64_t tick, bool running);

    /// @brief Global position in 1/16 steps from the transport start; -1 while stopped.
    int64_t globalStep() const { return currentGlobalStep; }

    int bar() const;        ///< @brief Current bar (0-based), derived from @ref globalStep().
    int beat() const;       ///< @brief Current beat within the bar (0-based).
    int sixteenth() const;  ///< @brief Current 1/16 within the beat (0-based).

    int page() const { return currentPage; }  ///< @brief The page currently shown.

    /// @brief Set the visible page, clamped to [0, @ref pageCount).
    void setPage(int page);

private:
    std::vector<Track> trackList;        ///< Owned tracks.
    int64_t currentGlobalStep = -1;      ///< Global 1/16 position; -1 while stopped.
    int currentPage = 0;                 ///< Page shown in the UI.
};
