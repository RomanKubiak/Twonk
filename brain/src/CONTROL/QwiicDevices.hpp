#pragma once

#include "DRONE/ThermalPartials.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

/// @file QwiicDevices.hpp
/// @brief The small boards on the brain's I2C bus: a thermal camera and a four-character display.

/// @brief The Grid-EYE (AMG8833, 8 x 8 temperatures) and the Qwiic Alphanumeric Display (VK16K33,
///        four 14-segment characters), both on /dev/i2c-1.
///
/// A thread of its own looks for each every two seconds, so either can be plugged in or out while
/// the app runs. The display goes round this machine's CPU load, its temperature and the memory in
/// use; the camera is read ten times a second, but only while something asks for its picture.
class QwiicDevices {
public:
    /// @brief The camera's picture, 8 by 8, degrees C.
    using Picture = ThermalPartials::Picture;

    ~QwiicDevices();
    /// @brief Start the thread that looks for both; again while it runs does nothing.
    void start();
    void stop();   ///< @brief Stop reading, and leave the display dark.

    /// @brief Whether the camera answers now. Any thread.
    bool camera() const { return cameraThere.load(std::memory_order_relaxed); }
    /// @brief Whether the display answers now. Any thread.
    bool display() const { return displayThere.load(std::memory_order_relaxed); }
    /// @brief The latest picture (degrees C, row 0 on top, turned as chosen), and that it is still
    ///        wanted: called every frame by whoever shows or plays it.
    /// @param[out] out  The picture.
    /// @param[in,out] seen The number of the picture last read; changed when there is a new one.
    /// @return Whether there is a picture (@p out is only written then).
    bool picture(Picture& out, std::uint64_t& seen);

    /// @brief How the picture is turned (@ref ThermalPartials::turned), for how the sensor is fixed.
    int way() const { return turn.load(std::memory_order_relaxed); }
    void setWay(int w) { turn.store(w & 7, std::memory_order_relaxed); }   ///< 0..7, only the low three bits taken; any thread

    /// @brief The display's memory for up to four characters ("." is not shown).
    static std::array<std::uint8_t, 16> segments(const std::string& text);

private:
    void run();
    bool findCamera(int fd);
    bool readCamera(int fd);

    std::thread thread;
    std::mutex lock;
    std::condition_variable wake;
    bool running = false;
    bool demo = false;                ///< a made-up picture (TWONK_THERMAL_DEMO), for the screenshots
    std::atomic<bool> cameraThere{false}, displayThere{false};
    std::atomic<int> turn{0};
    std::atomic<long long> wantedAt{-1000000};   ///< when the picture was last asked for, ms
    int cameraAt = 0;                 ///< the camera's address, the thread's
    std::mutex pictureLock;
    Picture last{};
    std::uint64_t pictures = 0;
};
