// The JD-990, with its firmware in it (built only when the ROM is there: src/POLY/JD990/rom/README.md). The
// cell's class is driven directly: every value of the patch set, to random ones and to its ends, and read
// back from the firmware's own memory; programs and what follows them; then the sound - in tune, by channel,
// its effects on what comes in, resting, another rate, a NaN. What needs waves is left out without them.
#define main jd990Main
#include "POLY/JD990/main.cpp"
#undef main

#include "CELLS/CellHost.hpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <functional>
#include <random>
#include <sstream>
#include <thread>

namespace {

std::atomic<int> failures{0};
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

constexpr unsigned int frames = 128;
using Sound = std::vector<float>;

struct Rig {
    Jd990 cell;
    cell::Descriptor d{};
    std::vector<float> values;
    std::array<float, meterCount> meters{};
    double rate;
    explicit Rig(double sampleRate = 44100.0) : rate(sampleRate)
    {
        describe(d);
        CHECK(static_cast<int>(d.paramCount) == valueCount);
        CHECK(cell.runs());
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values.push_back(d.params[i].def);
        cell.prepare(static_cast<float>(rate));
        cell.setParams(values.data(), valueCount);
    }
    int index(const std::string& id) const
    {
        for (std::uint32_t i = 0; i < d.paramCount; ++i)
            if (id == d.params[i].id) return static_cast<int>(i);
        std::printf("  no value %s\n", id.c_str());
        CHECK(false);
        return 0;
    }
    void set(int i, float x)
    {
        values[static_cast<std::size_t>(i)] = x;
        cell.setParams(values.data(), valueCount);
    }
    void set(const std::string& id, float x) { set(index(id), x); }
    std::string text(const std::string& id) const
    {
        const int i = index(id);
        char t[cell::textSize] = "";
        cell.paramText(i, values[static_cast<std::size_t>(i)], t, sizeof t);
        return t;
    }
    void fresh()
    {
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values[i] = d.params[i].def;
        cell.setParams(values.data(), valueCount);
    }
    void run(Sound& l, Sound& r, const std::vector<cell::MidiEvent>& midi = {})
    {
        for (std::size_t i = 0; i + frames <= l.size(); i += frames) {
            cell::Io io{};
            for (int c = 0; c < cell::maxChannels; ++c) io.in[c] = c & 1 ? &r[i] : &l[i];
            float a[frames], b[frames];
            io.out[0] = a, io.out[1] = b;
            io.frames = frames;
            if (i == 0) io.midi = midi.data(), io.midiCount = static_cast<unsigned>(midi.size());
            cell.process(io);
            std::copy(a, a + frames, &l[i]);
            std::copy(b, b + frames, &r[i]);
            cell.readMeters(meters.data(), meterCount);
        }
    }
    std::pair<Sound, Sound> play(double seconds, const std::vector<cell::MidiEvent>& midi = {})
    {
        Sound l(static_cast<std::size_t>(seconds * rate) / frames * frames + frames, 0.0f), r = l;
        run(l, r, midi);
        return {l, r};
    }
    /// @brief Until the firmware has all it should; how long it took.
    double settle()
    {
        double t = 0.0;
        for (play(0.003); cell.working() && t < 20.0; t += 0.003) play(0.0);
        CHECK(t < 20.0);
        return t;
    }
    bool same(const char* when) const
    {
        Record is{};
        if (!cell.memory(is)) {
            std::printf("  %s: the patch cannot be read\n", when);
            return false;
        }
        int wrong = 0;
        for (int i = 0; i < patchCount; ++i) {
            const Place& p = places[static_cast<std::size_t>(i)];
            const auto at = static_cast<std::size_t>(p.at);
            for (int b = 0; b < p.control->bytes(); ++b)
                if (const std::size_t k = at + static_cast<std::size_t>(b); is[k] != cell.target()[k] && wrong++ < 6)
                    std::printf("  %s: %s is %d, not %d\n", when, d.params[patchFirst + i].id, is[k], cell.target()[k]);
        }
        return wrong == 0;
    }
};

cell::MidiEvent message(int status, int a, int b)
{
    cell::MidiEvent e{};
    e.bytes[0] = static_cast<std::uint8_t>(status), e.bytes[1] = static_cast<std::uint8_t>(a), e.bytes[2] = static_cast<std::uint8_t>(b);
    return e;
}
double level(const Sound& s, std::size_t from = 0)
{
    double sum = 0.0;
    for (std::size_t i = from; i < s.size(); ++i) sum += static_cast<double>(s[i]) * static_cast<double>(s[i]);
    return 10.0 * std::log10(sum / static_cast<double>(s.size() - from) + 1e-20);
}
bool finite(const Sound& s) { return std::all_of(s.begin(), s.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 8.0f; }); }
/// @brief How strong @p hz is in the second half, against all of it.
double at(const Sound& s, double hz, double rate)
{
    double re = 0.0, im = 0.0, all = 1e-20;
    const std::size_t from = s.size() / 2, n = s.size() - from;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * static_cast<double>(i) / static_cast<double>(n)), x = static_cast<double>(s[from + i]) * w, a = 2.0 * M_PI * hz * static_cast<double>(i) / rate;
        re += x * std::cos(a), im += x * std::sin(a), all += x * x;
    }
    return 2.0 * (re * re + im * im) / (all * static_cast<double>(n)) / 0.667;
}
double pitchNear(const Sound& s, double hz, double rate)
{
    double best = 0.0, where = 0.0;
    for (double cents = -60.0; cents <= 60.0; cents += 2.0)
        if (const double x = at(s, hz * std::exp2(cents / 1200.0), rate); x > best) best = x, where = cents;
    return where;
}
/// @brief A patch of one plain tone: a saw, straight through, its envelopes flat, no effects.
void plain(Rig& rig)
{
    rig.fresh();
    const auto all = [&](std::initializer_list<const char*> ids, float x) { for (const char* id : ids) rig.set(id, x); };
    all({"layer", "active"}, 1);
    all({"fxa.1", "fxa.2", "fxa.3", "fxa.4", "fxb.1", "fxb.2", "fxb.3", "porta.on", "solo.on", "struct.ab", "analog.feel", "a.wave", "a.source", "a.fxm.depth", "a.sync", "a.delay.mode",
         "a.delay.time", "a.random", "a.flt.reso", "a.ae.t1", "a.ae.t2", "a.ae.t3", "a.ae.t4", "a.vel.range", "a.key.low"}, 0);
    all({"a.fine", "a.flt.env", "a.amp.pan", "a.lfo1.pitch", "a.lfo1.cutoff", "a.lfo1.level", "a.lfo2.pitch", "a.lfo2.cutoff", "a.lfo2.level", "patch.pan"}, 50);
    all({"a.c1.by1", "a.c1.by2", "a.c1.by3", "a.c1.by4", "a.c2.by1", "a.c2.by2", "a.c2.by3", "a.c2.by4", "a.ae.velocity"}, 50);
    all({"a.flt.cutoff", "a.amp.level", "a.ae.l1", "a.ae.l2", "a.ae.sus", "patch.level"}, 100);
    all({"eq.low.gain", "eq.mid.gain", "eq.high.gain"}, 15);
    rig.set("a.coarse", 48), rig.set("a.pitch.key", 12), rig.set("a.pitch.env", 12), rig.set("a.flt.mode", 2), rig.set("a.key.high", 127), rig.set("octave", 1), rig.set("a.bias.level", 10);
    rig.set("bend.up", 2);
    rig.settle();
}

/// @brief Every value there is, at once and by itself.
void controlsOf(int part, int parts, std::atomic<int>& tested)
{
    Rig rig;
    std::mt19937 dice(static_cast<unsigned>(990 + part));
    double slowest = 0.0;
    for (int round = 0; round < 3; ++round) {
        const int p = (part * 31 + round * 77) % patches;
        rig.fresh();
        rig.set("program", static_cast<float>(p));
        rig.settle();
        CHECK(rig.cell.target() == rig.cell.patch(p));
        CHECK(rig.same("the program"));
        for (int turn = 0; turn < 3; ++turn) {
            for (int i = 0; i < patchCount; ++i) {
                const int top = places[static_cast<std::size_t>(i)].control->max;
                rig.values[static_cast<std::size_t>(patchFirst + i)] = static_cast<float>(turn == 0 ? static_cast<int>(dice() % static_cast<unsigned>(top + 1)) : turn == 1 ? top : 0);
            }
            // the firmware keeps a tone's lowest key under its highest, and its velocity point off zero
            for (const char tone : {'a', 'b', 'c', 'd'}) {
                float &low = rig.values[static_cast<std::size_t>(rig.index(std::string(1, tone) + ".key.low"))], &high = rig.values[static_cast<std::size_t>(rig.index(std::string(1, tone) + ".key.high"))];
                if (low > high) std::swap(low, high);
                float& point = rig.values[static_cast<std::size_t>(rig.index(std::string(1, tone) + ".vel.point"))];
                point = std::max(point, 1.0f);
            }
            rig.cell.setParams(rig.values.data(), valueCount);
            rig.settle();
            tested += patchCount;
            CHECK(rig.same("all at once"));
        }
        rig.fresh();
        rig.set("program", static_cast<float>(p));
        rig.settle();
        CHECK(rig.cell.target() == rig.cell.patch(p));
        CHECK(rig.same("let go"));
    }
    // each alone: only its own bytes move, and it does so soon
    for (int i = part; i < patchCount; i += parts) {
        const Control& c = *places[static_cast<std::size_t>(i)].control;
        const int stands = static_cast<int>(rig.cell.stands(patchFirst + i, -1.0f)), x = stands == c.max ? c.max / 2 : c.max;
        rig.set(patchFirst + i, static_cast<float>(x));
        slowest = std::max(slowest, rig.settle());
        ++tested;
        if (!rig.same("alone")) {
            std::printf("  (setting %s to %d)\n", rig.d.params[patchFirst + i].id, x);
            CHECK(false);
        }
        rig.set(patchFirst + i, -1.0f);
    }
    std::printf("jd990: an edit takes up to %.0f ms\n", slowest * 1000.0);
    CHECK(slowest < 0.15);
}

void texts()
{
    Rig rig;
    const auto shown = [&](const char* id, float x, const char* is) {
        rig.set(id, x);
        if (rig.text(id) != is) std::printf("  %s %g: '%s', not '%s'\n", id, static_cast<double>(x), rig.text(id).c_str(), is);
        CHECK(rig.text(id) == is);
    };
    CHECK(rig.text("program") == "Deep SEAmphony");
    shown("program", 191, "Pink Bomb");
    shown("program", 64, "Killer Pad");
    shown("a.wave", 0, "Syn Saw 1");
    shown("b.wave", 136, "Harmon Mute1");
    shown("a.amp.pan", 101, "RND");
    shown("c.coarse", 60, "+12");
    shown("d.fine", 0, "-50");
    shown("rev.type", 2, "HALL1");
    shown("rev.time", 19, "2.0 s");
    shown("fxa.order", 0, "D>P>S>E");
    shown("note", 60, "C4");
    shown("channel", 0, "ALL");
    shown("a.pe.keytime", 0, "-10");
    // every value's every text fits, and is there
    for (int i = 0; i < valueCount; ++i)
        for (int x = 0; x <= static_cast<int>(rig.d.params[i].max); ++x) {
            char t[64] = "";
            rig.cell.paramText(i, static_cast<float>(x), t, sizeof t);
            if (rig.d.params[i].kind != cell::option && (std::strlen(t) == 0 || std::strlen(t) >= cell::textSize)) {
                std::printf("  %s %d: '%s'\n", rig.d.params[i].id, x, t);
                CHECK(false);
            }
        }
}

void sound()
{
    Rig rig;
    const bool waves = rig.cell.waves() > 0;
    plain(rig);
    CHECK(rig.same("a plain tone"));
    if (waves) {
        // in tune, over the keys, and up a fifth of the way with the bender
        for (const int key : {33, 45, 57, 69, 81, 93}) {
            const Sound s = rig.play(1.0, {message(0x90, key, 100)}).first;
            const double off = pitchNear(s, 440.0 * std::exp2((key - 69) / 12.0), rig.rate);
            std::printf("jd990: key %d %+.0f cents, %.1f dBFS\n", key, off, level(s));
            CHECK(std::fabs(off) < 5.0 && level(s) > -50.0);
            rig.play(0.4, {message(0x80, key, 0)});
        }
        rig.set("bend", 1.0f);
        rig.play(0.05);
        CHECK(std::fabs(pitchNear(rig.play(1.0, {message(0x90, 69, 100)}).first, 440.0 * std::exp2(2.0 / 12.0), rig.rate)) < 5.0);
        rig.play(0.4, {message(0x80, 69, 0)});
        rig.set("bend", 0.0f);
        // a tone's level, cutoff and pan do what they say
        const auto held = [&](const char* id, float x) { rig.set(id, x), rig.settle(); rig.play(0.2); const auto s = rig.play(0.3); return std::pair{level(s.first), level(s.second)}; };
        rig.play(0.1, {message(0x90, 45, 100)});
        const double full = held("a.amp.level", 100).first, half = held("a.amp.level", 50).first;
        const double open = held("a.amp.level", 100).first, closed = held("a.flt.cutoff", 30).first;
        std::printf("jd990: level 100 to 50: %.1f dB; cutoff 100 to 30: %.1f dB\n", half - full, closed - open);
        CHECK(half < full - 3.0 && closed < open - 3.0);
        rig.play(0.4, {message(0x80, 45, 0)});
        rig.set("a.flt.cutoff", 100);
        rig.set("a.amp.pan", 0), rig.settle();
        const auto left = rig.play(0.5, {message(0x90, 57, 100)});
        CHECK(level(left.first) > level(left.second) + 20.0);
        rig.play(0.4, {message(0x80, 57, 0)});
        rig.set("a.amp.pan", 50), rig.settle();
        // a tone for the soft keys or the hard ones
        for (int range = 0; range < 3; ++range) {
            rig.set("a.vel.range", static_cast<float>(range)), rig.set("a.vel.point", 64), rig.set("a.vel.fade", 0), rig.settle();
            const double soft = level(rig.play(0.4, {message(0x90, 60, 40)}).first);
            rig.play(0.4, {message(0x80, 60, 0)});
            const double hard = level(rig.play(0.4, {message(0x90, 60, 110)}).first);
            rig.play(0.4, {message(0x80, 60, 0)});
            CHECK((soft > -50.0) == (range != 2) && (hard > -50.0) == (range != 1));
        }
        rig.set("a.vel.range", 0), rig.settle();
        // its own channel only, or any
        rig.set("channel", 3);
        CHECK(level(rig.play(0.4, {message(0x90, 60, 100)}).first) < -70.0);
        CHECK(level(rig.play(0.4, {message(0x92, 60, 100)}).first) > -50.0);
        rig.play(0.5, {message(0x82, 60, 0)});
        rig.set("channel", 0);
        // HIT plays the note there is
        rig.set("hit", 1);
        CHECK(level(rig.play(0.5).first) > -50.0);
        rig.set("hit", 0), rig.play(0.5);
        CHECK(level(rig.play(0.3).first) < -70.0);
        // off: silence; what comes in passes, on or off
        rig.play(0.1, {message(0x90, 60, 100)});
        rig.set("power", 0), rig.play(0.1);
        CHECK(level(rig.play(0.3).first) < -100.0);
        rig.set("power", 1), rig.play(0.3);
        CHECK(level(rig.play(0.3).first) < -70.0);
    }
    const auto sine = [&](double hz, double seconds) {
        Sound s(static_cast<std::size_t>(seconds * rig.rate) / frames * frames);
        for (std::size_t i = 0; i < s.size(); ++i) s[i] = static_cast<float>(0.25 * std::sin(2.0 * M_PI * hz * static_cast<double>(i) / rig.rate));
        return s;
    };
    {   // past the instrument, to the bit
        const Sound in = sine(440.0, 0.3);
        Sound l = in, r = in;
        rig.set("power", 0), rig.play(0.3), rig.run(l, r);
        CHECK(l == in && r == in);
        rig.set("power", 1), rig.set("thru", 0), rig.play(0.3), l = r = in, rig.run(l, r);
        CHECK(level(l) < -70.0);
        rig.set("thru", 1);
    }
    {   // INTO EFFECTS: with none on the sound as it was, near its level; with a reverb its tail
        rig.set("input", 1);
        rig.set("fx.balance", 0);
        rig.play(0.3);
        Sound l = sine(440.0, 0.5), r = l;
        const double in = level(l);
        rig.run(l, r);
        std::printf("jd990: through the effects, all off, %+.1f dB\n", level(l, l.size() / 2) - in);
        CHECK(std::fabs(level(l, l.size() / 2) - in) < 3.0);
        rig.play(0.3);
        const double dry = level(rig.play(0.3).first);
        rig.set("program", 0);
        for (const char* id : {"fxb.1", "fxb.2", "fxb.3"}) rig.set(id, 1);
        rig.set("rev.level", 100), rig.set("rev.time", 40), rig.set("fx.balance", 100), rig.settle();
        l = sine(440.0, 0.5), r = l;
        rig.run(l, r);
        rig.play(0.2);
        const double tail = level(rig.play(0.3).first);
        std::printf("jd990: behind it %.0f dBFS dry, %.0f with a reverb\n", dry, tail);
        CHECK(dry < -70.0 && tail > -60.0);
        rig.set("input", 0);
        rig.play(0.5);
    }
    if (waves) {   // and plays again after that; a NaN stays out
        plain(rig);
        CHECK(level(rig.play(0.4, {message(0x90, 60, 100)}).first) > -50.0);
        Sound l(frames * 8, 0.0f), r = l;
        l[100] = NAN, r[200] = INFINITY;
        rig.run(l, r);
        CHECK(finite(l) && finite(r));
        // a control turned without pause while it plays: the last value, soon
        for (int i = 0; i < 300; ++i) rig.set("a.flt.cutoff", static_cast<float>(i % 100)), rig.play(0.0);
        rig.set("a.flt.cutoff", 37), rig.play(0.15);
        CHECK(rig.same("after a turned control"));
        rig.play(0.1, {message(0x80, 60, 0)});
    }
    // it rests: nothing, to the bit; and a key wakes it
    double silent = 0.0;
    while (!rig.cell.rests() && silent < 30.0) rig.play(0.5, {message(0xD0, 31 + static_cast<int>(silent * 2.0) % 2, 0)}), silent += 0.5;   // under a touch that is never still
    std::printf("jd990: rests %.0f s after the sound\n", silent);
    CHECK(rig.cell.rests());
    rig.play(0.2, {message(0xD0, 33, 0), message(0xB0, 1, 9)});
    CHECK(rig.cell.rests());
    const auto nothing = rig.play(0.2);
    CHECK(std::all_of(nothing.first.begin(), nothing.first.end(), [](float x) { return x == 0.0f; }));
    rig.set("a.fine", 60), rig.settle();   // an edit at rest lands too
    CHECK(rig.same("an edit at rest"));
    if (waves) {
        const double woken = level(rig.play(0.3, {message(0x90, 60, 100)}).first);
        std::printf("jd990: woken by a key, %.1f dBFS\n", woken);
        CHECK(woken > -55.0);   // its cutoff is down at 37
    }
}

/// @brief At 48 kHz it is in tune as well.
void otherRate()
{
    Rig rig(48000.0);
    if (!rig.cell.waves()) return;
    plain(rig);
    const Sound s = rig.play(1.0, {message(0x90, 69, 100)}).first;
    CHECK(std::fabs(pitchNear(s, 440.0, rig.rate)) < 5.0 && level(s) > -50.0);
}

/// @brief Every program: it loads, whole; and those whose waves are here are heard.
void programsOf(int part, int parts, std::atomic<int>& heardCount, std::atomic<int>& due)
{
    Rig rig;
    for (int p = part; p < patches; p += parts) {
        rig.set("program", static_cast<float>(p));
        rig.settle();
        CHECK(rig.same("a program"));
        std::vector<cell::MidiEvent> on, off;
        for (const int key : {48, 60, 64, 67}) on.push_back(message(0x90, key, 100)), off.push_back(message(0x80, key, 0));
        const auto s = rig.play(0.7, on);
        CHECK(finite(s.first) && finite(s.second));
        const Record& r = rig.cell.patch(p);
        bool here = false;
        for (int t = 0; t < tones; ++t) {
            const std::size_t base = static_cast<std::size_t>(commonSize + t * toneSize);
            here = here || ((r[24] >> t & 1) && r[base + 1] * 128 + r[base + 2] < rig.cell.waves());
        }
        const bool sounds = std::max(level(s.first), level(s.second)) > -60.0;
        due += here, heardCount += sounds;
        if (here && !sounds) std::printf("  program %d %s: %.0f dBFS\n", p, rig.text("program").c_str(), level(s.first));
        off.push_back(message(0xB0, 120, 0));
        rig.play(0.1, off);
    }
}

void presetFile()
{
    cell::Descriptor d{};
    describe(d);
    std::ifstream in("../src/POLY/JD990/presets.txt");
    int count = 0;
    for (std::string l; std::getline(in, l);) {
        if (l.empty() || l[0] == '#') continue;
        if (l.rfind("preset ", 0) == 0) {
            ++count;
            CHECK(l.size() < 7 + 24);
            continue;
        }
        std::istringstream f(l);
        std::string id;
        float x = 0.0f;
        CHECK(static_cast<bool>(f >> id >> x));
        const cell::ParamInfo* p = nullptr;
        for (std::uint32_t i = 0; i < d.paramCount; ++i)
            if (id == d.params[i].id) p = &d.params[i];
        if (!p) std::printf("  a preset names %s\n", id.c_str());
        CHECK(p && x >= p->min && x <= p->max);
    }
    CHECK(count >= patches);
    std::printf("jd990: %d presets\n", count);
}

/// @brief The program itself, sent no sound at all: what is asked of it lands, and is told.
void unheard()
{
    CellHost host("jd990", "./jd990_test", 0);
    const auto by = [](double seconds, const std::function<bool()>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (!done() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return done();
    };
    CHECK(by(20.0, [&] { return host.live(); }));
    const int program = host.paramIndex("program"), wave = host.paramIndex("a.wave"), last = host.paramIndex("d.c2.by4");
    CHECK(last > 192);
    const auto stands = [&](int i) { float v = -9.0f; host.stands(0, i, v); return static_cast<int>(v); };
    CHECK(by(3.0, [&] { return stands(wave) == 22; }));
    host.setParam(0, program, 191.0f);
    CHECK(by(3.0, [&] { return stands(wave) == 98; }));
    host.setParam(0, last, 77.0f);
    CHECK(by(3.0, [&] { return stands(last) == 77; }));
    // and its meters are told: how many waves are here, and that nothing is on its way any more
    CHECK(by(3.0, [&] { float m[cell::maxMeters]{}; return host.takeMeters(0, m, cell::maxMeters) == meterCount && m[mWaves] >= 100.0f && m[mBusy] < 0.5f; }));
}

}  // namespace

int main(int argc, char** argv)
{
    const std::string part = argc > 1 ? argv[1] : "";
    const auto begun = std::chrono::steady_clock::now();
    const unsigned cores = std::clamp(std::thread::hardware_concurrency(), 2u, 8u);
    const auto spread = [&](auto&& work) {
        std::vector<std::thread> threads;
        for (unsigned t = 0; t < cores; ++t) threads.emplace_back([&, t] { work(static_cast<int>(t), static_cast<int>(cores)); });
        for (std::thread& t : threads) t.join();
    };
    if (part.empty() || part == "controls") {
        std::atomic<int> tested{0};
        spread([&](int t, int all) { controlsOf(t, all, tested); });
        std::printf("jd990: %d settings of %d values read back from the firmware\n", tested.load(), patchCount);
    }
    if (part.empty() || part == "programs") {
        std::atomic<int> heardCount{0}, due{0};
        spread([&](int t, int all) { programsOf(t, all, heardCount, due); });
        std::printf("jd990: %d programs sound; %d have waves that are here\n", heardCount.load(), due.load());
        CHECK(heardCount >= due * 9 / 10);
    }
    if (part.empty() || part == "sound") {
        std::thread a(sound), b(otherRate), c(texts), e(unheard);
        a.join(), b.join(), c.join(), e.join();
        presetFile();
    }
    std::printf("jd990: %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
    if (failures) std::printf("%d FAILED\n", failures.load());
    else std::printf("all jd990 tests passed\n");
    return failures ? 1 : 0;
}
