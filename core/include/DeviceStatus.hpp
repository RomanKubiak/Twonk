#pragma once

#include <array>
#include <atomic>
#include <thread>

/// @file DeviceStatus.hpp
/// @brief What the boards on the core's USB say about themselves, for the transport bar: the
///        Evolver engine (the Teensy 4.1, its two instances) and the XIAO synth.

/// @brief Reads the Teensy's status line (it prints one a second on its USB serial port: "cpu
///        3.0% max 3.1%  blocks 12/12  psram 16 MB ..." and a line per instance) and watches for
///        the XIAO's serial port, on a thread of its own.
///
/// The Teensy's port is opened read-only at an ordinary baud rate - never 134, which is the
/// Teensy loader's signal to reboot into its bootloader - so the upload tool still works while
/// it is open.
class DeviceStatus {
public:
    DeviceStatus() = default;
    ~DeviceStatus();
    void start();

    struct Evolver {
        bool present = false;   ///< a status line in the last few seconds
        float cpu = 0.0f, cpuMax = 0.0f;   ///< the audio library's load, %
        int psramMb = 0;
        std::array<int, 2> voices{};       ///< each instance's sounding voices
        std::array<bool, 2> codec{};       ///< each instance's audio board answered
    };
    Evolver evolver() const;
    bool xiaoPresent() const { return xiao.load(std::memory_order_relaxed); }

private:
    void run();
    void parse(const char* line);
    std::atomic<bool> running{false};
    std::thread thread;
    std::atomic<bool> xiao{false};
    // the Evolver's numbers, written by the thread
    std::atomic<float> cpu{0.0f}, cpuMax{0.0f};
    std::atomic<int> psram{0};
    std::array<std::atomic<int>, 2> voices{};
    std::array<std::atomic<bool>, 2> codec{};
    std::atomic<long long> lastLineMs{0};
};
