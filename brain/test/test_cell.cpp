// The cell IPC end to end, against the real stardust_lpd (built next to this test as
// stardust_lpd_test): its output, one block late, sample for sample against StardustCore run here;
// its descriptor, texts and meters; a cell killed, then one frozen, each started again with its
// values; dry blocks while it is down.
#include "CELLS/CellHost.hpp"
#include "MIXER/STARDUST_LPD/StardustCore.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

bool waitFor(const std::function<bool()>& f, int ms)
{
    for (int i = 0; i < ms; ++i) {
        if (f())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return f();
}

/// @brief A test signal: two sines and a little noise, loud enough to make the compressors work.
void signal(unsigned int block, float* l, float* r)
{
    static unsigned int seed = 7;
    for (unsigned int i = 0; i < frames; ++i) {
        const double t = (block * frames + i) / 48000.0;
        seed = seed * 1664525u + 1013904223u;
        const float n = static_cast<float>((seed >> 9) & 0x3fff) / 16384.0f - 0.5f;
        l[i] = static_cast<float>(0.7 * std::sin(2 * M_PI * 110 * t)) + 0.05f * n;
        r[i] = static_cast<float>(0.6 * std::sin(2 * M_PI * 3000 * t)) - 0.05f * n;
    }
}

struct Setting {
    const char* id;
    float value;   // as the core holds it (a rotator: its index)
    int core;
};
const Setting settings[] = {
    {"mb.thresh", 0.6f, stardust::MbThr}, {"mb.ratio", 0.6f, stardust::MbRatio}, {"wb.output", 0.55f, stardust::WbOut},
    {"bass.phase", 3.0f, stardust::BassRot}, {"stereo.wide", 0.8f, stardust::Wide},
};

void applyRef(stardust::Core& ref)
{
    for (const Setting& s : settings) ref.p[s.core] = s.core == stardust::BassRot ? s.value / 3.0f : s.value;
    ref.update();
}

/// @brief Run @p blocks blocks through instance 0, giving the cell time for each, and compare each
///        with @p ref fed the same. Returns the largest difference.
float runAndCompare(CellHost& host, stardust::Core& ref, unsigned int first, unsigned int blocks)
{
    std::vector<float> l(frames), r(frames), el(frames), er(frames), pl(frames), pr(frames);
    float worst = 0.0f;
    bool havePrev = false;
    for (unsigned int b = 0; b < blocks; ++b) {
        signal(first + b, l.data(), r.data());
        for (unsigned int i = 0; i < frames; ++i) ref.tick(l[i], r[i], el[i], er[i]);
        CHECK(host.process(0, l.data(), r.data(), frames));
        if (havePrev)   // this call's output is the block before
            for (unsigned int i = 0; i < frames; ++i) worst = std::max({worst, std::fabs(l[i] - pl[i]), std::fabs(r[i] - pr[i])});
        pl = el;
        pr = er;
        havePrev = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(3));   // the cell's turn
    }
    return worst;
}

}  // namespace

int main()
{
    CellHost host("stardust_lpd", "./stardust_lpd_test", 0);

    // nothing yet: the block passes untouched
    {
        float l[frames] = {0.5f}, r[frames] = {0.25f};
        CHECK(!host.process(0, l, r, frames));
        CHECK(l[0] == 0.5f && r[0] == 0.25f);
    }
    CHECK(waitFor([&] { return host.live(); }, 3000));
    CHECK(host.generation() == 1);
    CHECK(host.instances() == 1);
    CHECK(host.paramIndex("bass.freq") >= 0);
    CHECK(host.paramIndex("no.such") < 0);
    const int pid = host.pid();
    CHECK(pid > 0);

    for (const Setting& s : settings) host.setParam(0, host.paramIndex(s.id), s.value);

    stardust::Core ref;
    ref.prepare(48000);
    applyRef(ref);
    {
        // the first block goes straight through (nothing before it), then each comes back a block late
        std::vector<float> l(frames), r(frames);
        signal(0, l.data(), r.data());
        std::vector<float> l0 = l;
        CHECK(host.process(0, l.data(), r.data(), frames));
        CHECK(l == l0);
        std::vector<float> el(frames), er(frames);
        for (unsigned int i = 0; i < frames; ++i) ref.tick(l0[i], r[i], el[i], er[i]);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        signal(1, l.data(), r.data());
        std::vector<float> l1 = l, r1 = r;
        CHECK(host.process(0, l.data(), r.data(), frames));
        float d = 0.0f;
        for (unsigned int i = 0; i < frames; ++i) d = std::max({d, std::fabs(l[i] - el[i]), std::fabs(r[i] - er[i])});
        std::printf("block 0 through the cell: largest difference %g\n", static_cast<double>(d));
        CHECK(d == 0.0f);
        for (unsigned int i = 0; i < frames; ++i) ref.tick(l1[i], r1[i], el[i], er[i]);   // block 1, still out
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        // block 1's output arrives with block 2; runAndCompare starts afresh, so take it here
        signal(2, l.data(), r.data());
        std::vector<float> l2 = l, r2 = r;
        CHECK(host.process(0, l.data(), r.data(), frames));
        d = 0.0f;
        for (unsigned int i = 0; i < frames; ++i) d = std::max({d, std::fabs(l[i] - el[i]), std::fabs(r[i] - er[i])});
        CHECK(d == 0.0f);
        for (unsigned int i = 0; i < frames; ++i) ref.tick(l2[i], r2[i], el[i], er[i]);   // block 2, still out
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        signal(3, l.data(), r.data());
        const std::vector<float> l3 = l, r3 = r;
        CHECK(host.process(0, l.data(), r.data(), frames));
        d = 0.0f;
        for (unsigned int i = 0; i < frames; ++i) d = std::max({d, std::fabs(l[i] - el[i]), std::fabs(r[i] - er[i])});
        CHECK(d == 0.0f);
        // block 3 is out now; the reference takes the same and goes on
        for (unsigned int i = 0; i < frames; ++i) ref.tick(l3[i], r3[i], el[i], er[i]);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    {
        // 300 more blocks (1.6 s), bit for bit (block 3's output, which comes back with the
        // first of them, is not compared)
        const float worst = runAndCompare(host, ref, 4, 300);
        std::printf("300 blocks through the cell: largest difference %g, late %llu\n", static_cast<double>(worst),
                    static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst == 0.0f);
    }

    char text[32];
    CHECK(host.paramText(0, host.paramIndex("mb.ratio"), text, sizeof text) && std::strcmp(text, "2.50:1") == 0);
    std::printf("mb.ratio reads \"%s\"\n", text);
    CHECK(host.paramText(0, host.paramIndex("bass.phase"), text, sizeof text) && std::strcmp(text, "8 POLE") == 0);
    CHECK(host.paramText(0, host.paramIndex("treble.gain"), text, sizeof text) && std::strcmp(text, "3.00 dB") == 0);   // never set: the default
    float meters[16];
    CHECK(host.takeMeters(0, meters, 16) == 13);
    std::printf("meters: in %.3f %.3f, band 1 gain %.3f, out %.3f %.3f\n", static_cast<double>(meters[0]), static_cast<double>(meters[1]),
                static_cast<double>(meters[2]), static_cast<double>(meters[11]), static_cast<double>(meters[12]));
    CHECK(meters[0] > 0.5f && meters[2] < 1.0f && meters[11] > 0.0f);

    // waited for, and now and then too late: that block is dry, joined on without a jump; late again and again, it is a
    // block behind by itself
    {
        host.setSynchronous(true), host.restartPipe(0);
        float last = 0.0f, jump = 0.0f, dry = 0.0f, off = 0.0f;
        const auto play = [&](unsigned int block, bool late) {
            std::vector<float> l(frames), r(frames);
            for (unsigned int i = 0; i < frames; ++i) l[i] = r[i] = 0.5f * std::sin(static_cast<float>((block * frames + i) % 480) * 6.2831853f / 480.0f);
            const std::vector<float> in = l;
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + (late ? 0 : 1000000000);
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            if (block > 0) jump = std::max(jump, std::fabs(l[0] - last));
            for (unsigned int i = 1; i < frames; ++i) jump = std::max(jump, std::fabs(l[i] - l[i - 1]));
            for (unsigned int i = 96; late && i < frames; ++i) dry = std::max(dry, std::fabs(l[i] - in[i]));
            for (unsigned int i = 96; !late && i < frames; ++i) off = std::max(off, std::fabs(l[i] - in[i]));
            last = l[frames - 1];
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        };
        const std::uint64_t before = host.lateBlocks();
        for (unsigned int b = 0; b < 100; ++b) play(b, b % 20 == 10);
        const auto missed = static_cast<unsigned>(host.lateBlocks() - before);
        std::printf("%u of 100 blocks too late: largest step %.4f; a late one dry to %g, the others %.2f from it\n", missed, static_cast<double>(jump),
                    static_cast<double>(dry), static_cast<double>(off));
        CHECK(missed == 5 && jump < 0.04f && dry == 0.0f && off > 0.1f && host.isSynchronous() && !host.fellBehind());
        for (unsigned int b = 100; b < 130; ++b) play(b, true);
        CHECK(!host.isSynchronous() && host.fellBehind() && jump < 0.04f);
        CHECK(waitFor([&] { return host.lastEvent().find("a block behind") != std::string::npos; }, 1000));
        const std::uint64_t then = host.lateBlocks();
        for (unsigned int b = 130; b < 160; ++b) play(b, false);
        CHECK(host.lateBlocks() == then && jump < 0.04f);
        std::printf("then: %s; largest step %.4f\n", host.lastEvent().c_str(), static_cast<double>(jump));
        host.setSynchronous(false);
        CHECK(!host.fellBehind());
        host.restartPipe(0);
        std::vector<float> l(frames), r(frames);   // as it was found: a block on its way
        for (int i = 0; i < 2; ++i) host.process(0, l.data(), r.data(), frames), std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }

    // killed: dry blocks, one block late, until it is back; then the same values, a fresh state
    kill(pid, SIGKILL);
    CHECK(waitFor([&] { return !host.live(); }, 1000));
    {
        std::vector<float> l(frames), r(frames), l0;
        signal(1000, l.data(), r.data());
        l0 = l;
        CHECK(host.process(0, l.data(), r.data(), frames));
        signal(1001, l.data(), r.data());
        CHECK(host.process(0, l.data(), r.data(), frames));
        CHECK(l == l0);   // block 1000, dry
    }
    CHECK(waitFor([&] { return host.live(); }, 3000));
    CHECK(host.generation() == 2 && host.restarts() == 1 && host.pid() != pid);
    std::printf("after a kill: %s\n", host.lastEvent().c_str());
    {
        stardust::Core fresh;
        fresh.prepare(48000);
        applyRef(fresh);
        // restartPipe starts the pipeline afresh, and the cell's state with it
        host.restartPipe(0);
        const float worst = runAndCompare(host, fresh, 2000, 100);
        std::printf("100 blocks after the restart: largest difference %g\n", static_cast<double>(worst));
        CHECK(worst == 0.0f);
    }

    // frozen: no heartbeat, killed and started again
    const int pid2 = host.pid();
    kill(pid2, SIGSTOP);
    CHECK(waitFor([&] { return host.live() && host.pid() != pid2 && host.pid() != 0; }, 5000));
    std::printf("after a freeze: restarts %u\n", host.restarts());
    CHECK(host.restarts() == 2);

    if (failures == 0)
        std::printf("test_cell: all passed\n");
    return failures == 0 ? 0 : 1;
}
