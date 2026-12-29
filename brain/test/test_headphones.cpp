// The Bluetooth headphones without any: what is taken for headphones, when they are gone after,
// and a PCM that fails. With a snd-aloop pair the sound too:
//   TWONK_TEST_PCM=hw:Loopback,0,0 TWONK_TEST_CAPTURE=hw:Loopback,1,0 ./test_headphones
#include "CONTROL/Bluetooth.hpp"
#include "AUDIO/BtHeadphones.hpp"

#include <algorithm>
#include <alsa/asoundlib.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace {
int fails = 0;
void ck(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
void ms(int n) { std::this_thread::sleep_for(std::chrono::milliseconds(n)); }

/// A sine through it all: the engine's blocks on this clock, the loopback's on its own.
void sound(const char* pcm, const char* capture)
{
    constexpr double pi = 3.14159265358979323846, hz = 440.0;
    std::atomic<MasterTap*> tap{nullptr};
    BtHeadphones h([&](MasterTap* t) { tap.store(t); }, nullptr);
    h.setPcm(pcm);
    h.setLevel(1.0f);
    std::atomic<bool> stop{false};
    std::thread engine([&] {   // 512 frames, a thousandth fast: more than two real clocks differ
        std::vector<float> block(1024);
        double phase = 0.0;
        std::int64_t frame = 0;
        const auto start = std::chrono::steady_clock::now();
        while (!stop.load()) {
            for (int i = 0; i < 512; ++i, phase += 2 * pi * hz / 48000) block[i * 2] = block[i * 2 + 1] = 0.5f * static_cast<float>(std::sin(phase));
            if (MasterTap* t = tap.load()) t->push(block.data(), 512, frame, 48000);
            frame += 512;
            std::this_thread::sleep_until(start + std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<double>(frame / 48048.0)));
        }
    });
    h.choose("00:00:00:00:00:00", "loopback", false);
    ms(2000);
    snd_pcm_t* in = nullptr;
    const unsigned rate = h.status().rate;
    const bool open = snd_pcm_open(&in, capture, SND_PCM_STREAM_CAPTURE, 0) == 0 &&
                      snd_pcm_set_params(in, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, 2, rate, 0, 200000) == 0 &&
                      snd_pcm_start(in) == 0;
    ck("the loopback opened", open);
    std::vector<short> got;
    if (open) {
        std::vector<short> part(960);
        const std::size_t want = static_cast<std::size_t>(rate) * 40 * 2;
        while (got.size() < want) {
            const snd_pcm_sframes_t n = snd_pcm_readi(in, part.data(), 480);
            if (n < 0 && snd_pcm_recover(in, static_cast<int>(n), 1) < 0) {
                std::printf("  the capture stopped: %s\n", snd_strerror(static_cast<int>(n)));
                break;
            }
            if (n > 0) got.insert(got.end(), part.begin(), part.begin() + n * 2);
        }
        snd_pcm_close(in);
    }
    const BtHeadphones::Status s = h.status();
    std::printf("  %u Hz, %.0f ms late, %u gaps\n", s.rate, static_cast<double>(s.delayMs), s.gaps);
    // the last 30 s: a sine has no step greater than its slope, and never stays quiet
    int steps = 0, holes = 0, crossings = 0, still = 0;
    const std::size_t from = got.size() / 4 & ~std::size_t(1);
    const double slope = 0.5 * 32767 * 2 * pi * hz / (rate ? rate : 48000);
    for (std::size_t i = from + 2; i < got.size(); i += 2) {
        if (std::abs(got[i] - got[i - 2]) > slope * 1.1 + 2) ++steps;
        still = std::abs(got[i]) < 100 ? still + 1 : 0;
        holes += still == 20;
        crossings += got[i - 2] < 0 && got[i] >= 0;
    }
    const double heard = crossings / (static_cast<double>(got.size() - from) / 2 / (rate ? rate : 48000));
    std::printf("  %d steps, %d holes, %.2f Hz heard\n", steps, holes, heard);
    ck("40 s without a click or a hole", !got.empty() && steps == 0 && holes == 0);
    ck("at the engine's pitch (its clock 0.1% fast)", std::fabs(heard - hz * 1.001) < 0.3);
    ck("under 200 ms before Bluetooth's own", s.delayMs > 10.0f && s.delayMs < 200.0f);
    h.choose("", "");
    ms(1300);
    ck("none chosen: off, and the tap off the engine", h.status().phase == BtHeadphones::Phase::off && !tap.load());
    stop.store(true);
    engine.join();
    h.stop();
}
}  // namespace

int main()
{
    if (const char *pcm = std::getenv("TWONK_TEST_PCM"), *capture = std::getenv("TWONK_TEST_CAPTURE"); pcm && capture) sound(pcm, capture);

    ck("headphones by their icon, class or service",
       Bluetooth::looksLikeHeadphones("audio-headphones", 0, false) && Bluetooth::looksLikeHeadphones("audio-headset", 0, false) &&
           Bluetooth::looksLikeHeadphones("", 0x240418, false) && Bluetooth::looksLikeHeadphones("", 0x240404, false) &&
           Bluetooth::looksLikeHeadphones("", 0x240414, false) && Bluetooth::looksLikeHeadphones("", 0, true));
    ck("a pad, a phone, a camera and a microphone are not",
       !Bluetooth::looksLikeHeadphones("input-gaming", 0x002508, false) && !Bluetooth::looksLikeHeadphones("phone", 0x5a020c, false) &&
           !Bluetooth::looksLikeHeadphones("", 0x000434, false) && !Bluetooth::looksLikeHeadphones("", 0x000410, false));

    std::atomic<int> asked{0};
    {
        BtHeadphones h(nullptr, [&](const std::string&) { ++asked; });
        ck("off at first", h.status().phase == BtHeadphones::Phase::off);
        h.choose("00:00:00:00:00:01", "ONE");
        ms(1500);
        ck("chosen and not there: waiting, looked for once at first", h.status().phase == BtHeadphones::Phase::waiting && asked == 1);
        h.choose("00:00:00:00:00:02", "TWO", false);
        ms(1500);
        ck("just connected by the user: not looked for", asked == 1 && h.status().name == "TWO");
        h.choose("", "");
        ck("none: off", h.status().phase == BtHeadphones::Phase::off);
    }
    {
        std::atomic<int> taps{0};
        BtHeadphones h([&](MasterTap*) { ++taps; }, nullptr);
        h.setPcm("hw:NoSuchCard");
        h.choose("00:00:00:00:00:03", "THREE");
        ms(1500);
        const BtHeadphones::Status s = h.status();
        ck("a PCM that does not open says why, and takes no sound", s.phase == BtHeadphones::Phase::waiting && !s.error.empty() && taps == 0);
    }
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
