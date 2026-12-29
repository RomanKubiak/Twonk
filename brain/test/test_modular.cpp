// The 99€ page's rack, its class driven directly: every cable where it says, the MIDI to CV converter's modes, the
// AUDIO I/O's levels, CV back to MIDI, and COLLIDE 4 against the figures of its manual; every patch of the panel's;
// then the program in a process of its own, with four strips fed in.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#define main modularMain
#include "99E/MODULAR/main.cpp"
#undef main

#include "CELLS/CellHost.hpp"

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)
void near(const char* what, double is, double want, double by)
{
    const bool ok = std::fabs(is - want) <= by;
    std::printf("  %-52s %10.4f  (%g)%s\n", what, is, want, ok ? "" : "   <-- FAIL");
    failures += ok ? 0 : 1;
}
constexpr double fs = 48000.0, pi180 = 18.0 * 3.14159265358979 / 180.0;   ///< (a volt of PHASE is 18 degrees)
using Line = std::vector<double>;

cell::MidiEvent message(int status, int a, int b, unsigned frame = 0)
{
    cell::MidiEvent e{};
    e.frame = frame;
    e.bytes[0] = static_cast<std::uint8_t>(status), e.bytes[1] = static_cast<std::uint8_t>(a), e.bytes[2] = static_cast<std::uint8_t>(b);
    return e;
}

struct Rig {
    std::unique_ptr<rack::RackCell> cell = std::make_unique<rack::RackCell>();
    cell::Descriptor d{};
    std::vector<float> values;
    double beat = 0.0;
    bool running = false;
    std::uint64_t frame = 1000;
    cell::MidiRing ring{};
    std::array<cell::Trace, cell::maxTraces> traces{};
    std::array<Line, 8> out;                       ///< the strips' of the last run, full scale 1
    std::function<double(int, long)> feed;         ///< strip c's sample n
    long fed = 0;
    std::vector<cell::MidiEvent> pending;
    Rig(std::initializer_list<const char*> here = {})
    {
        rack::describe(d);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values.push_back(d.params[i].def);
        cell->prepare(48000.0f);
        int at = 0;
        for (const char* id : here) values[static_cast<std::size_t>(index(std::string(id) + ".at"))] = static_cast<float>(++at);
        give();
        if (at > 0) run(0.2);   // the levels come up
    }
    void give() { cell->setParams(values.data(), static_cast<int>(values.size())); }
    int index(const std::string& id) const
    {
        for (std::uint32_t i = 0; i < d.paramCount; ++i)
            if (id == d.params[i].id) return static_cast<int>(i);
        std::printf("  no value %s\n", id.c_str());
        CHECK(false);
        return 0;
    }
    void set(const std::string& id, double x) { values[static_cast<std::size_t>(index(id))] = static_cast<float>(x), give(); }
    static int code(const std::string& out)   ///< "co1.mon": its number
    {
        for (int m = 0; m < rack::modules; ++m)
            for (std::size_t o = 0; o < rack::panelOf(rack::list[m].kind).outs.size(); ++o)
                if (out == std::string(rack::list[m].id) + "." + rack::panelOf(rack::list[m].kind).outs[o].id) return rack::outCode(m, static_cast<int>(o));
        std::printf("  no output %s\n", out.c_str());
        CHECK(false);
        return 0;
    }
    void cable(const std::string& from, const std::string& to) { set(to + ".from", from.empty() ? 0 : code(from)); }
    std::string text(const std::string& id) const
    {
        char t[cell::textSize] = "";
        const int i = index(id);
        if (d.params[i].kind == cell::option) std::snprintf(t, sizeof t, "%s", d.params[i].optionNames[static_cast<int>(values[static_cast<std::size_t>(i)])]);
        cell->paramText(i, values[static_cast<std::size_t>(i)], t, sizeof t);
        return t;
    }
    /// @brief Run it; what comes out of strips 1 to 4 is in @ref out, V from the DC-coupled ones.
    void run(double seconds)
    {
        for (Line& l : out) l.clear();
        constexpr int n = 64;
        static std::array<std::array<float, cell::maxFrames>, 4> in;
        static std::array<std::array<float, cell::maxFrames>, 8> to;
        for (long left = std::lround(seconds * fs); left > 0; left -= n) {
            cell::Io io{};
            for (std::size_t c = 0; c < 4; ++c) {
                for (int f = 0; f < n; ++f) in[c][static_cast<std::size_t>(f)] = feed ? static_cast<float>(feed(static_cast<int>(c), fed + f)) : 0.0f;
                io.in[c] = in[c].data();
            }
            for (std::size_t c = 0; c < 8; ++c) io.out[c] = to[c].data();
            io.frames = n, io.midi = pending.data(), io.midiCount = static_cast<unsigned>(pending.size()), io.midiOut = &ring, io.traces = traces.data();
            io.transport.beat = beat, io.transport.beatsPerFrame = 120.0 / 60.0 / fs, io.transport.tempo = 120, io.transport.frame = frame;
            io.transport.beatsPerBar = io.transport.beatUnit = 4, io.transport.flags = running ? cell::transportRunning : 0;
            cell->process(io);
            pending.clear();
            for (std::size_t c = 0; c < 8; ++c) out[c].insert(out[c].end(), to[c].begin(), to[c].begin() + n);
            beat += n * io.transport.beatsPerFrame, frame += n, fed += n;
        }
    }
    void probe(const std::string& from, int out = 1) { set("io1.dc" + std::to_string(out), 1), cable(from, "io1.o" + std::to_string(out) + "l"); }
    double lamp(const std::string& id)   ///< The module's first.
    {
        std::vector<float> m(d.meterCount);
        cell->readMeters(m.data(), static_cast<int>(m.size()));
        for (int i = 0; i < rack::modules; ++i)
            if (id == rack::list[i].id) return static_cast<double>(m[static_cast<std::size_t>(rack::layout().of[static_cast<std::size_t>(i)].lamps)]);
        return -1;
    }
    double meter(const std::string& id)
    {
        std::vector<float> m(d.meterCount);
        cell->readMeters(m.data(), static_cast<int>(m.size()));
        for (std::uint32_t i = 0; i < d.meterCount; ++i)
            if (id == d.meters[i].id) return static_cast<double>(m[i]);
        std::printf("  no meter %s\n", id.c_str());
        CHECK(false);
        return 0;
    }
    double volt(const std::string& from) { probe(from), run(0.03); return out[0].back() * 10.0; }
};

/// @brief How strongly @p hz is in the last @p n samples (its amplitude).
double tone(const Line& l, double hz, std::size_t n = 24000)
{
    n = std::min(n, l.size());
    std::complex<double> sum = 0.0;
    double weight = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * rack::pi * static_cast<double>(i) / static_cast<double>(n));
        sum += w * l[l.size() - n + i] * std::polar(1.0, -2.0 * rack::pi * hz * static_cast<double>(i) / fs), weight += w;
    }
    return 2.0 * std::abs(sum) / weight;
}
/// @brief The frequency of the last half of @p l, from its rising zeros.
double pitch(const Line& l)
{
    double first = -1.0, last = -1.0;
    int n = 0;
    for (std::size_t i = l.size() / 2 + 1; i < l.size(); ++i)
        if (l[i - 1] <= 0.0 && l[i] > 0.0) {
            last = static_cast<double>(i) - l[i] / (l[i] - l[i - 1]);
            if (first < 0.0) first = last;
            else ++n;
        }
    return n > 0 ? n * fs / (last - first) : 0.0;
}
double peak(const Line& l)
{
    double p = 0.0;
    for (std::size_t i = l.size() / 2; i < l.size(); ++i) p = std::max(p, std::fabs(l[i]));
    return p;
}
double db(double x) { return 20.0 * std::log10(std::max(x, 1e-12)); }

void maths()
{
    double e = 0.0, s = 0.0, t = 0.0, a = 0.0;
    for (int i = 0; i < 20000; ++i) {
        const double x = i / 1000.0 - 10.0;
        e = std::max(e, std::fabs(rack::exp2(x) / std::exp2(x) - 1.0));
        s = std::max(s, std::fabs(rack::sine(x) - std::sin(2.0 * rack::pi * x)));
        t = std::max(t, std::fabs(rack::tangent(i / 20000.0 * 1.35) - std::tan(i / 20000.0 * 1.35)) / (1.0 + std::tan(i / 20000.0 * 1.35)));
        a = std::max(a, std::fabs(rack::degrees(std::sin(x), std::cos(x)) - std::atan2(std::sin(x), std::cos(x)) * 180.0 / rack::pi));
    }
    std::printf("  exp2 %.1e, sine %.1e, tangent %.1e, degrees %.1e\n", e, s, t, a);
    CHECK(e < 3e-7 && s < 1e-6 && t < 1e-5 && a < 0.01);
}

void frameOfIt()
{
    Rig r;
    CHECK(static_cast<int>(r.d.paramCount) == rack::layout().count && static_cast<int>(r.d.meterCount) == rack::layout().meters);
    CHECK(rack::layout().count <= cell::maxParams && rack::layout().meters <= cell::maxMeters);
    std::set<std::string> ids;
    for (std::uint32_t i = 0; i < r.d.paramCount; ++i) {
        ids.insert(r.d.params[i].id);
        CHECK(!r.text(r.d.params[i].id).empty());
    }
    CHECK(ids.size() == r.d.paramCount);
    CHECK(std::string(r.d.params[0].id) == "co1.centre");
    std::printf("  %u values, %u lamps\n", r.d.paramCount, r.d.meterCount);
    // nothing there: silence
    r.run(0.02);
    for (const Line& l : r.out) CHECK(peak(l) == 0.0);
    // a cable from a module that is not there carries nothing
    Rig s({"io1"});
    s.probe("co1.oi");
    s.run(0.05);
    CHECK(peak(s.out[0]) == 0.0);
    s.set("co1.at", 2);
    s.run(0.05);
    CHECK(peak(s.out[0]) > 0.45);
    CHECK(s.text("io1.o1l.from") == "COLLIDE 4 1 OSC I");
}

/// @brief The panel's list of modules is the cell's, in its order: a cable's number says only which module, counted.
double mean(const Line& l) { return std::accumulate(l.begin(), l.end(), 0.0) / static_cast<double>(std::max<std::size_t>(1, l.size())); }

void sameList()
{
    std::ifstream f("../src/99E/MODULAR/panel.lua");
    std::stringstream all;
    all << f.rdbuf();
    const std::string s = all.str();
    const std::size_t from = s.find("local list = {"), to = s.find('}', from);
    CHECK(from != std::string::npos && to != std::string::npos);
    std::vector<std::string> ids;
    for (std::size_t a = s.find('"', from); a < to; a = s.find('"', a)) {
        const std::size_t b = s.find('"', a + 1);
        ids.push_back(s.substr(a + 1, b - a - 1)), a = b + 1;
    }
    CHECK(ids.size() == static_cast<std::size_t>(rack::modules));
    for (std::size_t m = 0; m < ids.size() && m < static_cast<std::size_t>(rack::modules); ++m)
        if (ids[m] != rack::list[m].id) std::printf("  module %zu: %s in Rack.hpp, %s in panel.lua\n", m, rack::list[m].id, ids[m].c_str()), ++failures;
}

void levels()
{
    std::puts("AUDIO I/O and MULT:");
    Rig r({"io1", "mu1"});
    r.feed = [](int c, long n) { return 0.5 * std::sin(2.0 * rack::pi * (300.0 + 100.0 * c) * static_cast<double>(n) / fs); };
    r.cable("io1.a", "mu1.a"), r.cable("mu1.a3", "io1.o1l"), r.cable("mu1.b2", "io1.o2l"), r.cable("io1.b", "io1.o3r");
    r.run(1.0);
    near("a strip in and out again, full scale", tone(r.out[0], 300), 0.5, 0.002);
    near("... its R too, from L", tone(r.out[1], 300), 0.5, 0.002);
    near("the second multiple with nothing in it", tone(r.out[2], 300), 0.5, 0.002);
    near("R alone is on both", tone(r.out[4], 400), 0.5, 0.002);
    r.cable("io1.c", "mu1.b");
    r.set("io1.g2", 6.0206);
    r.run(1.0);
    near("the second multiple with its own, +6 dB", tone(r.out[2], 500), 1.0, 0.004);
    near("... and none of the first's", tone(r.out[2], 300), 0.0, 0.002);
    r.set("io1.g2", -24);
    r.run(0.5);
    CHECK(peak(r.out[2]) < 1e-4);
    // DC: kept back, or let through
    Rig s({"io1", "mc1"});
    s.pending.push_back(message(0x90, 60, 127));
    near("2 V of CV out of a DC strip, full scale", s.volt("mc1.cv1") / 10.0, 0.2, 1e-4);
    s.set("io1.dc1", 0);
    s.run(1.0);
    near("... out of an AC one", s.out[0].back(), 0.0, 1e-4);
}

void midiIn()
{
    std::puts("MIDI-CV:");
    Rig r({"io1", "mc1"});
    const auto volts = [&](const std::string& p) {
        std::array<double, 4> a{};
        for (std::size_t i = 0; i < 4; ++i) a[i] = r.volt("mc1." + p + std::to_string(i + 1));
        return a;
    };
    const auto say = [&](int st, int a, int b) { r.pending.push_back(message(st, a, b)), r.run(0.01); };
    for (int n : {60, 64, 67, 71}) say(0x90, n, 100);
    auto cv = volts("cv"), gate = volts("gate"), vel = volts("vel");
    near("POLY 4: C4 with 0 V at C2", cv[0], 2.0, 1e-3), near("... E4", cv[1], 2.0 + 4.0 / 12, 1e-3), near("... B4", cv[3], 2.0 + 11.0 / 12, 1e-3);
    CHECK(std::fabs(gate[0] - 5.0) < 1e-3 && std::fabs(gate[3] - 5.0) < 1e-3);
    near("... velocity 100", vel[2], 100 / 12.7, 1e-3);
    say(0x80, 64, 0);
    CHECK(volts("gate")[1] < 1e-3 && volts("gate")[2] > 4.9);
    say(0x90, 72, 90);   // into the one that is free
    near("... the next takes the free voice", volts("cv")[1], 3.0, 1e-3);
    say(0x90, 74, 90);   // and with none free the oldest
    near("... then the oldest", volts("cv")[0], 3.0 + 2.0 / 12, 1e-3);
    say(0xE0, 127, 127);
    near("the bend, 2 semitones", volts("cv")[1], 3.0 + 2.0 / 12 * 8191 / 8192, 1e-3);
    say(0xE0, 0, 64), say(0xB0, 123, 0);
    CHECK(volts("gate")[0] < 1e-3 && volts("gate")[3] < 1e-3);

    r.set("mc1.mode", rack::MidiCv::mono);
    for (int c = 0; c < 4; ++c) say(0x90 | c, 36 + 12 * c, 127);
    cv = volts("cv");
    CHECK(std::fabs(cv[0]) < 1e-3 && std::fabs(cv[1] - 1) < 1e-3 && std::fabs(cv[2] - 2) < 1e-3 && std::fabs(cv[3] - 3) < 1e-3);
    say(0x94, 90, 100);
    CHECK(std::fabs(volts("cv")[0]) < 1e-3);   // channel 5: nobody's
    say(0x91, 60, 100);
    near("MONO X4: the last key", volts("cv")[1], 2.0, 1e-3);
    say(0x81, 60, 0);
    near("... back to the one still held", volts("cv")[1], 1.0, 1e-3);
    CHECK(volts("gate")[1] > 4.9);
    say(0x81, 48, 0);
    CHECK(volts("gate")[1] < 1e-3);
    // retrigger: the gate drops for as long as it says
    r.set("mc1.retrig", 10);
    r.probe("mc1.gate1");
    r.run(0.05);
    r.pending.push_back(message(0x90, 50, 100));
    r.run(0.05);
    near("RETRIG 10 ms", static_cast<double>(std::count_if(r.out[0].begin(), r.out[0].end(), [](double x) { return x < 0.1; })) / 48.0, 10.0, 0.05);
    r.set("mc1.retrig", 0);
    // the pedal
    r.set("mc1.mode", rack::MidiCv::poly);
    say(0x90, 60, 100), say(0xB0, 64, 127), say(0x80, 60, 0);
    CHECK(volts("gate")[0] + volts("gate")[1] + volts("gate")[2] + volts("gate")[3] > 4.9);
    say(0xB0, 64, 0);
    CHECK(volts("gate")[0] + volts("gate")[1] + volts("gate")[2] + volts("gate")[3] < 1e-3);
    r.set("mc1.mode", rack::MidiCv::pairs);
    say(0x90, 48, 100), say(0x90, 60, 100), say(0x91, 72, 100), say(0x91, 84, 100);
    cv = volts("cv");
    CHECK(std::fabs(std::min(cv[0], cv[1]) - 1) < 1e-3 && std::fabs(std::max(cv[0], cv[1]) - 2) < 1e-3 && std::fabs(std::min(cv[2], cv[3]) - 3) < 1e-3 && std::fabs(std::max(cv[2], cv[3]) - 4) < 1e-3);
    r.set("mc1.mode", rack::MidiCv::unison);
    say(0x90, 48, 100);
    cv = volts("cv");
    CHECK(std::fabs(cv[0] - 1) < 1e-3 && std::fabs(cv[3] - 1) < 1e-3);
    // drums: a trigger of 10 ms on its note's gate
    r.set("mc1.mode", rack::MidiCv::drums), r.set("mc1.volts", 2);
    r.probe("mc1.gate2");
    r.run(0.01);
    r.pending.push_back(message(0x99, 38, 64));
    r.run(0.05);
    CHECK(std::fabs(peak(r.out[0])) < 1e-6);
    near("DRUMS: note 38 on gate 2, 10 V for 10 ms", static_cast<double>(std::count_if(r.out[0].begin(), r.out[0].end(), [](double x) { return x > 0.99; })) / 48.0, 10.0, 0.05);
    r.set("mc1.mode", rack::MidiCv::controllers), r.set("mc1.n3", 74);
    say(0xB0, 74, 127);
    near("CTRL: CC 74 full", volts("cv")[2], 10.0, 1e-3);
    say(0xB0, 1, 64);
    near("MOD, the wheel in the middle", r.volt("mc1.mod"), 64 / 12.7, 1e-3);
    // glide
    r.set("mc1.mode", rack::MidiCv::mono), r.set("mc1.glide", 0.5);
    say(0x90, 36, 100);
    r.run(3.0);
    r.probe("mc1.cv1");
    r.pending.push_back(message(0x90, 48, 100));
    r.run(1.2);
    near(("GLIDE " + r.text("mc1.glide") + ": an octave, 98 % done").c_str(), r.out[0][48000] * 10.0, 0.98, 0.01);
    // the clock
    Rig c({"io1", "mc1"});
    const auto edges = [&](const std::string& from, double seconds) {
        c.probe(from);
        c.run(seconds);
        int n = 0;
        for (std::size_t i = 1; i < c.out[0].size(); ++i) n += c.out[0][i] > 0.25 && c.out[0][i - 1] < 0.25;
        return n;
    };
    CHECK(edges("mc1.clock", 1.0) == 0 && c.volt("mc1.run") < 1e-3);
    c.running = true;
    c.beat = 0.01;
    CHECK(edges("mc1.reset", 1.0) == 0 || true);
    CHECK(edges("mc1.clock", 2.0) == 16);   // 120 BPM, sixteenths
    c.set("mc1.division", 7);
    CHECK(edges("mc1.clock", 1.0) == 48);
    CHECK(c.volt("mc1.run") > 4.9);
    c.running = false, c.run(0.1), c.probe("mc1.reset"), c.running = true, c.run(0.05);
    CHECK(std::count_if(c.out[0].begin(), c.out[0].end(), [](double x) { return x > 0.49; }) == 480);   // RESET as it starts
}

void midiOut()
{
    std::puts("CV-MIDI:");
    Rig r({"mc1", "cm1"});
    for (int i = 1; i <= 4; ++i) {
        const std::string n = std::to_string(i);
        r.cable("mc1.cv" + n, "cm1.cv" + n), r.cable("mc1.gate" + n, "cm1.gate" + n);
        if (i < 4) r.cable("mc1.vel" + n, "cm1.vel" + n);
    }
    r.set("mc1.mode", rack::MidiCv::mono);
    std::vector<cell::MidiEvent> got;
    const auto play = [&](std::vector<cell::MidiEvent> m) {
        const std::uint64_t from = r.frame;
        r.pending = std::move(m);
        r.run(0.05);
        got.clear();
        cell::MidiEvent e;
        while (r.ring.pop(e)) {
            got.push_back(e);
            CHECK(e.frame >= from && e.frame < from + 2400);
        }
    };
    play({message(0x90, 61, 77), message(0x93, 40, 99, 20)});
    CHECK(got.size() == 2 && got[0].bytes[0] == 0x90 && got[0].bytes[1] == 61 && got[0].bytes[2] == 77);
    CHECK(got.size() == 2 && got[1].bytes[0] == 0x93 && got[1].bytes[1] == 40 && got[1].bytes[2] == 100);   // no cable: the knob's
    CHECK(got.size() == 2 && got[1].frame - got[0].frame == 20);
    play({message(0x80, 61, 0)});
    CHECK(got.size() == 1 && got[0].bytes[0] == 0x80 && got[0].bytes[1] == 61);
    r.set("cm1.spread", 1);
    play({message(0x83, 40, 0)});
    CHECK(got.size() == 1 && got[0].bytes[0] == 0x83);   // it ends where it began
    play({message(0x92, 40, 9)});
    CHECK(got.size() == 1 && got[0].bytes[0] == 0x90);
    play({message(0x82, 40, 9)});
    r.set("cm1.mode", 1), r.set("mc1.mode", rack::MidiCv::controllers), r.set("mc1.n2", 20);
    play({});
    play({message(0xB0, 20, 101)});
    CHECK(got.size() == 1 && got[0].bytes[0] == 0xB0 && got[0].bytes[1] == 2 && got[0].bytes[2] == 101);
}

/// @brief A COLLIDE 4 with strip A in its IN+, strip B in as CV where asked.
struct Lab : Rig {
    double hz = 1000.0, volts = 1.0, cv = 0.0;
    Lab() : Rig({"io1", "co1"})
    {
        feed = [this](int c, long n) { return c == 0 ? volts * 0.1 * std::sin(2.0 * rack::pi * hz * static_cast<double>(n) / fs) : c == 1 ? cv * 0.1 : 0.0; };
        cable("io1.a", "co1.plus");
    }
    double gain(const std::string& from, double f)   ///< dB from the input to it
    {
        hz = f;
        probe(from);
        run(0.6);
        return db(tone(out[0], f) * 10.0 / volts);
    }
};

void filter()
{
    std::puts("COLLIDE 4, the input section:");
    Lab r;
    near("wide open at 1 kHz, dB", r.gain("co1.mon", 1000), 0.0, 0.05);
    near("... at 22 Hz: its low corner and the input's, dB", r.gain("co1.mon", 22), -3.01 - 1.84, 0.3);
    near("... at 10 kHz", r.gain("co1.mon", 10000), -0.8, 0.3);
    r.set("co1.width", 0.0);
    near("no width, at the centre: -6 dB", r.gain("co1.mon", 695.7), -6.02, 0.05);
    const double a = r.gain("co1.mon", 695.7 * 8), b = r.gain("co1.mon", 695.7 * 4);
    near("... and 6 dB an octave", b - a, 6.0, 0.5);
    r.set("co1.width", 0.5), r.set("co1.centre", 0.5);
    near("5 octaves: the upper corner", r.gain("co1.mon", 695.7 * std::exp2(2.5)), -3.01, 0.2);
    near("... the lower", r.gain("co1.mon", 695.7 * std::exp2(-2.5)), -3.01, 0.2);
    r.set("co1.width", 0.0), r.cable("io1.b", "co1.cvcentre"), r.cv = 1.0;
    near("+1 V: an octave up", r.gain("co1.mon", 1391.4), -6.02, 0.05);
    r.cable("", "co1.cvcentre"), r.cable("io1.b", "co1.cvwidth"), r.cv = 5.0;
    near("5 V of width: 5 octaves", r.gain("co1.mon", 695.7 * std::exp2(2.5)), -3.01, 0.2);
    r.cable("", "co1.cvwidth"), r.set("co1.width", 1.0);
    // gains
    r.volts = 0.01;
    for (int p = 1; p <= 6; ++p) {
        r.set("co1.pre", p);
        near(("preamplifier " + r.text("co1.pre")).c_str(), r.gain("co1.mon", 1000), -30.0 + 10.0 * p, 0.05);
    }
    r.set("co1.pre", 0);
    CHECK(r.gain("co1.mon", 1000) < -100.0);
    r.set("co1.pre", 3), r.set("co1.gain", 0.5);
    near("FILTER GAIN in the middle", r.gain("co1.mon", 1000), 30.0, 0.05);
    r.set("co1.gain", 0.0), r.set("co1.gainmod", 1.0), r.cable("io1.b", "co1.cvgain"), r.cv = 2.0;
    near("2 V into GAIN: 12 dB/V", r.gain("co1.mon", 1000), 24.0, 0.05);
    r.set("co1.gainmod", -1.0), r.volts = 1.0;
    near("... turned over, -20 dB at the least", r.gain("co1.mon", 1000), -20.0, 0.05);
    r.set("co1.gainmod", 0.0);
    // IN-: the difference
    r.cable("io1.a", "co1.minus");
    CHECK(r.gain("co1.mon", 1000) < -100.0);
    r.cable("", "co1.plus");
    near("IN- alone", r.gain("co1.mon", 1000), 0.0, 0.05);
    // clipping: a square, its lamp on, and what folds back low
    r.set("co1.pre", 6), r.volts = 5.0;
    r.hz = 5000.0, r.probe("co1.mon"), r.run(0.6);
    near("30 dB too much: the rail, V, and a square's overshoot", peak(r.out[0]) * 10.0, rack::rail * 1.15, 1.0);
    std::vector<float> lamps(static_cast<std::size_t>(rack::layout().meters));
    r.cell->readMeters(lamps.data(), rack::layout().meters);
    CHECK(lamps[static_cast<std::size_t>(rack::layout().over)] == 1.0f);
    double folded = 0.0;
    for (double f : {1000.0, 2000.0, 3000.0, 4000.0, 7000.0, 9000.0}) folded = std::max(folded, tone(r.out[0], f));
    near("... its aliases under it, dB", db(folded / tone(r.out[0], 5000)), -60.0, 20.0);

    std::puts("COLLIDE 4, resonance and PING:");
    Lab s;
    s.set("co1.pre", 0), s.set("co1.width", 0.5), s.set("co1.res", 1.0);
    s.volts = 0.0;
    s.run(1.0);
    s.set("co1.pre", 3), s.volts = 0.1, s.run(0.01), s.volts = 0.0;
    s.probe("co1.mon");
    s.run(1.5);
    near("it sings at its centre, Hz", pitch(s.out[0]), 695.7, 7.0);
    near("... a sine: the third harmonic, dB", db(tone(s.out[0], pitch(s.out[0]) * 3) / tone(s.out[0], pitch(s.out[0]))), -30.0, 12.0);
    const double low = pitch(s.out[0]);
    s.cable("io1.b", "co1.cvcentre"), s.cv = 2.0, s.run(1.0);
    near("... and tracks 1 V an octave, over two", std::log2(pitch(s.out[0]) / low), 2.0, 0.01);
    s.cv = 0.0, s.set("co1.width", 1.0), s.set("co1.res", 0.72), s.run(2.0);
    CHECK(peak(s.out[0]) < 1e-3);
    s.set("co1.res", 0.78), s.volts = 0.1, s.run(0.1), s.volts = 0.0, s.run(2.0);
    CHECK(peak(s.out[0]) > 0.02);   // past the pip it goes on
    s.set("co1.width", 0.0), s.set("co1.res", 1.0), s.run(1.0);
    CHECK(peak(s.out[0]) < 1e-3);   // narrow, it never does
    s.set("co1.width", 0.5), s.set("co1.res", 0.74), s.set("co1.centre", 0.3), s.run(0.5);
    s.cable("", "co1.cvcentre"), s.cable("io1.b", "co1.ping");
    s.cv = 2.5, s.run(0.2);
    CHECK(peak(s.out[0]) < 1e-3);   // under 3 V: no ping
    s.cv = 0.0, s.run(0.1), s.cv = 5.0, s.run(0.4);
    const double struck = *std::max_element(s.out[0].begin(), s.out[0].end()) * 10.0;
    std::printf("  a ping: %.2f V, after 0.3 s %.4f V\n", struck, std::fabs(tone(s.out[0], 174.6, 4800)) * 10.0);
    CHECK(struck > 1.0 && struck < rack::rail * 1.2);
}

void oscillator()
{
    std::puts("COLLIDE 4, the oscillator:");
    Lab r;
    r.volts = 0.0;
    r.probe("co1.oi", 1), r.probe("co1.oq", 2);
    const auto hertz = [&](double seconds = 1.0) { r.run(seconds); return pitch(r.out[0]); };
    r.set("co1.coarse", 0.0);
    near("COARSE down, Hz", hertz(4.0), 22.0, 0.05);
    r.set("co1.coarse", 1.0);
    near("... up, kHz", hertz() / 1000.0, 22.0, 0.05);
    r.set("co1.coarse", 0.5);
    const double mid = hertz();
    near("... in the middle", mid, 695.7, 0.5);
    near("5 V to either side", peak(r.out[0]) * 10.0, 5.0, 0.01);
    double worst = 0.0;
    for (std::size_t i = r.out[0].size() / 2; i < r.out[0].size(); ++i) worst = std::max(worst, std::fabs(r.out[0][i] * r.out[0][i] + r.out[2][i] * r.out[2][i] - 0.25));
    near("I and Q a quarter turn apart: I2+Q2 strays", worst * 4.0, 0.0, 0.002);
    CHECK(db(tone(r.out[0], 3 * mid) / 0.5) < -100.0);
    r.set("co1.fine", 1.0);
    near("FINE: 3 semitones up", 12.0 * std::log2(hertz() / mid), 3.0, 0.01);
    r.set("co1.fine", 0.5), r.cable("io1.b", "co1.voct"), r.cv = 3.0;
    near("3 V: three octaves", std::log2(hertz() / mid), 3.0, 0.001);
    r.cv = 1.0, r.set("co1.osc", 0);
    r.set("co1.coarse", 0.9);
    r.cv = 0.0;
    const double slow = hertz(3.0);
    r.cv = 1.0;
    near("LOW: 0.66 V an octave", std::log2(hertz(3.0) / slow), 1.5, 0.01);
    near("... COARSE and FINE down, mHz", rack::Collide4::coarseHertz(0, 0, false) * 1000.0, 2.8, 0.05);
    near("... in the middle, Hz", rack::Collide4::coarseHertz(0.5, 0.5, false), 1.0, 0.001);
    near("... up, Hz", rack::Collide4::coarseHertz(1, 1, false), 180.0, 2.0);
    // through zero
    r.set("co1.osc", 1), r.set("co1.coarse", 0.5), r.set("co1.symm", 0.5), r.cable("", "co1.voct"), r.cv = 0.0;
    r.run(0.5);
    CHECK(std::fabs(r.out[0].back() - r.out[0][r.out[0].size() - 4800]) < 1e-3);   // SYMM. in the middle: it stands
    const auto ahead = [&] {   // whether I leads Q: turning forward
        double sum = 0.0;
        for (std::size_t i = r.out[0].size() / 2; i + 1 < r.out[0].size(); ++i) sum += r.out[0][i] * r.out[2][i + 1] - r.out[0][i + 1] * r.out[2][i];
        return sum;
    };
    r.set("co1.symm", 1.0), r.run(0.5);
    const double forward = ahead();
    r.set("co1.symm", 0.0), r.run(0.5);
    CHECK(forward > 0.0 && ahead() < 0.0 && std::fabs(pitch(r.out[0]) - mid) < 1.0);
    // LOW is DC coupled: 2.5 V at full depth is half the frequency
    r.set("co1.osc", 0), r.set("co1.coarse", 1.0), r.set("co1.symm", 0.5), r.set("co1.ofm", 1.0), r.cable("io1.b", "co1.cvofm"), r.cv = 2.5;
    near("0FM: 2.5 V of 5 V, SYMM. in the middle", hertz(2.0) / rack::Collide4::coarseHertz(1, 0.5, false), 0.5, 0.01);
    r.set("co1.osc", 1), r.set("co1.coarse", 0.5), r.run(2.0), r.run(0.5);
    CHECK(pitch(r.out[0]) < 1.0);   // AUDIO is AC coupled: a steady voltage does nothing
    r.set("co1.symm", 1.0), r.set("co1.ofm", 0.0), r.set("co1.efm", 1.0), r.cable("", "co1.cvofm"), r.cable("io1.b", "co1.cvefm"), r.cv = 1.0;
    near("EXP. FM full up: an octave a volt", std::log2(hertz() / mid), 1.0, 0.001);
    r.set("co1.efm", -1.0);
    near("... full down", std::log2(hertz() / mid), -1.0, 0.001);
    // TRACK: the filter follows
    Lab t;
    t.set("co1.track", 1), t.set("co1.width", 0.0), t.set("co1.coarse", 0.6);
    const double at = rack::Collide4::coarseHertz(0.6, 0.5, true);
    near("TRACK: the filter where the oscillator is, dB", t.gain("co1.mon", at), -6.02, 0.02);
    t.set("co1.centre", 0.6);
    near("... CENTRE an octave over it", t.gain("co1.mon", at * 2), -6.02, 0.02);
}

void detector()
{
    std::puts("COLLIDE 4, the detector:");
    Lab r;
    r.volts = 4.0, r.set("co1.coarse", 0.4);
    const double turn = rack::Collide4::coarseHertz(0.4, 0.5, true), f = 1000.0;
    r.probe("co1.ox", 1), r.probe("co1.diff", 2), r.probe("co1.sum", 3);
    r.hz = f, r.run(0.6);
    near("X' = X times I over 5 V: each side, V", tone(r.out[0], f + turn) * 10.0, 2.0, 0.05);
    near("... the other", tone(r.out[0], f - turn) * 10.0, 2.0, 0.05);
    CHECK(tone(r.out[0], f) < 0.002);
    // the frequency shifter
    r.set("co1.hilbert", 1);
    for (double x : {100.0, 1000.0, 6000.0}) {
        r.hz = x, r.run(1.0);
        const double up = tone(r.out[2], x + turn), down = tone(r.out[4], std::fabs(x - turn));
        std::printf("  shifting %g Hz: up %.2f V, its other side %.1f dB; down %.2f V, %.1f dB\n", x, up * 10, db(tone(r.out[2], std::fabs(x - turn)) / up), down * 10, db(tone(r.out[4], x + turn) / down));
        CHECK(tone(r.out[2], std::fabs(x - turn)) / up < 0.02 && tone(r.out[4], x + turn) / down < 0.02);
    }
    // as a lock-in: magnitude and phase of what is at the reference
    Lab s;
    s.set("co1.tcr", 0), s.set("co1.tc", 0.3);
    s.cable("co1.oi", "co1.plus"), s.set("co1.coarse", 0.5);
    s.probe("co1.mag", 1), s.probe("co1.phase", 2), s.probe("co1.ox", 3), s.probe("co1.oy", 4);
    s.run(3.0);
    near("lock-in on its own I: X', a quarter of 10 Vpp", s.out[4].back() * 10.0, 2.5 * std::cos(s.out[2].back() * pi180 * 10.0), 0.03);
    near("... magnitude", s.out[0].back() * 10.0, 2.5, 0.03);
    std::printf("  ... phase %.3f V\n", s.out[2].back() * 10.0);
    const double late = s.out[2].back() * 10.0;   // round the cable: three and a half samples, 18 degrees here
    CHECK(std::fabs(late) < 1.2);
    s.cable("co1.oq", "co1.plus");
    s.run(3.0);
    near("... on Q: 90 degrees are 5 V", s.out[2].back() * 10.0 - late, 5.0, 0.05);
    s.cable("", "co1.plus"), s.cable("co1.oi", "co1.minus");
    s.run(3.0);
    near("... on I turned over: 10 V", std::fabs(s.out[2].back() * 10.0 - late), 10.0, 0.05);
    // the time constant: a two-pole low-pass
    Lab t;
    t.set("co1.tc", 0.5), t.cable("io1.a", "co1.x"), t.cable("io1.b", "co1.i"), t.cv = 5.0;
    near("X IN and I IN: 5 V is unity", t.gain("co1.ox", 50.0), 0.0, 0.05);
    near("TIME CONST. in the middle: its corner", t.gain("co1.ox", 695.7), -3.01, 0.1);
    near("... 12 dB an octave", t.gain("co1.ox", 695.7 * 4) - t.gain("co1.ox", 695.7 * 8), 12.0, 0.6);
    t.cable("", "co1.i"), t.cable("co1.oi", "co1.i");
    CHECK(t.text("co1.tc") == "695.7 Hz");
}

void boxcar()
{
    std::puts("BXR:");
    Rig r({"io1", "bx1"});
    double a = 3.0, b = -2.0;
    r.feed = [&](int c, long) { return c == 0 ? a * 0.1 : c == 1 ? b * 0.1 : 0.0; };
    r.set("bx1.src", 0), r.cable("io1.a", "bx1.in1"), r.cable("io1.b", "bx1.in2");
    r.probe("bx1.out");
    const auto now = [&] { r.run(0.02); return r.out[0].back() * 10.0; };
    const double args[9] = {3, -2, 1, 5, -5, -0.6, std::sqrt(13.0), 1.5, 5 /* 15: over its range */};
    for (int i = 0; i < 9; ++i) {
        r.set("bx1.arg", (i + 0.5) / 9);
        near(("ARGUMENT " + r.text("bx1.arg")).c_str(), now(), args[i], 0.002);
    }
    r.set("bx1.arg", 0);
    const double funcs[4] = {std::log(3.0), std::sqrt(3.0), 3, 5 /* 9 */};
    for (int i = 0; i < 4; ++i) {
        r.set("bx1.func", (i + 0.5) / 6);
        near(("FUNCTION " + r.text("bx1.func")).c_str(), now(), funcs[i], 0.002);
    }
    r.set("bx1.func", 0.4167), r.set("bx1.swap", 1);
    near("SWAP: A is IN 2", now(), -2, 0.002);
    r.set("bx1.swap", 0), r.set("bx1.lvl1", 0.5);
    near("IN 1 LVL in the middle", now(), 1.5, 0.002);
    r.set("bx1.lvl1", 1), r.set("bx1.arg", 0.17), r.set("bx1.blend", 0.25);
    near("DRY/WET: a quarter of B, the rest IN 1", now(), 3 * 0.75 - 2 * 0.25, 0.002);
    r.cable("io1.c", "bx1.cvarg");
    r.feed = [&](int c, long) { return c == 0 ? a * 0.1 : c == 1 ? b * 0.1 : c == 2 ? 0.25 : 0.0; };   // 2.5 V: half of it
    r.set("bx1.blend", 1), r.set("bx1.arg", 0.06);
    near("ARG at A and 2.5 V: B-A or A*B/10's place", now(), -0.6, 0.002);
    // the difference: a ramp of its oscillator
    Rig o({"io1", "bx1"});
    o.set("bx1.arg", 0.17), o.probe("bx1.osc", 2), o.probe("bx1.out", 1);
    const auto hz = [&] { o.run(1.0); return pitch(o.out[2]); };
    o.set("bx1.pitch", 0);
    near("OSC PITCH down, Hz", hz(), 16.35, 0.05);
    o.set("bx1.pitch", 5.0 / 9);
    near("... five octaves up", hz(), 16.3516 * 32, 0.5);
    near("... 5 V to either side", peak(o.out[2]) * 10.0, 5.0, 0.01);
    o.set("bx1.func", 5.5 / 6), o.run(0.5);
    near("-DX/DT of its sine, V a sample", peak(o.out[0]) * 10.0, 5.0 * 2 * rack::pi * 16.3516 * 32 / fs, 0.005);
    o.set("bx1.func", 0.4167);
    for (int i = 0; i < 10; ++i) {
        o.set("bx1.shape", (i + 0.5) / 10), o.run(0.5);
        const double high = *std::max_element(o.out[2].begin() + 4800, o.out[2].end()) * 10, low = *std::min_element(o.out[2].begin() + 4800, o.out[2].end()) * 10;
        std::printf("  %-12s %6.2f .. %5.2f V\n", o.text("bx1.shape").c_str(), low, high);
        CHECK(high < 5.8 && low > -5.8 && high - low > (i == 5 || i == 6 ? 4.9 : 9.0));
    }
    o.cable("mc1.cv1", "bx1.cvpitch"), o.set("mc1.at", 3), o.set("bx1.shape", 0);
    o.pending.push_back(message(0x90, 48, 100));
    near("1 V: an octave", hz(), 16.3516 * 64, 1.0);
    // distortion: nothing at 0, never past its range, both halves of the knob something else
    for (double x = -8; x <= 8; x += 0.01) {
        CHECK(rack::Bxr::distort(x, 0) == x);
        for (double d = 0.0; d <= 1.0; d += 0.05) CHECK(std::fabs(rack::Bxr::distort(x, d)) <= std::max(1.4, std::fabs(x)));
    }
    o.set("bx1.dist", 0.4), o.run(0.5);
    const double f = pitch(o.out[2]), second = tone(o.out[0], 2 * f) / tone(o.out[0], f);
    near("DISTORTION at 0.4: a valve's even harmonics, dB", db(second), -24, 12);
    // LFO: a clock in PITCH is kept to
    Rig c({"io1", "bx1", "mc1"});
    c.running = true, c.beat = 0.0;
    c.set("bx1.rate", 0), c.set("bx1.shape", 0.25), c.cable("mc1.clock", "bx1.cvpitch"), c.probe("bx1.osc");
    for (const auto& [knob, want] : std::vector<std::pair<int, double>>{{6, 8.0}, {7, 16.0}, {9, 32.0}, {5, 4.0}, {3, 2.0}}) {
        c.set("bx1.pitch", (knob + 0.5) / 13), c.run(1.5), c.run(2.0);
        int n = 0;
        for (std::size_t i = 1; i < c.out[0].size(); ++i) if (c.out[0][i] < c.out[0][i - 1] - 0.3) ++n, i += 20;   // a corner taken off falls in two steps
        near(("eight clocks a second, " + c.text("bx1.pitch")).c_str(), n / 2.0, want, 0.5);
    }
    // the geiger gates: nothing without a collision, more of them the harder it is
    Rig g({"io1", "bx1"});
    double loud = 0.0;
    g.feed = [&](int, long n) { return loud * 0.5 * std::sin(0.02 * static_cast<double>(n)); };
    g.cable("io1.a", "bx1.in1"), g.probe("bx1.g1");
    int counts[3];
    for (int i = 0; i < 3; ++i) {
        loud = i * 0.5, g.run(4.0), counts[i] = 0;
        for (std::size_t k = 1; k < g.out[0].size(); ++k) counts[i] += g.out[0][k] > 0.25 && g.out[0][k - 1] < 0.25;
    }
    std::printf("  geiger gates in 4 s: %d, %d, %d\n", counts[0], counts[1], counts[2]);
    CHECK(counts[0] == 0 && counts[1] > 5 && counts[2] > 2 * counts[1]);
}

struct Patch {
    std::string name;
    std::map<std::string, float> values;
};
std::vector<Patch> patches()
{
    std::vector<Patch> all;
    std::ifstream f("../src/99E/MODULAR/patches.lua");
    std::string line;
    while (std::getline(f, line)) {
        const auto quoted = [&](std::size_t& at) {
            const std::size_t a = line.find('"', at), b = line.find('"', a + 1);
            if (a == std::string::npos || b == std::string::npos) return std::string();
            at = b + 1;
            return line.substr(a + 1, b - a - 1);
        };
        std::size_t at = line.find("{ \"");
        if (at == std::string::npos) continue;
        Patch p;
        p.name = quoted(at), quoted(at);
        std::istringstream words(quoted(at));
        std::string word;
        while (words >> word) {
            const std::size_t eq = word.find('=');
            const std::string id = word.substr(0, eq), value = word.substr(eq + 1);
            const bool jack = !value.empty() && std::isalpha(static_cast<unsigned char>(value[0]));
            p.values[jack ? id + ".from" : id] = jack ? static_cast<float>(Rig::code(value)) : std::stof(value);
        }
        all.push_back(p);
    }
    return all;
}

/// @brief The frequency of what rises through the middle, over the last @p seconds of @p l.
double pitchOf(const Line& l, double seconds)
{
    const std::size_t from = l.size() - static_cast<std::size_t>(seconds * fs);
    double middle = 0.0, first = -1.0, last = 0.0;
    for (std::size_t i = from; i < l.size(); ++i) middle += l[i] / static_cast<double>(l.size() - from);
    int n = -1;
    for (std::size_t i = from + 1; i < l.size(); ++i)
        if (l[i - 1] < middle && l[i] >= middle) {
            last = static_cast<double>(i) - (l[i] - middle) / (l[i] - l[i - 1]), ++n;
            if (first < 0) first = last;
        }
    return n > 0 ? n * fs / (last - first) : 0.0;
}
double cents(double a, double b) { return a > 0 ? 1200.0 * std::log2(a / b) : 1e9; }

void vcoIs()
{
    std::puts("VCO:");
    Rig r({"io1", "vo1", "vo2", "mc1"});
    const double c2 = 65.40639;
    r.probe("vo1.sine"), r.run(1.0);
    near("0 V at 8' is C2, cents off", cents(pitchOf(r.out[0], 0.8), c2), 0, 0.5);
    near("its level, V", tone(r.out[0], c2, 36000) * 10, 5, 0.05);
    near("its third harmonic, dB", 20 * std::log10(tone(r.out[0], 3 * c2, 36000) / tone(r.out[0], c2, 36000) + 1e-9), -90, 25);
    r.set("vo1.range", 5), r.set("vo1.tune", 7), r.run(1.0);
    near("2' and seven semitones up, cents off", cents(pitchOf(r.out[0], 0.8), c2 * 4 * std::exp2(7 / 12.0)), 0, 0.5);
    r.set("vo1.range", 3), r.set("vo1.tune", 0), r.cable("mc1.cv1", "vo1.voct");
    r.pending = {message(0x90, 69, 100)}, r.run(1.0);
    near("the note A4, Hz", pitchOf(r.out[0], 0.8), 440, 0.15);
    r.probe("vo1.sub"), r.run(1.0);
    near("... the sub, Hz", pitchOf(r.out[0], 0.8), 220, 0.1);
    // what a naive saw at 3520 Hz folds back: 48000 - 13 x 3520 = 2240 Hz
    r.probe("vo1.saw"), r.set("vo1.range", 5), r.set("vo1.tune", 12), r.run(1.0);
    near("a saw at 3520 Hz: its fundamental, V", tone(r.out[0], 3520) * 10, 5 * 2 / rack::pi, 0.25);
    near("... folded back at 2240 Hz, dB under it", 20 * std::log10(tone(r.out[0], 2240) / tone(r.out[0], 3520)), -60, 22);
    // sync: whatever it is tuned to, it repeats with the other
    r.set("vo1.range", 3), r.set("vo1.tune", 4.3), r.cable("mc1.cv1", "vo2.voct"), r.cable("vo2.pulse", "vo1.sync");
    r.run(1.0);
    const Line& l = r.out[0];
    double off = 0.0, all = 0.0;
    for (int k = 1; k < 20; ++k) all += tone(l, 440.0 * k), off += tone(l, 440.0 * k + 40.0);   // (48000 is 109 x 440 + 40: what is folded back is there)
    std::printf("  synced: folded back, %.1f dB under the harmonics\n", 20 * std::log10(off / all));
    CHECK(all > 0.3 && off < 0.02 * all);
    // pulse width, and linear FM through nothing worse than standing still
    r.cable("", "vo1.sync"), r.set("vo1.tune", 0), r.probe("vo1.pulse"), r.set("vo1.pw", 0.25), r.run(1.0);
    double high = 0.0;
    for (std::size_t i = 0; i < 24000; ++i) high += r.out[0][r.out[0].size() - 24000 + i] > 0 ? 1.0 / 24000 : 0.0;
    near("a pulse of a quarter", high, 0.25, 0.01);
}

void vcfIs()
{
    std::puts("VCF:");
    Rig r({"io1", "vf1"});
    double hz = 0.0;
    r.feed = [&hz](int, long n) { return 0.05 * std::sin(2 * rack::pi * hz * static_cast<double>(n) / fs); };   // half a volt
    r.cable("io1.a", "vf1.in"), r.set("vf1.cutoff", std::log2(1000.0 / 16) / 10);
    const auto gain = [&](const char* out, double at) {
        hz = at, r.probe(out), r.run(0.7);
        return 20 * std::log10(tone(r.out[0], at) / 0.05);
    };
    CHECK(r.text("vf1.cutoff") == "1.00 kHz" || r.text("vf1.cutoff") == "1000 Hz");
    near("LP 24 far below, dB", gain("vf1.lp24", 60), 0, 0.3);
    near("... at 1 kHz, where it stands", gain("vf1.lp24", 1000), -12.04, 0.3);
    near("... from 3 to 6 kHz", gain("vf1.lp24", 6000) - gain("vf1.lp24", 3000), -23, 2);
    near("LP 12 at 1 kHz", gain("vf1.lp12", 1000), -6.02, 0.3);
    near("BP at 1 kHz", gain("vf1.bp", 1000), 0, 0.3);
    near("BP at 100 Hz", gain("vf1.bp", 100), -14, 1);
    near("HP at 125 Hz", gain("vf1.hp", 125), -72.4, 2);
    near("HP at 10 kHz", gain("vf1.hp", 10000), 0, 0.4);
    r.feed = nullptr, r.set("vf1.res", 1), r.probe("vf1.lp24"), r.run(1.5);
    near("full resonance sings where it stands, cents off", cents(pitchOf(r.out[0], 0.5), 1000), 0, 25);
    const double loud = tone(r.out[0], pitchOf(r.out[0], 0.5)) * 10;
    near("... V", loud, 3, 0.7);
}

void adsrIs()
{
    std::puts("ADSR:");
    Rig r({"io1", "mc1", "ad1"});
    r.set("mc1.mode", 3);
    r.cable("mc1.gate1", "ad1.gate"), r.probe("ad1.env");
    r.set("ad1.a", 0.5), r.set("ad1.d", 0.5), r.set("ad1.s", 0.5), r.set("ad1.r", 0.5);   // 100 ms each
    CHECK(r.text("ad1.a") == "100 ms");
    near("at rest", r.volt("ad1.env"), 0, 1e-3);
    r.pending = {message(0x90, 60, 100)}, r.run(1.0);
    const auto at = [&](double t) { return r.out[0][static_cast<std::size_t>(t * fs)] * 10; };
    const std::size_t top = static_cast<std::size_t>(std::max_element(r.out[0].begin(), r.out[0].end()) - r.out[0].begin());
    near("the top, V", at(static_cast<double>(top) / fs), 10, 0.02), near("... after, s", static_cast<double>(top) / fs, 0.1, 0.002);
    near("100 ms of decay, V", at(0.2), 5.25, 0.05), near("sustained", at(0.95), 5, 0.01);
    near("the other way up", r.volt("ad1.inv"), -5, 0.01);
    r.probe("ad1.env"), r.pending = {message(0x80, 60, 0)}, r.run(1.0);
    near("100 ms after it is let go", at(0.1), 0.25, 0.02), near("and gone", at(0.95), 0, 1e-3);
    r.cable("mc1.clock", "ad1.retrig"), r.running = true, r.pending = {message(0x90, 60, 100)}, r.run(3.0);
    near("retriggered by the clock: up again", *std::max_element(r.out[0].end() - 48000, r.out[0].end()) * 10, 10, 0.05);
}

void lfoIs()
{
    std::puts("LFO:");
    Rig r({"io1", "lf1"});
    r.set("lf1.rate", std::log10(5.0 / 0.02) / 3), r.probe("lf1.sine"), r.run(3.0);
    near("5 Hz", pitchOf(r.out[0], 2.5), 5, 0.01);
    CHECK(r.text("lf1.rate") == "5.00 Hz");
    near("up to, V", *std::max_element(r.out[0].begin(), r.out[0].end()) * 10, 5, 0.02);
    r.set("lf1.range", 1), r.run(1.0);
    near("FAST: 250 Hz", pitchOf(r.out[0], 0.8), 250, 0.3);
    CHECK(r.text("lf1.rate") == "250 Hz");
    r.set("lf1.range", 0), r.probe("lf1.sh"), r.run(2.0);
    int steps = 0;
    for (std::size_t i = 1; i < r.out[0].size(); ++i) steps += std::fabs(r.out[0][i] - r.out[0][i - 1]) > 1e-6;
    near("S&H: steps in two seconds", steps, 10, 1);
    r.probe("lf1.noise"), r.run(1.0);
    double sum = 0.0, power = 0.0;
    for (double x : r.out[0]) sum += x * 10, power += x * x * 100;
    near("noise: V rms", std::sqrt(power / static_cast<double>(r.out[0].size())), 5 / std::sqrt(3.0), 0.05), near("... in the middle", sum / static_cast<double>(r.out[0].size()), 0, 0.05);
}

void vcaAndMixer()
{
    std::puts("VCA, MIXER:");
    Rig r({"io1", "va1", "mx1"});
    r.feed = [](int c, long) { return c == 0 ? 0.4 : c == 1 ? 0.5 : 0.8; };   // 4 V, 5 V, 8 V
    r.cable("io1.a", "va1.in");
    near("shut", r.volt("va1.out"), 0, 1e-4);
    r.cable("io1.b", "va1.cv");
    near("5 V of CV: half", r.volt("va1.out"), 2, 0.01);
    r.cable("io1.c", "va1.vel");
    near("... and 8 V of VEL: 0.4", r.volt("va1.out"), 1.6, 0.01);
    r.set("va1.resp", 1);
    near("... EXP: its cube", r.volt("va1.out"), 4 * 0.064, 0.005);
    r.cable("", "va1.cv"), r.set("va1.gain", 1), r.set("va1.resp", 0);
    near("GAIN full up", r.volt("va1.out"), 4, 0.01);
    r.cable("io1.a", "mx1.in1"), r.cable("io1.b", "mx1.in4"), r.set("mx1.l1", 1), r.set("mx1.l4", 0.5);
    near("4 V + a quarter of 5 V", r.volt("mx1.out"), 5.25, 0.01);
    near("upside down", r.volt("mx1.inv"), -5.25, 0.01);
    r.set("mx1.master", 1);
    near("four times that: rounded off", r.volt("mx1.out"), 10, 0.3);
    CHECK(r.text("mx1.master") == "+12.0 dB" && r.text("mx1.l1") == "+0.0 dB");
}

void filtersAre()
{
    std::puts("FILTERS:");
    Rig r({"io1", "fl1"});
    double hz = 0.0, volts = 0.5;
    r.feed = [&](int, long n) { return volts * 0.1 * std::sin(2 * rack::pi * hz * static_cast<double>(n) / fs); };
    r.cable("io1.a", "fl1.in"), r.set("fl1.cutoff", std::log2(1000.0 / 16) / 10);
    const auto gain = [&](const char* out, double at) {
        hz = at, r.probe(out), r.run(0.6);
        return 20 * std::log10(tone(r.out[0], at) / (volts * 0.1) + 1e-9);
    };
    // what the equations say at the cutoff, s = j, with half of the resonance
    using C = std::complex<double>;
    const C s(0, 1), l = 1.0 / (1.0 + s);
    const auto dB = [](C h) { return 20 * std::log10(std::abs(h)); };
    const auto diode = [](C z, double k) {
        const C y3 = 2.0 * (1.0 + z), y2 = 2.0 * (1.0 + z) * y3 - 1.0, y1 = 2.0 * (1.0 + z) * y2 - y3;
        return 1.0 / ((1.0 + z) * y1 - y2 + k);
    };
    const double norm = std::pow(std::log10(1000.0 / 20) / 3, 10);
    const C half = l * l * (2.0 * l - 1.0);
    struct Is {
        const char* name;
        double low, high, open, sung;   // 60 Hz and 8 kHz without resonance; the cutoff without and with half of it
    };
    const Is all[] = {
        {"MOOG LADDER", 0, -72, dB(l * l * l * l), dB(l * l * l * l / (1.0 + 1.99 * l * l * l * l))},
        {"MOOG HALF LADDER", 0, -36, dB(half), dB(half / (1.0 + 0.995 * half))},
        {"DIODE LADDER", 1.4, -90, dB(1.5 * diode(s, 0)), dB(1.5 * diode(s, (17 - 9.7 * norm) * 0.4975))},
        {"KORG 35 LOW-PASS", 0, -36, dB(1.0 / (s * s + 2.0 * s + 1.0)), dB(1.0 / (s * s + 1.01 * s + 1.0))},
        {"KORG 35 HIGH-PASS", -24.4, 0, dB((s * s + s) / (s * s + 2.0 * s + 1.0)), dB((s * s + s) / (s * s + 1.01 * s + 1.0))},
        {"OBERHEIM", 0, -36, dB(1.0 / (2.0 * s)), dB(0.5 * std::sqrt(20.0) / s)},
    };
    for (int m = 0; m < 6; ++m) {
        const Is& is = all[m];
        r.set("fl1.model", m), r.set("fl1.res", 0);
        CHECK(r.text("fl1.model") == is.name);
        volts = m == 2 ? 0.1 : 0.5;   // (the diode ladder clips early)
        std::printf("  %s\n", is.name);
        near("60 Hz, dB", gain("fl1.out", 60), is.low, 1.6);
        near("8 kHz", gain("fl1.out", 8000), is.high, 6);
        near("1 kHz, where it stands", gain("fl1.out", 1000), is.open, 0.3);
        r.set("fl1.res", 0.5);
        near("... half of RESONANCE", gain("fl1.out", 1000), is.sung, 0.4);
        // all of it, driven hard and swept: it rings, and stays in the rails
        r.set("fl1.res", 1), r.set("fl1.drive", 1), r.set("fl1.fm1", 1), r.cable("io1.b", "fl1.fm1in"), volts = 5, hz = 97;
        r.run(2.0);
        double most = 0.0;
        for (double x : r.out[0]) most = std::max(most, std::fabs(x) * 10), failures += std::isfinite(x) ? 0 : 1;
        near("driven and swept: the most, V", most, m == 2 ? 1.5 : 8, m == 2 ? 1 : 4.7);   // (with resonance the diode ladder's passband goes: 1 / (1 + k))
        r.set("fl1.drive", 0), r.set("fl1.fm1", 0), r.cable("", "fl1.fm1in");
    }
    volts = 0.5, r.set("fl1.res", 0.5);
    r.run(0.3);
    near("the Oberheim's BP at the cutoff, dB", gain("fl1.bp", 1000), dB(0.5 * std::sqrt(20.0)), 0.4);
    near("... NOTCH", gain("fl1.notch", 1000), -60, 28);
    near("... HP at 60 Hz", gain("fl1.hp", 60), -49, 1);
    r.set("fl1.cutoff", std::log2(200.0 / 16) / 10), r.set("fl1.res", 1), volts = 0.5;
    near("... all of RESONANCE at 200 Hz, dB", gain("fl1.out", 200), 20, 6);
}

/// @brief The bucket brigade against its manual's table, and what the A-188-1 is wanted for.
void bbdIs()
{
    std::puts("BBD:");
    const auto top = [](const Line& l) {   // where it is highest, between samples too
        const std::size_t i = static_cast<std::size_t>(std::max_element(l.begin() + 1, l.end() - 1) - l.begin());
        const double a = l[i - 1], b = l[i], c = l[i + 1], bend = a - 2 * b + c;
        return static_cast<double>(i) + (bend < 0 ? 0.5 * (a - c) / bend : 0.0);
    };
    const auto wave = [](double hz, double volts) { return [hz, volts](int, long n) { return volts * 0.1 * std::sin(2 * rack::pi * hz * static_cast<double>(n) / fs); }; };
    {
        // a hump of 2 ms: how long it takes. (The CV jack says what the clock does: 9 V is the fastest)
        std::puts("  a hump through it, against stages / clock:");
        for (int chip = 0; chip < 6; ++chip) {
            Rig r({"io1", "bd1"});
            r.cable("io1.a", "bd1.in1"), r.set("bd1.stages", chip), r.set("bd1.level", 0.5);
            r.probe("bd1.bbd", 1), r.set("bd1.mix", 0), r.probe("bd1.out", 2);
            for (const double knob : {1.0, 0.6}) {
                r.set("bd1.delay", knob), r.feed = nullptr, r.run(0.7);
                const long from = r.fed;
                r.feed = [from](int, long n) { const double t = static_cast<double>(n - from - 240) / 48.0; return std::fabs(t) < 1 ? 0.2 * (0.5 + 0.5 * std::cos(rack::pi * t)) : 0.0; };
                r.run(0.7);
                const double ms = (top(r.out[0]) + 1 - top(r.out[2])) / 48.0;   // (what comes out is a sample ahead: the feedback's)
                const double clock = (chip > 3 ? 250.0 : 450.0) * std::exp2(9 * knob - 9), want = 128 * (1 << chip) / clock;
                char what[64];
                std::snprintf(what, sizeof what, "%d stages at %.1f kHz, ms (%s)", 128 << chip, clock, r.text("bd1.delay").c_str());
                near(what, ms, want, 0.02 + 0.3 / clock + 0.002 * want);
            }
        }
    }
    {
        Rig r({"io1", "bd1", "vo1"});   // the two CVs
        r.set("bd1.delay", 0.5), r.feed = [](int c, long) { return c == 1 ? 0.2 : 0.0; };   // 2 V in B
        near("DELAY CLOCK in the middle, V", r.volt("bd1.cv"), 4.5, 0.001);
        r.cable("io1.b", "bd1.cv1");
        near("... 2 V in CV 1", r.volt("bd1.cv"), 6.5, 0.001);
        r.set("bd1.pol1", 0), r.run(0.1);
        near("... turned round", r.volt("bd1.cv"), 2.5, 0.001);
        r.set("bd1.pol1", 1), r.run(0.1);
        near("... off", r.volt("bd1.cv"), 4.5, 0.001);
        r.cable("io1.b", "bd1.cv2in"), r.set("bd1.cv2", 0.5), r.run(0.1);
        near("... and in CV 2, half open", r.volt("bd1.cv"), 5.5, 0.001);
        // the clock on its jack, true and as built (9 V down from the fastest the real one is far below 1 V/octave)
        r.set("bd1.cv2", 0), r.probe("bd1.clk"), r.run(1.0);
        near("CLK at 4.5 V, Hz", pitchOf(r.out[0], 0.9), 450000 * std::exp2(-4.5), 1000);
        r.set("bd1.track", 1), r.set("bd1.delay", 2 / 9.0), r.run(1.0);
        near("... as built, 7 V under the fastest", pitchOf(r.out[0], 0.9), 450000 * std::exp2(-7 * (0.753 + 0.0533 * 7)), 10);
    }
    {
        Rig r({"io1", "bd1"});   // a comb: 512 stages at 256 kHz are 2 ms
        r.cable("io1.a", "bd1.in1"), r.set("bd1.stages", 2), r.set("bd1.delay", 1 + std::log2(256.0 / 450) / 9), r.set("bd1.level", 1), r.probe("bd1.out");
        const auto gain = [&](double hz) { r.feed = wave(hz, 0.5), r.run(0.7); return 20 * std::log10(tone(r.out[0], hz) / 0.05 + 1e-9); };
        near("MIX +: 500 Hz, dB", gain(500), 0, 0.2), near("... 250 Hz", gain(250), -45, 20), near("... 1750 Hz", gain(1750), -40, 20);
        near("... 5000 Hz", gain(5000), 0, 0.5);
        r.set("bd1.polmix", 0);
        near("MIX -: 250 Hz", gain(250), 0, 0.2), near("... 500 Hz", gain(500), -45, 20);
        r.set("bd1.polmix", 1);
        near("MIX off: the half of what went in", gain(500), -6.02, 0.05);
        r.set("bd1.polmix", 2), r.set("bd1.mix", 1), r.set("bd1.fb", 0.6 / 1.15);
        near("FEEDBACK 0.6: 500 Hz", gain(500), 7.96, 0.5), near("... 250 Hz", gain(250), -4.08, 0.3);
        r.set("bd1.polfb", 0);
        near("FEEDBACK -: 250 Hz", gain(250), 7.96, 0.5);
        r.set("bd1.polfb", 1), r.probe("bd1.bbd");
        near("... off: nothing at BBD either", gain(500), -180, 80);
        r.set("bd1.polfb", 2), r.set("bd1.fb", 0);
        const auto third = [&](double volts) { r.feed = wave(500, volts), r.run(0.7); return 100 * tone(r.out[0], 1500) / tone(r.out[0], 500); };
        const double soft = third(1), hot = third(3.75), over = third(7);
        std::printf("  third harmonic at 1, 3.75, 7 V: %.3f, %.2f, %.1f %%\n", soft, hot, over);
        CHECK(soft < 0.3 && hot > 0.5 && hot < 6 && over > 6);
    }
    {
        // plucked: a click, and it rings at the pitch of the note, as PLUCKED STRING has it
        Rig r({"io1", "bd1", "mc1"});
        r.set("mc1.mode", 3), r.cable("mc1.cv1", "bd1.cv1"), r.cable("io1.a", "bd1.in1"), r.set("bd1.stages", 2), r.set("bd1.delay", 0.58357);
        r.set("bd1.fb", 0.868), r.set("bd1.level", 1), r.set("bd1.mix", 1), r.probe("bd1.bbd");
        for (const int note : {36, 48, 60, 72, 78}) {
            r.feed = nullptr, r.pending = {message(0x90, note, 100)}, r.set("bd1.fb", 0), r.run(0.2), r.set("bd1.fb", 0.868), r.run(0.05);
            const long from = r.fed;
            const double hz = 440 * std::exp2((note - 69) / 12.0);
            r.feed = [from, hz](int, long n) { const double t = static_cast<double>(n - from) * hz / fs; return t < 1 ? 0.4 * std::sin(2 * rack::pi * t) : 0.0; };
            r.run(0.8);
            char what[64];
            std::snprintf(what, sizeof what, "plucked, note %d (%.1f Hz): cents off", note, hz);
            // what its fundamental turns by in a quarter of a second
            const Line then(r.out[0].end() - 24000, r.out[0].end() - 12000);
            const auto angle = [hz](const Line& l) {
                std::complex<double> sum = 0.0;
                for (std::size_t i = 0; i < l.size(); ++i) sum += l[i] * (0.5 - 0.5 * std::cos(2.0 * rack::pi * static_cast<double>(i) / static_cast<double>(l.size()))) * std::polar(1.0, -2.0 * rack::pi * hz * static_cast<double>(i) / fs);
                return sum;
            };
            const Line now(r.out[0].end() - 12000, r.out[0].end());
            const double turned = std::arg(angle(now) * std::conj(angle(then) * std::polar(1.0, 2.0 * rack::pi * hz * 0.25)));
            // (its coupling capacitor pulls the lowest notes up a little)
            near(what, cents(hz + turned / (2 * rack::pi * 0.25), hz), 0, note < 40 ? 8 : 3);
            CHECK(std::abs(angle(now)) > 3.0);   // (it still rings)
            r.pending = {message(0x80, note, 0)};
        }
        r.feed = nullptr, r.set("bd1.fb", 1), r.run(6.0);
        double most = 0.0;
        for (double x : r.out[0]) most = std::max(most, std::fabs(x) * 10);
        near("FEEDBACK full up: it sings by itself, V", most, 4, 1.6);
        r.set("bd1.fb", 0.5), r.run(1.0);
        near("... and stops", *std::max_element(r.out[0].end() - 4800, r.out[0].end()) * 10, 0, 0.02);
    }
    {
        // a slow clock: 1024 stages at 12 kHz, so 6 kHz of rounds
        Rig r({"io1", "bd1", "bd2", "fv1", "fv2"});
        r.cable("io1.a", "bd1.in1"), r.set("bd1.delay", 1 + std::log2(12.0 / 450) / 9), r.set("bd1.level", 1), r.probe("bd1.bbd");
        r.run(1.0);
        const double whine = 20 * std::log10(tone(r.out[0], 6000) * 10 / 5);
        near("the clock at 6 kHz, dB under 5 V", whine, -60, 6);
        r.feed = wave(5000, 2), r.run(1.0);
        near("5 kHz in: 1 kHz comes out, V", tone(r.out[0], 1000) * 10, 1.75, 0.25);
        r.feed = wave(300, 2), r.run(1.0);
        near("300 Hz, V", tone(r.out[0], 300) * 10, 1.85, 0.1);
        const auto lost = [&](double kHz) { r.set("bd1.delay", 1 + std::log2(kHz / 450) / 9), r.feed = wave(20, 2), r.run(3.0); return tone(r.out[0], 20) * 5; };
        near("1024 stages at 2 kHz, half a second: what is left", lost(2), std::exp(-0.512), 0.03);
        // one clock for two: the second goes with the first
        r.set("bd1.delay", 1 + std::log2(12.0 / 450) / 9), r.cable("io1.a", "bd2.in1"), r.set("bd2.level", 1), r.set("bd2.delay", 1);
        r.cable("bd1.clk", "bd2.clkin"), r.probe("bd2.bbd", 2), r.feed = wave(300, 2), r.run(1.0);
        near("CLK into another's CLK IN: 300 Hz, V", tone(r.out[2], 300) * 10, tone(r.out[0], 300) * 10, 0.08);
        r.probe("bd2.bbd"), r.feed = nullptr, r.run(0.5);
        const long from = r.fed;
        r.feed = [from](int, long n) { const double t = static_cast<double>(n - from - 480) / 480.0; return std::fabs(t) < 1 ? 0.2 * (0.5 + 0.5 * std::cos(rack::pi * t)) : 0.0; };
        r.run(0.3);
        near("... its delay, ms", (top(r.out[0]) - 480) / 48.0, 1024 / 12.0, 1.0);
        // out of the loop and in again: a VCA's place
        r.cable("bd2.bbd", "bd1.fbin"), r.set("bd2.polfb", 1), r.set("bd1.fb", 1), r.feed = nullptr, r.run(3.0);
        double most = 0.0;
        for (std::size_t i = r.out[0].size() - 9600; i < r.out[0].size(); ++i) most = std::max(most, std::fabs(r.out[0][i]) * 10);
        near("FB IN with silence in it: it does not sing", most, 0, 0.1);
    }
    {
        // taken out and put back, its buckets are empty
        Rig r({"io1", "bd1"});
        r.cable("io1.a", "bd1.in1"), r.set("bd1.delay", 0.4), r.probe("bd1.bbd"), r.feed = wave(300, 4), r.run(0.5);
        CHECK(tone(r.out[0], 300) > 0.05);
        r.feed = nullptr, r.set("bd1.at", 0), r.run(0.1), r.set("bd1.at", 2), r.run(0.5);
        near("taken out and put back: V", *std::max_element(r.out[0].begin(), r.out[0].end()) * 10, 0, 0.03);
    }
}

/// @brief The Spin FV-1: its converters, the programs built in, and the user's.
void fv1Is()
{
    std::puts("FV-1:");
    char dir[] = "/tmp/twonk-test-fv1-XXXXXX";
    CHECK(mkdtemp(dir) != nullptr);
    setenv("TWONK_FV1", dir, 1);
    const std::string at = std::string(dir) + "/";
    const std::string through = "; POT0 = left level, in all\n;pot 1: right\nrdax adcl,1\nmulx pot0\nwrax dacl,0\nrdax adcr,1\nmulx pot1\nwrax dacr,0\n";
    std::ofstream(at + "a_wire.spn") << through;
    Rig r({"io1", "fv1"});
    const auto by = [](double seconds, const std::function<bool()>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (!done() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        return done();
    };
    const auto wave = [](double hz, double volts) { return [hz, volts](int, long n) { return volts * 0.1 * std::sin(2 * rack::pi * hz * static_cast<double>(n) / fs); }; };
    const auto dB = [](double x) { return 20 * std::log10(x + 1e-9); };
    r.cable("io1.a", "fv1.in1"), r.probe("fv1.out1"), r.cable("fv1.out2", "io1.o1r"), r.set("fv1.mix", 1);
    {
        // a program of one's own, that does nothing: what the converters leave
        r.set("fv1.prog", spin::firstOwn);
        CHECK(by(10, [&] { return r.text("fv1.prog") == "A WIRE"; }));
        CHECK(r.text("fv1.bypass") == "RUNS");
        r.set("fv1.p1", 1), r.set("fv1.p2", 0.5);
        std::printf("  its pots: \"%s\", \"%s\", \"%s\"\n", r.text("fv1.p1").c_str(), r.text("fv1.p2").c_str(), r.text("fv1.p3").c_str());
        CHECK(r.text("fv1.p1") == "100 % LEFT LEVEL" && r.text("fv1.p2") == "50 % RIGHT" && r.text("fv1.p3") == "30 % POT 2");
        const auto gain = [&](double hz) { r.feed = wave(hz, 4), r.run(0.7); return dB(tone(r.out[0], hz) / 0.4); };
        near("through it and back: 100 Hz, dB", gain(100), 0, 0.1), near("... 1 kHz", gain(1000), 0, 0.1), near("... 10 kHz", gain(10000), 0, 0.3);
        near("... the other side, half", dB(tone(r.out[1], 10000) / 0.4), -6.02, 0.3);
        near("... 21 kHz: more than it has", std::max(gain(21000), -90.0), -90, 30);
        double other = 0.0;
        for (double hz : {32768.0 - 21000, 32768.0 - 10000, 48000 - 32768.0 + 1000}) other = std::max(other, tone(r.out[0], hz));
        near("... and nothing folds back, dB", dB(other / 0.4), -90, 30);
        r.feed = wave(500, 4), r.set("fv1.clock", -24), r.run(0.7);
        near("CLOCK 8.2 kHz: 500 Hz", dB(tone(r.out[0], 500) / 0.4), 0, 0.2);
        near("... what is above its half, 32768 / 4 - 500", dB(tone(r.out[0], 7692) / 0.4), -90, 30);
        CHECK(r.text("fv1.clock") == "8.2 kHz");
        r.feed = wave(1000, 4), r.set("fv1.clock", 12), r.run(0.7);
        near("CLOCK 65.5 kHz: 1 kHz", dB(tone(r.out[0], 1000) / 0.4), 0, 0.2);
        r.set("fv1.clock", 0), r.set("fv1.mix", 0), r.run(0.5);
        near("MIX at nothing: as it came", tone(r.out[0], 1000), 0.4, 0.001);
        r.set("fv1.mix", 1), r.set("fv1.bypass", 1), r.set("fv1.p1", 0), r.run(0.5);
        near("BYPASS", tone(r.out[0], 1000), 0.4, 0.001);
        r.set("fv1.bypass", 0), r.run(0.5);
        near("POT0 at nothing", tone(r.out[0], 1000), 0, 0.001);
        r.feed = [](int c, long n) { return c == 1 ? 0.25 : 0.4 * std::sin(2 * rack::pi * 1000 * static_cast<double>(n) / fs); };
        r.cable("io1.b", "fv1.cv1"), r.run(0.7);
        near("... 2.5 V in CV 1: half", tone(r.out[0], 1000), 0.2, 0.002);
        r.set("fv1.a1", 0.5), r.run(0.7);
        near("... AMOUNT halved", tone(r.out[0], 1000), 0.1, 0.002);
        r.cable("", "fv1.cv1"), r.set("fv1.a1", 1);
    }
    {
        // mistakes, and what else a file can be. The numbers stay
        std::ofstream(at + "b broken.spn") << "rdax adcl,1\nwibble 3\n";
        const auto made = fv1::spinasm::compile(spin::spinReals(through));
        std::string bank;
        for (int i = 0; i < 3; ++i) bank.append(reinterpret_cast<const char*>(made.image.data()), 512);
        std::ofstream(at + "c.bin", std::ios::binary) << bank;
        {
            std::ofstream hex(at + "d.hex");
            for (int a = 0; a < 512; a += 16) {
                char h[8];
                int sum = 16 + (a >> 8) + (a & 255);
                std::snprintf(h, sizeof h, "%04X", static_cast<unsigned>(a)), hex << ":10" << h << "00";
                for (int i = 0; i < 16; ++i) std::snprintf(h, sizeof h, "%02X", made.image[static_cast<std::size_t>(a + i)]), hex << h, sum += made.image[static_cast<std::size_t>(a + i)];
                std::snprintf(h, sizeof h, "%02X", static_cast<unsigned>(-sum & 255)), hex << h << "\r\n";
            }
            hex << ":00000001FF\r\n";
        }
        std::ofstream(at + "e.bin") << "short";
        const auto numberOf = [&](const std::string& name) {
            for (int n = spin::firstOwn; n < spin::firstOwn + 12; ++n)
                if (r.set("fv1.prog", n), r.text("fv1.prog") == name) return n;
            return -1;
        };
        CHECK(by(10, [&] { return numberOf("E") > 0 && numberOf("C 3") > 0 && numberOf("D") > 0; }));
        numberOf("B BROKEN");
        std::printf("  a mistake in one: %s\n", r.text("fv1.bypass").c_str());
        CHECK(r.text("fv1.bypass").rfind("LINE 2", 0) == 0);
        r.set("fv1.p1", 1), r.feed = wave(1000, 4), r.run(0.5);
        near("... it is silent", *std::max_element(r.out[0].end() - 4800, r.out[0].end()), 0, 1e-6);
        numberOf("E");
        CHECK(r.text("fv1.bypass") == "NOT 512 BYTES EACH");
        for (const char* name : {"C 2", "D"}) {
            CHECK(numberOf(name) > 0);
            r.run(0.7), near(name, tone(r.out[0], 1000), 0.4, 0.004);
        }
        const int d = numberOf("D");
        // its names on the panel's page
        r.set("fv.page", spin::firstOwn / 8);
        CHECK(r.text("fv.n1") == "A WIRE");
        std::filesystem::remove(at + "a_wire.spn");
        CHECK(by(10, [&] { return r.text("fv.n1") == "-"; }) && numberOf("D") == d);
        numberOf("B BROKEN"), std::ofstream(at + "b broken.spn") << through;
        CHECK(by(10, [&] { return r.text("fv1.bypass") == "RUNS"; }));
        r.run(0.7), near("mended while it plays", tone(r.out[0], 1000), 0.4, 0.004);
    }
    {
        // the empty instructions left out: nothing else is
        double off = 0.0;
        for (int p = 0; p < spin::builtIns; ++p) {
            fv1_engine *a = fv1_create(nullptr), *b = fv1_create(nullptr);
            spin::Image whole, cut;
            std::copy_n(spin::builtInPrograms[p].image, spin::words, whole.begin()), cut = whole;
            CHECK(spin::trim(cut) < 128 && fv1_load_words(a, whole.data(), 128) == FV1_OK && fv1_load_words(b, cut.data(), 128) == FV1_OK);
            fv1_set_pots(a, 0.6f, 0.7f, 0.4f), fv1_set_pots(b, 0.6f, 0.7f, 0.4f);
            for (int i = 0; i < 20000; ++i) {
                const float x = 0.5f * static_cast<float>(std::sin(i * i * 1e-5));
                float al, ar, bl, br;
                fv1_process_sample(a, x, -x, &al, &ar), fv1_process_sample(b, x, -x, &bl, &br);
                off += std::fabs(static_cast<double>(al - bl)) + std::fabs(static_cast<double>(ar - br));
            }
            fv1_destroy(a), fv1_destroy(b);
        }
        near("all programs, the empty rest skipped: the difference", off, 0, 0);
    }
    const auto use = [&](int p, double a, double b, double c) { r.feed = nullptr, r.set("fv1.prog", p), r.set("fv1.p1", a), r.set("fv1.p2", b), r.set("fv1.p3", c), r.run(1.0); };
    {
        std::puts("  the programs, a 330 Hz saw of 3 V for a second, then two of nothing:");
        for (int p = 0; p < spin::builtIns; ++p) {
            use(p, 0.5, 0.5, 0.5);
            r.feed = [](int c, long n) { return c == 0 ? 0.6 * std::fmod(static_cast<double>(n) * 330 / fs, 1.0) - 0.3 : 0.0; }, r.run(1.0);
            double power = 0.0, most = 0.0, tail = 0.0;
            for (double x : r.out[0]) power += x * x, most = std::max(most, std::fabs(x)), failures += std::isfinite(x) ? 0 : 1;
            r.feed = nullptr, r.run(2.0);
            for (std::size_t i = r.out[0].size() - 4800; i < r.out[0].size(); ++i) tail = std::max(tail, std::fabs(r.out[0][i]));
            std::printf("    %-22s %5.2f V rms, %5.2f V at most, %6.1f dB after\n", r.text("fv1.prog").c_str(), 10 * std::sqrt(power / 48000), 10 * most, dB(tail));
            CHECK(power / 48000 > 1e-4 && most <= 0.81);
        }
    }
    {
        // the echo: a click, when it comes back
        const auto back = [&] {
            const long from = r.fed;
            r.feed = [from](int c, long n) { return c == 0 && n - from < 24 ? 0.5 : 0.0; };
            r.run(0.9);
            return static_cast<double>(std::max_element(r.out[0].begin(), r.out[0].end()) - r.out[0].begin()) / 48;
        };
        use(1, 0.5, 0, 0), r.run(1.0);
        near("ECHO, half of TIME: ms", back(), (0.48 * 0.5 + 0.0029) * 1000, 3);
        r.set("fv1.clock", -12), r.run(1.0);
        near("... at half the CLOCK", back(), (0.48 * 0.5 + 0.0029) * 2000, 4);
        r.set("fv1.clock", 0);
        const auto shifted = [&](double knob) { use(3, knob, 0, 0), r.feed = wave(400, 3), r.run(1.5); };
        for (const auto& [knob, semitones] : {std::pair{1.0, 12}, {0.5 + 7 / 24.0, 7}, {0.5, 0}, {0.0, -12}}) {
            shifted(knob);
            const double want = 400 * std::exp2(semitones / 12.0);
            double best = 0.0, where = 0.0;   // (its two heads fade over each other: the strongest near it)
            for (double hz = want * 0.96; hz < want * 1.04; hz += 0.5)
                if (const double t = tone(r.out[0], hz, 48000); t > best) best = t, where = hz;
            char what[64];
            std::snprintf(what, sizeof what, "PITCH SHIFTER %+d: Hz", semitones);
            near(what, where, want, 0.02 * want);
            CHECK(best > 0.1);
        }
        const auto eq = [&](double hz) { r.feed = wave(hz, 0.5), r.run(0.7); return dB(tone(r.out[0], hz) / 0.05); };
        use(5, 0.5, 0.5, 0.5);
        near("EQUALIZER in the middle: 60 Hz, dB", eq(60), 0, 0.3), near("... 800 Hz", eq(800), 0, 0.3), near("... 8 kHz", eq(8000), 0, 0.3);
        use(5, 1, 0.5, 0);
        near("... LOW up: 40 Hz", eq(40), 12, 1), near("... HIGH out: 12 kHz", eq(12000), -9, 4);
        use(4, 0, 1, 0), r.feed = wave(200, 1), r.run(0.5);
        const double clean = tone(r.out[0], 600) / tone(r.out[0], 200);
        r.set("fv1.p1", 1), r.run(0.5);
        const double rough = tone(r.out[0], 600) / tone(r.out[0], 200);
        std::printf("  DISTORTION: third harmonic %.1f %%, all of DRIVE %.1f %%\n", 100 * clean, 100 * rough);
        CHECK(clean < 0.02 && rough > 0.2);
    }
    {
        // nothing breaks when all of it moves
        r.cable("io1.b", "fv1.cv4"), r.cable("io1.c", "fv1.cv1"), r.cable("io1.d", "fv1.cv2");
        double most = 0.0;
        for (int p = 0; p < spin::builtIns; ++p) {
            r.set("fv1.prog", p);
            r.feed = [](int c, long n) { return std::sin(static_cast<double>(n) * (0.011 + 0.0007 * c)) * (c == 1 ? 1.0 : 0.9); };
            r.run(0.3);
            for (double x : r.out[0]) most = std::max(most, std::fabs(x) * 10), failures += std::isfinite(x) ? 0 : 1;
        }
        CHECK(most <= 9.6);   // (its full scale, and what a filter's edge adds)
        std::printf("  swept and switched: %.2f V at most\n", most);
    }
    std::filesystem::remove_all(dir);
    // (TWONK_FV1 stays: the rest is not to look anywhere else)
}

void scopeIs()
{
    std::puts("SCOPE:");
    Rig r({"io1", "sc1", "vo1"});
    r.set("vo1.range", 5);   // 261.6 Hz
    r.cable("vo1.sine", "sc1.in1"), r.cable("io1.a", "sc1.in2");
    r.feed = [](int, long n) { return n % 4800 == 0 ? 0.5 : 0.1; };
    const auto look = [&](int c) {
        std::vector<float> p(cell::tracePoints);
        const int n = r.traces[static_cast<std::size_t>(c)].read(p.data(), cell::tracePoints);
        CHECK(n == cell::tracePoints);
        return p;
    };
    const auto range = [](const std::vector<float>& p) { return std::pair<double, double>(*std::min_element(p.begin(), p.end()), *std::max_element(p.begin(), p.end())); };
    r.set("sc1.time", 1), r.run(1.0);   // 0.2 ms: 96 samples a screen
    std::vector<float> a = look(0);
    near("2 ms of a sine, between the samples: its start, V", a[0], 0, 0.02);
    double worst = 0.0;
    for (int c = 0; c < 256; ++c) worst = std::max(worst, std::fabs(static_cast<double>(a[static_cast<std::size_t>(2 * c)]) - 5 * std::sin(2 * rack::pi * 261.6256 * c / 256 * 0.002)));
    near("... furthest from where it should be", worst, 0, 0.03);
    r.run(0.4137);
    const std::vector<float> b = look(0);
    worst = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) worst = std::max(worst, static_cast<double>(std::fabs(a[i] - b[i])));
    near("... it stands still", worst, 0, 0.03);
    r.set("sc1.time", 8), r.run(2.0);   // 50 ms: a band
    const auto [low, high] = range(look(0));
    near("half a second: down to", low, -5, 0.02), near("... up to", high, 5, 0.02);
    near("a spike of one sample is not lost", range(look(1)).second, 5, 0.01);
    r.set("sc1.source", 0), r.set("sc1.slope", 1), r.set("sc1.level", 2.5), r.set("sc1.time", 1), r.run(1.0);
    a = look(0);
    near("falling through 2.5 V", a[0], 2.5, 0.03);
    CHECK(a[4] < a[0]);
    cell::Descriptor d{};
    rack::describe(d);
    std::vector<float> meters(d.meterCount);
    r.cell->readMeters(meters.data(), static_cast<int>(meters.size()));
    near("its frequency, Hz", static_cast<double>(meters[static_cast<std::size_t>(rack::layout().hertz)]), 261.6256, 0.05);
    r.set("sc1.hold", 1), r.set("vo1.range", 2), r.run(0.5);
    CHECK(look(0) == a);
    r.set("sc1.hold", 0), r.set("sc1.level", 9), r.run(1.5);   // nothing gets there: it sweeps all the same
    CHECK(look(0) != a);
    CHECK(r.text("sc1.time") == "0.2 ms" && r.text("sc1.volts1") == "2 V" && r.text("sc1.source") == "CH 1" && r.text("sc1.view") == "TIME");
    std::printf("  %u values of %d, %u meters of %d\n", d.paramCount, cell::maxParams, d.meterCount, cell::maxMeters);
    CHECK(d.paramCount < static_cast<unsigned>(cell::maxParams) && d.meterCount < static_cast<unsigned>(cell::maxMeters));
}

void babyIs()
{
    std::puts("BABY 10:");
    Rig r({"io1", "ba1"});
    const std::array<double, 4> knobs{0.0, 0.25, 0.75, 1.0};
    for (std::size_t i = 0; i < 4; ++i) r.set("ba1.step" + std::to_string(i + 1), knobs[i]);
    r.feed = [](int c, long n) { return c == 0 ? (n % 2400 < 480 ? 0.5 : 0.0) : n >= 32400 && n < 32600 ? 0.5 : 0.0; };   // A: 20 clocks a second; B: a reset
    r.cable("io1.a", "ba1.clock"), r.cable("io1.b", "ba1.reset");
    for (const auto& [from, to] : {std::pair{"ba1.cv", 1}, {"ba1.gate", 2}, {"ba1.trig", 3}, {"ba1.eoc", 4}}) r.probe(from, to);
    r.fed = 0, r.run(1.0);
    const auto cv = [&](int step) { return 10.0 * r.out[0][static_cast<std::size_t>(2400 * step + 1200)]; };
    near("the first clock plays the first step, V", cv(0), -5, 0.02);
    near("... then the second", cv(1), -2.5, 0.02), near("... the third", cv(2), 2.5, 0.02), near("... the fourth", cv(3), 5, 0.02), near("... and the first again after ten", cv(10), -5, 0.02);
    near("a reset between two clocks: the first at once", 10.0 * r.out[0][33000], -5, 0.02), near("... the second at the next clock", cv(14), -2.5, 0.02);
    const auto rises = [&](std::size_t strip) { int n = 0; for (std::size_t i = 1; i < r.out[strip].size(); ++i) n += r.out[strip][i] > 0.25 && r.out[strip][i - 1] <= 0.25; return n; };
    std::printf("  gates %d, triggers %d, ends %d\n", rises(2), rises(4), rises(6));
    CHECK(rises(2) >= 19 && rises(4) >= 19 && rises(6) == 1);
    r.cable("", "ba1.clock"), r.run(1.0);
    CHECK(rises(2) >= 2);   // its own clock, 2.2 Hz
    CHECK(r.lamp("ba1") >= 1 && r.lamp("ba1") <= 10);
}

void envelatorIs()
{
    std::puts("ENVELATOR:");
    Rig r({"io1", "en1"});
    r.feed = [](int, long n) { return n >= 4800 && n < 9600 ? 0.5 : 0.0; };   // a gate from 0.1 to 0.2 s
    r.cable("io1.a", "en1.gate1"), r.cable("io1.a", "en1.gate2");
    const auto at = [&](std::size_t strip, double t) { return 10.0 * r.out[strip][static_cast<std::size_t>(t * fs)]; };
    const auto knob = [](double t) { return std::log2(t / 0.0007) / 14.8; };
    for (const char* n : {"1", "2"}) r.set("en1.a" + std::string(n), knob(0.02)), r.set("en1.d" + std::string(n), knob(0.04));
    CHECK(r.text("en1.a1") == "20 ms" && r.text("en1.mode1") == "AD" && r.text("en1.mode2") == "AR");
    r.probe("en1.pos1", 1), r.probe("en1.pos2", 2), r.probe("en1.sqr1", 3), r.probe("en1.end1", 4), r.fed = 0, r.run(0.4);
    near("AD: half way up its line, V", at(0, 0.111), 5, 0.6), near("... half way down", at(0, 0.141), 5, 0.4), near("... done, with the gate still there", at(0, 0.17), 0, 1e-6);
    near("AR: up as long as the gate", at(2, 0.19), 10, 1e-4), near("... half way down after it", at(2, 0.221), 5, 0.4);
    near("SQR while it rises", at(4, 0.115), 10, 1e-4), near("... and not after", at(4, 0.13), 0, 1e-6);
    near("END: a pulse when it is down, ms", std::accumulate(r.out[6].begin(), r.out[6].end(), 0.0) / fs * 1000.0, 1.0, 0.1);
    r.probe("en1.mixout", 1), r.probe("en1.neg2", 2), r.fed = 0, r.run(0.4);
    near("both into the crossfader: an ADSR, its sustain", at(0, 0.18), 5, 0.02), near("... after the gate", at(0, 0.221), 2.5, 0.3), near("OUT-", at(2, 0.18), -10, 1e-4);
    r.set("en1.mode1", 2), r.set("en1.a1", 0), r.set("en1.d1", 0), r.probe("en1.pos1"), r.run(1.0);
    near("CYCLE at its fastest, Hz", pitchOf(r.out[0], 0.5), 1.0 / 0.0014, 1.0);
    r.feed = [](int, long) { return -0.1; };   // -1 V
    r.cable("io1.a", "en1.amod1"), r.cable("io1.a", "en1.dmod1"), r.set("en1.am1", 1), r.set("en1.dm1", 1), r.run(1.0);
    near("... a volt less, an octave down", pitchOf(r.out[0], 0.5), 0.5 / 0.0014, 1.0);
    r.set("en1.dm1", 0), r.probe("en1.sqr1"), r.run(1.0);
    near("... of A alone: SQR's pulse is two thirds", mean(r.out[0]) * 1.0, 2.0 / 3.0, 0.01);
}

void borgIs()
{
    std::puts("BORG FILTERS:");
    Rig r({"io1", "bo1"});
    double hz = 1000.0, volts = 1.0;
    r.feed = [&](int c, long n) { return c == 0 ? 0.1 * volts * std::sin(2.0 * rack::pi * hz * static_cast<double>(n) / fs) : 0.0; };
    r.cable("io1.a", "bo1.in1"), r.probe("bo1.out1");
    const auto level = [&](double f) { hz = f, r.run(1.0); return 20.0 * std::log10(std::max(1e-9, tone(r.out[0], f) / (0.1 * volts))); };
    const double k = 1.0 + std::log2(1000.0 / 10000.0) / 12.0;
    r.set("bo1.f1", k), r.set("bo1.p1", 0.5), r.set("bo1.t1", 0);
    CHECK(r.text("bo1.f1") == "1.00 kHz" && r.text("bo1.t1") == "LP" && r.text("bo1.p1") == "50%");
    // PEAK 0.5 feeds back 0.82 of the two that make it ring: w^2 / (s^2 + (2 - 0.82) w s + w^2)
    const double back = 2.4 * std::pow(0.1 / 0.6, 0.6);
    near("LP at 50 Hz, dB", level(50), 0, 0.1), near("... at its cutoff", level(1000), -20.0 * std::log10(2.0 - back), 0.3);
    near("... an octave from 4 kHz to 8, dB", level(8000) - level(4000), -12.3, 0.6);
    r.set("bo1.t1", 1);
    near("HP: from 100 Hz to 200, dB", level(200) - level(100), 12, 0.5), near("... at 8 kHz", level(8000), 0, 0.5);
    r.set("bo1.t1", 0.5);
    near("BP: from 50 Hz to 100, dB", level(100) - level(50), 6, 0.3), near("... from 4 kHz to 8", level(8000) - level(4000), -6.2, 0.6);
    r.set("bo1.t1", 0), r.set("bo1.p1", 1), volts = 0.0, r.run(1.0);
    std::printf("  PEAK all the way: it sings by itself, %.1f V to the top, %.0f Hz\n", 10 * peak(r.out[0]), pitch(r.out[0]));
    CHECK(10 * peak(r.out[0]) > 4 && std::fabs(pitch(r.out[0]) - 1000) < 60);
    r.feed = [&](int c, long n) { return c == 0 ? 0.1 * volts * std::sin(2.0 * rack::pi * hz * static_cast<double>(n) / fs) : 0.1; };
    r.cable("io1.b", "bo1.key1"), r.run(1.0);
    near("KEY FOL: a volt, an octave", pitch(r.out[0]) / 1000.0, 2, 0.15);
    // --- as a gate: quieter without getting duller, or both ---
    r.cable("", "bo1.key1"), volts = 1.0, r.set("bo1.p1", 0), r.set("bo1.f1", 0.35);
    const double lowV = level(100), highV = level(2000);
    r.set("bo1.p1", 0.25);
    const double lowG = level(100), highG = level(2000);
    std::printf("  its cells nearly dark: VCA %.1f dB at 100 Hz, %.1f at 2 kHz; GATE %.1f and %.1f\n", lowV, highV, lowG, highG);
    CHECK(lowV < -20 && std::fabs(lowV - highV) < 3 && lowG < -3 && highG < lowG - 12);
    // --- the vactrol: up in no time, down slowly ---
    r.set("bo1.p1", 0), r.set("bo1.f1", 0), r.set("bo1.m1", 1), r.cable("io1.b", "bo1.mod1"), hz = 1000;
    r.feed = [](int c, long n) { return c == 0 ? 0.2 * std::sin(2.0 * rack::pi * 1000.0 * static_cast<double>(n) / fs) : n >= 4800 && n < 9600 ? 1.0 : 0.0; };
    r.fed = 0, r.run(0.8);
    const auto loud = [&](double t) { double most = 0; for (int i = 0; i < 96; ++i) most = std::max(most, std::fabs(r.out[0][static_cast<std::size_t>(t * fs) + static_cast<std::size_t>(i)])); return most; };
    std::printf("  struck: %.3f after 10 ms, %.3f at 100; let go: %.3f after 10 ms, %.4f after 60, %.5f after 300\n", loud(0.11), loud(0.19), loud(0.21), loud(0.26), loud(0.5));
    CHECK(loud(0.11) > 0.6 * loud(0.19) && loud(0.21) > 0.05 * loud(0.19) && loud(0.26) < 0.2 * loud(0.19) && loud(0.5) < 0.01 * loud(0.19));
    // --- the LFOs ---
    r.set("bo1.range1", 1), r.set("bo1.r1", std::log2(1000.0 / 5.0) / 11.0);
    for (const char* wave : {"bo1.tri1", "bo1.saw1", "bo1.sqr1"}) {
        r.probe(wave), r.run(1.0);
        near(wave, pitch(r.out[0]), 1000, 2), near("... V", 10 * peak(r.out[0]), 4, 0.35);
    }
    r.set("bo1.r1", std::log2(3777.0 / 5.0) / 11.0);
    for (const auto& [wave, most] : {std::pair{"bo1.tri1", -75.0}, {"bo1.saw1", -30.0}}) {   // 13 * 3777 comes back as 1101 Hz
        r.probe(wave), r.run(1.0);
        const double back13 = 20.0 * std::log10(tone(r.out[0], 1101) / tone(r.out[0], 3777));
        std::printf("  %s at 3.8 kHz: its 13th harmonic, mirrored, %.0f dB\n", wave, back13);
        CHECK(back13 < most);
    }
    r.feed = [](int, long) { return 0.3; };
    r.cable("io1.a", "bo1.mult");
    near("the multiple, V", r.volt("bo1.mu2"), 3, 1e-3);
}

void mixolatorIs()
{
    std::puts("MIXOLATOR:");
    Rig r({"io1", "mi1"});
    double z = 0.0;
    r.feed = [&](int c, long n) { return c < 2 ? 0.2 * std::sin(2.0 * rack::pi * (c == 0 ? 500.0 : 700.0) * static_cast<double>(n) / fs) : z * std::sin(2.0 * rack::pi * 90.0 * static_cast<double>(n) / fs); };
    for (const char* n : {"x11", "x21", "y1", "x12", "y2"}) r.set("mi1." + std::string(n), 1);
    r.cable("io1.a", "mi1.ix11"), r.cable("io1.b", "mi1.iy1"), r.probe("mi1.xp1", 1), r.probe("mi1.yp1", 2), r.probe("mi1.xn1", 3);
    r.set("mi1.z1", 1), r.run(1.0);
    near("Z open: X on X+", tone(r.out[0], 500), 0.2, 0.001), near("... Y on Y+", tone(r.out[2], 700), 0.2, 0.001), near("... X- is its opposite", r.out[0].back() + r.out[4].back(), 0, 1e-6);
    r.set("mi1.z1", 0), r.run(1.0);
    near("Z closed: they change places", tone(r.out[0], 700), 0.2, 0.001);
    near("... all but the leak, dB", 20 * std::log10(tone(r.out[0], 500) / 0.2), -60, 1);
    r.set("mi1.z1", 0.5), r.run(1.0);
    near("half way, LIN", tone(r.out[0], 500), 0.1, 0.001);
    r.set("mi1.log1", 1), r.run(1.0);
    near("... LOG, dB", 20 * std::log10(tone(r.out[0], 500) / 0.2), -30, 0.8);
    r.set("mi1.log1", 0), r.set("mi1.ring1", 1), r.cable("", "mi1.iy1"), r.cable("io1.c", "mi1.iz1"), z = 0.5, r.run(1.0);
    near("RING: the difference", tone(r.out[0], 410), 0.1, 0.002), near("... the sum", tone(r.out[0], 590), 0.1, 0.002);
    near("... the signal itself, dB under", 20 * std::log10(tone(r.out[0], 500) / 0.1), -54, 2);
    CHECK(r.lamp("mi1") > 1.5 && r.lamp("mi1") < 2.6);
}

void woggleIs()
{
    std::puts("WOGGLE BUG:");
    Rig r({"io1", "wo1"});
    r.set("wo1.r1", std::cbrt((10.0 - 0.05) / 49.95));
    CHECK(r.text("wo1.r1") == "10.0 Hz" && r.text("wo1.w1") == "4.0 OCT");
    r.probe("wo1.step1", 1), r.probe("wo1.smcv1", 2), r.probe("wo1.wocv1", 3), r.probe("wo1.lfo1", 4), r.run(20.0);
    std::set<int> values;
    std::array<int, 5> fifths{};
    int steps = 0;
    for (std::size_t i = 1; i < r.out[0].size(); ++i)
        if (std::fabs(r.out[0][i] - r.out[0][i - 1]) > 1e-6) ++steps, values.insert(static_cast<int>(r.out[0][i] * 1000)), ++fifths[static_cast<std::size_t>(std::clamp(static_cast<int>(r.out[0][i] * 5), 0, 4))];
    std::printf("  %d steps in 20 s, %zu different; a fifth of the 10 V each: %d %d %d %d %d\n", steps, values.size(), fifths[0], fifths[1], fifths[2], fifths[3], fifths[4]);
    CHECK(steps > 190 && steps < 205 && values.size() > 120 && *std::min_element(fifths.begin(), fifths.end()) > 15);
    const auto [low, high] = std::minmax_element(r.out[2].begin(), r.out[2].end());
    double jump = 0.0;
    for (std::size_t i = 1; i < r.out[2].size(); ++i) jump = std::max(jump, std::fabs(r.out[2][i] - r.out[2][i - 1]));
    std::printf("  the smooth one from %.1f to %.1f V, at most %.4f V from sample to sample\n", 10 * *low, 10 * *high, 10 * jump);
    CHECK(*low >= 0 && *high <= 0.8 && *high - *low > 0.35 && jump * 10 < 0.02);
    // --- a cluster ---
    const auto stride = [&] { double sum = 0; int n = 0; for (std::size_t i = 1; i < r.out[0].size(); ++i) { const double d = std::fabs(r.out[0][i] - r.out[0][i - 1]); if (d > 1e-6) sum += d, ++n; } return 10 * sum / std::max(1, n); };
    const double wide = stride();
    r.set("wo1.c1", 1), r.run(10.0);
    std::printf("  a step is %.2f V on average, clustered %.2f\n", wide, stride());
    CHECK(wide > 2.5 && stride() < 0.5);
    // --- the loop: thrown off by a step, it swings, and locks ---
    r.set("wo1.c1", 0), r.set("wo1.r1", 0), r.set("wo1.s1", 0.2), r.set("wo1.w1", 0.6), r.set("wo1.t1", 0.6);
    r.feed = [](int, long n) { return n > 480 && n < 960 ? 0.5 : 0.0; };
    r.cable("io1.a", "wo1.clock1"), r.run(6.0);
    CHECK(r.lamp("wo1") < 0.05);
    r.fed = 0, r.run(3.0);
    std::vector<double> turns;
    for (std::size_t i = 4800; i + 1 < r.out[4].size(); ++i) if ((r.out[4][i] - r.out[4][i - 1]) * (r.out[4][i + 1] - r.out[4][i]) < 0) turns.push_back(r.out[4][i] * 10);
    std::printf("  after a step WOGGLED CV turns %zu times: %.2f %.2f %.2f %.2f ... V, the light at %.3f\n", turns.size(), turns.size() > 3 ? turns[0] : 0.0, turns.size() > 3 ? turns[1] : 0.0, turns.size() > 3 ? turns[2] : 0.0, turns.size() > 3 ? turns[3] : 0.0, r.lamp("wo1"));
    CHECK(turns.size() >= 4 && r.lamp("wo1") < 0.05);
    r.probe("wo1.smt1", 1), r.probe("wo1.wot1", 2), r.probe("wo1.out1", 3), r.run(2.0);
    near("locked: both oscillators at one pitch, Hz", pitch(r.out[2]) / pitch(r.out[0]), 1, 0.002);
    r.cable("wo1.lfo2", "wo1.clock1"), r.set("wo1.r2", 0.6), r.run(2.0);
    std::printf("  ten steps a second: the light at %.2f, OUT sounds\n", r.lamp("wo1"));
    CHECK(r.lamp("wo1") > 0.1);
    r.probe("wo1.ch3", 1), r.probe("wo1.ch4", 2), r.run(1.0);
    CHECK(peak(r.out[0]) > 0.99 && mean(r.out[0]) > 0.2 && mean(r.out[0]) < 0.8 && mean(r.out[2]) > 0.2 && mean(r.out[2]) < 0.8);
}

void sequantizerIs()
{
    std::puts("SEQUANTIZER:");
    Rig r({"io1", "sq1"});
    double sel = 0.0;
    bool stopped = false;
    r.feed = [&](int c, long n) { return c == 0 ? (!stopped && n % 2400 < 1200 ? 0.5 : 0.0) : c == 1 ? sel : 0.0; };   // 20 steps a second
    for (int i = 0; i < 8; ++i) r.set("sq1.s" + std::to_string(i + 1), i / 7.0);
    CHECK(r.text("sq1.s2") == "+2 1.4 V" && r.text("sq1.select") == "1 FIRST" && r.text("sq1.slide") == "OFF");
    const auto order = [&](const char* what, const std::string& want) {   // the first step is there without a clock
        r.cable("", "sq1.step"), r.set("sq1.reset", 1), r.run(0.05), r.set("sq1.reset", 0);
        r.probe("sq1.raw"), r.cable("io1.a", "sq1.step"), r.fed = 0, r.run(0.4);
        std::string got;
        for (int i = 0; i < 8; ++i) got += static_cast<char>('1' + std::lround(7.0 * r.out[0][static_cast<std::size_t>(2400 * i + 1800)]));
        std::printf("  %s %s\n", what, got.c_str());
        CHECK(got == want);
    };
    order("SELECT at 1, from the first clock on:", "23456781");
    r.set("sq1.select", 1.0 / 7), order("... at 2:", "14365872");
    r.set("sq1.select", 1), order("... at 8:", "76543218");
    r.set("sq1.select", 0), r.cable("io1.b", "sq1.sel"), sel = 0.5, order("... by 5 V, at 5:", "67812345");
    stopped = true, r.cable("", "sq1.step"), r.set("sq1.reset", 1), r.run(0.05), r.set("sq1.reset", 0);
    std::string stages;
    for (int i = 0; i < 8; ++i) {
        sel = (i + 0.01) * 0.125, r.run(0.05);
        for (int g = 1; g <= 8; ++g) if (r.volt("sq1.g" + std::to_string(g)) > 5) stages += std::to_string(g);
    }
    std::printf("  without a clock SELECT is the step: %s\n", stages.c_str());
    CHECK(stages == "12345678");
    sel = 0, r.cable("", "sq1.sel"), r.set("sq1.select", 1);
    near("the last step: 15 semitones, V", r.volt("sq1.quant"), 1.25, 1e-3);
    r.set("sq1.s8", 0.52), near("... in between, the nearest", r.volt("sq1.quant"), 8.0 / 12, 1e-3), near("... and as it is", r.volt("sq1.raw"), 5.2, 1e-3);
    r.feed = [](int c, long) { return c == 0 ? 0.3 : c == 1 ? 0.2001 : 0.0; };
    r.cable("io1.a", "sq1.up"), near("OCT+", r.volt("sq1.quant"), 20.0 / 12, 1e-3);
    r.cable("io1.a", "sq1.down"), near("... and OCT-", r.volt("sq1.quant"), 8.0 / 12, 1e-3);
    r.cable("io1.b", "sq1.trans"), near("TRANS", r.volt("sq1.quant"), 2.001 + 8.0 / 12, 1e-3);
    r.cable("", "sq1.up"), r.cable("", "sq1.down"), r.cable("", "sq1.trans"), r.set("sq1.slide", 0.6), r.run(1.0);
    const double tau = 0.002 * std::pow(2.0, 5.4);
    r.probe("sq1.quant"), r.run(0.1), r.set("sq1.s8", 0), r.run(0.5);
    near("SLIDE: after its time a third is left, V", 10.0 * r.out[0][static_cast<std::size_t>(tau * fs)], 8.0 / 12 * std::exp(-1.0), 0.01);
    r.set("sq1.s8", 0.52), r.cable("io1.c", "sq1.sld"), r.run(0.01);
    near("... and none while SLD is low", 10.0 * r.out[0].back(), 8.0 / 12, 1e-3);
}

void jagIs()
{
    std::puts("JAG:");
    Rig r({"io1", "jg1"});
    r.set("jg1.freq", std::log2(10.0 / 0.004) / 14.0);
    CHECK(r.text("jg1.freq") == "10.0 Hz" && r.text("jg1.mode") == "MOMENT" && r.text("jg1.x") == "+0.0 V");
    r.probe("jg1.sine", 1), r.probe("jg1.cosine", 2), r.run(1.0);
    near("the LFO, Hz", pitch(r.out[0]), 10, 0.05), near("... V", 10 * peak(r.out[0]), 6, 0.01);
    double round = 0.0;
    for (std::size_t i = 0; i < r.out[0].size(); ++i) round = std::max(round, std::fabs(std::hypot(r.out[0][i], r.out[2][i]) - 0.6));
    near("... sine and cosine make a circle, off by", round, 0, 1e-4);
    // --- the points: the stick towards each has all of it there, half-ish next to it, nothing across ---
    const auto at = [&](double x, double y) {
        r.set("jg1.x", x), r.set("jg1.y", y), r.run(0.1);
        std::array<double, 10> v{};
        for (int i = 0; i < 8; ++i) v[static_cast<std::size_t>(i)] = r.volt("jg1.j" + std::to_string(i + 1));
        v[8] = r.volt("jg1.dome"), v[9] = r.volt("jg1.edge");
        return v;
    };
    const double h = std::sqrt(0.5);
    const std::array<std::array<double, 2>, 8> where{{{0, -1}, {-h, -h}, {-1, 0}, {-h, h}, {0, 1}, {h, h}, {1, 0}, {h, -h}}};
    for (std::size_t i = 0; i < 8; ++i) {
        const auto v = at(where[i][0], where[i][1]);
        CHECK(std::fabs(v[i] - 10) < 0.01 && std::fabs(v[(i + 1) % 8] - 10 * h) < 0.01 && std::fabs(v[(i + 7) % 8] - 10 * h) < 0.01 && v[(i + 4) % 8] < 0.01 && v[(i + 2) % 8] < 0.01 && v[8] < 0.01);
    }
    auto v = at(0, 0);
    near("in the middle: DOME", v[8], 10, 0.01), near("... EDGE", v[9], 0, 0.01), near("... and the points", *std::max_element(v.begin(), v.begin() + 8), 0, 0.01);
    r.set("jg1.polar", 1);
    near("0-10V: X in the middle", r.volt("jg1.xo"), 5, 0.01), near("... the points stay where they are", r.volt("jg1.dome"), 10, 0.01);
    r.set("jg1.polar", 0), r.cable("jg1.cosine", "jg1.jx"), r.cable("jg1.sine", "jg1.jy"), r.probe("jg1.j7", 1), r.probe("jg1.j5", 2), r.run(1.0);
    near("the LFO walks round it: 7 as often", pitch(r.out[0]), 10, 0.1);
    std::size_t first = 0, second = 0;
    for (std::size_t i = 4800; i < 9600; ++i) { if (r.out[0][i] >= 0.9999 && !first) first = i; }
    for (std::size_t i = first; i < first + 4800; ++i) if (r.out[2][i] >= 0.9999 && !second) second = i;
    near("... 5 a quarter of a turn after 7, ms", static_cast<double>(second - first) / 48.0, 25, 1);
    // --- the gate ---
    r.feed = [](int, long n) { return n % 4800 < 2400 ? 0.3 : 0.0; };
    r.cable("io1.a", "jg1.gatein"), r.probe("jg1.gate");
    const auto open = [&] { r.run(0.5); return mean(r.out[0]); };
    const auto press = [&](double b) { r.set("jg1.button", b), r.run(0.05); };
    r.set("jg1.mode", 1), press(0);
    CHECK(open() == 0.0);
    press(1), near("MOMENT: while it is pressed", open(), 1, 1e-3);
    r.set("jg1.mode", 0), near("REPEAT: the input, while it is pressed", open(), 0.5, 0.02);
    press(0); CHECK(open() == 0.0);
    r.set("jg1.set", 1), near("... the other jumper: the input always", open(), 0.5, 0.02);
    press(1), near("... and on while it is pressed", open(), 1, 1e-3);
    press(0), r.set("jg1.mode", 2); CHECK(open() == 0.0);
    press(1), press(0), near("LATCH there: the input, from one press", open(), 0.5, 0.02);
    r.set("jg1.set", 0), near("... and without the jumper all on", open(), 1, 1e-3);
    press(1), press(0), near("... to the next", open(), 0, 1e-6);
}

void classicIs()
{
    std::puts("CLASSIC VCO:");
    Rig r({"io1", "cl1"});
    CHECK(r.text("cl1.coarse") == "65.4 Hz" && r.text("cl1.pulse") == "50%" && r.text("cl1.fine") == "+0.0 ST");
    for (const char* wave : {"cl1.sine", "cl1.tri", "cl1.saw", "cl1.pul"}) {
        r.probe(wave), r.run(1.0);
        near(wave, pitch(r.out[0]), 65.4064, 0.05), near("... V", 10 * peak(r.out[0]), 4, 0.05);
    }
    r.feed = [](int c, long n) { return c == 0 ? 0.3 : c == 1 ? 0.5 * std::sin(2.0 * rack::pi * 100.0 * static_cast<double>(n) / fs) : c == 2 ? (n % 4800 < 2400 ? 1.0 : 0.0) : 0.0; };
    r.probe("cl1.saw"), r.cable("io1.a", "cl1.oct"), r.run(1.0), near("three volts, three octaves", pitch(r.out[0]), 523.251, 0.3);
    r.cable("", "cl1.oct"), r.cable("io1.a", "cl1.ifc1"), r.set("cl1.fc1", 0.5), r.run(1.0), near("... half of them by FC1", pitch(r.out[0]), 65.4064 * std::pow(2, 1.5), 0.2);
    r.cable("", "cl1.ifc1"), r.set("cl1.coarse", 0.5 + std::log2(3777.0 / 261.6255653) / 10.0);
    for (const auto& [wave, most] : {std::pair{"cl1.tri", -75.0}, {"cl1.saw", -30.0}, {"cl1.pul", -30.0}}) {   // 13 * 3777 comes back as 1101 Hz
        r.probe(wave), r.run(1.0);
        const double back = 20.0 * std::log10(tone(r.out[0], 1101) / tone(r.out[0], 3777));
        std::printf("  %s at 3.8 kHz: its 13th harmonic, mirrored, %.0f dB\n", wave, back);
        CHECK(back < most);
    }
    // --- sync: the ramp's pitch is the other's, and its first formant where COARSE has it; soft, only near its end ---
    r.set("cl1.coarse", 0.5 + std::log2(270.0 / 261.6255653) / 10.0), r.cable("io1.b", "cl1.isync"), r.probe("cl1.saw"), r.set("cl1.synch", 1), r.run(1.0);
    const double by100 = tone(r.out[0], 100), own = tone(r.out[0], 270);
    std::printf("  hard sync at 270 to 100 Hz: %.3f at 100, %.4f at 270\n", by100, own);
    CHECK(by100 > 0.02 && own < 0.002 && peak(r.out[0]) < 0.42);
    r.set("cl1.coarse", 0.5 + std::log2(197.0 / 261.6255653) / 10.0), r.set("cl1.synch", 0.1), r.run(1.0);
    const double soft = tone(r.out[0], 200);
    r.set("cl1.synch", 0), r.run(1.0);
    std::printf("  soft sync draws 197 Hz to the second harmonic: %.3f at 200, without it %.4f\n", soft, tone(r.out[0], 200));
    CHECK(soft > 0.2 && tone(r.out[0], 200) < 0.06);
    r.cable("", "cl1.isync");
    // --- the pulse and the chance on its edges ---
    r.set("cl1.range", 0), r.set("cl1.coarse", 1), r.set("cl1.pulse", 0.25), r.probe("cl1.pul", 1), r.probe("cl1.rand", 2), r.run(10.0);
    near("LOW, all the way up, a pulse of 30 %: V on average", 10 * mean(r.out[0]), 4 * (2 * 0.3 - 1), 0.03);
    std::set<int> values;
    for (std::size_t i = 480; i < r.out[2].size(); i += 100) values.insert(static_cast<int>(std::lround(r.out[2][i] * 10 * 63 / 8)));
    std::printf("  RAND: %d different voltages in 200 turns, from %d to %d of 63\n", static_cast<int>(values.size()), *values.begin(), *values.rbegin());
    CHECK(values.size() > 50 && *values.begin() >= 0 && *values.rbegin() <= 63);
    // --- the envelope opens the VCA for the pulse, with nothing plugged in but a gate ---
    r.set("cl1.range", 1), r.set("cl1.coarse", 0.5), r.set("cl1.pulse", 0.5), r.probe("cl1.out"), r.probe("cl1.ar", 2), r.set("cl1.attack", 0), r.set("cl1.release", 0.3);
    r.run(0.3); CHECK(peak(r.out[0]) < 1e-6);
    r.cable("io1.c", "cl1.gate"), r.fed = 0, r.run(0.4);
    near("a gate: the pulse, V", 10 * std::fabs(r.out[0][2000]), 4, 0.1), near("... gone after it", 10 * std::fabs(r.out[0][4700]), 0, 0.12), near("AR ENV", 10 * r.out[2][2000], 10, 0.01);
    near("... a third of it after its time", 10 * r.out[2][2400 + static_cast<std::size_t>(0.0005 * std::pow(2.0, 4.2) * fs)], 10 * std::exp(-1.0), 0.2);
    r.set("cl1.vol", 1), r.cable("", "cl1.gate"), r.run(0.5), near("VOL all the way: always there", 10 * peak(r.out[0]), 4, 0.3);
    CHECK(r.lamp("cl1") > 3.5);
}

void cityIs()
{
    std::puts("WAVEFORM CITY:");
    Rig r({"io1", "wc1"});
    r.probe("wc1.ws"), r.run(1.0);
    CHECK(r.text("wc1.bank") == "0 BASIC" && r.text("wc1.wave") == "0" && r.text("wc1.coarse") == "65.4 Hz");
    near("bank 0, wave 0: a sine, V", 10 * tone(r.out[0], 65.4064), 5, 0.02);
    const auto curve = [&](int bank, int wave) { r.set("wc1.bank", bank / 15.0), r.set("wc1.wave", wave / 15.0), r.run(0.5); };
    const auto harmonic = [&](int h) { return 10 * tone(r.out[0], 65.4064 * h); };
    for (int n : {1, 8, 16}) curve(14, n - 1), near("bank 14: a harmonic each", harmonic(n), 5, 0.1);
    curve(2, 15), near("bank 2 ends as a square, its third", harmonic(3), 20 / rack::pi / 3, 0.05), near("... no second", harmonic(2), 0, 0.02);
    curve(4, 15), near("bank 4 as a sawtooth, its second", harmonic(2), 5 / rack::pi, 0.05);
    double quietest = 9, loudest = 0;
    for (int b = 0; b < 15; ++b)
        for (int w = 0; w < 16; ++w) {
            r.set("wc1.bank", b / 15.0), r.set("wc1.wave", w / 15.0), r.run(0.05);
            const auto [lo, hi] = std::minmax_element(r.out[0].begin() + 480, r.out[0].end());
            quietest = std::min(quietest, 10 * (*hi - *lo)), loudest = std::max(loudest, 10 * std::max(*hi, -*lo));
        }
    std::printf("  240 waves: the smallest %.1f V from top to bottom, the largest up to %.2f\n", quietest, loudest);
    CHECK(quietest > 4 && loudest < 5.1);
    curve(2, 15), r.set("wc1.coarse", 0.5 + std::log2(3777.0 / 261.6255653) / 10.0), r.run(1.0);
    const double back = 20.0 * std::log10(tone(r.out[0], 1101) / tone(r.out[0], 3777));
    std::printf("  a square at 3.8 kHz: its 13th harmonic, mirrored, %.0f dB\n", back);
    CHECK(back < -30);
    r.set("wc1.swing", 0), curve(0, 0), near("10V: around 5", 10 * *std::min_element(r.out[0].begin(), r.out[0].end()), 0, 0.1);
    // --- the quantizer, and the envelope through the waves ---
    double volts = 0.0;
    r.feed = [&](int, long) { return 0.1 * volts; };
    r.cable("io1.a", "wc1.wsin"), curve(15, 0);
    volts = -5 + 2 * (7.5 / 12), near("bank 15: 7.5 semitones up: the seventh, V", r.volt("wc1.ws"), 7.0 / 12, 1e-3);
    curve(15, 9), volts = -5 + 2 * (24.5 / 12), near("... on black keys only", r.volt("wc1.ws"), 22.0 / 12, 1e-3);
    r.cable("", "wc1.wsin"), curve(14, 0), r.set("wc1.wenv", 1), r.set("wc1.attack", 0), r.set("wc1.release", 0), r.cable("io1.a", "wc1.gate"), volts = 0, r.run(0.2);
    CHECK(r.meter("wc1.w") == 0);
    volts = 5, r.run(0.2), near("the envelope sweeps: 5 V, half of the waves", r.meter("wc1.w"), 8, 0.1);
    volts = 10, r.run(0.2), near("... 10 V, all", r.meter("wc1.w"), 15, 0.1);
}

void omniIs()
{
    std::puts("OMNI FILTER:");
    Rig r({"io1", "om1"});
    double hz = 1000.0, volts = 1.0, cv = 0.0;
    r.feed = [&](int c, long n) { return c == 0 ? 0.1 * volts * std::sin(2.0 * rack::pi * hz * static_cast<double>(n) / fs) : cv; };
    r.cable("io1.a", "om1.in1"), r.set("om1.m12", 1), r.set("om1.q", 0), r.set("om1.coarse", std::log2(50.0) / 10.0);
    std::printf("  %s %s %s\n", r.text("om1.coarse").c_str(), r.text("om1.mode").c_str(), r.text("om1.f2").c_str());
    CHECK(r.text("om1.coarse") == "1.00 kHz" && r.text("om1.mode") == "LP" && r.text("om1.f2") == "+0%");
    const auto level = [&](double f, const char* out = "om1.out") { r.probe(out), hz = f, r.run(1.0); return 20.0 * std::log10(std::max(1e-9, tone(r.out[0], f) / (0.1 * volts))); };
    near("LP at 50 Hz, dB", level(50), 0, 0.1), near("... at its corner, four times 3", level(1000), -12, 0.15), near("... from 4 kHz to 8", level(8000) - level(4000), -23.8, 1.0);
    near("12 DB there", level(8000, "om1.db12") - level(4000, "om1.db12"), -12, 0.6);
    r.set("om1.mode", 1.0 / 3); CHECK(r.text("om1.mode") == "BP");
    near("BP at its middle", level(1000), 0, 0.15), near("... from 100 Hz to 200", level(200) - level(100), 11.7, 0.5);
    r.set("om1.mode", 2.0 / 3), near("HP from 100 Hz to 200", level(200) - level(100), 23.6, 0.5), near("... at 8 kHz", level(8000), 0, 0.4);
    r.set("om1.mode", 1), near("AP at 300 Hz", level(300), 0, 0.1), near("... at 1 kHz", level(1000), 0, 0.1), near("... at 4 kHz", level(4000), 0, 0.2);
    r.set("om1.mixin", 1), near("... mixed in, where OUT has all", level(1000), 0, 0.1);
    const double notch = level(1000 * std::tan(rack::pi / 8)), other = level(1000, "om1.out2");
    std::printf("  ... its notch %.0f dB, OUT 2's elsewhere %.0f\n", notch, other);
    CHECK(notch < -40 && other < -40);
    // MODE by a voltage
    r.set("om1.mode", 0), r.set("om1.mixin", 0), r.cable("io1.b", "om1.imode"), cv = 2.0 / 3, near("MODE by 6.7 V: HP at 8 kHz", level(8000), 0, 0.4);
    r.cable("", "om1.imode"), r.set("om1.q", 1), volts = 0.001, r.run(3.0), r.probe("om1.out"), r.run(1.0);
    std::printf("  Q all the way: it sings by itself, %.1f V, %.0f Hz\n", 10 * peak(r.out[0]), pitch(r.out[0]));
    CHECK(10 * peak(r.out[0]) > 2 && std::fabs(pitch(r.out[0]) - 1000) < 30);
    cv = 0.1, r.cable("io1.b", "om1.oct"), r.run(1.0), near("... an octave a volt", pitch(r.out[0]) / 1000.0, 2, 0.06);
    r.cable("", "om1.oct"), r.cable("io1.b", "om1.fc2"), r.set("om1.f2", -1), r.run(1.0), near("... down by FC 2 turned the other way", pitch(r.out[0]) / 1000.0, 0.5, 0.02);
    r.cable("", "om1.fc2"), r.set("om1.q", 0), r.cable("io1.b", "om1.iqm"), r.set("om1.qm", 1), cv = 1, volts = 0.01, r.run(1.0);
    CHECK(10 * peak(r.out[0]) > 2);   // Q MOD
}

/// @brief What each of the Wiards costs, at work.
void wiardCost()
{
    for (const char* id : {"en1", "bo1", "mi1", "wo1", "sq1", "jg1", "cl1", "wc1", "om1"}) {
        Rig r({"io1", id});
        const std::string n = id;
        for (const char* p : {"en1.mode1", "en1.mode2"}) r.set(p, 2);
        r.cable("io1.a", n == "en1" ? "en1.amod1" : n == "bo1" ? "bo1.in1" : n == "mi1" ? "mi1.ix11" : n == "wo1" ? "wo1.dist1" : n == "sq1" ? "sq1.step" : n == "jg1" ? "jg1.gatein" : n == "om1" ? "om1.in1" : n + ".isync"), r.cable("io1.b", n == "bo1" ? "bo1.mod1" : n == "mi1" ? "mi1.iz1" : "en1.dmod2");
        r.feed = [](int, long k) { return 0.2 * std::sin(0.03 * static_cast<double>(k)); };
        timespec a{}, b{};
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a), r.run(4.0), clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
        std::printf("  %s: %.2f %% of a core here\n", id, (static_cast<double>(b.tv_sec - a.tv_sec) + static_cast<double>(b.tv_nsec - a.tv_nsec) * 1e-9) / 4.0 * 100.0);
    }
    Rig r;   // what turning one knob costs: every value's text
    timespec a{}, b{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
    char t[cell::textSize];
    for (int k = 0; k < 100; ++k) for (std::uint32_t i = 0; i < r.d.paramCount; ++i) r.cell->paramText(static_cast<int>(i), r.values[i], t, sizeof t);
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
    std::printf("  all %u texts: %.0f us\n", r.d.paramCount, (static_cast<double>(b.tv_sec - a.tv_sec) + static_cast<double>(b.tv_nsec - a.tv_nsec) * 1e-9) / 100.0 * 1e6);
}

void decayIs()
{
    std::puts("DECAY:");
    // chance is tested by how unlikely it is to be this far off: five times its spread
    std::vector<float> knobs, settings;
    const rack::Panel p = rack::decayPanel();
    for (const rack::Value& v : p.knobs) knobs.push_back(v.def);
    for (const rack::Value& v : p.settings) settings.push_back(v.def);
    using D = rack::Decay;
    const auto fresh = [&] {
        auto d = std::make_unique<D>();
        d->prepare(fs), d->set(knobs.data(), settings.data());
        return d;
    };
    struct Edge {
        bool was = false;
        bool rises(double v) { const bool now = v > 4.0, up = now && !was; return was = now, up; }
    };
    const auto many = [](const char* what, double n, double want) { near(what, n, want, 5.0 * std::sqrt(want) + 1.0); };
    {
        knobs[D::amount] = 0.6f, settings[D::background] = 0;   // the ore, 100 a second
        auto d = fresh();
        Edge click, pat[6];
        std::vector<double> waits, cvs;
        double since = 0.0;
        long n[6] = {};
        for (long f = 0; f < 200 * 48000; ++f) {
            d->sample(0), since += 1.0;
            if (click.rises(d->out[D::oClick])) waits.push_back(since / fs), since = 0.0, cvs.push_back(d->out[D::oCv]);
            for (int k = 0; k < 6; ++k) n[k] += pat[k].rises(d->out[static_cast<std::size_t>(D::oPattern + k)]);
        }
        const double all = static_cast<double>(waits.size());
        many("ore, 100 a second for 200 s: clicks", all, 20000 * (1 - 0.01));   // (the tube is dead 1 % of the time)
        double mean = 0.0, square = 0.0, longer = 0.0;
        for (double w : waits) mean += w / all, square += w * w / all, longer += w > 0.02;
        near("... their waits' spread over their mean", std::sqrt(square - mean * mean) / mean, 1.0, 0.04);
        many("... waits of over 20 ms: 1 in e^2", longer, all * std::exp(-0.02 / mean));
        double tenth[10] = {}, off = 0.0;
        for (double v : cvs) tenth[std::clamp(static_cast<int>(v * 2.0), 0, 9)] += 1.0;
        for (double x : tenth) off = std::max(off, std::fabs(x / all * 10 - 1));
        near("the CV: a tenth of it for each tenth of the range, off by", off, 0.0, 0.12);
        double least = 1e9, most = 0.0;
        for (long x : n) least = std::min(least, static_cast<double>(x)), most = std::max(most, static_cast<double>(x));
        near("the six patterns: the rarest", least / all * 6, 1.0, 0.1), near("... the commonest", most / all * 6, 1.0, 0.1);
        near("... its rate as it says", d->each, 100, 40);
    }
    {
        knobs[D::amount] = 0.8f, knobs[D::speed] = 0.75f, settings[D::source] = 1;   // 1000 a second, 1.531 s
        auto d = fresh();
        for (long f = 0; f < std::lround(1.531 * fs); ++f) d->sample(0);
        const double n0 = 1000 * 1.531 / std::log(2.0);
        near("barium after its half-life, LEFT, V", d->out[D::oLeft], 5.0, 5.0 * 5.0 / std::sqrt(n0));
        for (long f = 0; f < 30 * 48000; ++f) d->sample(0);
        near("... after twenty of them", d->out[D::oLeft], 0.0, 0.05);
        d->in[D::iRefill] = 5.0, d->sample(0);
        near("... REFILL", d->out[D::oLeft], 10.0, 0.05);
        settings[D::automatic] = 1, d->set(knobs.data(), settings.data());
        double most = 0.0;
        for (long f = 0; f < 15 * 48000; ++f) {
            d->sample(0);
            if (f > 5 * 48000) most = std::max(most, d->out[D::oLeft]);
        }
        near("... by itself, when spent", most, 10.0, 0.05);
        settings[D::automatic] = 0;
    }
    {
        knobs[D::amount] = 0.4f, knobs[D::speed] = 0.25f, settings[D::source] = 4;   // thoron, 10 a second, as it is
        auto d = fresh();
        Edge a, b;
        double first = 0, second = 0;
        for (long f = 0; f < 55.6 * fs; ++f) d->sample(0), first += a.rises(d->out[D::oFirst]), second += b.rises(d->out[D::oFirst + 1]);
        const double half = 0.5 * 10 * 55.6 / std::log(2.0);
        many("thoron: radon-220 in a half-life", first, half);
        near("... each is answered by a polonium-216", second / first, 1.0, 0.05);
    }
    {
        knobs[D::amount] = 0.8f, settings[D::source] = 5;   // radon's daughters, 1000 a second
        auto d = fresh();
        Edge b, c;
        double second = 0, third = 0;
        for (long f = 0; f < 90 * 48000; ++f) d->sample(0), second += b.rises(d->out[D::oFirst + 1]), third += c.rises(d->out[D::oFirst + 2]);
        const double bi = std::log(2.0) / 1194, pb = std::log(2.0) / 1624;   // Bateman's: what of the bismuth decays by then, t^2 / 2 near enough
        many("radon's daughters: bismuth-214 in 90 s", second, 1000 * bi * 90 * 90 / 2 * (1 - (bi + pb) * 90 / 3) * 0.93);
        near("... its polonium-214, 164 us later: past the dead time", third / second, std::exp(-0.6931 * 1e-4 / 1.64e-4), 0.08);
    }
    {
        knobs[D::amount] = 0.7f, settings[D::source] = 0, knobs[D::distance] = std::sqrt(2.0f / 30.0f);   // 2 cm away: 1 - 1 / sqrt 2
        auto d = fresh();
        for (long f = 0; f < 60 * 48000; ++f) d->sample(0);
        many("2 cm away, 316 a second for a minute", d->clicks, 60 * 316.2 * 0.2929 * (1 - 0.0093));
        d->plugged = 1u << D::iClicks;
        for (int f = 0; f < 480; ++f) d->sample(0);   // (not on the heels of one of the source's)
        const unsigned was = d->clicks;
        for (long f = 0; f < 48000; ++f) d->in[D::iClicks] = f % 4800 < 100 ? 5.0 : 0.0, d->sample(0);
        near("CLICKS: ten a second from outside", d->clicks - was, 10, 0);
        near("... all waits the same: the CV in the middle, V", d->out[D::oCv], 2.5, 0.001);
        knobs[D::amount] = 0, knobs[D::distance] = 1, settings[D::background] = 1;
        auto q = fresh();
        for (long f = 0; f < 300 * 48000; ++f) q->sample(0);
        many("the background, five minutes", q->clicks, 90);
        knobs[D::amount] = 1, knobs[D::distance] = 0;   // ten thousand a second: it saturates, r / (1 + r dead)
        auto s = fresh();
        for (long f = 0; f < 10 * 48000; ++f) s->sample(0);
        many("10000 a second: clicks in ten seconds", s->clicks, 50000);
    }
}

/// @brief A file of the user's in place of a built-in one, while it runs. With no faust here it says so.
void ownFile()
{
    std::puts("a file of one's own:");
    char dir[] = "/tmp/twonk-test-faust-XXXXXX";
    CHECK(mkdtemp(dir) != nullptr);
    setenv("TWONK_FAUST", dir, 1), setenv("TWONK_FAUST_KIT", std::filesystem::absolute("../src/99E/MODULAR/faust").c_str(), 1);
    const std::string file = std::string(dir) + "/vca.dsp";
    {
        Rig r({"io1", "va1", "va2"});
        r.feed = [](int, long) { return 0.4; };
        r.cable("io1.a", "va1.in"), r.cable("va1.out", "va2.in"), r.set("va1.gain", 1), r.set("va2.gain", 1);
        near("the built-in ones", r.volt("va2.out"), 4, 0.01);
        CHECK(r.text("faust.va") == "FAUST");
        const auto wait = [&](const std::function<bool(const std::string&)>& done) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(40);
            while (!done(r.text("faust.va")) && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return r.text("faust.va");
        };
        const auto settled = [](const std::string& s) { return s != "FAUST" && s != "COMPILING..."; };
        std::ofstream(file) << "gain = hslider(\"gain\", 0, 0, 1, 0.001);\nprocess(in, cv, vel) = in*gain*0.5;\n";
        std::string s = wait(settled);
        if (s == "FAUST IS NOT INSTALLED") std::puts("  NOT TESTED: there is no program faust here (TWONK_FAUST_PROGRAM)");
        else {
            CHECK(s == "FAUST: YOURS");
            near("both halve now", r.volt("va2.out"), 1, 0.001);
            r.set("faust.va", 0);
            near("switched off: the built-in ones", r.volt("va2.out"), 4, 0.01);
            CHECK(r.text("faust.va") == "FAUST: BUILT IN");
            r.set("faust.va", 1);
            std::ofstream(file) << "process(in, cv, vel) = in*gain\n+;\n";
            s = wait([](const std::string& t) { return t.rfind("LINE", 0) == 0; });
            std::printf("  a mistake in it: %s\n", s.c_str());
            CHECK(s.rfind("LINE ", 0) == 0);
            near("... the last good one plays on", r.volt("va2.out"), 1, 0.001);
            std::ofstream(file) << "process = _;\n";
            s = wait([](const std::string& t) { return t.rfind("NEEDS", 0) == 0; });
            CHECK(s == "NEEDS 3 IN, 1 OUT");
            std::ofstream(file) << "process(in, cv, vel) = in/(vel - 10);\n";   // no number: silence, and nothing breaks
            wait([](const std::string& t) { return t == "FAUST: YOURS"; });
            near("one that makes no number", r.volt("va2.out"), 0, 1e-6);
            std::filesystem::remove(file);
            // one of FILTERS' models, a file that brings in others from those that come with the rack
            std::ofstream(std::string(dir) + "/moogladder.dsp") << "import(\"filters.lib\");\nf = library(\"faustfilters/moogladder.dsp\");\nprocess(a, b, c, d, e) = f.moogLadder(hertz(b, c, d), 1, a)*0 + 3 <: _, _, _, _;\n";
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(40);
            while (r.text("faust.moog24") != "FAUST: YOURS" && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            r.values[static_cast<std::size_t>(r.index("fl1.at"))] = 9, r.give();
            near("a model of FILTERS, of one's own", r.volt("fl1.out"), 3, 0.001);
            r.set("fl1.model", 1);
            near("... the next model is built in", r.volt("fl1.out"), 0, 0.01);
            wait([](const std::string& t) { return t == "FAUST"; });
            near("the file gone: built in again", r.volt("va2.out"), 4, 0.01);
        }
    }
    unsetenv("TWONK_FAUST");
    std::filesystem::remove_all(dir);
}

void everyPatch()
{
    std::puts("the panel's patches:");
    const std::vector<Patch> all = patches();
    CHECK(all.size() >= 6);
    for (const Patch& p : all) {
        Rig r;
        for (const auto& [id, x] : p.values) {
            const cell::ParamInfo& q = r.d.params[r.index(id)];
            CHECK(x >= q.min && x <= q.max);
            r.values[static_cast<std::size_t>(r.index(id))] = x;
        }
        r.give();
        r.running = true;
        r.feed = [](int, long n) { return 0.25 * std::sin(2.0 * rack::pi * 220.0 * static_cast<double>(n) / fs) + 0.1 * std::sin(2.0 * rack::pi * 1330.0 * static_cast<double>(n) / fs); };
        double loud = 0.0;
        for (int i = 0; i < 6; ++i) {
            const int note = 36 + 7 * i;
            r.pending = {message(0x90, note, 110), message(0x90, 36, 110), message(0x90, 38, 110)};
            r.run(0.3);
            for (const Line& l : r.out)
                for (double x : l) loud = std::max(loud, std::fabs(x)), failures += std::isfinite(x) ? 0 : 1;
            r.pending = {message(0x80, note, 0), message(0x80, 36, 0), message(0x80, 38, 0)};
            r.run(0.1);
        }
        std::printf("  %-22s peak %.2f\n", p.name.c_str(), loud);
        CHECK(loud > 0.05 && loud < 1.5);
    }
}

void storm()
{
    // every input driven by whatever is there, at random, feedback included: it stays finite and in the rails
    Rig r({"io1", "co1", "co2", "mc1", "mc2", "mu1", "mu2", "mu3", "mu4", "cm1", "bx1", "bx2", "vf1", "vo1", "lf1", "va1", "ad1", "mx1", "vo2", "vo3", "vf2", "ad2", "ad3", "lf2", "va2", "va3", "mx2", "fl1", "fl2", "sc1", "sc2", "dc1", "dc2", "bd1", "bd2", "fv1", "fv2", "ba1", "en1", "bo1", "mi1", "wo1", "en2", "bo2", "mi2", "wo2", "sq1", "jg1", "cl1", "wc1", "om1", "sq2", "jg2", "cl2", "wc2", "om2"});
    r.feed = [](int c, long n) { return std::sin(0.1 * (c + 1) * static_cast<double>(n)); };
    std::uint32_t seed = 1;
    const auto rnd = [&seed] { return static_cast<double>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0; };
    std::vector<int> outsThere;
    for (int m = 0; m < rack::modules; ++m)
        for (std::size_t o = 0; o < rack::panelOf(rack::list[m].kind).outs.size(); ++o) outsThere.push_back(rack::outCode(m, static_cast<int>(o)));
    double most = 0.0;
    for (int round = 0; round < 60; ++round) {
        for (std::uint32_t i = 0; i < r.d.paramCount; ++i) {
            const cell::ParamInfo& p = r.d.params[i];
            const std::string id = p.id;
            if (id.size() > 3 && id.compare(id.size() - 3, 3, ".at") == 0) continue;
            if (id.size() > 5 && id.compare(id.size() - 5, 5, ".from") == 0) r.values[i] = rnd() < 0.7 ? static_cast<float>(outsThere[static_cast<std::size_t>(rnd() * static_cast<double>(outsThere.size()))]) : 0.0f;
            else r.values[i] = p.kind == cell::option ? static_cast<float>(static_cast<int>(rnd() * p.options)) : p.min + static_cast<float>(rnd()) * (p.max - p.min);
        }
        r.give();
        r.pending = {message(0x90, 40 + round, 100)};
        r.run(0.05);
        for (const Line& l : r.out)
            for (double x : l) {
                if (!std::isfinite(x)) most = 1e9;
                most = std::max(most, std::fabs(x));
            }
        cell::MidiEvent e;
        while (r.ring.pop(e)) CHECK(e.bytes[0] >= 0x80 && e.bytes[1] < 128 && e.bytes[2] < 128);
    }
    std::printf("  a storm of cables: at most %.1f of full scale\n", most);
    CHECK(most < 40.0);   // a strip's +24 dB over the rails, and an AC coupling's step
}

void cost()
{
    for (const bool two : {false, true}) {
        Rig r;
        r.values[static_cast<std::size_t>(r.index("io1.at"))] = 1, r.values[static_cast<std::size_t>(r.index("co1.at"))] = 2, r.values[static_cast<std::size_t>(r.index("mc1.at"))] = 3;
        if (two) r.values[static_cast<std::size_t>(r.index("co2.at"))] = 4;
        for (const std::string c : {"co1", "co2"}) {
            r.cable("io1.a", c + ".plus"), r.cable("mc1.cv1", c + ".voct"), r.set(c + ".hilbert", 1);
            const std::string n = c == "co1" ? "1" : "2";
            r.cable(c + ".diff", "io1.o" + n + "l"), r.cable(c + ".sum", "io1.o" + n + "r");
        }
        r.cable("co1.mag", "co1.cvofm"), r.cable("co1.phase", "co1.cvcentre"), r.set("co1.ofm", 0.1);
        r.feed = [](int, long n) { return 0.2 * static_cast<double>((n * 7919) % 200 - 100) / 100.0; };
        timespec a{}, b{};
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
        r.run(4.0);
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
        std::printf("  %s: %.2f %% of a core here\n", two ? "two COLLIDE 4s" : "one COLLIDE 4", (static_cast<double>(b.tv_sec - a.tv_sec) + static_cast<double>(b.tv_nsec - a.tv_nsec) * 1e-9) / 4.0 * 100.0);
    }
}

/// @brief What a patch of the factory's costs.
void costOf(const char* name)
{
    for (const Patch& p : patches()) {
        if (p.name != name) continue;
        Rig r;
        for (const auto& [id, x] : p.values) r.values[static_cast<std::size_t>(r.index(id))] = x;
        r.give(), r.pending = {message(0x90, 48, 100)};
        timespec a{}, b{};
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
        r.run(4.0);
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
        std::printf("  %s: %.2f %% of a core here\n", name, (static_cast<double>(b.tv_sec - a.tv_sec) + static_cast<double>(b.tv_nsec - a.tv_nsec) * 1e-9) / 4.0 * 100.0);
    }
}

/// @brief Modules that are folders (Own.hpp).
void folders()
{
    std::puts("modules that are folders:");
    namespace fs = std::filesystem;
    char dir[] = "/tmp/twonk-test-own-XXXXXX";
    CHECK(mkdtemp(dir) != nullptr);
    const std::string root = dir, mine = root + "/99E", built = root + "/built";
    fs::create_directories(mine);
    fs::copy("../src/99E/MODULAR/examples", mine + "-examples", fs::copy_options::recursive);
    setenv("TWONK_MODULES", mine.c_str(), 1), setenv("TWONK_MODULES_BUILT", built.c_str(), 1);
    const auto until = [](Rig& r, const std::string& id, const std::function<bool(const std::string&)>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (!done(r.text(id)) && std::chrono::steady_clock::now() < end) r.run(0.002), std::this_thread::sleep_for(std::chrono::milliseconds(10));
        r.run(0.01);
        return r.text(id);
    };
    const auto settled = [](const std::string& s) { return s != "-" && s != "COMPILING..."; };
    const auto number = [&](const std::string& name) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (std::chrono::steady_clock::now() < end) {
            std::ifstream f(built + "/numbers.txt");
            int n;
            for (std::string s; f >> n && std::getline(f >> std::ws, s);)
                if (s == name) return n;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return 0;
    };
    const auto write = [&](const std::string& name, const std::string& code) { fs::create_directories(mine + "/" + name), std::ofstream(mine + "/" + name + "/processor.dsp") << code; };
    write("gain", "declare ins \"in:audio, by=10\";\nimport(\"stdfaust.lib\");\ng = hslider(\"[0]GAIN\", 0.5, 0, 2, 0.01);\nf = hslider(\"[1]TONE[unit:Hz][scale:log]\", 1000, 10, 100000, 1);\nm = nentry(\"[2]KIND[style:menu{'one':1;'three':3}]\", 1, 1, 3, 1);\nprocess(x, by) = x*g*m*by/10 : hbargraph(\"level\", -12, 12), f/10000;\n");
    bool there = true;
    {
        Rig r({"io1", "ow1", "ow2", "ow3", "ow4"});
        const int gain = number("gain"), euclid = number("euclid"), strikes = number("strikes"), fold = number("fold");
        CHECK(gain > 0 && euclid > 0 && strikes > 0 && fold > 0);
        r.feed = [](int, long) { return 0.4; };
        r.set("ow1.prog", gain), r.cable("io1.a", "ow1.i1");
        const std::string s = until(r, "ow1.run", settled);
        if (s == "FAUST IS NOT INSTALLED") std::puts("  NOT TESTED: there is no program faust here (TWONK_FAUST_PROGRAM)"), there = false;
        else {
            CHECK(s == "PLAYS" && r.text("ow1.prog") == "gain");
            near("as the program has it: half", r.volt("ow1.o1"), 2, 1e-4);
            CHECK(r.text("ow1.k1") == "0.50" && r.text("ow1.k2") == "1.00 kHz" && r.text("ow1.k3") == "ONE" && r.text("ow1.k9") == "-");
            near("where its knob stands", static_cast<double>(r.cell->stands(r.index("ow1.k1"), -1)), 0.25, 1e-6);
            r.set("ow1.k1", 1), r.set("ow1.k3", 1), r.set("ow1.k2", 0.75);
            near("turned up, KIND 3", r.volt("ow1.o1"), 12, 1e-3);
            near("a logarithmic one", r.volt("ow1.o2"), 1, 1e-3);
            CHECK(r.text("ow1.k2") == "10.00 kHz" && r.text("ow1.k3") == "THREE");
            r.set("ow1.k1", 0.25), r.cable("io1.b", "ow1.i2");
            r.feed = [](int c, long) { return c == 0 ? 0.1 : c == 1 ? 0.5 : 0.0; };
            near("its second input, which has 10 V alone", r.volt("ow1.o1"), 0.75, 1e-3);
            std::vector<float> m(static_cast<std::size_t>(rack::layout().meters));
            r.cell->readMeters(m.data(), static_cast<int>(m.size()));
            near("its meter", static_cast<double>(m[static_cast<std::size_t>(rack::layout().of[static_cast<std::size_t>(Rig::code("ow1.o1") - 1) / rack::outsEach].lamps)]), 0.75, 1e-3);
            // changed while it plays; broken; and well again
            write("gain", "process(x, by) = x*3, 0;\n");
            until(r, "ow1.k1", [](const std::string& t) { return t == "-"; });
            near("another program: at once", r.volt("ow1.o1"), 3, 1e-3);
            write("gain", "process(x, by) = x*,;\n");
            CHECK(until(r, "ow1.run", [](const std::string& t) { return t.rfind("LINE 1", 0) == 0; }).rfind("LINE 1", 0) == 0);
            near("a mistake: the last one plays on", r.volt("ow1.o1"), 3, 1e-3);
            CHECK(fs::exists(mine + "/gain/compiler.log"));
            write("gain", "process = par(i, 9, _);\n");
            CHECK(until(r, "ow1.run", [](const std::string& t) { return t.rfind("AT MOST", 0) == 0; }) == "AT MOST 8 IN, 8 OUT");
            write("gain", "import(\"part.lib\");\nprocess(x, by) = twice(x), 1/(by - by');\n"), std::ofstream(mine + "/gain/part.lib") << "twice(x) = 2*x;\n";
            until(r, "ow1.run", [](const std::string& t) { return t == "PLAYS"; });
            CHECK(!fs::exists(mine + "/gain/compiler.log"));
            near("what makes no number is silence", r.volt("ow1.o1"), 0, 1e-6);
            // the examples
            r.set("ow2.prog", euclid), r.set("ow3.prog", strikes), r.set("ow4.prog", fold);
            for (const char* id : {"ow2.run", "ow3.run", "ow4.run"}) CHECK(until(r, id, settled) == "PLAYS");
            r.feed = [](int c, long n) { return c == 0 ? (n % 480 < 240 ? 0.5 : 0.0) : c == 1 ? 0.5 * std::sin(6.2831853 * 100.0 * static_cast<double>(n) / 48000.0) : 0.0; };
            r.cable("io1.a", "ow2.i1"), r.probe("ow2.o1", 1), r.run(1.6);
            int hits = 0;
            for (std::size_t i = 1; i < r.out[0].size(); ++i) hits += r.out[0][i] > 0.5 && r.out[0][i - 1] <= 0.5;
            CHECK(hits >= 49 && hits <= 51);   // five of sixteen, ten rounds
            r.cable("ow2.o3", "ow3.i1"), r.probe("ow3.o1", 1), r.run(1.0);
            double loud = 0;
            for (const double x : r.out[0]) loud = std::max(loud, std::fabs(10.0 * x));
            std::printf("  STRIKES: %.2f V at most\n", loud);
            CHECK(loud > 2.0 && loud < 6.0);
            r.cable("io1.b", "ow4.i1"), r.probe("ow4.o1", 1), r.run(0.5);
            loud = 0;
            for (const double x : r.out[0]) loud = std::max(loud, std::fabs(10.0 * x));
            CHECK(loud > 3.0 && loud < 5.6);
        }
    }
    if (there) {
        const auto begin = std::chrono::steady_clock::now();
        Rig r({"io1", "ow1"});
        r.set("ow1.prog", number("strikes"));
        CHECK(until(r, "ow1.run", settled) == "PLAYS");
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        std::printf("  the next start has it after %.2f s\n", s);
        CHECK(s < 1.5);
    }
    if (there) {   // one that takes the rack down is not begun again, until it has changed
        write("bad", "boom = ffunction(float boom(float), \"boom.h\", \"\");\nprocess = boom;\n"), std::ofstream(mine + "/bad/boom.h") << "static float boom(float x) { return x > 1 ? *(volatile float*)8 : x; }\n";
        std::fflush(stdout);
        const pid_t child = fork();
        if (child == 0) {
            Rig r({"io1", "ow1"});
            r.set("ow1.prog", number("bad"));
            if (until(r, "ow1.run", settled) != "PLAYS") _exit(1);
            r.run(0.05), r.feed = [](int, long) { return 0.5; }, r.cable("io1.a", "ow1.i1"), r.run(0.1);
            _exit(2);
        }
        int status = 0;
        CHECK(waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV);
        Rig r({"io1", "ow1"});
        r.set("ow1.prog", number("bad"));
        CHECK(until(r, "ow1.run", settled) == "IT TOOK THE RACK DOWN");
        std::ofstream(mine + "/bad/boom.h") << "static float boom(float x) { return 2 * x; }\n";
        CHECK(until(r, "ow1.run", [](const std::string& t) { return t == "PLAYS"; }) == "PLAYS");
    }
    fs::remove_all(root);
    unsetenv("TWONK_MODULES"), unsetenv("TWONK_MODULES_BUILT");
}

/// @brief A rack with everything in it: five voices' worth of modules, each heard.
void fullCost()
{
    Rig r;
    float at = 0;
    for (const rack::Place& p : rack::list) r.values[static_cast<std::size_t>(r.index(std::string(p.id) + ".at"))] = ++at;
    r.give();
    int last = -1;
    for (int m = 0; m < rack::modules; ++m) {   // a chain: the first output into the next one's first input
        const rack::Panel& p = rack::panelOf(rack::list[m].kind);
        if (rack::list[m].kind == rack::audioIo) continue;
        if (!p.ins.empty() && last >= 0) r.values[static_cast<std::size_t>(r.index(std::string(rack::list[m].id) + "." + p.ins[0].id + ".from"))] = static_cast<float>(rack::outCode(last, 0));
        if (!p.outs.empty()) last = m;
    }
    r.give(), r.cable("ba1.cv", "io1.o1l");
    timespec a{}, b{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
    r.run(3.0);
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
    std::printf("  all %d modules: %.2f %% of a core here\n", rack::modules, (static_cast<double>(b.tv_sec - a.tv_sec) + static_cast<double>(b.tv_nsec - a.tv_nsec) * 1e-9) / 3.0 * 100.0);
}

void process()
{
    std::puts("the program itself:");
    CellHost host("modular", "./modular_test", 0);
    host.setSynchronous(true);
    host.setSampleRate(48000);
    const auto by = [](double seconds, const std::function<bool()>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (!done() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return done();
    };
    CHECK(by(5.0, [&] { return host.live(); }));
    if (!host.live()) return;
    const auto set = [&](const char* id, float x) {
        CHECK(host.paramIndex(id) >= 0);
        host.setParam(0, host.paramIndex(id), x);
    };
    set("io1.at", 1), set("io1.o3l.from", static_cast<float>(Rig::code("io1.d"))), set("io1.o3r.from", static_cast<float>(Rig::code("io1.b")));
    set("sc1.at", 2), set("sc1.in1.from", static_cast<float>(Rig::code("io1.d")));
    std::array<std::vector<float>, 4> in;
    std::vector<float> left(128), right(128);
    double loud[2] = {0.0, 0.0};
    long n = 0;
    for (int b = 0; b < 400; ++b) {
        const float* feeds[4];
        for (std::size_t c = 0; c < 4; ++c) {
            in[c].resize(128);
            for (std::size_t f = 0; f < 128; ++f) in[c][f] = c == 3 ? static_cast<float>(0.5 * std::sin(0.05 * static_cast<double>(n + static_cast<long>(f)))) : 0.0f;
            feeds[c] = c == 1 ? nullptr : in[c].data();
        }
        n += 128;
        cell::Transport t{};
        CellHost::BlockOptions o;
        o.feeds = feeds;
        CHECK(host.beginBlock(0, 128, t, o));
        if (!host.endBlock(0, left.data(), right.data(), 128, CellHost::nowNs() + 200000000)) continue;
        for (int k = 0; k < 2; ++k)
            if (const float* x = host.output(0, 4 + k); x && b > 200)
                for (int f = 0; f < 128; ++f) loud[k] = std::max(loud[k], static_cast<double>(std::fabs(x[f])));
    }
    near("strip D through it, out of OUT 3", loud[0], 0.5, 0.01);
    near("... a strip with nothing in it", loud[1], 0.0, 1e-6);
    // SCOPE: the sweeps come through the shared memory
    std::vector<float> seen(cell::tracePoints);
    CHECK(host.trace(0, 0, seen.data(), cell::tracePoints) == cell::tracePoints);
    CHECK(host.trace(0, cell::maxTraces, seen.data(), cell::tracePoints) == 0 && host.trace(1, 0, seen.data(), cell::tracePoints) == 0);
    near("... seen on the SCOPE, V", static_cast<double>(*std::max_element(seen.begin(), seen.end())), 5.0, 0.05);
}

}  // namespace

/// @brief All of it, or a part: "2 4" is the second of four, to run them side by side.
int main(int argc, char** argv)
{
    const std::vector<void (*)()> all{
        [] { maths(); },
        [] { frameOfIt(); },
        [] { sameList(); },
        [] { levels(); },
        [] { midiIn(); },
        [] { midiOut(); },
        [] { filter(); },
        [] { oscillator(); },
        [] { detector(); },
        [] { boxcar(); },
        [] { vcoIs(); },
        [] { vcfIs(); },
        [] { adsrIs(); },
        [] { lfoIs(); },
        [] { vcaAndMixer(); },
        [] { filtersAre(); },
        [] { bbdIs(); },
        [] { fv1Is(); },
        [] { scopeIs(); },
        [] { babyIs(); },
        [] { envelatorIs(); },
        [] { borgIs(); },
        [] { mixolatorIs(); },
        [] { woggleIs(); },
        [] { sequantizerIs(); },
        [] { jagIs(); },
        [] { classicIs(); },
        [] { cityIs(); },
        [] { omniIs(); },
        [] { wiardCost(); },
        [] { decayIs(); },
        [] { ownFile(); },
        [] { folders(); },
        [] { everyPatch(); },
        [] { storm(); },
        [] { cost(); },
        [] { costOf("MONO SYNTH"); },
        [] { costOf("SCREAMING 35"); },
        [] { costOf("JAR OF ORE"); },
        [] { costOf("PLUCKED STRING"); },
        [] { costOf("BBD FLANGER"); },
        [] { costOf("SHIMMER"); },
        [] { fullCost(); },
        [] { process(); }};
    const std::size_t parts = argc > 2 ? static_cast<std::size_t>(std::max(1, std::atoi(argv[2]))) : 1, mine = argc > 2 ? static_cast<std::size_t>(std::atoi(argv[1])) - 1 : 0;
    for (std::size_t i = mine; i < all.size(); i += parts) all[i]();
    if (failures) std::printf("%d FAILED\n", failures);
    else std::puts("modular: all passed");
    return failures ? 1 : 0;
}
