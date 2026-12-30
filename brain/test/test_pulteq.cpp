// The PULTEQ insert through CellHost: flat as it starts, its curves as Pult-EQ's Faust program has them, the low trick,
// the 16 kHz switch where it belongs, middle and side apart, DRIVE's harmonics and its level, the oversampling, no click
// from a switch, silence, a NaN.
#include "CellRig.hpp"

#include <algorithm>

using namespace rig;

namespace {

constexpr double tau = 6.283185307179586;
void sine(Sound& s, double hz, double loud, double right = 1.0)
{
    for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] = static_cast<float>(loud * std::sin(tau * hz * static_cast<double>(i) / 48000.0)), s.r[i] = static_cast<float>(right * static_cast<double>(s.l[i]));
}

}  // namespace

int main()
{
    Rig r("pulteq");
    CHECK(r.d->paramCount == 22 && std::string(r.d->category) == "equalizer");
    const auto at = [&](double hz, bool other = false, double right = 1.0) {   // dB at a frequency, as it is set
        r.host.restartPipe(0);
        Sound s(0.6);
        sine(s, hz, 0.1, right);
        r.run(s);
        return dB(tone(other ? s.r : s.l, 0.3, 0.6, hz) / 0.1);
    };
    const auto near = [](double is, double due) { if (std::fabs(is - due) > 0.35) std::printf("%.2f dB, due %.2f\n", is, due); return std::fabs(is - due) <= 0.35; };

    r.fresh();
    for (const double hz : {30.0, 1000.0, 15000.0}) CHECK(std::fabs(at(hz)) < 0.1);
    // full boost and cut, against upstream's own program at 192 kHz, whose flat is -0.6 dB
    r.set("boostlow", 10);
    CHECK(near(at(40), 10.7) && near(at(400), 6.3) && near(at(4000), 0.2));
    r.set("low", 1), r.set("attenlow", 10);   // the trick: up at 40 Hz, down at 1 kHz
    CHECK(near(at(40), 8.5) && near(at(1000), -6.9) && near(at(4000), -1.6));
    r.fresh(), r.set("boosthigh", 10), r.set("high", 0);
    CHECK(near(at(400), 7.2) && near(at(3000), 10.8) && near(at(60), 0.6));
    r.set("bandwidth", 10);
    CHECK(near(at(3000), 6.8) && near(at(400), 5.8));
    r.fresh(), r.set("attenhigh", 10);
    CHECK(near(at(4000), -4.3) && near(at(100), -2.9));
    r.set("cut", 2);
    CHECK(near(at(4000), -8.6));
    // each higher switch leaves more of the middle alone: 16K too, whose capacitor upstream has wrong
    {
        double before = 100.0;
        for (int k = 0; k < 7; ++k) {
            r.fresh(), r.set("boosthigh", 10), r.set("high", k);
            const double now = at(800);
            CHECK(now < before + 0.05);
            before = now;
        }
    }
    // middle and side: the front is the middle's, "s." the side's
    r.fresh(), r.set("eq", 2), r.set("boostlow", 10), r.set("s.attenlow", 10);
    CHECK(near(at(40), 10.7) && near(at(40, true), 10.7) && near(at(40, false, -1.0), -9.8));
    r.set("eq", 0);
    CHECK(std::fabs(at(40)) < 0.05);

    // DRIVE: harmonics, more with more; about as loud as without; oversampled, what would fold back stays out
    {
        const auto third = [&](int drive, int sampling, double hz, double look, double& loud) {
            r.fresh(), r.set("drive", drive), r.set("sampling", sampling);
            Sound s(0.6);
            sine(s, hz, 0.5), r.run(s);
            loud = dB(tone(s.l, 0.3, 0.6, hz) / 0.5);
            return dB(tone(s.l, 0.3, 0.6, look) / 0.5);
        };
        double loud = 0, loudHot = 0, any = 0;
        const double off = third(0, 1, 500, 1500, any), mild = third(3, 1, 500, 1500, loud), much = third(10, 1, 500, 1500, loudHot);
        std::printf("third harmonic: %.0f, %.0f, %.0f dB; level %+.1f, %+.1f dB\n", off, mild, much, loud, loudHot);
        CHECK(off < -90 && mild > -60 && much > mild + 6 && std::fabs(loud) < 2.0 && std::fabs(loudHot) < 3.0);
        const double plain = third(10, 0, 9000, 48000 - 4 * 9000 - 9000 + 6000, any), folded1 = third(10, 0, 9000, 48000 - 27000, any), folded2 = third(10, 1, 9000, 48000 - 27000, any), folded4 = third(10, 2, 9000, 48000 - 27000, any);
        std::printf("folded third of 9 kHz: %.0f, %.0f, %.0f dB (%.0f)\n", folded1, folded2, folded4, plain);
        CHECK(folded2 < folded1 - 20 && folded4 < folded1 - 20);
    }
    // half MIX with the tube on: the dry sound is in step, nothing is combed out
    r.fresh(), r.set("drive", 1), r.set("mix", 0.5);
    CHECK(std::fabs(at(12000)) < 1.0);

    // a switch turned, M/S, the tube, a knob flung while a tone sounds: no step greater than the sine's own
    {
        const auto flung = [&](const char* id, double to, double hz) {
            r.fresh(), r.set("boostlow", 6), r.set("attenlow", 6), r.set("boosthigh", 4);
            Sound a(0.5), b(0.5);
            sine(a, hz, 0.2);
            for (std::size_t i = 0; i < b.l.size(); ++i) b.l[i] = b.r[i] = static_cast<float>(0.2 * std::sin(tau * hz * static_cast<double>(i + a.l.size()) / 48000.0));
            r.run(a), r.set(id, to), r.run(b);
            const auto steepest = [](const std::vector<float>& x, std::size_t from) { double m = 0; for (std::size_t i = from + 1; i < x.size(); ++i) m = std::max(m, std::fabs(static_cast<double>(x[i] - x[i - 1]))); return m; };
            const double was = std::max(steepest(a.l, a.l.size() / 2), steepest(b.l, b.l.size() / 2));
            const double now = std::max(steepest(b.l, 0), std::fabs(static_cast<double>(b.l[0] - a.l.back())));
            if (now > 1.6 * was) std::printf("%s: a step of %.4f, %.4f without\n", id, now, was);
            return now <= 1.6 * was;
        };
        CHECK(flung("low", 0, 200) && flung("high", 0, 200) && flung("eq", 2, 200) && flung("eq", 0, 200) && flung("drive", 5, 200) && flung("boostlow", 0, 200) && flung("mix", 0, 200));
    }
    { r.fresh(); r.set("boostlow", 10), r.set("drive", 10); Sound s(0.5); r.run(s); CHECK(peak(s.l, 0, 0.5) < 1e-6); }
    { Sound s(0.5); sine(s, 440, 0.3), s.l[1000] = NAN, s.r[2000] = INFINITY; r.run(s); CHECK(peak(s.l, 0, 0.5) < 6.0 && peak(s.r, 0, 0.5) < 20.0); Sound t(1.0); sine(t, 440, 0.1); r.run(t); CHECK(peak(t.r, 0.5, 1) < 1.0 && level(t.r, 0.5, 0.9) > 0.05); }

    std::printf(failures ? "%d FAILED\n" : "test_pulteq: all passed\n", failures);
    return failures ? 1 : 0;
}
