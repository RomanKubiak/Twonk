#pragma once

#include <chrono>
#include <cstdint>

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

private:
    using Clock = std::chrono::steady_clock;

    Clock::time_point lastSample{};  ///< When /proc was last read.
    std::uint64_t prevIdle = 0;      ///< Previous /proc/stat idle jiffies.
    std::uint64_t prevTotal = 0;     ///< Previous /proc/stat total jiffies.
    float cpu = 0.0f;                ///< Latest CPU load %.
    float mem = 0.0f;                ///< Latest memory use %.
    int usedMb = 0;                  ///< Latest memory use in MiB.
};
