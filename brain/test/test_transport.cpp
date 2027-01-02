// The transport on the audio clock: the clock and its line against a sample counter, and the
// 303 and the looper keeping time from that line - every step on its exact frame, whatever the
// block sizes, with SHUFFLE and through a tempo change. (The sequencer's own steps are scheduled
// from the same line, frame = line.frameAt(tick), and the engine plays each on its frame.)
#include "TRANSPORT/Clock.hpp"
#include "LOOP/Looper.hpp"
#include "ACID/TB303/Tb303.hpp"
#include "TRANSPORT/Transport.hpp"
#include "TRANSPORT/TransportLine.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int failures = 0;
void check(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}
std::int64_t fakeFrames = 0;   // the "engine's" sample clock
}  // namespace

int main()
{
    // ---- the clock against the sample clock
    Transport transport;
    TransportLine line;
    transport.setFrameSource([] { return fakeFrames; }, [] { return 48000.0; });
    transport.setLine(&line);
    transport.setTempo(120.0);   // a tick is 1000 frames at 48 kHz
    fakeFrames = 10000;
    transport.play();
    const std::int64_t lead = static_cast<std::int64_t>(Clock::leadSeconds * 48000.0);
    TransportLine::Snapshot s = line.read();
    check("a start puts tick 0 a lead ahead of the audio", s.running && s.anchorFrame == 10000 + lead && s.anchorTick == 0.0);
    check("ticks are frames at the tempo: tick 6 (a 16th) 6000 frames on", std::fabs(s.frameAt(6.0) - static_cast<double>(10000 + lead + 6000)) < 1e-6);
    fakeFrames = 10000 + lead + 6500;
    transport.update();
    check("the transport's tick follows the sample clock, not the wall clock", transport.tick() == 6);
    transport.setTempo(60.0);   // re-anchored where it is: tick 6.5, now
    s = line.read();
    check("a tempo change carries on from the tick it is at", std::fabs(s.anchorTick - 6.5) < 1e-9 && s.anchorFrame == fakeFrames);
    check("...and goes on at the new tempo (a tick 2000 frames now)", std::fabs(s.frameAt(7.5) - static_cast<double>(fakeFrames + 2000)) < 1e-6);
    transport.pause();
    s = line.read();
    check("a pause holds the tick it stopped on", !s.running && std::fabs(s.anchorTick - 6.5) < 1e-9);
    fakeFrames += 100000;
    transport.play();
    s = line.read();
    check("a resume carries on from it, a lead ahead", s.running && std::fabs(s.anchorTick - 6.5) < 1e-9 && s.anchorFrame == fakeFrames + lead);
    fakeFrames = 5;   // the audio device restarted: its sample clock from 0 again
    transport.update();
    s = line.read();
    check("a restarted sample clock re-anchors where the transport had got to", s.running && s.anchorFrame == 5 && s.anchorTick >= 6.5);
    transport.stop();
    check("stop: the line stops", !line.read().running);

    // ---- the 303 on the line: every step on its frame, whatever the blocks
    const auto run303 = [](double shuffle, const std::vector<unsigned int>& blocks, std::int64_t anchor, double tempoChangeAt,
                           std::vector<std::uint64_t>& fired) {
        TransportLine ln;
        TransportLine::Snapshot sn;
        sn.running = true, sn.anchorFrame = anchor, sn.anchorTick = 0.0, sn.bpm = 120.0, sn.rate = 48000.0;
        ln.publish(sn);
        Tb303 tb;
        tb.setSampleRate(48000.0);
        tb.setLine(&ln);
        tb.setParam(Tb303::shuffle, static_cast<float>(shuffle));
        tb.setParam(Tb303::length, 16.0f);
        for (int st = 0; st < Tb303::steps; ++st) {
            Tb303::Step step;
            step.gate = true;
            tb.setStep(st, step);
        }
        std::vector<float> out(4096);
        std::uint64_t frame = 0;
        std::uint32_t seen = tb.status().steps;
        std::size_t b = 0;
        bool changed = false;
        while (frame < 200000) {
            if (!changed && static_cast<double>(frame) >= tempoChangeAt) {   // 140 BPM from here, as the clock does
                TransportLine::Snapshot r = ln.read();
                r.anchorTick = r.tickAt(static_cast<std::int64_t>(frame));
                r.anchorFrame = static_cast<std::int64_t>(frame);
                r.bpm = 140.0;
                ln.publish(r);
                changed = true;
            }
            const unsigned int n = blocks[b++ % blocks.size()];
            // block by block, but find each step's sample: a block of one at a time when one is near
            for (unsigned int i = 0; i < n; ++i) {
                tb.render(out.data(), 1, nullptr, frame);
                if (tb.status().steps != seen) {
                    seen = tb.status().steps;
                    fired.push_back(frame);
                }
                ++frame;
            }
        }
        return ln.read();
    };
    std::vector<std::uint64_t> a, c;
    run303(0.0, {1}, 1000, 1e18, a);
    bool exact = a.size() > 20;
    for (std::size_t k = 0; k < a.size(); ++k)
        exact = exact && a[k] == 1000 + 6000 * k;   // a 16th is 6000 frames at 120 BPM
    std::printf("303 steps at frames %llu, %llu, %llu ...\n", a.size() > 0 ? (unsigned long long)a[0] : 0ull,
                a.size() > 1 ? (unsigned long long)a[1] : 0ull, a.size() > 2 ? (unsigned long long)a[2] : 0ull);
    check("the 303 fires every step on its exact frame from the line", exact);
    // swing: odd steps later by SHUFFLE of a step; any block sizes give the same frames
    std::vector<std::uint64_t> sw;
    run303(0.25, {1}, 1000, 1e18, sw);
    bool swung = sw.size() > 10;
    for (std::size_t k = 0; k < sw.size() && k < 10; ++k)
        swung = swung && sw[k] == static_cast<std::uint64_t>(1000 + 6000 * k + (k % 2 ? 1500 : 0));
    check("SHUFFLE: the odd steps a quarter step late, the even ones on the grid", swung);
    std::vector<std::uint64_t> t1, t2;
    run303(0.0, {1}, 1000, 50000.0, t1);
    run303(0.0, {1}, 1000, 50000.0, t2);
    bool smooth = t1 == t2 && t1.size() > 20;
    for (std::size_t k = 1; k < t1.size(); ++k) {
        const std::uint64_t gap = t1[k] - t1[k - 1];
        smooth = smooth && (gap == 6000 || (gap >= 5142 && gap <= 6000) || gap == 5143 || gap == 5142);   // 140 BPM: 5142.9
    }
    check("a tempo change: no step lost or doubled, the new spacing from the next", smooth);

    // the same through the engine's way of calling it: varying blocks, steps landing in them
    {
        TransportLine ln;
        TransportLine::Snapshot sn;
        sn.running = true, sn.anchorFrame = 777, sn.anchorTick = 0.0, sn.bpm = 120.0, sn.rate = 48000.0;
        ln.publish(sn);
        Tb303 tb;
        tb.setSampleRate(48000.0);
        tb.setLine(&ln);
        tb.setParam(Tb303::length, 16.0f);
        Tb303::Step step;
        step.gate = true;
        for (int st = 0; st < Tb303::steps; ++st) tb.setStep(st, step);
        std::vector<float> out(4096);
        const unsigned int sizes[] = {37, 128, 61, 256, 5, 512, 99};
        std::uint64_t frame = 0;
        std::uint32_t seen = tb.status().steps;
        std::vector<std::uint64_t> blocksWithStep;
        for (std::size_t b = 0; frame < 120000; ++b) {
            const unsigned int n = sizes[b % 7];
            tb.render(out.data(), n, nullptr, frame);
            if (tb.status().steps != seen) {
                seen = tb.status().steps;
                blocksWithStep.push_back(frame);   // the block [frame, frame + n) holds a step
            }
            frame += n;
        }
        bool inBlock = blocksWithStep.size() >= 19;
        for (std::size_t k = 0; k < blocksWithStep.size(); ++k) {
            const std::uint64_t due = 777 + 6000 * k;
            inBlock = inBlock && blocksWithStep[k] <= due && due < blocksWithStep[k] + 512;
        }
        check("in blocks of any size each step falls in the block holding its frame", inBlock);
    }

    // held back: its steps are heard in a stretch of ticks only; and a note from outside goes on through its rests
    for (const bool outside : {false, true}) {
        TransportLine ln;
        TransportLine::Snapshot sn;
        sn.running = true, sn.anchorFrame = 0, sn.anchorTick = 96.0, sn.bpm = 120.0, sn.rate = 48000.0;   // from bar 2
        ln.publish(sn);
        Tb303 tb;
        tb.setSampleRate(48000.0);
        tb.setLine(&ln);
        tb.setParam(Tb303::length, 16.0f);
        Tb303::Step step;
        step.gate = !outside;
        for (int st = 0; st < Tb303::steps; ++st) tb.setStep(st, step);
        if (outside) tb.liveNote(48, true, 6000), tb.liveNote(48, false, 42000);
        else tb.setWindow(120.0, 144.0);
        std::vector<float> out(500);
        std::vector<double> loud;   // of each 16th
        for (std::uint64_t frame = 0; frame < 96000; frame += 500) {
            tb.render(out.data(), 500, nullptr, frame);
            if (frame % 6000 == 0) loud.push_back(0.0);
            for (const float v : out) loud.back() = std::max(loud.back(), std::fabs(static_cast<double>(v)));
        }
        bool ok = true;
        for (std::size_t k = 0; k < loud.size() && k < 16; ++k) {
            if (outside ? k >= 2 && k <= 5 : k >= 5 && k <= 7) ok = ok && loud[k] > 0.01;
            if (outside ? k < 1 || k > 9 : k < 4 || k > 10) ok = ok && loud[k] < 0.01;
        }
        check(outside ? "a note from outside sounds on through the 303's rests, till it is let go" : "the 303's pattern is heard in its window only", ok);
        if (!ok) { for (double v : loud) std::printf(" %.3f", v); std::printf("\n"); }
    }

    // ---- the looper's beat from the line
    {
        TransportLine ln;
        TransportLine::Snapshot sn;
        sn.running = true, sn.anchorFrame = 0, sn.anchorTick = 0.0, sn.bpm = 120.0, sn.rate = 48000.0;
        ln.publish(sn);
        Looper looper;
        looper.setLine(&ln);
        looper.endBlock(256, 48000);
        check("the looper's beat is the transport's at the block's end (2.005 beats)", std::fabs(looper.beatNow() - 48256.0 / 24000.0) < 1e-9);
        sn.running = false;
        ln.publish(sn);
        looper.endBlock(256, 48256);
        check("...and holds where it was when the transport stops", std::fabs(looper.beatNow() - 48256.0 / 24000.0) < 1e-9);
    }

    std::printf(failures ? "test_transport: %d FAILED\n" : "test_transport: ok\n", failures);
    return failures ? 1 : 0;
}
