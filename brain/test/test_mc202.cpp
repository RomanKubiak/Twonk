// The MC-202: its MicroComposer's timing (48 to a quarter, gate times, ties, CYCLE), CH-2's
// notes out, the session lines, and the synth (pitch, range, sub, filter, accent).
#include "ACID/MC202/Mc202.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

constexpr unsigned rate = 48000, block = 256;

static std::vector<float> run(Mc202& m, float seconds, float keep)
{
    std::vector<float> out, l(block), r(block);
    const int blocks = static_cast<int>(seconds * rate / block);
    const int from = blocks - static_cast<int>(keep * rate / block);
    std::uint64_t frame = 0;
    for (int b = 0; b < blocks; ++b) {
        m.setFrameCounter(frame);
        m.render(l.data(), r.data(), block);
        frame += block;
        if (b >= from) out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}

static float hzOf(const std::vector<float>& x)
{
    int crossings = 0;
    for (std::size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) ++crossings;
    return static_cast<float>(crossings) / (static_cast<float>(x.size()) / rate);
}

static float rms(const std::vector<float>& x)
{
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * v;
    return x.empty() ? 0.0f : static_cast<float>(std::sqrt(s / static_cast<double>(x.size())));
}

/// @brief An MC-202 on its own clock at 120 BPM (a 48th: 500 frames), CH-1 empty.
static void ownClock(Mc202& m)
{
    m.prepare(rate);
    m.on = true;
    m.set(Mc202::sync, 0.0f);
    m.set(Mc202::tempo, 80.0f / 260.0f);   // 40 + 260 k = 120
    m.clearAll();
}

static std::vector<Mc202::OutEvent> drain(Mc202& m)
{
    std::vector<Mc202::OutEvent> v;
    Mc202::OutEvent e;
    while (m.popOut(e)) v.push_back(e);
    return v;
}

static bool near(std::uint64_t a, std::uint64_t b, std::uint64_t tol = 2) { return a + tol >= b && b + tol >= a; }

int main()
{
    // --- CH-2 out: sixteenths (12 = 6000 frames), gates of a quarter, a half, a tie --------------
    {
        Mc202 m;
        ownClock(m);
        m.edit(1, [](Mc202::Channel& c) {
            c.notes[0] = {60, 0, 12, 3};    // STACC: off at 1500
            c.notes[1] = {62, 0, 12, 6};    // NON LEG: on at 6000, off at 9000
            c.notes[2] = {64, 0, 12, 12};   // TIE: into the next
            c.notes[3] = {64, 0, 12, 6};    // the same pitch, tied: no new note-on
            c.count = 4;
        });
        m.set(Mc202::cycle, 0.0f);
        m.running = true;
        run(m, 0.6f, 0.0f);
        const std::vector<Mc202::OutEvent> ev = drain(m);
        ck("CH-2: 3 note-ons and 3 note-offs", ev.size() == 6);
        if (ev.size() == 6) {
            ck("first note on at frame 0", ev[0].velocity > 0 && ev[0].note == 60 && ev[0].frame == 0);
            ck("STACC: off a quarter of the step later (1500)", ev[1].velocity == 0 && near(ev[1].frame, 1500));
            ck("second note on a sixteenth later (6000)", ev[2].velocity > 0 && ev[2].note == 62 && near(ev[2].frame, 6000));
            ck("NON LEG: off half a step later (9000)", ev[3].velocity == 0 && near(ev[3].frame, 9000));
            ck("third on at 12000", ev[4].velocity > 0 && ev[4].note == 64 && near(ev[4].frame, 12000));
            ck("TIE: held through the fourth, off at its gate (21000)", ev[5].velocity == 0 && near(ev[5].frame, 21000));
        }
    }
    // --- CYCLE: it comes round again; without it, it stops ------------------------------------------
    {
        Mc202 m;
        ownClock(m);
        m.edit(1, [](Mc202::Channel& c) { c.notes[0] = {50, 0, 24, 12}; c.count = 1; });   // an eighth: 12000 frames
        m.set(Mc202::cycle, 1.0f);
        m.running = true;
        run(m, 1.0f, 0.0f);   // 48000 frames: 4 times round
        int ons = 0;
        for (const Mc202::OutEvent& e : drain(m)) ons += e.velocity > 0;
        ck("CYCLE: an eighth comes round 4 times in a second at 120", ons == 4);
        m.set(Mc202::cycle, 0.0f);
        m.running = false;
        run(m, 0.05f, 0.0f);
        drain(m);
        m.running = true;
        run(m, 1.0f, 0.0f);
        ons = 0;
        for (const Mc202::OutEvent& e : drain(m)) ons += e.velocity > 0;
        ck("no CYCLE: once, then quiet", ons == 1);
    }
    // --- the transport: SYNC follows its tempo and its start -----------------------------------------
    {
        Mc202 m;
        ownClock(m);
        m.set(Mc202::sync, 1.0f);
        m.transportTempo = 60.0f;   // a 48th: 1000 frames
        m.edit(1, [](Mc202::Channel& c) { c.notes[0] = {50, 0, 12, 6}; c.notes[1] = {52, 0, 12, 6}; c.count = 2; });
        m.running = true;           // ignored while synced
        run(m, 0.2f, 0.0f);
        ck("SYNC: nothing while the transport is stopped", drain(m).empty());
        m.transportRunning = true;
        std::vector<float> l(block), r(block);
        std::uint64_t f = 0;
        for (int b = 0; b < 100; ++b) { m.setFrameCounter(f); m.render(l.data(), r.data(), block); f += block; }
        const std::vector<Mc202::OutEvent> ev = drain(m);
        ck("SYNC: the second note at the transport's tempo (12000 at 60)", ev.size() >= 3 && near(ev[2].frame, 12000));
    }
    // --- the session lines ----------------------------------------------------------------------------
    {
        Mc202 a, b;
        a.edit(1, [](Mc202::Channel& c) { c.notes[0] = {70, Mc202::accentFlag | Mc202::portaFlag, 32, 8}; c.count = 1; });
        const std::string text = a.capture();
        b.clearAll();
        std::size_t start = 0;
        while (start < text.size()) {
            const std::size_t end = text.find('\n', start);
            b.apply(text.substr(start, end - start));
            start = end + 1;
        }
        const Mc202::Note& n = b.channel(1).notes[0];
        ck("session: CH-1's factory line comes back", b.channel(0).count == 16);
        ck("session: CH-2's note, its step, gate and flags", b.channel(1).count == 1 && n.pitch == 70 && n.step == 32 && n.gate == 8 && n.flags == 3);
    }
    // --- the synth: pitch, RANGE, the sub -------------------------------------------------------------
    {
        Mc202 m;
        m.prepare(rate);
        m.on = true;
        m.set(Mc202::sync, 0.0f);
        m.set(Mc202::vcfFreq, 1.0f);
        m.set(Mc202::vcfRes, 0.0f);
        m.set(Mc202::vcfEnv, 0.0f);
        m.set(Mc202::vcfKybd, 0.0f);
        m.set(Mc202::envS, 1.0f);
        m.set(Mc202::portamento, 0.0f);
        m.noteOn(45, 100);   // A2: 110 Hz at 8'
        const float a8 = hzOf(run(m, 0.6f, 0.4f));
        ck("A2 at 8' is 110 Hz", std::fabs(a8 - 110.0f) < 3.0f);
        m.set(Mc202::vcoRange, 0.0f);   // 2': two octaves up
        const float a2 = hzOf(run(m, 0.3f, 0.2f));
        ck("RANGE 2' is two octaves up (440 Hz)", std::fabs(a2 - 440.0f) < 8.0f);
        m.set(Mc202::vcoRange, 2.0f);
        m.set(Mc202::mixSaw, 0.0f);
        m.set(Mc202::mixSub, 1.0f);
        m.set(Mc202::subMode, 0.0f);
        const float s1 = hzOf(run(m, 0.6f, 0.4f));
        ck("SUB 1 OCT alone: 55 Hz", std::fabs(s1 - 55.0f) < 3.0f);
        m.set(Mc202::subMode, 1.0f);
        const float s2 = hzOf(run(m, 0.6f, 0.4f));
        ck("SUB 2 OCT alone: 27.5 Hz", std::fabs(s2 - 27.5f) < 2.5f);
        m.noteOff(45);
        run(m, 1.0f, 0.1f);
        ck("released: silent", rms(run(m, 0.2f, 0.1f)) < 1e-3f);
    }
    // --- the filter and the accent ----------------------------------------------------------------------
    {
        const auto level = [](float freq, bool accented) {
            Mc202 m;
            m.prepare(rate);
            m.on = true;
            m.set(Mc202::sync, 0.0f);
            m.set(Mc202::vcfFreq, freq);
            m.set(Mc202::vcfEnv, 0.0f);
            m.set(Mc202::vcfRes, 0.0f);
            m.set(Mc202::envS, 1.0f);
            m.clearAll();
            m.edit(0, [&](Mc202::Channel& c) { c.notes[0] = {48, static_cast<std::uint8_t>(accented ? Mc202::accentFlag : 0), 192, 192}; c.count = 1; });
            m.running = true;
            return rms(run(m, 0.5f, 0.2f));
        };
        ck("VCF FREQ down darkens (quieter)", level(0.2f, false) < 0.5f * level(0.8f, false));
        ck("an accented note is louder", level(0.6f, true) > 1.2f * level(0.6f, false));
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall ok\n", fails);
    return fails ? 1 : 0;
}
