/// @file test_sher.cpp
/// @brief The SHER cell (src/MIXER/SHER): each of upstream's presets, as presets.lua has it, through the
///        cell's unit and through upstream's engine with upstream's own values; the sidechain,
///        STEREO, the idling, and the program over the IPC.
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <thread>

#define main sherCellMain   // the unit, in this program
#include "MIXER/SHER/main.cpp"
#undef main

#include "CELLS/CellHost.hpp"
#include "sher_keys.h"
#include "sher_presets.h"

static int failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c), ++failures; \
    } while (0)

namespace {

constexpr float rate = 48000.0f;
constexpr unsigned int frames = 64;
using Signal = std::vector<float>;
using Settings = std::vector<float>;

std::size_t at(const std::string& id)
{
    const std::vector<Value>& all = values();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (id == all[i].id) return i;
    std::printf("no value %s\n", id.c_str());
    ++failures;
    return 0;
}

Settings defaults()
{
    Settings s;
    for (const Value& v : values()) s.push_back(v.def);
    return s;
}

/// @brief presets.lua, as the panel sets them: the first is the defaults, the rest what differs.
std::vector<std::pair<std::string, Settings>> presets()
{
    std::vector<std::pair<std::string, Settings>> out;
    std::ifstream f("../src/MIXER/SHER/presets.lua");
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("  { \"", 0) != 0) continue;
        const std::size_t end = line.find('"', 5);
        Settings s = defaults();
        std::size_t p = line.find('{', end) + 1;
        for (std::size_t eq; (eq = line.find(" = ", p)) != std::string::npos;) {
            const std::size_t from = line.find_first_not_of(", ", p);
            std::size_t used = 0;
            s[at(line.substr(from, eq - from))] = std::stof(line.substr(eq + 3), &used);
            p = eq + 3 + used;
        }
        out.emplace_back(line.substr(5, end - 5), s);
    }
    return out;
}

/// @brief Upstream's preset @p n as its plugin gives it to the engine (src/sher.c, load_params).
sher_params upstream(int n)
{
    float v[K_COUNT];
    std::copy(KDEF, KDEF + K_COUNT, v);
    for (int i = 0; i < NFV; ++i) v[FKEY[i]] = FVAL[n][i];
    const auto pick = [&](int k) { return static_cast<int>(std::lround(v[k])); };
    sher_params q{};
    q.input = v[K_INPUT], q.fm = v[K_FM], q.trig = v[K_TRIG], q.adsr_a = v[K_ADSR_A], q.adsr_d = v[K_ADSR_D], q.adsr_s = v[K_ADSR_S], q.adsr_r = v[K_ADSR_R];
    q.fol_sens = v[K_FOL_SENS], q.lfo_speed = v[K_LFO_SPEED], q.lfo_depth = v[K_LFO_DEPTH], q.am = v[K_AM], q.ar_a = v[K_AR_A], q.ar_r = v[K_AR_R];
    q.par_ser = v[K_PAR_SER], q.byp_eff = v[K_BYP_EFF];
    q.f1_freq = v[K_F1_FREQ], q.f1_env = v[K_F1_ENV], q.f1_reso = v[K_F1_RESO], q.f1_lbh = v[K_F1_LBH], q.f1_corr = v[K_F1_CORR];
    q.f2_freq = v[K_F2_FREQ], q.f2_env = v[K_F2_ENV], q.f2_reso = v[K_F2_RESO], q.f2_lbh = v[K_F2_LBH], q.f2_corr = v[K_F2_CORR];
    q.harm = pick(K_HARM), q.hi_eq = pick(K_HI_EQ), q.sens_lim = pick(K_SENS_LIM), q.transpose = pick(K_TRANSPOSE), q.track = pick(K_TRACK);
    q.fm_src_sh = pick(K_FM_SRC_SH), q.ar_trig = pick(K_AR_TRIG), q.mod_src = pick(K_MOD_SRC), q.a_rng = pick(K_A_RNG), q.d_rng = pick(K_D_RNG);
    q.r_rng = pick(K_R_RNG), q.cont_t = pick(K_CONT_T), q.adsr_fast = pick(K_ADSR_FAST), q.ar_on = pick(K_AR_ON), q.ar_fast = pick(K_AR_FAST);
    q.audio_adsr = pick(K_AUDIO_ADSR), q.audio_ar = pick(K_AUDIO_AR), q.fol_src = pick(K_FOL_SRC), q.trig_src = pick(K_TRIG_SRC);
    q.fm_src = pick(K_FM_SRC), q.fm_bus = pick(K_FM_BUS), q.am_src = pick(K_AM_SRC), q.am_bus = pick(K_AM_BUS), q.lfo_sync = pick(K_LFO_SYNC);
    q.trim = v[K_TRIM], q.noise = v[K_NOISE], q.hum = v[K_HUM], q.fm_bleed = v[K_FM_BLEED], q.fm_sc = v[K_FM_SC], q.am_sc = v[K_AM_SC];
    q.lfo_bleed = v[K_LFO_BLEED], q.a2spd = v[K_A2SPD], q.a2dep = v[K_A2DEP], q.fol_a = v[K_FOL_A], q.fol_r = v[K_FOL_R], q.fol_focus = v[K_FOL_FOCUS];
    q.out1_main = v[K_OUT1_MAIN], q.asym = v[K_ASYM], q.wet = v[K_WET], q.output = v[K_OUTPUT];
    q.eq_low = v[K_EQ_LOW], q.eq_mid = v[K_EQ_MID], q.eq_hi = v[K_EQ_HI], q.eq_lof = v[K_EQ_LOF], q.eq_hif = v[K_EQ_HIF];
    q.width = v[K_WIDTH], q.ceiling = v[K_CEILING];
    q.character = pick(K_CHARACTER), q.voicing = pick(K_VOICING), q.outputs = pick(K_OUTPUTS), q.quality = pick(K_QUALITY), q.eco = pick(K_ECO);
    q.safety = pick(K_SAFETY), q.mono_in = pick(K_MONO_IN), q.stereo_in = pick(K_STEREO_IN), q.stereo_out = pick(K_STEREO_OUT);
    q.curve = pick(K_CURVE), q.pre_eq = pick(K_PRE_EQ), q.power = pick(K_POWER);
    return q;
}

/// @brief Hits on a low note, noise in their beginnings.
Signal hits(float seconds, float level = 0.5f)
{
    Signal s(static_cast<std::size_t>(seconds * rate) / frames * frames);
    unsigned int seed = 1;
    for (std::size_t i = 0; i < s.size(); ++i) {
        seed = seed * 1664525u + 1013904223u;
        const float t = static_cast<float>(i % 12000) / rate, noise = static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
        s[i] = level * std::exp(-t * 19.0f) * (std::sin(static_cast<float>(i) * 0.0144f) + 0.3f * noise);
    }
    return s;
}

struct Pair {
    Signal l, r;
};

Pair run(Unit& u, const Signal& l, const Signal& r, const Signal& sl, const Signal& sr, double tempo = 120.0)
{
    Pair out{Signal(l.size()), Signal(l.size())};
    for (std::size_t i = 0; i + frames <= l.size(); i += frames) {
        cell::Io io{};
        io.in[0] = l.data() + i, io.in[1] = r.data() + i, io.in[2] = sl.data() + i, io.in[3] = sr.data() + i;
        io.out[0] = out.l.data() + i, io.out[1] = out.r.data() + i;
        io.frames = frames;
        io.transport.tempo = tempo;
        u.process(io);
    }
    return out;
}

Pair fresh(const Settings& s, const Signal& l, const Signal& r, const Signal& side)
{
    Unit u;
    u.setParams(s.data(), static_cast<int>(s.size()));
    u.prepare(rate);
    return run(u, l, r, side, side);
}

float apart(const Signal& a, const Signal& b)
{
    float worst = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::fabs(a[i] - b[i]));
    return worst;
}

float most(const Signal& a, std::size_t from = 0)
{
    float m = 0.0f;
    for (std::size_t i = from; i < a.size(); ++i) m = std::max(m, std::fabs(a[i]));
    return m;
}

template <class F>
bool waitFor(F done, int ms)
{
    for (int i = 0; i < ms; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return done();
}

}  // namespace

int main()
{
    const Signal in = hits(1.0f), none(in.size(), 0.0f);

    // every preset, through the cell's values and through upstream's
    {
        const auto all = presets();
        CHECK(all.size() == NFACTORY);
        float worst = 0.0f;
        int silent = 0;
        for (std::size_t n = 0; n < all.size() && n < NFACTORY; ++n) {
            CHECK(all[n].first == FNAME[n]);
            const Pair ours = fresh(all[n].second, in, in, none);
            static sher_core core;
            sher_init(&core, rate);
            const sher_params p = upstream(static_cast<int>(n));
            Pair theirs{Signal(in.size()), Signal(in.size())};
            for (std::size_t i = 0; i + frames <= in.size(); i += frames)
                sher_process(&core, &p, in.data() + i, none.data() + i, theirs.l.data() + i, theirs.r.data() + i, frames);
            const float d = std::max(apart(ours.l, theirs.l), apart(ours.r, theirs.r));
            if (d > 1e-5f) std::printf("%s: %.2g apart\n", FNAME[n], static_cast<double>(d));
            worst = std::max(worst, d);
            silent += most(ours.l) < 1e-3f && most(ours.r) < 1e-3f;
        }
        std::printf("%zu presets: worst %.2g against the engine, %d silent\n", all.size(), static_cast<double>(worst), silent);
        CHECK(worst < 1e-5f && silent == 0);
    }

    // the sidechain: FM from it does something, and only when it is asked for
    {
        Settings s = defaults();
        s[at("fm")] = 8.0f;
        Signal tone(in.size());
        for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * std::sin(static_cast<float>(i) * 0.05f);
        CHECK(apart(fresh(s, in, in, none).l, fresh(s, in, in, tone).l) == 0.0f);
        s[at("fm_src")] = 1.0f;
        CHECK(apart(fresh(s, in, in, none).l, fresh(s, in, in, tone).l) > 0.02f);
        // it can hold the envelope open: TRIG FROM SIDECHAIN
        s = defaults();
        s[at("f1_env")] = 0.8f, s[at("f1_freq")] = 3.0f, s[at("adsr_s")] = 5.0f;
        s[at("trig_src")] = 1.0f;
        CHECK(apart(fresh(s, in, in, none).l, fresh(s, in, in, tone).l) > 0.01f);
    }

    // STEREO: each side its own
    {
        Settings s = defaults();
        s[at("source")] = 1.0f, s[at("ar_on")] = 0.0f;
        const Pair p = fresh(s, in, none, none);
        std::printf("stereo, left only: %.2f and %.2g\n", static_cast<double>(most(p.l)), static_cast<double>(most(p.r)));
        CHECK(most(p.l) > 0.05f && most(p.r) < 1e-4f);
        s[at("source")] = 0.0f;
        CHECK(most(fresh(s, in, none, none).r) > 0.02f);
    }

    // the AR shuts in silence, then nothing is worked out until something comes; HIT opens it
    {
        Unit u;
        u.prepare(rate);
        run(u, in, in, none, none);
        const Signal quiet(static_cast<std::size_t>(rate) * 4 / frames * frames, 0.0f);
        const Pair tail = run(u, quiet, quiet, quiet, quiet);
        CHECK(most(tail.l, quiet.size() - 9600) == 0.0f && most(tail.r, quiet.size() - 9600) == 0.0f);
        CHECK(most(run(u, in, in, none, none).l) > 0.02f);
        Settings s = defaults();
        s[at("audio_ar")] = 0.0f;   // only by hand
        u.setParams(s.data(), static_cast<int>(s.size()));
        run(u, quiet, quiet, quiet, quiet);
        CHECK(most(run(u, in, in, none, none).l) < 1e-6f);
        s[at("gate")] = 1.0f;
        u.setParams(s.data(), static_cast<int>(s.size()));
        CHECK(most(run(u, in, in, none, none).l) > 0.02f);
        s[at("gate")] = 0.0f;
        u.setParams(s.data(), static_cast<int>(s.size()));
        run(u, quiet, quiet, quiet, quiet);
        CHECK(most(run(u, in, in, none, none).l) < 1e-6f);
    }

    // a trigger note on channel 16 does what HIT does, as long as it is held
    {
        Settings s = defaults();
        s[at("audio_ar")] = 0.0f;
        Unit u;
        u.setParams(s.data(), static_cast<int>(s.size()));
        u.prepare(rate);
        const Signal quiet(static_cast<std::size_t>(rate) * 4 / frames * frames, 0.0f);
        const auto note = [&](std::uint8_t status) {
            const cell::MidiEvent e{0, {status, 82, 100, 0}};
            Signal l(frames), r(frames);
            cell::Io io{};
            io.in[0] = io.in[1] = io.in[2] = io.in[3] = quiet.data();
            io.out[0] = l.data(), io.out[1] = r.data(), io.frames = frames, io.midi = &e, io.midiCount = 1;
            u.process(io);
        };
        note(0x90);   // channel 1: not its
        CHECK(most(run(u, in, in, none, none).l) < 1e-6f);
        note(0x9F);
        CHECK(most(run(u, in, in, none, none).l) > 0.02f);
        note(0x8F);
        run(u, quiet, quiet, quiet, quiet);
        CHECK(most(run(u, in, in, none, none).l) < 1e-6f);
    }

    // settings thrown about, loud noise in: finite, and under the ceiling with SAFETY on
    {
        unsigned int seed = 7;
        const auto next = [&] { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0f; };
        Unit u;
        u.prepare(rate);
        const std::vector<Value>& all = values();
        float worst = 0.0f;
        bool finite = true;
        for (int round = 0; round < 250; ++round) {
            Settings s;
            for (const Value& v : all) s.push_back(v.real ? v.min + (v.max - v.min) * next() : std::floor(next() * (v.max + 0.999f)));
            s[at("safety")] = static_cast<float>(1 + round % 3), s[at("ceiling")] = 0.0f, s[at("power")] = 1.0f;
            u.setParams(s.data(), static_cast<int>(s.size()));
            Signal l(frames * 12), r(l.size());
            for (std::size_t i = 0; i < l.size(); ++i) l[i] = 4.0f * next() - 2.0f, r[i] = 4.0f * next() - 2.0f;
            const Pair p = run(u, l, r, r, l);
            for (std::size_t i = 0; i < l.size(); ++i) finite = finite && std::isfinite(p.l[i]) && std::isfinite(p.r[i]);
            worst = std::max(worst, std::max(most(p.l), most(p.r)));
        }
        std::printf("anything: worst %.3f\n", static_cast<double>(worst));
        CHECK(finite && worst <= 1.001f);
    }

    // the program: its description, its texts, its sound
    {
        CellHost host("sher", "./sher_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        const auto says = [&](const char* id, float v, const char* want) {
            host.setParam(0, host.paramIndex(id), v);
            const bool ok = waitFor([&] { return host.paramText(0, host.paramIndex(id), text, sizeof text) && std::strcmp(text, want) == 0; }, 1000);
            if (!ok) std::printf("%s: \"%s\", not \"%s\"\n", id, text, want);
            return ok;
        };
        CHECK(says("harm", 11.0f, "16") && says("harm", 2.2f, "1.5") && says("harm", 0.0f, "FREE"));
        CHECK(says("eq_hif", 2500.0f, "2.5 kHz") && says("trim", -27.6f, "-27.6 dB") && says("f1_env", 0.5f, "+0.50") && says("f1_env", 0.0f, "+0.00"));
        CHECK(says("hi_eq", 0.0f, "HI BOOST") && says("hi_eq", 1.0f, "NORMAL") && says("ar_on", 1.0f, "ON"));
        CHECK(says("lfo_sync", 1.0f, "ON") && says("lfo_speed", 3.0f, "1/4") && says("lfo_speed", 6.0f, "1/64") && says("lfo_sync", 0.0f, "OFF") && says("lfo_speed", 6.5f, "6.50"));
        float peak = 0.0f;
        for (std::size_t i = 0; i + frames <= in.size(); i += frames) {
            Signal l(in.begin() + static_cast<std::ptrdiff_t>(i), in.begin() + static_cast<std::ptrdiff_t>(i + frames)), r = l;
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            peak = std::max(peak, most(l));
        }
        std::printf("sher cell: peak %.2f, late %llu\n", static_cast<double>(peak), static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(peak > 0.05f && host.lateBlocks() == 0);
    }

    if (failures == 0) std::printf("test_sher: all passed\n");
    return failures == 0 ? 0 : 1;
}
