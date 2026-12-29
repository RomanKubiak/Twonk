// Parameter locks from the core to a cell and back out: a value holds from its sample to its last, whatever the
// blocks are, over the one that is set, and is back by itself; notes keep their frames. The cell is this program
// again: its output is its values.
#include "runtime/Cell.hpp"
#include "SAMPLER/CcLocks.hpp"
#include "CELLS/CellHost.hpp"
#include "DRUMS/ParamLock.hpp"
#include "cell/Lock.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "locks");
    d.instances = 1;
    cell::setAudio(d, 0, 2, 0, 0);
    cell::setMidi(d, cell::midiNote, 0);
    cell::addParam(d, "a", "A", "", -10.0f, 10.0f, 1.0f);
    cell::addParam(d, "b", "B", "", 0.0f, 100.0f, 0.0f);
}

/// Out: its first value; its second, plus 1000 on a note's frame.
class Echo final : public cell::Processor {
public:
    void prepare(float) override {}
    void reset() override {}
    void setParams(const float* v, int) override { a = v[0], b = v[1]; }
    void process(const cell::Io& io) override
    {
        for (unsigned int i = 0; i < io.frames; ++i) io.out[0][i] = a, io.out[1][i] = b;
        for (unsigned int m = 0; m < io.midiCount; ++m)
            if ((io.midi[m].bytes[0] & 0xF0) == 0x90 && io.midi[m].frame < io.frames) io.out[1][io.midi[m].frame] += 1000.0f;
    }

private:
    float a = 0.0f, b = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Echo>(); }

struct Event {
    std::uint64_t frame;
    int index;   ///< -1: a note
    float value;
    std::uint32_t frames;
};

/// What the cell gives for @p events sent in blocks of @p sizes, each waited for.
std::vector<float> through(CellHost& host, const std::vector<Event>& events, const std::vector<unsigned int>& sizes, std::size_t total, int channel)
{
    std::vector<float> out, l(4096), r(4096);
    for (std::size_t n = 0; out.size() < total; ++n) {
        const unsigned int frames = sizes[n % sizes.size()];
        const std::uint64_t at = out.size();
        for (const Event& e : events)
            if (e.frame >= at && e.frame < at + frames) {
                const std::uint32_t f = static_cast<std::uint32_t>(e.frame - at);
                if (e.index < 0) CHECK(host.sendMidi(0, {f, {0x90, 60, 100, 0}}));
                else CHECK(host.sendLock(0, f, e.index, e.value, e.frames));
            }
        CHECK(host.beginBlock(0, frames, {}));
        CHECK(host.endBlock(0, l.data(), r.data(), frames, CellHost::nowNs() + 500000000));
        const std::vector<float>& x = channel ? r : l;
        out.insert(out.end(), x.begin(), x.begin() + frames);
    }
    out.resize(total);
    return out;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc > 1) return cell::run(argc, argv, {describe, make});

    // the stutter: the value in the first half of each part
    CHECK(plock::holdsAt(1, 0.99) && plock::holdsAt(4, 0.0) && plock::holdsAt(4, 0.1) && !plock::holdsAt(4, 0.2) && plock::holdsAt(4, 0.25) && !plock::holdsAt(4, 0.99));
    for (int hits = 1; hits <= 16; ++hits)   // as many hits as parts: every one of them has it
        for (int h = 0; h < hits; ++h) CHECK(plock::holdsAt(hits, static_cast<double>(h) / hits));

    // the sampler's controllers
    {
        CcLocks<2> cc;
        CHECK(cc.set(1, 74, 90) == 90);
        CHECK(cc.hold(1, 74, 10, 1) == 10);
        CHECK(cc.set(1, 74, 80) == 10);                     // the hit's own, or the knob, under it
        CHECK(cc.set(0, 74, 33) == 33 && cc.set(1, 71, 5) == 5);   // not another slot's, nor another controller
        CHECK(cc.hold(1, 74, 20, 2) == 20);                 // the next step's, sent before the first is let go
        CHECK(cc.free(1, 74, 1) == 20 && cc.free(1, 74, 2) == 80);
        CHECK(cc.free(1, 74, 7) == 80 && cc.now(0, 74) == 33);
        for (std::uint32_t i = 0; i < 300; ++i) cc.hold(1, 74, 1, 100 + i);
        for (std::uint32_t i = 0; i < 300; ++i) cc.free(1, 74, 100 + i);
        CHECK(cc.now(1, 74) == 80);
    }

    CellHost host("locks", argv[0], 0);
    for (int i = 0; i < 3000 && !host.live(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(host.live());
    host.setSynchronous(true);
    host.setParam(0, 0, 2.0f);
    host.setParam(0, 1, 7.0f);

    const std::vector<Event> events{
        {100, 0, 5.0f, 300}, {100, -1, 0, 0},     // a hit and its lock on one frame
        {400, 0, -3.0f, 100},                     // the next begins where it ends
        {700, 0, 9.0f, 500}, {800, 0, 4.0f, 50},  // one within another: the newest, then the older again
        {700, 1, 50.0f, 10}, {1500, 1, 1e9f, 256}, // another value, and one past its range
        {1500, -1, 0, 0}, {1755, -1, 0, 0}, {1756, -1, 0, 0},
        {2048, 0, 1.5f, 1},                       // a single sample
    };
    constexpr std::size_t total = 3000;
    std::vector<float> a(total, 2.0f), b(total, 7.0f);
    for (const Event& e : events)
        for (std::size_t i = e.frame; e.index >= 0 && i < std::min<std::size_t>(total, e.frame + e.frames); ++i)
            (e.index ? b : a)[i] = e.index ? std::min(e.value, 100.0f) : e.value;
    for (const Event& e : events)
        if (e.index < 0) b[e.frame] += 1000.0f;
    // the first block after a value was set may still have the old one: let them settle
    through(host, {}, {256}, 1024, 0);
    for (const std::vector<unsigned int>& sizes : {std::vector<unsigned int>{256}, {128}, {64, 300, 17, 1}, {1024}}) {
        CHECK(through(host, events, sizes, total, 0) == a);
        const std::vector<float> got = through(host, events, sizes, total, 1);
        CHECK(got == b);
        for (std::size_t i = 0; i < total; ++i)
            if (got[i] != b[i]) std::printf("  blocks of %u: at %zu %g, not %g\n", sizes[0], i, static_cast<double>(got[i]), static_cast<double>(b[i]));
    }
    // the value set anew while a lock is over it: heard once that is over
    {
        const std::vector<float> held = through(host, {{0, 0, 5.0f, 1000}}, {256}, 512, 0);
        host.setParam(0, 0, 3.0f);
        const std::vector<float> after = through(host, {}, {256}, 1024, 0);
        CHECK(held[0] == 5.0f && held[511] == 5.0f && after[1023] == 3.0f);
    }
    // more than there is room for: nothing sticks
    {
        std::vector<Event> many;
        for (int i = 0; i < 90; ++i) many.push_back({static_cast<std::uint64_t>(i * 10), 0, static_cast<float>(i % 9), 700});
        CHECK(through(host, many, {256}, 2048, 0)[2047] == 3.0f);
    }
    std::printf(failures ? "locks: %d FAILED\n" : "locks: ok\n", failures);
    return failures != 0;
}
