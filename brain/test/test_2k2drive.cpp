// 2K2DRIVE: the circuit on the bench (where it stands, its gain against the design's sums, the grid's blocking, the screen's
// sag, the tone stack, the rails), and the insert through its cell (DRIVE, the three vactrols, CV, the sidechain, MIX in
// step, silence, a NaN, knobs flung).
#include "CellRig.hpp"

#include "MIXER/TUBE2K2DRIVE/Drive2k2.hpp"

using namespace rig;

namespace {

constexpr double tau = 6.283185307179586;
void sine(Sound& s, double hz, double loud, std::size_t from = 0)
{
    for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] = s.r[i] = static_cast<float>(loud * std::sin(tau * hz * static_cast<double>(i + from) / 48000.0));
}
/// The circuit alone: @p volts of a sine in, its level at @p look out.
double bench(const k2d::Settings& s, double leg, double volts, double hz, double look, k2d::Channel* after = nullptr)
{
    k2d::Channel c;
    c.turn(s), c.prepare(48000.0), c.turn(s);
    std::vector<float> y;
    for (int i = 0; i < 24000; ++i) y.push_back(static_cast<float>(c.run(volts * std::sin(tau * hz * i / 48000.0), leg)));
    if (after) *after = c;
    return tone(y, 0.25, 0.5, look);
}

}  // namespace

int main()
{
    using k2d::Settings;
    {   // the quiet point: what settles is what the tube's curve and the resistors say
        k2d::Channel c;
        c.turn({}), c.prepare(48000.0);
        for (int i = 0; i < 24000; ++i) c.run(0.0, 1.0e5);
        std::printf("quiet: plate %.0f V, screen %.0f V, supply %.0f V, %.2f mA\n", c.plate(), c.screenVolts(), c.supply(), c.current() * 1000.0);
        const double s = c.screenVolts() / 75.0, due = s * std::sqrt(s) * 2.48e-3 * std::exp(0.383 * (-2.4 / s + 0.5));
        CHECK(std::fabs(c.current() / due - 1.0) < 0.01);
        CHECK(c.plate() > 90 && c.plate() < 115 && c.screenVolts() > 40 && c.screenVolts() < 55 && c.supply() > 140 && c.supply() < 147);
    }
    {   // the op-amps: 5.7 times, then 1 + 220 k / (1 k + the leg)
        k2d::Stage one(47.0e3, 100.0e-12, 1.0e-6), two(220.0e3, 47.0e-12, 1.0e-6);
        one.prepare(192000.0), two.prepare(192000.0);
        std::vector<float> a, b;
        for (int i = 0; i < 96000; ++i) {
            const double x = 0.001 * std::sin(tau * 1000.0 * i / 192000.0);
            a.push_back(static_cast<float>(one.run(x, 1.0e4))), b.push_back(static_cast<float>(two.run(x, 11.0e3)));
        }
        const auto gain = [](const std::vector<float>& y) { double re = 0, im = 0; for (std::size_t i = 48000; i < 96000; ++i) re += static_cast<double>(y[i]) * std::sin(tau * static_cast<double>(i) / 192.0), im += static_cast<double>(y[i]) * std::cos(tau * static_cast<double>(i) / 192.0); return std::hypot(re, im) / 24000.0 / 0.001; };
        std::printf("gains %.2f, %.2f\n", gain(a), gain(b));
        CHECK(std::fabs(gain(a) - 5.7) < 0.05 && std::fabs(gain(b) - 21.0) < 0.3);
        double most = 0;
        for (int i = 0; i < 96000; ++i) most = std::max(most, std::fabs(two.run(3.0 * std::sin(tau * i / 192.0), 1.0e3)));
        CHECK(most <= k2d::Stage::rail && most > k2d::Stage::knee);
    }
    {   // harmonics come with the level; the second first, as from one tube
        const double quiet = dB(bench({}, 1.0e5, 0.002, 200, 400) / bench({}, 1.0e5, 0.002, 200, 200)), loud = dB(bench({}, 1.0e5, 0.1, 200, 400) / bench({}, 1.0e5, 0.1, 200, 200));
        const double third = dB(bench({}, 1.0e5, 0.1, 200, 600) / bench({}, 1.0e5, 0.1, 200, 200));
        std::printf("second %.0f dB quiet, %.0f loud; third %.0f\n", quiet, loud, third);
        CHECK(quiet < -35 && loud > -15 && third < loud - 6);
    }
    {   // pushed: the grid conducts and its capacitor takes the bias down, the screen sags; then it all comes back
        k2d::Channel c;
        c.turn({}), c.prepare(48000.0);
        const double screen = c.screenVolts();
        for (int i = 0; i < 24000; ++i) c.run(0.25 * std::sin(tau * 200.0 * i / 48000.0), 100.0);
        CHECK(c.screenVolts() < screen - 4.0);
        for (int i = 0; i < 480; ++i) c.run(0.0, 100.0);
        const double soon = c.grid();
        for (int i = 0; i < 48000; ++i) c.run(0.0, 100.0);
        std::printf("the grid 10 ms after %.2f V, at rest %.2f V\n", soon, c.grid());
        CHECK(soon < c.grid() - 0.5 && std::fabs(c.grid() + 2.4) < 0.02);
    }
    {   // the tone stack
        Settings dull, bright, thin, deep;
        dull.treble = 0, bright.treble = 1, thin.low = 0, deep.low = 1;
        const double highs = dB(bench(bright, 1.0e5, 0.002, 6000, 6000) / bench(dull, 1.0e5, 0.002, 6000, 6000)), lows = dB(bench(deep, 1.0e5, 0.002, 80, 80) / bench(thin, 1.0e5, 0.002, 80, 80));
        std::printf("TREBLE %.0f dB at 6 kHz, LOW %.0f dB at 80 Hz\n", highs, lows);
        CHECK(highs > 5 && lows > 12);
    }
    {   // a vactrol: green opens most and soonest, blue least and last
        std::array<double, 3> ohms{}, soon{};
        for (int k = 0; k < 3; ++k) {
            k2d::Vactrol v;
            v.prepare(48000.0);
            CHECK(1.0 / v.next(k, 0.0) > 1.0e6);
            double g = 0;
            for (int i = 0; i < 48000; ++i) { g = v.next(k, 5.0); if (i == 480) soon[static_cast<std::size_t>(k)] = g; }
            ohms[static_cast<std::size_t>(k)] = 1.0 / g, soon[static_cast<std::size_t>(k)] /= g;
        }
        std::printf("lit: red %.0f, green %.0f, blue %.0f ohms\n", ohms[0], ohms[1], ohms[2]);
        CHECK(ohms[1] < ohms[0] && ohms[0] < ohms[2] && ohms[2] < 10.0e3 && soon[1] > soon[0] && soon[0] > soon[2]);
    }

    Rig r("tube2k2drive");
    CHECK(r.d->paramCount == 13 && std::string(r.d->category) == "distortion");
    const auto at = [&](double loud, double hz, double look, const Sound* side = nullptr) { r.host.restartPipe(0); Sound s(0.8); sine(s, hz, loud), r.run(s, side); return tone(s.l, 0.4, 0.8, look); };
    r.fresh(), r.set("drive", 0);
    const double shut = at(0.01, 400, 400);
    r.set("cv", 5);
    const double open = at(0.01, 400, 400);
    std::printf("5 V of CV: %+.1f dB\n", dB(open / shut));
    CHECK(dB(open / shut) > 15);
    r.set("cv", 0), r.set("follow", 1), r.set("key", 1);
    {   // another track opens it, its own level does not
        Sound none(0.8), key(0.8);
        sine(key, 100, 0.7);
        const double without = at(0.01, 400, 400, &none), with = at(0.01, 400, 400, &key);
        CHECK(std::fabs(dB(without / shut)) < 0.5 && dB(with / shut) > 12);
    }
    r.fresh(), r.set("drive", 0), r.set("input", -24);
    {   // MIX in step, and the right way up: half of each is never less than either
        const double wet = at(0.1, 1500, 1500);
        r.set("mix", 0.5);
        const double half = at(0.1, 1500, 1500);
        r.set("mix", 0);
        const double dry = at(0.1, 1500, 1500);
        CHECK(std::fabs(dry - 0.1) < 0.002 && half > 0.5 * (wet + dry) * 0.93);
    }
    {   // MONO: one pedal, both sides the same
        r.fresh(), r.set("stereo", 0);
        Sound s(0.3);
        sine(s, 300, 0.1);
        for (float& x : s.r) x = 0;
        r.run(s);
        CHECK(s.l == s.r && level(s.l, 0.1, 0.3) > 0.01);
    }
    {   // DRIVE flung: no step steeper than the sound's own
        r.fresh(), r.set("drive", 0.3);
        Sound a(0.4), b(0.4);
        sine(a, 200, 0.05), sine(b, 200, 0.05, a.l.size());
        r.run(a), r.set("drive", 0.6), r.set("treble", 0.9), r.run(b);
        const auto steepest = [](const std::vector<float>& x, std::size_t from) { double m = 0; for (std::size_t i = from + 1; i < x.size(); ++i) m = std::max(m, std::fabs(static_cast<double>(x[i] - x[i - 1]))); return m; };
        CHECK(steepest(b.l, 0) < 1.5 * std::max(steepest(a.l, a.l.size() / 2), steepest(b.l, b.l.size() / 2)));
    }
    { r.fresh(); r.set("drive", 1); Sound s(0.5); r.run(s); CHECK(peak(s.l, 0.0, 0.5) < 1e-3); }
    { Sound s(0.5); sine(s, 440, 0.3), s.l[1000] = NAN, s.r[2000] = INFINITY; r.run(s); CHECK(peak(s.l, 0, 0.5) < 4.0 && peak(s.r, 0, 0.5) < 4.0); Sound t(1.0); sine(t, 440, 0.1); r.run(t); CHECK(level(t.r, 0.5, 0.9) > 0.05 && std::isfinite(level(t.l, 0.5, 0.9))); }

    std::printf(failures ? "%d FAILED\n" : "test_2k2drive: all passed\n", failures);
    return failures ? 1 : 0;
}
