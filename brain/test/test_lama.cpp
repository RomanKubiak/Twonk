// The ACID LAMA: its pitch, its vowels' formants, the slide and the keys, the wheel, the pad, the sequencer, the
// filter, the echo's two times, the glitch box, that every control's ends are sane, and every preset's level.
#include "ACID/LAMA/Lama.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const std::string& what, bool ok)
{
    std::printf("%-78s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
constexpr unsigned block = 256;
constexpr float rate = 48000.0f;
using V = std::vector<float>;
struct Sound { V l, r; bool any = false; };

static double beatNow = 0.0;
static Sound run(Lama& s, float seconds, bool playing = false)
{
    Sound out;
    const double per = 2.0 / static_cast<double>(rate);   // 120
    for (unsigned n = 0; n < static_cast<unsigned>(seconds * rate); n += block) {
        float l[block] = {}, r[block] = {};
        s.setTransport(beatNow, per, playing);
        if (playing) beatNow += per * block;
        out.any = s.render(l, r, block) || out.any;
        out.l.insert(out.l.end(), l, l + block);
        out.r.insert(out.r.end(), r, r + block);
    }
    return out;
}
static float rms(const V& x, std::size_t from = 0) { double s = 0; for (std::size_t i = from; i < x.size(); ++i) s += static_cast<double>(x[i]) * static_cast<double>(x[i]); return static_cast<float>(std::sqrt(s / static_cast<double>(std::max<std::size_t>(1, x.size() - from)))); }
static float peak(const V& x) { float p = 0; for (float v : x) p = std::max(p, std::fabs(v)); return p; }
static bool sane(const V& x) { for (float v : x) if (!std::isfinite(v) || std::fabs(v) > 1.0f) return false; return true; }
/// How loud @p hz is in the last half second.
static double partial(const V& x, double hz)
{
    const std::size_t n = std::min<std::size_t>(24000, x.size()), from = x.size() - n;
    double re = 0, im = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(6.283185307 * static_cast<double>(i) / static_cast<double>(n)), p = 6.283185307 * hz * static_cast<double>(i) / static_cast<double>(rate);
        re += w * static_cast<double>(x[from + i]) * std::cos(p), im += w * static_cast<double>(x[from + i]) * std::sin(p);
    }
    return std::sqrt(re * re + im * im) / static_cast<double>(n) * 4.0;
}
/// The pitch of the last 0.1 s, as a MIDI note.
static float note(const V& x)
{
    const std::size_t n = 4800, from = x.size() - n - 1500;
    double best = -1; float lag = 1;
    std::vector<double> c(1500, 0.0);
    for (std::size_t d = 30; d < 1500; ++d) {
        double s = 0, a = 1e-12, b = 1e-12;
        for (std::size_t i = 0; i < n; ++i) { const double u = static_cast<double>(x[from + i]), v = static_cast<double>(x[from + i + d]); s += u * v, a += u * u, b += v * v; }
        c[d] = s / std::sqrt(a * b);
        best = std::max(best, c[d]);
    }
    for (std::size_t d = 31; d < 1499; ++d)
        if (c[d] > 0.93 * best && c[d] >= c[d - 1] && c[d] >= c[d + 1]) {   // the shortest that is as good
            const double y0 = c[d - 1], y1 = c[d], y2 = c[d + 1];
            lag = static_cast<float>(static_cast<double>(d) + 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2));
            break;
        }
    return 69.0f + 12.0f * std::log2(rate / lag / 440.0f);
}
static void plain(Lama& s)   // the voice alone, still
{
    s.on.store(true);
    s.set(Lama::echo, 0); s.set(Lama::vibDepth, 0); s.set(Lama::breath, 0); s.set(Lama::glide, 0); s.set(Lama::volume, 0.7f); s.set(Lama::attack, 0); s.set(Lama::release, 0.2f);
}

int main()
{
    {
        Lama s;
        s.prepare(48000);
        plain(s);
        const Sound none = run(s, 0.2f);
        ck("no key, no sound, nothing done", !none.any && peak(none.l) == 0.0f);
        bool tuned = true;
        for (int n : {36, 48, 57, 64, 72, 79}) {
            s.noteOn(n, 100);
            const float heard = note(run(s, 0.4f).l);
            if (std::fabs(heard - static_cast<float>(n)) > 0.15f) tuned = false, std::printf("  %d is heard as %.2f\n", n, static_cast<double>(heard));
            s.noteOff(n);
            run(s, 0.1f);
        }
        ck("it sings the key's pitch", tuned);
        const Sound tail = run(s, 3.0f);
        ck("let go of, it is quiet and rests", rms(tail.l, 48000) < 1e-4f && !run(s, 0.1f).any);
    }
    {   // the vowels: a low note's harmonics are strongest at the first formant, and EE has air at the second
        bool first = true;
        double at2200[5] = {}, at1150[5] = {};
        for (int v = 0; v < 5; ++v) {
            Lama s;
            s.prepare(48000);
            plain(s);
            s.set(Lama::vowel, static_cast<float>(v) / 4.0f);
            s.noteOn(41, 100);   // 87 Hz
            const V x = run(s, 0.8f).l;
            const double f0 = 87.307, want = static_cast<double>(Lama::formantsAt(static_cast<float>(v) / 4.0f)[0]);
            double most = 0, where = 0;
            for (int h = 1; h < 14; ++h) if (const double p = partial(x, f0 * h); p > most) most = p, where = f0 * h;
            if (std::fabs(where - want) > 95.0) first = false, std::printf("  vowel %d: %.0f, not %.0f\n", v, where, want);
            for (int h = 24; h < 27; ++h) at2200[v] += partial(x, f0 * h) / most;
            for (int h = 12; h < 15; ++h) at1150[v] += partial(x, f0 * h) / most;
        }
        ck("each vowel's first formant is where it should be", first);
        ck("EE is bright at 2.2 kHz where OOH and OH are not", at2200[4] > 4 * at2200[0] && at2200[4] > 3 * at2200[1]);
        ck("AH is open at 1.1 kHz", at1150[2] > 3 * at1150[4] && at1150[2] > 3 * at1150[0]);
    }
    {   // the keys and the slide
        Lama s;
        s.prepare(48000);
        plain(s);
        s.set(Lama::glide, 0.5f);   // an octave in half a second
        s.noteOn(48, 100);
        run(s, 0.3f);
        ck("the first note starts where it is", std::fabs(s.pitchShown() - 48.0f) < 0.05f);
        s.noteOn(60, 100);
        run(s, 0.255f);
        ck("the next slides: half the octave in half the time", std::fabs(s.pitchShown() - 54.0f) < 0.4f);
        run(s, 0.4f);
        ck("...and arrives", std::fabs(s.pitchShown() - 60.0f) < 0.05f && std::fabs(note(run(s, 0.3f).l) - 60.0f) < 0.15f);
        s.noteOff(60);
        run(s, 0.7f);
        ck("let go of, it goes back to the key still held", std::fabs(s.pitchShown() - 48.0f) < 0.05f && s.gateShown());
        s.noteOff(48);
        run(s, 0.5f);
        ck("...and stops with the last", !s.gateShown());
    }
    {   // the wheel, and the pad
        Lama s;
        s.prepare(48000);
        plain(s);
        s.noteOn(48, 100);
        s.midiBend.store(1.0f);
        run(s, 0.3f);
        ck("the pitch wheel opens the vowel, as the original's", s.vowelShown() > 0.98f && std::fabs(s.pitchShown() - 48.0f) < 0.05f);
        s.set(Lama::bendTo, 1);
        run(s, 0.3f);
        ck("...or bends the pitch", std::fabs(s.vowelShown() - 0.5f) < 0.02f && std::fabs(s.pitchShown() - 50.0f) < 0.05f);
        s.midiBend.store(0.0f);
        s.noteOff(48);
        run(s, 0.5f);
        s.set(Lama::padOn, 1); s.set(Lama::padX, 0.29f);
        run(s, 0.3f);
        ck("a finger on the pad sings between the notes", s.gateShown() && std::fabs(s.pitchShown() - 51.48f) < 0.05f);
        s.set(Lama::padScale, 2);   // minor
        run(s, 0.3f);
        ck("...or on a scale", std::fabs(s.pitchShown() - 51.0f) < 0.05f);
        s.set(Lama::padSpan, 2); s.set(Lama::padX, 1.0f);
        run(s, 0.3f);
        ck("...over three octaves", std::fabs(s.pitchShown() - 84.0f) < 0.05f);
        s.set(Lama::padOn, 0);
        run(s, 0.3f);
        ck("...until it is lifted", !s.gateShown());
    }
    {   // the sequencer sings
        Lama s;
        s.prepare(48000);
        plain(s);
        s.set(Lama::sqKnob(0, 0), 7.0f / 24.0f);   // A is the pitch, over 2 octaves
        s.set(Lama::sqKnob(1, 0), 1.0f);           // B the vowel, up from the knob
        s.set(Lama::vowel, 0.0f);
        s.set(Lama::sqLength, 0); s.set(Lama::sqSync, 0); s.set(Lama::sqWidth, 1); s.set(Lama::sqRun, 1);
        const V x = run(s, 0.6f).l;
        ck("the sequencer: page A sings, page B is the vowel", std::fabs(note(x) - 55.0f) < 0.2f && s.vowelShown() > 0.95f);
        ck("its pages start as PITCH, VOWEL, CUTOFF", std::string(Lama::positionName(Lama::sqDest, 1)) == "PITCH" &&
               std::string(Lama::positionName(Lama::sqDest + 1, static_cast<int>(Lama::spec(Lama::sqDest + 1).def))) == "VOWEL" &&
               std::string(Lama::positionName(Lama::sqDest + 2, static_cast<int>(Lama::spec(Lama::sqDest + 2).def))) == "CUTOFF");
    }
    const auto with = [](auto set, float seconds = 0.8f, bool playing = false) {
        Lama s;
        s.prepare(48000);
        plain(s);
        set(s);
        s.noteOn(45, 100);
        return run(s, seconds, playing).l;
    };
    {   // the acid part
        const V open = with([](Lama&) {});
        const double hi = partial(open, 110.0 * 10), hiShut = partial(with([](Lama& s) { s.set(Lama::cutoff, 0.3f); }), 110.0 * 10);
        ck("the filter shuts", hiShut < 0.12 * hi);
        const V ring = with([](Lama& s) { s.set(Lama::cutoff, 0.45f); s.set(Lama::reso, 1.0f); });
        ck("...rings, and stays in hand", sane(ring) && rms(ring, 24000) > 0.02f && rms(ring, 24000) < 0.6f);
        ck("the wave is an octave down", partial(with([](Lama& s) { s.set(Lama::wave, 1); }), 55.0) > 0.05 && partial(open, 55.0) < 0.002);
        const V twelve = with([](Lama& s) { s.set(Lama::choir, 5); s.set(Lama::detune, 0.6f); });
        ck("a choir is no louder than it should be", rms(twelve, 12000) > 0.5f * rms(open, 12000) && rms(twelve, 12000) < 1.6f * rms(open, 12000));
    }
    {   // the echo: 300 ms at the left, more at the right
        Lama s;
        s.prepare(48000);
        plain(s);
        s.set(Lama::echo, 1); s.set(Lama::echoBack, 0);
        run(s, 0.05f);
        s.noteOn(57, 100);
        Sound x = run(s, 0.05f);
        s.noteOff(57);
        const Sound y = run(s, 0.9f);
        x.l.insert(x.l.end(), y.l.begin(), y.l.end()), x.r.insert(x.r.end(), y.r.begin(), y.r.end());
        const auto second = [](const V& v) { for (std::size_t i = 9600; i < v.size(); ++i) if (std::fabs(v[i]) > 0.03f) return static_cast<double>(i) / 48.0; return 0.0; };
        std::printf("  the echoes: %.0f ms, %.0f ms\n", second(x.l), second(x.r));
        ck("the echo: two times, the right's the longer", std::fabs(second(x.l) - 310.0) < 20.0 && std::fabs(second(x.r) - 398.0) < 25.0);
    }
    {   // the glitch box
        const V dry = with([](Lama&) {}, 2.0f, true), wet = with([](Lama& s) { s.set(Lama::glitch, 1); s.set(Lama::glitchRate, 2); }, 2.0f, true);
        double other = 0;
        for (std::size_t i = 0; i < dry.size(); ++i) other += std::fabs(static_cast<double>(dry[i] - wet[i]));
        ck("the glitch box cuts it up", sane(wet) && other / static_cast<double>(dry.size()) > 0.02);
        Lama s;
        s.prepare(48000);
        plain(s);
        s.noteOn(48, 100);
        run(s, 0.3f);
        s.set(Lama::glitchHold, 1);
        run(s, 0.2f);
        s.noteOff(48);
        ck("FREEZE goes on when the key is let go", rms(run(s, 2.0f).l, 48000) > 0.02f);
        s.set(Lama::glitchHold, 0);
        ck("...and ends with it", rms(run(s, 1.0f).l, 24000) < 1e-3f);
    }
    {   // the singers made from recordings: in tune, their vowels apart, the head and the breath theirs to turn
        const char* names[] = {"SOPRANO", "ALTO", "TENOR", "BASS", "GROWLER", "SCREAMER"};
        const auto bright = [](const V& x) {   // the middle of what is in the last half second, in Hz
            double top = 0, all = 1e-12;
            for (double f = 100; f < 6000; f *= 1.03) { const double a = partial(x, f); top += a * a * f, all += a * a; }
            return top / all;
        };
        for (int w = Lama::soprano; w < Lama::people; ++w) {
            const std::string who = names[w - 1];
            const bool rough = lama::Voice::of(w - 1).rough();
            const int key = w <= Lama::alto ? 67 : 50;
            const auto one = [&](auto set, float seconds = 1.0f) {
                Lama s;
                s.prepare(48000);
                plain(s);
                s.set(Lama::singer, static_cast<float>(w)), s.set(Lama::vibDepth, 0);
                set(s);
                s.noteOn(key, 100);
                return run(s, seconds).l;
            };
            const V ah = one([](Lama&) {}), ooh = one([](Lama& s) { s.set(Lama::vowel, 0); });
            ck(who + " sings, and no louder than she should", sane(ah) && rms(ah, 12000) > 0.04f && rms(ah, 12000) < 0.25f);
            if (!rough) ck("...in tune", std::fabs(note(ah) - static_cast<float>(key)) < 0.3f);
            ck("...an AH is brighter than an OOH", bright(ah) > 1.15 * bright(ooh));
            ck("...a large head is darker", bright(one([](Lama& s) { s.set(Lama::head, 0.1f); })) < 0.85 * bright(ah));
            const V la = one([](Lama& s) { s.set(Lama::says, 1); });
            const float closed = rms(V(la.begin() + 1200, la.begin() + 3000)), opened = rms(V(la.begin() + 9000, la.begin() + 24000));   // long: a growl is uneven
            std::printf("  its L at %.0f %% of the vowel\n", static_cast<double>(100.0f * closed / opened));
            ck("...a LA opens after its L", closed < 0.75f * opened);
            Lama s;
            s.prepare(48000);
            plain(s);
            s.set(Lama::singer, static_cast<float>(w));
            s.noteOn(key, 100);
            run(s, 0.3f);
            s.noteOff(key);
            run(s, 3.0f);
            ck("...and rests when let go", !run(s, 0.1f).any);
        }
        // a change of singer under a held note
        Lama s;
        s.prepare(44100);
        plain(s);
        s.set(Lama::choir, 5);
        s.noteOn(55, 100);
        bool fine = true;
        for (int w = 0; w < 3 * Lama::people; ++w) { s.set(Lama::singer, static_cast<float>(w % Lama::people)); fine = fine && sane(run(s, 0.05f).l); }
        ck("they take over from each other in the middle of a note", fine);
    }
    {   // every control at both ends, alone and all at once
        bool fine = true;
        for (int c = 0; c < Lama::sqKnobs; ++c)
            for (int end = 0; end < 2; ++end) {
                const float v = end ? (Lama::spec(c).positions ? static_cast<float>(Lama::spec(c).positions - 1) : 1.0f) : 0.0f;
                const V x = with([&](Lama& s) { s.set(Lama::reso, 0.6f); s.set(Lama::cutoff, 0.6f); s.set(c, v); }, 0.25f, true);
                if (!sane(x)) fine = false, std::printf("  %s at %d is not\n", Lama::spec(c).name, end);
            }
        const V all = with([](Lama& s) { for (int c = 0; c < Lama::padOn; ++c) s.set(c, Lama::spec(c).positions ? static_cast<float>(Lama::spec(c).positions - 1) : 1.0f); }, 2.0f, true);
        ck("every control's ends are sane, and all of them at once", fine && sane(all));
        std::set<std::string> keys, words;
        for (int c = 0; c < Lama::controlCount; ++c) keys.insert(Lama::spec(c).key);
        for (const char* own : {"on", "here", "level", "pan", "mute", "solo"}) if (keys.count(own)) ck(std::string("the key is the strip's: ") + own, false);
        ck("every control has a key of its own", static_cast<int>(keys.size()) == Lama::controlCount);
    }
    {   // the presets: each its own, none silent, none much louder; what each costs
        std::set<std::string> names;
        bool good = true;
        double slowest = 0;
        for (const Lama::Preset& p : Lama::presets()) {
            names.insert(p.name);
            Lama s;
            s.prepare(48000);
            s.on.store(true);
            for (const auto& [c, v] : p.values) {
                s.set(c, v);
                if (!Lama::ofSound(c) || v < 0 || v > static_cast<float>(std::max(1, Lama::spec(c).positions - 1))) good = false, std::printf("  %s: %s\n", p.name, Lama::spec(c).name);
            }
            const auto t0 = std::chrono::steady_clock::now();
            Sound x;
            for (int n : {48, 55, 51, 60}) {
                s.noteOn(n, 100);
                const Sound y = run(s, 0.7f, true);
                s.noteOff(n);
                x.l.insert(x.l.end(), y.l.begin(), y.l.end());
            }
            const double load = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 2.8;
            slowest = std::max(slowest, load);
            const double db = 20 * std::log10(static_cast<double>(rms(x.l)) + 1e-9);
            std::printf("  %-20s %6.1f dB, peak %.2f, %.1f %%\n", p.name, db, static_cast<double>(peak(x.l)), load * 100);
            good = good && sane(x.l) && db > -23.0 && db < -9.0;
        }
        ck("the presets: named, in range, and about as loud as each other", good && names.size() == Lama::presets().size());
    }
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
