// The vacmod circuit: a sane operating point, the spectrum of what this topology is - a
// single-balanced modulator: the carrier rides the tail, so the plates cancel it, while the
// modulator across the grids comes through scaled by the tail's standing current - a balance
// trim with a null, the oscillator's pitch and its stepped divisions, feedback and clipping
// doing something, and what it costs.
#include "MIXER/VACMOD/VacMod.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int failures = 0;
void check(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}

constexpr float rate = 48000.0f;
constexpr float pi = 3.14159265358979f;

/// @brief The level of @p hz in @p x (Goertzel, Hann-windowed), as an amplitude.
float level(const std::vector<float>& x, float hz)
{
    const double w = 2.0 * M_PI * hz / rate, c = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0, wsum = 0.0;
    const std::size_t n = x.size();
    for (std::size_t i = 0; i < n; ++i) {
        const double win = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / (n - 1));
        wsum += win;
        const double s = x[i] * win + c * s1 - s2;
        s2 = s1, s1 = s;
    }
    return static_cast<float>(2.0 * std::sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / wsum);
}

float db(float a) { return 20.0f * std::log10(std::max(a, 1e-9f)); }

/// @brief Run @p seconds of a sine at @p hz (amplitude @p amp) through a fresh board; the
///        last half second back.
std::vector<float> run(const vacmod::Settings& s, float hz, float amp, float seconds = 1.5f)
{
    vacmod::Circuit c;
    c.prepare(rate);
    const int n = static_cast<int>(seconds * rate);
    std::vector<float> in(static_cast<std::size_t>(n)), out(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) in[static_cast<std::size_t>(i)] = amp * std::sin(2.0f * pi * hz * i / rate);
    c.process(in.data(), out.data(), static_cast<unsigned int>(n), s);
    return std::vector<float>(out.end() - static_cast<long>(rate / 2), out.end());
}

/// @brief The strongest of a few frequencies' levels, to find a fundamental.
float rms(const std::vector<float>& x)
{
    double a = 0.0;
    for (float v : x) a += static_cast<double>(v) * v;
    return static_cast<float>(std::sqrt(a / x.size()));
}
}  // namespace

int main()
{
    vacmod::Circuit board;
    board.prepare(rate);
    const vacmod::Bias b = board.bias();
    std::printf("B+ %.1f V, BPLUS_A %.1f V\n", b.bplus, b.bplusA);
    std::printf("V1A plate %.1f V, cathode %.2f V | V1B plate %.1f V, cathode %.1f V\n", b.v1aPlate, b.v1aCathode, b.v1bPlate, b.v1bCathode);
    std::printf("V2 plates %.1f / %.1f V, tail %.2f V at %.2f mA\n", b.v2PlateA, b.v2PlateB, b.tail, b.tailCurrent * 1e3f);
    check("B+ sags a little under load (140 - 150 V)", b.bplus > 140.0f && b.bplus < 150.0f);
    check("V1A sits mid-supply (40 - 110 V) with about a volt of bias", b.v1aPlate > 40.0f && b.v1aPlate < 110.0f && b.v1aCathode > 0.4f && b.v1aCathode < 2.5f);
    check("the cathodyne's plate and cathode swing about the same point", std::fabs((b.bplusA - b.v1bPlate) - b.v1bCathode * 47.0f / 48.0f) < 2.0f);
    check("Q1 sets the tail near 1 mA (the notes: about 1 mA)", b.tailCurrent > 0.8e-3f && b.tailCurrent < 1.3e-3f);
    check("V2's cathodes near +2.7 V (the notes)", b.tail > 1.5f && b.tail < 4.0f);
    check("V2's plates near 110 V (the notes: 110 V of plate DC)", b.v2PlateA > 95.0f && b.v2PlateA < 135.0f);

    // 300 Hz in, a 1 kHz carrier, at levels the pair takes without clipping: 700 and 1300 out
    vacmod::Settings s;
    s.carrierHz = 1000.0f, s.carrierLevel = 0.6f, s.drive = 0.2f, s.clip = vacmod::Settings::clean;   // ~1 mV at the jack
    const auto y = run(s, 300.0f, 0.3f);
    float yPeak = 0.0f;
    for (float v : y) yPeak = std::max(yPeak, std::fabs(v));
    const float lsb = level(y, 700.0f), usb = level(y, 1300.0f), mod = level(y, 300.0f), car = level(y, 1000.0f);
    std::printf("sidebands %.1f / %.1f dB, modulator %.1f dB, carrier %.1f dB, peak %.2f\n", db(lsb), db(usb), db(mod), db(car), yPeak);
    check("at this level nothing clips (peak under 0.9)", yPeak < 0.9f);
    check("both sidebands are there, matched within 2 dB", lsb > 1e-4f && std::fabs(db(lsb) - db(usb)) < 2.0f);
    // a triode's gain, mu Rl / (Rl + ra), hardly moves with its current (ra goes as I^-1/3): in
    // its linear range the pair passes the modulator, single-balanced, with weak sidebands
    check("linear: the modulator through, the sidebands well under it", db(mod) > db(lsb) + 10.0f && db(lsb) > db(mod) - 40.0f);
    // driven until the pair switches, the tail current would be steered whole and the product appear
    vacmod::Settings hard = s;
    hard.drive = 0.6f;
    const auto z = run(hard, 300.0f, 0.3f);
    const float zl = level(z, 700.0f), zm = level(z, 300.0f), zc = level(z, 1000.0f);
    std::printf("switching: sidebands %.1f dB, modulator %.1f dB, carrier %.1f dB\n", db(zl), db(zm), db(zc));
    // ...but on this board U3A clips first: its 0.214 lets the modulator's feedthrough alone
    // reach the TL072's swing before the pair is steered hard, so the products stay where they
    // were. (Less gain in U3A, or a double-balanced V2, would change that.)
    check("overdriven: U3A's swing is the limit, the modulator at full scale", db(zm) > -3.0f);
    check("overdriven: the products no nearer the modulator than in the linear range", db(zl) - db(zm) < db(lsb) - db(mod) + 3.0f);
    check("switching: the carrier still cancelled under the sidebands", db(zc) < db(zl) - 6.0f);

    // the balance trim: the carrier's leak has a null somewhere along RV2, not at an end
    float best = 1e9f, bestAt = 0.0f, ends = 0.0f;
    for (float bal = 0.0f; bal <= 1.001f; bal += 0.1f) {
        vacmod::Settings t = s;
        t.balance = bal;
        const float leak = level(run(t, 300.0f, 0.0f, 0.8f), 1000.0f);   // no modulator: what is left is leak
        if (leak < best) best = leak, bestAt = bal;
        if (bal < 0.05f || bal > 0.95f) ends = std::max(ends, leak);
    }
    std::printf("carrier leak: null %.1f dB at balance %.1f, ends %.1f dB\n", db(best), bestAt, db(ends));
    check("RV2 has a null for the carrier, better than its ends by 10 dB", db(best) < db(ends) - 10.0f && bestAt > 0.05f && bestAt < 0.95f);

    // the oscillator: its pitch, and the division when the pulse outlasts the period. Like any
    // modulator it comes through the pair, so it is heard at its own pitch
    vacmod::Settings o;
    o.source = vacmod::Settings::apc, o.carrierLevel = 0.0f, o.drive = 0.15f, o.apcPitch = 0.5f, o.apcPulse = 0.0f, o.clip = vacmod::Settings::clean;
    const float f0 = vacmod::apcHz(0.5f);
    std::printf("APC astable %.0f Hz, pulse %.2f ms\n", f0, vacmod::apcPulseSeconds(0.0f) * 1e3f);
    check("the 556 runs at the astable's rate (RV5 half way: ~575 Hz)", f0 > 500.0f && f0 < 650.0f);
    const auto a1 = run(o, 0.0f, 0.0f, 0.8f);
    o.apcPulse = (1.5f / f0 / (1.1f * 100e-9f) - 1e3f) / 500e3f;   // a pulse of 1.5 periods: every second trigger
    const auto a2 = run(o, 0.0f, 0.0f, 0.8f);
    std::printf("APC: undivided %.1f dB at f0, %.1f dB at f0/2; divided %.1f dB at f0/2\n", db(level(a1, f0)), db(level(a1, f0 / 2.0f)),
                db(level(a2, f0 / 2.0f)));
    check("the oscillator is heard at its pitch", level(a1, f0) > 1e-3f);
    check("undivided, nothing at half its pitch", db(level(a1, f0 / 2.0f)) < db(level(a1, f0)) - 30.0f);
    check("a pulse longer than the period halves it (the Atari Punk Console's step)", db(level(a2, f0 / 2.0f)) > db(level(a1, f0 / 2.0f)) + 30.0f);
    // hard sync: the oscillator locked to a carrier it is not a multiple of
    o.source = vacmod::Settings::apcSync, o.apcPulse = 0.0f, o.carrierLevel = 0.6f, o.carrierHz = 440.0f;
    const auto a3 = run(o, 0.0f, 0.0f, 0.8f);
    std::printf("APC synced to 440 Hz: %.1f dB at 440, %.1f dB at f0\n", db(level(a3, 440.0f)), db(level(a3, f0)));
    check("synced, it runs at the carrier's rate, not its own", level(a3, 440.0f) > 4.0f * level(a3, f0));

    // feedback and the clipper change the sound; the output never passes the op amp's swing
    vacmod::Settings f = s;
    f.feedback = 0.0f;
    const float dry = rms(run(f, 300.0f, 0.5f));
    f.feedback = 1.0f, f.clip = vacmod::Settings::silicon;
    const auto fb = run(f, 300.0f, 0.5f);
    std::printf("feedback full: rms %.4f vs %.4f\n", rms(fb), dry);
    check("RV4 open changes the output", std::fabs(rms(fb) - dry) > 1e-4f);
    vacmod::Settings hot = s;
    hot.drive = 1.0f, hot.carrierLevel = 1.0f;
    const auto h = run(hot, 300.0f, 1.0f);
    float peak = 0.0f;
    for (float v : h) peak = std::max(peak, std::fabs(v));
    std::printf("driven hard: peak %.2f of full scale\n", peak);
    check("driven hard it stays within the op amp's swing (and the filter's ring)", peak < 1.3f && peak > 0.2f);

    // the cost: one second of audio
    {
        vacmod::Circuit c;
        c.prepare(rate);
        std::vector<float> buf(static_cast<std::size_t>(rate));
        for (std::size_t i = 0; i < buf.size(); ++i) buf[i] = 0.5f * std::sin(2.0f * pi * 220.0f * i / rate);
        const auto t0 = std::chrono::steady_clock::now();
        for (std::size_t at = 0; at < buf.size(); at += 256) {
            const auto n = static_cast<unsigned int>(std::min<std::size_t>(256, buf.size() - at));
            c.process(buf.data() + at, buf.data() + at, n, s);
        }
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("one second of audio in %.1f ms: %.1f %% of a core here\n", sec * 1e3, sec * 100.0);
    }

    // --- the APC played from MIDI: a note's pitch sets its rate, no note leaves it silent
    {
        vacmod::Settings m;
        m.source = vacmod::Settings::apc;
        m.drive = 0.8f;
        m.carrierLevel = 0.0f;       // no carrier: the modulator's bleed through the pair is what is heard
        m.apcPulse = 0.0f;           // a short pulse: no stepped divisions, the astable's rate itself
        m.apcHzPlayed = 220.0f;      // A3
        const std::vector<float> y = run(m, 0.0f, 0.0f, 2.0f);
        float best = 0.0f, bestHz = 0.0f;
        for (float hz = 150.0f; hz < 300.0f; hz += 2.0f)
            if (level(y, hz) > best) best = level(y, hz), bestHz = hz;
        std::printf("APC played at A3: strongest at %.0f Hz\n", bestHz);
        check("a MIDI note sets the APC's rate (A3: 220 Hz)", std::fabs(bestHz - 220.0f) <= 4.0f);
        m.apcGate = 0.0f;            // no note held
        const std::vector<float> quiet = run(m, 0.0f, 0.0f, 2.0f);
        check("no note held: the APC is silent", rms(quiet) < rms(y) * 0.05f);
    }
    // --- another track at the MOD jack, and the track itself as the carrier
    {
        const int n = static_cast<int>(1.5f * rate);
        std::vector<float> self(static_cast<std::size_t>(n)), other(static_cast<std::size_t>(n)), out(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            self[static_cast<std::size_t>(i)] = 0.5f * std::sin(2.0f * pi * 1000.0f * i / rate);
            other[static_cast<std::size_t>(i)] = 0.5f * std::sin(2.0f * pi * 150.0f * i / rate);
        }
        vacmod::Settings t;
        t.source = vacmod::Settings::trackTimesInput;   // OTHER x THIS
        t.drive = 0.35f;
        t.carrierLevel = 0.8f;
        vacmod::Circuit c;
        c.prepare(rate);
        c.process(self.data(), out.data(), static_cast<unsigned int>(n), t, other.data());
        const std::vector<float> y(out.end() - static_cast<long>(rate / 2), out.end());
        const float lsb = level(y, 850.0f), usb = level(y, 1150.0f), sine = level(y, 417.0f);
        std::printf("OTHER x THIS: 850 Hz %.1f dB, 1150 Hz %.1f dB, the sine's 417 Hz %.1f dB\n", db(lsb), db(usb), db(sine));
        check("OTHER x THIS: the two tracks' sum and difference appear", lsb > 1e-3f && usb > 1e-3f);
        check("...and not the internal sine's", db(sine) < db(lsb) - 20.0f);
        vacmod::Settings o;
        o.source = vacmod::Settings::track;            // OTHER TRACK against the sine
        o.drive = 0.35f;
        vacmod::Circuit c2;
        c2.prepare(rate);
        c2.process(self.data(), out.data(), static_cast<unsigned int>(n), o, other.data());
        const std::vector<float> z(out.end() - static_cast<long>(rate / 2), out.end());
        check("OTHER TRACK: the other track is the modulator (417 +- 150 Hz)", level(z, 567.0f) > 1e-4f && level(z, 267.0f) > 1e-4f &&
                                                                                  level(z, 1417.0f) < level(z, 567.0f) * 0.3f);
    }

    std::printf(failures ? "test_vacmod: %d FAILED\n" : "test_vacmod: ok\n", failures);
    return failures ? 1 : 0;
}
