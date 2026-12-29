#include "Server.hpp"

#include "telepathy/Auth.hpp"

#include "json.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <iostream>

using nlohmann::json;

namespace telepathy {
namespace {

/// @brief A control message with its type already in place.
json message(Message t) { return json{{"t", name(t)}}; }

/// @brief What a peer said a loop is, as far as the server reads it; the bytes decide the rest.
LoopInfo described(const json& m, const std::string& user)
{
    LoopInfo i;
    i.id = m.value("id", "");
    i.user = user;
    i.bytes = m.value("bytes", std::uint64_t{0});
    const json meta = m.contains("meta") && m["meta"].is_object() ? m["meta"] : json::object();
    i.codec = meta.value("codec", "flac");
    i.frames = meta.value("frames", std::int64_t{0});
    i.rate = meta.value("rate", audioRate);
    i.bpm = meta.value("bpm", 120.0);
    i.bars = meta.value("bars", 4);
    i.beatsPerBar = meta.value("beatsPerBar", 4);
    i.tick = meta.value("tick", 0.0);
    return i;
}

json asJson(const LoopInfo& i)
{
    return json{{"id", i.id}, {"user", i.user}, {"codec", i.codec}, {"bytes", i.bytes}, {"frames", i.frames},
                {"rate", i.rate}, {"bpm", i.bpm}, {"bars", i.bars}, {"beatsPerBar", i.beatsPerBar},
                {"tick", i.tick}, {"at", i.at}};
}

}  // namespace

// --- the session -------------------------------------------------------------------------------

Session::Session(Server& s, asio::ip::tcp::socket sock)
    : server(s), socket(std::move(sock)), ready(socket.get_executor())
{
    asio::error_code ec;
    socket.set_option(asio::ip::tcp::no_delay(true), ec);   // the tempo's small frames go at once
    const auto end = socket.remote_endpoint(ec);
    seen.from = ec ? std::string("?") : end.address().to_string();
    seen.since = static_cast<double>(std::time(nullptr));
    seen.heard = Server::now();
    ++server.counters.connections;
}

double Session::uploading() const
{
    if (!arriving || arriving->info.bytes == 0) return -1;
    return static_cast<double>(arriving->got) / static_cast<double>(arriving->info.bytes);
}

void Session::send(const std::string& text)
{
    if (!open) return;
    std::vector<std::uint8_t> frame;
    appendJson(frame, text);
    outbox.push_back(std::move(frame));
    ready.cancel();
}

void Session::sendBlob(std::uint32_t request, const void* data, std::size_t bytes)
{
    if (!open) return;
    std::vector<std::uint8_t> frame;
    appendBlob(frame, request, data, bytes);
    outbox.push_back(std::move(frame));
    ready.cancel();
}

void Session::close()
{
    open = false;
    asio::error_code ec;
    socket.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
    socket.close(ec);
}

asio::awaitable<bool> Session::nextFrame(Frame& out)
{
    for (;;) {
        std::string why;
        if (take(incoming, out, why)) {
            ++seen.framesIn;
            ++server.counters.framesIn;
            co_return true;
        }
        if (!why.empty()) {
            if (who.empty())   // before a login it is most likely a client that speaks something else
                refuse("protocol", "that is not the telepathy protocol (" + why +
                                       "): an old client, or not a telepathy client at all");
            else
                server.log(who + ": " + why);
            co_return false;
        }
        std::uint8_t buf[16 * 1024];
        const auto [ec, n] =
            co_await socket.async_read_some(asio::buffer(buf), asio::as_tuple(asio::use_awaitable));
        if (ec || n == 0) co_return false;
        seen.bytesIn += n;
        server.counters.bytesIn += n;
        seen.heard = Server::now();
        incoming.insert(incoming.end(), buf, buf + n);
    }
}

asio::awaitable<void> Session::write()
{
    for (;;) {
        if (outbox.empty()) {
            if (!open) break;   // the session is over and everything it had to say is said
            ready.expires_at(std::chrono::steady_clock::time_point::max());
            co_await ready.async_wait(asio::as_tuple(asio::use_awaitable));   // woken by send()
            continue;
        }
        const std::vector<std::uint8_t> frame = std::move(outbox.front());
        outbox.pop_front();
        const auto [ec, n] =
            co_await asio::async_write(socket, asio::buffer(frame), asio::as_tuple(asio::use_awaitable));
        if (ec) break;
        seen.bytesOut += n;
        ++seen.framesOut;
        server.counters.bytesOut += n;
        ++server.counters.framesOut;
    }
    close();
}

asio::awaitable<bool> Session::login()
{
    const std::string nonce = auth::randomBytes(16);
    json challenge = message(Message::challenge);
    challenge["nonce"] = auth::hex(nonce);
    challenge["iterations"] = server.settings().iterations;
    challenge["server"] = "telepathy";
    challenge["version"] = version;
    send(challenge.dump());

    Frame f;
    if (!co_await nextFrame(f)) co_return false;   // nextFrame has said why, if there was a why
    if (f.kind != Kind::json) {
        refuse("protocol", "the first thing sent was not a hello but a binary frame");
        co_return false;
    }
    const json m = json::parse(f.text(), nullptr, false);
    if (!m.is_object()) {
        refuse("protocol", "the hello was not a JSON object");
        co_return false;
    }
    const auto text = [&m](const char* k) {
        return m.contains(k) && m[k].is_string() ? m[k].get<std::string>() : std::string();
    };
    const std::string said = text("t");
    Message t{};
    if (!parse(said.c_str(), t) || t != Message::hello) {
        refuse("protocol", said.empty() ? std::string("the hello had no \"t\": an old client?")
                                        : "expected a hello, got \"" + said + "\"");
        co_return false;
    }
    const int theirs = m.contains("version") && m["version"].is_number_integer() ? m["version"].get<int>() : 0;
    if (theirs != version) {
        refuse("version", "this server speaks protocol " + std::to_string(version) + ", the client " +
                              (theirs ? std::to_string(theirs) : std::string("did not say which")));
        co_return false;
    }

    const std::string user = text("user");
    const auto& users = server.settings().users;
    const auto it = users.find(user);
    // a name that is not on the list costs exactly what one on it costs: one HMAC, against a key
    // that cannot match, so the time taken says nothing about who exists
    const std::string key = it != users.end() ? it->second : auth::hex(auth::randomBytes(32));
    const bool right = it != users.end() && auth::sameSecret(auth::proof(key, nonce), text("proof"));
    if (!right) {
        if (user.empty()) refuse("no-user", "no user name was given");
        else if (!server.settings().explain) refuse("refused", "wrong user name or password");
        else if (it == users.end())
            refuse("unknown-user", "there is no user \"" + user + "\" on this server (names are case-sensitive)");
        else refuse("wrong-password", "wrong password for \"" + user + "\"");
        co_return false;
    }
    who = user;
    ++server.counters.logins;
    co_return true;
}

void Session::refuse(const std::string& reason, const std::string& text)
{
    json no = message(Message::error);
    no["message"] = text;
    no["reason"] = reason;
    send(no.dump());
    ++server.counters.refused;
    server.log("refused " + seen.from + ": " + text);
}

asio::awaitable<void> Session::onJson(const std::string& text)
{
    const json m = json::parse(text, nullptr, false);
    Message t{};
    if (!m.is_object() || !parse(m.value("t", "").c_str(), t)) co_return;
    switch (t) {
    case Message::ping: {
        json pong = message(Message::pong);
        pong["c"] = m.value("c", 0.0);
        pong["r"] = Server::now();
        pong["s"] = Server::now();
        send(pong.dump());
        break;
    }
    case Message::tempo: {
        if (server.leader() != this) break;   // only the one who leads moves the transport
        json out = message(Message::tempo);
        out["playing"] = m.value("playing", false);
        out["bpm"] = m.value("bpm", 120.0);
        out["tick"] = m.value("tick", 0.0);
        out["at"] = m.value("at", 0.0);
        out["ppqn"] = m.value("ppqn", 24);
        out["beatsPerBar"] = m.value("beatsPerBar", 4);
        server.setTempo(out.dump());
        server.toAll(server.lastTempo(), this);
        break;
    }
    case Message::loops: {
        json out = message(Message::loops);
        out["loops"] = json::array();
        for (const LoopInfo& i : server.loops().list()) out["loops"].push_back(asJson(i));
        send(out.dump());
        break;
    }
    case Message::offer: {
        LoopInfo offered = described(m, who);
        if (offered.id.size() != 64 || offered.bytes == 0 || offered.bytes > maxLoopBytes) {
            json no = message(Message::error);
            no["message"] = "that is not a loop this session will take";
            send(no.dump());
            break;
        }
        if (server.loops().has(offered.id)) {   // someone already sent those exact bars
            json have = message(Message::have);
            have["id"] = offered.id;
            send(have.dump());
            break;
        }
        arriving = std::make_unique<Incoming>();
        arriving->info = offered;
        arriving->got = server.loops().progress(offered.id);
        json want = message(Message::want);
        want["id"] = offered.id;
        want["offset"] = arriving->got;
        send(want.dump());
        break;
    }
    case Message::done: {
        if (!arriving || arriving->info.id != m.value("id", "")) break;
        LoopInfo finished = arriving->info;
        finished.at = Server::now();
        std::string why;
        if (server.loops().finish(finished, why)) {
            ++server.counters.loopsStored;
            server.counters.bytesStored += finished.bytes;
            server.log("stored " + finished.id.substr(0, 12) + " from " + who + ", " +
                       std::to_string(finished.bytes) + " bytes");
            json out = message(Message::loop);
            out.update(asJson(finished));
            server.toAll(out.dump());
        } else {
            json no = message(Message::error);
            no["message"] = why;
            send(no.dump());
            server.log("refused a loop from " + who + ": " + why);
        }
        arriving.reset();
        break;
    }
    case Message::fetch: {
        const std::string id = m.value("id", "");
        const auto request = m.value("request", std::uint32_t{0});
        const auto offset = m.value("offset", std::uint64_t{0});
        LoopInfo info;
        if (!server.loops().get(id, info)) {
            json no = message(Message::error);
            no["message"] = "no such loop here";
            no["id"] = id;
            send(no.dump());
            break;
        }
        ++server.counters.fetches;
        asio::co_spawn(socket.get_executor(),
                       [self = shared_from_this(), id, request, offset] { return self->feedFetch(id, request, offset); },
                       asio::detached);
        break;
    }
    default: break;   // the rest are the server's own words, not a peer's
    }
    co_return;
}

void Session::onBlob(const Frame& f)
{
    Blob b;
    if (!arriving || !readBlob(f.payload, b)) return;
    if (!server.loops().write(arriving->info.id, arriving->got, b.data, b.bytes)) {
        json no = message(Message::error);
        no["message"] = "that piece does not follow on";
        send(no.dump());
        server.loops().abandon(arriving->info.id);
        arriving.reset();
        return;
    }
    arriving->got += b.bytes;
}

asio::awaitable<void> Session::feedFetch(std::string id, std::uint32_t request, std::uint64_t offset)
{
    LoopInfo info;
    if (!server.loops().get(id, info)) co_return;
    json head = message(Message::blob);
    head["id"] = id;
    head["request"] = request;
    head["bytes"] = info.bytes > offset ? info.bytes - offset : 0;
    send(head.dump());

    asio::steady_timer pause(socket.get_executor());
    std::uint64_t at = offset;
    while (open && at < info.bytes) {
        if (outbox.size() > 8) {   // let the socket catch up rather than pile the whole file in memory
            pause.expires_after(std::chrono::milliseconds(5));
            co_await pause.async_wait(asio::as_tuple(asio::use_awaitable));
            continue;
        }
        const std::vector<std::uint8_t> piece = server.loops().read(id, at, server.settings().chunkBytes);
        if (piece.empty()) break;
        sendBlob(request, piece.data(), piece.size());
        at += piece.size();
    }
    json end = message(Message::end);
    end["request"] = request;
    send(end.dump());
}

asio::awaitable<void> Session::run()
{
    const auto self = shared_from_this();
    asio::co_spawn(socket.get_executor(), [self] { return self->write(); }, asio::detached);
    if (co_await login()) {
        server.joined(self);
        Frame f;
        while (open && co_await nextFrame(f)) {
            if (f.kind == Kind::json) co_await onJson(f.text());
            else if (f.kind == Kind::blob) onBlob(f);
            // Kind::audio: the live mix is not built yet, so it is dropped
        }
    }
    if (arriving) server.loops().abandon(arriving->info.id);
    server.left(self.get());
    open = false;      // the writer sends what is still queued, then closes the socket
    ready.cancel();
}

// --- the server --------------------------------------------------------------------------------

Server::Server(asio::io_context& context, Config settings, LoopStore& loops)
    : io(context), config(std::move(settings)), store(loops), startedWall(static_cast<double>(std::time(nullptr)))
{
}

double Server::now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Server::log(const std::string& line) const
{
    const std::time_t t = std::time(nullptr);
    char when[32] = "";
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tm);
    std::cout << when << ' ' << line << std::endl;
    recent.push_back(std::string(when) + ' ' + line);
    while (recent.size() > 40) recent.pop_front();
}

Session* Server::leader() const { return peers.empty() ? nullptr : peers.front().get(); }

std::string Server::peerList() const
{
    json out = json::array();
    for (const auto& p : peers) out.push_back(json{{"user", p->user()}, {"leader", p.get() == leader()}});
    return out.dump();
}

void Server::toAll(const std::string& text, const Session* except)
{
    for (const auto& p : peers)
        if (p.get() != except) p->send(text);
}

void Server::joined(const std::shared_ptr<Session>& s)
{
    peers.push_back(s);
    const bool leads = s.get() == leader();
    log(s->user() + " joined" + (leads ? " and leads" : ", following " + leader()->user()));

    json hello = message(Message::welcome);
    hello["you"] = s->user();
    hello["leader"] = leads;
    hello["version"] = version;
    hello["peers"] = json::parse(peerList());
    s->send(hello.dump());

    json loops = message(Message::loops);
    loops["loops"] = json::array();
    for (const LoopInfo& i : store.list()) loops["loops"].push_back(asJson(i));
    s->send(loops.dump());

    if (!tempo.empty() && !leads) s->send(tempo);

    json list = message(Message::peers);
    list["peers"] = json::parse(peerList());
    toAll(list.dump(), s.get());
}

void Server::left(const Session* s)
{
    const auto it = std::find_if(peers.begin(), peers.end(), [s](const auto& p) { return p.get() == s; });
    if (it == peers.end()) return;
    const bool led = s == leader();
    const std::string who = (*it)->user();
    peers.erase(it);
    log(who + " left");
    if (led) tempo.clear();   // the next leader's word is the one that counts
    json list = message(Message::peers);
    list["peers"] = json::parse(peerList());
    toAll(list.dump());
}

asio::awaitable<void> Server::accept()
{
    asio::ip::tcp::acceptor acceptor(io, {asio::ip::make_address(config.listen), config.port});
    log("listening on " + config.listen + ":" + std::to_string(config.port) + ", " +
        std::to_string(config.users.size()) + " user(s), loops in " + config.storage.string());
    for (;;) {
        auto [ec, socket] = co_await acceptor.async_accept(asio::as_tuple(asio::use_awaitable));
        if (ec) continue;
        const auto s = std::make_shared<Session>(*this, std::move(socket));
        asio::co_spawn(io, [s] { return s->run(); }, asio::detached);
    }
}

}  // namespace telepathy
