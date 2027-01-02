// The sound over the local network: a packet's bytes, which addresses it takes, and a stream to a socket of its own here.
#include "NETWORK/LanAudio.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>

static int fails = 0;
static void ck(const std::string& what, bool ok)
{
    std::printf("%-84s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
static std::uint32_t four(const std::uint8_t* p) { return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 | static_cast<std::uint32_t>(p[2]) << 8 | p[3]; }
static std::int32_t three(const std::uint8_t* p) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 | static_cast<std::uint32_t>(p[2]) << 8) / 256; }

int main()
{
    {   // bytes
        std::uint8_t b[64] = {};
        const float x[] = {1.0f, -1.0f, 0.5f, NAN, 3.0f, 0.0f};
        const std::size_t n = LanAudio::packet(b, x, 3, 0x1234, 0xA1B2C3D4, 0x01020304, true);
        ck("a header of 12 bytes and 6 for each frame", n == 12 + 18);
        ck("version 2, its type, the mark of a beginning", b[0] == 0x80 && b[1] == (0x80 | 96));
        ck("its number, its time, its source", b[2] == 0x12 && b[3] == 0x34 && four(b + 4) == 0xA1B2C3D4 && four(b + 8) == 0x01020304);
        ck("24 bits, the high byte first", three(b + 12) == 8388607 && three(b + 15) == -8388607 && std::abs(three(b + 18) - 4194304) <= 1);
        ck("no number is silence, too much is the most", three(b + 21) == 0 && three(b + 24) == 8388607 && three(b + 27) == 0);
    }
    {   // addresses
        std::uint32_t a = 0;
        int port = 0;
        std::string why;
        ck("an address", LanAudio::parse(" 192.168.1.5 ", a, port, why) && a == 0xC0A80105 && port == 5004);
        ck("... with a port", LanAudio::parse("10.1.2.3:6000", a, port, why) && port == 6000);
        ck("one for many", LanAudio::parse("239.5.5.5", a, port, why));
        bool none = true;
        for (const char* bad : {"", "here", "8.8.8.8", "172.32.0.1", "224.0.0.1", "192.168.1", "192.168.1.5:", "192.168.1.5:80", "192.168.1.5:99999", "192.168.1.5:12a", "1:2:3", "255.255.255.255"}) {
            why.clear();
            if (LanAudio::parse(bad, a, port, why) || why.empty()) none = false, std::printf("  taken: '%s'\n", bad);
        }
        ck("none of these, each with a reason", none);
    }
    {   // a stream
        const int s = ::socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in here{};
        here.sin_family = AF_INET, here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof here;
        timeval soon{1, 0};
        ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &soon, sizeof soon);
        ck("a socket of our own", s >= 0 && ::bind(s, reinterpret_cast<sockaddr*>(&here), size) == 0 && ::getsockname(s, reinterpret_cast<sockaddr*>(&here), &size) == 0);
        const std::string to = "127.0.0.1:" + std::to_string(ntohs(here.sin_port));
        std::atomic<MasterTap*> tap{nullptr};
        LanAudio lan([&](MasterTap* t) { tap.store(t); });
        ck("a wrong address does not start", !lan.start("8.8.8.8") && !lan.running() && !lan.status().running && !lan.status().error.empty());
        ck("starts", lan.start(to) && lan.status().to == to);
        while (!tap.load()) std::this_thread::yield();
        constexpr std::uint32_t frames = 256;   // a packet and a third
        constexpr int blocks = 400;
        std::thread audio([&] {
            float x[2 * frames];
            auto next = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b) {
                for (std::uint32_t i = 0; i < 2 * frames; ++i) x[i] = static_cast<float>((static_cast<std::uint32_t>(b) * 2 * frames + i) % 65536) / 65536.0f;
                if (b != 200) tap.load()->push(x, frames, 1000 + b * static_cast<std::int64_t>(frames), 48000);   // one is missing
                std::this_thread::sleep_until(next += std::chrono::microseconds(5333 / 2));
            }
        });
        std::uint8_t p[2000];
        int packets = 0;
        bool good = true, whole = true, marked = false;
        std::uint32_t begin = 0, time = 0, source = 0, missing = 0;
        std::uint16_t number = 0;
        while (packets < (blocks - 1) * 2) {
            const ssize_t n = ::recv(s, p, sizeof p, 0);
            if (n < 12) break;
            const auto count = static_cast<std::uint32_t>(n - 12) / 6;
            const auto seq = static_cast<std::uint16_t>(p[2] << 8 | p[3]);
            if (packets == 0) begin = four(p + 4), source = four(p + 8), marked = (p[1] & 0x80) != 0;
            else {
                good = good && seq == static_cast<std::uint16_t>(number + 1) && four(p + 8) == source && !(p[1] & 0x80);
                missing += four(p + 4) - time;
            }
            const std::uint32_t at = four(p + 4) - begin;
            for (std::uint32_t i = 0; i < 2 * count; ++i)
                whole = whole && std::fabs(static_cast<double>(three(p + 12 + 3 * i)) / 8388607 - static_cast<double>((2 * at + i) % 65536) / 65536) < 1e-6;
            number = seq, time = four(p + 4) + count;
            ++packets;
        }
        audio.join();
        ck("every packet, numbered one after the other, from one source", packets == (blocks - 1) * 2 && good && marked);
        ck("every sample is where its time says", whole);
        ck("the block that was missing is a gap of its length", missing == frames);
        std::this_thread::sleep_for(std::chrono::milliseconds(600));
        const LanAudio::Status st = lan.status();
        ck("it says what it sent", st.running && st.rate == 48000 && st.packets == static_cast<std::uint64_t>(packets) && st.lost == 0 && st.heard);
        // nobody there
        ::close(s);
        std::vector<float> x(2 * frames);
        for (int b = 0; b < 250; ++b) tap.load()->push(x.data(), frames, b * static_cast<std::int64_t>(frames), 48000), std::this_thread::sleep_for(std::chrono::milliseconds(3));
        ck("nobody listens there: it knows, and goes on", !lan.status().heard && lan.running());
        lan.stop();
        ck("stopped: the engine has its tap back", !tap.load() && !lan.running() && !lan.status().running);
        ck("and again", lan.start(to) && lan.running());
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
