// The CHORUZ insert through CellHost: the delays of its algorithms, the LFO's rate and its hold on the beat, the
// loudness and the note moving what their cables are in, the feedback's limit, the bends, MIX, silence, a NaN.
#include "CellRig.hpp"

#include <algorithm>
#include <array>

using namespace rig;

namespace {

constexpr double tau = 6.283185307179586;

void sine(Sound& s, double hz, double from, double upto, double loud)
{
    for (auto i = static_cast<std::size_t>(from * 48000.0); i < static_cast<std::size_t>(upto * 48000.0) && i < s.l.size(); ++i)
        s.l[i] += static_cast<float>(loud * std::sin(tau * hz * static_cast<double>(i) / 48000.0)), s.r[i] = s.l[i];
}
double meter(Rig& r, const std::string& id)
{
    std::array<float, 16> m{};
    r.host.takeMeters(0, m.data(), static_cast<int>(m.size()));
    for (unsigned i = 0; i < r.d->meterCount; ++i) if (id == r.d->meters[i].id) return static_cast<double>(m[i]);
    return -1.0;
}
/// How far a high sine's pitch is bent, in cents, between two times: the longest period to the shortest, over eight each.
double bent(const std::vector<float>& x, double from, double upto)
{
    double low = 1e9, high = 0.0, last = -1.0, sum = 0.0;
    int n = 0;
    for (auto i = static_cast<std::size_t>(from * 48000.0); i + 1 < x.size() && i < static_cast<std::size_t>(upto * 48000.0); ++i)
        if (x[i] <= 0.0f && x[i + 1] > 0.0f) {
            const double t = static_cast<double>(i) - static_cast<double>(x[i]) / static_cast<double>(x[i + 1] - x[i]);
            if (last < 0.0) last = t;
            else if (++n == 8) sum = (t - last) / 8.0, low = std::min(low, sum), high = std::max(high, sum), last = t, n = 0;
        }
    return high > 0.0 ? 1200.0 * std::log2(high / low) : 0.0;
}

}  // namespace

int main()
{
    Rig r("choruz");
    const auto wet = [&] {   // the wet alone, no cable in
        r.fresh();
        for (const char* id : {"to_mix", "to_rate", "to_depth", "to_feedback", "feedback", "width"}) r.set(id, 0);
        r.set("blend", 1), r.set("mix", 1);
        r.host.restartPipe(0);
    };
    CHECK(r.d->paramCount == 35 && std::string(r.d->category) == "modulation");

    // MIX at nothing: the sound as it came, to the bit
    { r.fresh(); r.set("mix", 0), r.set("to_mix", 0); r.host.restartPipe(0); Sound s(1.0); sine(s, 440, 0, 1, 0.4); const Sound was = s; r.run(s); CHECK(s.l == was.l && s.r == was.r); }

    // a click with the LFO standing: chorus at 16 + 9, flanger at 3.15 + 2.85 ms at full DEPTH; ensemble one voice at 30 and two at 15
    const auto clickAt = [&](int algorithm, double from, double upto) {
        wet(); r.set("algorithm", algorithm), r.set("rate", 0), r.set("depth", 1);
        Sound s(0.5); s.l[9600] = s.r[9600] = 0.5f; r.run(s);
        std::size_t at = 0;
        float top = 0.0f;
        for (auto i = static_cast<std::size_t>(9600 + from * 48.0); i < static_cast<std::size_t>(9600 + upto * 48.0); ++i) if (std::fabs(s.l[i]) > top) top = std::fabs(s.l[i]), at = i;
        return static_cast<double>(at - 9600) / 48.0;
    };
    const double c = clickAt(0, 1, 60), f = clickAt(2, 1, 60), late = clickAt(1, 20, 60), early = clickAt(1, 1, 20);
    std::printf("delays: chorus %.2f, flanger %.2f, ensemble %.2f and %.2f ms\n", c, f, early, late);
    CHECK(std::fabs(c - 25.0) < 0.1 && std::fabs(f - 6.0) < 0.1 && std::fabs(late - 30.0) < 0.1 && std::fabs(early - 15.0) < 0.1);

    // DEPTH bends the pitch: a sine of 9 ms at 2 Hz is 9e-3 x 2 pi x 2 = 0.113 either way
    const auto vibrato = [&](double depth) { wet(); r.set("depth", depth), r.set("rate", 0.5); Sound s(1.5); sine(s, 2000, 0, 1.5, 0.3); r.run(s); return bent(s.l, 0.3, 1.4); };
    const double still = vibrato(0.0), deep = vibrato(1.0), expected = 1200.0 * std::log2(1.113 / 0.887);
    std::printf("bent by %.1f and %.1f cents (%.1f)\n", still, deep, expected);
    CHECK(still < 1.0 && std::fabs(deep - expected) < 0.04 * expected);

    // SYNC: the same place in the sweep at the same beat, whenever it began; other lengths, other sweeps
    {
        const auto swept = [&](double startBeat) {
            wet(); r.set("sync", 1), r.set("rate", 0.5), r.set("algorithm", 2), r.set("depth", 1);   // 1/2: two beats, one second
            r.beat = startBeat;
            Sound s(2.0); sine(s, 1000, 0, 2, 0.3); r.run(s); return s;
        };
        const Sound a = swept(0.0), b = swept(2.0), other = swept(1.0);
        double same = 0.0, off = 0.0;
        for (std::size_t i = 48000; i < 96000; ++i) same = std::max(same, std::fabs(static_cast<double>(a.l[i] - b.l[i]))), off = std::max(off, std::fabs(static_cast<double>(a.l[i] - other.l[i])));
        std::printf("a cycle later the same to %.5f, half a cycle later %.2f\n", same, off);
        CHECK(same < 0.003 && off > 0.1);
        // out of step (the transport jumped), it is back within half a second, and does not click
        wet(); r.set("sync", 1), r.set("rate", 0.5), r.set("algorithm", 2), r.set("depth", 1);
        Sound s(1.0), t(2.0); sine(s, 1000, 0, 1, 0.3), sine(t, 1000, 0, 2, 0.3);
        r.run(s); r.beat = 0.7; const Sound clean = t; r.run(t);
        double step = 0.0;
        for (std::size_t i = 1; i < t.l.size(); ++i) step = std::max(step, std::fabs(static_cast<double>(t.l[i] - t.l[i - 1])));
        CHECK(step < 0.3 * tau * 1000.0 / 48000.0 * 1.6);
    }

    // DYN into MIX: quiet notes dry, loud ones wet - and the other way round with the cable's amount below 0
    const auto steered = [&](double by, double loud) {
        wet(); r.set("mix", by < 0 ? 1.0 : 0.0), r.set("to_mix", 1), r.set("by_mix", by), r.set("threshold", 0.4), r.set("sense", -10);
        Sound s(1.0); sine(s, 500, 0, 1, loud); r.run(s); return dB(level(s.l, 0.5, 0.9) / (loud / std::sqrt(2.0)));
    };
    const double up = steered(1, 0.5), none = steered(1, 0.02), down = steered(-1, 0.5), left = steered(-1, 0.02);
    std::printf("DYN: loud %.1f, soft %.1f; turned round %.1f, %.1f dB\n", up, none, down, left);
    CHECK(up > -1.0 && none < -60.0 && down < -20.0 && left > -1.0);

    // RISE climbs, GATE jumps, RELEASE holds
    const auto after = [&](int mode, double release, double from, double upto) {
        wet(); r.set("mix", 0), r.set("to_mix", 1), r.set("by_mix", 1), r.set("dynmode", mode), r.set("release", release), r.set("threshold", 0.3);
        Sound s(2.0); sine(s, 500, 0, 0.6, 0.4), sine(s, 500, 0.6, 2, 0.01); r.run(s); return level(s.l, from, upto) / (from < 0.6 ? 0.2828 : 0.00707);
    };
    CHECK(after(1, 0, 0.1, 0.15) < 0.5 * after(1, 0, 0.5, 0.6));
    CHECK(after(2, 0, 0.1, 0.15) > 0.95);
    CHECK(after(0, 0, 1.2, 1.4) < 0.05 && after(0, 0.7, 1.2, 1.4) > 0.6);

    // PITCH, NOTE: with AIM in the middle one note alone opens it; right, what is above
    const auto noted = [&](double aim, double midi) {
        wet(); r.set("mix", 0), r.set("to_mix", 2), r.set("by_mix", 1), r.set("aim", aim), r.set("centre", 57);
        Sound s(1.0); sine(s, 440.0 * std::pow(2.0, (midi - 69.0) / 12.0), 0, 1, 0.3); r.run(s); return level(s.l, 0.5, 0.9) / 0.2121;
    };
    std::printf("NOTE: A3 %.2f, B3 %.2f, A4 %.2f; above: E3 %.2f, A4 %.2f\n", noted(0, 57), noted(0, 59), noted(0, 69), noted(1, 52), noted(1, 69));
    CHECK(noted(0, 57) > 0.95 && noted(0, 59) < 0.02 && noted(0, 69) < 0.02 && noted(1, 52) < 0.02 && noted(1, 69) > 0.95);
    // TONE: a bright sound, not a dark one
    const auto toned = [&](double hz) { wet(); r.set("mix", 0), r.set("to_mix", 2), r.set("by_mix", 1), r.set("pitchmode", 1), r.set("aim", 0.5), r.set("bright", 0.5); Sound s(1.0); sine(s, hz, 0, 1, 0.3); r.run(s); return level(s.l, 0.5, 0.9) / 0.2121; };
    CHECK(toned(6000) > 0.9 && toned(200) < 0.02);
    // the meter hears the note
    {
        wet(); Sound s(0.6); sine(s, 261.63, 0, 0.6, 0.3); r.run(s);
        CHECK(std::fabs(meter(r, "note") - 60.0) < 0.1);
    }
    // V/OCT into RATE: an octave up is faster
    const auto shake = [&](double midi) {
        wet(); r.set("pitchmode", 2), r.set("aim", 0), r.set("centre", 57), r.set("to_rate", 2), r.set("by_rate", 1), r.set("rate", 0.3), r.set("depth", 0.3);
        Sound s(2.0); sine(s, 440.0 * std::pow(2.0, (midi - 69.0) / 12.0), 0, 2, 0.3); r.run(s);
        return meter(r, "hertz");
    };
    { const double low = shake(57), high = shake(69); std::printf("V/OCT: %.2f Hz, an octave up %.2f Hz\n", low, high); CHECK(std::fabs(low - 0.05 * std::pow(40.0, 0.6)) < 0.03 && std::fabs(high - 2.0) < 0.15); }

    // ALT: silence is what the cable's amount says, loud what the knob says. EXT, by the amount's side, moves while it is silent or while it plays
    { wet(); r.set("mix", 1), r.set("cvmode", 2), r.set("to_mix", 1), r.set("by_mix", -1), r.set("threshold", 0.3); Sound s(1.0); sine(s, 500, 0, 0.5, 0.4), sine(s, 500, 0.5, 1, 0.01); r.run(s); CHECK(level(s.l, 0.3, 0.45) > 0.2 && level(s.l, 0.85, 0.95) < 0.001); }
    const auto extern_ = [&](double by, double loud) {
        wet(); r.set("mix", 0.5), r.set("cvmode", 1), r.set("to_mix", 1), r.set("by_mix", by), r.set("extrate", 0.8), r.set("threshold", 0.3);
        Sound s(2.0); sine(s, 500, 0, 2, loud); r.run(s);
        double low = 1e9, high = 0.0;
        for (double t = 0.6; t < 1.9; t += 0.02) low = std::min(low, level(s.l, t, t + 0.02)), high = std::max(high, level(s.l, t, t + 0.02));
        return dB(high / low);
    };
    CHECK(extern_(1, 0.5) > 6.0 && extern_(1, 0.01) < 0.5 && extern_(-1, 0.5) < 1.5 && extern_(-1, 0.01) > 6.0);

    // the sidechain moves it instead of the sound
    {
        wet(); r.set("mix", 0), r.set("to_mix", 1), r.set("by_mix", 1), r.set("sidechain", 1), r.set("threshold", 0.3);
        Sound s(1.0), key(1.0); sine(s, 500, 0, 1, 0.4), sine(key, 100, 0.5, 1, 0.8); r.run(s, &key);
        CHECK(level(s.l, 0.2, 0.45) < 0.001 && level(s.l, 0.7, 0.95) > 0.2);
    }

    // all the FEEDBACK there is, driven hard for 10 s: it rings on and stays bounded
    { wet(); r.set("algorithm", 2), r.set("feedback", 1), r.set("rate", 0.2); Sound s(10.0); sine(s, 300, 0, 2, 0.9); r.run(s); std::printf("feedback rings at %.2f, peak %.2f\n", level(s.l, 8, 10), peak(s.l, 0, 10)); CHECK(peak(s.l, 0, 10) < 2.0 && peak(s.l, 8, 10) < 0.8 && level(s.l, 8, 10) > 0.02); }

    // another algorithm while a note sounds: no click
    {
        wet(); r.set("depth", 0); Sound s(1.0); sine(s, 200, 0, 1, 0.4);
        Sound a(0.5), b(0.5);
        std::copy_n(s.l.begin(), a.l.size(), a.l.begin()), a.r = a.l;
        std::copy(s.l.begin() + static_cast<long>(a.l.size()), s.l.begin() + static_cast<long>(std::min(s.l.size(), a.l.size() + b.l.size())), b.l.begin()), b.r = b.l;
        r.run(a); r.set("algorithm", 2); r.run(b);
        double step = std::fabs(static_cast<double>(b.l[0] - a.l.back()));
        for (std::size_t i = 1; i < 12000; ++i) step = std::max(step, std::fabs(static_cast<double>(b.l[i] - b.l[i - 1])));
        std::printf("switching: a step of %.4f, the sine's own %.4f\n", step, 0.4 * tau * 200.0 / 48000.0);
        CHECK(step < 2.0 * 0.4 * tau * 200.0 / 48000.0);
    }

    // the bends: each does something, and SHORT reaches a knob with no cable
    for (const char* id : {"wander", "rot", "starve", "hum", "short"}) {
        const auto with = [&](double x) { wet(); r.set(id, x); Sound s(1.0); sine(s, 300, 0, 1, 0.3); r.run(s); return s; };
        const Sound a = with(0), b = with(1);
        double off = 0.0;
        for (std::size_t i = 0; i < a.l.size(); ++i) off = std::max(off, std::fabs(static_cast<double>(a.l[i] - b.l[i])));
        if (off < 0.005) std::printf("%s does nothing\n", id), ++failures;
        CHECK(peak(b.l, 0, 1) < 1.0);
    }

    // silence stays silence; what is no number does not stay
    { r.fresh(); Sound s(1.0); r.run(s); CHECK(peak(s.l, 0, 1) < 1e-6); }
    { r.set("feedback", 0.8); Sound s(1.0); sine(s, 440, 0, 1, 0.3), s.l[1000] = NAN, s.r[2000] = INFINITY; r.run(s); CHECK(peak(s.l, 0, 1) < 2.0); Sound t(1.0); sine(t, 440, 0, 1, 0.3); r.run(t); CHECK(peak(t.r, 0, 1) < 2.0 && level(t.r, 0.5, 0.9) > 0.05); }

    std::printf(failures ? "%d FAILED\n" : "test_choruz: all passed\n", failures);
    return failures ? 1 : 0;
}
