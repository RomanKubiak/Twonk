// DING DONG: the ring on the bench against the project's own ngspice run (dingdong/sim_results.txt), its null, its diodes, its
// iron at low notes, and the insert through its cell (the oscillator, the note, another track, MIX in step, silence, a NaN).
#include "CellRig.hpp"

#include "MIXER/DINGDONG/Ring.hpp"

using namespace rig;

namespace {

constexpr double tau = 6.283185307179586;
void sine(Sound& s, double hz, double loud)
{
    for (std::size_t i = 0; i < s.l.size(); ++i) s.l[i] = s.r[i] = static_cast<float>(loud * std::sin(tau * hz * static_cast<double>(i) / 48000.0));
}
struct Bands { double down, up, signal, carrier; };   ///< mV across R5
Bands bench(double signalVpp, double carrierVpp, double apart = 0, double null = 0.5, int kind = 0, double fs = 440, double fc = 2000, double rate = 96000)
{
    ding::Ring r;
    r.prepare(rate), r.trim(null), r.match(apart);
    const int n = static_cast<int>(rate / 5);
    std::array<std::array<double, 2>, 4> a{};
    const std::array<double, 4> f{fc - fs, fc + fs, fs, fc};
    for (int i = 0; i < 3 * n; ++i) {
        const double t = i / rate, y = r.run(ding::diodes(kind), 0.5 * signalVpp * std::sin(tau * fs * t), 0.5 * carrierVpp * std::sin(tau * fc * t));
        for (std::size_t k = 0; i >= 2 * n && k < 4; ++k) a[k][0] += y * std::sin(tau * f[k] * t), a[k][1] += y * std::cos(tau * f[k] * t);
    }
    const auto mv = [&](std::size_t k) { return 2000.0 / n * std::hypot(a[k][0], a[k][1]); };
    return {mv(0), mv(1), mv(2), mv(3)};
}

}  // namespace

int main()
{
    struct Due { double signal, carrier, mv; };   // sim_results.txt
    for (const Due& d : {Due{0.3, 1, 44.6}, Due{0.3, 2, 52.9}, Due{0.3, 4, 56.4}, Due{0.9, 1, 125.0}, Due{0.9, 2, 155.7}, Due{0.9, 4, 168.4}}) {
        const Bands b = bench(d.signal, d.carrier);
        if (std::fabs(b.down / d.mv - 1) > 0.015) std::printf("%.1f, %.1f Vpp: %.1f mV, ngspice %.1f\n", d.signal, d.carrier, b.down, d.mv);
        CHECK(std::fabs(b.down / d.mv - 1) < 0.015 && std::fabs(b.up / d.mv - 1) < 0.015 && b.signal < 0.05 && b.carrier < 0.05);
    }
    {   // diodes that are not alike let the carrier through, and the trimmer moves it
        const double middle = bench(0.9, 2, 1).carrier, low = bench(0.9, 2, 1, 0.3).carrier, high = bench(0.9, 2, 1, 0.7).carrier;
        std::printf("the carrier, diodes apart: %.1f mV, trimmed %.1f and %.1f (ngspice 6.4, 39.4, 26.5)\n", middle, low, high);
        CHECK(middle > 2 && middle < 12 && low > 25 && low < 50 && high > 18 && high < 40);
        double least = 100;
        for (double n = 0.4; n <= 0.6; n += 0.01) least = std::min(least, bench(0.9, 2, 1, n).carrier);
        CHECK(least < 0.5 * middle);
    }
    {   // silicon wants more carrier than germanium
        const double ge = bench(0.9, 1.0).down, si = bench(0.9, 1.0, 0, 0.5, 2).down;
        CHECK(si < 0.6 * ge && bench(0.9, 2, 0, 0.5, 1).down > bench(0.9, 2).down);
    }
    {   // the iron: thinner at the bottom, and saturated by a loud low note
        CHECK(bench(0.3, 2, 0, 0.5, 0, 40).down < 0.8 * bench(0.3, 2).down);
        ding::Ring r;
        r.prepare(96000.0);
        double most = 0;
        for (int i = 0; i < 48000; ++i) r.run(ding::diodes(0), 8.0 * std::sin(tau * 40.0 * i / 96000.0), 1.0), most = std::max(most, std::fabs(r.core1()));
        CHECK(most > 1.0 && most <= 1.6);
    }

    Rig r("dingdong");
    CHECK(r.d->paramCount == 14 && std::string(r.d->category) == "modulation");
    const double f = 20.0 * std::pow(400.0, 0.7);
    const auto play = [&](const Sound* side = nullptr) { r.host.restartPipe(0); Sound s(0.8); sine(s, 440, 0.3), r.run(s, side); return s; };
    r.fresh(), r.set("freq", 0.7), r.set("match", 0);
    {
        const Sound s = play();
        const double low = tone(s.l, 0.4, 0.8, f - 440), high = tone(s.l, 0.4, 0.8, f + 440), own = tone(s.l, 0.4, 0.8, 440), carrier = tone(s.l, 0.4, 0.8, f);
        std::printf("sidebands %.3f, %.3f; the signal %.5f, the carrier %.5f\n", low, high, own, carrier);
        CHECK(low > 0.03 && std::fabs(low / high - 1) < 0.05 && own < 0.02 * low && carrier < 0.02 * low);
    }
    {   // the note played
        r.set("source", 1), r.set("glide", 0);
        cell::MidiEvent e{};
        e.bytes[0] = 0x90, e.bytes[1] = 81, e.bytes[2] = 100;   // 880 Hz
        r.host.restartPipe(0);
        CHECK(r.host.sendMidi(0, e));
        Sound s(0.8);
        sine(s, 300, 0.3), r.run(s);
        CHECK(tone(s.l, 0.4, 0.8, 580) > 0.03 && tone(s.l, 0.4, 0.8, 1180) > 0.03);
        r.set("interval", 12);
        Sound t(0.8);
        sine(t, 300, 0.3), r.run(t);
        CHECK(tone(t.l, 0.4, 0.8, 1460) > 0.03);
    }
    {   // another track for a carrier; none: nothing
        r.set("source", 2);
        Sound key(0.8), none(0.8);
        sine(key, 1500, 0.5);
        const Sound with = play(&key), without = play(&none);
        CHECK(tone(with.l, 0.4, 0.8, 1060) > 0.03 && level(without.l, 0.4, 0.8) < 0.01 * level(with.l, 0.4, 0.8));
    }
    {   // SPREAD: the sides have oscillators of their own
        r.fresh(), r.set("freq", 0.7), r.set("spread", 1);
        const Sound s = play();
        CHECK(tone(s.l, 0.4, 0.8, f / std::sqrt(2.0) - 440) > 0.02 && tone(s.r, 0.4, 0.8, f * std::sqrt(2.0) - 440) > 0.02);
    }
    for (int w = 0; w < 4; ++w) { r.fresh(), r.set("wave", w), r.set("carrier", 1), r.set("gain", 1), r.set("signal", 1); const Sound s = play(); CHECK(peak(s.l, 0, 0.8) < 1.5 && level(s.l, 0.4, 0.8) > 0.05); }
    r.fresh(), r.set("mix", 0);
    { const Sound s = play(); CHECK(std::fabs(tone(s.l, 0.4, 0.8, 440) - 0.3) < 0.002); }
    { r.fresh(); r.set("match", 0); Sound s(0.5); r.run(s); CHECK(peak(s.l, 0.0, 0.5) < 2e-4); }
    { Sound s(0.5); sine(s, 440, 0.3), s.l[1000] = NAN, s.r[2000] = INFINITY; r.run(s); CHECK(peak(s.l, 0, 0.5) < 4.0 && peak(s.r, 0, 0.5) < 4.0); Sound t(1.0); sine(t, 440, 0.3); r.run(t); CHECK(level(t.r, 0.5, 0.9) > 0.03 && level(t.l, 0.5, 0.9) > 0.03); }

    std::printf(failures ? "%d FAILED\n" : "test_dingdong: all passed\n", failures);
    return failures ? 1 : 0;
}
