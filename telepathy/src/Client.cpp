#include "telepathy/Client.hpp"

#include "telepathy/Auth.hpp"
#include "telepathy/Frame.hpp"

#include <asio.hpp>

#include "json.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <iterator>

using nlohmann::json;

namespace telepathy {
namespace {

double steadyNow()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/// @brief How much of a loop goes in one frame on the way up.
constexpr std::size_t pieceBytes = 64 * 1024;

/// @brief How long to wait for the server to answer a connection.
constexpr int connectSeconds = 4;

LoopInfo loopFromJson(const json& j)
{
    LoopInfo i;
    i.id = j.value("id", "");
    i.user = j.value("user", "");
    i.codec = j.value("codec", "flac");
    i.bytes = j.value("bytes", std::uint64_t{0});
    i.frames = j.value("frames", std::int64_t{0});
    i.rate = j.value("rate", audioRate);
    i.bpm = j.value("bpm", 120.0);
    i.bars = j.value("bars", 4);
    i.beatsPerBar = j.value("beatsPerBar", 4);
    i.tick = j.value("tick", 0.0);
    i.at = j.value("at", 0.0);
    return i;
}

}  // namespace

/// @brief The socket and what is in flight on it; none of it is touched off the worker thread.
class Client::Impl {
public:
    asio::io_context io;
    asio::ip::tcp::socket socket{io};
    std::vector<std::uint8_t> in, out;

    /// The read that is always outstanding, so an answer wakes the thread instead of waiting for it.
    std::array<std::uint8_t, 32 * 1024> buf{};
    asio::error_code readError;
    std::size_t readBytes = 0;
    bool reading = false;

    /// @brief Closes the socket and throws away whatever was still in flight on it.
    /// @note Without this a read left over from one connection could report itself during the next.
    void drop()
    {
        asio::error_code ec;
        socket.close(ec);
        io.restart();
        io.poll();          // the cancelled read reports now, against this connection, not the next
        reading = false;
        readBytes = 0;
        readError = {};
    }

    /// A loop on its way up.
    struct Upload {
        std::shared_ptr<const std::vector<std::uint8_t>> bytes;
        LoopInfo info;
        std::uint64_t sent = 0;
        bool offered = false, wanted = false;
    };
    std::deque<Upload> uploads;

    /// A loop on its way down.
    struct Fetch {
        std::string id;
        std::uint32_t request = 0;
        std::uint64_t want = 0;
        std::vector<std::uint8_t> got;
        bool asked = false;
    };
    std::deque<Fetch> fetches;
    std::deque<Fetched> arrived;
    std::uint32_t nextRequest = 1;

    /// The best roundtrip seen, and the offset that came with it.
    struct Reading {
        double rtt = 0.0, offset = 0.0;
    };
    std::deque<Reading> readings;

    void sayJson(const json& m) { appendJson(out, m.dump()); }
};

Client::Client() : impl(std::make_unique<Impl>()) { worker = std::thread([this] { run(); }); }

Client::~Client()
{
    quit = true;
    wanted = false;
    ++generation;
    if (worker.joinable()) worker.join();
}

void Client::connect(const Settings& s)
{
    {
        std::lock_guard<std::mutex> guard(lock);
        settings = s;
        const std::uint64_t alerts = state.alerts;   // an alert still to be shown stays to be shown
        state = Status{};
        state.alerts = alerts;
        state.state = State::connecting;
        lastFailure.clear();
    }
    wanted = true;
    ++generation;
}

void Client::disconnect()
{
    wanted = false;
    ++generation;
    std::lock_guard<std::mutex> guard(lock);
    const std::uint64_t alerts = state.alerts;
    state = Status{};
    state.alerts = alerts;
}

bool Client::online() const
{
    std::lock_guard<std::mutex> guard(lock);
    return state.state == State::online;
}

Client::Status Client::status() const
{
    std::lock_guard<std::mutex> guard(lock);
    return state;
}

double Client::serverNow() const { return steadyNow() + offset.load(); }

namespace {

/// @brief What to try, for a login that failed with @p why and the server's @p reason code.
std::string hintFor(const std::string& why, const std::string& reason, bool spoke)
{
    if (reason == "unknown-user") return "check the name: names are case-sensitive. The server's admin adds users with: telepathy adduser NAME";
    if (reason == "wrong-password") return "type the password again: a saved one may be out of date";
    if (reason == "refused") return "the user name or the password is wrong (this server does not say which)";
    if (reason == "no-user") return "fill in USER";
    if (reason == "version") return "this client and the server are different versions: update the older one";
    if (reason == "protocol") return "this client and that server do not speak the same protocol: update the older one";
    const auto has = [&why](const char* s) { return why.find(s) != std::string::npos; };
    if (has("cannot find")) return "the name does not resolve: try the server's IP address";
    if (has("refused")) return "nothing is listening on that port: is the server running, and is that its port?";
    if (has("no answer") || has("timed out") || has("unreachable"))
        return "the machine did not answer: a wrong address, the machine is off, or a firewall drops the port";
    if (!spoke) return "something took the connection but never spoke telepathy: an old server, or another program on that port";
    if (has("closed")) return "the server hung up without saying why: it may be an older build, or it was restarted";
    if (has("quiet")) return "the server stopped answering in the middle of the login";
    return "see the server's log (and its stats page) for its side of it";
}

}  // namespace

void Client::fail(const std::string& why)
{
    std::lock_guard<std::mutex> guard(lock);
    state.state = State::failed;
    state.message = why;
    state.peers.clear();
    state.leader = false;
    if (attempt.loggedIn) return;   // a session that ended is not a login that failed

    const bool spoke = attempt.rounds > 0 || !attempt.serverSaid.empty();
    char took[32];
    std::snprintf(took, sizeof took, "%.2f s", attempt.started > 0 ? steadyNow() - attempt.started : 0.0);
    std::string r = "REASON: " + why + "\n";
    if (!attempt.stage.empty()) r += "WHILE: " + attempt.stage + "\n";
    r += "SERVER: " + attempt.host + ":" + std::to_string(attempt.port);
    if (!attempt.address.empty()) r += " (" + attempt.address + ")";
    r += "\nUSER: " + (attempt.user.empty() ? std::string("(none)") : attempt.user) + "\n";
    if (!attempt.serverSaid.empty())
        r += "THE SERVER SAID: " + attempt.serverSaid + (attempt.reason.empty() ? "" : " [" + attempt.reason + "]") + "\n";
    else if (attempt.rounds == 0 && !attempt.address.empty())
        r += "THE SERVER SAID: nothing a telepathy server would say\n";
    if (attempt.rounds > 0) r += "LOGIN: PBKDF2-SHA256, " + std::to_string(attempt.rounds) + " rounds\n";
    r += "AFTER: " + std::string(took) + "\n";
    r += "TRY: " + hintFor(why, attempt.reason, spoke);

    // a refusal is final: the server would only say the same again, so it stops asking
    static const char* const final[] = {"unknown-user", "wrong-password", "refused", "no-user", "version", "protocol"};
    state.gaveUp = std::find(std::begin(final), std::end(final), attempt.reason) != std::end(final);
    if (state.gaveUp) {
        wanted = false;
        r += "\nIT HAS STOPPED TRYING: change the settings and join again";
    }
    state.report = r;
    state.reason = attempt.reason;
    const std::string key = why + "|" + attempt.reason;
    if (key != lastFailure || state.gaveUp) {
        lastFailure = key;
        ++state.alerts;
    }
}

void Client::sendTempo(bool playing, double bpm, double tick, double at, int ppqn, int beatsPerBar)
{
    std::lock_guard<std::mutex> guard(lock);
    if (state.state != State::online) return;
    pendingTempo = json{{"t", name(Message::tempo)}, {"playing", playing}, {"bpm", bpm}, {"tick", tick},
                        {"at", at}, {"ppqn", ppqn}, {"beatsPerBar", beatsPerBar}}
                       .dump();
    hasPendingTempo = true;
}

bool Client::newTempo(Tempo& out, std::uint64_t since) const
{
    std::lock_guard<std::mutex> guard(lock);
    if (tempo.serial == since) return false;
    out = tempo;
    return true;
}

std::vector<LoopInfo> Client::loops() const
{
    std::lock_guard<std::mutex> guard(lock);
    return known;
}

std::uint64_t Client::loopSerial() const
{
    std::lock_guard<std::mutex> guard(lock);
    return loopCount;
}

void Client::fetch(const std::string& id)
{
    std::lock_guard<std::mutex> guard(lock);
    if (id.size() != 64) return;
    if (std::find(asked.begin(), asked.end(), id) != asked.end()) return;   // already on its way
    asked.push_back(id);
}

bool Client::takeFetched(Fetched& out)
{
    std::lock_guard<std::mutex> guard(lock);
    if (ready.empty()) return false;
    out = std::move(ready.front());
    ready.pop_front();
    return true;
}

void Client::upload(std::shared_ptr<const std::vector<std::uint8_t>> flac, const LoopInfo& what)
{
    if (!flac || flac->empty()) return;
    LoopInfo info = what;
    info.bytes = flac->size();
    info.id = auth::contentId(std::string(reinterpret_cast<const char*>(flac->data()), flac->size()));
    std::lock_guard<std::mutex> guard(lock);
    waiting.push_back({std::move(flac), info});
}

void Client::run()
{
    while (!quit) {
        if (!wanted) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        if (hold()) continue;   // asked to stop or to go somewhere else: round again at once
        const std::uint64_t gen = generation.load();
        for (int i = 0; i < 30 && !quit && wanted && generation.load() == gen; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

bool Client::hold()
{
    const std::uint64_t gen = generation.load();
    Settings s;
    {
        std::lock_guard<std::mutex> guard(lock);
        s = settings;
        state.state = State::connecting;
        state.message.clear();
    }
    Impl& m = *impl;
    m.in.clear();
    m.out.clear();
    m.uploads.clear();
    m.fetches.clear();
    m.readings.clear();
    attempt = Attempt{};
    attempt.host = s.host;
    attempt.port = s.port;
    attempt.user = s.user;
    attempt.started = steadyNow();
    attempt.stage = "looking up " + s.host;

    if (s.host.empty()) {
        fail("no server set");
        return false;
    }

    // connect, giving up after a few seconds rather than whenever the system would
    asio::error_code ec = asio::error::would_block;
    try {
        asio::ip::tcp::resolver resolver(m.io);
        const auto found = resolver.resolve(s.host, std::to_string(s.port));
        if (!found.empty()) attempt.address = found.begin()->endpoint().address().to_string();
        attempt.stage = "connecting to " + (attempt.address.empty() ? s.host : attempt.address) + " port " + std::to_string(s.port);
        m.socket = asio::ip::tcp::socket(m.io);
        asio::async_connect(m.socket, found, [&ec](const asio::error_code& e, const asio::ip::tcp::endpoint&) { ec = e; });
        m.io.restart();
        m.io.run_for(std::chrono::seconds(connectSeconds));
    } catch (const std::exception& e) {
        fail(std::string("cannot find ") + s.host + ": " + e.what());
        m.drop();
        return false;
    }
    if (ec) {
        fail(ec == asio::error::would_block ? "no answer from " + s.host : ec.message());
        m.drop();   // the connect may still be pending: it is cancelled here, while ec is still alive
        return false;
    }
    m.socket.non_blocking(true, ec);
    m.socket.set_option(asio::ip::tcp::no_delay(true), ec);

    {
        std::lock_guard<std::mutex> guard(lock);
        state.state = State::loggingIn;
    }
    attempt.stage = "waiting for the server's challenge";

    bool loggedIn = false;
    std::string nonce;
    double lastPing = 0.0, lastHeard = steadyNow();
    int pings = 0;

    const auto handle = [&](const json& msg) -> bool {
        Message t{};
        if (!msg.is_object() || !parse(msg.value("t", "").c_str(), t)) return true;
        switch (t) {
        case Message::challenge: {
            nonce = auth::unhex(msg.value("nonce", ""));
            const int rounds = msg.value("iterations", defaultIterations);
            attempt.rounds = rounds;
            attempt.stage = "waiting for the server to let " + s.user + " in";
            const std::string key = auth::deriveKey(s.password, s.user, rounds);
            m.sayJson(json{{"t", name(Message::hello)}, {"user", s.user}, {"proof", auth::proof(key, nonce)},
                           {"client", "telepathy"}, {"version", msg.value("version", version)}});
            break;
        }
        case Message::welcome: {
            loggedIn = true;
            attempt.loggedIn = true;
            std::lock_guard<std::mutex> guard(lock);
            state.state = State::online;
            state.you = msg.value("you", s.user);
            state.leader = msg.value("leader", false);
            state.message = state.leader ? "online, leading" : "online";
            state.peers.clear();
            if (msg.contains("peers") && msg["peers"].is_array())
                for (const auto& p : msg["peers"]) state.peers.push_back({p.value("user", ""), p.value("leader", false)});
            break;
        }
        case Message::peers: {
            std::lock_guard<std::mutex> guard(lock);
            state.peers.clear();
            if (msg.contains("peers") && msg["peers"].is_array())
                for (const auto& p : msg["peers"]) state.peers.push_back({p.value("user", ""), p.value("leader", false)});
            for (const Peer& p : state.peers)
                if (p.user == state.you) state.leader = p.leader;
            break;
        }
        case Message::pong: {
            const double t3 = steadyNow(), t0 = msg.value("c", t3);
            const double r = msg.value("r", 0.0), sent = msg.value("s", 0.0);
            // the server's own delay comes out of the roundtrip, and the offset is the average of
            // what each leg says it is
            const double rtt = (t3 - t0) - (sent - r);
            const double off = ((r - t0) + (sent - t3)) * 0.5;
            m.readings.push_back({rtt, off});
            if (m.readings.size() > 8) m.readings.pop_front();
            const Impl::Reading best = *std::min_element(m.readings.begin(), m.readings.end(),
                                                         [](const Impl::Reading& a, const Impl::Reading& b) { return a.rtt < b.rtt; });
            offset.store(best.offset);
            std::lock_guard<std::mutex> guard(lock);
            state.rttMs = best.rtt * 1000.0;
            state.offsetMs = best.offset * 1000.0;
            break;
        }
        case Message::tempo: {
            std::lock_guard<std::mutex> guard(lock);
            tempo.playing = msg.value("playing", false);
            tempo.bpm = msg.value("bpm", 120.0);
            tempo.tick = msg.value("tick", 0.0);
            tempo.at = msg.value("at", 0.0);
            tempo.ppqn = msg.value("ppqn", 24);
            tempo.beatsPerBar = msg.value("beatsPerBar", 4);
            ++tempo.serial;
            break;
        }
        case Message::loops: {
            std::lock_guard<std::mutex> guard(lock);
            known.clear();
            if (msg.contains("loops") && msg["loops"].is_array())
                for (const auto& l : msg["loops"]) known.push_back(loopFromJson(l));
            ++loopCount;
            break;
        }
        case Message::loop: {
            const LoopInfo info = loopFromJson(msg);
            std::lock_guard<std::mutex> guard(lock);
            const auto at = std::find_if(known.begin(), known.end(), [&](const LoopInfo& i) { return i.id == info.id; });
            if (at == known.end()) known.insert(known.begin(), info);
            else *at = info;
            ++loopCount;
            break;
        }
        case Message::want: {
            if (m.uploads.empty()) break;
            Impl::Upload& u = m.uploads.front();
            if (u.info.id != msg.value("id", "")) break;
            u.wanted = true;
            u.sent = msg.value("offset", std::uint64_t{0});
            break;
        }
        case Message::have: {
            if (!m.uploads.empty() && m.uploads.front().info.id == msg.value("id", "")) m.uploads.pop_front();
            std::lock_guard<std::mutex> guard(lock);
            state.uploadSent = state.uploadTotal = 0;
            break;
        }
        case Message::blob: {
            if (m.fetches.empty()) break;
            Impl::Fetch& f = m.fetches.front();
            if (f.request != msg.value("request", std::uint32_t{0})) break;
            f.want = msg.value("bytes", std::uint64_t{0});
            f.got.clear();
            f.got.reserve(static_cast<std::size_t>(f.want));
            std::lock_guard<std::mutex> guard(lock);
            state.fetchGot = 0;
            state.fetchTotal = f.want;
            break;
        }
        case Message::end: {
            if (m.fetches.empty()) break;
            Impl::Fetch& f = m.fetches.front();
            if (f.request != msg.value("request", std::uint32_t{0})) break;
            Fetched done;
            done.id = f.id;
            done.bytes = std::move(f.got);
            {
                std::lock_guard<std::mutex> guard(lock);
                const auto at = std::find_if(known.begin(), known.end(), [&](const LoopInfo& i) { return i.id == done.id; });
                if (at != known.end()) done.info = *at;
                // only a loop whose bytes are the ones its id names is handed on
                if (auth::contentId(std::string(reinterpret_cast<const char*>(done.bytes.data()), done.bytes.size())) == done.id)
                    ready.push_back(std::move(done));
                else state.message = "a loop came back wrong and was dropped";
                asked.erase(std::remove(asked.begin(), asked.end(), f.id), asked.end());
                state.fetchGot = state.fetchTotal = 0;
            }
            m.fetches.pop_front();
            break;
        }
        case Message::error: {
            const std::string said = msg.value("message", "error");
            if (!loggedIn) {   // the server's last word: why it will not let us in
                attempt.serverSaid = said;
                attempt.reason = msg.value("reason", "");
                fail(said);
                return false;
            }
            std::lock_guard<std::mutex> guard(lock);
            state.message = said;
            break;
        }
        default: break;
        }
        return true;
    };

    while (!quit && wanted && generation.load() == gen) {
        const double now = steadyNow();
        if (loggedIn && now - lastPing > (pings < 8 ? 0.25 : 1.0)) {   // the clock, quickly at first
            m.sayJson(json{{"t", name(Message::ping)}, {"c", now}});
            lastPing = now;
            ++pings;
        }
        if (now - lastHeard > 10.0) {
            fail("the server went quiet");
            m.drop();
            return false;
        }

        if (loggedIn) {
            // what this peer wants to say, in the order it matters: the transport, then a fetch,
            // then a piece of whatever is going up
            std::string say;
            std::vector<std::string> wantFetch;
            std::deque<Impl::Upload> taken;
            {
                std::lock_guard<std::mutex> guard(lock);
                if (hasPendingTempo) {
                    say = std::move(pendingTempo);
                    hasPendingTempo = false;
                }
                for (const std::string& id : asked) {
                    const bool going = std::any_of(m.fetches.begin(), m.fetches.end(),
                                                   [&](const Impl::Fetch& f) { return f.id == id; });
                    if (!going) wantFetch.push_back(id);
                }
                while (!waiting.empty()) {
                    taken.push_back({waiting.front().bytes, waiting.front().info});
                    waiting.pop_front();
                }
            }
            if (!say.empty()) appendJson(m.out, say);
            for (const std::string& id : wantFetch) {
                Impl::Fetch f;
                f.id = id;
                f.request = m.nextRequest++;
                m.fetches.push_back(f);
            }
            for (Impl::Upload& u : taken) m.uploads.push_back(std::move(u));

            for (Impl::Fetch& f : m.fetches)
                if (!f.asked) {
                    f.asked = true;
                    m.sayJson(json{{"t", name(Message::fetch)}, {"id", f.id}, {"offset", 0}, {"request", f.request}});
                }

            if (!m.uploads.empty() && m.out.size() < pieceBytes) {
                Impl::Upload& u = m.uploads.front();
                if (!u.offered) {
                    u.offered = true;
                    m.sayJson(json{{"t", name(Message::offer)},
                                   {"id", u.info.id},
                                   {"bytes", u.info.bytes},
                                   {"meta", json{{"codec", u.info.codec}, {"frames", u.info.frames}, {"rate", u.info.rate},
                                                 {"bpm", u.info.bpm}, {"bars", u.info.bars},
                                                 {"beatsPerBar", u.info.beatsPerBar}, {"tick", u.info.tick}}}});
                } else if (u.wanted) {
                    const std::size_t left = u.bytes->size() - static_cast<std::size_t>(u.sent);
                    const std::size_t n = std::min(pieceBytes, left);
                    if (n) {
                        appendBlob(m.out, 0, u.bytes->data() + u.sent, n);
                        u.sent += n;
                    }
                    {
                        std::lock_guard<std::mutex> guard(lock);
                        state.uploadSent = u.sent;
                        state.uploadTotal = u.info.bytes;
                    }
                    if (u.sent >= u.bytes->size()) {
                        m.sayJson(json{{"t", name(Message::done)}, {"id", u.info.id}});
                        m.uploads.pop_front();
                        std::lock_guard<std::mutex> guard(lock);
                        state.uploadSent = state.uploadTotal = 0;
                    }
                }
            }
        }

        // send what is queued, as much as the socket will take
        while (!m.out.empty()) {
            const std::size_t wrote = m.socket.write_some(asio::buffer(m.out), ec);
            if (ec == asio::error::would_block || ec == asio::error::try_again) break;
            if (ec) {
                fail(ec.message());
                m.drop();
                return false;
            }
            m.out.erase(m.out.begin(), m.out.begin() + static_cast<std::ptrdiff_t>(wrote));
        }

        // Wait on the socket, not on the clock. A sleep here would hold an answer until the next
        // time round, and on Windows the shortest sleep is about 15 ms - long enough to spoil the
        // roundtrip the clock offset is worked out from. An outstanding read wakes the moment
        // something arrives, and the timeout only decides how soon we look at our own work again.
        if (!m.reading) {
            m.reading = true;
            m.socket.async_read_some(asio::buffer(m.buf), [&m](const asio::error_code& e, std::size_t n) {
                m.readError = e;
                m.readBytes = n;
                m.reading = false;
            });
        }
        m.io.restart();
        m.io.run_for(std::chrono::milliseconds(4));
        if (!m.reading) {   // the read finished: either bytes, or the end of the connection
            if (m.readError || m.readBytes == 0) {
                fail(m.readError == asio::error::eof || m.readBytes == 0 ? "the server closed the connection"
                                                                        : m.readError.message());
                m.drop();
                return false;
            }
            lastHeard = steadyNow();
            m.in.insert(m.in.end(), m.buf.data(), m.buf.data() + m.readBytes);
            m.readBytes = 0;
        }

        Frame f;
        std::string why;
        while (take(m.in, f, why)) {
            if (f.kind == Kind::json) {
                if (!handle(json::parse(f.text(), nullptr, false))) {
                    m.drop();
                    return false;
                }
            } else if (f.kind == Kind::blob) {
                Blob b;
                if (readBlob(f.payload, b) && !m.fetches.empty() && m.fetches.front().request == b.request) {
                    Impl::Fetch& into = m.fetches.front();
                    into.got.insert(into.got.end(), b.data, b.data + b.bytes);
                    std::lock_guard<std::mutex> guard(lock);
                    state.fetchGot = into.got.size();
                }
            }
            // Kind::audio: nothing listens for it yet
        }
        if (!why.empty()) {
            fail(why);
            m.drop();
            return false;
        }
    }

    m.drop();
    return true;
}

}  // namespace telepathy
