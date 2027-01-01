// The PPG Wave, with its own software in it (built only when the ROMs are there: src/POLY/PPG/rom/README.md). The
// cell's class is driven directly: the instrument boots, makes its wavetables, has every value where its panel would
// put it; then the sound - every program, in tune, by mode, touch and velocity, edited under a held note, resting,
// another rate, a NaN.
#define main ppgMain
#include "POLY/PPG/main.cpp"
#undef main

#include "CELLS/CellHost.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <limits>
#include <set>
#include <string>
#include <thread>
#include <vector>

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

cell::MidiEvent message(int status, int a, int b, unsigned int frame = 0)
{
    cell::MidiEvent e{};
    e.frame = frame;
    e.bytes[0] = static_cast<std::uint8_t>(status), e.bytes[1] = static_cast<std::uint8_t>(a), e.bytes[2] = static_cast<std::uint8_t>(b);
    return e;
}

struct Rig {
    std::unique_ptr<PpgWave> room = std::make_unique<PpgWave>();
    PpgWave& cell = *room;
    cell::Descriptor d{};
    std::vector<float> values;
    std::array<float, meterCount> meters{};
    double rate;
    float wide = 0.0f;
    explicit Rig(double sampleRate = 48000.0) : rate(sampleRate)
    {
        describe(d);
        CHECK(static_cast<int>(d.paramCount) == valueCount && static_cast<int>(d.meterCount) == meterCount);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values.push_back(d.params[i].def);
        cell.prepare(static_cast<float>(rate));
        give();
    }
    void give() { cell.setParams(values.data(), valueCount); }
    int index(const std::string& id) const
    {
        for (std::uint32_t i = 0; i < d.paramCount; ++i)
            if (id == d.params[i].id) return static_cast<int>(i);
        std::printf("  no value %s\n", id.c_str());
        CHECK(false);
        return 0;
    }
    void set(int i, float x) { values[static_cast<std::size_t>(i)] = x, give(); }
    void set(const std::string& id, float x) { set(index(id), x); }
    /// @brief Another program, nothing changed on it; until its waves are there.
    void program(int p)
    {
        for (int i = programFirst; i < lateFirst; ++i) values[static_cast<std::size_t>(i)] = -1.0f;
        set("program", static_cast<float>(p));
        settle();
    }
    double settle()
    {
        double t = 0.0;
        do play(0.005), t += 0.005;
        while (cell.working() && t < 2.0);
        CHECK(t < 0.25);
        return t;
    }
    std::string text(const std::string& id) const
    {
        char t[cell::textSize] = "";
        const int i = index(id);
        cell.paramText(i, values[static_cast<std::size_t>(i)], t, sizeof t);
        return t;
    }
    Sound play(double seconds, std::vector<cell::MidiEvent> midi = {})
    {
        Sound s;
        std::array<std::array<float, frames>, 2> out{}, in{};
        while (static_cast<double>(s.size()) < seconds * rate) {
            cell::Io io{};
            io.frames = frames;
            for (std::size_t c = 0; c < 2; ++c) io.in[c] = in[c].data(), io.out[c] = out[c].data();
            io.midi = midi.data(), io.midiCount = static_cast<std::uint32_t>(midi.size());
            cell.process(io);
            midi.clear();
            for (unsigned int i = 0; i < frames; ++i) s.push_back(0.5f * (out[0][i] + out[1][i])), wide = std::max(wide, std::fabs(out[0][i] - out[1][i]));
        }
        cell.readMeters(meters.data(), meterCount);
        return s;
    }
    void off(int key, double seconds = 0.5) { play(seconds, {message(0x80, key, 0)}); }
};
double level(const Sound& s)
{
    double e = 0.0;
    for (const float x : s) e += static_cast<double>(x) * static_cast<double>(x);
    return 10.0 * std::log10(e / static_cast<double>(std::max<std::size_t>(s.size(), 1)) + 1e-20);
}
double bright(const Sound& s)
{
    double e = 1e-20, d = 0.0;
    for (std::size_t i = 1; i < s.size(); ++i) e += static_cast<double>(s[i]) * static_cast<double>(s[i]), d += std::pow(static_cast<double>(s[i] - s[i - 1]), 2.0);
    return 10.0 * std::log10(d / e + 1e-20);
}
bool finite(const Sound& s) { return std::all_of(s.begin(), s.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 4.0f; }); }
double at(const Sound& s, double hz, double rate)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * static_cast<double>(i) / static_cast<double>(s.size())), a = 2.0 * M_PI * hz * static_cast<double>(i) / rate;
        re += w * static_cast<double>(s[i]) * std::cos(a), im += w * static_cast<double>(s[i]) * std::sin(a);
    }
    return std::hypot(re, im);
}
double centsOf(const Sound& s, double hz, double rate)
{
    double best = 0.0, most = 0.0;
    for (double c = -100.0; c <= 100.0; c += 2.0)
        if (const double x = at(s, hz * std::exp2(c / 1200.0), rate); x > most) most = x, best = c;
    return best;
}

/// @brief One voice, one oscillator, a pulse, nothing that moves it: to measure by.
void plain(Rig& r)
{
    r.program(61);
    for (const auto& [id, x] : std::initializer_list<std::pair<const char*, float>>{
             {"detu", 0}, {"sw", 3}, {"wave.osc", 61}, {"env1.waves", 0}, {"kw", 0}, {"uw", 0}, {"mw", 0}, {"mf", 0}, {"ml", 0}, {"mo", 0}, {"ms", 0}, {"eo", 0}, {"es", 0}, {"tw", 0}, {"tf", 0}, {"tl", 0}, {"tm", 0}, {"vf", 0}, {"vl", 0}, {"wheel", 0},
             {"cutoff", 63}, {"emphasis", 0}, {"env1.vcf", 0}, {"kf", 3}, {"kl", 4}, {"env2.a", 0}, {"env2.d", 31}, {"env2.s", 63}, {"env2.r", 0}, {"env2.vca", 31}, {"bd", 1}, {"bi", 1}, {"keys", 0}, {"spread", 0}})
        r.values[static_cast<std::size_t>(r.index(id))] = x;
    for (int k = 1; k <= 8; ++k) r.values[static_cast<std::size_t>(r.index("semi" + std::to_string(k)))] = 24.0f;
    r.give();
    r.settle();
}

void values()
{
    Rig r;
    std::set<std::string> ids;
    for (std::uint32_t i = 0; i < r.d.paramCount; ++i) CHECK(ids.insert(r.d.params[i].id).second);
    // a program packed and read again is itself, and each value is in bits of its own
    for (int p = 0; p < soundCount; ++p) {
        Record again = r.cell.sound(p);
        for (int i = 0; i < fieldCount; ++i) write(again, i, read(r.cell.sound(p), i));
        CHECK(again == r.cell.sound(p));
    }
    for (int i = 0; i < fieldCount; ++i) {
        Record x = r.cell.sound(0);
        for (const int v : {0, static_cast<int>(fields[static_cast<std::size_t>(i)].most)}) {
            write(x, i, v);
            CHECK(read(x, i) == v);
            for (int k = 0; k < fieldCount; ++k)
                CHECK(k == i || read(x, k) == read(r.cell.sound(0), k));
        }
    }
    // every value, to both ends and between: in the software's own sound, and back when it is let go
    const auto live = [&](int i) {
        const Field& f = fields[static_cast<std::size_t>(i)];
        const int x = r.cell.machine().memory[f.at];
        return f.most == 1 ? x >> f.shift & 1 : x / f.times;
    };
    r.program(0);
    for (int i = 0; i < fieldCount; ++i) {
        const int own = live(i), most = fields[static_cast<std::size_t>(i)].most;
        CHECK(own == read(r.cell.sound(0), i));
        for (const int x : {0, most, most / 2}) {
            r.set(programFirst + i, static_cast<float>(x));
            r.settle();
            const bool upper = i == tableField && x == 30;
            CHECK(upper || live(i) == x);
            CHECK(!r.text(fields[static_cast<std::size_t>(i)].id).empty());
            for (int k = 0; k < fieldCount; ++k)
                if (k != i && live(k) != read(r.cell.sound(0), k)) {
                    std::printf("  %s=%d moves %s\n", fields[static_cast<std::size_t>(i)].id, x, fields[static_cast<std::size_t>(k)].id);
                    CHECK(false);
                }
        }
        r.set(programFirst + i, -1.0f);
        r.settle();
        CHECK(live(i) == own);
    }
    CHECK(r.cell.machine().refused() == 0);
}

void tables()
{
    Rig r;
    Board& b = r.cell.machine();
    std::set<std::vector<float>> seen;
    double slowest = 0.0;
    const auto wave = [&](int place) {
        std::vector<float> w;
        for (int i = 0; i < 128; ++i) w.push_back(b.sample(0, place, i));
        return w;
    };
    const auto upper = wave(64 + 20);
    CHECK(*std::max_element(upper.begin(), upper.end()) > 0.1f);   // the upper waves are there from the start
    for (int t = 0; t < 32; ++t) {   // 28 and 29 are made otherwise
        r.set("table", static_cast<float>(t));
        slowest = std::max(slowest, r.settle());
        if (t == 30 || t == 31) continue;   // the upper waves, samples
        for (int w = 0; w < 64; ++w) {
            const auto x = wave(w);
            CHECK(*std::max_element(x.begin(), x.end()) > 0.05f);
            float odd = 0.0f;   // the second half is the first, turned round
            for (std::size_t i = 0; i < 64; ++i) odd = std::max(odd, std::fabs(x[i] + x[127 - i]));
            CHECK(w >= 60 || t > 27 || odd < 17.0f / 2048.0f);   // in steps of eight bits
        }
        seen.insert(wave(0)), seen.insert(wave(30));
        CHECK(wave(64 + 20) == upper);
    }
    std::printf("ppg: 30 tables, %zu waves of 60 unlike; one takes up to %.0f ms\n", seen.size(), slowest * 1000.0);
    CHECK(seen.size() > 40);
}

void programsOf(int part, int parts)
{
    Rig r;
    for (int p = part; p < soundCount; p += parts) {
        r.program(p);
        if (read(r.cell.sound(p), r.index("tl") - programFirst)) r.play(0.05, {message(0xD0, 127, 0)});
        Sound s = r.play(2.0, {message(0x90, 48, 110), message(0x90, 60, 110)});
        CHECK(finite(s));
        const bool empty = p >= 87 && p < 99;   // what the unit was left with there is no sound; 72 is as quiet in Waldorf's
        double db = level(s);
        for (int more = 0; !empty && db < -45.0 && more < 3; ++more) db = level(r.play(2.0));
        if (!empty && (db < (p == 72 ? -62.0 : -50.0) || db > -12.0)) std::printf("  program %d: %.1f dBFS\n", p, db);
        CHECK(empty || (db > (p == 72 ? -62.0 : -50.0) && db < -12.0));
        r.play(0.05, {message(0x80, 48, 0), message(0x80, 60, 0), message(0xD0, 0, 0)});
        double t = 0.0;
        for (; !r.cell.rests() && t < 40.0; t += 0.1) r.play(0.1);
        CHECK(t < 40.0);
    }
    CHECK(r.cell.machine().refused() == 0);
}

void sound()
{
    Rig r;
    plain(r);
    // in tune over its keys, and one oscillator's pulse at its octave
    for (const int key : {36, 57, 69, 81, 93}) {
        const double hz = 440.0 * std::exp2((key - 69) / 12.0);
        r.play(0.1, {message(0x90, key, 127)});
        const Sound s = r.play(0.5);
        const double off = centsOf(s, hz, r.rate);
        std::printf("ppg: key %d %+.0f cents, %.1f dBFS\n", key, off, level(s));
        CHECK(std::fabs(off) < 14.0 && level(s) > -40.0 && level(s) < -10.0);
        r.off(key);
        CHECK(level(r.play(0.1)) < -90.0);
    }
    // under what its software takes: an octave up
    r.play(0.1, {message(0x90, 16, 127)});
    CHECK(std::fabs(centsOf(r.play(0.6), 440.0 * std::exp2((28 - 69) / 12.0), r.rate)) < 20.0);
    r.off(16);
    r.set("octave", -1.0f);
    r.play(0.1, {message(0x90, 69, 127)});
    CHECK(std::fabs(centsOf(r.play(0.4), 220.0, r.rate)) < 14.0);
    r.set("octave", 0.0f);   // moved under a held key, which is let go all the same
    r.off(69);
    CHECK(level(r.play(0.1)) < -90.0);
    // what is brighter, louder, higher
    const auto one = [&](std::vector<std::pair<const char*, float>> sets, int velocity = 127, std::vector<cell::MidiEvent> more = {}) {
        for (const auto& [id, x] : sets) r.values[static_cast<std::size_t>(r.index(id))] = x;
        r.give();
        r.play(0.05, more);
        r.play(0.3, {message(0x90, 57, velocity)});
        const Sound s = r.play(0.3);
        r.off(57);
        for (const auto& [id, x] : sets) r.values[static_cast<std::size_t>(r.index(id))] = r.d.params[r.index(id)].def;
        plain(r);
        return s;
    };
    const Sound open = one({});
    const Sound shut = one({{"cutoff", 24.0f}}), rings = one({{"cutoff", 24.0f}, {"emphasis", 14.0f}});
    std::printf("ppg: filter open %.1f dB bright, shut %.1f, with emphasis %.1f\n", bright(open), bright(shut), bright(rings));
    CHECK(bright(shut) < bright(open) - 8.0 && std::fabs(bright(rings) - bright(shut)) > 1.0);
    std::printf("ppg: velocity 20 %.1f, 127 %.1f dBFS\n", level(one({{"vl", 1.0f}}, 20)), level(one({{"vl", 1.0f}}, 127)));
    CHECK(level(one({{"vl", 1.0f}}, 20)) < level(one({{"vl", 1.0f}}, 127)) - 6.0);
    CHECK(level(one({{"tl", 1.0f}})) < level(one({{"tl", 1.0f}}, 127, {message(0xD0, 127, 0)})) - 6.0);
    r.play(0.05, {message(0xD0, 0, 0)});
    CHECK(level(one({{"env2.vca", 16.0f}})) < level(open) - 3.0);
    // the bender, by MIDI and by the panel's
    for (const bool panel : {false, true}) {
        if (panel) r.set("bend", 1.0f);
        else r.play(0.01, {message(0xE0, 127, 127)});
        r.play(0.1, {message(0x90, 69, 127)});
        const Sound s = r.play(0.4);
        double best = 0.0, most = 0.0;
        for (double c = 20.0; c < 1300.0; c += 5.0)
            if (const double x = at(s, 440.0 * std::exp2(c / 1200.0), r.rate); x > most) most = x, best = c;
        std::printf("ppg: bent %+.0f cents\n", best);
        CHECK(best > 60.0);
        r.off(69);
        r.set("bend", 0.0f);
        r.play(0.05, {message(0xE0, 0, 64)});
    }
    // the keyboard's modes: how many voices a key has
    for (int mode = 0; mode < 4; ++mode) {
        r.set("keys", static_cast<float>(mode));
        r.play(0.1);
        r.play(0.3, {message(0x90, 60, 127)});
        int on = 0;
        for (int v = 0; v < voiceCount; ++v) on += r.meters[static_cast<std::size_t>(mVoice + v)] > 0.1f;
        std::printf("ppg: %s: %d\n", r.text("keys").c_str(), on);
        CHECK(on == 1 << mode);
        r.off(60, 0.6);
    }
    r.set("keys", 0.0f);
    // a held note is edited while it sounds: no gap
    r.play(0.3, {message(0x90, 57, 127)});
    double quietest = 0.0;
    for (int i = 0; i < 60; ++i) {
        r.set("cutoff", static_cast<float>(63 - i % 40));
        quietest = std::min(quietest, level(r.play(0.01)));
    }
    CHECK(quietest > -50.0);
    r.off(57);
    // the pedal holds
    r.play(0.2, {message(0xB0, 64, 127), message(0x90, 57, 127)});
    r.off(57);
    CHECK(level(r.play(0.2)) > -40.0);
    r.play(0.6, {message(0xB0, 64, 0)});   // its software ends a step of the slow decay first
    CHECK(level(r.play(0.2)) < -90.0);
    // stereo: none, and some
    r.wide = 0.0f;
    r.play(0.2, {message(0x90, 57, 127), message(0x90, 64, 127)});
    CHECK(r.wide < 1e-6f);
    r.set("spread", 1.0f);
    r.play(0.2);
    CHECK(r.wide > 0.005f);
    r.off(57), r.off(64);
    // by channel
    r.set("channel", 3.0f);
    CHECK(level(r.play(0.3, {message(0x90, 60, 110)})) < -90.0);
    CHECK(level(r.play(0.3, {message(0x92, 60, 110)})) > -40.0);
    r.play(0.3, {message(0x82, 60, 0)});
    r.set("channel", 0.0f);
    // its processor faster: as loud, in tune
    for (int s = 0; s < 3; ++s) {
        r.set("speed", static_cast<float>(s));
        r.play(0.1, {message(0x90, 69, 127)});
        CHECK(std::fabs(centsOf(r.play(0.3), 440.0, r.rate)) < 14.0);
        r.off(69);
    }
    r.set("speed", 0.0f);
    // the button; it rests, and wakes; what never stands still keeps nothing awake
    r.set("hit", 1.0f);
    CHECK(level(r.play(0.4)) > -40.0);
    r.set("hit", 0.0f);
    double silent = 0.0;
    for (; !r.cell.rests() && silent < 20.0; silent += 0.1) r.play(0.1, {message(0xD0, static_cast<int>(silent * 10.0) % 2, 0)});
    std::printf("ppg: rests %.1f s after the key\n", silent);
    CHECK(r.cell.rests() && level(r.play(0.2)) < -190.0);
    r.set("cutoff", 50.0f);   // edited while it rests
    CHECK(level(r.play(0.4, {message(0x90, 60, 110)})) > -40.0);
    // what is no number is not taken, and reset lets every key go; another program does too
    r.set("level", std::numeric_limits<float>::quiet_NaN());
    CHECK(finite(r.play(0.1)));
    r.cell.reset();
    r.play(0.5);
    CHECK(level(r.play(0.2)) < -90.0);
    plain(r);
    r.play(0.3, {message(0x90, 60, 110)});
    r.set("table", 5.0f);
    r.settle();
    r.play(0.5);
    CHECK(level(r.play(0.2)) > -40.0);   // the key held through another table sounds on
    r.off(60);
    CHECK(level(r.play(0.1)) < -90.0);
    CHECK(level(r.play(0.4, {message(0x90, 60, 110)})) > -40.0);
    CHECK(r.cell.machine().refused() == 0);
}

void rates()
{
    for (const double rate : {44100.0, 96000.0}) {
        Rig r(rate);
        plain(r);
        r.play(0.1, {message(0x90, 69, 127)});
        const double off = centsOf(r.play(0.4), 440.0, rate);
        std::printf("ppg: at %.1f kHz %+.0f cents\n", rate / 1000.0, off);
        CHECK(std::fabs(off) < 14.0);
    }
}

/// @brief A key struck in the very block its program is chosen in has that program's voices.
void atOnce()
{
    Rig r;
    r.values[static_cast<std::size_t>(r.index("program"))] = 59.0f, r.values[static_cast<std::size_t>(r.index("hit"))] = 1.0f;
    r.give();
    r.play(0.6);
    int on = 0;
    for (int v = 0; v < voiceCount; ++v) on += r.meters[static_cast<std::size_t>(mVoice + v)] > 0.1f;
    CHECK(on == 8);
}

/// @brief What the board adds that is no harmonic: a pulse, high up, where its steps would fold back: its own clock's only.
void clean()
{
    Rig r;
    plain(r);
    r.play(0.5, {message(0x90, 93, 127)});
    const Sound s = r.play(0.5);
    const double own = 1760.0 * std::exp2(centsOf(s, 1760.0, r.rate) / 1200.0);
    double most = 0.0;
    for (double k = 0.5; k < 11.0; k += 1.0)
        for (double part = -0.2; part <= 0.2; part += 0.05) most = std::max(most, at(s, own * (k + part), r.rate));
    const double under = 20.0 * std::log10(most / at(s, own, r.rate));
    std::printf("ppg: between the harmonics of %.0f Hz at most %.0f dB\n", own, under);
    CHECK(under < -30.0);
}

/// @brief The program itself, sent no sound at all: what is asked of it lands, and is told.
void unheard()
{
    CellHost host("ppg", "./ppg_test", 0);
    const auto by = [](double seconds, const std::function<bool()>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (!done() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return done();
    };
    CHECK(by(20.0, [&] { return host.live(); }));
    const auto stands = [&](const char* id) { float v = -9.0f; host.stands(0, host.paramIndex(id), v); return static_cast<int>(v); };
    CHECK(by(3.0, [&] { return stands("table") == 15; }));
    host.setParam(0, host.paramIndex("program"), 18.0f);
    CHECK(by(3.0, [&] { return stands("table") == 20 && stands("keys") == 1; }));
    CHECK(by(3.0, [&] { float x[cell::maxMeters]{}; return host.takeMeters(0, x, cell::maxMeters) == meterCount && x[mBusy] < 0.5f; }));
    float row[cell::tracePoints]{};
    CHECK(by(3.0, [&] { return host.trace(0, tTable, row, cell::tracePoints) == 16 * landscape; }));   // its table, for the panel
    CHECK(*std::max_element(std::begin(row), std::end(row)) > 0.1f);
}

}  // namespace

int main()
{
    const auto begun = std::chrono::steady_clock::now();
    std::vector<std::function<void()>> work{sound, values, tables, rates, clean, atOnce};
    for (int p = 0; p < 8; ++p) work.push_back([p] { programsOf(p, 8); });
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> hands;
    for (unsigned int i = 0; i < std::clamp(std::thread::hardware_concurrency() / 2u, 2u, 8u); ++i)
        hands.emplace_back([&] {
            for (std::size_t w; (w = next++) < work.size();) work[w]();
        });
    for (auto& h : hands) h.join();
    unheard();
    std::printf("ppg: %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
    if (failures) std::printf("%d ppg checks failed\n", failures.load());
    else std::printf("all ppg tests passed\n");
    return failures ? 1 : 0;
}
