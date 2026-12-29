// The ENDLESS insert through CellHost: a plucked string held for ever and in tune, its timbre, LENGTH's time, no jump
// where the sines take over, SWAP and STACK, HOLD, CLEAR, a chord, the octaves, the pedal's gain, noise that is not
// taken for a note, silence, a NaN.
#include "CellRig.hpp"

#include <initializer_list>

using namespace rig;

namespace {

/// A plucked string: eight harmonics, each dying sooner than the one below it, after a click of noise.
void pluck(Sound& s, double hz, double from, double loud, double dies = 0.8, double upto = 1e9)
{
    unsigned dice = 3;
    for (auto i = static_cast<std::size_t>(from * 48000.0); i < s.l.size(); ++i) {
        const double t = static_cast<double>(i) / 48000.0 - from;
        double y = 0.0;
        for (int h = 1; h <= 8; ++h) y += std::sin(6.283185307179586 * hz * h * t + 0.7 * h) * std::exp(-t * h / dies) / h;
        dice = dice * 1664525u + 1013904223u;
        y += 0.5 * (static_cast<double>(dice >> 8) / 8388608.0 - 1.0) * std::exp(-t * 400.0);
        if (from + t > upto) y *= std::exp(-(from + t - upto) * 80.0);   // the finger lifted
        s.l[i] += static_cast<float>(loud * y), s.r[i] = s.l[i];
    }
}
double loudestStep(const std::vector<float>& x, double from, double upto)   ///< dB between neighbouring 40 ms
{
    double most = 0.0;
    for (double t = from; t + 0.08 < upto; t += 0.04) most = std::max(most, std::fabs(dB(level(x, t, t + 0.04)) - dB(level(x, t + 0.04, t + 0.08))));
    return most;
}

}  // namespace

int main()
{
    Rig r("endless");
    const auto plain = [&] {   // the partials alone, the pedal's gain at one
        r.fresh();
        for (const char* id : {"sustain", "drift", "width", "damp"}) r.set(id, 0.0);
        r.set("bloom", 0.1), r.set("length", 1.0);
        r.host.restartPipe(0);
    };
    CHECK(r.d->paramCount == 19 && std::string(r.d->category) == "compressor");
    CHECK(r.host.paramIndex("hold") == cell::knobOf(26));

    // a string that is gone after two seconds is still there after nine, at its pitch and its timbre
    for (const double hz : {82.41, 220.0, 659.3}) {
        plain();
        Sound s(9.5); pluck(s, hz, 0.2, 0.2); const Sound dry = s; r.run(s);
        const double early = dB(tone(s.l, 0.45, 0.85, hz)), late = dB(tone(s.l, 8.0, 9.0, hz)), third = dB(tone(s.l, 8.0, 9.0, 3.0 * hz) / tone(s.l, 8.0, 9.0, hz));
        double best = 0.0, at = 0.0;   // its pitch, over one long second
        for (double c = -30.0; c <= 30.0; c += 1.0) if (const double a = tone(s.l, 6.0, 9.0, hz * std::exp2(c / 1200.0)); a > best) best = a, at = c;
        std::printf("%.1f Hz: %.1f dB, 8 s later %.1f (the string alone %.1f), %+.0f cents, third %.1f dB, steps %.1f dB\n", hz, early, late, dB(tone(dry.l, 8.0, 9.0, hz)), at, third, loudestStep(s.l, 0.5, 9.0));
        CHECK(std::fabs(late - early) < 3.5 && std::fabs(at) <= 4.0 && third > -22.0 && third < -4.0 && loudestStep(s.l, 0.5, 9.0) < 1.5);
    }

    // LENGTH: 4 s of it to -60 dB
    { plain(); r.set("length", 0.985 * std::log(4.0) / std::log(120.0)); Sound s(5.0); pluck(s, 220, 0.2, 0.2, 0.15); r.run(s);
      const double fall = dB(tone(s.l, 1.0, 1.4, 220)) - dB(tone(s.l, 3.0, 3.4, 220)); std::printf("LENGTH 4 s: %.1f dB in 2 s\n", fall); CHECK(std::fabs(fall - 30.0) < 4.0); }

    // a second note: SWAP lets the first go, STACK keeps both
    const auto second = [&](double stack) { plain(); r.set("notes", stack); Sound s(6.0); pluck(s, 220, 0.2, 0.2, 0.8, 1.9), pluck(s, 311.1, 2.0, 0.2); r.run(s); return std::pair{dB(tone(s.l, 4.5, 5.5, 220)), dB(tone(s.l, 4.5, 5.5, 311.1))}; };
    const auto swapped = second(0), stacked = second(1);
    std::printf("SWAP %.1f / %.1f dB, STACK %.1f / %.1f dB\n", swapped.first, swapped.second, stacked.first, stacked.second);
    CHECK(swapped.first < -60.0 && swapped.second > -22.0 && stacked.first > -22.0 && stacked.second > -22.0);

    // HOLD: what sounded stays, what is played over it is not taken; let go, with SWAP, the next note replaces it
    {
        plain();
        Sound a(1.5); pluck(a, 220, 0.1, 0.2); r.run(a);
        r.set("hold", 1);
        Sound b(4.0); pluck(b, 311.1, 0.5, 0.2, 0.3); r.run(b);
        CHECK(dB(tone(b.l, 2.8, 3.8, 220)) > -22.0 && dB(tone(b.l, 2.8, 3.8, 311.1)) < -55.0);
        r.set("hold", 0), r.set("clear", 1);
        Sound c(1.0); r.run(c);
        r.set("clear", 0);
        Sound d(1.0); r.run(d);
        CHECK(peak(d.l, 0.5, 1.0) < 1e-4);
    }

    // a chord, every note of it
    { plain(); Sound s(6.0); for (const double hz : {110.0, 164.8, 220.0, 277.2, 329.6}) pluck(s, hz, 0.2, 0.08); r.run(s);
      for (const double hz : {110.0, 164.8, 220.0, 277.2, 329.6}) CHECK(dB(tone(s.l, 4.5, 5.5, hz)) > -32.0); }

    // the octaves
    { plain(); r.set("down", 1); Sound s(4.0); pluck(s, 220, 0.2, 0.2); r.run(s); CHECK(dB(tone(s.l, 2.8, 3.8, 110)) > -22.0); }
    { plain(); r.set("up", 1); Sound s(4.0); pluck(s, 3000, 0.2, 0.2); Sound t = s; r.run(s); CHECK(dB(tone(s.l, 2.8, 3.8, 6000)) > -24.0); }

    // the pedal alone: 40 dB between two tones become few, and RING off there is no note without a string
    {
        r.fresh(); r.set("sustain", 1), r.set("ring", 0), r.set("gate", 0); r.host.restartPipe(0);
        Sound s(4.0);
        for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] = s.r[i] = static_cast<float>((i < 96000 ? 0.5 : 0.005) * std::sin(6.283185307179586 * 220.0 * static_cast<double>(i) / 48000.0));
        r.run(s);
        const double between = dB(level(s.l, 1.0, 1.9) / level(s.l, 3.0, 3.9));
        std::printf("40 dB become %.1f\n", between);
        CHECK(between < 8.0);
        Sound t(3.0); pluck(t, 220, 0.1, 0.2, 0.2); r.run(t);
        CHECK(level(t.l, 2.6, 2.9) < 0.02);
    }

    // hiss under SENSE and the gate is neither held nor lifted
    { r.fresh(); Sound s(3.0); unsigned dice = 9; for (float& x : s.l) dice = dice * 1664525u + 1013904223u, x = 0.0003f * (static_cast<float>(dice >> 8) / 8388608.0f - 1.0f); s.r = s.l; r.run(s); CHECK(peak(s.l, 1.0, 3.0) < 0.002); }

    // for ever is no louder after a minute; all of it at once stays in bounds
    { plain(); r.set("sustain", 0.45); Sound s(60.0); pluck(s, 220, 0.2, 0.3); r.run(s); CHECK(std::fabs(dB(level(s.l, 58.0, 59.9) / level(s.l, 5.0, 7.0))) < 1.0); }
    { r.fresh(); for (const char* id : {"sustain", "length", "down", "up", "drift", "width", "heat", "level", "notes"}) r.set(id, 1.0); Sound s(6.0); for (int k = 0; k < 10; ++k) pluck(s, 110.0 * std::exp2(k * 5 / 12.0), 0.2 + 0.4 * k, 0.2); r.run(s); CHECK(peak(s.l, 0, 6) < 1.05 && peak(s.r, 0, 6) < 1.05); }

    // silence stays silence, what is no number does not stay
    { r.fresh(); Sound s(1.0); r.run(s); CHECK(peak(s.l, 0, 1) < 1e-6); }
    { Sound s(1.0); pluck(s, 220, 0, 0.2), s.l[5000] = NAN; r.run(s); Sound t(1.0); pluck(t, 220, 0, 0.2); r.run(t); CHECK(peak(t.l, 0, 1) < 1.1 && level(t.l, 0.5, 0.9) > 0.01); }

    std::printf(failures ? "%d FAILED\n" : "test_endless: all passed\n", failures);
    return failures ? 1 : 0;
}
