// The Pro-One (keys, gate, oscillators, filter, arpeggiator, sequencer) and the Tone Bender.
#include "ProOne.hpp"
#include "ToneBender.hpp"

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

/// @brief Render @p seconds; the samples of the last @p keep seconds come back.
static std::vector<float> run(ProOne& p, float seconds, float keep = 0.5f)
{
    std::vector<float> out, l(block), r(block);
    const int blocks = static_cast<int>(seconds * rate / block);
    const int from = blocks - static_cast<int>(keep * rate / block);
    for (int b = 0; b < blocks; ++b) {
        p.render(l.data(), r.data(), block);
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

/// @brief A plain patch: OSC A's saw alone, the filter open, the amplifier held.
static void plain(ProOne& p)
{
    p.prepare(rate);
    p.on.store(true);
    p.set(ProOne::mixB, 0.0f);
    p.set(ProOne::modLfoAmount, 0.0f);
    p.set(ProOne::cutoff, 1.0f);
    p.set(ProOne::resonance, 0.0f);
    p.set(ProOne::aSustain, 1.0f);
}

int main()
{
    // --- the oscillators and the keys -------------------------------------------------------------
    {
        static ProOne p;
        plain(p);
        p.noteOn(57, 100);   // A, 220 Hz
        const float hz = hzOf(run(p, 0.6f));
        std::printf("a held A3: %.1f Hz\n", static_cast<double>(hz));
        ck("OSC A plays the key (220 Hz)", std::fabs(hz - 220.0f) < 4.0f);
        p.set(ProOne::aOctave, 2.0f);
        const float up = hzOf(run(p, 0.3f, 0.25f));
        ck("OCTAVE up a step: an octave up", std::fabs(up - 440.0f) < 8.0f);
        p.set(ProOne::aOctave, 1.0f);
        p.noteOn(45, 100);   // a lower key too: NORMAL plays the lowest held
        run(p, 0.1f);
        ck("NORMAL: 45 and 57 held, 45 sounds", p.noteShown() == 45);
        p.set(ProOne::retrig, 1.0f);
        p.noteOn(52, 100);
        run(p, 0.1f);
        ck("RETRIG: the last key played sounds", p.noteShown() == 52);
        p.allNotesOff();
        run(p, 0.6f);
        ck("all keys up: the gate closes", !p.gateShown());
    }
    // --- the filter sings, DRONE holds the gate ----------------------------------------------------
    {
        static ProOne p;
        plain(p);
        p.set(ProOne::mixA, 0.0f);
        p.set(ProOne::cutoff, 0.6f);
        p.set(ProOne::resonance, 1.0f);
        p.set(ProOne::drone, 1.0f);
        const std::vector<float> x = run(p, 1.0f);
        std::printf("no oscillators, resonance 10, DRONE: %.3f rms at %.0f Hz\n", static_cast<double>(rms(x)), static_cast<double>(hzOf(x)));
        ck("the filter self-oscillates with nothing in it", rms(x) > 0.02f);
        ck("DRONE: the gate is on with no key", p.gateShown());
    }
    // --- the arpeggiator: UP over the keys held ------------------------------------------------------
    {
        static ProOne p;
        plain(p);
        p.set(ProOne::lfoFreq, 0.7f);   // about 5 Hz
        p.set(ProOne::arpMode, 0.0f);
        p.noteOn(48, 100);
        p.noteOn(52, 100);
        p.noteOn(55, 100);
        int seen[3] = {0, 0, 0};
        for (int k = 0; k < 120; ++k) {
            run(p, 0.02f, 0.0f);
            const int n = p.noteShown();
            if (p.gateShown()) seen[0] += n == 48, seen[1] += n == 52, seen[2] += n == 55;
        }
        ck("ARPEGGIATE UP: each key held gets its turn", seen[0] > 0 && seen[1] > 0 && seen[2] > 0);
    }
    // --- the sequencer: record, a rest, play, transpose, the 40 notes shared ----------------------
    {
        static ProOne p;
        plain(p);
        std::array<int, ProOne::memorySize> m{};
        int l1 = 0, l2 = 0;
        p.memory(m, l1, l2);
        ck("the factory memory: 20 notes in each bank", l1 == 20 && l2 == 20);
        p.set(ProOne::seqBank, 0.0f);   // SEQ 1
        p.set(ProOne::seqRecord, 1.0f);
        run(p, 0.05f, 0.0f);            // a new take: SEQ 1 empty
        for (int n : {50, 52, 53}) {
            p.noteOn(n, 100);
            run(p, 0.05f, 0.0f);
            p.noteOff(n);
            run(p, 0.05f, 0.0f);
        }
        p.set(ProOne::seqRecord, 0.0f);   // RECORD - PLAY - RECORD: a rest
        run(p, 0.1f, 0.0f);
        p.set(ProOne::seqRecord, 1.0f);
        run(p, 0.05f, 0.0f);
        p.memory(m, l1, l2);
        std::printf("recorded: SEQ 1 %d (%d %d %d %d), SEQ 2 %d\n", l1, m[0], m[1], m[2], m[3], l2);
        ck("three notes and a rest in SEQ 1, SEQ 2 kept", l1 == 4 && m[0] == 50 && m[2] == 53 && m[3] == ProOne::rest && l2 == 20);
        // play it, and a key transposes it
        p.set(ProOne::seqRecord, 0.0f);
        p.set(ProOne::lfoFreq, 0.8f);
        int high = 0;
        p.noteOn(60, 100);   // C2: up an octave from C1
        for (int k = 0; k < 100; ++k) {
            run(p, 0.02f, 0.0f);
            if (p.gateShown() && p.noteShown() >= 62) ++high;
        }
        ck("SEQ 1 plays, transposed an octave by C2", high > 0 && p.stepShown() >= 0);
        // fill SEQ 2 past the room: it takes SEQ 1's notes
        p.noteOff(60);
        p.set(ProOne::seqBank, 2.0f);
        p.set(ProOne::seqRecord, 1.0f);
        run(p, 2.0f, 0.0f);   // long after PLAY: a new take
        for (int k = 0; k < 40; ++k) {
            p.noteOn(40 + k % 20, 100);
            run(p, 0.01f, 0.0f);
            p.noteOff(40 + k % 20);
            run(p, 0.01f, 0.0f);
        }
        p.memory(m, l1, l2);
        std::printf("SEQ 2 recorded 40: SEQ 1 %d, SEQ 2 %d\n", l1, l2);
        ck("forty in SEQ 2: SEQ 1 given up", l1 == 0 && l2 == 40);
        p.noteOn(70, 100);
        run(p, 0.01f, 0.0f);
        p.memory(m, l1, l2);
        ck("the 41st note: SEQ 2 starts again with it", l2 == 1 && m[0] == 70);
    }
    // --- the Tone Bender ---------------------------------------------------------------------------------
    {
        const auto play = [](float attack, float gate, float lo, float hi, float amp, float hz) {
            ToneBender t;
            t.init(48000.0f);
            t.set(attack, 0.5f, 0.7f, gate, lo, hi);
            std::vector<float> y;
            for (int i = 0; i < 48000; ++i) {
                const float v = t.process(amp * std::sin(6.2831853f * hz * static_cast<float>(i) / 48000.0f));
                if (i > 24000) y.push_back(v);
            }
            return y;
        };
        const auto peakOver = [](const std::vector<float>& y) {
            float pk = 0.0f;
            for (float v : y) pk = std::fmax(pk, std::fabs(v));
            return pk / std::fmax(rms(y), 1e-9f);
        };
        const std::vector<float> soft = play(0.05f, 0, 0, 0, 0.3f, 200.0f), hard = play(1.0f, 0, 0, 0, 0.3f, 200.0f);
        std::printf("tone bender: crest %.2f at ATTACK 0.05, %.2f at 1\n", static_cast<double>(peakOver(soft)), static_cast<double>(peakOver(hard)));
        ck("ATTACK up: squarer (the crest factor falls toward 1)", peakOver(hard) < peakOver(soft) && peakOver(hard) < 1.25f);
        const float open = rms(play(1.0f, 0, 0, 0, 0.0005f, 200.0f)), gated = rms(play(1.0f, 0.6f, 0, 0, 0.0005f, 200.0f));
        std::printf("a whisper in: %.4f open, %.5f gated\n", static_cast<double>(open), static_cast<double>(gated));
        ck("GATE: a signal under the threshold is shut out", gated < open * 0.05f);
        ck("GATE: a loud one passes", rms(play(1.0f, 0.6f, 0, 0, 0.3f, 200.0f)) > 0.1f);
        const float bright = rms(play(0.5f, 0, 0, 0, 0.3f, 3000.0f)), cut = rms(play(0.5f, 0, 0, 0.9f, 0.3f, 3000.0f));
        ck("HI CUT: 3 kHz taken down", cut < bright * 0.5f);
        const float low = rms(play(0.05f, 0, 0, 0, 0.05f, 60.0f)), lowCut = rms(play(0.05f, 0, 0.9f, 0, 0.05f, 60.0f));
        ck("LO CUT: 60 Hz taken down", lowCut < low * 0.5f);
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
