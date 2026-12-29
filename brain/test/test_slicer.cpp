// The LOOP page's SLICER: the kit's edits (chops, cuts, joins, locks, files) and the real cell
// (src/LOOP/SLICER) playing it through the core's stand-in - the right frames of the right slice, a
// slice's own settings, one-shot and released keys, a new sample swapped in while it runs.
#include "LOOP/Slicer.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <thread>
#include <vector>

namespace {

int failures = 0;
void ck(const char* what, bool ok)
{
    std::printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}

constexpr unsigned int frames = 256, rate = 48000;

/// @brief A loop of @p n frames: a ramp (left up, right down), or clicks at @p hits.
Looper::Loop ramp(std::size_t n, double beats = 4.0)
{
    Looper::Loop l;
    l.left.resize(n);
    l.right.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        l.left[i] = static_cast<float>(i) / static_cast<float>(n);
        l.right[i] = -l.left[i];
    }
    l.beats = beats;
    l.name = "RAMP";
    l.computePeaks();
    return l;
}

Looper::Loop clicks(std::size_t n, const std::vector<std::size_t>& hits)
{
    Looper::Loop l;
    l.left.assign(n, 0.0f);
    l.right.assign(n, 0.0f);
    for (std::size_t h : hits)
        for (std::size_t k = 0; k < 2400 && h + k < n; ++k) {   // a 50 ms decaying burst
            const float v = std::exp(-static_cast<float>(k) / 300.0f) * std::sin(static_cast<float>(k) * 0.3f);
            l.left[h + k] = l.right[h + k] = v;
        }
    l.beats = 4.0;
    l.computePeaks();
    return l;
}

bool waitFor(InstrumentCell& s, Slicer& k, const std::function<bool()>& f, int ms)
{
    for (int i = 0; i < ms && !f(); ++i) {
        s.poll(rate);
        k.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return f();
}

unsigned blockNo = 0;
void block(SlicerCell& s, Slicer& k, std::vector<float>& l, std::vector<float>& r)
{
    s.poll(rate);
    k.poll();
    cell::Transport t{};
    t.beatsPerFrame = 2.0 / rate;
    t.tempo = 120.0;
    t.frame = static_cast<std::uint64_t>(frames) * blockNo++;
    s.begin(frames, t);
    if (!s.end(l.data(), r.data(), frames, CellHost::nowNs() + 1000000000)) std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
}

}  // namespace

int main()
{
    // --- the kit's edits, no cell ------------------------------------------------------------------
    {
        SlicerCell c;
        Slicer k(c);
        ck("empty at first", k.empty() && k.count() == 0);
        k.load(ramp(96000), rate);
        ck("a loaded sample is one slice", k.count() == 1 && k.slice(0).start == 0 && k.slice(0).end == 96000);
        k.chopEqual(4);
        bool even = k.count() == 4;
        for (int s = 0; s < k.count(); ++s) even = even && std::abs(static_cast<int>(k.slice(s).start) - s * 24000) <= 100;
        ck("EQUAL: four slices end to end", even && k.slice(3).end == 96000);
        k.join(1);
        ck("JOIN: the second takes in the third", k.count() == 3 && k.slice(1).end == k.slice(2).start);
        const int made = k.cut(60000);
        ck("CUT: a slice made where it was cut", made == 2 && k.slice(2).start == 60000 && k.count() == 4);
        k.move(2, 50000);
        ck("a cut moved, its neighbours with it", k.slice(1).end == 50000 && k.slice(2).start == 50000);
        k.move(2, 10);
        ck("... never past the slice before it", k.slice(2).start > k.slice(1).start);
        ck("a cut where one is refused", k.cut(k.slice(2).start) < 0);
        k.move(2, 50000);

        // the settings: the sample's until a slice locks its own
        k.set(-1, cell::sfPitch, 5.0f);
        ck("a slice has the sample's settings", k.value(1, cell::sfPitch) == 5.0f && !k.locked(1, cell::sfPitch));
        k.set(1, cell::sfPitch, -3.0f);
        ck("... until it locks one", k.value(1, cell::sfPitch) == -3.0f && k.locked(1, cell::sfPitch) && k.value(0, cell::sfPitch) == 5.0f);
        k.set(-1, cell::sfPitch, 7.0f);
        ck("... which the sample's no longer moves", k.value(1, cell::sfPitch) == -3.0f && k.value(0, cell::sfPitch) == 7.0f);
        const int half = k.cut((k.slice(1).start + k.slice(1).end) / 2);
        ck("a cut slice's halves both keep its locks", half == 2 && k.locked(2, cell::sfPitch) && k.value(2, cell::sfPitch) == -3.0f);
        k.set(1, cell::sfLoop, 7.0f);
        ck("a choice is held to its options", k.value(1, cell::sfLoop) == 2.0f);
        k.unlock(1, cell::sfPitch);
        ck("UNLOCK gives it back to the sample", k.value(1, cell::sfPitch) == 7.0f);

        // the files
        const std::string dir = "/tmp/twonk-test-slicer";
        std::filesystem::remove_all(dir);
        std::string error;
        ck("saved", k.save(dir, error));
        SlicerCell c2;
        Slicer back(c2);
        ck("loaded", back.load(dir, rate, error));
        bool same = back.count() == k.count() && back.frames() == k.frames();
        for (int s = 0; same && s < k.count(); ++s)
            same = back.slice(s).start == k.slice(s).start && back.slice(s).lock == k.slice(s).lock && back.value(s, cell::sfPitch) == k.value(s, cell::sfPitch);
        ck("... the same slices, locks and settings", same && back.value(-1, cell::sfPitch) == 7.0f);
        ck("... and the same sample", back.source()->left[1234] == k.source()->left[1234]);

        // the hits
        Slicer h(c);
        h.load(clicks(96000, {0, 20000, 47000, 71000}), rate);
        h.chopTransients(0.5f);
        bool found = h.count() == 4;
        const std::size_t want[] = {0, 20000, 47000, 71000};
        for (int s = 1; found && s < 4; ++s) found = std::abs(static_cast<long>(h.slice(s).start) - static_cast<long>(want[s])) < 600;
        ck("AT HITS: a slice at each hit", found);
        h.chopGrid(1.0);
        ck("ON GRID: a slice a beat", h.count() == 4);
    }

    // --- the cell -----------------------------------------------------------------------------------
    {
        SlicerCell c;
        Slicer k(c);
        const std::size_t n = 96000;
        k.load(ramp(n), rate);
        k.chopEqual(4);
        k.setVelocity(0.0f);   // every key at full level
        k.set(-1, cell::sfAttack, 0.001f);
        ck("the cell starts with a sample", waitFor(c, k, [&] { return c.cell() && c.cell()->live(); }, 5000));
        std::vector<float> l(frames), r(frames);
        for (int i = 0; i < 20; ++i) block(c, k, l, r);   // it takes the kit

        const auto playFrom = [&](int note, std::size_t from, int dir, float& worst) {
            c.noteOn(note, 100);
            block(c, k, l, r);
            worst = 0.0f;
            for (unsigned i = 60; i < frames; ++i) {   // past the attack
                const float want = static_cast<float>(static_cast<double>(from) + dir * static_cast<double>(i)) / static_cast<float>(n);
                worst = std::max({worst, std::fabs(l[i] - want), std::fabs(r[i] + want)});
            }
        };
        float worst = 1.0f;
        playFrom(36 + 2, 48000, 1, worst);
        ck("a key plays its slice from its start", worst < 2e-3f);
        c.noteOff(38);
        for (int i = 0; i < 10; ++i) block(c, k, l, r);
        ck("ONE SHOT: it plays on after the key is let go", std::fabs(l[100]) > 0.4f);
        for (int i = 0; i < 100; ++i) block(c, k, l, r);   // to its end

        // a slice's own: reversed, and not a one-shot
        k.set(1, cell::sfReverse, 1.0f);
        k.set(1, cell::sfOneShot, 0.0f);
        for (int i = 0; i < 5; ++i) block(c, k, l, r);
        playFrom(36 + 1, 48000 - 1, -1, worst);
        ck("a slice's own REVERSE plays it from its end", worst < 2e-3f);
        c.noteOff(37);
        for (int i = 0; i < 40; ++i) block(c, k, l, r);
        bool quiet = true;
        for (unsigned i = 0; i < frames; ++i) quiet = quiet && std::fabs(l[i]) < 1e-3f;
        ck("... and stops when its key is let go", quiet);

        // a new sample, swapped in while it runs: the other bank
        Looper::Loop other = ramp(n);
        for (float& v : other.left) v *= 0.5f;
        for (float& v : other.right) v *= 0.5f;
        k.load(other, rate);
        k.chopEqual(4);
        bool took = waitFor(c, k, [&] {
            block(c, k, l, r);
            auto* port = static_cast<cell::SlicerPort*>(c.extra());
            return port && port->reading.load() == 2 && port->kitTaken.load() == port->kitSeq.load();
        }, 2000);
        ck("a new sample goes to the other bank and is taken", took);
        c.noteOn(36, 100);
        block(c, k, l, r);
        ck("... and is what plays", std::fabs(l[200] - 0.5f * 200.0f / n) < 2e-3f);
        for (int i = 0; i < 400; ++i) block(c, k, l, r);
        auto* port = static_cast<cell::SlicerPort*>(c.extra());
        bool none = port != nullptr;
        for (int v = 0; none && v < cell::slicerVoices; ++v) none = port->voiceAt[v].load() < 0.0f;
        ck("the screen sees no voice once it is done", none);
    }

    std::printf(failures ? "test_slicer: %d FAILED\n" : "test_slicer: ok\n", failures);
    return failures ? 1 : 0;
}
