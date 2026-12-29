#pragma once

#include "HwH264.hpp"
#include "AUDIO/MasterTap.hpp"

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class VideoCapture;

/// @file Streamer.hpp
/// @brief Live: the master and the VJ picture (the C2's output, through the grabber) sent to a
///        streaming service by ffmpeg - the Pi's hardware H.264 encoder and AAC over RTMP(S), or
///        the sound alone as Ogg Opus to an Icecast server.
///
/// ffmpeg reads two named pipes the streamer writes: RGBA frames at 25 a second (the grabber's
/// newest, scaled into the stream's size, black while it has none) and 16-bit PCM from a
/// @ref MasterTap. Its status line (fps, bitrate, speed) is read back for the screen.
///
/// With a relay (Settings::relay) no ffmpeg runs here: the grabber's frames, YUYV as they come,
/// into the Pi's hardware H.264 encoder at 8 Mbit/s (`HwH264`: no colour conversion, no
/// scaling), and the PCM, go over one TCP connection to the loop server on the build
/// host, which encodes them for the service, sends them on and sends its status back. Without
/// the hardware encoder the frames go raw (~170 Mbit/s for PAL - about all this core's
/// Ethernet carries under the realtime kernel, so the hardware encoder is the one to use).
///
/// The relay protocol: one JSON line from the core (the header: url, key, video {width, height,
/// fps, format "h264" or "yuyv422"} or null, audio {rate, channels 2, format "s16le"}, vkbps, akbps,
/// encoder "gpu" / "cpu"), then packets of 'V' or 'A', a 32-bit little-endian length and that
/// many bytes: an 8-byte double, the server time the content was made (-1: unknown, take the
/// arrival), then one frame (H.264 Annex B: one encoded frame; YUYV: a whole picture) or 48 kHz
/// interleaved stereo samples (the engine's
/// rate is resampled here). A session feed's header has a "token" in place of the url and the
/// encoding settings: the server mixes every core's sound at their stamps. The relay answers with
/// JSON lines: {"type":"status", fps, kbps, speed, message} and {"type":"end", message}.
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
        std::string relay;      ///< "host[:port]": encoded on the build host (hardware: its GPU); "" = here
        std::string token;      ///< with a relay: feed the network session's broadcast (no URL of our own)
        std::function<double()> clock;   ///< the server's time, to stamp what is sent; empty: the relay's arrival time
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
    /// @param grabber the camera capture whose frames it encodes (not owned).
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
    bool startRelay(const std::string& target, bool video);
    bool sendPacket(char kind, double stamp, const void* data, std::size_t bytes);
    void relayAudio();
    void relayVideo();
    void relayRead();
    void fail(const std::string& why);

    std::function<void(MasterTap*)> attach;
    VideoCapture& grabber;
    MasterTap tap{std::size_t(1) << 18};
    Settings settings;
    std::atomic<bool> live{false}, quit{false};
    int pid = -1;
    int sock = -1;              ///< the relay connection, or -1
    std::mutex sendLock;        ///< one packet at a time on it
    int relayWidth = 0, relayHeight = 0;
    HwH264 encoder;             ///< the picture to the relay as H.264 (else YUYV as it came)
    static constexpr int relayKbps = 8000;   ///< the LAN's bitrate for it: the build host encodes again
    std::string audioPipe, videoPipe;
    std::vector<std::thread> threads;
    mutable std::mutex lock;
    Status state;
    double startedAt = 0.0;
};
