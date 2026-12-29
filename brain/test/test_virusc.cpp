// The Access Virus C, with its firmware in it (built only when the ROM is there: src/POLY/VIRUSC/rom/README.md). The
// cell's class is driven directly: every value of the program set, to its ends and to random ones, and read back from
// the firmware's own memory; then the sound - every program, in tune, by channel, no more keys than asked for, in time
// with Twonk, edited under a held note, resting, another rate, a NaN.
#define main virusMain
#include "POLY/VIRUSC/main.cpp"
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
    VirusC cell;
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
            io.transport.beat = beat, io.transport.beatsPerFrame = tempo / 60.0 / rate, io.transport.tempo = tempo;
            beat += io.transport.beatsPerFrame * frames;
            io.midi = midi.data(), io.midiCount = static_cast<std::uint32_t>(midi.size());
            cell.process(io);
            cell.after();
            midi.clear();
            for (unsigned int i = 0; i < frames; ++i) s.push_back(0.5f * (out[0][i] + out[1][i])), wide = std::max(wide, std::fabs(out[0][i] - out[1][i]));
        }
        cell.readMeters(meters.data(), meterCount);
        return s;
    }
    float wide = 0.0f;
    double tempo = 0.0, beat = 0.0;   // Twonk's; 0: it tells none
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

/// @brief The program is as it is wanted.
bool arrived(const Rig& r, const char* when)
{
    bool all = true;
    const Record is = r.cell.now(), want = r.cell.target();
    for (const Control& c : controls) {
        if (VirusC::read(is, c) == VirusC::read(want, c)) continue;
        std::printf("  %s: %s is %d, not %d\n", when, c.id, VirusC::read(is, c), VirusC::read(want, c));
        all = false;
    }
    return all;
}
/// @brief One plain oscillator: a sine with its volume held, no filter, no effects.
void plain(Rig& r)
{
    const std::pair<const char*, float> all[] = {
        {"osc1.shape", 0}, {"osc1.wave", 0}, {"osc1.semi", 48}, {"osc1.key", 96}, {"mix.balance", 0}, {"mix.sub", 0}, {"mix.noise", 0}, {"mix.ring", 0}, {"mix.osc", 64}, {"osc3.mode", 0}, {"osc2.sync", 0},
        {"osc2.fm", 0}, {"f1.cutoff", 127}, {"f1.env", 0}, {"f1.mode", 0}, {"f1.reso", 0}, {"filter.balance", 0}, {"filter.routing", 2}, {"filter.sat", 0}, {"ae.a", 0}, {"ae.d", 127}, {"ae.s", 127}, {"ae.t", 64}, {"ae.r", 10},
        {"lfo1.osc1", 64}, {"lfo1.osc2", 64}, {"lfo1.gain", 64}, {"lfo2.pan", 64}, {"lfo2.osc", 64}, {"lfo2.cut1", 64}, {"lfo3.amount", 0}, {"lfo1.to", 0}, {"lfo2.to", 0}, {"m1.from", 0}, {"m2.from", 0}, {"m3.from", 0}, {"m4.from", 0}, {"m5.from", 0}, {"m6.from", 0},
        {"uni.voices", 0}, {"transpose", 64}, {"keymode", 0}, {"porta", 0}, {"cho.mix", 0}, {"dly.mode", 0}, {"pha.mix", 0}, {"dist.curve", 0}, {"arp.mode", 0}, {"bass", 0}, {"volume", 100}, {"pan", 64}, {"amp.vel", 64}, {"punch", 0}, {"osc1.shape.vel", 64},
        {"bend.up", 66}, {"bend.down", 62}};
    for (const auto& [id, x] : all) r.values[static_cast<std::size_t>(r.index(id))] = x;
    r.give();
    r.settle();
}

void valuesOf(int part, int parts)
{
    Rig r;
    r.settle();
    CHECK(arrived(r, "at first") && r.text("program") == "AutoBendBC");
    std::vector<std::string> ids;
    for (std::uint32_t i = 0; i < r.d.paramCount; ++i) ids.push_back(r.d.params[i].id);
    std::sort(ids.begin(), ids.end());
    CHECK(std::adjacent_find(ids.begin(), ids.end()) == ids.end());
    const Record own = r.cell.now();
    int tested = 0;
    double slowest = 0.0;
    for (int i = part; i < controlCount; i += parts) {
        const Control& c = controls[i];
        for (const int x : {0, static_cast<int>(c.most), c.most / 2}) {
            r.set(programFirst + i, static_cast<float>(x));
            slowest = std::max(slowest, r.settle());
            const bool room = c.show == Show::depth && isReverb(r.cell.now()[delayModeAt]);
            CHECK(VirusC::read(r.cell.now(), c) == (room ? std::min(x, 3) : x));
            CHECK(arrived(r, c.id));
            CHECK(!r.text(c.id).empty());
            ++tested;
        }
        r.set(programFirst + i, -1.0f);
        r.settle();
        for (const Control& q : controls)
            if (VirusC::read(r.cell.now(), q) != VirusC::read(own, q)) std::printf("  %s let go: %s is %d, not %d\n", c.id, q.id, VirusC::read(r.cell.now(), q), VirusC::read(own, q)), ++failures;
    }
    if (part == 0) std::printf("virusc: %d settings of %d values read back; one takes up to %.0f ms\n", tested * parts, controlCount, slowest * 1000.0);
    // everything at once, any which way, from any program
    std::mt19937 dice(static_cast<unsigned>(part));
    for (int round = 0; round < 3; ++round) {
        r.values[static_cast<std::size_t>(lateFirst + lProgram)] = static_cast<float>(dice() % programs);
        for (int i = 0; i < controlCount; ++i) r.values[static_cast<std::size_t>(programFirst + i)] = dice() % 3 == 0 ? -1.0f : static_cast<float>(dice() % (controls[i].most + 1u));
        r.give();
        r.settle(30.0);
        CHECK(arrived(r, "at random"));
        CHECK(finite(r.play(0.5, {message(0x90, 48, 100), message(0x90, 60, 100)})));
        r.play(0.1, {message(0xB0, 123, 0)});
        for (int i = 0; i < controlCount; ++i) r.values[static_cast<std::size_t>(programFirst + i)] = -1.0f;
        r.give();
        r.settle(30.0);
        CHECK(arrived(r, "let go"));
    }
    CHECK(r.cell.refused() == 0 && r.cell.framesMissed() == 0);
}

std::atomic<int> silentOnes{0}, taken{0};
void programsOf(int part, int parts)
{
    Rig r;
    for (int p = part; p < programs; p += parts) {
        r.set("program", static_cast<float>(p));
        const double took = r.settle();
        for (int most = taken; static_cast<int>(took * 1000.0) > most && !taken.compare_exchange_weak(most, static_cast<int>(took * 1000.0));) {}
        CHECK(took < 0.6);
        CHECK(arrived(r, r.cell.name(p).c_str()) && std::equal(r.cell.factory(p).begin() + nameAt, r.cell.factory(p).begin() + nameAt + nameLength, r.cell.now().begin() + nameAt));
        const Sound s = r.play(1.0, {message(0x90, 48, 110), message(0x90, 60, 110), message(0x90, 64, 110)});
        CHECK(finite(s));
        double db = level(s);
        if (db < -60.0) db = level(r.play(3.0));   // some come slowly
        if (db < -60.0) std::printf("  %c%d %s: %.1f dBFS\n", 'C' + p / bankSize, p % bankSize, r.cell.name(p).c_str(), db), ++silentOnes;
        CHECK(db < -1.0 && r.meters[mKeys] >= 3.0f);
        r.play(0.1, {message(0xB0, 123, 0)});
    }
    CHECK(r.cell.framesMissed() == 0 && r.cell.refused() == 0);
}

/// @brief The lists the panel opens are the cell's.
void lists()
{
    std::ifstream f("../src/POLY/VIRUSC/programs.lua");
    const std::string lua((std::istreambuf_iterator<char>(f)), {});
    const auto same = [&](const std::string& name, const char* const* names, std::size_t count) {
        std::size_t at = lua.find("\n  " + name + " = {");
        const std::size_t end = lua.find('}', at);
        CHECK(at != std::string::npos);
        for (std::size_t i = 0; i < count && at < end; ++i) {
            const std::size_t open = lua.find('"', at), close = lua.find('"', open + 1);
            CHECK(close < end && lua.substr(open + 1, close - open - 1) == names[i]);
            at = close + 1;
        }
        CHECK(lua.find('"', at) > end);
    };
    same("targets", names::targets, std::size(names::targets)), same("sources", names::sources, std::size(names::sources));
    same("sat", names::sat, std::size(names::sat)), same("dist", names::dist, std::size(names::dist)), same("delay", names::delay, std::size(names::delay));
    same("fm", names::fm, std::size(names::fm)), same("clock", names::clock, std::size(names::clock)), same("arpClock", names::clock + 1, 17);
}

void sound()
{
    Rig r;
    plain(r);
    for (const int key : {48, 69, 81}) {
        const double hz = 440.0 * std::pow(2.0, (key - 69) / 12.0);
        r.play(0.15, {message(0x90, key, 100)});
        const Sound s = r.play(0.5);
        const double off = 1200.0 * std::log2(pitchNear(s, hz, r.rate) / hz);
        std::printf("virusc: key %d %+.0f cents, %.1f dBFS\n", key, off, level(s));
        CHECK(std::fabs(off) < 6.0 && level(s) > -40.0);
        r.play(0.5, {message(0x80, key, 0)});
    }
    // bent up: its two semitones
    r.set("bend", 1.0f);
    r.play(0.3, {message(0x90, 69, 100)});
    const double bent = 440.0 * std::pow(2.0, 2.0 / 12.0), up = 1200.0 * std::log2(pitchNear(r.play(0.4), bent, r.rate) / 440.0);
    std::printf("virusc: bent %+.0f cents\n", up);
    CHECK(std::fabs(up - 200.0) < 12.0);
    r.set("bend", 0.0f);
    r.play(0.5, {message(0x80, 69, 0)});
    // SUSTAIN SLOPE: stays in the middle, falls under it
    r.set("ae.s", 80.0f);
    r.set("ae.d", 0.0f);
    for (const int slope : {64, 20, 76}) {
        r.set("ae.t", static_cast<float>(slope));
        r.settle();
        r.play(0.3, {message(0x90, 60, 100)});
        const double early = level(r.play(0.2));
        r.play(3.0);
        const double later = level(r.play(0.2));
        std::printf("virusc: sustain slope %s: %+.1f dB in 3 s\n", r.text("ae.t").c_str(), later - early);
        CHECK(slope == 64 ? std::fabs(later - early) < 0.5 : slope < 64 ? later < early - 3.0 : later > early + 1.0);
        r.play(0.5, {message(0x80, 60, 0)});
    }
    r.set("ae.s", 127.0f), r.set("ae.t", 64.0f);
    // KEYS AT ONCE: the oldest goes, the pedal's count too
    r.set("keys", 2.0f);
    r.play(0.4, {message(0x90, 60, 100), message(0x90, 64, 100), message(0x90, 67, 100)});
    {
        const Sound s = r.play(0.5);
        const double first = 20.0 * std::log10(at(s, 261.63, r.rate) / at(s, 392.0, r.rate)), second = 20.0 * std::log10(at(s, 329.63, r.rate) / at(s, 392.0, r.rate));
        std::printf("virusc: three keys, two at once: %.0f and %.0f dB of the third\n", first, second);
        CHECK(first < -40.0 && second > -10.0 && r.cell.keysHeld() == 2);
    }
    r.play(0.4, {message(0xB0, 64, 127), message(0x80, 64, 0), message(0x80, 67, 0)});
    CHECK(r.cell.keysHeld() == 2 && level(r.play(0.1)) > -40.0);
    r.play(0.1, {message(0x90, 72, 100)});
    CHECK(r.cell.keysHeld() == 2);
    r.play(0.1, {message(0x80, 72, 0)});
    CHECK(r.cell.keysHeld() == 2);
    r.play(0.5, {message(0xB0, 64, 0)});
    CHECK(r.cell.keysHeld() == 0 && level(r.play(0.1)) < -60.0);
    r.set("keys", 6.0f);
    // the arpeggiator keeps Twonk's time, and its own again
    const std::pair<const char*, float> arp[] = {{"arp.mode", 1}, {"arp.pattern", 0}, {"arp.range", 0}, {"arp.clock", 2}, {"arp.swing", 0}, {"arp.length", 64}, {"arp.hold", 0}, {"ae.d", 20}, {"ae.s", 0}, {"ae.r", 0}, {"tempo", 57}};
    for (const auto& [id, x] : arp) r.set(id, x);
    r.settle();
    const auto pace = [&] {   // the time between its notes
        r.play(1.5, {message(0x90, 72, 100)});
        const Sound s = r.play(2.5);
        std::vector<double> e;
        for (std::size_t i = 0; i + 96 <= s.size(); i += 96) {
            double x = 0.0;
            for (std::size_t k = i; k < i + 96; ++k) x += static_cast<double>(s[k]) * static_cast<double>(s[k]);
            e.push_back(std::sqrt(x));
        }
        std::vector<double> rise;
        for (std::size_t i = 1; i < e.size(); ++i) rise.push_back(std::max(0.0, e[i] - e[i - 1]));
        std::vector<double> alike;   // from a lag of 60 ms on; the first that is nearly as good as any
        for (std::size_t lag = 30; lag < 220; ++lag) {
            double x = 0.0;
            for (std::size_t i = lag; i < rise.size(); ++i) x += rise[i] * (rise[i - lag] + (i > lag ? 0.5 * rise[i - lag - 1] : 0.0) + 0.5 * rise[i - lag + 1]);
            alike.push_back(x);
        }
        const double most = *std::max_element(alike.begin(), alike.end());
        std::size_t lag = 0;
        while (alike[lag] < 0.7 * most) ++lag;
        while (lag + 1 < alike.size() && alike[lag + 1] > alike[lag]) ++lag;
        const double best = static_cast<double>(lag + 30) * 96.0 / r.rate;
        r.play(0.4, {message(0x80, 72, 0)});
        return best;
    };
    for (const double bpm : {0.0, 90.0, 180.0}) {
        r.tempo = bpm;
        const double step = pace(), is = 60.0 / (bpm > 0.0 ? bpm : 120.0) / 4.0;
        std::printf("virusc: arpeggiator at %.0f BPM: a note every %.0f ms, %.0f wanted\n", bpm, step * 1000.0, is * 1000.0);
        CHECK(std::fabs(step - is) < 0.006);
    }
    // ... and does not wait for it after a rest
    r.tempo = 97.0;
    for (int i = 0; i < 4; ++i) {
        r.play(4.0 + 0.13 * i);
        CHECK(r.cell.rests());
        const Sound s = r.play(0.7, {message(0x90, 72, 100)});
        const auto first = std::find_if(s.begin(), s.end(), [](float x) { return std::fabs(x) > 0.01f; });
        if (const double ms = static_cast<double>(first - s.begin()) / r.rate * 1000.0; ms > 60.0) std::printf("  the first note after a rest: %.0f ms\n", ms), ++failures;
        r.play(0.1, {message(0x80, 72, 0)});
    }
    r.set("sync", 0.0f);
    r.settle();
    const double step = pace();
    std::printf("virusc: on its own clock again: every %.0f ms\n", step * 1000.0);
    CHECK(std::fabs(step - 0.125) < 0.006);
    r.tempo = 0.0;
    r.set("sync", 1.0f);
    // a held note is edited while it sounds: no gap, and darker
    plain(r);
    r.set("osc1.shape", 64.0f);
    r.settle();
    r.play(0.3, {message(0x90, 48, 110)});
    const auto bright = [](const Sound& s) {
        double e = 0.0, d = 0.0;
        for (std::size_t i = 1; i < s.size(); ++i) e += static_cast<double>(s[i]) * static_cast<double>(s[i]), d += std::pow(static_cast<double>(s[i] - s[i - 1]), 2.0);
        return 10.0 * std::log10(d / (e + 1e-20));
    };
    const Sound open = r.play(0.3);
    r.set("f1.cutoff", 50.0f);
    double quietest = 0.0;
    for (int i = 0; i < 30; ++i) quietest = std::min(quietest, level(r.play(0.01)));
    const Sound shut = r.play(0.3);
    std::printf("virusc: cutoff 127 to 50: brightness %.1f to %.1f dB, level %.1f to %.1f, never under %.1f\n", bright(open), bright(shut), level(open), level(shut), quietest);
    CHECK(bright(shut) < bright(open) - 6.0 && quietest > -60.0);
    r.play(0.5, {message(0x80, 48, 0)});
    // too much to do: the oldest key goes, what was let go fades faster, and then all is as it was
    r.set("f1.cutoff", 127.0f);
    r.set("ae.r", 100.0f);
    r.settle();
    for (const bool relieved : {false, true}) {
        r.play(0.3, {message(0x90, 60, 100), message(0x90, 64, 100)});
        r.play(0.1, {message(0x80, 64, 0)});
        r.play(0.1, {message(0x90, 67, 100)});
        if (relieved) {
            r.cell.relieve();
            CHECK(r.cell.hurries() && r.cell.keysHeld() == 1);
        }
        r.play(0.4);
        const Sound s = r.play(0.3);
        const double gone = 20.0 * std::log10(at(s, 329.63, r.rate) / at(s, 392.0, r.rate));
        std::printf("virusc: a key let go with a long release, %s: %.0f dB\n", relieved ? "hurried" : "left alone", gone);
        CHECK(relieved ? gone < -40.0 : gone > -20.0);
        r.play(1.0);
        CHECK(!r.cell.hurries() && r.cell.now()[63] == 100);
        r.play(6.0, {message(0xB0, 123, 0)});
    }
    r.set("ae.r", 10.0f), r.set("f1.cutoff", 50.0f);
    r.settle();
    r.play(1.0);
    // by channel
    r.set("channel", 3.0f);
    CHECK(level(r.play(0.4, {message(0x90, 60, 110)})) < -80.0);
    CHECK(level(r.play(0.4, {message(0x92, 60, 110)})) > -50.0);
    r.play(0.1, {message(0x82, 60, 0)});
    r.set("channel", 0.0f);
    // the button; it rests, and wakes
    r.set("hit", 1.0f);
    CHECK(level(r.play(0.4)) > -50.0);
    r.set("hit", 0.0f);
    double silent = 0.0;
    for (; !r.cell.rests() && silent < 20.0; silent += 0.1) r.play(0.1);
    std::printf("virusc: rests %.1f s after the key\n", silent);
    CHECK(r.cell.rests() && level(r.play(0.2)) < -190.0);
    // a keyboard whose touch is never still neither keeps it awake nor wakes it, and what it was turned to is not lost
    r.play(0.3, {message(0x90, 60, 100)}), r.play(0.1, {message(0x80, 60, 0)});
    double jitter = 0.0;
    for (; !r.cell.rests() && jitter < 20.0; jitter += 0.05) r.play(0.05, {message(0xD0, 31 + static_cast<int>(jitter * 20.0) % 2, 0)});
    CHECK(r.cell.rests());
    r.play(0.1, {message(0xD0, 32, 0), message(0xB0, 1, 77), message(0x80, 60, 0), message(0xE0, 127, 127)});
    CHECK(r.cell.rests());
    r.set("f1.cutoff", 127.0f), r.set("osc1.shape", 0.0f);
    r.play(0.3, {message(0x90, 69, 100)});
    const double kept = 1200.0 * std::log2(pitchNear(r.play(0.4), bent, r.rate) / 440.0);
    std::printf("virusc: bent while it rested: the next note %+.0f cents\n", kept);
    CHECK(!r.cell.rests() && std::fabs(kept - 200.0) < 12.0);
    r.play(0.1, {message(0xE0, 0, 64), message(0x80, 69, 0)});
    for (double t = 0.0; !r.cell.rests() && t < 20.0; t += 0.1) r.play(0.1);
    r.set("f1.cutoff", 80.0f);   // edited while it rests
    r.play(0.3);
    CHECK(arrived(r, "resting"));
    CHECK(level(r.play(0.4, {message(0x90, 60, 110)})) > -50.0);
    // what is no number is not taken, and reset lets every key go
    r.set("level", std::numeric_limits<float>::quiet_NaN());
    CHECK(finite(r.play(0.1)));
    r.cell.reset();
    r.play(1.0);
    CHECK(level(r.play(0.2)) < -70.0 && r.cell.keysHeld() == 0);
    CHECK(r.cell.refused() == 0 && r.cell.framesMissed() == 0);
}

/// @brief A program comes to rest, with its effects on: fresh, and after a key.
void restingOf(int part, int parts)
{
    Rig r;
    for (int p = part * 7; p < programs; p += parts * 7) {
        r.set("program", static_cast<float>(p));
        r.settle();
        for (const bool key : {false, true}) {
            if (key) r.play(0.3, {message(0x90, 60, 100)}), r.play(0.1, {message(0x80, 60, 0)});
            double t = 0.0;
            for (; !r.cell.rests() && t < 45.0; t += 0.1) r.play(0.1);
            const Record& own = r.cell.factory(p);
            CHECK(t < 45.0 || own[128 + 4] || own[94] == 5);   // unless it is one that holds its keys
            if (t >= 45.0) std::printf("  %c%d %s does not rest%s: %.1f dBFS\n", 'C' + p / bankSize, p % bankSize, r.cell.name(p).c_str(), key ? ", played" : "", level(r.play(0.5)));
        }
        r.play(0.1, {message(0xB0, 123, 0)});
    }
}

void rates()
{
    Rig r(44100.0);
    plain(r);
    r.play(0.15, {message(0x90, 69, 100)});
    const double off = 1200.0 * std::log2(pitchNear(r.play(0.5), 440.0, r.rate) / 440.0);
    std::printf("virusc: at 44.1 kHz %+.0f cents\n", off);
    CHECK(std::fabs(off) < 6.0);
}

/// @brief The program itself, sent no sound at all: what is asked of it lands, and is told.
void unheard()
{
    CellHost host("virusc", "./virusc_test", 0);
    const auto by = [](double seconds, const std::function<bool()>& done) {
        const auto begun = std::chrono::steady_clock::now();
        while (!done() && std::chrono::steady_clock::now() - begun < std::chrono::duration<double>(seconds)) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return done();
    };
    const auto begun = std::chrono::steady_clock::now();
    CHECK(by(40.0, [&] { return host.live(); }));
    std::printf("virusc: ready after %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
    const int program = host.paramIndex("program"), cutoff = host.paramIndex("f1.cutoff");
    const auto stands = [&](int i) { float v = -9.0f; host.stands(0, i, v); return static_cast<int>(v); };
    CHECK(by(3.0, [&] { return stands(cutoff) == virus_c_rom[romPrograms + 40]; }));
    host.setParam(0, program, 300.0f);
    CHECK(by(3.0, [&] { return stands(cutoff) == virus_c_rom[romPrograms + 300 * programSize + 40]; }));
    CHECK(by(3.0, [&] { float x[cell::maxMeters]{}; return host.takeMeters(0, x, cell::maxMeters) == meterCount && x[mBusy] < 0.5f; }));
}

}  // namespace

int main()
{
    const auto begun = std::chrono::steady_clock::now();
    std::vector<std::function<void()>> work{lists, sound, rates};
    for (int p = 0; p < 4; ++p) work.push_back([p] { valuesOf(p, 4); });
    for (int p = 0; p < 6; ++p) work.push_back([p] { programsOf(p, 6); });
    for (int p = 0; p < 4; ++p) work.push_back([p] { restingOf(p, 4); });
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> hands;
    for (unsigned int i = 0; i < std::clamp(std::thread::hardware_concurrency() / 2u, 2u, 8u); ++i)
        hands.emplace_back([&] {
            for (std::size_t w; (w = next++) < work.size();) work[w]();
        });
    for (auto& h : hands) h.join();
    std::printf("virusc: %d programs, called up in %d ms at most, %d of them silent to keys alone\n", programs, taken.load(), silentOnes.load());
    CHECK(silentOnes < 20);
    unheard();
    std::printf("virusc: %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
    if (failures) std::printf("%d virusc checks failed\n", failures.load());
    else std::printf("all virusc tests passed\n");
    return failures ? 1 : 0;
}
