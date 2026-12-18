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
/// @brief The core's link to the session server (telepathy/, the same server the Telepathy plugin
///        joins): a login, the transport kept in step with the other peers (the first one in leads:
///        its tempo, start and stop), and loops uploaded as FLAC.
///
/// The protocol is telepathy's (telepathy/include/telepathy/Protocol.hpp is the reference; the
/// brain's container does not see that folder, so the little of it used here is written out
/// again): frames of [kind:1][length:uint32 LE][payload], control as JSON keyed by "t". A login is
/// a challenge: the server sends a nonce, the core answers with HMAC(PBKDF2(password,
/// "telepathy:" + user), nonce) - the password never crosses the network. A clock offset is kept
/// from pings (the best of the last eight by round trip, the server's own delay taken out). A loop
/// is offered by its SHA-256, and its bytes go as blob frames only if the server wants them.
///
/// One thread does the socket; the UI thread calls the rest. Reconnects every 3 s while on, unless
/// the server refused the login: then the same answer would come back, so it stops and says why.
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
        std::string lastStored;         ///< the loop the server kept last (its id's first characters)
        /// @brief Why the last login failed, whole: lines of "WHAT: detail" (the reason, what it was
        ///        doing, the server and its words, what to try), for an alert.
        std::string report;
        std::string reason;             ///< the server's code for a refusal, when it gave one
        std::uint64_t alerts = 0;       ///< goes up when a login fails in a new way: show @ref report
        bool gaveUp = false;            ///< stopped retrying: the server would say the same again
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
    /// @brief The next message of a kind this class does not handle itself, oldest first (the
    ///        old server's session broadcast; this server sends none yet). UI thread.
    bool nextMessage(std::string& jsonText);

    /// @brief Upload a FLAC file with what it is (JSON object text). The bytes are kept (shared).
    void upload(std::shared_ptr<const std::vector<std::uint8_t>> flac, const std::string& name, const std::string& metaJson);

private:
    void run();
    bool session(int fd, const std::string& address);
    void sendText(const std::string& line);
    /// @brief Ends the attempt as failed with @p why; before a login, writes the alert's report.
    void fail(const std::string& why);

    /// @brief How the login attempt is going, for the report. Worker thread only.
    struct Attempt {
        std::string host, address, user, stage, serverSaid, reason;
        int port = 0, rounds = 0;
        double started = 0.0;
        bool loggedIn = false;
    } attempt;
    std::string lastFailure;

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
        std::string id;                 ///< SHA-256 of the bytes, hex: the loop's only name
        std::size_t sent = 0;
        bool offered = false, wanted = false;
    };
    std::deque<Upload> uploads;
    // the clock: offset = server - ours, from the best pings
    struct Sample { double rtt, offset; };
    std::deque<Sample> samples;
    std::atomic<double> offset{0.0};
};
