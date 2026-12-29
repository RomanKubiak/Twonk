// The link to the twonk mixer, tried on the core (the app stopped): a quiet sine out of the
// link's channel 1 and, with the mixer set to send its strip 17 back on USB 1, in again: the delay,
// the level, and what is not the sine. Built with the aarch64 compiler, linked with MixerLink.cpp
// and miniaudio:
//   aarch64-linux-gnu-g++ -std=c++20 -O3 -Iinclude -Ithird_party/miniaudio test/probe_mixer.cpp
//       src/MIXER/MixerLink.cpp third_party/miniaudio/miniaudio.cpp -ldl -lm -lpthread -o probe_mixer
// The mixer's routing: aseqsend -p "twonk mixer" "F0 7D 67 6D 01 40 00 1E 62 F7" (and 0B 0A for 1E 62 after).
#include "MIXER/MixerLink.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include <pthread.h>
#include <sched.h>
#include <time.h>

int main(int argc, char** argv)
{
    const double seconds = argc > 1 ? std::atof(argv[1]) : 20.0, hz = argc > 2 ? std::atof(argv[2]) : 1000.0;
    constexpr int rate = 48000, block = 256, ch = MixerLink::channels;
    MixerLink link;
    link.setEngineRate(rate);
    for (int i = 0; i < 100 && !link.linked(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (!link.linked()) return std::puts("not linked"), 1;
    sched_param sp{};
    sp.sched_priority = 80;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    std::vector<float> out(block * ch), got;
    const long total = static_cast<long>(seconds * rate), from = rate * 4;   // the sine starts at 4 s
    const double w = 2.0 * 3.14159265358979323846 * hz / rate;
    timespec next{};
    clock_gettime(CLOCK_MONOTONIC, &next);
    for (long n = 0; n < total; n += block) {
        link.pull(block);
        got.insert(got.end(), link.input(0), link.input(0) + block);
        for (int i = 0; i < block; ++i)
            for (int c = 0; c < ch; ++c) out[static_cast<std::size_t>(i * ch + c)] = c == 0 && n + i >= from ? static_cast<float>(0.03 * std::sin(w * static_cast<double>(n + i))) : 0.0f;
        link.push(out.data(), block);
        next.tv_nsec += static_cast<long>(1e9 * block / rate);
        if (next.tv_nsec >= 1000000000) next.tv_nsec -= 1000000000, ++next.tv_sec;
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, nullptr);
    }
    std::printf("%s\n", link.status().c_str());
    float before = 0.0f;
    for (long i = rate * 2; i < from; ++i) before = std::max(before, std::fabs(got[static_cast<std::size_t>(i)]));
    long start = from;
    while (start < total && std::fabs(got[static_cast<std::size_t>(start)]) < 0.004f + before) ++start;
    std::printf("silence before: peak %.6f   round trip %.1f ms\n", static_cast<double>(before), 1000.0 * static_cast<double>(start - from) / rate);
    // the last seconds in short windows: the sine's level and the rest in each, and how far its
    // phase moves from one to the next - the pitch, as the rate follows the clocks
    constexpr long win = 2400;   // 50 ms
    double worst = 200.0, sum = 0.0, last = 0.0, most = 0.0, level = 0.0;
    long count = 0;
    for (long s = total - 10 * rate; s + win <= static_cast<long>(got.size()); s += win) {
        double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0, xx = 0;
        for (long i = 0; i < win; ++i) {
            const double t = w * static_cast<double>(s + i), a = std::sin(t), b = std::cos(t), x = got[static_cast<std::size_t>(s + i)];
            ss += a * a, sc += a * b, cc += b * b, xs += x * a, xc += x * b, xx += x * x;
        }
        const double det = ss * cc - sc * sc, A = (xs * cc - xc * sc) / det, B = (xc * ss - xs * sc) / det;
        const double rest = 10.0 * std::log10(xx / (std::max(0.0, xx - A * xs - B * xc) + 1e-15)), phase = std::atan2(B, A);
        if (count) {
            const double moved = std::remainder(phase - last, 2.0 * 3.14159265358979323846);
            most = std::max(most, std::fabs(1200.0 * std::log2(1.0 + moved / (w * win))));
        }
        last = phase;
        level = 20.0 * std::log10(std::hypot(A, B) / 0.03);
        worst = std::min(worst, rest), sum += rest, ++count;
    }
    std::printf("%.0f Hz: level %+.2f dB   the rest %.1f dB below it (worst 50 ms %.1f)   pitch off by up to %.3f cents\n", hz, level, sum / static_cast<double>(count), worst, most);
    link.stop();
}
