// The TUNER insert: its pitch detector on the bench (src/MIXER/TUNER/Detector.hpp) - every note at three
// rates, with overtones louder than the note, in hiss, quiet; what is no pitch; blocks of any
// length - then the cell: the sound untouched, MUTE, its meters and texts.
#include "CELLS/CellHost.hpp"
#include "MIXER/TUNER/Detector.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

constexpr unsigned int frames = 256;
using Signal = std::vector<float>;
using tuner::Detector;

double noteHz(double midi) { return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0); }
double centsOff(float hz, double of) { return hz > 0.0f ? 1200.0 * std::log2(static_cast<double>(hz) / of) : 1e9; }

unsigned int dice = 7;
float noise() { return static_cast<float>((dice = dice * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f; }

/// @brief A plucked string: overtones that die away the faster the higher, the note itself @p root as loud.
Signal pluck(double hz, float rate, float seconds, double root = 1.0, float hiss = 0.0f, double level = 0.3)
{
    Signal x(static_cast<std::size_t>(seconds * rate));
    for (int k = 1; k <= 12 && hz * k < static_cast<double>(rate) * 0.45; ++k) {
        const double a = (k == 1 ? root : 1.0 / k) * level, w = 6.283185307179586 * hz * k / static_cast<double>(rate);
        for (std::size_t i = 0; i < x.size(); ++i) {
            const double t = static_cast<double>(i);
            x[i] += static_cast<float>(a * std::exp(-t / static_cast<double>(rate) * (0.5 + 0.4 * k)) * std::sin(w * t + k * 1.7));
        }
    }
    for (float& s : x) s += hiss * noise();
    return x;
}

/// @brief The readings' worst distance from @p hz in cents once @p after seconds have gone (1e9: none there).
double worst(const Signal& x, float rate, double hz, float after, const std::function<unsigned int()>& size = [] { return frames; })
{
    Detector ear;
    ear.prepare(rate);
    double most = 0.0;
    for (std::size_t i = 0; i < x.size();) {
        const unsigned int n = static_cast<unsigned int>(std::min<std::size_t>(size(), x.size() - i));
        ear.process(&x[i], &x[i], n);
        i += n;
        if (static_cast<float>(i) > after * rate) most = std::max(most, std::fabs(centsOff(ear.frequency(), hz)));
    }
    return most;
}

void listen(Detector& ear, const Signal& x)
{
    for (std::size_t i = 0; i + frames <= x.size(); i += frames) ear.process(&x[i], &x[i], frames);
}

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

}  // namespace

int main()
{
    // every note from a bass's low B to a guitar's highest, each a little off, at each rate
    for (float rate : {44100.0f, 48000.0f, 96000.0f}) {
        double most = 0.0;
        for (int midi = 23; midi <= 88; ++midi) {
            const double hz = noteHz(midi + 0.01 * ((midi * 37) % 90 - 45));
            const double off = worst(pluck(hz, rate, 1.2f), rate, hz, 0.35f);
            if (off > 1.0) std::printf("  %.0f: note %d is %.2f cents off\n", static_cast<double>(rate), midi, off);
            most = std::max(most, off);
        }
        std::printf("at %.0f Hz: worst %.3f cents\n", static_cast<double>(rate), most);
        CHECK(most < 1.0);
    }
    // low strings whose note is weaker than its overtones, or not there at all
    const float rate = 48000.0f;
    for (int midi : {23, 28, 40, 45})
        for (double root : {0.125, 0.0}) CHECK(worst(pluck(noteHz(midi), rate, 1.2f, root), rate, noteHz(midi), 0.4f) < 1.0);
    for (int midi : {40, 64}) {
        const double off = worst(pluck(noteHz(midi), rate, 1.5f, 1.0, 0.02f), rate, noteHz(midi), 0.4f);
        std::printf("note %d in hiss: %.2f cents\n", midi, off);
        CHECK(off < 2.0);
    }
    CHECK(worst(pluck(noteHz(40), rate, 1.0f, 1.0, 0.0f, 0.004), rate, noteHz(40), 0.4f) < 1.0);   // quiet

    // how soon it knows, that a new note is not slid to, and that silence lets go of it
    {
        Detector ear;
        ear.prepare(rate);
        const auto soon = [&](double hz) {
            const Signal x = pluck(hz, rate, 1.0f);
            for (std::size_t i = 0; i + frames <= x.size(); i += frames) {
                ear.process(&x[i], &x[i], frames);
                if (std::fabs(centsOff(ear.frequency(), hz)) < 3.0) return static_cast<double>(i + frames) / static_cast<double>(rate);
            }
            return 9.0;
        };
        const double first = soon(noteHz(40)), second = soon(noteHz(45));
        std::printf("found after %.0f ms, the next string after %.0f ms\n", first * 1000.0, second * 1000.0);
        CHECK(first < 0.25 && second < 0.3);
        listen(ear, Signal(static_cast<std::size_t>(rate), 0.0f));
        CHECK(ear.frequency() == 0.0f);
    }

    // noise is no note; what is not a number does no harm
    {
        Detector ear;
        ear.prepare(rate);
        int said = 0;
        for (int b = 0; b < 800; ++b) {
            float x[frames];
            for (float& s : x) s = 0.5f * noise();
            ear.process(x, x, frames);
            said += ear.frequency() > 0.0f;
        }
        CHECK(said == 0);
        listen(ear, Signal(frames, NAN));
        listen(ear, Signal(frames, INFINITY));
        listen(ear, pluck(noteHz(45), rate, 1.0f));
        CHECK(std::fabs(centsOff(ear.frequency(), noteHz(45))) < 1.0);
    }

    // blocks of any length
    for (float most : {16.0f, 700.0f, 2047.0f})
        CHECK(worst(pluck(noteHz(50), rate, 1.2f), rate, noteHz(50), 0.5f, [&] { return 1u + static_cast<unsigned int>((noise() + 1.0f) * 0.5f * most); }) < 1.0);

    // the cell
    {
        std::string json;
        char buf[512];
        FILE* p = popen("./tuner_test --describe", "r");
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"tuner\"") != std::string::npos && json.find("\"category\":\"tuner\"") != std::string::npos);
        CellHost host("tuner", "./tuner_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("tuning"), text, sizeof text) && std::strcmp(text, "STANDARD") == 0);
        CHECK(host.paramText(0, host.paramIndex("a4"), text, sizeof text) && std::strcmp(text, "440 Hz") == 0);
        CHECK(host.paramText(0, host.paramIndex("string"), text, sizeof text) && std::strcmp(text, "AUTO") == 0);
        const Signal in = pluck(noteHz(40.1), rate, 2.0f);
        bool back = true, same = true, silent = true;
        const std::size_t half = in.size() / 2 / frames * frames;
        for (std::size_t i = 0; i + frames <= in.size(); i += frames) {
            if (i == half) host.setParam(0, host.paramIndex("mute"), 1.0f);
            Signal l(in.begin() + static_cast<std::ptrdiff_t>(i), in.begin() + static_cast<std::ptrdiff_t>(i + frames)), r = l;
            cell::Transport t{};
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            back = host.process(0, l.data(), r.data(), frames, t, o) && back;
            for (unsigned int k = 0; k < frames; ++k) {
                if (i < half) same = same && l[k] == in[i + k] && r[k] == in[i + k];
                else if (i > half + 4 * frames) silent = silent && l[k] == 0.0f && r[k] == 0.0f;
            }
        }
        CHECK(back && same && silent && host.lateBlocks() == 0);
        float m[16] = {};
        CHECK(waitFor([&] { return host.takeMeters(0, m, 16) == 3 && m[0] > 0.0f; }, 1000));   // heard though muted
        std::printf("the cell hears %.3f Hz for %.3f\n", static_cast<double>(m[0]), noteHz(40.1));
        CHECK(std::fabs(centsOff(m[0], noteHz(40.1))) < 1.0 && m[1] > 0.9f);
    }

    // what it costs
    {
        Detector ear;
        ear.prepare(rate);
        const Signal x = pluck(noteHz(40), rate, 4.0f);
        double longest = 0.0, all = 0.0;
        for (std::size_t i = 0; i + frames <= x.size(); i += frames) {
            const auto from = std::chrono::steady_clock::now();
            ear.process(&x[i], &x[i], frames);
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - from).count();
            longest = std::max(longest, us), all += us;
        }
        std::printf("a block of %u: %.0f us, the longest %.0f\n", frames, all / (static_cast<double>(x.size()) / frames), longest);
    }

    if (failures == 0) std::printf("test_tuner: all passed\n");
    return failures == 0 ? 0 : 1;
}
