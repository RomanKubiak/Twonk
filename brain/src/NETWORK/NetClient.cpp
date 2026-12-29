#include "NetClient.hpp"

#include "CORE/Sha256.hpp"
#include "json.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <iterator>

#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

/// @file NetClient.cpp
/// @brief The socket thread: login, clock, uploads.

using nlohmann::json;

namespace {
double steadyNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::chrono::steady_clock::time_point steadyAt(double s)
{
    return std::chrono::steady_clock::time_point(std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(s)));
}
constexpr std::size_t chunkBytes = 64 * 1024;

// the telepathy protocol, as telepathy/include/telepathy/Protocol.hpp has it
constexpr int protocolVersion = 1;
constexpr std::size_t headerBytes = 5;
constexpr std::uint32_t maxPayload = 16u << 20;
constexpr char kindJson = 'J', kindBlob = 'B', kindAudio = 'A';
constexpr int ppqn = 24;   ///< the brain's transport ticks; a peer on another count is scaled to it

/// @brief Appends a frame of @p kind to @p out.
void frame(std::string& out, char kind, const void* data, std::size_t bytes)
{
    const auto n = static_cast<std::uint32_t>(bytes);
    const char head[headerBytes] = {kind, static_cast<char>(n & 0xff), static_cast<char>((n >> 8) & 0xff),
                                    static_cast<char>((n >> 16) & 0xff), static_cast<char>((n >> 24) & 0xff)};
    out.append(head, headerBytes);
    out.append(static_cast<const char*>(data), bytes);
}
void frameJson(std::string& out, const json& j)
{
    const std::string text = j.dump();
    frame(out, kindJson, text.data(), text.size());
}
/// @brief A blob frame: the request number (0 for an upload), then the bytes.
void frameBlob(std::string& out, const std::uint8_t* data, std::size_t bytes)
{
    const auto n = static_cast<std::uint32_t>(bytes + 4);
    const char head[headerBytes + 4] = {kindBlob, static_cast<char>(n & 0xff), static_cast<char>((n >> 8) & 0xff),
                                        static_cast<char>((n >> 16) & 0xff), static_cast<char>((n >> 24) & 0xff), 0, 0, 0, 0};
    out.append(head, sizeof head);
    out.append(reinterpret_cast<const char*>(data), bytes);
}

/// @brief What to try, for a login that failed with @p why and the server's @p reason code.
std::string hintFor(const std::string& why, const std::string& reason, bool spoke)
{
    if (reason == "unknown-user") return "check the name: names are case-sensitive. The server's admin adds users with: telepathy adduser NAME";
    if (reason == "wrong-password") return "type the password again";
    if (reason == "refused") return "the user name or the password is wrong (this server does not say which)";
    if (reason == "no-user") return "set USER";
    if (reason == "version") return "the core and the server are different versions: update the older one";
    if (reason == "protocol") return "the core and that server do not speak the same protocol: update the older one";
    const auto has = [&why](const char* s) { return why.find(s) != std::string::npos; };
    if (has("cannot find")) return "the name does not resolve: try the server's IP address";
    if (has("refused")) return "nothing is listening on that port: is the server running, and is that its port?";
    if (has("no answer") || has("timed out") || has("unreachable"))
        return "the machine did not answer: a wrong address, the machine is off, or a firewall drops the port";
    if (has("no server set")) return "set ADDRESS";
    if (!spoke) return "something took the connection but never spoke telepathy: an old server, or another program on that port";
    if (has("closed")) return "the server hung up without saying why: it may be an older build, or it was restarted";
    if (has("quiet")) return "the server stopped answering in the middle of the login";
    return "see the server's log (and its stats page, on the next port up) for its side of it";
}

/// @brief A TCP connection to @p host:@p port within @p seconds, non-blocking after. -1: none.
int dial(const std::string& host, int port, double seconds, std::string& why)
{
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    const int e = getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found);
    if (e != 0 || !found) { why = std::string("cannot find ") + host + ": " + gai_strerror(e); return -1; }
    int fd = -1;
    for (addrinfo* a = found; a; a = a->ai_next) {
        fd = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0) continue;
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
        if (::connect(fd, a->ai_addr, a->ai_addrlen) == 0) break;
        if (errno == EINPROGRESS) {
            pollfd p{fd, POLLOUT, 0};
            int err = 0;
            socklen_t len = sizeof err;
            if (poll(&p, 1, static_cast<int>(seconds * 1000)) == 1 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) break;
            why = err ? std::strerror(err) : "no answer";
        } else {
            why = std::strerror(errno);
        }
        ::close(fd);
        fd = -1;
    }
    freeaddrinfo(found);
    if (fd >= 0) {
        int one = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);   // the sync's small lines go at once
    }
    return fd;
}
}  // namespace

NetClient::NetClient() { worker = std::thread([this] { run(); }); }

NetClient::~NetClient()
{
    quit = true;
    wanted = false;
    if (worker.joinable()) worker.join();
}

void NetClient::connect(const Settings& s)
{
    {
        std::lock_guard<std::mutex> guard(lock);
        settings = s;
        const std::uint64_t alerts = state.alerts;   // an alert not yet shown stays to be shown
        state = Status{};
        state.alerts = alerts;
        state.state = State::connecting;
        lastFailure.clear();
    }
    wanted = true;
    ++generation;
}

void NetClient::disconnect()
{
    wanted = false;
    ++generation;
    std::lock_guard<std::mutex> guard(lock);
    const std::uint64_t alerts = state.alerts;
    state = Status{};
    state.alerts = alerts;
}

NetClient::Status NetClient::status() const
{
    std::lock_guard<std::mutex> guard(lock);
    return state;
}

void NetClient::sendText(const std::string& text)
{
    std::lock_guard<std::mutex> guard(lock);
    if (state.state != State::online) return;
    if (outbox.size() > 256) outbox.pop_front();
    outbox.push_back(text);
}

double NetClient::serverNow() const { return steadyNow() + offset.load(); }

bool NetClient::nextMessage(std::string& text)
{
    std::lock_guard<std::mutex> guard(lock);
    if (inbox.empty()) return false;
    text = std::move(inbox.front());
    inbox.pop_front();
    return true;
}

void NetClient::sendLine(bool playing, double bpm, double tick, std::chrono::steady_clock::time_point heardAt)
{
    const double at = std::chrono::duration<double>(heardAt.time_since_epoch()).count() + offset.load();
    sendText(json{{"t", "tempo"}, {"playing", playing}, {"bpm", bpm}, {"tick", tick}, {"at", at},
                  {"ppqn", ppqn}, {"beatsPerBar", 4}}.dump());
}

bool NetClient::newLine(Line& out, std::uint64_t serial) const
{
    std::lock_guard<std::mutex> guard(lock);
    if (line.serial == serial) return false;
    out = line;
    return true;
}

void NetClient::upload(std::shared_ptr<const std::vector<std::uint8_t>> flac, const std::string& name, const std::string& meta)
{
    if (!flac || flac->empty()) return;
    Upload u;
    // the loop's name is the hash of its bytes, so the same bars sent twice are stored once
    u.id = sha256::hex(sha256::hash(std::string(reinterpret_cast<const char*>(flac->data()), flac->size())));
    u.data = std::move(flac);
    u.name = name;
    u.meta = meta;
    std::lock_guard<std::mutex> guard(lock);
    uploads.push_back(std::move(u));
}

void NetClient::fail(const std::string& why)
{
    std::lock_guard<std::mutex> guard(lock);
    state.state = State::failed;
    state.message = why;
    state.users.clear();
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

    // a refusal is final: the server would only say the same again
    static const char* const final[] = {"unknown-user", "wrong-password", "refused", "no-user", "version", "protocol"};
    state.gaveUp = std::find_if(std::begin(final), std::end(final), [this](const char* f) { return attempt.reason == f; }) != std::end(final);
    if (state.gaveUp) {
        wanted = false;
        r += "\nSTOPPED TRYING: change the settings and connect again";
    }
    state.report = r;
    state.reason = attempt.reason;
    const std::string key = why + "|" + attempt.reason;
    if (key != lastFailure || state.gaveUp) {
        lastFailure = key;
        ++state.alerts;
    }
}

void NetClient::run()
{
    while (!quit) {
        if (!wanted) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); continue; }
        Settings s;
        {
            std::lock_guard<std::mutex> guard(lock);
            s = settings;
            state.state = State::connecting;
        }
        attempt = Attempt{};
        attempt.host = s.host;
        attempt.port = s.port;
        attempt.user = s.user;
        attempt.started = steadyNow();
        attempt.stage = "connecting to " + s.host + " port " + std::to_string(s.port);
        std::string why;
        const int fd = s.host.empty() ? -1 : dial(s.host, s.port, 4.0, why);
        if (fd >= 0) {
            std::string address;
            sockaddr_storage peer{};
            socklen_t len = sizeof peer;
            char text[NI_MAXHOST] = "";
            if (getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &len) == 0 &&
                getnameinfo(reinterpret_cast<sockaddr*>(&peer), len, text, sizeof text, nullptr, 0, NI_NUMERICHOST) == 0)
                address = text;
            const bool clean = session(fd, address);
            ::close(fd);
            if (clean) continue;   // asked to stop or change: at once
        } else {
            fail(s.host.empty() ? "no server set" : why);
        }
        {   // what it was in the middle of goes again on the next connection, from the start
            std::lock_guard<std::mutex> guard(lock);
            for (Upload& u : uploads) { u.sent = 0; u.offered = u.wanted = false; }
            outbox.clear();
            state.leader = false;
            state.uploadSent = state.uploadTotal = 0;
        }
        const std::uint64_t gen = generation.load();
        for (int i = 0; i < 30 && !quit && wanted && generation.load() == gen; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

bool NetClient::session(int fd, const std::string& address)
{
    const std::uint64_t gen = generation.load();
    Settings s;
    {
        std::lock_guard<std::mutex> guard(lock);
        s = settings;
        state.state = State::loggingIn;
        samples.clear();
    }
    attempt.address = address;
    attempt.stage = "waiting for the server's challenge";
    std::string in, out;
    double lastPing = 0.0, lastHeard = steadyNow();
    int pings = 0;
    bool loggedIn = false;
    const auto quitWith = [&](const std::string& why) {
        fail(why);
        return false;
    };
    // the peers, as welcome and peers list them: who is in, and who leads
    const auto readPeers = [&](const json& list, bool fromWelcome, bool welcomeLeads) {
        std::lock_guard<std::mutex> guard(lock);
        state.users.clear();
        state.leaderName.clear();
        bool mine = false;
        if (list.is_array())
            for (const auto& p : list) {
                if (!p.is_object()) continue;
                const std::string u = p.value("user", "");
                state.users.push_back(u);
                if (p.value("leader", false)) {
                    state.leaderName = u;
                    mine = u == s.user;
                }
            }
        state.leader = fromWelcome ? welcomeLeads : mine;
    };
    const auto handle = [&](const json& m) -> bool {
        const std::string t = m.value("t", "");
        if (t == "challenge") {
            const std::string nonce = sha256::unhex(m.value("nonce", ""));
            attempt.rounds = std::clamp(m.value("iterations", 200000), 1, 10000000);
            attempt.stage = "waiting for the server to let " + s.user + " in";
            const sha256::Digest key = sha256::pbkdf2(s.password, "telepathy:" + s.user, attempt.rounds);
            const sha256::Digest proof = sha256::hmac(std::string(reinterpret_cast<const char*>(key.data()), key.size()), nonce);
            frameJson(out, json{{"t", "hello"}, {"user", s.user}, {"proof", sha256::hex(proof)}, {"client", "twonk"},
                                {"version", protocolVersion}});
            lastHeard = steadyNow();   // the PBKDF2 above is ours, not the server going quiet
        } else if (t == "welcome") {
            loggedIn = true;
            attempt.loggedIn = true;
            readPeers(m.contains("peers") ? m["peers"] : json(), true, m.value("leader", false));
            std::lock_guard<std::mutex> guard(lock);
            state.state = State::online;
            state.message = state.leader ? "online: leading the sync" : "online: following " + state.leaderName;
        } else if (t == "peers") {
            readPeers(m.contains("peers") ? m["peers"] : json(), false, false);
        } else if (t == "pong") {
            const double t3 = steadyNow(), t0 = m.value("c", t3), r = m.value("r", 0.0), sent = m.value("s", 0.0);
            std::lock_guard<std::mutex> guard(lock);
            // the server's own delay comes out of the round trip; the offset is what each leg says
            samples.push_back({(t3 - t0) - (sent - r), ((r - t0) + (sent - t3)) * 0.5});
            if (samples.size() > 8) samples.pop_front();
            const Sample best = *std::min_element(samples.begin(), samples.end(), [](const Sample& a, const Sample& b) { return a.rtt < b.rtt; });
            offset.store(best.offset);
            state.rttMs = best.rtt * 1000.0;
            state.offsetMs = best.offset * 1000.0;
        } else if (t == "tempo") {
            const int theirs = std::max(1, m.value("ppqn", ppqn));
            std::lock_guard<std::mutex> guard(lock);
            line.playing = m.value("playing", false);
            line.bpm = m.value("bpm", 120.0);
            line.tick = m.value("tick", 0.0) * ppqn / theirs;
            line.at = steadyAt(m.value("at", 0.0) - offset.load());
            ++line.serial;
        } else if (t == "want" || t == "have") {
            std::lock_guard<std::mutex> guard(lock);
            if (uploads.empty() || uploads.front().id != m.value("id", "")) return true;
            Upload& u = uploads.front();
            if (t == "have") {   // those bytes are there already: nothing to send
                state.lastStored = u.id.substr(0, 12);
                state.message = "already on the server: " + state.lastStored;
                state.uploadSent = state.uploadTotal = 0;
                uploads.pop_front();
            } else {
                u.wanted = true;
                u.sent = static_cast<std::size_t>(std::min<std::uint64_t>(m.value("offset", std::uint64_t{0}), u.data->size()));
            }
        } else if (t == "loop") {
            if (m.value("user", "") == s.user) {
                std::lock_guard<std::mutex> guard(lock);
                state.lastStored = m.value("id", "").substr(0, 12);
                state.message = "uploaded " + state.lastStored;
            }
        } else if (t == "error") {
            const std::string said = m.value("message", "error");
            if (!loggedIn) {   // the server's last word: why it will not let us in
                attempt.serverSaid = said;
                attempt.reason = m.value("reason", "");
                return quitWith(said);
            }
            std::lock_guard<std::mutex> guard(lock);
            state.message = said;
        } else if (!t.empty() && t != "loops" && t != "blob" && t != "end") {
            std::lock_guard<std::mutex> guard(lock);
            if (inbox.size() > 64) inbox.pop_front();
            inbox.push_back(m.dump());
        }
        return true;
    };
    while (!quit && wanted && generation.load() == gen) {
        const double now = steadyNow();
        if (loggedIn && now - lastPing > (pings < 8 ? 0.25 : 1.0)) {   // the clock: quickly at first
            frameJson(out, json{{"t", "ping"}, {"c", now}});
            lastPing = now;
            ++pings;
        }
        if (now - lastHeard > 10.0) return quitWith("the server went quiet");
        // what to send next: the messages first, then a piece of an upload
        if (out.size() < chunkBytes && loggedIn) {
            std::lock_guard<std::mutex> guard(lock);
            while (!outbox.empty()) {
                const json m = json::parse(outbox.front(), nullptr, false);
                if (m.is_object()) frameJson(out, m);
                outbox.pop_front();
            }
            if (!uploads.empty()) {
                Upload& u = uploads.front();
                if (!u.offered) {
                    json given = json::parse(u.meta, nullptr, false);
                    if (!given.is_object()) given = json::object();
                    const json meta{{"codec", "flac"}, {"frames", given.value("frames", std::int64_t{0})},
                                    {"rate", given.value("rate", 48000)}, {"bpm", given.value("bpm", 120.0)},
                                    {"bars", given.value("bars", 4)}, {"beatsPerBar", given.value("beatsPerBar", 4)},
                                    {"tick", given.value("tick", 0.0)}};
                    frameJson(out, json{{"t", "offer"}, {"id", u.id}, {"bytes", u.data->size()}, {"meta", meta}});
                    u.offered = true;
                    state.uploadSent = 0;
                    state.uploadTotal = u.data->size();
                } else if (u.wanted) {
                    const std::size_t n = std::min(chunkBytes, u.data->size() - u.sent);
                    if (n) frameBlob(out, u.data->data() + u.sent, n);
                    u.sent += n;
                    state.uploadSent = u.sent;
                    state.uploadTotal = u.data->size();
                    if (u.sent >= u.data->size()) {
                        frameJson(out, json{{"t", "done"}, {"id", u.id}});
                        uploads.pop_front();
                    }
                }
            }
        }
        pollfd p{fd, static_cast<short>(POLLIN | (out.empty() ? 0 : POLLOUT)), 0};
        if (poll(&p, 1, 20) < 0 && errno != EINTR) return quitWith(std::strerror(errno));
        if (p.revents & POLLOUT) {
            const ssize_t w = ::send(fd, out.data(), out.size(), MSG_NOSIGNAL);
            if (w < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return quitWith(std::strerror(errno));
            if (w > 0) out.erase(0, static_cast<std::size_t>(w));
        }
        if (p.revents & (POLLIN | POLLERR | POLLHUP)) {
            char buf[16384];
            const ssize_t r = ::recv(fd, buf, sizeof buf, 0);
            if (r == 0) return quitWith("the server closed the connection");
            if (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return quitWith(std::strerror(errno));
            if (r > 0) {
                lastHeard = steadyNow();
                in.append(buf, static_cast<std::size_t>(r));
                while (in.size() >= headerBytes) {
                    const auto* h = reinterpret_cast<const unsigned char*>(in.data());
                    const char kind = static_cast<char>(h[0]);
                    const std::uint32_t n = h[1] | (h[2] << 8) | (h[3] << 16) | (static_cast<std::uint32_t>(h[4]) << 24);
                    if ((kind != kindJson && kind != kindBlob && kind != kindAudio) || n > maxPayload)
                        return quitWith(std::string("the server sent something that is not a telepathy frame") +
                                        (h[0] == '{' ? " (lines of JSON: the old server?)" : ""));
                    if (in.size() < headerBytes + n) break;
                    if (kind == kindJson) {
                        const json m = json::parse(in.substr(headerBytes, n), nullptr, false);
                        if (m.is_object() && !handle(m)) return false;
                    }   // blobs and live sound: nothing asks for them here yet
                    in.erase(0, headerBytes + n);
                }
            }
        }
    }
    return true;
}
