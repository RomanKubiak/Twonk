// The OPENFILTER insert through CellHost: flat as it starts, sample for sample; its bands where they are set and as loud
// as the drawn curve says, in each place and quality; the dynamics, by its own sound and by the sidechain; LISTEN and
// DELTA; the delays; no click from a switch; the pictures only while they are asked for; and the two filters in one loop.
#include "CellRig.hpp"
#include "dsp/kernel/ChannelFilter.h"

#include <algorithm>
#include <random>

using namespace rig;

namespace {

constexpr double tau = 6.283185307179586;
double place(double hz) { return std::log(hz / 20.0) / std::log(1000.0); }
double ratio(double low, double high, double v) { return std::log(v / low) / std::log(high / low); }
void sine(Sound& s, double hz, double loud, double right = 1.0)
{
    for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] = static_cast<float>(loud * std::sin(tau * hz * static_cast<double>(i) / 48000.0)), s.r[i] = static_cast<float>(right * static_cast<double>(s.l[i]));
}
void noise(Sound& s, float loud)
{
    std::mt19937 any(7);
    std::uniform_real_distribution<float> to(-loud, loud);
    for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] = to(any), s.r[i] = to(any);
}

/// processPair against process of each: ramping, fading, out of step.
void pair()
{
    std::mt19937 any(3);
    std::uniform_real_distribution<double> to(-1.0, 1.0);
    std::uniform_int_distribution<int> what(0, 9), length(1, 300);
    of::ChannelFilter a, b, c, d;
    double worst = 0.0;
    for (int k = 0; k < 4000; ++k) {
        const int event = what(any);
        if (event < 3) {
            of::BandParams p;
            p.used = true, p.freq = 60.0 * std::pow(200.0, 0.5 + 0.5 * to(any)), p.gainDb = 18.0 * to(any), p.q = 3.0;
            p.shape = of::Shape::Bell;
            const of::DigitalDesign design = of::designBand(p, 48000.0);
            of::SvfCoeffs s[of::kMaxSections];
            for (int i = 0; i < design.count; ++i) s[i] = of::toSvf(design.biquads[static_cast<std::size_t>(i)]);
            a.setCoeffs(s, design.count, 32), c.setCoeffs(s, design.count, 32);
            if (event) b.setCoeffs(s, design.count, 32), d.setCoeffs(s, design.count, 32);
        } else if (event == 3) a.fadeTo(k % 3 != 0, 240), c.fadeTo(k % 3 != 0, 240);
        else if (event == 4) b.fadeTo(k % 4 != 0, 240), d.fadeTo(k % 4 != 0, 240);
        const int n = length(any);
        std::vector<double> l(static_cast<std::size_t>(n)), r(l), x, y;
        for (double& v : l) v = to(any);
        for (double& v : r) v = to(any);
        x = l, y = r;
        of::ChannelFilter::processPair(a, l.data(), b, r.data(), n);
        c.process(x.data(), n), d.process(y.data(), n);
        for (std::size_t i = 0; i < l.size(); ++i) worst = std::max({worst, std::fabs(l[i] - x[i]), std::fabs(r[i] - y[i])});
    }
    std::printf("two filters in one loop: %.1e apart\n", worst);
    CHECK(worst < 1e-10);
}

}  // namespace

int main()
{
    pair();
    Rig r("openfilter");
    CHECK(r.d->paramCount == 299 && std::string(r.d->category) == "equalizer");
    CHECK(std::string(r.d->params[50].id) == "balance" && std::string(r.d->params[51].id) == "b1.on");
    const auto at = [&](double hz, bool other = false, double right = 1.0, double loud = 0.1) {   // dB at a frequency, as it is set
        r.host.restartPipe(0);
        Sound s(0.8);
        sine(s, hz, loud, right), r.run(s);
        return dB(tone(other ? s.r : s.l, 0.4, 0.8, hz) / loud);
    };
    const auto near = [](double is, double due, double by = 0.3) { if (std::fabs(is - due) > by) std::printf("%.2f dB, due %.2f\n", is, due); return std::fabs(is - due) <= by; };
    std::vector<float> row(cell::tracePoints);
    const auto curve = [&](int which, double hz) {   // the drawn one, once it has come to rest
        Sound still(0.1);
        for (int i = 0; i < 6; ++i) r.host.trace(0, 0, row.data(), cell::tracePoints), r.run(still), std::this_thread::sleep_for(std::chrono::milliseconds(20));
        CHECK(r.host.trace(0, which, row.data(), cell::tracePoints) == cell::tracePoints);
        const double x = place(hz) * 511.0;
        const auto i = std::min<std::size_t>(510, static_cast<std::size_t>(x));
        return static_cast<double>(row[i]) + (x - static_cast<double>(i)) * static_cast<double>(row[i + 1] - row[i]);
    };

    // nothing set: what goes in comes out
    r.fresh();
    { Sound s(0.5), was(0.5); noise(s, 0.5), was = s; r.run(s); CHECK(s.l == was.l && s.r == was.r); }

    // every shape: the sound is where the curve is, and so in NATURAL and LINEAR
    for (int shape = 0; shape < 10; ++shape)
        for (int quality = 0; quality < 3; ++quality) {
            r.fresh(), r.set("b3.on", 1), r.set("b3.shape", shape), r.set("b3.freq", place(2000)), r.set("b3.gain", 9), r.set("b3.slope", 2), r.set("quality", quality);
            { Sound s(0.3); r.run(s); std::this_thread::sleep_for(std::chrono::milliseconds(60)); }   // LINEAR's kernel is made on the side
            for (const double hz : {300.0, 1500.0, 2600.0, 9000.0}) {
                const double drawn = curve(0, hz);
                Sound s(0.8);
                sine(s, hz, 0.1), r.run(s);
                const double heard = dB(tone(s.l, 0.4, 0.8, hz) / 0.1);
                if (drawn > -50.0 && !near(heard, drawn, 0.25)) std::printf("shape %d, quality %d, %.0f Hz\n", shape, quality, hz), ++failures;
            }
        }
    r.fresh(), r.set("b1.on", 1), r.set("b1.freq", place(1000)), r.set("b1.gain", 6);
    CHECK(near(at(1000), 6.0, 0.05));
    r.set("scale", -100);
    CHECK(near(at(1000), -6.0, 0.05));
    r.set("scale", 100), r.set("b1.on", 2);
    CHECK(near(at(1000), 0.0, 0.01));

    // the places
    r.set("b1.on", 1), r.set("b1.place", 1);
    CHECK(near(at(1000), 6.0) && near(at(1000, true), 0.0));
    r.set("b1.place", 2);
    CHECK(near(at(1000), 0.0) && near(at(1000, true), 6.0));
    CHECK(near(curve(0, 1000), 0.0) && near(curve(1, 1000), 6.0));
    r.set("b1.place", 3);
    CHECK(near(at(1000), 6.0) && near(at(1000, false, -1.0), 0.0));
    r.set("b1.place", 4);
    CHECK(near(at(1000), 0.0) && near(at(1000, false, -1.0), 6.0));
    CHECK(near(curve(2, 1000), 0.0) && near(curve(3, 1000), 6.0));

    // moving: loud is taken down, quiet left alone; BELOW the other way round; by the sidechain when it is told to
    const auto dynamic = [&] { r.fresh(), r.set("b1.on", 1), r.set("b1.freq", place(1000)), r.set("b1.dynamic", 1), r.set("b1.range", -12), r.set("b1.auto", 0), r.set("b1.threshold", -30), r.set("b1.ratio", ratio(1, 100, 100)); };
    dynamic();
    const double loud = at(1000, false, 1.0, 0.5), quiet = at(1000, false, 1.0, 0.005);
    std::printf("DYNAMIC, -12 dB: loud %.1f, quiet %.1f dB\n", loud, quiet);
    CHECK(near(loud, -12.0, 0.8) && near(quiet, 0.0, 0.3));
    r.set("b1.trigger", 1);
    CHECK(near(at(1000, false, 1.0, 0.5), 0.0, 0.3) && near(at(1000, false, 1.0, 0.005), -12.0, 0.8));
    dynamic(), r.set("b1.key", 1);
    {
        Sound s(0.8), key(0.8), none(0.8);
        sine(s, 1000, 0.5), sine(key, 1000, 0.5), r.run(s, &none);
        const double alone = dB(tone(s.l, 0.4, 0.8, 1000) / 0.5);
        sine(s, 1000, 0.5), r.run(s, &key);
        const double keyed = dB(tone(s.l, 0.4, 0.8, 1000) / 0.5);
        std::printf("by the sidechain: %.1f, silent %.1f dB\n", keyed, alone);
        CHECK(near(alone, 0.0, 0.3) && near(keyed, -12.0, 0.8));
    }
    // SPECTRAL: the pitch that sticks out, not the noise round it
    r.fresh(), r.set("b1.on", 1), r.set("b1.freq", place(2000)), r.set("b1.q", ratio(0.1, 40, 0.3)), r.set("b1.dynamic", 2), r.set("b1.range", -12), r.set("b1.threshold", -90), r.set("b1.ratio", 1);
    {
        Sound s(1.6), was(1.6);
        noise(s, 0.05);
        for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] += static_cast<float>(0.3 * std::sin(tau * 2000.0 * static_cast<double>(i) / 48000.0)), s.r[i] = s.l[i];
        was = s, r.run(s);
        const double pitch = dB(tone(s.l, 0.8, 1.6, 2000) / tone(was.l, 0.8, 1.6, 2000));
        std::printf("SPECTRAL: the pitch %.1f dB\n", pitch);
        CHECK(pitch < -5.5);
    }

    // the delays it says it has are the ones it has
    const auto meters = [&] { std::vector<float> m(r.d->meterCount); r.host.takeMeters(0, m.data(), static_cast<int>(m.size())); return m; };
    for (const auto& [quality, length, look, due] : std::vector<std::array<int, 4>>{{0, 1, 0, 0}, {1, 1, 0, 76}, {0, 1, 2, 240}, {2, 0, 0, -1}, {2, 1, 0, -1}}) {
        r.fresh(), r.set("quality", quality), r.set("length", length), r.set("lookahead", look);
        { Sound s(0.5); r.run(s); }
        Sound s(0.8);
        s.l[100] = s.r[100] = 0.5f, r.run(s);
        const auto most = static_cast<int>(std::max_element(s.l.begin(), s.l.end()) - s.l.begin()) - 100;
        const auto said = static_cast<int>(std::lround(static_cast<double>(meters()[2]) * 48.0));
        std::printf("quality %d, length %d, lookahead %d: %d samples late, says %d\n", quality, length, look, most, said);
        CHECK(most == said && (due < 0 || most == due));
    }

    // LISTEN: the band's part alone; DELTA: only what it changes
    r.fresh(), r.set("b2.on", 1), r.set("b2.freq", place(1000)), r.set("b2.gain", 6), r.set("b2.q", ratio(0.1, 40, 4)), r.set("listen", 2);
    CHECK(near(at(1000), 0.0) && at(150) < -20.0);
    r.set("listen", 0), r.set("delta", 1);
    CHECK(near(at(1000), 0.0) && at(100) < -30.0);   // 6 dB more is as much again

    // a switch turned, a shape changed, a knob flung while a tone sounds: no step greater than the sine's own
    {
        const auto flung = [&](const char* id, double to, double hz) {
            r.fresh(), r.set("b1.on", 1), r.set("b1.freq", place(400)), r.set("b1.gain", 8);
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
        CHECK(flung("b1.on", 2, 400) && flung("b1.on", 0, 400) && flung("b1.shape", 2, 400) && flung("b1.gain", -20, 400) && flung("b1.freq", 0.9, 400) && flung("b1.place", 3, 400) && flung("output", -12, 400) && flung("scale", 0, 400));
    }

    // the pictures: only while somebody asks. The spectrum has the sound's peak where it is
    {
        r.fresh();
        Sound s(0.4);
        sine(s, 1000, 0.5);
        std::this_thread::sleep_for(std::chrono::milliseconds(700));
        r.run(s);
        const float before = meters()[5];
        r.set("b1.on", 1), r.set("b1.gain", 5), r.run(s);
        CHECK(meters()[5] == before);   // no new curve: nobody looked
        for (int i = 0; i < 12; ++i) { Sound t(0.1); sine(t, 1000, 0.5); r.host.trace(0, 0, row.data(), cell::tracePoints), r.run(t), std::this_thread::sleep_for(std::chrono::milliseconds(25)); }
        CHECK(meters()[5] != before);
        CHECK(r.host.trace(0, 4, row.data(), cell::tracePoints) == 512);
        const auto top = std::max_element(row.begin(), row.begin() + 256);
        const float most[1] = {*top};
        const double where = static_cast<double>(top - row.begin()) / 255.0;
        std::printf("the spectrum: %.1f dB at %.0f Hz\n", static_cast<double>(*most), 20.0 * std::pow(1000.0, where));
        // the panel asks for nothing but the spectrum while the curve stands still: it goes on, for as long as that
        std::vector<float> last(row);
        int stood = 0;
        for (int i = 0; i < 60; ++i) {
            Sound t(0.05);
            sine(t, i % 2 ? 3000 : 300, 0.5), r.run(t), std::this_thread::sleep_for(std::chrono::milliseconds(45));
            CHECK(r.host.trace(0, 4, last.data(), cell::tracePoints) == 512);
            stood = last == row ? stood + 1 : 0, row = last;
            if (stood > 6) break;
        }
        CHECK(stood <= 6);
        CHECK(std::fabs(where - place(1000)) < 0.01 && near(static_cast<double>(*most), -6.0, 1.5));
    }
    { r.fresh(); for (int b = 1; b < 9; ++b) r.set("b" + std::to_string(b) + ".on", 1), r.set("b" + std::to_string(b) + ".gain", 20); Sound s(0.5); r.run(s); CHECK(peak(s.l, 0, 0.5) < 1e-6); }
    { r.fresh(), r.set("b1.on", 1), r.set("b1.gain", 6); Sound s(0.5); sine(s, 440, 0.3), s.l[1000] = NAN, s.r[2000] = INFINITY; r.run(s); CHECK(peak(s.l, 0, 0.5) < 6.0 && peak(s.r, 0, 0.5) < 40.0); Sound t(1.0); sine(t, 440, 0.1); r.run(t); CHECK(peak(t.r, 0.5, 1) < 1.0 && level(t.r, 0.5, 0.9) > 0.05); }

    std::printf(failures ? "%d FAILED\n" : "test_openfilter: all passed\n", failures);
    return failures ? 1 : 0;
}
