// The RIOT insert through CellHost: what it takes away, NUKE, the attack letting a hit through, the release in time
// with the clock, PUNCH and BODY, KEY LOW, the gate, BITE's harmonics, CRUSH, the bell, PUMP, the sidechain, CLIP's
// ceiling, MIX, silence, a NaN.
#include "CellRig.hpp"

using namespace rig;

namespace {

void sine(Sound& s, double hz, double from, double upto, double loud)
{
    for (auto i = static_cast<std::size_t>(from * 48000.0); i < static_cast<std::size_t>(upto * 48000.0) && i < s.l.size(); ++i)
        s.l[i] += static_cast<float>(loud * std::sin(6.283185307179586 * hz * static_cast<double>(i) / 48000.0)), s.r[i] = s.l[i];
}
/// A drum every half second: a hit of 6 ms over a tail.
void drums(Sound& s, double hz = 180.0)
{
    for (std::size_t i = 0; i < s.l.size(); ++i) {
        const double t = std::fmod(static_cast<double>(i) / 48000.0, 0.5);
        s.l[i] = s.r[i] = static_cast<float>((0.6 * std::exp(-t * 300.0) + 0.12 * std::exp(-t * 9.0)) * std::sin(6.283185307179586 * hz * t));
    }
}

}  // namespace

int main()
{
    Rig r("riot");
    const auto plain = [&] {   // the squeeze alone
        r.fresh();
        for (const char* id : {"sens", "ratio", "punch", "body", "bite", "tone", "auto", "clip"}) r.set(id, 0.0);
        r.host.restartPipe(0);
    };
    CHECK(r.d->paramCount == 21 && std::string(r.d->category) == "compressor");

    // nothing set: nothing done
    plain();
    { Sound s(1.0); sine(s, 440, 0, 1, 0.5); r.run(s); CHECK(std::fabs(dB(tone(s.l, 0.4, 0.9, 440) / 0.5)) < 0.1); }

    // -24 dB of threshold: a limiter leaves the tone there, NUKE takes it further
    const auto squeezed = [&](double ratio) { plain(); r.set("sens", 0.5), r.set("ratio", ratio), r.set("release", 0.8), r.set("attack", 0.2); Sound s(1.5); sine(s, 440, 0, 1.5, 0.5); r.run(s); return dB(tone(s.l, 0.9, 1.4, 440)); };
    const double half = squeezed(0.264), limit = squeezed(0.9), nuke = squeezed(1.0);
    std::printf("half %.1f, limit %.1f, nuke %.1f dB\n", half, limit, nuke);
    CHECK(std::fabs(half + 15.0) < 1.5 && std::fabs(limit + 24.0) < 1.5 && nuke < limit - 4.0);

    // a slow attack lets the hit through, a quick one does not
    const auto hit = [&](double attack) { plain(); r.set("sens", 0.6), r.set("ratio", 0.9), r.set("attack", attack), r.set("release", 0.4); Sound s(2.0); drums(s); r.run(s); return peak(s.l, 1.5, 1.52); };
    CHECK(hit(0.8) > 2.0 * hit(0.0));

    // the release in time: over a half note it is still down where over a 1/32 it is long back
    const auto after = [&](double release) { plain(); r.set("sens", 0.7), r.set("ratio", 0.9), r.set("intime", 1), r.set("release", release); Sound s(1.0); sine(s, 440, 0, 0.3, 0.8), sine(s, 440, 0.3, 1.0, 0.02); r.run(s); return dB(level(s.l, 0.42, 0.45)); };
    CHECK(after(0.125) > after(1.0) + 8.0);

    // PUNCH raises the hit against the tail, BODY the tail against the hit
    const auto contrast = [&](double punch, double body) { plain(); r.set("punch", punch), r.set("body", body); Sound s(3.0); drums(s); r.run(s); return dB(peak(s.l, 2.0, 2.02) / level(s.l, 2.1, 2.3)); };
    const double flat = contrast(0, 0), punchy = contrast(1, 0), soft = contrast(-1, 0), roomy = contrast(0, 1);
    std::printf("hit over tail: %.1f, PUNCH %.1f / %.1f, BODY %.1f dB\n", flat, punchy, soft, roomy);
    CHECK(punchy > flat + 3.0 && soft < flat - 3.0 && roomy < flat - 3.0);

    // KEY LOW: a kick stops pushing the rest down
    const auto kicked = [&](double low) { plain(); r.set("sens", 0.6), r.set("ratio", 0.9), r.set("keylow", low); Sound s(1.0); sine(s, 50, 0, 1, 0.6), sine(s, 3000, 0, 1, 0.02); r.run(s); return dB(tone(s.l, 0.4, 0.9, 3000)); };
    CHECK(kicked(1.0) > kicked(0.0) + 12.0);

    // the gate shuts the tail and leaves the hit
    { plain(); r.set("gate", 0.78); Sound s(2.0); drums(s); r.run(s); CHECK(peak(s.l, 1.5, 1.52) > 0.2 && level(s.l, 1.8, 1.95) < 1e-3); }

    // BITE: harmonics, more of them the harder it squeezes, and no aliases of a high note
    const auto dirt = [&](double sens) { plain(); r.set("sens", sens), r.set("ratio", 0.5), r.set("bite", 0.8); Sound s(1.0); sine(s, 440, 0, 1, 0.4); r.run(s); return dB(tone(s.l, 0.4, 0.9, 1320) / tone(s.l, 0.4, 0.9, 440)); };
    const double little = dirt(0.0), much = dirt(0.6);
    std::printf("third harmonic: %.1f dB, squeezed %.1f dB\n", little, much);
    CHECK(little > -60.0 && much > little + 3.0);
    { plain(); r.set("bite", 0.5); Sound s(1.0); sine(s, 15000, 0, 1, 0.4); r.run(s); CHECK(dB(tone(s.l, 0.4, 0.9, 3000) / tone(s.l, 0.4, 0.9, 15000)) < -55.0); }   // 3 x 15 kHz folded at 48

    // CRUSH: sounds of its own where the sine had none
    { plain(); r.set("crush", 0.8), r.set("sens", 0.5), r.set("ratio", 0.6); Sound s(1.0); sine(s, 200, 0, 1, 0.5); r.run(s); const double all = level(s.l, 0.4, 0.9), own = tone(s.l, 0.4, 0.9, 200) / std::sqrt(2.0); CHECK(all * all - own * own > 1e-3 * own * own); }

    // WEIGHT at its pitch, and not two octaves up
    { plain(); r.set("weight", 1), r.set("freq", 0.5); Sound s(1.0); sine(s, 70, 0, 1, 0.05), sine(s, 600, 0, 1, 0.05); r.run(s); CHECK(std::fabs(dB(tone(s.l, 0.4, 0.9, 70) / 0.05) - 12.0) < 1.0 && std::fabs(dB(tone(s.l, 0.4, 0.9, 600) / 0.05)) < 1.0); }
    // TONE both ways
    const auto bright = [&](double tone_) { plain(); r.set("tone", tone_); Sound s(1.0); sine(s, 9000, 0, 1, 0.05); r.run(s); return dB(tone(s.l, 0.4, 0.9, 9000) / 0.05); };
    CHECK(bright(1) > 5.0 && bright(-1) < -15.0);

    // PUMP: down on the beat, back before the next, only while the clock runs
    {
        plain(); r.set("pump", 1), r.set("pumprate", 1);
        Sound s(2.0); sine(s, 1000, 0, 2, 0.5); r.run(s);
        CHECK(level(s.l, 1.005, 1.03) < 0.15 * level(s.l, 1.42, 1.49));
        r.running = false;
        Sound t(2.0); sine(t, 1000, 0, 2, 0.5); r.run(t);
        r.running = true;
        CHECK(std::fabs(dB(level(t.l, 1.005, 1.03) / level(t.l, 1.42, 1.49))) < 0.2);
    }

    // the sidechain: silent it does nothing, loud it ducks
    {
        plain(); r.set("sens", 0.6), r.set("ratio", 0.8), r.set("sidechain", 1);
        Sound s(1.0), quiet(1.0), loud(1.0); sine(s, 440, 0, 1, 0.5), sine(loud, 60, 0.5, 1, 0.8);
        Sound a = s;
        r.run(a, &quiet), r.run(s, &loud);
        CHECK(std::fabs(dB(level(a.l, 0.6, 0.9) / level(a.l, 0.2, 0.4))) < 0.2 && dB(level(s.l, 0.6, 0.9) / level(s.l, 0.2, 0.4)) < -12.0);
    }

    // CLIP holds everything under full scale; MIX at nothing is the sound as it came
    { r.fresh(); r.set("sens", 1), r.set("ratio", 0.8), r.set("bite", 1), r.set("makeup", 1), r.set("weight", 1); Sound s(2.0); drums(s, 60); r.run(s); CHECK(peak(s.l, 0, 2) < 1.05); }
    { r.fresh(); r.set("mix", 0); r.host.restartPipe(0); Sound s(1.0); sine(s, 440, 0, 1, 0.4); r.run(s); CHECK(std::fabs(dB(tone(s.l, 0.4, 0.9, 440) / 0.4)) < 0.05 && tone(s.l, 0.4, 0.9, 1320) < 1e-5); }

    // silence stays silence; what is no number does not stay
    { r.fresh(); Sound s(1.0); r.run(s); CHECK(peak(s.l, 0, 1) < 1e-6); }
    { Sound s(1.0); sine(s, 440, 0, 1, 0.3), s.l[1000] = NAN; r.run(s); Sound t(1.0); sine(t, 440, 0, 1, 0.3); r.run(t); CHECK(peak(t.l, 0, 1) < 2.0 && level(t.l, 0.5, 0.9) > 0.05); }

    std::printf(failures ? "%d FAILED\n" : "test_riot: all passed\n", failures);
    return failures ? 1 : 0;
}
