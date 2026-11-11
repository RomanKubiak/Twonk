#pragma once

#include "Track.hpp"

#include <cstdint>
#include <vector>

/// @brief The set of tracks and the global song position.
///
/// Advances every @ref Track from the transport tick and exposes the paged position for the UI.
///
/// The tracks are a fixed pool, so nothing on the audio side ever has to grow: blocks of
/// @ref groupSize alternate between sampler and drum synth tracks (0-7 sampler, 8-15 drum synth,
/// 16-23 sampler, ...), which keeps the numbers of sessions saved before tracks could be added.
/// Each kind has a lane: the tracks of that kind in use, in the order they are shown.
class Sequencer {
public:
    static constexpr int stepsPerBeat = 4;                        ///< 1/16 steps per beat.
    static constexpr int beatsPerBar = 4;                         ///< Beats per bar (4/4).
    static constexpr int stepsPerPage = 16;                       ///< Steps shown on one page.
    static constexpr int pageCount = Track::maxSteps / stepsPerPage;  ///< Pages to cover a track.
    /// @brief What a track plays.
    enum class Kind { sampler, drumSynth };
    static constexpr int groupSize = 8;                            ///< Tracks of one kind in a block.
    static constexpr int capacity = 16;                            ///< Most tracks of one kind.
    static constexpr int poolSize = 2 * capacity;                  ///< Tracks in the pool.
    static constexpr int startTracks = 8;                          ///< Tracks of each kind a new set starts with.

    /// @brief The kind of track @p track.
    static constexpr Kind kindOf(int track) { return (track / groupSize) % 2 == 0 ? Kind::sampler : Kind::drumSynth; }
    /// @brief Track @p track's number among its kind: its SFZ slot or drum synth voice.
    static constexpr int slotOf(int track) { return (track / (2 * groupSize)) * groupSize + track % groupSize; }
    /// @brief The track that is number @p slot of kind @p kind.
    static constexpr int trackOf(Kind kind, int slot)
    {
        return (slot / groupSize) * 2 * groupSize + (kind == Kind::drumSynth ? groupSize : 0) + slot % groupSize;
    }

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

    /// @brief The tracks of @p kind in use, in the order they are shown.
    const std::vector<int>& lane(Kind kind) const { return lanes[kind == Kind::sampler ? 0 : 1]; }
    /// @brief Whether track @p track is in use.
    bool isActive(int track) const;
    /// @brief Put a free track of @p kind at the end of its lane. @return it, or -1 when all are in use.
    int addTrack(Kind kind);
    /// @brief Take a track out of use; its steps are cleared.
    void removeTrack(int track);
    /// @brief Set a lane (from a session); tracks of the wrong kind or repeated are left out.
    void setLane(Kind kind, const std::vector<int>& tracks);
    /// @brief The lanes a new set starts with: @ref startTracks of each kind.
    void resetLanes();
    /// @brief Bumped whenever a lane changes, so others can follow.
    std::uint64_t layoutVersion() const { return layoutCount; }

    int page() const { return currentPage; }  ///< @brief The page currently shown.

    /// @brief Set the visible page, clamped to [0, @ref pageCount).
    void setPage(int page);

private:
    std::vector<Track> trackList;        ///< Owned tracks.
    int64_t currentGlobalStep = -1;      ///< Global 1/16 position; -1 while stopped.
    int currentPage = 0;                 ///< Page shown in the UI.
    std::vector<int> lanes[2];           ///< Tracks in use: sampler, drum synth.
    std::uint64_t layoutCount = 0;       ///< See @ref layoutVersion.
};
