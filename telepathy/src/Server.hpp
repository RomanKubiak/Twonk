#pragma once

#include "telepathy/Frame.hpp"
#include "telepathy/LoopStore.hpp"
#include "telepathy/Protocol.hpp"

#include <asio.hpp>

#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

/// @file Server.hpp
/// @brief The session server: who is in, who leads, and the loops they pass round.
namespace telepathy {

class Server;

/// @brief One connected peer, from the socket to the user behind it.
///
/// Everything happens on the one io_context thread, so the peer list and the store's index need no
/// locking between sessions. A session has a reader and a writer running as coroutines: the reader
/// takes frames apart and acts on them, the writer drains @ref outbox and sleeps on @ref ready when
/// there is nothing to send.
class Session : public std::enable_shared_from_this<Session> {
public:
    Session(Server& server, asio::ip::tcp::socket socket);

    /// @brief Runs the session to its end: the login, then frame after frame.
    asio::awaitable<void> run();

    /// @brief Queues a control message for this peer.
    void send(const std::string& json);

    /// @brief Queues a piece of a loop for this peer.
    void sendBlob(std::uint32_t request, const void* data, std::size_t bytes);

    /// @brief Who this is, once they are logged in; empty before that.
    const std::string& user() const { return who; }

    /// @brief What the stats page shows of one peer.
    struct Traffic {
        std::string from;              ///< the address it connected from
        double since = 0;              ///< when it connected, seconds on the wall clock
        double heard = 0;              ///< when it last sent anything, on @ref Server::now
        std::uint64_t bytesIn = 0, bytesOut = 0, framesIn = 0, framesOut = 0;
    };
    const Traffic& traffic() const { return seen; }
    /// @brief Frames waiting to go out to this peer: a slow link shows here first.
    std::size_t queued() const { return outbox.size(); }
    /// @brief How far the loop this peer is sending has got, 0..1; -1 when none is on its way.
    double uploading() const;

    /// @brief Stops the session and closes its socket.
    void close();

private:
    /// @brief Answers the challenge or fails; false means say no more and go.
    asio::awaitable<bool> login();
    /// @brief Tells the peer why it is not let in, in @ref Message::error, and logs it.
    /// @param reason a short code a client can act on: protocol, version, no-user, unknown-user,
    ///        wrong-password, or refused when the server keeps the detail to itself.
    void refuse(const std::string& reason, const std::string& message);
    /// @brief Reads one frame, growing @ref incoming until a whole one is there.
    asio::awaitable<bool> nextFrame(Frame& out);
    /// @brief Acts on one control message.
    asio::awaitable<void> onJson(const std::string& text);
    /// @brief Takes a piece of a loop being uploaded.
    void onBlob(const Frame& f);
    /// @brief Sends the bytes of a fetched loop, a piece at a time.
    asio::awaitable<void> feedFetch(std::string id, std::uint32_t request, std::uint64_t offset);
    /// @brief Drains @ref outbox, and closes the socket once the last frame is out.
    /// @note Nothing else closes it, so a peer always hears why it was refused before it is let go.
    asio::awaitable<void> write();

    Server& server;
    asio::ip::tcp::socket socket;
    asio::steady_timer ready;        ///< the writer waits on this when there is nothing to send
    std::string who;                 ///< the user, once logged in
    std::vector<std::uint8_t> incoming;
    std::deque<std::vector<std::uint8_t>> outbox;
    bool open = true;   ///< false once nothing more will be queued; the writer then drains and closes
    Traffic seen;

    /// @brief The loop this peer is sending, between its offer and its done.
    struct Incoming {
        LoopInfo info;
        std::uint64_t got = 0;
    };
    std::unique_ptr<Incoming> arriving;
};

/// @brief The server: it accepts, it keeps the peer list, and it owns the loops.
class Server {
public:
    /// @brief What it is told to be, from the config file.
    struct Config {
        std::string listen = "0.0.0.0";
        std::uint16_t port = defaultPort;
        std::filesystem::path storage;
        int iterations = defaultIterations;
        std::map<std::string, std::string> users;   ///< name -> the key hex @ref auth::deriveKey made
        std::uint32_t chunkBytes = 64 * 1024;       ///< how much of a loop goes in one blob frame
        int webPort = defaultPort + 1;              ///< the stats page, on the same address; 0: none
        /// @brief Whether a refused login is told exactly why (no such user, wrong password, wrong
        ///        protocol). Off, both credential cases read "wrong user name or password".
        bool explain = true;
    };

    /// @brief Everything counted since the server started, for the stats page.
    struct Counters {
        std::uint64_t connections = 0, logins = 0, refused = 0;
        std::uint64_t bytesIn = 0, bytesOut = 0, framesIn = 0, framesOut = 0;
        std::uint64_t loopsStored = 0, bytesStored = 0, fetches = 0;
    };
    Counters counters;

    Server(asio::io_context& io, Config config, LoopStore& store);

    /// @brief Accepts peers until the context stops.
    asio::awaitable<void> accept();

    /// @brief Serves the stats page and its JSON on @ref Config::webPort until the context stops.
    /// @note Web.cpp: plain HTTP/1.0, one request per connection, nothing that changes anything.
    asio::awaitable<void> web();
    /// @brief Takes a sample of the process, the traffic and the store once a second.
    asio::awaitable<void> sample();
    /// @brief The numbers the stats page draws, as JSON.
    std::string stats() const;

    /// @brief Seconds on the server's own clock: what every time in the protocol is measured on.
    static double now();

    /// @brief Prints a line, timestamped, to stdout.
    void log(const std::string& line) const;

    const Config& settings() const { return config; }
    LoopStore& loops() { return store; }

    /// @brief Adds a logged-in peer and tells everyone the new list.
    void joined(const std::shared_ptr<Session>& s);
    /// @brief Drops a peer and tells everyone; hands the lead on when it was theirs.
    void left(const Session* s);
    /// @brief The peer who leads the tempo: the one who has been in longest.
    Session* leader() const;
    /// @brief Sends @p json to everyone but @p except (nullptr: everyone).
    void toAll(const std::string& json, const Session* except = nullptr);
    /// @brief The peers, as @ref Message::welcome and @ref Message::peers describe them.
    std::string peerList() const;
    /// @brief The leader's last tempo, to catch a joiner up; empty when there has been none.
    const std::string& lastTempo() const { return tempo; }
    void setTempo(std::string json) { tempo = std::move(json); }
    void forgetTempo() { tempo.clear(); }

private:
    asio::io_context& io;
    Config config;
    LoopStore& store;
    std::vector<std::shared_ptr<Session>> peers;   ///< logged in, longest first
    std::string tempo;                             ///< the leader's last word on the transport

    /// @brief One second's sample, for the page's graphs.
    struct Sample {
        double at = 0, cpu = 0, rss = 0, in = 0, out = 0, lag = 0;   ///< %, bytes, bytes/s, ms
        int peers = 0;
    };
    std::deque<Sample> history;                    ///< the last few minutes, oldest first
    /// @brief What the store's folder holds, counted every few seconds rather than per request.
    struct Disk {
        std::uint64_t used = 0, files = 0, loops = 0, partial = 0;
        std::uint64_t capacity = 0, free = 0, available = 0;
    } disk;
    mutable std::deque<std::string> recent;        ///< the last lines @ref log printed
    double startedAt = now();                      ///< on @ref now
    double startedWall = 0;                        ///< the same moment on the wall clock
};

}  // namespace telepathy
