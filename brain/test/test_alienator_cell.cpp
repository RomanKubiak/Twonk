// The ALIENATOR cell end to end (built next to this test as alienator_test): what it says it is
// (--describe), its texts, its output against alien::Unit run here on the same transport (the
// rhythm's gate on the beat), its meters (the word's bits, the gate) and the LFO.
#include "MIXER/ALIENATOR/Alienator.hpp"
#include "CELLS/CellHost.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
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
constexpr double bpm = 120.0;
constexpr double beatsPerFrame = bpm / 60.0 / 48000.0;

bool waitFor(const std::function<bool()>& f, int ms)
{
    for (int i = 0; i < ms; ++i) {
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return f();
}

void signal(unsigned int block, float* l, float* r)
{
    for (unsigned int i = 0; i < frames; ++i) {
        const double t = (block * frames + i) / 48000.0;
        l[i] = static_cast<float>(0.6 * std::sin(2 * M_PI * 220 * t));
        r[i] = static_cast<float>(0.5 * std::sin(2 * M_PI * 330 * t));
    }
}

/// @brief The transport a block is heard at: running from beat 0.
cell::Transport at(unsigned int block)
{
    cell::Transport t{};
    t.beat = block * frames * beatsPerFrame;
    t.beatsPerFrame = beatsPerFrame;
    t.tempo = bpm;
    t.flags = cell::transportRunning;
    return t;
}

}  // namespace

int main()
{
    // the scan's answer
    {
        FILE* p = popen("./alienator_test --describe", "r");
        CHECK(p != nullptr);
        std::string json;
        char buf[512];
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"alienator\"") != std::string::npos);
        CHECK(json.find("\"category\":\"distortion\"") != std::string::npos);
        CHECK(json.find("\"pairsIn\":1") != std::string::npos);
        CHECK(json.find("\"lfo.target\"") != std::string::npos);
        CHECK(json.find("\"bit.11\"") != std::string::npos);
    }

    CellHost host("alienator", "./alienator_test", 0);
    CHECK(waitFor([&] { return host.live(); }, 3000));
    const auto set = [&](const char* id, float v) {
        const int i = host.paramIndex(id);
        CHECK(i >= 0);
        host.setParam(0, i, v);
    };
    char text[64];
    CHECK(host.paramText(0, host.paramIndex("bits"), text, sizeof text) && std::strcmp(text, "8 BITS") == 0);
    CHECK(host.paramText(0, host.paramIndex("period"), text, sizeof text) && std::strcmp(text, "1/8") == 0);
    CHECK(host.paramText(0, host.paramIndex("lfo.length"), text, sizeof text) && std::strcmp(text, "1 BAR") == 0);

    // BINARY at 3 bits, a coarse rate, the rhythm on a quarter note
    set("mode", 1.0f);
    set("bits", 3.0f);
    set("rate", 0.5f);
    set("rhythm", 1.0f);
    set("period", 4.0f);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(host.paramText(0, host.paramIndex("mode"), text, sizeof text) && std::strcmp(text, "BINARY") == 0);
    CHECK(host.paramText(0, host.paramIndex("rhythm"), text, sizeof text) && std::strcmp(text, "BLINK") == 0);

    alien::Unit ref;
    ref.prepare(48000.0f);
    float v[alien::paramCount] = {};
    v[alien::drive] = 0.3f;
    v[alien::rate] = 0.5f;
    v[alien::mode] = 1.0f / 7.0f;
    v[alien::depth] = 2.0f / 11.0f;
    v[alien::cutoff] = 1.0f;
    v[alien::reso] = 0.2f;
    v[alien::orient] = 1.0f;
    v[alien::output] = 2.0f / 3.0f;
    v[alien::mix] = 1.0f;
    v[alien::rhythm] = 1.0f;
    v[alien::period] = 4.0f / 7.0f;

    std::vector<float> l(frames), r(frames), el(frames), er(frames), pl(frames), pr(frames);
    float worst = 0.0f;
    int gateOn = 0, gateOff = 0, bitsSeen = 0;
    const unsigned int blocks = 375;   // 2 s: four beats
    for (unsigned int b = 0; b < blocks; ++b) {
        signal(b, l.data(), r.data());
        el = l;
        er = r;
        ref.process(el.data(), er.data(), frames, v, at(b).beat, beatsPerFrame, true);
        CHECK(host.process(0, l.data(), r.data(), frames, at(b)));
        if (b > 0)
            for (unsigned int i = 0; i < frames; ++i) worst = std::max({worst, std::fabs(l[i] - pl[i]), std::fabs(r[i] - pr[i])});
        pl = el;
        pr = er;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (b % 8 == 7) {   // the meters, as the panel takes them
            float m[32];
            CHECK(host.takeMeters(0, m, 32) == 16);
            (m[12] > 0.5f ? gateOn : gateOff)++;
            for (int bit = 0; bit < 12; ++bit) bitsSeen |= m[bit] > 0.5f ? 1 << bit : 0;
        }
    }
    std::printf("alienator cell: worst %.2g, gate on %d off %d, bits seen %03x, late %llu\n", static_cast<double>(worst), gateOn, gateOff, bitsSeen,
                static_cast<unsigned long long>(host.lateBlocks()));
    if (host.lateBlocks() == 0) CHECK(worst < 1e-5f);   // the same DSP on the same beat (a late block went out dry)
    CHECK(gateOn > 3 && gateOff > 3);                    // the rhythm's halves on the beat
    CHECK((bitsSeen & 0x200) == 0);                      // BINARY at 3 bits: bit 9 is out
    CHECK((bitsSeen & 0xC00) != 0);                      // the top bits toggle

    // the LFO: on CUTOFF, a square on a half note, deep - the output moves away from the plain one
    // and the lfo meter swings
    set("rhythm", 0.0f);
    set("lfo.depth", 1.0f);
    set("lfo.target", 1.0f);
    set("lfo.shape", 3.0f);
    set("lfo.length", 4.0f);
    set("cutoff", 0.5f);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    float lfoLow = 1.0f, lfoHigh = 0.0f;
    for (unsigned int b = 0; b < blocks; ++b) {
        signal(b, l.data(), r.data());
        CHECK(host.process(0, l.data(), r.data(), frames, at(blocks + b)));
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (b % 8 == 7) {
            float m[32];
            host.takeMeters(0, m, 32);
            lfoLow = std::min(lfoLow, m[13]);
            lfoHigh = std::max(lfoHigh, m[13]);
        }
    }
    std::printf("alienator cell: lfo %.2f .. %.2f\n", static_cast<double>(lfoLow), static_cast<double>(lfoHigh));
    CHECK(lfoLow < 0.1f && lfoHigh > 0.9f);


    // waited for: a fresh cell, synchronous - each block comes back processed in the same call,
    // sample for sample the DSP's on the same beat (heard now, not a block later); its round trip
    {
        CellHost sync("alienator", "./alienator_test", 0);
        CHECK(waitFor([&] { return sync.live(); }, 3000));
        sync.setSynchronous(true);
        const auto setS = [&](const char* id, float val) { sync.setParam(0, sync.paramIndex(id), val); };
        setS("mode", 2.0f);    // FOLD I
        setS("bits", 6.0f);
        setS("rate", 0.6f);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        alien::Unit ref2;
        ref2.prepare(48000.0f);
        float v2[alien::paramCount] = {};
        v2[alien::drive] = 0.3f;
        v2[alien::rate] = 0.6f;
        v2[alien::mode] = 2.0f / 7.0f;
        v2[alien::depth] = 5.0f / 11.0f;
        v2[alien::cutoff] = 1.0f;
        v2[alien::reso] = 0.2f;
        v2[alien::orient] = 1.0f;
        v2[alien::output] = 2.0f / 3.0f;
        v2[alien::mix] = 1.0f;
        v2[alien::period] = 3.0f / 7.0f;
        float worst2 = 0.0f;
        std::int64_t longest = 0, total = 0;
        const unsigned int n = 200;
        for (unsigned int b = 0; b < n; ++b) {
            signal(b, l.data(), r.data());
            el = l;
            er = r;
            ref2.process(el.data(), er.data(), frames, v2, at(b).beat, beatsPerFrame, true);
            CellHost::BlockOptions o;
            const std::int64_t t0 = CellHost::nowNs();
            o.deadlineNs = t0 + 5000000;   // 5 ms: generous for a test machine
            CHECK(sync.process(0, l.data(), r.data(), frames, at(b), o));
            const std::int64_t took = CellHost::nowNs() - t0;
            longest = std::max(longest, took);
            total += took;
            for (unsigned int i = 0; i < frames; ++i) worst2 = std::max({worst2, std::fabs(l[i] - el[i]), std::fabs(r[i] - er[i])});
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::printf("alienator cell, synchronous: worst %.2g, missed %llu, round trip %.0f us mean, %.0f us longest\n", static_cast<double>(worst2),
                    static_cast<unsigned long long>(sync.lateBlocks()), static_cast<double>(total) / n / 1000.0, static_cast<double>(longest) / 1000.0);
        if (sync.lateBlocks() == 0) CHECK(worst2 < 1e-5f);   // no delay: the same block
        CHECK(sync.lateBlocks() < 5);
        // a deadline already gone: the block goes out dry, at once, counted; it goes on from the sample
        // before and is all dry after the 2 ms of the glide
        const std::uint64_t before = sync.lateBlocks();
        const float ended = l[frames - 1];
        signal(n, l.data(), r.data());
        el = l;
        CellHost::BlockOptions gone;
        gone.deadlineNs = CellHost::nowNs() - 1;
        CHECK(sync.process(0, l.data(), r.data(), frames, at(n), gone));
        CHECK(sync.lateBlocks() == before + 1);
        CHECK(std::fabs(l[0] - ended) < 1e-5f);
        const unsigned int glide = std::min(frames, 96u);
        for (unsigned int i = glide; i < frames; ++i) CHECK(l[i] == el[i]);
        CHECK(std::fabs(l[glide - 1] - el[glide - 1]) < 1e-3f);
    }

    std::printf(failures ? "%d FAILED\n" : "test_alienator_cell: all passed\n", failures);
    return failures ? 1 : 0;
}
