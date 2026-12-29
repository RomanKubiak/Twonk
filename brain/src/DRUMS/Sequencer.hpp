#pragma once

#include "DrumMachines.hpp"
#include "Track.hpp"

#include <cstdint>
#include <vector>

/// @file DRUMS/Sequencer.hpp
/// @brief The DRUMS sequencer: every track there can be, and which are in use.

/// @brief The set of tracks and the global song position.
///
/// Advances every @ref Track from the transport tick and exposes the paged position for the UI.
///
/// The tracks are a fixed pool, so nothing on the audio side ever has to grow: blocks of
/// @ref groupSize alternate between sampler and drum synth tracks (0-7 sampler, 8-15 drum synth,
/// 16-23 sampler, ...), which keeps the numbers of sessions saved before tracks could be added.
/// The MIDI tracks, which play no audio of their own, follow the audio pool (32-47), so adding
/// them renumbered nothing. More sampler tracks follow them (48-95), for the DRUMS screen's kit
/// tabs, which put a whole drum kit on tracks of its own. Last are the drum machines'
/// (DrumMachines.hpp): each a sound of a machine that is one cell, so they have no mixer track of
/// their own, and the pool the mixer counts, @ref poolSize, ends before them. Each kind has a lane: the tracks of
/// that kind in use; @ref order is all of them in the order the x0x screen shows them.
class Sequencer {
public:
    static constexpr int stepsPerBeat = 4;                        ///< 1/16 steps per beat.
    static constexpr int beatsPerBar = 4;                         ///< Beats per bar (4/4).
    static constexpr int stepsPerPage = 16;                       ///< Steps shown on one page.
    static constexpr int pageCount = Track::maxSteps / stepsPerPage;  ///< Pages to cover a track.
    /// @brief What a track plays.
    enum class Kind { sampler, drumSynth, midi, machine };
    static constexpr int kindCount = 4;   ///< How many of @ref Kind there are.
    static constexpr int groupSize = 8;                            ///< Tracks of one kind in a block.
    static constexpr int capacity = 16;                            ///< Tracks of each kind in the first blocks; most drum synth and MIDI tracks.
    static constexpr int audioPoolSize = 2 * capacity;             ///< The alternating sampler and drum synth blocks.
    static constexpr int midiBase = audioPoolSize;                 ///< First MIDI track.
    static constexpr int extraSamplerBase = midiBase + capacity;   ///< First of the sampler tracks after the MIDI ones.
    static constexpr int extraSamplers = 48;                       ///< Sampler tracks there.
    static constexpr int samplerCapacity = capacity + extraSamplers;   ///< Most sampler tracks (each its own SFZ slot).
    static constexpr int poolSize = extraSamplerBase + extraSamplers;  ///< Tracks in the pool: those the mixer has a track for.
    static constexpr int machineBase = poolSize;                   ///< First of the drum machines' tracks.
    static constexpr int trackTotal = machineBase + drm::trackCount;   ///< Every track.
    /// @brief Most tracks of @p kind.
    static constexpr int capacityOf(Kind kind) { return kind == Kind::sampler ? samplerCapacity : kind == Kind::machine ? drm::trackCount : capacity; }
    static constexpr int startTracks = 8;                          ///< Tracks of each audio kind a new set starts with.

    /// @brief The kind of track @p track.
    static constexpr Kind kindOf(int track)
    {
        return track >= machineBase      ? Kind::machine
             : track >= extraSamplerBase ? Kind::sampler
             : track >= midiBase       ? Kind::midi
             : (track / groupSize) % 2 == 0 ? Kind::sampler : Kind::drumSynth;
    }
    /// @brief Track @p track's number among its kind: its SFZ slot, drum synth voice or MIDI track.
    static constexpr int slotOf(int track)
    {
        return track >= machineBase      ? track - machineBase
             : track >= extraSamplerBase ? capacity + track - extraSamplerBase
             : track >= midiBase       ? track - midiBase
             : (track / (2 * groupSize)) * groupSize + track % groupSize;
    }
    /// @brief The track that is number @p slot of kind @p kind.
    static constexpr int trackOf(Kind kind, int slot)
    {
        return kind == Kind::machine                       ? machineBase + slot
             : kind == Kind::midi                          ? midiBase + slot
             : kind == Kind::sampler && slot >= capacity ? extraSamplerBase + slot - capacity
             : (slot / groupSize) * 2 * groupSize + (kind == Kind::drumSynth ? groupSize : 0) + slot % groupSize;
    }
    /// @brief The lane number of @p kind (0 sampler, 1 drum synth, 2 MIDI, 3 drum machine).
    static constexpr int laneOf(Kind kind) { return static_cast<int>(kind); }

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
    const std::vector<int>& lane(Kind kind) const { return lanes[laneOf(kind)]; }
    /// @brief Every track in use, of any kind, in the order the x0x screen shows them.
    const std::vector<int>& order() const { return displayOrder; }
    /// @brief Set that order (from a session): tracks not in use or repeated are left out, and
    ///        tracks in use but missing are added at the end.
    void setOrder(const std::vector<int>& tracks);
    /// @brief Whether track @p track is in use.
    bool isActive(int track) const;
    /// @brief Put a free track of @p kind at the end of its lane. @return it, or -1 when all are in use.
    int addTrack(Kind kind);
    /// @brief Put track @p track itself in use, at the end of its lane. @return whether it was free.
    bool useTrack(int track);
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
    std::vector<int> lanes[kindCount];   ///< Tracks in use: sampler, drum synth, MIDI, drum machine.
    std::vector<int> displayOrder;       ///< See @ref order.
    void syncOrder();                    ///< @brief Bring @ref displayOrder in line with the lanes.
    std::uint64_t layoutCount = 0;       ///< See @ref layoutVersion.
};
