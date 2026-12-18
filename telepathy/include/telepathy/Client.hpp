#pragma once

#include "Protocol.hpp"

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file Client.hpp
/// @brief A peer's side of a session: one thread, and a door onto it that any other thread may use.
namespace telepathy {

/// @brief Joins a session and keeps it: the login, the clock, the tempo and the loops.
///
/// A thread of its own does all the talking. Everything here is safe to call from anywhere, and
/// nothing here blocks or allocates on behalf of a caller beyond what it says it does - so a UI
/// thread may poll it every frame. It does not touch the audio thread: what it hands over is whole
/// loops, which a caller prepares for playing in its own time.
///
/// Nothing is ever pushed at a caller. @ref status, @ref loops, @ref newTempo and @ref takeFetched
/// are asked, so there is no callback arriving on the wrong thread.
///
/// @note Not real-time safe: never call any of this from an audio callback.
class Client {
public:
    /// @brief Where to join and as whom.
    struct Settings {
        std::string host;
        std::uint16_t port = defaultPort;
        std::string user, password;
    };

    /// @brief How far along joining is.
    enum class State { off, connecting, loggingIn, online, failed };

    /// @brief Another peer in the session.
    struct Peer {
        std::string user;
        bool leader = false;
    };

    /// @brief Where the session's transport is, as the leader last said.
    struct Tempo {
        bool playing = false;
        double bpm = 120.0;
        double tick = 0.0;          ///< the tick that is heard at @ref at
        double at = 0.0;            ///< server time, so a peer can turn it into one of its own frames
        int ppqn = 24;
        int beatsPerBar = 4;
        std::uint64_t serial = 0;   ///< counts up; @ref newTempo uses it to say what is new
    };

    /// @brief What is known from outside.
    struct Status {
        State state = State::off;
        std::string message;        ///< why it failed, or what it is doing
        std::string you;            ///< the name it joined under
        bool leader = false;        ///< whether this peer leads the tempo
        std::vector<Peer> peers;
        double rttMs = 0.0;         ///< the best roundtrip seen
        double offsetMs = 0.0;      ///< what to add to our clock to get the server's
        std::uint64_t uploadSent = 0, uploadTotal = 0;
        std::uint64_t fetchGot = 0, fetchTotal = 0;
        /// @brief Why the last login failed, whole: what it was doing, what went wrong, what the
        ///        server said, and what to try. Lines of "WHAT: detail", for an alert to show.
        std::string report;
        /// @brief The server's code for a refused login (protocol, version, no-user, unknown-user,
        ///        wrong-password, refused), when it gave one.
        std::string reason;
        /// @brief Goes up when a login fails in a way it had not just failed in: show @ref report
        ///        when this moves. A retry that fails the same way does not move it again.
        std::uint64_t alerts = 0;
        /// @brief True when it has stopped retrying, because the server's answer would be the same.
        bool gaveUp = false;
    };

    /// @brief A loop that arrived, whole.
    struct Fetched {
        std::string id;
        LoopInfo info;
        std::vector<std::uint8_t> bytes;
    };

    Client();
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    /// @brief Joins, and keeps trying until @ref disconnect; replaces any session it already has.
    void connect(const Settings& settings);

    /// @brief Leaves, and stops trying.
    void disconnect();

    /// @brief Whether it is in a session right now.
    bool online() const;

    /// @brief Where joining has got to, and what is known of the session.
    Status status() const;

    /// @brief The server's clock, as near as this peer can tell: our clock plus the offset.
    double serverNow() const;

    /// @brief Says where this peer's transport is; ignored by the server unless this peer leads.
    /// @param at the server time @p tick is heard at - @ref serverNow is what it is measured on.
    void sendTempo(bool playing, double bpm, double tick, double at, int ppqn = 24, int beatsPerBar = 4);

    /// @brief The leader's tempo, when it has changed.
    /// @param[out] out the tempo, when true is returned.
    /// @param since the @ref Tempo::serial last seen.
    /// @return false when nothing newer than @p since has come.
    bool newTempo(Tempo& out, std::uint64_t since) const;

    /// @brief Every loop the session holds, newest first.
    std::vector<LoopInfo> loops() const;

    /// @brief Counts up whenever @ref loops would answer differently.
    std::uint64_t loopSerial() const;

    /// @brief Asks for a loop's bytes; it arrives at @ref takeFetched.
    /// @note Asking twice for one that is already on its way does nothing.
    void fetch(const std::string& id);

    /// @brief Takes a loop that has arrived whole, if one has.
    /// @param[out] out the loop and its bytes.
    /// @return false when none is waiting.
    bool takeFetched(Fetched& out);

    /// @brief Sends a loop to the session.
    /// @param flac the file; it is shared, not copied, and held until it is sent.
    /// @param what its bars, tempo and the rest; the id is worked out here from the bytes.
    void upload(std::shared_ptr<const std::vector<std::uint8_t>> flac, const LoopInfo& what);

private:
    void run();                                  ///< the thread: connect, hold, and again
    bool hold();                                 ///< one session, until it ends; true when asked to stop
    void fail(const std::string& why);

    /// @brief How the current login attempt is going, for the report if it fails. Worker thread only.
    struct Attempt {
        std::string host, address, user;   ///< what was asked for, and the address it reached
        std::uint16_t port = 0;
        std::string stage;                 ///< what it was doing
        std::string serverSaid, reason;    ///< the server's error, if any
        int rounds = 0;                    ///< the PBKDF2 rounds the challenge asked for
        double started = 0.0;
        bool loggedIn = false;
    } attempt;
    std::string lastFailure;               ///< what the last alert was about, so a retry does not repeat it

    class Impl;                                  ///< the socket and the buffers, kept out of this header
    std::unique_ptr<Impl> impl;

    /// @brief A loop handed to @ref upload and not yet picked up by the thread.
    struct Pending {
        std::shared_ptr<const std::vector<std::uint8_t>> bytes;
        LoopInfo info;
    };

    mutable std::mutex lock;
    Settings settings;
    Status state;
    Tempo tempo;
    std::vector<LoopInfo> known;
    std::uint64_t loopCount = 0;                 ///< counts up whenever @ref known changes
    std::string pendingTempo;                    ///< the next tempo to send, already as JSON
    bool hasPendingTempo = false;
    std::vector<std::string> asked;              ///< the loops wanted, until they arrive
    std::deque<Fetched> ready;                   ///< the loops that have arrived whole
    std::deque<Pending> waiting;                 ///< the loops to send, in the order they were given
    std::atomic<bool> wanted{false}, quit{false};
    std::atomic<std::uint64_t> generation{0};
    std::atomic<double> offset{0.0};
    std::thread worker;
};

}  // namespace telepathy
