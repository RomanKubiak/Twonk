// The PRO-600, its class driven directly: each voice against the Pro-One's own board (they are the same circuit), its
// notes in tune, the voices taken in turn, the pedal, UNISON, the chord, the arpeggiator, the wheels, resting, every
// program of the factory's; then the program in a process of its own. `test_pro600 levels` prints what each program's
// `volume` should be.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#define private public   // the voices' phases and drift, to begin as the board does
#include "ACID/PROONE/ProOneBoard.hpp"
#include "POLY/PRO600/Voices.hpp"
#undef private
#define main pro600Main
#include "POLY/PRO600/main.cpp"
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

using Sound1 = std::vector<float>;

cell::MidiEvent message(int status, int a, int b, unsigned frame = 0)
{
    cell::MidiEvent e{};
    e.frame = frame;
    e.bytes[0] = static_cast<std::uint8_t>(status), e.bytes[1] = static_cast<std::uint8_t>(a), e.bytes[2] = static_cast<std::uint8_t>(b);
    return e;
}

struct Rig {
    std::unique_ptr<Pro600Cell> made = std::make_unique<Pro600Cell>();
    Pro600Cell& cell = *made;
    cell::Descriptor d{};
    std::vector<float> values;
    double beat = 0.0;
    bool running = false;
    Sound1 right;
    Rig()
    {
        describe(d);
        CHECK(static_cast<int>(d.paramCount) == valueCount && static_cast<int>(d.meterCount) == meterCount);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values.push_back(d.params[i].def);
        cell.prepare(48000.0f);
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
    void set(const std::string& id, float x) { values[static_cast<std::size_t>(index(id))] = x, give(); }
    std::string text(const std::string& id) const
    {
        char t[cell::textSize] = "";
        const int i = index(id);
        cell.paramText(i, values[static_cast<std::size_t>(i)], t, sizeof t);
        return t;
    }
    Sound1 play(double seconds, std::vector<cell::MidiEvent> midi = {})
    {
        Sound1 s;
        right.clear();
        std::array<std::array<float, 128>, 2> out{};
        while (static_cast<double>(s.size()) < seconds * 48000.0) {
            cell::Io io{};
            io.frames = 128;
            for (std::size_t c = 0; c < 2; ++c) io.out[c] = out[c].data();
            io.transport.beat = beat, io.transport.beatsPerFrame = 2.0 / 48000.0, io.transport.beatsPerBar = io.transport.beatUnit = 4;   // 120 a minute
            io.transport.flags = running ? cell::transportRunning : 0;
            beat += 128.0 * 2.0 / 48000.0;
            io.midi = midi.data(), io.midiCount = static_cast<unsigned>(midi.size());
            cell.process(io);
            midi.clear();
            s.insert(s.end(), out[0].begin(), out[0].end()), right.insert(right.end(), out[1].begin(), out[1].end());
        }
        return s;
    }
    std::set<int> sounding() const
    {
        std::set<int> n;
        for (int v = 0; v < Voices::count; ++v)
            if (cell.player.noteOf(v) >= 0) n.insert(cell.player.noteOf(v));
        return n;
    }
    int gated() const
    {
        int n = 0;
        for (int v = 0; v < Voices::count; ++v) n += cell.voices.gated(v);
        return n;
    }
};

double level(const Sound1& s, std::size_t from = 0, std::size_t to = ~std::size_t{0})
{
    double e = 0.0;
    to = std::min(to, s.size());
    for (std::size_t i = from; i < to; ++i) e += static_cast<double>(s[i]) * static_cast<double>(s[i]);
    return 10.0 * std::log10(e / static_cast<double>(std::max<std::size_t>(to - from, 1)) + 1e-20);
}
bool finite(const Sound1& s, float most = 4.0f) { return std::all_of(s.begin(), s.end(), [&](float x) { return std::isfinite(x) && std::fabs(x) < most; }); }
double at(const Sound1& s, double hz)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * static_cast<double>(i) / static_cast<double>(s.size())), a = 2.0 * M_PI * hz * static_cast<double>(i) / 48000.0;
        re += w * static_cast<double>(s[i]) * std::cos(a), im += w * static_cast<double>(s[i]) * std::sin(a);
    }
    return 4.0 * std::hypot(re, im) / static_cast<double>(s.size());
}
double hertz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }
double cents(const Sound1& s, double hz, double reach = 60.0)
{
    double best = 0.0, most = 0.0;
    for (double c = -reach; c <= reach; c += 1.0)
        if (const double x = at(s, hz * std::pow(2.0, c / 1200.0)); x > most) most = x, best = c;
    return best;
}

/// @brief A voice and the Pro-One's board from the same start, neither drifting: how far under the sound they differ.
double apart(int note, const std::function<void(Sound&, p1::Panel&)>& turn)
{
    Sound s;
    p1::Panel p;
    s.aSaw = s.bSaw = p.aSaw = p.bSaw = false;
    s.mix = 0.5f, s.track = 0.0f, p.filterKybd = 0.0f, s.envAmount = p.filterEnv = 0.3f, p.mixA = p.mixB = Voices::knobAtFull, p.volume = 1.0f;
    turn(s, p);
    float low = 0.0f, high = 1.0f;
    for (int i = 0; i < 40; ++i) {   // the board's knob for the same cutoff
        const float middle = 0.5f * (low + high);
        (p1::Board::cutoffAt(middle) < cutoffHz(s.cutoff) ? low : high) = middle;
    }
    p.cutoff = low;
    p1::Board board;
    Voices voices;
    board.set(p);
    voices.group[0].a[0] = 0, voices.group[0].b[0] = static_cast<std::uint32_t>(0.37 * 4294967296.0);
    struct Hand : p1::Keys {
        float volts = 0.0f;
        int t = 0;
        Now tick(bool) override
        {
            Now n;
            n.a = n.b = volts, ++t;
            n.gate = t <= 12000, n.trigger = t == 1;
            return n;
        }
    } hand;
    hand.volts = static_cast<float>(note - 23) / 12.0f;
    board.glideV = board.glideB = hand.volts;
    voices.start(0, note, 1.0f);
    double all = 0.0, off = 0.0;
    float one[96], left[96], right[96];
    for (int b = 0; b < 250; ++b) {
        if (b == 125) voices.stop(0);
        board.driftA = board.driftB = 0.0f;
        board.process(nullptr, one, 96, &hand);
        voices.run(s, left, right, 96);
        for (int i = 0; i < 96; ++i) all += static_cast<double>(one[i] * one[i]), off += static_cast<double>((one[i] - left[i]) * (one[i] - left[i]));
    }
    return 10.0 * std::log10(all / (off + 1e-20));
}

struct Program {
    std::string name;
    std::map<std::string, float> values;
};
std::vector<Program> programs()
{
    std::vector<Program> all;
    std::ifstream f("../src/POLY/PRO600/presets.lua");
    for (std::string l; std::getline(f, l);) {
        if (l.rfind("{ \"", 0) != 0) continue;
        const std::size_t a = l.find('"', 3), b = l.find('"', a + 1), c = l.find('"', b + 1);
        Program p{l.substr(3, a - 3), {}};
        std::istringstream words(l.substr(b + 1, c - b - 1));
        for (std::string w; words >> w;) p.values[w.substr(0, w.find('='))] = std::stof(w.substr(w.find('=') + 1));
        all.push_back(p);
    }
    return all;
}
/// @brief A program played as it is meant: the loudest 0.4 s, the lowest octaves counting less, as the ear has them.
double loudness(const Program& p, bool& fine, float& most, double& after)
{
    Rig r;
    for (const auto& [id, x] : p.values) r.values[static_cast<std::size_t>(r.index(id))] = x;
    r.give();
    const bool one = p.values.count("mode") != 0;
    std::vector<cell::MidiEvent> on, off;
    for (const int n : one ? std::vector<int>{48} : std::vector<int>{48, 55, 64}) on.push_back(message(0x90, n, 100)), off.push_back(message(0x80, n, 0));
    Sound1 s = r.play(2.4, on);
    if (p.values.count("arp.hold")) r.set("arp.hold", 0);
    const Sound1 tail = r.play(9.0, off);
    fine = finite(s) && finite(tail) && finite(r.right);
    most = 0.0f;
    for (const float x : s) most = std::max(most, std::fabs(x));
    after = level(tail, tail.size() - 4800);
    float low = 0.0f;
    for (float& x : s) low += (x - low) * 0.02f, x -= 0.7f * low;
    double best = -200.0;
    for (std::size_t from = 0; from + 19200 <= s.size(); from += 4800) best = std::max(best, level(s, from, from + 19200));
    return best;
}

}  // namespace

int main(int argc, char** argv)
{
    const std::vector<Program> factory = programs();
    CHECK(factory.size() == 60);
    const bool levels = argc > 1 && std::string(argv[1]) == "levels";
    {   // every program: known values within their ranges, a sound, a sensible level, and then silence
        std::vector<std::string> lines(factory.size());
        std::vector<std::thread> hands;
        for (unsigned k = 0; k < 4; ++k)
            hands.emplace_back([&, k] {
                for (std::size_t i = k; i < factory.size(); i += 4) {
                    bool fine = false;
                    float most = 0.0f;
                    double after = 0.0;
                    const double l = loudness(factory[i], fine, most, after);
                    char t[200];
                    const auto v = factory[i].values.find("volume");
                    const double volume = v == factory[i].values.end() ? 0.0 : static_cast<double>(v->second);
                    const bool good = fine && most < 1.3f && std::fabs(l + 21.0) < 2.0 && after < -70.0;
                    if (levels) std::snprintf(t, sizeof t, "%s=%.1f", factory[i].name.c_str(), std::clamp(volume - 21.0 - l, -30.0, 12.0));
                    else std::snprintf(t, sizeof t, "%s%s: %.1f dB, highest %.2f, after it %.0f dB", good ? "" : "FAIL ", factory[i].name.c_str(), l, static_cast<double>(most), after);
                    lines[i] = t;
                }
            });
        for (std::thread& h : hands) h.join();
        for (const std::string& l : lines)
            if (levels || l.rfind("FAIL", 0) == 0) std::printf("%s\n", l.c_str()), failures += !levels;
        if (levels) return 0;
        const Rig r;
        for (const Program& p : factory)
            for (const auto& [id, x] : p.values) {
                const cell::ParamInfo& info = r.d.params[r.index(id)];
                CHECK(x >= info.min && x <= info.max && ofSound(r.index(id)));
            }
    }
    {   // the same circuit as the Pro-One's
        using S = Sound;
        using P = p1::Panel;
        const std::pair<const char*, std::function<void(S&, P&)>> all[] = {
            {"A, saw", [](S& s, P& p) { s.aSaw = p.aSaw = true; }},
            {"A, triangle", [](S& s, P& p) { s.aTri = p.aSaw = true, p.aTri = 1.0f; }},
            {"A, pulse", [](S& s, P& p) { s.aPulse = p.aPulse = true, s.aPw = p.aPw = 0.4f; }},
            {"B, all three", [](S& s, P& p) { s.bSaw = p.bSaw = s.bTri = p.bTri = s.bPulse = p.bPulse = true, s.cutoff = 0.8f; }},
            {"resonance", [](S& s, P& p) { s.bSaw = p.bSaw = true, s.resonance = p.resonance = 0.5f; }},
            {"sync, swept", [](S& s, P& p) { s.aSaw = p.aSaw = s.bSaw = p.bSaw = s.aSync = p.aSync = true, s.polyEnv = p.modEnv = 0.4f, s.polyFreq = true, p.destAFreq = P::toDirect; }},
            {"B to filter and width", [](S& s, P& p) { s.aPulse = p.aPulse = s.bTri = p.bTri = true, s.polyB = p.modOscB = 0.3f, s.polyFilter = s.polyPw = true, p.destFilter = p.destAPw = P::toDirect; }},
        };
        for (const auto& [name, turn] : all)
            for (const int note : {36, 60}) {
                const double under = apart(note, turn);
                std::printf("  %-22s %d: the voice and the board differ %.0f dB under the sound\n", name, note, under);
                CHECK(under > 40.0);   // the board wanders by a hundredth of a cent meanwhile
            }
    }
    {   // in tune, each voice, both oscillators; FREQ in semitones, OCTAVE up
        Rig r;
        r.set("spread", 0), r.set("oscb.fine", 0), r.set("env.amount", 0), r.set("width", 0), r.set("cutoff", 0.8f);
        for (const char* mix : {"A", "B"}) {
            r.set("mix", *mix == 'A' ? 0.0f : 1.0f);
            for (int v = 0; v < 6; ++v) {
                r.play(0.1, {message(0x90, 57 + v, 100)});
                CHECK(r.cell.player.noteOf(v) == 57 + v);
                const double off = cents(r.play(0.5), hertz(57 + v), 20.0);
                CHECK(std::fabs(off) <= 1.0);
                r.play(3.0, {message(0x80, 57 + v, 0)});
            }
        }
        r.set("mix", 0), r.set("osca.freq", 7);
        r.play(0.1, {message(0x90, 57, 100)});
        CHECK(std::fabs(cents(r.play(0.5), hertz(64), 20.0)) <= 1.0);
        r.play(0.05, {message(0xE0, 127, 127)});   // the bend, two semitones
        CHECK(std::fabs(cents(r.play(0.5), hertz(66), 20.0)) <= 1.0);
        r.set("wheel.pitch", -1);                  // the panel's wheel against it
        r.play(0.05);
        CHECK(std::fabs(cents(r.play(0.5), hertz(64), 20.0)) <= 1.0);
        r.play(0.05, {message(0xE0, 0, 64)});
        CHECK(std::fabs(cents(r.play(0.5), hertz(62), 20.0)) <= 1.0);
    }
    {   // six at once, all in turn; a seventh takes the oldest; a key again its own voice; the pedal
        Rig r;
        std::vector<cell::MidiEvent> six;
        for (int i = 0; i < 6; ++i) six.push_back(message(0x90, 48 + 5 * i, 100, static_cast<unsigned>(i)));
        const Sound1 s = r.play(0.5, six);
        CHECK(r.gated() == 6 && r.sounding().size() == 6 && finite(s));
        const Sound1 held = r.play(0.5);
        for (int i = 0; i < 6; ++i) CHECK(at(held, hertz(48 + 5 * i)) > 0.002);
        r.play(0.05, {message(0x90, 90, 100)});
        CHECK(r.sounding().size() == 6 && !r.sounding().count(48) && r.sounding().count(90));
        r.play(0.05, {message(0x80, 90, 0), message(0x90, 90, 100)});
        CHECK(r.gated() == 6 && r.cell.player.noteOf(0) == 90);
        r.play(0.05, {message(0xB0, 64, 127)});
        for (int i = 1; i < 6; ++i) r.play(0.01, {message(0x80, 48 + 5 * i, 0)});
        CHECK(r.gated() == 6);
        r.play(0.05, {message(0xB0, 64, 0)});
        CHECK((r.sounding() == std::set<int>{90}));
        r.play(0.05, {message(0xB0, 123, 0)});
        CHECK(r.gated() == 0);
        r.play(20.0);
        CHECK(level(r.play(0.1)) < -190.0);   // it rests
        CHECK(level(r.play(0.2, {message(0x90, 60, 100)})) > -50.0);
    }
    {   // the envelopes and the touch
        Rig r;
        r.set("vel.amp", 1), r.set("vel.filter", 0);
        const double loud = level(r.play(0.4, {message(0x90, 60, 127)}));
        r.cell.reset();
        const double soft = level(r.play(0.4, {message(0x90, 60, 50)}));
        std::printf("  touch: %.1f dB and %.1f dB\n", loud, soft);
        CHECK(loud - soft > 8.0);
    }
    {   // UNISON: six on a key, apart; the key before comes back; the chord, over the key
        Rig r;
        r.set("mode", 1), r.set("spread", 0), r.set("width", 1);
        r.play(0.3, {message(0x90, 48, 100)});
        CHECK(r.gated() == 6 && (r.sounding() == std::set<int>{48}));
        r.play(0.1, {message(0x90, 55, 100)});
        CHECK((r.sounding() == std::set<int>{55}));
        r.play(0.1, {message(0x80, 55, 0)});
        CHECK(r.gated() == 6 && (r.sounding() == std::set<int>{48}));
        const Sound1 s = r.play(0.5);
        double both = 0.0, l = 0.0, k = 0.0;
        for (std::size_t i = 0; i < s.size(); ++i) both += static_cast<double>(s[i] * r.right[i]), l += static_cast<double>(s[i] * s[i]), k += static_cast<double>(r.right[i] * r.right[i]);
        CHECK(both / std::sqrt(l * k) < 0.95);   // two sides
        r.play(0.1, {message(0x80, 48, 0)});
        CHECK(r.gated() == 0);
        r.set("mode", 2);
        r.play(0.1, {message(0x90, 48, 100)});
        CHECK((r.sounding() == std::set<int>{48, 51, 55, 58, 60}));
        r.play(0.1, {message(0x90, 50, 100)});
        CHECK((r.sounding() == std::set<int>{50, 53, 57, 60, 62}));
        r.set("mode", 0);
        CHECK(r.gated() == 0);
    }
    {   // the arpeggiator: its order, its pace, HOLD; on the song's beat while that runs
        Rig r;
        const auto walk = [&](double seconds) {
            std::vector<int> notes;
            int was = -1;
            for (double t = 0.0; t < seconds; t += 128.0 / 48000.0) {
                r.play(0.001);
                const std::set<int> n = r.sounding();
                const int now = n.empty() ? -1 : *n.begin();
                CHECK(n.size() <= 1);
                if (now >= 0 && now != was) notes.push_back(now);
                was = now;
            }
            return notes;
        };
        const std::vector<cell::MidiEvent> three{message(0x90, 55, 100), message(0x90, 48, 100), message(0x90, 52, 100)};
        r.set("arp", 1);
        r.play(0.001, three);
        std::vector<int> n = walk(0.98);   // sixteenths at 120: eight a second
        CHECK(n.size() == 8 && std::vector<int>(n.begin(), n.begin() + 4) == (std::vector<int>{48, 52, 55, 48}));
        r.set("arp", 2);
        r.play(0.001, {message(0xB0, 123, 0)}), r.play(0.001, three);
        n = walk(0.98);
        CHECK(n.size() >= 6 && std::vector<int>(n.begin(), n.begin() + 6) == (std::vector<int>{48, 52, 55, 52, 48, 52}));
        r.set("arp", 3), r.set("arp.octaves", 1);
        r.play(0.001, {message(0xB0, 123, 0)}), r.play(0.001, three);
        n = walk(0.98);
        CHECK(n.size() >= 6 && std::vector<int>(n.begin(), n.begin() + 6) == (std::vector<int>{55, 48, 52, 67, 60, 64}));
        r.set("arp.hold", 1);
        r.play(0.001, {message(0x80, 55, 0), message(0x80, 48, 0), message(0x80, 52, 0)});
        CHECK(walk(0.5).size() >= 3);
        r.play(0.001, {message(0x90, 40, 100)});   // new fingers, a new chord
        n = walk(0.5);
        CHECK(!n.empty() && std::all_of(n.begin() + 1, n.end(), [](int x) { return x == 40 || x == 52; }));
        r.play(0.001, {message(0x80, 40, 0)});
        r.set("arp.hold", 0);
        walk(0.2);
        CHECK(r.gated() == 0);
        r.running = true, r.beat = 3.9;
        r.set("arp.rate", 0);
        r.play(0.001, {message(0x90, 40, 100)});
        CHECK(r.gated() == 0);                     // on the next beat
        r.play(0.06);
        CHECK(r.gated() == 1);
    }
    {   // LFO-MOD: the wheel's vibrato; GLIDE gets there
        Rig r;
        r.set("wheel", 1), r.set("cutoff", 0.8f), r.set("spread", 0), r.set("mix", 0), r.set("env.amount", 0);
        const double still = at(r.play(1.0, {message(0x90, 69, 100)}), 440.0);
        r.play(0.05, {message(0xB0, 1, 127)});
        CHECK(at(r.play(1.0), 440.0) < 0.5 * still);
        r.cell.reset();
        r.play(0.05, {message(0xB0, 1, 0)});
        r.set("glide", 0.6f), r.set("mode", 1), r.set("detune", 0);
        r.play(0.5, {message(0x90, 45, 100)});
        r.play(0.02, {message(0x90, 69, 100)});
        const double soon = at(r.play(0.05), 440.0);
        r.play(6.0);
        const double late = at(r.play(0.5), 440.0);
        std::printf("  glide: %.4f at once, %.4f there; an octave takes %s\n", soon, late, r.text("glide").c_str());
        CHECK(late > 5.0 * soon);
    }
    {   // the texts
        Rig r;
        CHECK(r.text("cutoff") == "1.3 KHZ" && r.text("mix") == "BOTH" && r.text("osca.freq") == "0" && r.text("glide") == "OFF" && r.text("reso") == "1.5");
    }
    {   // its own process: ready, a note through the ring, the same values
        CellHost host("pro600", "./pro600_test", 0);
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (!host.live() && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        CHECK(host.live() && host.paramIndex("cutoff") == 0 && host.paramIndex("bend") == vBendRange && host.paramIndex("wheel.mod") == valueCount - 1);
    }
    std::printf(failures ? "%d FAILED\n" : "test_pro600: ok\n", failures);
    return failures ? 1 : 0;
}
