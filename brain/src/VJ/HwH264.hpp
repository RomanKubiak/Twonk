#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

/// @file HwH264.hpp
/// @brief The Pi's hardware H.264 encoder (bcm2835-codec, V4L2 memory to memory), fed YUYV as
///        the grabber gives it: no colour conversion, one copy of each frame into the encoder's
///        buffer, next to no CPU. For the stream to the build host, at a LAN bitrate.
///
/// Each frame goes in with a stamp; each encoded frame comes out with the stamp it went in
/// with (the V4L2 timestamp carries it through). Linux only; elsewhere open() fails.

/// @brief One encoder, and the buffers it shares with the driver. For one thread.
class HwH264 {
public:
    HwH264() = default;
    ~HwH264() { close(); }
    HwH264(const HwH264&) = delete;
    HwH264& operator=(const HwH264&) = delete;

    /// @brief Open the encoder for YUYV @p width x @p height at @p fps, @p kbps.
    /// @param device "" finds it (the bcm2835-codec encoder, /dev/video11 on a Pi 4).
    /// @param width,height the frame size in pixels.
    /// @param fps frames per second.
    /// @param kbps the target bit rate in kbit/s.
    /// @param[out] error why it failed, when it returns false.
    /// @return whether the encoder is open.
    bool open(int width, int height, int fps, int kbps, std::string& error, const std::string& device = "");
    /// @brief Give it back; what is still in it is lost. Harmless when it is not open.
    void close();
    bool isOpen() const { return fd >= 0; }   ///< between a good @ref open and @ref close, or a failure

    /// @brief One frame in (YUYV, @p width * 2 bytes a row), and what has come out by now,
    ///        waiting up to @p waitMs for at least one encoded frame: (stamp, Annex B bytes).
    /// @return false: the encoder failed (closed).
    bool encode(const std::uint8_t* yuyv, double stamp, std::vector<std::pair<double, std::vector<std::uint8_t>>>& out, int waitMs = 30);

private:
    struct Plane {
        void* start = nullptr;
        std::size_t length = 0;
    };
    bool collect(std::vector<std::pair<double, std::vector<std::uint8_t>>>& out, int waitMs);

    int fd = -1;
    int width = 0, height = 0;
    std::uint32_t bytesPerLine = 0, imageSize = 0;
    std::vector<Plane> inputs, outputs;     ///< the OUTPUT (frames) and CAPTURE (H.264) buffers
    std::vector<bool> inputFree;
    std::uint64_t serial = 0;               ///< frames in; the timestamp's microseconds
    std::deque<std::pair<std::uint64_t, double>> stamps;   ///< serial -> stamp, of the frames in flight
};
