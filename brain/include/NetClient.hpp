#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file NetClient.hpp
/// @brief The core's link to the loop server (a Python service, no longer kept in this repository): a login, the
///        transport kept in step with the other cores (the first one in leads: its tempo,
///        start and stop), and loops uploaded as FLAC.
///
/// The protocol: lines of JSON over TCP, both ways. A login is a challenge: the server sends a
/// nonce, the core answers with HMAC(PBKDF2(password, "groovecan:" + user), nonce) - the password
/// never crosses the network. A clock offset is kept from pings (the best of the last eight by
/// round trip), so a transport line can be given in the server's time and read in ours. An
/// upload goes as chunks ({"type":"chunk", ...} and that many raw bytes after the line), with
/// the other messages free to pass between them.
///
/// One thread does the socket; the UI thread calls the rest. Reconnects every 3 s while on.
class NetClient {
public:
    enum class State { off, connecting, loggingIn, online, failed };
    struct Settings {
        std::string host;
        int port = 7700;
        std::string user, password;
    };
    struct Status {
        State state = State::off;
        bool leader = false;
        std::string leaderName;
        std::vector<std::string> users;
        std::string message;            ///< why it failed, or what happened last
        double rttMs = -1.0, offsetMs = 0.0;
        std::size_t uploadSent = 0, uploadTotal = 0;   ///< the upload going now (bytes)
        std::string lastStored;         ///< the file the server kept last
    };
    /// @brief A transport line from the leader, in our steady clock.
    struct Line {
        bool playing = false;
        double bpm = 120.0;
        double tick = 0.0;              ///< ... is heard at
        std::chrono::steady_clock::time_point at;
        std::uint64_t serial = 0;
    };

    NetClient();
    ~NetClient();
    NetClient(const NetClient&) = delete;
    NetClient& operator=(const NetClient&) = delete;

    void connect(const Settings& s);
    void disconnect();
    Status status() const;
    bool online() const { return status().state == State::online; }

    /// @brief The leader's line (sent by the leader, any time it changes, and once a second).
    void sendLine(bool playing, double bpm, double tick, std::chrono::steady_clock::time_point heardAt);
    /// @brief The newest line from the leader, if newer than @p serial (followers).
    bool newLine(Line& line, std::uint64_t serial) const;

    /// @brief The server's clock now, in seconds (its monotonic clock, through the ping offset).
    double serverNow() const;
    /// @brief Send a message (a JSON object's text), while online.
    void send(const std::string& jsonText) { sendText(jsonText); }
    /// @brief The next message of a kind this class does not handle itself ("feed", "feed-stop",
    ///        "broadcast": the session broadcast), oldest first. UI thread.
    bool nextMessage(std::string& jsonText);

    /// @brief Upload a FLAC file with what it is (JSON object text). The bytes are kept (shared).
    void upload(std::shared_ptr<const std::vector<std::uint8_t>> flac, const std::string& name, const std::string& metaJson);

private:
    void run();
    bool session(int fd);
    void sendText(const std::string& line);

    std::thread worker;
    std::atomic<bool> quit{false}, wanted{false};
    std::atomic<std::uint64_t> generation{0};   ///< bumped by connect / disconnect
    mutable std::mutex lock;
    Settings settings;
    Status state;
    Line line;
    std::deque<std::string> outbox;             ///< lines to send
    std::deque<std::string> inbox;              ///< messages for nextMessage
    struct Upload {
        std::shared_ptr<const std::vector<std::uint8_t>> data;
        std::string name, meta;
        std::uint64_t id = 0;
        std::size_t sent = 0;
        bool announced = false;
    };
    std::deque<Upload> uploads;
    std::uint64_t uploadIds = 0;
    // the clock: offset = server - ours, from the best pings
    struct Sample { double rtt, offset; };
    std::deque<Sample> samples;
    std::atomic<double> offset{0.0};
};
