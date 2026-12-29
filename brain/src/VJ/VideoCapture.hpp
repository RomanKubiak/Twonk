#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file VideoCapture.hpp
/// @brief A USB video grabber (UVC, through V4L2), read on a thread of its own.

/// @brief Frames from a USB video grabber - an HDMI one (the C2's output) or an analog one - for
///        the VJ page and PARTIALS.
///
/// The first UVC capture device found is opened (or the one named) and read on its own thread
/// into an RGBA frame the screen takes when it draws. An HDMI grabber (one that offers MJPEG at
/// 1280 x 720 or more, like the MS2109) is read as MJPEG 640 x 480 at 30 frames a second (the
/// 16:9 picture squeezed in) and decoded here (libjpeg-turbo) into YUYV; sizes from 1280 wide
/// up are decoded at half size (TWONK_GRABBER_SCALE overrides). The preview's RGBA is made
/// at 25 frames a second at most. TWONK_GRABBER=WxH picks another MJPEG size, and
/// "yuyv" its uncompressed frames instead (720 x 576 at 25, the 16:9 picture squeezed in:
/// @ref Status::aspect says how to show it). Anything else is asked for uncompressed YUYV,
/// PAL-sized (720 x 576) at 25 frames a second if it has that.
/// Each frame is measured as it comes in (its brightness, a histogram of it), so a grabber
/// that runs but sees no signal - pure black - can be told apart from one that is missing.
/// A device that goes away is looked for again every two seconds. Linux only; elsewhere it
/// reports that there is no grabber.
class VideoCapture {
public:
    /// @brief How it is going, for the screen.
    struct Status {
        bool open = false;              ///< a device is open and streaming
        std::string device;             ///< "/dev/video0"
        std::string card;               ///< what it calls itself ("AV TO USB2.0")
        std::string format;             ///< "MJPEG 1280x720", "YUYV 720x576"
        /// @brief The frame's width in pixels.
        int width = 0, height = 0;   ///< its height
        bool hdmi = false;              ///< an HDMI grabber (else analog, or a camera)
        float aspect = 0.0f;            ///< the picture's shape, width / height: 16:9 for HDMI,
                                        ///< 4:3 for a PAL or NTSC frame, else the frame's own
        double fps = 0.0;               ///< frames a second, measured
        std::uint64_t frames = 0;       ///< since it opened
        /// @brief The darkest and the mean Y of the last frame, 0..255.
        float lumaMin = 0.0f, lumaMean = 0.0f, lumaMax = 0.0f;   ///< the brightest
        std::array<float, 64> histogram{};                       ///< its Y, 64 bins, the fullest 1
        std::string error;              ///< why there is none, or what went wrong
    };

    VideoCapture() = default;
    ~VideoCapture();
    VideoCapture(const VideoCapture&) = delete;
    VideoCapture& operator=(const VideoCapture&) = delete;

    /// @brief Start reading (@p device "" finds the grabber). Idempotent.
    void start(const std::string& device = "");
    /// @brief Stop reading and join the thread.
    void stop();
    bool running() const { return thread.joinable(); }   ///< @ref start was called; whether there is a picture, Status::open says

    /// @brief The newest frame, if it is newer than @p seen (updated): RGBA, @p width x @p height.
    bool latest(std::vector<std::uint8_t>& rgba, int& width, int& height, std::uint64_t& seen) const;

    /// @brief Keep each frame as it came too (YUYV, 2 bytes a pixel, rows packed), for
    ///        @ref latestYuyv. Off: only RGBA is kept. Any thread.
    void keepYuyv(bool on) { wantYuyv = on; }
    /// @brief The newest frame as the grabber gave it, if newer than @p seen (updated) and
    ///        @ref keepYuyv is on: YUYV 4:2:2, @p width x @p height, @p width * 2 bytes a row.
    bool latestYuyv(std::vector<std::uint8_t>& yuyv, int& width, int& height, std::uint64_t& seen) const;
    /// @brief How it is going now, a copy. Any thread.
    Status status() const;

    /// @brief Points to measure on every frame: x, y pairs in the frame's 0..1 (y down). Any thread.
    void setProbes(const std::vector<float>& xy);
    /// @brief Each probe's brightness on the newest frame, if newer than @p seen (updated): the
    ///        luma over a 7 x 7 pixel box, 0 (black) .. 1 (white). @p out one value a probe.
    bool probes(std::vector<float>& out, std::uint64_t& seen) const;

private:
    void run();
    std::thread thread;
    std::atomic<bool> quit{false};
    std::string wanted;
    mutable std::mutex lock;            ///< guards frame and state
    std::vector<std::uint8_t> frame;    ///< RGBA
    std::vector<std::uint8_t> raw;      ///< the same frame as YUYV, while wantYuyv
    std::atomic<bool> wantYuyv{false};
    mutable std::atomic<double> rgbaAsked{-1e9};   ///< when latest() was last called: RGBA made for a second after
    std::uint64_t sequence = 0;
    std::uint64_t rgbaSequence = 0;     ///< guarded by lock: bumped when frame (RGBA) is new
    Status state;
    std::vector<float> probeAt;         ///< guarded by lock: x, y pairs
    std::vector<float> probeLevel;      ///< guarded by lock: the newest frame's, one a probe
};
