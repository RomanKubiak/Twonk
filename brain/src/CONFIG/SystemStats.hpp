#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

/// @file SystemStats.hpp
/// @brief Cheap periodic CPU and memory usage from /proc (Linux).

/// @brief Samples total CPU load and memory usage, refreshed at most once a second.
///
/// @ref update is called every frame but only re-reads /proc on the interval, so it is cheap to
/// poll from the UI loop.
class SystemStats {
public:
    /// @brief Re-sample if the interval elapsed; otherwise a no-op.
    void update();

    /// @brief Total CPU load across all cores, 0..100.
    float cpuPercent() const { return cpu; }

    /// @brief Memory in use, 0..100.
    float memPercent() const { return mem; }

    /// @brief Memory in use, in MiB.
    int memUsedMb() const { return usedMb; }

    /// @brief CPU temperature in degrees C, or 0 if the system does not report one.
    ///
    /// Worth watching rather than just interesting: this board throttles itself when it
    /// gets hot, and a drop in audio performance with no change in the patch is usually
    /// this rather than anything in the code.
    float cpuTempC() const { return tempC; }

private:
    using Clock = std::chrono::steady_clock;

    Clock::time_point lastSample{};  ///< When /proc was last read.
    std::uint64_t prevIdle = 0;      ///< Previous /proc/stat idle jiffies.
    std::uint64_t prevTotal = 0;     ///< Previous /proc/stat total jiffies.
    float cpu = 0.0f;                ///< Latest CPU load %.
    float mem = 0.0f;                ///< Latest memory use %.
    int usedMb = 0;                  ///< Latest memory use in MiB.
    float tempC = 0.0f;              ///< Latest CPU temperature, 0 if unavailable.
};

/// @brief The Raspberry Pi's throttling, as its firmware tells it ("vcgencmd get_throttled", asked
///        every 2 s on a thread of its own): under-voltage, the ARM clock capped, throttled, the soft
///        temperature limit. Each change is written to the log ("throttle: ..."), and counted.
class ThrottleWatch {
public:
    enum : std::uint32_t { underVoltage = 1u << 0, freqCapped = 1u << 1, throttled = 1u << 2, softTempLimit = 1u << 3 };
    ThrottleWatch();
    ~ThrottleWatch();
    ThrottleWatch(const ThrottleWatch&) = delete;
    ThrottleWatch& operator=(const ThrottleWatch&) = delete;

    bool available() const { return known.load(std::memory_order_relaxed); }   ///< @brief Whether there is a firmware to ask.
    std::uint32_t now() const { return state.load(std::memory_order_relaxed) & 0xfu; }   ///< @brief What holds now (the bits above).
    std::uint32_t sinceBoot() const { return state.load(std::memory_order_relaxed) >> 16 & 0xfu; }   ///< @brief What has held since boot.
    int events() const { return count.load(std::memory_order_relaxed); }   ///< @brief Times something began to hold, since the program started.

private:
    void run();
    std::atomic<bool> stop{false}, known{false};
    std::atomic<std::uint32_t> state{0};
    std::atomic<int> count{0};
    std::thread worker;
};
