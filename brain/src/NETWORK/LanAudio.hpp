#pragma once

#include "AUDIO/MasterTap.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file LanAudio.hpp
/// @brief The master over the local network to a computer, uncompressed.

/// @brief Sends what the core plays as RTP: stereo, 24 bits, at the engine's rate, a packet for each of its blocks.
///
/// The standard kind (RFC 3190's L24, payload type 96), so PipeWire's rtp-source, GStreamer, FFmpeg and VLC take it. Nothing comes
/// back and nothing is sent twice: a lost packet is a gap of its length, which its timestamp tells. The receiver follows the core's
/// clock. Packets leave with a TTL of 1, so none gets past the local network, and only private and multicast addresses are taken.
///
/// A thread of its own reads a @ref MasterTap; the audio thread never touches the network.
class LanAudio {
public:
    static constexpr int defaultPort = 5004;
    static constexpr int payloadType = 96;
    static constexpr std::uint32_t mostFrames = 192;   ///< in a packet: 1164 bytes with its header, under any network's limit
    static constexpr std::size_t headerBytes = 12, frameBytes = 6;

    struct Status {
        bool running = false;
        bool heard = true;              ///< false: the computer answers that nothing listens there
        std::string to;                 ///< "192.168.1.5:5004"
        std::string error;              ///< why it does not run
        unsigned rate = 0;              ///< Hz; 0 before the first block
        std::uint64_t packets = 0;      ///< sent
        std::uint64_t lost = 0;         ///< those the network did not take, and blocks that came too fast
        double kbps = 0.0;              ///< what it takes of the network, its headers included
    };

    /// @param attach hands the engine the tap, or null to take it back (Engine::setMasterTap).
    explicit LanAudio(std::function<void(MasterTap*)> attach) : attach(std::move(attach)) {}
    ~LanAudio() { stop(); }
    LanAudio(const LanAudio&) = delete;
    LanAudio& operator=(const LanAudio&) = delete;

    /// @brief Send to @p to, "address" or "address:port", a number (192.168.1.5) in a private network or a multicast one. What ran stops.
    /// @return false: it can't, and the status says why.
    bool start(const std::string& to);
    void stop();
    bool running() const { return on.load(); }
    Status status() const;   ///< any thread

    /// @brief @p text as an address of a local network. @return false and @p why: it is none.
    static bool parse(const std::string& text, std::uint32_t& address, int& port, std::string& why);
    /// @brief A packet: the header and @p frames of @p interleaved as 24-bit, the high byte first. @p out has room for it. @return its bytes.
    static std::size_t packet(std::uint8_t* out, const float* interleaved, std::uint32_t frames, std::uint16_t sequence, std::uint32_t timestamp, std::uint32_t source, bool first);

private:
    void run(int socket);

    std::function<void(MasterTap*)> attach;
    MasterTap tap{std::size_t(1) << 15};
    std::thread thread;
    std::atomic<bool> on{false};
    mutable std::mutex lock;
    Status now;
};
