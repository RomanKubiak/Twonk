#include "NetClient.hpp"

#include "Sha256.hpp"
#include "json.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

using nlohmann::json;

namespace {
double steadyNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::chrono::steady_clock::time_point steadyAt(double s)
{
    return std::chrono::steady_clock::time_point(std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(s)));
}
constexpr std::size_t chunkBytes = 32 * 1024;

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
        state = Status{};
        state.state = State::connecting;
    }
    wanted = true;
    ++generation;
}

void NetClient::disconnect()
{
    wanted = false;
    ++generation;
    std::lock_guard<std::mutex> guard(lock);
    state = Status{};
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
    sendText(json{{"type", "line"}, {"playing", playing}, {"bpm", bpm}, {"tick", tick}, {"at", at}}.dump());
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
    std::lock_guard<std::mutex> guard(lock);
    Upload u;
    u.data = std::move(flac);
    u.name = name;
    u.meta = meta;
    u.id = ++uploadIds;
    uploads.push_back(std::move(u));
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
        std::string why;
        const int fd = s.host.empty() ? -1 : dial(s.host, s.port, 4.0, why);
        if (fd >= 0) {
            const bool clean = session(fd);
            ::close(fd);
            if (clean) continue;   // asked to stop or change: at once
        } else {
            std::lock_guard<std::mutex> guard(lock);
            state.state = State::failed;
            state.message = s.host.empty() ? "no server set" : why;
        }
        {   // what it was in the middle of goes again on the next connection, from the start
            std::lock_guard<std::mutex> guard(lock);
            for (Upload& u : uploads) { u.sent = 0; u.announced = false; }
            outbox.clear();
            state.leader = false;
            state.uploadSent = state.uploadTotal = 0;
        }
        const std::uint64_t gen = generation.load();
        for (int i = 0; i < 30 && !quit && wanted && generation.load() == gen; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

bool NetClient::session(int fd)
{
    const std::uint64_t gen = generation.load();
    Settings s;
    {
        std::lock_guard<std::mutex> guard(lock);
        s = settings;
        state.state = State::loggingIn;
        samples.clear();
    }
    std::string in, out;
    double lastPing = 0.0, lastHeard = steadyNow();
    int pings = 0;
    bool loggedIn = false;
    const auto fail = [&](const std::string& why) {
        std::lock_guard<std::mutex> guard(lock);
        state.state = State::failed;
        state.message = why;
        return false;
    };
    const auto handle = [&](const json& m) -> bool {
        const std::string type = m.value("type", "");
        if (type == "challenge") {
            // the salt: the user's name, after the project's old name - the server's stored keys were made with it
            const std::string salt = "groovecan:" + s.user, nonce = sha256::unhex(m.value("nonce", ""));
            const sha256::Digest key = sha256::pbkdf2(s.password, salt, std::clamp(m.value("iterations", 20000), 1, 1000000));
            const sha256::Digest proof = sha256::hmac(std::string(reinterpret_cast<const char*>(key.data()), key.size()), nonce);
            out += json{{"type", "hello"}, {"user", s.user}, {"proof", sha256::hex(proof)}, {"client", "twonk"}, {"version", 1}}.dump() + "\n";
        } else if (type == "welcome" || type == "roles") {
            loggedIn = true;
            std::lock_guard<std::mutex> guard(lock);
            state.state = State::online;
            state.leader = m.value("leader", false);
            state.leaderName = m.value("leaderName", "");
            state.users.clear();
            if (m.contains("users") && m["users"].is_array())
                for (const auto& u : m["users"]) if (u.is_string()) state.users.push_back(u.get<std::string>());
            if (type == "welcome") state.message = state.leader ? "online: leading the sync" : "online: following " + state.leaderName;
        } else if (type == "pong") {
            const double t1 = steadyNow(), t0 = m.value("t0", t1), ts = m.value("ts", 0.0);
            std::lock_guard<std::mutex> guard(lock);
            samples.push_back({t1 - t0, ts - (t0 + t1) * 0.5});
            if (samples.size() > 8) samples.pop_front();
            const Sample best = *std::min_element(samples.begin(), samples.end(), [](const Sample& a, const Sample& b) { return a.rtt < b.rtt; });
            offset.store(best.offset);
            state.rttMs = best.rtt * 1000.0;
            state.offsetMs = best.offset * 1000.0;
        } else if (type == "line") {
            std::lock_guard<std::mutex> guard(lock);
            line.playing = m.value("playing", false);
            line.bpm = m.value("bpm", 120.0);
            line.tick = m.value("tick", 0.0);
            line.at = steadyAt(m.value("at", 0.0) - offset.load());
            ++line.serial;
        } else if (type == "stored") {
            std::lock_guard<std::mutex> guard(lock);
            state.lastStored = m.value("file", "");
            state.message = "uploaded " + state.lastStored;
        } else if (type == "error") {
            std::lock_guard<std::mutex> guard(lock);
            state.message = m.value("message", "error");
            if (!loggedIn) { state.state = State::failed; return false; }
        } else if (type == "feed" || type == "feed-stop" || type == "broadcast") {
            std::lock_guard<std::mutex> guard(lock);
            if (inbox.size() > 64) inbox.pop_front();
            inbox.push_back(m.dump());
        }
        return true;
    };
    while (!quit && wanted && generation.load() == gen) {
        const double now = steadyNow();
        if (loggedIn && now - lastPing > (pings < 8 ? 0.25 : 1.0)) {   // the clock: quickly at first
            out += json{{"type", "ping"}, {"t0", now}}.dump() + "\n";
            lastPing = now;
            ++pings;
        }
        if (now - lastHeard > 10.0) return fail("the server went quiet");
        // what to send next: the lines first, then a piece of an upload
        if (out.empty() && loggedIn) {
            std::lock_guard<std::mutex> guard(lock);
            while (!outbox.empty()) { out += outbox.front() + "\n"; outbox.pop_front(); }
            if (out.empty() && !uploads.empty()) {
                Upload& u = uploads.front();
                if (!u.announced) {
                    json meta = json::parse(u.meta, nullptr, false);
                    if (meta.is_discarded()) meta = json::object();
                    out += json{{"type", "upload"}, {"id", u.id}, {"name", u.name}, {"bytes", u.data->size()}, {"meta", meta}}.dump() + "\n";
                    u.announced = true;
                }
                const std::size_t n = std::min(chunkBytes, u.data->size() - u.sent);
                out += json{{"type", "chunk"}, {"id", u.id}, {"bytes", n}}.dump() + "\n";
                out.append(reinterpret_cast<const char*>(u.data->data() + u.sent), n);
                u.sent += n;
                state.uploadSent = u.sent;
                state.uploadTotal = u.data->size();
                if (u.sent >= u.data->size()) {
                    out += json{{"type", "end"}, {"id", u.id}}.dump() + "\n";
                    uploads.pop_front();
                }
            }
        }
        pollfd p{fd, static_cast<short>(POLLIN | (out.empty() ? 0 : POLLOUT)), 0};
        if (poll(&p, 1, 20) < 0 && errno != EINTR) return fail(std::strerror(errno));
        if (p.revents & (POLLERR | POLLHUP)) return fail("the server closed the connection");
        if (p.revents & POLLOUT) {
            const ssize_t w = ::send(fd, out.data(), out.size(), MSG_NOSIGNAL);
            if (w < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return fail(std::strerror(errno));
            if (w > 0) out.erase(0, static_cast<std::size_t>(w));
        }
        if (p.revents & POLLIN) {
            char buf[8192];
            const ssize_t r = ::recv(fd, buf, sizeof buf, 0);
            if (r == 0) return fail("the server closed the connection");
            if (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return fail(std::strerror(errno));
            if (r > 0) {
                lastHeard = steadyNow();
                in.append(buf, static_cast<std::size_t>(r));
                std::size_t nl;
                while ((nl = in.find('\n')) != std::string::npos) {
                    const json m = json::parse(in.substr(0, nl), nullptr, false);
                    in.erase(0, nl + 1);
                    if (!m.is_discarded() && m.is_object() && !handle(m)) return false;
                }
                if (in.size() > (1u << 20)) return fail("the server sent nonsense");
            }
        }
    }
    return true;
}
