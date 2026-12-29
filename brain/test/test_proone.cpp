// The Pro-One (keys, gate, oscillators, filter, arpeggiator, sequencer) and the Tone Bender.
#include "ACID/PROONE/ProOne.hpp"
#include "ACID/PROONE/ProOneSession.hpp"
#include "MIXER/DRIVE/ToneBender.hpp"

#include <cmath>
#include <cstdio>
#include <string>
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
        p.set(ProOne::cutoff, 0.3f);
        p.set(ProOne::filterEnv, 0.0f);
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
    // --- the step sequencer --------------------------------------------------------------------------
    {
        // on the transport at 120 BPM, a step a beat (1/4)
        ProOne p;
        plain(p);
        double beat = 0.0;
        const double perFrame = 2.0 / rate;
        const auto play = [&](double beats) {   // render that many beats with the transport running
            std::vector<float> l(block), r(block);
            const int blocks = static_cast<int>(std::lround(beats / (perFrame * block)));
            for (int b = 0; b < blocks; ++b) {
                p.setTransport(beat, perFrame, true);
                p.render(l.data(), r.data(), block);
                beat += perFrame * block;
            }
        };
        p.set(ProOne::sqSync, 1.0f);
        p.set(ProOne::sqClock, 2.0f / 7.0f);
        ck("the CLOCK's note value at 2/7 is a quarter", std::fabs(ProOne::sqBeats(2.0f / 7.0f) - 1.0) < 1e-9 &&
           std::string(ProOne::sqDivisionName(2.0f / 7.0f)) == "1/4");
        play(0.4);
        ck("stopped, it stays off its steps", p.sqStepShown() == -1);
        p.set(ProOne::sqRun, 1.0f);
        play(0.4);
        ck("RUN: the first step", p.sqStepShown() == 0);
        play(1.0);
        ck("a beat later the second", p.sqStepShown() == 1);
        p.set(ProOne::sqGate(2), 0.0f);   // SKIP
        play(1.0);
        ck("a step on SKIP is passed over", p.sqStepShown() == 3);
        p.set(ProOne::sqFlow(5), 0.0f);   // STOP
        play(5.0);
        ck("a STOP halts it on its step", p.sqStepShown() == 5 && p.sqHaltedShown());
        p.sqJump(10);
        play(0.1);
        ck("JUMP goes there and runs again", p.sqStepShown() == 10 && !p.sqHaltedShown());
        play(1.0);
        ck("and on from there", p.sqStepShown() == 11);
        p.set(ProOne::sqLength, 11.0f);   // 12 steps
        play(1.0);
        ck("LENGTH: past the last step back to the first", p.sqStepShown() == 0);
        p.set(ProOne::sqDir, 1.0f);       // DOWN
        play(1.0);
        ck("DOWN from the first goes to the last", p.sqStepShown() == 11);
        p.sqReset();
        play(0.05);
        ck("RESET: the first step", p.sqStepShown() == 11);   // DOWN starts at the end
    }
    {
        // PITCH: the steps' knobs as notes, from C1, quantized
        ProOne p;
        plain(p);
        double beat = 0.0;
        const double perFrame = 2.0 / rate;
        const auto play = [&](double beats) {
            std::vector<float> l(block), r(block);
            const int blocks = static_cast<int>(std::lround(beats / (perFrame * block)));
            for (int b = 0; b < blocks; ++b) {
                p.setTransport(beat, perFrame, true);
                p.render(l.data(), r.data(), block);
                beat += perFrame * block;
            }
        };
        p.set(ProOne::sqSync, 1.0f);
        p.set(ProOne::sqClock, 2.0f / 7.0f);
        p.set(ProOne::sqRange, 0.0f);     // 1 OCT
        p.set(ProOne::sqQuant, 1.0f);     // SEMI
        p.set(ProOne::sqWidth, 0.9f);
        p.set(ProOne::sqKnob(0, 0), 0.0f);
        p.set(ProOne::sqKnob(0, 1), 0.5f);
        p.set(ProOne::sqKnob(0, 2), 0.36f);
        p.set(ProOne::sqRun, 1.0f);
        play(0.3);
        ck("PITCH: a knob at 0 plays C1", p.noteShown() == 48 && p.gateShown());
        play(1.0);
        ck("half way on 1 OCT is six semitones up", p.noteShown() == 54);
        p.set(ProOne::sqQuant, 2.0f);     // SCALE: 4.32 semitones to E
        play(1.0);
        ck("SCALE takes the nearest note of the major scale", p.noteShown() == 52);
        p.set(ProOne::sqTranspose, 0.0f); // +1 OCT
        play(1.0);
        ck("TRANSPOSE +1 OCT (six semitones on SCALE: F)", p.noteShown() == 48 + 12 + 5);
        p.set(ProOne::sqGate(0), 1.0f);   // OFF: no gate there
        p.sqJump(0);
        play(0.3);
        ck("a step on OFF opens no gate", !p.gateShown());
        p.noteOn(50, 100);                // a key transposes it
        p.sqJump(1);
        play(0.3);
        ck("a key transposes what it plays", p.noteShown() == 50 + 12 + 5);
    }
    {
        // a page on a knob: the cutoff, closed, opened by the steps
        const auto loud = [](bool routed) {
            ProOne p;
            plain(p);
            p.set(ProOne::drone, 1.0f);
            p.set(ProOne::cutoff, 0.05f);
            p.set(ProOne::sqDest + 0, 0.0f);   // page A off: the voice stays the keys'
            for (int st = 0; st < ProOne::sqSteps; ++st) p.set(ProOne::sqKnob(1, st), 1.0f);
            int cutoffAt = 0;
            for (int d = 0; d < ProOne::sqDestCount(); ++d)
                if (ProOne::sqDestControl(d) == ProOne::cutoff) cutoffAt = d;
            p.set(ProOne::sqDest + 1, routed ? static_cast<float>(cutoffAt) : 0.0f);
            p.set(ProOne::sqAmount + 1, 1.0f);   // +100 %
            p.set(ProOne::sqSync, 0.0f);
            p.set(ProOne::sqRun, 1.0f);
            p.noteOn(60, 100);
            return rms(run(p, 0.6f, 0.3f));
        };
        const float closed = loud(false), opened = loud(true);
        ck("a page on CUTOFF opens the filter", opened > closed * 3.0f);
        ck("the destinations: OFF, PITCH, the 28 knobs, PITCH OSC B", ProOne::sqDestCount() == 31 && ProOne::sqDestControl(30) == -3 && ProOne::sqDestControl(0) == -1 &&
           ProOne::sqDestControl(1) == -2);
    }
    {
        // FREE: its own rate, 8 steps a second
        ProOne p;
        plain(p);
        p.set(ProOne::sqSync, 0.0f);
        p.set(ProOne::sqClock, std::log(8.0f / 0.25f) / std::log(160.0f));
        p.set(ProOne::sqRun, 1.0f);
        run(p, 0.56f, 0.0f);
        ck("FREE: 8 Hz is the fifth step after half a second", p.sqStepShown() == 4);
    }

    // --- a session from before the voice was the board ------------------------------------------------
    {
        Parameters params;
        for (int c = 0; c < ProOne::controlCount; ++c)
            params.add(std::string("proone.1.") + ProOne::spec(c).key, "", ParamKind::real, 0, ProOne::spec(c).positions > 0 ? static_cast<float>(ProOne::spec(c).positions - 1) : 1.0f, 0.001f, ProOne::spec(c).def, ParamRole::synthParam, 0);
        const auto put = [&](int c, float v) { params.find(std::string("proone.1.") + ProOne::spec(c).key)->set(v); };
        const auto got = [&](int c) { return params.find(std::string("proone.1.") + ProOne::spec(c).key)->value(); };
        put(ProOne::cutoff, 0.6f);
        put(ProOne::bFreq, 0.5f + 5.0f / 12.0f);   // a fourth up
        put(ProOne::bKybd, 0.0f);                 // and off the keys: C1's octave
        put(ProOne::filterKybd, 0.75f);
        put(ProOne::resonance, 0.9f);
        const std::string old = "pool 64\nparam proone.1.cutoff 0.6\n";
        ck("a session that says it is the board's is left alone", convertProOnes("pool 64\nproone board\nparam proone.1.cutoff 0.6\n", params) == 0 && got(ProOne::cutoff) == 0.6f);
        ck("one without a Pro-One too", convertProOnes("pool 64\n", params) == 0);
        ck("an old one is converted", convertProOnes(old, params) == 1 && got(ProOne::cutoff) != 0.6f);
        static ProOne p;
        p.prepare(rate);
        p.on.store(true);
        for (int c = 0; c < ProOne::controlCount; ++c) p.set(c, got(c));
        p.set(ProOne::aSustain, 1.0f);
        p.set(ProOne::mixA, 0.0f);
        p.set(ProOne::resonance, 0.0f);
        p.noteOn(60, 100);
        const float b = hzOf(run(p, 1.0f));
        std::printf("OSC B off the keys, a fourth up: %.1f Hz\n", static_cast<double>(b));
        ck("OSC B plays what it played (174.6 Hz)", std::fabs(b - 174.6f) < 3.0f);
        p.set(ProOne::mixB, 0.0f);
        p.set(ProOne::filterEnv, 0.0f);
        p.set(ProOne::resonance, got(ProOne::resonance));
        const float sings = hzOf(run(p, 1.5f));   // 20 Hz x 2^6 at C1, an octave up
        std::printf("the filter sings at %.0f Hz\n", static_cast<double>(sings));
        ck("the filter is where it was (2560 Hz)", std::fabs(sings / 2560.0f - 1.0f) < 0.12f);
    }
    // --- the arpeggiator starts with its first key; powered off it stops ------------------------------
    {
        static ProOne p;
        plain(p);
        p.set(ProOne::lfoFreq, 0.2f);   // under a hertz
        p.set(ProOne::arpMode, 0.0f);
        run(p, 0.3f, 0.0f);
        p.noteOn(50, 100);
        run(p, 0.02f, 0.0f);
        ck("ARPEGGIATE: the first key sounds at once", p.gateShown() && p.noteShown() == 50);
        ck("OSC A's level is under full scale", rms(run(p, 0.1f, 0.1f)) > 0.05f);
        p.on.store(false);
        run(p, 0.2f, 0.0f);
        float l[block], r[block];
        ck("POWER off: silent, and says so", !p.render(l, r, block));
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
