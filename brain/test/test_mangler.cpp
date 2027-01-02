// The MANGLER: its formula in the controls and out of them, what is no formula, its pitch and its tempo, the keys as a gate
// and as a drone, the loop, that every knob is heard, the sequencer, garbage in every control, and every preset's level.
#include "ACID/MANGLER/Mangler.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const std::string& what, bool ok)
{
    std::printf("%-92s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
constexpr unsigned block = 128;
constexpr float rate = 48000.0f;
using V = std::vector<float>;
using M = Mangler;
struct Sound { V l, r; bool any = false; };

static double beatNow = 0.0;
static Sound run(M& s, float seconds, bool playing = false, double bpm = 120.0)
{
    Sound out;
    const double per = bpm / 60.0 / static_cast<double>(rate);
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
static float rms(const V& x, std::size_t from = 0)
{
    double s = 0;
    for (std::size_t i = from; i < x.size(); ++i) s += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return static_cast<float>(std::sqrt(s / static_cast<double>(std::max<std::size_t>(1, x.size() - from))));
}
static bool sane(const V& x) { for (float v : x) if (!std::isfinite(v) || std::fabs(v) > 1.0f) return false; return true; }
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
/// The strongest frequency within three semitones of @p about.
static double strongest(const V& x, double about)
{
    double best = 0, at = 0;
    for (double f = about * 0.84; f < about * 1.19; f *= 1.0005)
        if (const double p = partial(x, f); p > best) best = p, at = f;
    return at;
}
static bool near(double a, double b, double by) { return std::fabs(a / b - 1.0) < by; }
/// How unlike two sounds are: the difference's share.
static float unlike(const V& a, const V& b)
{
    V d(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) d[i] = a[i] - b[i];
    return rms(d) / std::max(1e-6f, std::max(rms(a), rms(b)));
}
static std::unique_ptr<M> fresh(const char* formula = nullptr, int preset = -1)
{
    auto s = std::make_unique<M>();
    if (preset >= 0) for (const auto& [c, v] : M::presets()[static_cast<std::size_t>(preset)].values) s->set(c, v);
    if (formula) s->setFormula(formula);
    s->on.store(true);
    s->prepare(48000);
    beatNow = 0.0;
    return s;
}
static std::string formulaOf(const M& s) { return M::unpacked([&](int k) { return s.get(M::text + k); }); }
/// The formula as plain C, at 8 kHz: what its middle part should be.
template <class F> static float against(const V& x, F&& f)
{
    // each of its samples is six of ours: the middle of each against the byte, both without their means, best of a few delays
    float best = 9.0f;
    for (int late = 0; late < 400; ++late) {
        V a, b;
        for (int i = 0; i < 4000; ++i) {
            const std::size_t at = static_cast<std::size_t>(24000 + i * 6 + late);
            if (at >= x.size()) break;
            a.push_back(x[at]), b.push_back(static_cast<float>(static_cast<std::uint8_t>(f(static_cast<std::uint32_t>(4000 + i)))));
        }
        double ma = 0, mb = 0, aa = 0, bb = 0, ab = 0;
        for (std::size_t i = 0; i < a.size(); ++i) ma += static_cast<double>(a[i]), mb += static_cast<double>(b[i]);
        ma /= static_cast<double>(a.size()), mb /= static_cast<double>(b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            const double p = static_cast<double>(a[i]) - ma, q = static_cast<double>(b[i]) - mb;
            aa += p * p, bb += q * q, ab += p * q;
        }
        best = std::min(best, static_cast<float>(1.0 - ab / std::sqrt(aa * bb + 1e-12)));
    }
    return best;
}

int main()
{
    // --- the formula in the controls
    {
        M s;
        const std::string all(M::letters);
        s.setFormula(all + all);
        ck("every letter goes into the controls and comes out", formulaOf(s) == all + all);
        bool digits = true;
        for (int k = 0; k < M::textControls; ++k) {
            char text[32];
            std::snprintf(text, sizeof text, "%g", static_cast<double>(s.get(M::text + k)));   // as a session writes it
            digits = digits && std::strtof(text, nullptr) == s.get(M::text + k);
        }
        ck("... a session's six digits lose none of it", digits);
        s.setFormula("t *\n(T;t>>1)");
        ck("what it can't be written with is left out", formulaOf(s) == "t *(t>>1)");
        s.setFormula(std::string(500, '1'));
        ck("what is too long is cut", formulaOf(s).size() == M::longest);
        s.setFormula("");
        ck("none at all", formulaOf(s).empty());
        std::string why;
        ck("where it is wrong, and why", M::wrong("t*(t>>3", why) == 8 && !why.empty() && M::wrong("t", why) == 0 && why.empty());
        const auto bytes = M::drawn("t*p+c", 3, 0, 1, 10, 2, 3);
        ck("its picture's bytes", bytes == std::vector<std::uint8_t>{31, 37, 43} && M::drawn("t*", 0, 0, 0, 0, 1, 3).empty());
    }
    // --- what it says is what is heard
    {
        auto s = fresh("t*(3+(t>>9&1))");
        const Sound a = run(*s, 1.2f);
        const float off = against(a.l, [](std::uint32_t t) { return t * (3 + (t >> 9 & 1)); });   // a middle that stays: what goes out has none
        ck("t*(3+(t>>9&1)) is heard as C counts it (" + std::to_string(off) + ")", off < 0.03f);
        ck("both sides alike without a c", unlike(a.l, a.r) < 0.001f);
        s = fresh("t*(1+c)");
        const Sound b = run(*s, 1.0f);
        ck("c is the side", near(strongest(b.l, 31.25), 31.25, 0.02) && near(strongest(b.r, 62.5), 62.5, 0.01) && partial(b.r, 31.25) < 0.1 * partial(b.l, 31.25));
        s = fresh("t");
        run(*s, 0.5f);
        s->setFormula("t*");
        ck("no formula: the last one plays on", near(strongest(run(*s, 1.0f).l, 31.25), 31.25, 0.02));
        s->setFormula("t*4");
        run(*s, 0.1f);
        ck("one again: it is taken", near(strongest(run(*s, 1.0f).l, 125), 125, 0.01));
        s->setFormula("1/0+7%0*t");
        ck("a division by nothing is no crash", sane(run(*s, 0.3f).l));
        s = fresh("");
        ck("nothing written: nothing heard", rms(run(*s, 0.5f).l) < 1e-3f);
    }
    // --- its speed
    {
        bool right = true;
        std::string off;
        for (int r = 0; r < M::rates; ++r)
            for (int note : {36, 60, 81}) {
                auto s = fresh("t");
                s->set(M::rate, static_cast<float>(r)), s->set(M::clock, M::tuned), s->set(M::keysAs, 1);
                s->noteOn(note, 100);
                const double want = 261.625565 * std::exp2((note - 60) / 12.0);
                // the octave nearest the rate's own: any octave of the note is the note
                const double hz = want * M::pace(M::tuned, M::rateHz(r), 0) * M::rateHz(r) / 256 / 261.625565;
                const double octave = std::log2(hz / want);
                const V x = run(*s, 1.0f).l;
                const double is = strongest(x, hz);
                if (!near(is, hz, 0.003) || std::fabs(octave - std::round(octave)) > 1e-6) right = false, off += " " + std::to_string(r) + ":" + std::to_string(note) + "=" + std::to_string(is) + "/" + std::to_string(hz);
            }
        ck("IN TUNE: three notes at every rate" + off, right);
        auto s = fresh("t");
        s->set(M::clock, M::tuned), s->midiBend.store(1.0f);
        const double plain = 261.625565 * M::pace(M::tuned, 8000, 0) * 8000 / 256 / 261.625565;
        ck("the bend: two semitones", near(strongest(run(*s, 1.0f).l, plain * std::exp2(2 / 12.0)), plain * std::exp2(2 / 12.0), 0.004));
        // TEMPO: 4096 of t a beat, or an octave of it
        for (double bpm : {90.0, 120.0, 174.0}) {
            const double perBeat = M::pace(M::tempo, 8000, bpm / 60) * 8000 / (bpm / 60);
            const double octave = std::log2(perBeat / 4096);
            auto view = std::make_unique<M::View>();
            s = fresh();
            s->set(M::clock, M::tempo), s->view = view.get();
            run(*s, static_cast<float>(60 / bpm) * 4, true, bpm);
            ck("TEMPO at " + std::to_string(static_cast<int>(bpm)) + ": four beats are " + std::to_string(view->t.load()) + " of t", std::fabs(octave - std::round(octave)) < 1e-9 && std::fabs(view->t.load() - perBeat * 4) < perBeat * 0.03);
        }
    }
    // --- the keys
    {
        auto s = fresh("t");
        ck("a drone sounds by itself", run(*s, 0.3f).any && s->gateShown());
        s = fresh("t");
        s->set(M::keysAs, 1);
        ck("a gate waits for a key", !run(*s, 0.3f).any);
        s->noteOn(60, 100);
        ck("... sounds while it is held", rms(run(*s, 0.3f).l) > 0.05f);
        s->noteOff(60);
        run(*s, 1.0f);
        ck("... and stops", !run(*s, 0.1f).any && !s->gateShown());
        s->noteOn(60, 100), s->noteOn(64, 100), run(*s, 0.1f), s->allNotesOff(), run(*s, 1.0f);
        ck("all notes off", !run(*s, 0.1f).any);
        s->on.store(false), s->noteOn(60, 100);
        ck("without power: nothing", !run(*s, 0.2f).any);
        auto view = std::make_unique<M::View>();
        for (int again : {0, 1, 2}) {
            s = fresh("t");
            s->set(M::restart, static_cast<float>(again)), s->view = view.get();
            s->noteOn(60, 100), run(*s, 0.5f);
            s->noteOn(67, 100), run(*s, 0.05f);
            const bool second = view->t.load() < 2000;
            s->noteOff(67), s->noteOff(60), run(*s, 0.5f), s->noteOn(60, 100), run(*s, 0.05f);
            const bool after = view->t.load() < 2000;
            ck(std::string("t starts over: ") + M::positionName(M::restart, again), second == (again == 2) && after == (again > 0));
        }
    }
    // --- the loop
    {
        auto s = fresh("t*(t>>6&t>>9)");
        s->set(M::loopLength, 4), s->set(M::quant, 0);   // 4096: 0.512 s
        run(*s, 1.0f), s->set(M::loop, 1), run(*s, 1.0f);
        const V x = run(*s, 2.0f).l;
        const std::size_t turn = 24576;
        ck("the loop comes round", unlike(V(x.begin() + 5000, x.begin() + 25000), V(x.begin() + 5000 + turn, x.begin() + 25000 + turn)) < 0.02f && s->light(M::lLooping) > 1.5f);
        s->set(M::loop, 0), run(*s, 0.1f);
        ck("... and lets go", s->light(M::lLooping) < 0.5f);
    }
    // --- every knob is heard
    {
        std::string deaf;
        for (int c = 0; c <= M::volume; ++c) {
            if (c >= M::text && c < M::volume) continue;
            const auto with = [&](bool moved) {
                auto s = fresh("t*(5+(t>>11&3))*p/64&q|t>>6");
                for (const auto& [k, v] : std::vector<std::pair<int, float>>{{M::sub, 2}, {M::fm, 0.3f}, {M::shape, 2}, {M::drive, 0.5f}, {M::filter, 1}, {M::cutoff, 0.5f}, {M::envTo, 0.3f}, {M::track, 0}, {M::ring, 0.4f}, {M::comp, 1}, {M::haas, 0.2f}, {M::glide, 0.3f}, {M::quant, 0}}) s->set(k, v);
                if (c == M::loopLength || c == M::quant) s->set(M::loopLength, 2);
                if (c == M::snap || c == M::fmTrack || c == M::ringTrack || c == M::track || c == M::keysAs || c == M::restart) s->setFormula("t*3");   // one note, for what follows it
                if (c == M::snap) s->set(M::speed, 24), s->set(M::shift, 27);
                if (c == M::release) s->set(M::keysAs, 1);
                if (c == M::width) s->setFormula("t*(3+c)");
                if (moved) {
                    const int positions = M::spec(c).positions;
                    const float was = s->get(c);
                    s->set(c, positions == 0 ? (was > 0.5f ? was - 0.35f : was + 0.35f) : was + 1 < static_cast<float>(positions) ? was + 1 : was - 1);
                }
                V x = run(*s, 0.5f).l;
                if (c == M::loopLength || c == M::quant) s->set(M::loop, s->get(M::loop) < 0.5f);   // of what was played
                s->noteOn(67, 100);
                if (c == M::restart) run(*s, 0.1f), s->noteOn(72, 100);
                for (const Sound& part : {run(*s, 0.5f), (s->noteOff(67), s->noteOff(72), run(*s, 0.4f))}) {
                    x.insert(x.end(), part.l.begin(), part.l.end());
                    x.insert(x.end(), part.r.begin(), part.r.end());
                }
                return x;
            };
            const float d = unlike(with(false), with(true));
            if (d < 0.01f) deaf += std::string(" ") + M::spec(c).key + "=" + std::to_string(d);
        }
        ck("every knob and switch is heard" + deaf, deaf.empty());
    }
    // --- the sequencer
    {
        auto s = fresh("t", -1);
        s->set(M::clock, M::tuned);
        for (int i = 0; i < 16; ++i) s->set(M::sqKnob(0, i), i % 2 ? 0.75f : 0.5f);
        s->set(M::sqRun, 1);
        const V x = run(*s, 2.0f, true).l;
        int moves = 0;
        for (int c = 0, was = -1; c < 16; ++c, was = s->sqStepShown()) run(*s, 0.13f, true), moves += s->sqStepShown() != was ? 1 : 0;
        ck("the sequencer steps and is heard", moves > 10 && rms(x) > 0.03f && sane(x));
        ck("its pages go to knobs only", M::sqDestControl(0) == -1 && M::sqDestControl(1) == -2 && M::sqDestCount() > 15 && M::spec(M::sqDestControl(M::sqDestCount() - 1)).positions == 0);
    }
    // --- garbage
    {
        std::mt19937 dice(7);
        std::uniform_real_distribution<float> any(-2.0f, 3.0f);
        bool ok = true;
        for (int round = 0; round < 40; ++round) {
            auto s = fresh();
            for (int c = 0; c < M::controlCount; ++c) {
                const int n = M::spec(c).positions;
                s->set(c, n > 0 ? std::floor(any(dice) * static_cast<float>(n) * 0.6f) : any(dice));
            }
            if (round % 2) s->setFormula(M::presets()[static_cast<std::size_t>(round) % M::presets().size()].name[0] & 1 ? "t*t>>p|q^t" : "~t*-t%(t>>7)");
            s->noteOn(static_cast<int>(dice() % 128), 90);
            const Sound x = run(*s, 0.15f, round % 3 == 0);
            ok = ok && sane(x.l) && sane(x.r);
        }
        ck("any control at any value: finite, within +-1", ok);
    }
    // --- the presets
    {
        const auto& all = M::presets();
        std::string wrong, off;
        double slowest = 0;
        for (std::size_t n = 0; n < all.size(); ++n) {
            std::string why;
            auto s = fresh(nullptr, static_cast<int>(n));
            if (M::wrong(formulaOf(*s), why)) wrong += std::string(" ") + all[n].name + ": " + why;
            for (const auto& [c, v] : all[n].values)
                if (!M::ofSound(c) || v < 0 || v > static_cast<float>(std::max(1, M::spec(c).positions - 1)) + 0.001f) wrong += std::string(" ") + all[n].name + "/" + M::spec(c).key;
            s->noteOn(48, 100);
            const auto from = std::chrono::steady_clock::now();
            const Sound x = run(*s, 6.0f, true);
            const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() / 6;
            slowest = std::max(slowest, took);
            const float level = 20.0f * std::log10(std::max(1e-6f, std::sqrt((rms(x.l) * rms(x.l) + rms(x.r) * rms(x.r)) / 2)));
            std::printf("  %-16s %6.1f dB %5.1f %%\n", all[n].name, static_cast<double>(level), took * 100);
            if (!sane(x.l) || !sane(x.r) || level < -26.0f || level > -8.0f) off += std::string(" ") + all[n].name;
        }
        ck("every preset's formula and values are good" + wrong, wrong.empty());
        ck("... and its level is" + off, off.empty());
        ck("the slowest takes " + std::to_string(slowest * 100) + " % of the time here", slowest < 0.5);
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
