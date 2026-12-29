// The core's LFOs and envelopes: synced times land on the beat, stages last what they say and
// travel the way their curves say, and a route moves an effect's value.
#include "AUDIO/Effects.hpp"
#include "MOD/ModEngine.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int fails = 0;
void ck(const char* what, bool ok)
{
    std::printf("%-72s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
constexpr unsigned rate = 48000, block = 128;
}  // namespace

int main()
{
    // --- a synced LFO: a saw over a beat is the beat's fraction, wherever the transport is
    {
        ModEngine m;
        m.prepare(rate);
        m.lfo[0].shape = ModEngine::sawUp;
        m.lfo[0].sync = true;
        m.lfo[0].division = 9;   // 1/4: a beat
        m.lfo[0].unipolar = true;
        const double bpf = 120.0 / 60.0 / rate;
        double beat = 37.25;     // somewhere in the song
        m.process(block, beat, bpf, true);
        ck("a synced LFO's phase is the transport's beat over its note value", std::fabs(m.buffer(0)[0] - 0.25f) < 1e-3f);
        ck("...and moves with it", std::fabs(m.buffer(0)[block - 1] - static_cast<float>(0.25 + bpf * (block - 1))) < 1e-3f);
    }
    // --- a free LFO at audio rate: 1 kHz is 48 samples a cycle
    {
        ModEngine m;
        m.prepare(rate);
        m.lfo[1].shape = ModEngine::square;
        m.lfo[1].hz = 1000.0f;
        int flips = 0;
        float last = 0.0f;
        for (int b = 0; b < 375; ++b) {   // a second
            m.process(block, 0.0, 0.0, false);
            for (unsigned i = 0; i < block; ++i) {
                const float v = m.buffer(1)[i];
                if (last != 0.0f && v != last) ++flips;
                last = v;
            }
        }
        std::printf("1 kHz square: %d edges in a second\n", flips);
        ck("an LFO runs at audio rate (1 kHz: 2000 edges a second)", std::abs(flips - 2000) <= 2);
    }
    // --- an envelope: up in 10 ms, down to 60 % in 100 ms, then 0 in 100 ms - started by PLAY
    {
        ModEngine m;
        m.prepare(rate);
        ModEngine::Env& e = m.env[0];
        e.stages = 3;
        e.trigger = ModEngine::transportStart;
        const float levels[3] = {1.0f, 0.6f, 0.0f}, times[3] = {0.01f, 0.1f, 0.1f};
        for (int s = 0; s < 3; ++s) e.stage[static_cast<std::size_t>(s)].level = levels[s], e.stage[static_cast<std::size_t>(s)].seconds = times[s];
        std::vector<float> out;
        for (int b = 0; b < 100; ++b) {
            m.process(block, 0.0, 120.0 / 60.0 / rate, true);
            out.insert(out.end(), m.buffer(ModEngine::lfoCount), m.buffer(ModEngine::lfoCount) + block);
        }
        ck("a stage reaches its level at its time (the top at 10 ms)", std::fabs(out[480] - 1.0f) < 0.01f && out[240] > 0.45f && out[240] < 0.55f);
        ck("...the next stage at its own (60 % at 110 ms)", std::fabs(out[480 + 4800] - 0.6f) < 0.01f);
        ck("...and the last ends where it says (0 at 210 ms, and stays)", out[10080 + 10] < 0.001f && out[12000] < 0.001f);
        // looped from stage 2: it keeps going between 60 % and 0
        e.loop = true;
        e.loopFrom = 1;
        m.trigger(0);
        float low = 1.0f, high = 0.0f;
        for (int b = 0; b < 200; ++b) {
            m.process(block, 0.0, 120.0 / 60.0 / rate, true);
            if (b > 80)
                for (unsigned i = 0; i < block; ++i) low = std::min(low, m.buffer(ModEngine::lfoCount)[i]), high = std::max(high, m.buffer(ModEngine::lfoCount)[i]);
        }
        ck("a looped envelope goes round from its loop stage", low < 0.05f && high > 0.55f && high < 0.65f);
    }
    // --- envelope triggers on the transport's grid: every beat, on the beat
    {
        ModEngine m;
        m.prepare(rate);
        ModEngine::Env& e = m.env[1];
        e.stages = 2;
        e.trigger = ModEngine::beat;
        e.stage[0].level = 1.0f, e.stage[0].seconds = 0.05f;   // up and back down, well inside a beat
        e.stage[1].level = 0.0f, e.stage[1].seconds = 0.05f;
        const double bpf = 120.0 / 60.0 / rate;
        int starts = 0, firstAt = -1;
        float last = 0.0f;
        double beat = 0.1;
        for (int b = 0; b < 375; ++b) {   // a second: beats 1 and 2 pass at 120 BPM
            m.process(block, beat, bpf, true);
            for (unsigned i = 0; i < block; ++i) {
                const float v = m.buffer(ModEngine::lfoCount + 1)[i];
                if (last == 0.0f && v > 0.0f) {
                    if (firstAt < 0) firstAt = b * static_cast<int>(block) + static_cast<int>(i);
                    ++starts;
                }
                last = v;
            }
            beat += bpf * block;
        }
        std::printf("every beat: %d starts, the first at sample %d (beat 1 is at %d)\n", starts, firstAt, static_cast<int>(0.9 / bpf));
        ck("EVERY BEAT starts it on each beat the transport passes", starts == 2 && std::abs(firstAt - static_cast<int>(0.9 / bpf)) <= 2);
    }
    // --- curves
    ck("BEND 0 is a straight line", std::fabs(ModEngine::travel(ModEngine::bend, 0.0f, 0.3f) - 0.3f) < 1e-6f);
    ck("BEND up starts slow, BEND down starts fast", ModEngine::travel(ModEngine::bend, 0.8f, 0.5f) < 0.2f && ModEngine::travel(ModEngine::bend, -0.8f, 0.5f) > 0.8f);
    ck("an S-curve is half way at half time and eased at both ends",
       std::fabs(ModEngine::travel(ModEngine::sCurve, 0.0f, 0.5f) - 0.5f) < 1e-4f && ModEngine::travel(ModEngine::sCurve, 0.0f, 0.1f) < 0.1f);
    ck("STEP is there at once, HOLD only at the end",
       ModEngine::travel(ModEngine::step, 0.0f, 0.01f) == 1.0f && ModEngine::travel(ModEngine::hold, 0.0f, 0.99f) == 0.0f);
    // --- a route moves an effect's value: a strip EQ's HIGH CUT, its mean over the block (an
    //     insert's go to its cell the same way, CellRack)
    {
        const auto level = [&](float depth) {
            fx::Slot slot;
            slot.setStrip(true);
            slot.setSampleRate(static_cast<float>(rate));
            slot.setType(fx::eq);
            for (int v = 0; v < fx::eqValueCount; ++v) slot.setParam(v, fx::eqDefaults[v]);   // HIGH CUT off
            std::vector<float> mod(block, 1.0f);
            double sum = 0.0;
            for (unsigned b = 0; b < 40; ++b) {
                std::vector<float> l(block), r(block);
                for (unsigned i = 0; i < block; ++i)
                    l[i] = r[i] = 0.3f * std::sin(6.2831853f * 5000.0f * static_cast<float>(b * block + i) / static_cast<float>(rate));
                slot.setMod(fx::eqHighCut, depth, mod.data());   // HIGH CUT moved by depth (1: the source's mean)
                slot.process(l.data(), r.data(), block);
                if (b >= 20)
                    for (float v : l) sum += static_cast<double>(v) * v;
            }
            return sum;
        };
        const double open = level(0.0f), closed = level(-0.8f);
        ck("an effect takes a route's modulation (a strip EQ's HIGH CUT down: 5 kHz quieter)", closed < open * 0.25);
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
