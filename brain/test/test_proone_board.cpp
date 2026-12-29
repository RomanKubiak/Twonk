// The Pro-One's board (src/ACID/PROONE/ProOneBoard.hpp) against what the Technical Manual says a
// working one does: the tuning of para. 5-2, the functional tests of section 1 (the knob
// positions it names come out of the schematic's resistors, not out of a table), the 8021's
// modes, and what the simulation costs. Optimised and without sanitizers, so the cost is near
// the real one.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "ACID/PROONE/ProOneBoard.hpp"

namespace {

int failures = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
            ++failures;                                                      \
        }                                                                    \
    } while (0)

constexpr float rate = 48000.0f;

std::vector<float> run(p1::Board& b, float seconds)
{
    std::vector<float> out(static_cast<std::size_t>(seconds * rate));
    for (std::size_t at = 0; at < out.size(); at += 256) b.process(nullptr, out.data() + at, static_cast<unsigned int>(std::min<std::size_t>(256, out.size() - at)));
    return out;
}

float rms(const std::vector<float>& x, std::size_t from = 0)
{
    double sum = 0.0;
    for (std::size_t i = from; i < x.size(); ++i) sum += static_cast<double>(x[i]) * x[i];
    return static_cast<float>(std::sqrt(sum / static_cast<double>(std::max<std::size_t>(1, x.size() - from))));
}

float level(const std::vector<float>& x, float hz)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * static_cast<double>(i) / static_cast<double>(x.size()));
        const double ph = 2.0 * M_PI * static_cast<double>(hz) * static_cast<double>(i) / static_cast<double>(rate);
        re += w * x[i] * std::cos(ph), im += w * x[i] * std::sin(ph);
    }
    return static_cast<float>(4.0 * std::sqrt(re * re + im * im) / static_cast<double>(x.size()));
}

/// @brief The pitch of a steady tone: by its autocorrelation's first peak past @p low Hz, refined.
float pitch(const std::vector<float>& x, float low = 20.0f, float high = 5000.0f)
{
    const int minLag = static_cast<int>(rate / high), maxLag = static_cast<int>(rate / low);
    const std::size_t n = x.size() - static_cast<std::size_t>(maxLag) - 2;
    std::vector<double> r(static_cast<std::size_t>(maxLag) + 2);
    for (int lag = 0; lag <= maxLag + 1; ++lag) {
        double sum = 0.0;
        for (std::size_t i = 0; i < n; i += 1) sum += static_cast<double>(x[i]) * x[i + static_cast<std::size_t>(lag)];
        r[static_cast<std::size_t>(lag)] = sum;
    }
    int best = -1;
    for (int lag = std::max(minLag, 2); lag < maxLag; ++lag) {
        const auto u = static_cast<std::size_t>(lag);
        if (r[u] > 0.8 * r[0] && r[u] >= r[u - 1] && r[u] >= r[u + 1]) {
            best = lag;
            break;
        }
    }
    if (best < 0) return 0.0f;
    const auto u = static_cast<std::size_t>(best);
    const double den = r[u - 1] - 2.0 * r[u] + r[u + 1];
    const double shift = std::fabs(den) > 1e-12 ? 0.5 * (r[u - 1] - r[u + 1]) / den : 0.0;
    return static_cast<float>(rate / (best + shift));
}

float cents(float hz, float ref) { return 1200.0f * std::log2(hz / ref); }
double db(double v) { return 20.0 * std::log10(std::max(v, 1e-9)); }

p1::Panel open()   // figure 1-1: the filter and amplifier open, OSC A's sawtooth, no modulation
{
    p1::Panel p;
    p.cutoff = 1.0f, p.filterEnv = 0.0f, p.filterKybd = 0.0f, p.resonance = 0.0f;
    p.aSustain = 1.0f, p.aAttack = 0.0f, p.aRelease = 0.0f, p.volume = 1.0f;
    p.mixA = 0.4f, p.mixB = 0.0f, p.mixNoise = 0.0f;
    p.aOctave = 1, p.aFreq = 0.0f;
    return p;
}

}  // namespace

int main()
{
    // --- the pots' laws: the manual's dial positions fall out of the resistors ---
    {
        // FILTER KEYBOARD AMOUNT: one octave a volt (18 mV at pin 12) "with KEYBOARD AMOUNT set to 8"
        float best = 0.0f, err = 1.0f;
        for (float k = 0.0f; k <= 1.0f; k += 0.001f) {
            const float e = std::fabs(0.02f * p1::pot(k, 1.0f, 75000.0f) - 0.01792f);
            if (e < err) err = e, best = k;
        }
        std::printf("filter tracks the keys at KEYBOARD AMOUNT %.1f (manual: 8)\n", static_cast<double>(best) * 10.0);
        CHECK(best > 0.75f && best < 0.86f);
        // a pulse is square where pin 5 is at 2.5 V: "normally between dial markings 5 and 6"
        float square = 0.0f;
        for (float k = 0.0f; k <= 1.0f; k += 0.001f)
            if (p1::pot(k, 5.0f, 100000.0f) < 2.5f) square = k;
        std::printf("pulse is square at PULSE WIDTH %.1f (manual: between 5 and 6)\n", static_cast<double>(square) * 10.0);
        CHECK(square > 0.5f && square < 0.65f);
    }

    // --- tuning (5-2 step 32): OCTAVE 1, FREQUENCY 0, key A2 is A-440; an octave a volt ---
    {
        p1::Board b;
        b.prepare(rate);
        b.set(open());
        b.micro().key(69, true);
        run(b, 0.3f);
        const float a4 = pitch(run(b, 1.0f));
        b.micro().key(69, false), b.micro().key(45, true);
        run(b, 0.3f);
        const float a2 = pitch(run(b, 1.0f));
        b.micro().key(45, false), b.micro().key(81, true);
        run(b, 0.3f);
        const float a5 = pitch(run(b, 1.0f));
        std::printf("A2 %.2f Hz, A4 %.2f Hz, A5 %.2f Hz\n", static_cast<double>(a2), static_cast<double>(a4), static_cast<double>(a5));
        CHECK(std::fabs(cents(a4, 440.0f)) < 4.0f);
        CHECK(std::fabs(cents(a2, 110.0f)) < 4.0f);
        CHECK(std::fabs(cents(a5, 880.0f)) < 4.0f);
        // the OCTAVE switch, and FREQUENCY: over an octave, "at least a whole step above" at 10 (1-3)
        p1::Panel p = open();
        p.aOctave = 3;
        b.set(p);
        run(b, 0.2f);
        run(b, 0.5f);
        CHECK(std::fabs(cents(b.oscAHz(), 3520.0f)) < 5.0f);
        p.aOctave = 1, p.aFreq = 1.0f;
        b.set(p);
        run(b, 0.2f);
        const float top = cents(pitch(run(b, 0.5f)), 880.0f);
        std::printf("FREQUENCY at 10: %.0f cents\n", static_cast<double>(top));
        CHECK(top > 1400.0f && top < 1600.0f);
    }

    // --- OSC B: LO FREQ does nothing at 10 and is far below at 0 (1-4 step 6); KYBD off leaves the keys ---
    {
        p1::Board b;
        b.prepare(rate);
        p1::Panel p = open();
        p.mixA = 0.0f, p.mixB = 0.4f, p.bFreq = 1.0f, p.bOctave = 2;
        b.set(p);
        b.micro().key(57, true);
        run(b, 0.2f);
        const float normal = pitch(run(b, 0.5f));
        p.bLoFreq = true;
        b.set(p);
        run(b, 0.2f);
        const float lo = pitch(run(b, 0.5f));
        CHECK(std::fabs(cents(lo, normal)) < 5.0f);
        p.bFreq = 0.0f, p.bOctave = 3;
        b.set(p);
        run(b, 0.2f);
        const float low = pitch(run(b, 2.0f), 5.0f);
        p.bLoFreq = false;
        b.set(p);
        run(b, 0.2f);
        const float ref = pitch(run(b, 0.5f));
        std::printf("OSC B LO FREQ at 0: %.2f octaves down\n", static_cast<double>(cents(low, ref)) / 1200.0);
        CHECK(cents(low, ref) < -5.0f * 1200.0f && cents(low, ref) > -5.8f * 1200.0f);
        p.bKybd = false;
        b.set(p);
        run(b, 0.2f);
        const float free1 = pitch(run(b, 0.5f));
        b.micro().key(57, false), b.micro().key(69, true);
        run(b, 0.2f);
        const float free2 = pitch(run(b, 0.5f));
        CHECK(std::fabs(cents(free2, free1)) < 5.0f);
    }

    // --- the filter (1-7): it sings from RESONANCE 5..6 up, goes supersonic at CUTOFF about 7, tracks at KEYBOARD 8 ---
    {
        p1::Board b;
        b.prepare(rate);
        p1::Panel p = open();
        p.mixA = 0.0f, p.cutoff = 0.3f, p.resonance = 1.0f, p.filterKybd = 0.812f;
        b.set(p);
        b.micro().key(48, true);
        run(b, 0.5f);
        const std::vector<float> low = run(b, 0.5f);
        b.micro().key(48, false), b.micro().key(60, true);
        run(b, 0.3f);
        const std::vector<float> high = run(b, 0.5f);
        const float f1 = pitch(low), f2 = pitch(high);
        std::printf("the filter sings at %.1f Hz and %.1f Hz an octave up (%.0f cents), %.1f dB\n", static_cast<double>(f1), static_cast<double>(f2),
                    static_cast<double>(cents(f2, f1)), db(rms(high)));
        CHECK(rms(low) > 0.01f);
        CHECK(std::fabs(cents(f2, f1) - 1200.0f) < 40.0f);
        p.resonance = 0.45f;
        b.set(p);
        run(b, 1.0f);
        const float quiet = rms(run(b, 0.3f));
        p.resonance = 0.65f;
        b.set(p);
        run(b, 1.0f);
        const float sings = rms(run(b, 0.3f));
        std::printf("RESONANCE 4.5: %.1f dB, 6.5: %.1f dB\n", db(quiet), db(sings));
        CHECK(quiet < 1e-4f && sings > 0.01f);
        p.cutoff = 0.5f, p.filterKybd = 0.0f;   // figure 1-5 as step 2 finds it
        b.set(p);
        run(b, 0.05f);
        const float at5 = b.cutoffHz();
        p.cutoff = 0.7f;
        b.set(p);
        run(b, 0.05f);
        const float at7 = b.cutoffHz();
        std::printf("CUTOFF 5: %.0f Hz, 7: %.0f Hz\n", static_cast<double>(at5), static_cast<double>(at7));
        CHECK(at5 < 12000.0f && at7 > 18000.0f);
    }

    // --- the envelopes (1-7, 1-8): about a second at 6, 15 seconds and more to die at 10, a few ms at 0 ---
    {
        p1::Board b;
        b.prepare(rate);
        p1::Panel p = open();
        p.aAttack = 0.6f;
        b.set(p);
        b.micro().key(60, true);
        float t = 0.0f;
        std::vector<float> one(48);
        while (b.envelope(1) < 4.99f && t < 5.0f) b.process(nullptr, one.data(), 48), t += 0.001f;
        std::printf("AMPLIFIER ATTACK 6: %.2f s", static_cast<double>(t));
        CHECK(t > 0.4f && t < 1.3f);
        p.aAttack = 0.0f, p.aRelease = 1.0f;
        b.set(p);
        run(b, 0.2f);
        b.micro().key(60, false);
        t = 0.0f;
        while (b.envelope(1) > 0.05f * 5.0f && t < 200.0f) b.process(nullptr, one.data(), 48), t += 0.001f;   // to -26 dB
        std::printf(", RELEASE 10: %.0f s to 5%%", static_cast<double>(t));
        CHECK(t > 15.0f && t < 120.0f);
        b.prepare(rate);
        p.aRelease = 0.0f;
        b.set(p);
        b.micro().key(60, true);
        t = 0.0f;
        while (b.envelope(1) < 4.99f && t < 1.0f) b.process(nullptr, one.data(), 1), t += 1.0f / rate;
        std::printf(", ATTACK 0: %.1f ms\n", static_cast<double>(t) * 1e3);
        CHECK(t > 0.0005f && t < 0.004f);
    }

    // --- glide (1-6): none at 0, three octaves take 3 s at least at 10; AUTO only between held keys ---
    {
        p1::Board b;
        b.prepare(rate);
        p1::Panel p = open();
        b.set(p);
        b.micro().key(84, true);
        run(b, 0.3f);
        b.micro().key(84, false), b.micro().key(48, true);
        run(b, 0.01f);
        CHECK(std::fabs(cents(b.oscAHz(), 130.81f)) < 5.0f);
        p.glide = 1.0f;
        b.set(p);
        b.micro().key(48, false), b.micro().key(84, true);
        float t = 0.0f;
        std::vector<float> one(48);
        while (cents(b.oscAHz(), 1046.5f) < -50.0f && t < 60.0f) b.process(nullptr, one.data(), 48), t += 0.001f;
        std::printf("GLIDE 10 over three octaves: %.1f s", static_cast<double>(t));
        CHECK(t > 3.0f && t < 20.0f);
        p.glide = 0.5f;
        b.set(p);
        b.micro().key(84, false), b.micro().key(48, true);
        t = 0.0f;
        while (cents(b.oscAHz(), 130.81f) > 50.0f && t < 60.0f) b.process(nullptr, one.data(), 48), t += 0.001f;
        std::printf(", at 5: %.1f s", static_cast<double>(t));
        CHECK(t > 0.3f);
        // AUTO: a new key after a gap does not glide, a key under a held one does
        p.glide = 1.0f, p.glideAuto = true;
        b.set(p);
        b.micro().key(48, false);
        run(b, 2.0f);
        b.micro().key(84, true);
        run(b, 0.08f);
        const float jumped = cents(b.oscAHz(), 1046.5f);
        b.micro().key(48, true);   // NORMAL: the lower key takes over, no new gate
        run(b, 0.08f);
        const float gliding = cents(b.oscAHz(), 130.81f);
        std::printf("; AUTO: %.0f cents off after a new key, %.0f cents still to go between held keys\n", static_cast<double>(jumped),
                    static_cast<double>(gliding));
        CHECK(std::fabs(jumped) < 60.0f);
        CHECK(gliding > 1200.0f);
    }

    // --- the 8021's modes (1-2) ---
    {
        p1::Board b;
        b.prepare(rate);
        p1::Panel p = open();
        p.aDecay = 0.3f, p.aSustain = 0.2f;
        b.set(p);
        // NORMAL: low-note priority, one trigger
        b.micro().key(60, true);
        run(b, 0.5f);
        const float settled = b.envelope(1);
        b.micro().key(72, true);
        run(b, 0.05f);
        CHECK(std::fabs(cents(b.oscAHz(), 261.63f)) < 5.0f);    // the higher key does not sound
        b.micro().key(55, true);
        run(b, 0.05f);
        CHECK(std::fabs(cents(b.oscAHz(), 196.0f)) < 5.0f);     // the lower one does
        CHECK(b.envelope(1) < settled + 0.3f);                  // and nothing triggered
        b.micro().key(55, false);
        run(b, 0.05f);
        CHECK(std::fabs(cents(b.oscAHz(), 261.63f)) < 5.0f);    // back to the lowest still held
        CHECK(b.gate());
        b.micro().key(60, false), b.micro().key(72, false);
        run(b, 0.05f);
        CHECK(!b.gate());
        // RETRIG: the newest key, a trigger each
        p.retrig = true;
        b.set(p);
        b.micro().key(60, true);
        run(b, 0.5f);
        b.micro().key(72, true);
        run(b, 0.02f);
        CHECK(std::fabs(cents(b.oscAHz(), 523.25f)) < 5.0f);
        CHECK(b.envelope(1) > settled + 1.0f);
        b.micro().allOff();
        run(b, 0.2f);
        // DRONE: the gate held; REPEAT: the LFO gates
        p.retrig = false, p.drone = true;
        b.set(p);
        run(b, 0.3f);
        CHECK(b.gate() && rms(run(b, 0.2f)) > 0.01f);
        p.drone = false, p.repeat = true, p.lfoFreq = 0.8f, p.aSustain = 0.0f, p.aDecay = 0.1f;
        b.set(p);
        int gates = 0;
        bool was = false;
        std::vector<float> one(48);
        for (int ms = 0; ms < 2000; ++ms) {
            b.process(nullptr, one.data(), 48);
            if (b.gate() && !was) ++gates;
            was = b.gate();
        }
        std::printf("REPEAT with the LFO at 8: %.1f gates a second\n", gates / 2.0);
        CHECK(gates > 8 && gates < 40);
        // ARPEGGIATE UP, then UP/DOWN: the held keys in turn, a step a clock
        p.repeat = false, p.arp = p1::Panel::arpUp;
        b.set(p);
        b.micro().key(60, true), b.micro().key(64, true), b.micro().key(67, true);
        std::vector<int> seen;
        int last = -1;
        for (int ms = 0; ms < 1500; ++ms) {
            b.process(nullptr, one.data(), 48);
            if (b.gate() && b.micro().dac() != last) seen.push_back(last = b.micro().dac());
        }
        CHECK(seen.size() >= 6);
        if (seen.size() >= 6) {
            CHECK(seen[0] == 37 && seen[1] == 41 && seen[2] == 44 && seen[3] == 37 && seen[4] == 41);
        }
        p.arp = p1::Panel::arpUpDown;
        b.set(p);
        b.micro().allOff();
        run(b, 0.3f);
        b.micro().key(60, true), b.micro().key(64, true), b.micro().key(67, true);
        seen.clear(), last = -1;
        for (int ms = 0; ms < 1500; ++ms) {
            b.process(nullptr, one.data(), 48);
            if (b.gate() && b.micro().dac() != last) seen.push_back(last = b.micro().dac());
        }
        CHECK(seen.size() >= 6);
        if (seen.size() >= 6) {
            CHECK(seen[0] == 37 && seen[1] == 41 && seen[2] == 44 && seen[3] == 41 && seen[4] == 37 && seen[5] == 41);
        }
    }

    // --- the mixer overdrives what follows: OSC A alone is clean at 4 and squashed at 10 ---
    {
        const auto shape = [](float mix, float& out, float& third) {
            p1::Board b;
            b.prepare(rate);
            p1::Panel p = open();
            p.mixA = mix;
            b.set(p);
            b.micro().key(45, true);
            run(b, 0.3f);
            const std::vector<float> x = run(b, 1.0f);
            out = rms(x);
            third = level(x, 330.0f) / level(x, 110.0f);
        };
        float out4, out10, third4, third10;
        shape(0.4f, out4, third4);
        shape(1.0f, out10, third10);
        std::printf("MIXER OSC A 4: %.1f dB; 10: %.1f dB (the knob alone would be %.1f dB more)\n", db(out4), db(out10),
                    db(p1::pot(1.0f, 1.0f, 150000.0f) / p1::pot(0.4f, 1.0f, 150000.0f)));
        CHECK(out10 > out4);
        CHECK(db(out10 / out4) < db(p1::pot(1.0f, 1.0f, 150000.0f) / p1::pot(0.4f, 1.0f, 150000.0f)) - 1.0);
    }

    // --- everything else moving at once stays finite: sync, OSC B on OSC A's pitch and the filter, noise, AUDIO IN ---
    {
        p1::Board b;
        b.prepare(rate);
        p1::Panel p = open();
        p.aSync = true, p.aFreq = 0.7f, p.aPulse = true, p.bTri = true, p.bPulse = true, p.mixA = 1.0f, p.mixB = 1.0f, p.mixNoise = 1.0f;
        p.modOscB = 1.0f, p.modLfo = 1.0f, p.modEnv = 1.0f, p.routeLfo = p1::Panel::wheel, p.modWheel = 1.0f;
        p.destAFreq = p1::Panel::toDirect, p.destFilter = p1::Panel::toDirect, p.destAPw = p1::Panel::toWheel, p.destBPw = p1::Panel::toWheel,
        p.destBFreq = p1::Panel::toWheel;
        p.resonance = 1.0f, p.cutoff = 0.6f, p.filterEnv = 1.0f, p.pitchWheel = 1.0f;
        b.set(p);
        b.micro().key(40, true);
        std::vector<float> in(256), out(256);
        float peak = 0.0f;
        bool finite = true;
        for (int block = 0; block < 400; ++block) {
            for (int i = 0; i < 256; ++i) in[static_cast<std::size_t>(i)] = std::sin(0.05f * static_cast<float>(block * 256 + i));
            p.ext = block >= 200;
            p.cutoff = 0.5f + 0.5f * std::sin(0.05f * static_cast<float>(block));
            b.set(p);
            b.process(p.ext ? in.data() : nullptr, out.data(), 256);
            for (float s : out) {
                finite = finite && std::isfinite(s);
                peak = std::max(peak, std::fabs(s));
            }
        }
        std::printf("everything at once: peak %.2f\n", static_cast<double>(peak));
        CHECK(finite);
        CHECK(peak > 0.1f && peak < 1.3f);
    }

    // --- sync: OSC A's pitch is OSC B's, whatever its own knob says ---
    {
        p1::Board b;
        b.prepare(rate);
        p1::Panel p = open();
        p.aSync = true, p.aFreq = 0.55f, p.aOctave = 2, p.bOctave = 2;
        b.set(p);
        b.micro().key(57, true);
        run(b, 0.2f);
        const float f = pitch(run(b, 0.5f));
        std::printf("synced OSC A: %.1f Hz\n", static_cast<double>(f));
        CHECK(std::fabs(cents(f, 440.0f)) < 8.0f);
    }

    // --- the cost ---
    {
        p1::Board b;
        b.prepare(rate);
        p1::Panel p = open();
        p.mixB = 0.5f, p.resonance = 0.4f, p.cutoff = 0.5f, p.modOscB = 0.2f, p.destFilter = p1::Panel::toDirect, p.mixNoise = 0.2f;
        b.set(p);
        b.micro().key(52, true);
        std::vector<float> out(256);
        const auto t0 = std::chrono::steady_clock::now();
        const int blocks = 1875;   // 10 s
        for (int i = 0; i < blocks; ++i) b.process(nullptr, out.data(), 256);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("cost: %.1f%% of one core here (10 s of audio in %.2f s)\n", took * 10.0, took);
    }

    std::printf(failures ? "test_proone_board: %d FAILED\n" : "test_proone_board: ok\n", failures);
    return failures ? 1 : 0;
}
