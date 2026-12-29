#include "SystemStats.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

/// @file SystemStats.cpp
/// @brief Parse /proc/stat and /proc/meminfo for the transport-bar meters.

namespace {

/// @brief Read the aggregate jiffies from the first "cpu" line of /proc/stat.
/// @param[out] idle  Idle + iowait jiffies.
/// @param[out] total Sum of all fields.
/// @return @c true on success.
bool readCpu(std::uint64_t& idle, std::uint64_t& total)
{
    std::FILE* f = std::fopen("/proc/stat", "r");
    if (!f)
        return false;
    std::uint64_t user = 0, nice = 0, sys = 0, idl = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    const int n = std::fscanf(f, "cpu %lu %lu %lu %lu %lu %lu %lu %lu",
                              &user, &nice, &sys, &idl, &iowait, &irq, &softirq, &steal);
    std::fclose(f);
    if (n < 4)
        return false;
    idle = idl + iowait;
    total = user + nice + sys + idl + iowait + irq + softirq + steal;
    return true;
}

/// @brief Read MemTotal and MemAvailable (KiB) from /proc/meminfo.
bool readMem(std::uint64_t& totalKb, std::uint64_t& availKb)
{
    std::FILE* f = std::fopen("/proc/meminfo", "r");
    if (!f)
        return false;
    totalKb = 0;
    availKb = 0;
    char key[64];
    std::uint64_t value = 0;
    while (std::fscanf(f, "%63[^:]: %lu kB\n", key, &value) == 2) {
        if (std::string_view(key) == "MemTotal")
            totalKb = value;
        else if (std::string_view(key) == "MemAvailable")
            availKb = value;
        if (totalKb && availKb)
            break;
    }
    std::fclose(f);
    return totalKb != 0;
}

}  // namespace

namespace {

/// @brief CPU temperature in degrees C from the thermal zone, or 0 if there is none.
float readTemp()
{
    std::FILE* f = std::fopen("/sys/class/thermal/thermal_zone0/temp", "r");
    if (f == nullptr) return 0.0f;
    long milli = 0;
    const bool ok = std::fscanf(f, "%ld", &milli) == 1;
    std::fclose(f);
    return ok ? static_cast<float>(milli) / 1000.0f : 0.0f;
}

}  // namespace

void SystemStats::update()
{
    const Clock::time_point now = Clock::now();
    if (lastSample != Clock::time_point{} &&
        now - lastSample < std::chrono::milliseconds(1000))
        return;
    lastSample = now;

    std::uint64_t idle = 0, total = 0;
    if (readCpu(idle, total) && prevTotal != 0 && total > prevTotal) {
        const double dTotal = static_cast<double>(total - prevTotal);
        const double dIdle = static_cast<double>(idle - prevIdle);
        cpu = static_cast<float>(100.0 * (dTotal - dIdle) / dTotal);
    }
    prevIdle = idle;
    prevTotal = total;

    std::uint64_t totalKb = 0, availKb = 0;
    if (readMem(totalKb, availKb)) {
        const std::uint64_t used = totalKb > availKb ? totalKb - availKb : 0;
        mem = static_cast<float>(100.0 * used / totalKb);
        usedMb = static_cast<int>(used / 1024);
    }
    tempC = readTemp();
}

// ---------------------------------------------------------------------------------------------

ThrottleWatch::ThrottleWatch() : worker([this] { run(); }) {}

ThrottleWatch::~ThrottleWatch()
{
    stop.store(true);
    if (worker.joinable()) worker.join();
}

void ThrottleWatch::run()
{
    static const char* const names[4] = {"under-voltage", "arm clock capped", "throttled", "soft temperature limit"};
    std::uint32_t last = 0;
    bool first = true;
    while (!stop.load()) {
        std::FILE* p = popen("vcgencmd get_throttled 2>/dev/null", "r");
        unsigned int bits = 0;
        const bool ok = p && std::fscanf(p, "throttled=%x", &bits) == 1;
        if (p) pclose(p);
        if (!ok) {
            if (first) return;   // not a Pi (or no firmware to ask): nothing to watch
        } else {
            known.store(true, std::memory_order_relaxed);
            state.store(bits, std::memory_order_relaxed);
            const float temp = readTemp();
            if (first && (bits >> 16 & 0xfu))
                for (int b = 0; b < 4; ++b)
                    if (bits >> (16 + b) & 1u) std::printf("throttle: since boot: %s\n", names[b]);
            for (int b = 0; b < 4; ++b) {
                const bool on = bits >> b & 1u, was = last >> b & 1u;
                if (on && !was) {
                    count.fetch_add(1, std::memory_order_relaxed);
                    std::printf("throttle: %s (%.0f C)\n", names[b], static_cast<double>(temp));
                } else if (!on && was) {
                    std::printf("throttle: %s over (%.0f C)\n", names[b], static_cast<double>(temp));
                }
            }
            std::fflush(stdout);
            last = bits & 0xfu;
        }
        first = false;
        for (int i = 0; i < 20 && !stop.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
