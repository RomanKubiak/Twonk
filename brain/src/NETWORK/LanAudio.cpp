#include "LanAudio.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <random>

/// @file LanAudio.cpp
/// @brief The RTP sender (LanAudio.hpp).

bool LanAudio::parse(const std::string& text, std::uint32_t& address, int& port, std::string& why)
{
    std::string host = text;
    host.erase(0, std::min(host.find_first_not_of(' '), host.size()));
    host.erase(host.find_last_not_of(' ') + 1);
    port = defaultPort;
    if (const std::size_t colon = host.find(':'); colon != std::string::npos) {
        const std::string number = host.substr(colon + 1);
        if (number.empty() || number.size() > 5 || number.find_first_not_of("0123456789") != std::string::npos) return why = "the port is no number", false;
        port = std::stoi(number);
        host.resize(colon);
    }
    if (port < 1024 || port > 65535) return why = "a port from 1024 to 65535", false;
    in_addr a{};
    if (host.empty()) return why = "no address yet", false;
    if (inet_pton(AF_INET, host.c_str(), &a) != 1) return why = "an address is four numbers, as 192.168.1.5", false;
    address = ntohl(a.s_addr);
    const auto in = [&](std::uint32_t net, int bits) { return address >> (32 - bits) == net >> (32 - bits); };
    if (in(0x0A000000, 8) || in(0xAC100000, 12) || in(0xC0A80000, 16) || in(0xA9FE0000, 16) || in(0x7F000000, 8) || in(0xEF000000, 8)) return true;
    return why = "only within the local network", false;
}

std::size_t LanAudio::packet(std::uint8_t* out, const float* x, std::uint32_t frames, std::uint16_t sequence, std::uint32_t timestamp, std::uint32_t source, bool first)
{
    std::uint8_t* p = out;
    const auto four = [&p](std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) *p++ = static_cast<std::uint8_t>(v >> s); };
    *p++ = 0x80;   // version 2
    *p++ = static_cast<std::uint8_t>((first ? 0x80 : 0) | payloadType);
    *p++ = static_cast<std::uint8_t>(sequence >> 8);
    *p++ = static_cast<std::uint8_t>(sequence);
    four(timestamp);
    four(source);
    for (std::uint32_t i = 0; i < 2 * frames; ++i) {
        const float v = std::isfinite(x[i]) ? std::clamp(x[i], -1.0f, 1.0f) : 0.0f;
        const auto s = static_cast<std::uint32_t>(std::lrint(v * 8388607.0f));
        *p++ = static_cast<std::uint8_t>(s >> 16);
        *p++ = static_cast<std::uint8_t>(s >> 8);
        *p++ = static_cast<std::uint8_t>(s);
    }
    return static_cast<std::size_t>(p - out);
}

bool LanAudio::start(const std::string& to)
{
    stop();
    std::uint32_t address = 0;
    int port = 0, s = -1;
    std::string why;
    sockaddr_in there{};
    if (parse(to, address, port, why)) {
        there.sin_family = AF_INET;
        there.sin_port = htons(static_cast<std::uint16_t>(port));
        there.sin_addr.s_addr = htonl(address);
        s = ::socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        const int one = 1, urgent = 0xB8, room = 1 << 17;   // never past a router; before other traffic (EF), where the network looks
        const unsigned char hop = 1;
        if (s >= 0) {
            ::setsockopt(s, IPPROTO_IP, IP_TTL, &one, sizeof one);
            ::setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &hop, sizeof hop);
            ::setsockopt(s, IPPROTO_IP, IP_TOS, &urgent, sizeof urgent);
            ::setsockopt(s, SOL_SOCKET, SO_SNDBUF, &room, sizeof room);
        }
        if (s < 0 || ::connect(s, reinterpret_cast<const sockaddr*>(&there), sizeof there) != 0) {   // connected: so it hears that nobody is there
            why = std::strerror(errno);
            if (s >= 0) ::close(s);
            s = -1;
        }
    }
    char text[INET_ADDRSTRLEN] = {};
    if (s >= 0) inet_ntop(AF_INET, &there.sin_addr, text, sizeof text);
    {
        const std::lock_guard<std::mutex> g(lock);
        now = Status{};
        now.running = s >= 0;
        now.error = why;
        if (s >= 0) now.to = std::string(text) + ":" + std::to_string(port);
    }
    if (s < 0) return false;
    on.store(true);
    thread = std::thread([this, s] { run(s); });
    return true;
}

void LanAudio::stop()
{
    on.store(false);
    if (thread.joinable()) thread.join();
}

LanAudio::Status LanAudio::status() const
{
    const std::lock_guard<std::mutex> g(lock);
    return now;
}

void LanAudio::run(int s)
{
    using Clock = std::chrono::steady_clock;
    std::random_device dice;   // as the standard asks: none of the three starts at 0
    const auto source = static_cast<std::uint32_t>(dice()), offset = static_cast<std::uint32_t>(dice());
    auto sequence = static_cast<std::uint16_t>(dice());
    std::array<std::uint8_t, headerBytes + mostFrames * frameBytes> bytes{};
    std::vector<float> in;
    MasterTap::Block b;
    bool first = true;
    std::uint64_t sent = 0, lost = 0, size = 0, sizeWas = 0;
    const std::uint32_t droppedBefore = tap.droppedBlocks();
    Clock::time_point said = Clock::now(), refused{};
    tap.clear();
    attach(&tap);
    while (on.load()) {
        bool any = false;
        while (tap.pop(b, in)) {
            any = true;
            for (std::uint32_t at = 0; at < b.frames; at += mostFrames) {
                const std::uint32_t n = std::min(mostFrames, b.frames - at);
                const std::size_t length = packet(bytes.data(), in.data() + 2 * at, n, sequence++, offset + static_cast<std::uint32_t>(b.frame + at), source, first);
                first = false;
                ssize_t went = ::send(s, bytes.data(), length, MSG_NOSIGNAL);
                if (went < 0 && errno == ECONNREFUSED) {   // about an earlier one: this one has not left yet
                    refused = Clock::now();
                    went = ::send(s, bytes.data(), length, MSG_NOSIGNAL);
                }
                if (went < 0) ++lost;
                else ++sent, size += static_cast<std::uint64_t>(length) + 28;   // IP's and UDP's headers
            }
        }
        const Clock::time_point t = Clock::now();
        if (t - said >= std::chrono::milliseconds(500)) {
            const double seconds = std::chrono::duration<double>(t - said).count();
            const std::lock_guard<std::mutex> g(lock);
            now.packets = sent, now.lost = lost + (tap.droppedBlocks() - droppedBefore);
            now.kbps = static_cast<double>(size - sizeWas) * 8.0 / 1000.0 / seconds;
            now.rate = b.rate * (sent + lost > 0 ? 1u : 0u);
            now.heard = refused == Clock::time_point{} || t - refused > std::chrono::seconds(2);
            said = t, sizeWas = size;
        }
        if (!any) std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    attach(nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));   // a block that began with it may still be writing
    ::close(s);
    const std::lock_guard<std::mutex> g(lock);
    now.running = false;
}
