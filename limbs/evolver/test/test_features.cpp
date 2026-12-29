// The program parameters filled in without the hardware to measure against: Key Mode, the
// linear envelopes (Exp/Lin Env), Filter Audio Mod and Shape Mod.
#include "Engine.hpp"
#include "Env.hpp"
#include "Filter.hpp"
#include "Program.hpp"

#include <cmath>
#include <cstdio>

using namespace evolver;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-62s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

int main()
{
    // --- keys over one another, let go in either order: none may be left behind ------------------
    if (voiceCount == 1) {
        for (int order = 0; order < 3; ++order) {
            static Engine engines[3];
            static float loop[3][2][1600], delay[3][4800];
            Engine& e = engines[order];
            e.init(48000.0f);
            e.setVoiceMemory(0, loop[order][0], loop[order][1], 1600, delay[order], 4800);
            e.setProgramParam(54, 4);   // Combo: the steps trigger while a key is down
            const auto step = [&e] {
                float l[audioBlock], r[audioBlock];
                for (int b = 0; b < 4; ++b) e.renderBlock(l, r);
            };
            e.noteOn(48, 100), step();
            e.noteOn(order == 2 ? 48 : 55, 100), step();   // (the third: one key twice)
            ck("two keys down: held", e.sequencer().held() >= 1);
            e.noteOff(order == 1 ? 55 : 48), step();
            if (order < 2) {
                ck("one of the two up: still held", e.sequencer().held() == 1);
                e.noteOff(order == 1 ? 48 : 55), step();
            }
            ck("both up: nothing held", e.sequencer().held() == 0);
        }
    }

    // --- Trigger Select All: keys and steps share one gate, and what the steps play --------------
    if (voiceCount == 1) {
        static float loop[2][1600], delay[4800];
        const auto play = [&](Engine& e, double seconds, int* crossings = nullptr) {
            float l[audioBlock], r[audioBlock], peak = 0.0f, last = 0.0f;
            for (int b = 0; b < static_cast<int>(seconds * 48000.0 / audioBlock); ++b) {
                e.renderBlock(l, r);
                for (float v : l) {
                    peak = std::fmax(peak, std::fabs(v));
                    if (crossings) *crossings += last < 0.0f && v >= 0.0f;
                    last = v;
                }
            }
            return peak;
        };
        const auto start = [&](Engine& e, int step) {
            e.init(48000.0f);
            e.setVoiceMemory(0, loop[0], loop[1], 1600, delay, 4800);
            for (int n : {4, 9, 13, 14}) e.setProgramParam(n, 0);   // (one oscillator is enough to count)
            e.setProgramParam(3, 100), e.setProgramParam(1, 0), e.setProgramParam(2, 0);
            e.setProgramParam(54, 0), e.setProgramParam(56, 5);
            e.setProgramParam(66, 30), e.setProgramParam(67, 0);    // half notes at 30 a minute: 4 s a step, 2 s its gate
            for (int i = 0; i < 16; i++) e.setSequenceStep(i, step);
        };
        static Engine a, b;
        start(a, 0), start(b, 24);
        int low = 0, high = 0;
        a.sequencer().midiStart(), b.sequencer().midiStart();
        a.noteOn(48, 100), b.noteOn(48, 100);
        play(a, 0.5), play(b, 0.5);
        play(a, 1.0, &low), play(b, 1.0, &high);
        std::printf("crossings in a second: step 0 %d, step 24 %d\n", low, high);
        ck("a step of 24 is an octave", low > 20 && std::fabs(static_cast<float>(high) / static_cast<float>(low) - 2.0f) < 0.05f);
        const float open = play(a, 0.2);
        play(a, 1.6);
        ck("a step's end closes the gate under a held key", open > 0.01f && play(a, 0.3) < 0.2f * open);
        ck("...and the key is still held", a.sequencer().held() == 1 && a.voice(0).note() == 48);
        a.allNotesOff();
        play(a, 2.0);
        ck("after all notes off the steps have no key", a.voice(0).note() == 0);
    }

    // --- Key Mode: which held key a mono voice plays --------------------------------------------
    {
        static Engine e;
        e.init(48000.0f);
        static float loopL[voiceCount][1600], loopR[voiceCount][1600], delay[voiceCount][4800];
        for (int v = 0; v < voiceCount; v++) e.setVoiceMemory(v, loopL[v], loopR[v], 1600, delay[v], 4800);
        if (voiceCount == 1) {
            e.setProgramParam(71, 0);   // low note first
            e.noteOn(60, 100);
            e.noteOn(64, 100);
            ck("low: 60 then 64 held, 60 plays", e.voice(0).note() == 60);
            e.noteOn(55, 100);
            ck("low: 55 added, 55 plays", e.voice(0).note() == 55);
            e.noteOff(55);
            ck("low: 55 let go, back to 60", e.voice(0).note() == 60);
            e.allNotesOff();
            e.setProgramParam(71, 2);   // high
            e.noteOn(60, 100);
            e.noteOn(64, 100);
            e.noteOn(55, 100);
            ck("high: 60, 64, 55 held, 64 plays", e.voice(0).note() == 64);
            e.allNotesOff();
            e.setProgramParam(71, 4);   // last
            e.noteOn(60, 100);
            e.noteOn(64, 100);
            ck("last: 64 plays", e.voice(0).note() == 64);
            e.noteOff(64);
            ck("last: 64 let go, back to 60", e.voice(0).note() == 60);
        } else {
            std::printf("(a poly build: Key Mode is a mono voice's)\n");
        }
    }

    // --- Exp/Lin Env: straight decay and release ------------------------------------------------
    {
        const auto halfway = [](bool linear) {
            Env env;
            env.init(48000.0f);
            EnvPatch p;
            p.attack = 0.0f;
            p.decay = 0.1f;   // a time constant; linear covers the same 20 dB time (0.23 s) in a line
            p.sustain = 0.0f;
            p.linear = linear;
            env.configure(p);
            env.gateOn(1.0f);
            float level = 0.0f;
            for (int i = 0; i < static_cast<int>(0.115f * 48000.0f); ++i) level = env.tick();   // half of 0.23 s
            return level;
        };
        const float lin = halfway(true), expo = halfway(false);
        std::printf("half way through the decay: linear %.2f, exponential %.2f\n", lin, expo);
        ck("linear: half way down at half the time", std::fabs(lin - 0.5f) < 0.03f);
        ck("exponential: further down by then (it falls fast first)", expo < 0.4f);
    }

    // --- Filter Audio Mod: the cutoff moved per sample changes what passes ---------------------
    {
        Filter still, moved;
        still.init(48000.0f);
        moved.init(48000.0f);
        still.setCoeffs(500.0f, 0.0f, FilterPoles::twentyFourDb);
        moved.setCoeffs(500.0f, 0.0f, FilterPoles::twentyFourDb);
        double a = 0.0, b = 0.0;
        for (int i = 0; i < 48000; ++i) {
            const float x = std::sin(6.2831853f * 3000.0f * static_cast<float>(i) / 48000.0f);
            const float m = std::sin(6.2831853f * 200.0f * static_cast<float>(i) / 48000.0f);   // the modulator
            const float ys = still.process(x), ym = moved.process(x, m * 3.0f);
            if (i > 4800) a += ys * ys, b += ym * ym;
        }
        std::printf("a 3 kHz tone through a 500 Hz cutoff: %.1f dB still, %.1f dB modulated 3 octaves\n",
                    10.0 * std::log10(a / 43200.0), 10.0 * std::log10(b / 43200.0));
        ck("the modulated cutoff lets more of it through", b > a * 2.0);
    }

    // --- Shape Mod: the parameter reaches the oscillators ----------------------------------------
    {
        Patch p;
        applyProgramParam(p, 74, 2);
        applyProgramParam(p, 78, 4);
        applyProgramParam(p, 82, 50);
        applyProgramParam(p, 88, 1);
        ck("Shape Mod osc 3: sequence 2, osc 4: sequence 4", p.osc[2].shapeMod == 2 && p.osc[3].shapeMod == 4);
        ck("Filter Audio Mod 50: half", std::fabs(p.audioMod - 0.5f) < 1e-6f);
        ck("Exp/Lin Env 1: all three envelopes linear", p.filterEnv.linear && p.vcaEnv.linear && p.env3.linear);
    }

    // --- the delay on 16-bit memory (a Teensy 4.0, no PSRAM): the same echoes as on float -------
    {
        static float wide[60000];
        static std::int16_t narrow[60000];
        DelayLines a, b;
        a.init(wide, 60000, 48000.0f);
        b.init(narrow, 60000, 48000.0f);
        for (DelayLines* d : {&a, &b}) {
            d->setTap(0, 1.0f, 0.8f);    // the hardware's longest
            d->setTap(1, 0.25f, 0.5f);
            d->setFeedback(0.6f, 0.0f);
        }
        double err = 0.0, sig = 0.0;
        int firstEcho = -1;
        for (int i = 0; i < 4 * 48000; ++i) {
            const float x = i < 2400 ? 0.7f * std::sin(6.2831853f * 440.0f * static_cast<float>(i) / 48000.0f) : 0.0f;
            const float ya = a.process(x), yb = b.process(x);
            err += (ya - yb) * (ya - yb);
            sig += ya * ya;
            if (firstEcho < 0 && std::fabs(yb) > 0.05f) firstEcho = i;
        }
        const double snr = 10.0 * std::log10(sig / (err + 1e-30));
        std::printf("16-bit delay against float: %.1f dB apart, first echo at %d samples\n", snr, firstEcho);
        ck("16-bit delay: within 60 dB of the float line (16 bits over +-2)", snr > 60.0);
        ck("16-bit delay: the 250 ms tap comes first", firstEcho >= 11990 && firstEcho < 12100);
        ck("16-bit delay: a second of line holds a 1 s tap", !b.idle());
        for (int i = 0; i < 20 * 48000; ++i) b.process(0.0f);
        ck("16-bit delay: empties to idle", b.idle());
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
