#pragma once

#include "MasterTap.hpp"

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class VideoCapture;

/// @file Streamer.hpp
/// @brief Live: the master and the VJ picture (the Zero's output, through the grabber) sent to a
///        streaming service by ffmpeg - the Pi's hardware H.264 encoder and AAC over RTMP(S), or
///        the sound alone as Ogg Opus to an Icecast server.
///
/// ffmpeg reads two named pipes the streamer writes: RGBA frames at 25 a second (the grabber's
/// newest, scaled into the stream's size, black while it has none) and 16-bit PCM from a
/// @ref MasterTap. Its status line (fps, bitrate, speed) is read back for the screen.
class Streamer {
public:
    /// @brief Where it can go.
    struct Service {
        const char* name;
        const char* url;        ///< the ingest URL to start from (HOST: the user's own server)
        bool video;             ///< false: the sound alone
        const char* note;       ///< where people watch, what to paste
    };
    static const std::vector<Service>& services();

    struct Settings {
        int service = 0;
        std::string url, key;   ///< the ingest URL and the stream key (appended with a '/')
        bool video = true;
        bool hardware = true;   ///< the Pi's H.264 encoder (else libx264, slower)
        int videoKbps = 2500, audioKbps = 160;
        int width = 1280, height = 720;
        int rate = 48000;       ///< the engine's sample rate (the master's frames a second)
    };
    struct Status {
        bool running = false;
        double seconds = 0.0;
        double fps = 0.0, kbps = 0.0, speed = 0.0;
        std::uint32_t droppedAudio = 0;
        std::string message;    ///< ffmpeg's last word, or why it stopped
        std::string command;    ///< what ran (the key hidden)
    };

    /// @param attach where the engine is told of the tap
    Streamer(std::function<void(MasterTap*)> attach, VideoCapture& grabber);
    ~Streamer();
    Streamer(const Streamer&) = delete;
    Streamer& operator=(const Streamer&) = delete;

    bool start(const Settings& s);
    void stop();
    bool running() const { return live.load(); }
    Status status() const;

private:
    void writeAudio(int fd);
    void writeVideo(int fd);
    void readLog(int fd);
    void watch();

    std::function<void(MasterTap*)> attach;
    VideoCapture& grabber;
    MasterTap tap{std::size_t(1) << 18};
    Settings settings;
    std::atomic<bool> live{false}, quit{false};
    int pid = -1;
    std::string audioPipe, videoPipe;
    std::vector<std::thread> threads;
    mutable std::mutex lock;
    Status state;
    double startedAt = 0.0;
};
