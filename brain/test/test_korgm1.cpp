// The Korg M1, with its OS and waves in it (built only when the ROMs are there: cells/korgm1/rom/README.md). The
// cell's class is driven directly: every value of the program set, to its ends and to random ones, and read back from
// the OS's own memory; programs and what follows them; then the sound - every program, in tune, by channel, edited
// under a held note, resting, another rate, a NaN.
#define main korgm1Main
#include "../cells/korgm1/main.cpp"
#undef main

#include "CELLS/CellHost.hpp"

#include <atomic>
#include <chrono>
#include <fstream>
#include <functional>
#include <limits>
#include <random>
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

cell::MidiEvent message(int status, int a, int b, unsigned int frame = 0)
{
    cell::MidiEvent e{};
    e.frame = frame;
    e.bytes[0] = static_cast<std::uint8_t>(status), e.bytes[1] = static_cast<std::uint8_t>(a), e.bytes[2] = static_cast<std::uint8_t>(b);
    return e;
}

struct Rig {
    KorgM1 cell;
    cell::Descriptor d{};
    std::vector<float> values;
    std::array<float, meterCount> meters{};
    double rate;
    explicit Rig(double sampleRate = 48000.0) : rate(sampleRate)
    {
        describe(d);
        CHECK(static_cast<int>(d.paramCount) == valueCount);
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
    std::string text(const std::string& id) const
    {
        char t[cell::textSize] = "";
        const int i = index(id);
        cell.paramText(i, values[static_cast<std::size_t>(i)], t, sizeof t);
        return t;
    }
    /// @brief Until the OS has it all; how long that was.
    double settle(double most = 20.0)
    {
        double t = 0.0;
        for (; cell.idle() && t < most; t += 0.003) {}
        CHECK(t < most);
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
    float wide = 0.0f;
};
double level(const Sound& s, double from = 0.0)
{
    double e = 0.0;
    std::size_t n = 0;
    for (std::size_t i = static_cast<std::size_t>(from * static_cast<double>(s.size())); i < s.size(); ++i, ++n) e += static_cast<double>(s[i]) * static_cast<double>(s[i]);
    return 10.0 * std::log10(e / static_cast<double>(std::max<std::size_t>(n, 1)) + 1e-20);
}
bool finite(const Sound& s) { return std::all_of(s.begin(), s.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 8.0f; }); }
double at(const Sound& s, double hz, double rate)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * static_cast<double>(i) / static_cast<double>(s.size())), a = 2.0 * M_PI * hz * static_cast<double>(i) / rate;
        re += w * static_cast<double>(s[i]) * std::cos(a), im += w * static_cast<double>(s[i]) * std::sin(a);
    }
    return std::hypot(re, im);
}
double pitchNear(const Sound& s, double hz, double rate)
{
    double best = hz, most = 0.0;
    for (double c = -100.0; c <= 100.0; c += 2.0)
        if (const double f = hz * std::pow(2.0, c / 1200.0), x = at(s, f, rate); x > most) most = x, best = f;
    return best;
}
const char* idOf(const Rig& r, int place) { return r.d.params[programFirst + place].id; }

/// @brief The program is as it is wanted, wherever the mode has a page for it.
bool arrived(const Rig& r, const char* when)
{
    bool all = true;
    const Record is = r.cell.now(), want = r.cell.target();
    for (int i = 0; i < programCount; ++i) {
        const Place& p = places[static_cast<std::size_t>(i)];
        if (pageIn(want[10], p.page) < 0 || KorgM1::read(is, p) == KorgM1::read(want, p)) continue;
        std::printf("  %s: %s is %d, not %d\n", when, idOf(r, i), KorgM1::read(is, p), KorgM1::read(want, p));
        all = false;
    }
    return all;
}

void values()
{
    CHECK(commonCount * 1 + voices * voiceCount == programCount);
    Rig r;
    r.settle();
    CHECK(r.cell.now() == r.cell.factory(startProgram));
    CHECK(r.text("program") == "Piano" && r.text("a.wave") == "Piano");
    std::vector<std::string> ids;
    for (std::uint32_t i = 0; i < r.d.paramCount; ++i) ids.push_back(r.d.params[i].id);
    std::sort(ids.begin(), ids.end());
    CHECK(std::adjacent_find(ids.begin(), ids.end()) == ids.end());
    // each to both ends and one between, alone, on a program with two oscillators
    r.set("program", 0.0f);
    r.settle();
    const Record own = r.cell.factory(0);
    CHECK(r.cell.now() == own);
    int tested = 0;
    double slowest = 0.0;
    for (int i = 0; i < programCount; ++i) {
        const Place& p = places[static_cast<std::size_t>(i)];
        if (isSlot(*p.control)) continue;
        for (const int x : {0, static_cast<int>(p.control->most), p.control->most / 2}) {
            r.set(programFirst + i, static_cast<float>(x));
            slowest = std::max(slowest, r.settle());
            CHECK(KorgM1::read(r.cell.now(), p) == x);
            CHECK(arrived(r, idOf(r, i)));
            ++tested;
        }
        r.set(programFirst + i, -1.0f);
        r.settle();
        CHECK(arrived(r, idOf(r, i)));
        for (const Place& q : places) CHECK(KorgM1::read(r.cell.now(), q) == KorgM1::read(own, q));   // let go: as it was
    }
    std::printf("korgm1: %d settings of %d values read back; one takes up to %.0f ms\n", tested, programCount, slowest * 1000.0);
    CHECK(r.cell.refused() == 0);
}

void effectsOf(int part, int parts)
{
    Rig r;
    std::mt19937 dice(static_cast<unsigned>(part));
    for (int e = 0; e < 2; ++e) {
        const std::string fx = e ? "fx2." : "fx1.";
        for (int t = part; t < effects; t += parts) {
            r.set(fx + "type", static_cast<float>(t));
            r.settle();
            CHECK(arrived(r, effectNames[t]));
            for (const char* id : {"1", "2", "3", "4", "5", "6", "7", "mix"}) {
                const int i = r.index(fx + id);
                const Place& p = places[static_cast<std::size_t>(i - programFirst)];
                const Slot* s = slotOf(*p.control, t);
                if (!s) {
                    CHECK(r.text(fx + id) == "-");
                    continue;
                }
                if (t != r.cell.factory(startProgram)[static_cast<std::size_t>(38 + e)]) CHECK(KorgM1::read(r.cell.now(), p) == s->start);   // as the OS itself starts it
                for (const int x : {0, static_cast<int>(s->most), static_cast<int>(dice() % static_cast<unsigned>(s->most + 1))}) {
                    r.set(i, static_cast<float>(x));
                    r.settle();
                    CHECK(KorgM1::read(r.cell.now(), p) == x);
                    CHECK(!r.text(fx + id).empty());
                }
            }
            CHECK(arrived(r, effectNames[t]));
            for (const char* id : {"type", "1", "2", "3", "4", "5", "6", "7", "mix"}) r.set(fx + id, -1.0f);
            r.settle();
            CHECK(arrived(r, "effects let go"));
        }
    }
    // everything at once, any which way, from any program
    for (int round = 0; round < 6; ++round) {
        r.set("program", static_cast<float>(dice() % programs));
        for (int i = 0; i < programCount; ++i) {
            const int most = places[static_cast<std::size_t>(i)].control->most;
            r.values[static_cast<std::size_t>(programFirst + i)] = dice() % 3 == 0 ? -1.0f : static_cast<float>(dice() % static_cast<unsigned>(most + 1));
        }
        r.give();
        r.settle(30.0);
        CHECK(arrived(r, "at random"));
        for (int i = 0; i < programCount; ++i) r.values[static_cast<std::size_t>(programFirst + i)] = -1.0f;
        r.give();
        r.settle(30.0);
        CHECK(arrived(r, "let go"));
    }
    // two the OS does not have together: the one that was chosen stays, and the other comes back
    r.set("fx1.type", 11.0f), r.set("fx2.type", 24.0f);
    r.settle();
    CHECK(arrived(r, "clash") && r.cell.now()[38] == 11 && r.cell.now()[39] == noEffect && r.text("fx2.type") == "NOT WITH THE OTHER" && r.text("fx2.1") == "-");
    r.set("fx1.type", 0.0f);
    r.settle();
    CHECK(arrived(r, "clash") && r.cell.now()[38] == 0 && r.cell.now()[39] == 24 && r.text("fx2.type") == "ROTARY SP");
    CHECK(r.cell.refused() == 0);
}

void programsOf(int part, int parts)
{
    Rig r;
    for (int p = part; p < programs; p += parts) {
        r.set("program", static_cast<float>(p));
        const double took = r.settle();
        CHECK(took < 0.6);
        CHECK(r.cell.now() == r.cell.factory(p));
        const bool kit = r.cell.now()[10] == drums;
        const Sound s = r.play(1.2, {message(0x90, 60, 110), message(0x90, kit ? 38 : 64, 110)});
        CHECK(finite(s));
        const double db = level(s);
        if (db < -50.0) std::printf("  %s: %.1f dBFS\n", r.cell.name(p).c_str(), db);
        CHECK((db > -50.0 || p == 98) && db < -3.0);   // Wait...... starts late
        if (p == 98) CHECK(level(r.play(6.0)) > -50.0);
        CHECK(r.meters[mVoices] >= 1.0f && r.meters[mOut] > 0.0f);
        r.play(0.1, {message(0xB0, 123, 0)});
    }
}

void sound()
{
    Rig r;
    for (const char* off : {"fx1.on", "fx2.on"}) r.set(off, 0.0f);
    r.settle();
    for (const int key : {48, 69, 81}) {
        const double hz = 440.0 * std::pow(2.0, (key - 69) / 12.0);
        r.play(0.15, {message(0x90, key, 100)});
        const Sound s = r.play(0.5);
        const double off = 1200.0 * std::log2(pitchNear(s, hz, r.rate) / hz);
        std::printf("korgm1: key %d %+.0f cents, %.1f dBFS\n", key, off, level(s));
        CHECK(std::fabs(off) < 12.0);
        r.play(1.0, {message(0x80, key, 0)});
    }
    // OCTAVE: each up is one; VOICES: two keys are two, or one
    for (int o = 0; o < 3; ++o) {
        r.set("a.octave", static_cast<float>(o));
        r.settle();
        r.play(0.15, {message(0x90, 69, 100)});
        const Sound s = r.play(0.5);
        double low = 0.0;   // the lowest of its octaves that sounds
        for (const double hz : {880.0, 440.0, 220.0, 110.0})
            if (20.0 * std::log10(at(s, hz, r.rate) / at(s, 440.0 * (o == 2 ? 2.0 : 1.0), r.rate)) > -20.0) low = hz;
        std::printf("korgm1: key 69 at %s sounds from %.0f Hz\n", r.text("a.octave").c_str(), low);
        CHECK(low == 220.0 * std::pow(2.0, o));
        r.play(1.0, {message(0x80, 69, 0)});
    }
    r.set("a.octave", -1.0f);
    for (int mono = 0; mono < 2; ++mono) {
        r.set("poly", static_cast<float>(mono));
        r.settle();
        r.play(0.3, {message(0x90, 60, 100), message(0x90, 64, 100)});
        const Sound s = r.play(0.5);
        const double other = 20.0 * std::log10(at(s, 261.63, r.rate) / at(s, 329.63, r.rate));
        std::printf("korgm1: two keys, %s: the first at %.0f dB of the second\n", r.text("poly").c_str(), other);
        CHECK(r.text("poly") == (mono ? "MONO" : "POLY") && (mono ? other < -25.0 : other > -20.0));
        r.play(1.0, {message(0x80, 60, 0), message(0x80, 64, 0)});
    }
    r.set("poly", -1.0f);
    // bent up: its two semitones
    r.set("bend", 1.0f);
    r.play(0.15, {message(0x90, 69, 100)});
    const double up = 1200.0 * std::log2(pitchNear(r.play(0.4), 440.0 * std::pow(2.0, 2.0 / 12.0), r.rate) / 440.0);
    std::printf("korgm1: bent %+.0f cents\n", up);
    CHECK(up > 150.0 && up < 250.0);
    r.set("bend", 0.0f);
    r.play(1.0, {message(0x80, 69, 0)});
    // a held note is edited while it sounds: no gap, and darker
    r.set("a.wave", 90.0f);   // saw
    r.set("a.cutoff", 99.0f), r.set("a.env", 0.0f);
    r.set("a.ae.sl", 99.0f), r.set("a.ae.bp", 99.0f);
    r.settle();
    r.play(0.3, {message(0x90, 48, 110)});
    const auto bright = [](const Sound& s) {
        double e = 0.0, d = 0.0;
        for (std::size_t i = 1; i < s.size(); ++i) e += static_cast<double>(s[i]) * static_cast<double>(s[i]), d += std::pow(static_cast<double>(s[i] - s[i - 1]), 2.0);
        return 10.0 * std::log10(d / (e + 1e-20));
    };
    const Sound open = r.play(0.3);
    r.set("a.cutoff", 20.0f);
    double quietest = 0.0;
    for (int i = 0; i < 30; ++i) quietest = std::min(quietest, level(r.play(0.01)));
    const Sound shut = r.play(0.3);
    std::printf("korgm1: cutoff 99 to 20: brightness %.1f to %.1f dB, level %.1f to %.1f, never under %.1f\n", bright(open), bright(shut), level(open), level(shut), quietest);
    CHECK(bright(shut) < bright(open) - 6.0 && quietest > -60.0);
    r.play(1.5, {message(0x80, 48, 0)});
    // by channel
    r.set("channel", 3.0f);
    CHECK(level(r.play(0.4, {message(0x90, 60, 110)})) < -80.0);
    CHECK(level(r.play(0.4, {message(0x92, 60, 110)})) > -50.0);
    r.play(0.1, {message(0x82, 60, 0)});
    r.set("channel", 0.0f);
    // the button; nothing hangs; it rests, and wakes
    r.set("hit", 1.0f);
    CHECK(level(r.play(0.4)) > -50.0);
    r.set("hit", 0.0f);
    double silent = 0.0;
    for (; !r.cell.rests() && silent < 20.0; silent += 0.1) r.play(0.1);
    std::printf("korgm1: rests %.1f s after the key\n", silent);
    CHECK(r.cell.rests());
    CHECK(level(r.play(0.2)) < -190.0);
    // a keyboard whose touch is never still neither keeps it awake nor wakes it, and what it was turned to is not lost
    r.play(0.3, {message(0x90, 60, 100)}), r.play(0.1, {message(0x80, 60, 0)});
    double jitter = 0.0;
    for (; !r.cell.rests() && jitter < 20.0; jitter += 0.05) r.play(0.05, {message(0xD0, 31 + static_cast<int>(jitter * 20.0) % 2, 0)});
    CHECK(r.cell.rests());
    r.play(0.1, {message(0xD0, 32, 0), message(0xB0, 1, 77), message(0x80, 60, 0), message(0xE0, 0, 64)});
    CHECK(r.cell.rests());
    r.set("a.cutoff", 80.0f);   // edited while it rests
    r.play(0.3);
    CHECK(arrived(r, "resting"));
    CHECK(level(r.play(0.4, {message(0x90, 60, 110)})) > -50.0);
    // what is no number is not taken, and reset lets every key go
    r.set("level", std::numeric_limits<float>::quiet_NaN());
    CHECK(finite(r.play(0.1)));
    r.cell.reset();
    r.play(3.0);
    CHECK(level(r.play(0.2)) < -70.0);
}

/// @brief Every program comes to rest, with its effects on: fresh, and after a key.
void restingOf(int part, int parts)
{
    Rig r;
    for (int p = part; p < programs; p += parts) {
        r.set("program", static_cast<float>(p));
        r.settle();
        for (const bool key : {false, true}) {
            if (key) r.play(0.3, {message(0x90, 60, 100)}), r.play(0.1, {message(0x80, 60, 0)});
            double t = 0.0;
            for (; !r.cell.rests() && t < 40.0; t += 0.1) r.play(0.1);
            if (t > 15.0) std::printf("korgm1: %s rests after %.1f s%s\n", r.cell.name(p).c_str(), t, key ? ", played" : "");
            CHECK(t < 40.0);
        }
    }
}

void rates()
{
    Rig r(44100.0);
    for (const char* off : {"fx1.on", "fx2.on"}) r.set(off, 0.0f);
    r.settle();
    r.play(0.15, {message(0x90, 69, 100)});
    const double off = 1200.0 * std::log2(pitchNear(r.play(0.5), 440.0, r.rate) / 440.0);
    std::printf("korgm1: at 44.1 kHz %+.0f cents\n", off);
    CHECK(std::fabs(off) < 12.0);
}

/// @brief The program itself, sent no sound at all: what is asked of it lands, and is told.
void unheard()
{
    CellHost host("korgm1", "./korgm1_test", 0);
    const auto by = [](double seconds, const std::function<bool()>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (!done() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return done();
    };
    CHECK(by(20.0, [&] { return host.live(); }));
    const int program = host.paramIndex("program"), wave = host.paramIndex("a.wave"), type = host.paramIndex("fx1.type"), first = host.paramIndex("fx1.1");
    const auto stands = [&](int i) { float v = -9.0f; host.stands(0, i, v); return static_cast<int>(v); };
    CHECK(by(3.0, [&] { return stands(wave) == 0; }));
    host.setParam(0, program, 25.0f);   // Kalimba
    CHECK(by(3.0, [&] { return stands(wave) == 23; }));
    host.setParam(0, type, 9.0f);       // a stereo delay: its time is as the OS starts it
    CHECK(by(3.0, [&] { return stands(first) == slotTable[9][0].start; }));
    CHECK(by(3.0, [&] { float x[cell::maxMeters]{}; return host.takeMeters(0, x, cell::maxMeters) == meterCount && x[mBusy] < 0.5f; }));
}

}  // namespace

int main(int argc, char**)
{
    const auto begun = std::chrono::steady_clock::now();
    const bool quick = argc > 1;
    std::vector<std::function<void()>> work{values, sound, rates};
    const int parts = quick ? 1 : 6;
    for (int p = 0; p < parts; ++p) work.push_back([p, parts] { effectsOf(p, parts); });
    for (int p = 0; p < 4; ++p) work.push_back([p] { programsOf(p, 4); });
    for (int p = 0; p < 8; ++p) work.push_back([p] { restingOf(p, 8); });
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> hands;
    for (unsigned int i = 0; i < std::clamp(std::thread::hardware_concurrency() / 2u, 2u, 8u); ++i)
        hands.emplace_back([&] {
            for (std::size_t w; (w = next++) < work.size();) work[w]();
        });
    for (auto& h : hands) h.join();
    unheard();
    std::printf("korgm1: %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
    if (failures) std::printf("%d korgm1 checks failed\n", failures.load());
    else std::printf("all korgm1 tests passed\n");
    return failures ? 1 : 0;
}
