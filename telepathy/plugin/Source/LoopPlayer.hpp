#pragma once

#include "telepathy/Protocol.hpp"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <array>
#include <memory>
#include <string>

/// @file LoopPlayer.hpp
/// @brief The other peers' loops, played in time with the host.
///
/// A loop is placed on the host's own bar grid rather than started and left to run: the position is
/// worked out afresh from the host's `ppqPosition` every block, so it cannot drift however long the
/// session lasts, and a peer who joins late or whose host loops the timeline still lands in the
/// right place.
///
/// Nothing is allocated, freed or locked on the audio thread. A decoded loop is handed over through
/// a queue, the audio thread takes ownership of it, and whatever it displaces goes back the same way
/// for the message thread to delete.

/// @brief A single-producer, single-consumer queue of plain values, for handing work across threads.
/// @tparam T what is passed; copying one must not allocate.
template <typename T, int Capacity>
class Handover {
public:
    /// @brief Adds @p value; false when there is no room, in which case nothing was added.
    bool push(const T& value)
    {
        const int at = writeAt.load(std::memory_order_relaxed);
        const int next = (at + 1) % Capacity;
        if (next == readAt.load(std::memory_order_acquire)) return false;
        slots[static_cast<std::size_t>(at)] = value;
        writeAt.store(next, std::memory_order_release);
        return true;
    }

    /// @brief Takes the oldest value; false when there is none.
    bool pop(T& into)
    {
        const int at = readAt.load(std::memory_order_relaxed);
        if (at == writeAt.load(std::memory_order_acquire)) return false;
        into = slots[static_cast<std::size_t>(at)];
        readAt.store((at + 1) % Capacity, std::memory_order_release);
        return true;
    }

private:
    std::array<T, Capacity> slots{};
    std::atomic<int> writeAt{0}, readAt{0};
};

/// @brief Holds the session's loops and mixes them into the host's output, in time.
class LoopPlayer {
public:
    /// @brief The most peers whose loops are played at once: one a slot.
    static constexpr int maxLoops = telepathy::maxSlots;

    /// @brief One peer's loop, decoded and ready: the audio thread owns it once it is handed over.
    struct Loop {
        std::string id, user;
        juce::AudioBuffer<float> audio;   ///< already at the host's sample rate
        double bpm = 120.0;               ///< what it was recorded at
        int bars = 4;
        int beatsPerBar = 4;
        std::atomic<float> gain{1.0f};    ///< set from the editor, read on the audio thread
        std::atomic<bool> muted{false};
        std::atomic<bool> soloed{false};

        /// @brief How long it is, in beats, which is what places it on a grid.
        double beats() const { return static_cast<double>(bars) * static_cast<double>(beatsPerBar); }
    };

    LoopPlayer();
    ~LoopPlayer();

    /// @brief Tells it the host's rate; call before playing.
    void prepare(double sampleRate);

    /// @brief Hands a decoded loop over to the audio thread, replacing that peer's last one.
    /// @return false when the queue is full, in which case the loop was not taken and is still owned
    ///         by the caller.
    /// @note Message thread only.
    bool offer(std::unique_ptr<Loop> loop);

    /// @brief Deletes the loops the audio thread has finished with.
    /// @note Message thread only; call it now and then, from a timer.
    void collect();

    /// @brief Mixes every loop into @p out.
    /// @param ppq the host's position in quarter notes at the first sample of this block.
    /// @param hostBpm the host's tempo; a loop recorded at another tempo is played to fit it.
    /// @param playing whether the host's transport is running; stopped, nothing is added.
    /// @param level how loud the session is against what the host already has in @p out.
    /// @note Audio thread. Allocates nothing and takes no lock; it adds to @p out rather than
    ///       replacing it, so no buffer of its own is needed.
    /// @note While any loop is soloed only the soloed ones are heard, and mute is ignored on them:
    ///       solo is the stronger of the two, which is what every mixer does.
    void render(juce::AudioBuffer<float>& out, double ppq, double hostBpm, bool playing, float level);

    /// @brief What is loaded, for the editor to show.
    struct Entry {
        std::string id, user;
        int bars = 0, beatsPerBar = 4;
        double bpm = 0.0;
        double seconds = 0.0;
        float gain = 1.0f;
        bool muted = false, soloed = false;
    };

    /// @brief What the editor should show; safe to call from the message thread.
    /// @note It reads the same objects the audio thread plays, so it only ever looks, never changes
    ///       anything but the atomics.
    int describe(std::array<Entry, maxLoops>& into) const;

    /// @brief Sets how loud a peer is; nothing happens if that peer has no loop loaded.
    /// @note Keyed by the peer, not by the loop: a peer sends a new take every few bars, and each
    ///       one is a different loop, so anything keyed by loop id would be forgotten at once.
    void setGain(const std::string& user, float gain);

    /// @brief Mutes or unmutes a peer.
    void setMuted(const std::string& user, bool muted);

    /// @brief Solos or unsolos a peer.
    void setSoloed(const std::string& user, bool soloed);

    /// @brief Whether a loop of this id is loaded.
    bool has(const std::string& id) const;

private:
    /// @brief Takes whatever has been handed over; audio thread, at the top of a block.
    void takeHandovers();

    std::array<Loop*, maxLoops> live{};   ///< the audio thread's own; nothing else writes these
    std::atomic<int> count{0};            ///< how many of @ref live are filled
    Handover<Loop*, 32> incoming;         ///< decoded loops on their way to the audio thread
    Handover<Loop*, 32> retired;          ///< and the ones it has finished with, to be deleted
    double rate = 48000.0;
};
