#pragma once

#include "AUDIO/MasterTap.hpp"
#include "TRANSPORT/TransportLine.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file LoopRecorder.hpp
/// @brief The master, recorded loop by loop as the transport plays, each loop compressed to
///        FLAC while it is being played - so the last whole one is a finished file the moment it
///        ends, ready to go to the loop server without waiting on an encoder.

/// @brief Records the active loop: @ref bars bars of the transport, from a loop boundary to the
///        next (tick 0 of the transport is one). A loop counts only when it was heard whole:
///        started on its boundary, played through without a stop. The last two are kept.
///
/// The master comes through a @ref MasterTap (the engine fills it on the audio thread); a
/// thread of its own reads it, finds the boundaries from the transport's line, and feeds the
/// FLAC encoder (libsndfile, 24-bit, into memory). Everything else from the UI thread.
class LoopRecorder {
public:
    /// @brief One whole loop, compressed.
    struct Loop {
        std::vector<std::uint8_t> flac;   ///< the whole file
        std::int64_t frames = 0;   ///< Its length in frames, both channels in each.
        unsigned rate = 48000;   ///< Frames a second.
        double bpm = 120.0;   ///< The transport's tempo as it was recorded.
        int bars = 4;   ///< Its length in bars of 4/4.
        std::int64_t index = 0;           ///< which loop of the transport's (0: its first)
        std::chrono::system_clock::time_point finished;   ///< When its last frame was heard, by the wall clock.
        double seconds() const { return rate ? static_cast<double>(frames) / rate : 0.0; }   ///< Its length in time.
        double ratio() const { return flac.empty() ? 0.0 : static_cast<double>(frames) * 2 * 3 / static_cast<double>(flac.size()); }   ///< How many times smaller the file is than the same in 24-bit stereo.
    };
    /// @brief What the recorder is doing, for the screen.
    struct Status {
        /// Whether it is switched on.
        bool on = false, recording = false;   ///< Whether a loop is being recorded now: the transport plays and passed a loop's start.
        double progress = 0.0;            ///< through the loop being recorded, 0..1
        std::size_t bytesSoFar = 0;       ///< its FLAC so far
        std::uint32_t dropped = 0;        ///< blocks the tap had to drop
        int loopsDone = 0;   ///< Whole loops recorded since the application started.
    };

    /// @param attach where the engine is told of the tap (nullptr: none)
    /// @param line   the transport's line, as the audio thread has it
    LoopRecorder(std::function<void(MasterTap*)> attach, const TransportLine& line);
    ~LoopRecorder();
    LoopRecorder(const LoopRecorder&) = delete;
    LoopRecorder& operator=(const LoopRecorder&) = delete;

    /// @brief Start or stop listening to the master. A loop cut short by it is dropped.
    void setOn(bool on);
    bool isOn() const { return on.load(); }   ///< @brief As @ref setOn left it. Any thread.
    /// @brief How long a loop is, 1 to 64 bars. The one being recorded is dropped when this changes under it.
    void setBars(int bars) { barCount.store(std::clamp(bars, 1, 64)); }
    int bars() const { return barCount.load(); }   ///< @brief As @ref setBars left it. Any thread.

    std::shared_ptr<const Loop> last() const;   ///< @brief The latest whole loop, null before the first. It does not change; any thread.
    Status status() const;   ///< @brief How it stands now. Any thread.

    /// @brief The FLAC encoder over memory (also for the tests): open, write, finish.
    class Flac {
    public:
        /// @brief Open a file in memory at @p rate frames a second; see @ref ok.
        Flac(unsigned rate, int channels = 2);
        ~Flac();
        Flac(const Flac&) = delete;
        Flac& operator=(const Flac&) = delete;
        bool ok() const { return file != nullptr; }   ///< Whether the encoder opened; without it nothing may be written.
        /// @brief Encode @p frames frames of @p interleaved samples, -1 to 1.
        void write(const float* interleaved, std::int64_t frames);
        std::vector<std::uint8_t> finish();   ///< closes it; the bytes of the file
        std::size_t size() const { return bytes.size(); }   ///< Bytes of the file so far.
        std::int64_t frames() const { return written; }   ///< Frames written so far.
    private:
        friend struct FlacIo;
        void* file = nullptr;
        std::vector<std::uint8_t> bytes;
        std::int64_t pos = 0, written = 0;
    };

private:
    void run();
    std::function<void(MasterTap*)> attach;
    const TransportLine& line;
    MasterTap tap;
    std::atomic<bool> on{false}, quit{false};
    std::atomic<int> barCount{4};
    std::thread worker;
    mutable std::mutex lock;
    std::shared_ptr<const Loop> lastLoop, previousLoop;
    Status state;
};
