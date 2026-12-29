#pragma once

#include <atomic>
#include <cstdint>

/// @file TransportLine.hpp
/// @brief The transport as a straight line in the audio clock: everything that keeps time reads
///        its position from the same frames, so nothing drifts or jitters against anything else.

/// @brief Where the transport is, in audio frames: tick @ref Snapshot::anchorTick falls on frame
///        @ref Snapshot::anchorFrame, and the line goes on at the tempo from there.
///
/// The control thread publishes a new line when the transport starts, stops, pauses or changes
/// tempo; the audio thread (the 303s, the looper) and the control thread's step scheduler read
/// it and work out, for any frame, which tick it is - and for any tick, which frame. A seqlock:
/// the reader never waits, the writer never blocks.
class TransportLine {
public:
    static constexpr int ppqn = 24;   ///< ticks per beat, as the transport counts them

    /// @brief The line at one moment, for its reader to work with.
    struct Snapshot {
        bool running = false;           ///< else the line does not move: the anchor's tick is where it stands
        std::int64_t anchorFrame = 0;   ///< an audio frame...
        double anchorTick = 0.0;        ///< ... and the tick that falls on it (fractional)
        double bpm = 120.0;             ///< the tempo
        double rate = 48000.0;          ///< frames a second

        double ticksPerFrame() const { return bpm / 60.0 * ppqn / rate; }   ///< the line's slope
        /// @brief The tick at @p frame (negative before a start's anchor).
        double tickAt(std::int64_t frame) const { return anchorTick + static_cast<double>(frame - anchorFrame) * ticksPerFrame(); }
        /// @brief The same for a place between two frames.
        double tickAt(double frame) const { return anchorTick + (frame - static_cast<double>(anchorFrame)) * ticksPerFrame(); }
        /// @brief The frame (fractional) that @p tick falls on.
        double frameAt(double tick) const { return static_cast<double>(anchorFrame) + (tick - anchorTick) / ticksPerFrame(); }
    };

    /// @brief A new line. One writer (the control thread).
    void publish(const Snapshot& s)
    {
        sequence.fetch_add(1, std::memory_order_acq_rel);   // odd: being written
        running.store(s.running, std::memory_order_relaxed);
        anchorFrame.store(s.anchorFrame, std::memory_order_relaxed);
        anchorTick.store(s.anchorTick, std::memory_order_relaxed);
        bpm.store(s.bpm, std::memory_order_relaxed);
        rate.store(s.rate, std::memory_order_relaxed);
        sequence.fetch_add(1, std::memory_order_release);   // even: done
    }

    /// @brief The line as it is. Any thread; never waits for long (a write is five stores).
    Snapshot read() const
    {
        Snapshot s;
        for (;;) {
            const std::uint32_t before = sequence.load(std::memory_order_acquire);
            if (before & 1u)
                continue;
            s.running = running.load(std::memory_order_relaxed);
            s.anchorFrame = anchorFrame.load(std::memory_order_relaxed);
            s.anchorTick = anchorTick.load(std::memory_order_relaxed);
            s.bpm = bpm.load(std::memory_order_relaxed);
            s.rate = rate.load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (sequence.load(std::memory_order_relaxed) == before)
                return s;
        }
    }

private:
    std::atomic<std::uint32_t> sequence{0};
    std::atomic<bool> running{false};
    std::atomic<std::int64_t> anchorFrame{0};
    std::atomic<double> anchorTick{0.0}, bpm{120.0}, rate{48000.0};
};
