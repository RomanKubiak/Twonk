// The VALVE synth, its class driven directly: what each part's file makes of a socket, the folder of files looked at
// while it plays, the notes in tune through every oscillator tube, two notes at once, the sub, the filter's cutoff
// and song, the ring modulators, what moves what, resting; then the program in a process of its own.
#define main valveMain
#include "POLY/VALVE/main.cpp"
#undef main

#include "CELLS/CellHost.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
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

using Sound = std::vector<float>;

cell::MidiEvent message(int status, int a, int b)
{
    cell::MidiEvent e{};
    e.bytes[0] = static_cast<std::uint8_t>(status), e.bytes[1] = static_cast<std::uint8_t>(a), e.bytes[2] = static_cast<std::uint8_t>(b);
    return e;
}

struct Rig {
    ValveCell cell;
    cell::Descriptor d{};
    std::vector<float> values;
    double rate, beat = 0.0;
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
    void set(const std::string& id, float x) { values[static_cast<std::size_t>(index(id))] = x, give(); }
    std::string text(const std::string& id) const
    {
        char t[cell::textSize] = "";
        const int i = index(id);
        cell.paramText(i, values[static_cast<std::size_t>(i)], t, sizeof t);
        return t;
    }
    /// @brief Until the sockets hold what is asked for.
    void soldered()
    {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        const auto there = [&] {
            for (int s = 0; s < sockets; ++s)
                if (cell.on().wanted[static_cast<std::size_t>(s)] != static_cast<int>(values[static_cast<std::size_t>(vSocket + s)])) return false;
            return cell.on().matched == (values[vMatched] > 0.5f) && cell.on().whole;
        };
        while (!there() && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(3)), cell.idle();
        CHECK(there());
    }
    void put(int socket, const char* part)
    {
        for (int i = 0; i < ownCount; ++i)
            if (std::string(ownTubes[i]) == part) set("tube" + std::to_string(socket + 1), static_cast<float>(i));
        soldered();
    }
    Sound play(double seconds, std::vector<cell::MidiEvent> midi = {})
    {
        Sound s;
        std::array<std::array<float, 256>, 2> out{};
        while (static_cast<double>(s.size()) < seconds * rate) {
            cell::Io io{};
            io.frames = 256;
            for (std::size_t c = 0; c < 2; ++c) io.out[c] = out[c].data();
            io.transport.beat = beat, io.transport.beatsPerFrame = 2.0 / rate, io.transport.beatsPerBar = io.transport.beatUnit = 4;   // 120 a minute
            beat += 256.0 * 2.0 / rate;
            io.midi = midi.data(), io.midiCount = static_cast<unsigned>(midi.size());
            cell.process(io);
            midi.clear();
            s.insert(s.end(), out[0].begin(), out[0].end());
        }
        return s;
    }
    Sound note(int n, double seconds = 1.0)
    {
        cell.reset();
        play(0.12, {message(0x90, n, 110)});
        return play(seconds);
    }
    /// @brief Only @p source in the mixer, the filter out of the way.
    void only(const std::string& source)
    {
        for (const char* m : {"osc1", "osc2", "sub", "ring", "noise"}) set(std::string("mix.") + m, source == m ? 0.7f : 0.0f);
        set("f.env1", 0), set("key", 0), set("reso", 0), set("cutoff", 20000), set("age", 0), set("env2.s", 1), set("osc2.fine", 0);
    }
};
double level(const Sound& s)
{
    double e = 0.0;
    for (const float x : s) e += static_cast<double>(x) * static_cast<double>(x);
    return 10.0 * std::log10(e / static_cast<double>(std::max<std::size_t>(s.size(), 1)) + 1e-20);
}
bool finite(const Sound& s, float most = 6.0f) { return std::all_of(s.begin(), s.end(), [&](float x) { return std::isfinite(x) && std::fabs(x) < most; }); }
double at(const Sound& s, double hz, double rate)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * static_cast<double>(i) / static_cast<double>(s.size())), a = 2.0 * M_PI * hz * static_cast<double>(i) / rate;
        re += w * static_cast<double>(s[i]) * std::cos(a), im += w * static_cast<double>(s[i]) * std::sin(a);
    }
    return 4.0 * std::hypot(re, im) / static_cast<double>(s.size());
}
double cents(const Sound& s, double hz, double rate, double reach = 60.0)
{
    double best = 0.0, most = 0.0;
    for (double c = -reach; c <= reach; c += 1.0)
        if (const double x = at(s, hz * std::pow(2.0, c / 1200.0), rate); x > most) most = x, best = c;
    return best;
}
double hertz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }

}  // namespace

int main()
{
    char folder[] = "/tmp/valve_tubes_XXXXXX";
    CHECK(mkdtemp(folder) != nullptr);
    setenv("TWONK_TUBES", folder, 1);
    const std::string dir = folder;
    { Shelf first(dir); }   // writes them, before the rigs below look at once

    std::vector<std::function<void()>> parts;
    // MORPH: nothing while B is empty or it stands at A; at B, B's sound; half way, hertz by their ratio
    parts.push_back([] {
        const std::vector<std::pair<std::string, float>> other = {{"cutoff", 3600}, {"reso", 0.6f}, {"osc1.fold", 0.4f}, {"osc2.oct", 1}, {"env1.d", 0.1f}, {"slope", 0}, {"tube6", 6}, {"parts", 0}, {"level", -6}};
        const auto withB = [&](Rig& r, float t, bool on = true) {
            for (const auto& [id, x] : other) r.set("b." + id, x);
            r.set("morph.b", on), r.set("morph", t);
        };
        const auto note = [](Rig& r, double seconds = 0.6) { return r.play(seconds, {message(0x90, 48, 100)}); };
        const auto apart = [](const Sound& x, const Sound& y) {
            double most = 0.0;
            for (std::size_t i = 0; i < x.size(); ++i) most = std::max(most, std::fabs(static_cast<double>(x[i] - y[i])));
            return most;
        };
        Rig plain, atA, empty, atB, b;
        withB(atA, 0), withB(empty, 1, false), withB(atB, 1);
        for (const auto& [id, x] : other) b.set(id, x);
        for (Rig* r : {&plain, &atA, &empty, &b}) r->soldered();
        for (int k = 0; k < 4000 && !(atB.cell.on().wanted[sFilter] == 6 && !atB.cell.on().matched && atB.cell.on().whole); ++k) std::this_thread::sleep_for(std::chrono::milliseconds(3)), atB.cell.idle();
        const Sound a = note(plain), its = note(b);
        const double none = std::max(apart(note(atA), a), apart(note(empty), a)), all = apart(note(atB), its);
        CHECK(none == 0.0 && all < 1e-4);
        // the filter half way, and with the core's modulation on top: by ratio, and as far as it was moved
        Rig half, moved, there, up;
        for (Rig* r : {&half, &moved}) r->set("b.cutoff", 3600), r->set("morph.b", 1), r->set("morph", 0.5f);
        there.set("cutoff", 1800), up.set("cutoff", 2500);
        for (Rig* r : {&half, &moved, &there, &up}) r->soldered();
        std::vector<float> now = moved.values;
        now[vCutoff] += 700.0f;
        moved.cell.setBase(moved.values.data(), valueCount), moved.cell.setParams(now.data(), valueCount);
        const double middle = apart(note(half), note(there)), on = apart(note(moved), note(up));
        // swept there and back while it plays, the tubes with it
        const auto largest = [](const Sound& s) {
            float d = 0.0f;
            for (std::size_t i = 1; i < s.size(); ++i) d = std::max(d, std::fabs(s[i] - s[i - 1]));
            return d;
        };
        float still = 0.0f;   // standing anywhere on the way
        for (const float t : {0.2f, 0.4f, 0.6f, 0.8f}) {
            Rig r;
            withB(r, t);
            r.play(0.3);
            still = std::max(still, largest(note(r, 1.0)));
        }
        Rig sweep;
        withB(sweep, 0);
        note(sweep, 0.5);
        Sound s;
        for (int k = 0; k < 600; ++k) {
            sweep.set("morph", 0.5f - 0.5f * static_cast<float>(std::cos(2.0 * M_PI * k / 200.0)));
            const Sound more = sweep.play(256.0 / 48000.0);
            s.insert(s.end(), more.begin(), more.end());
        }
        std::printf("morph: at A %.1g apart, at B %.1g, half way %.1g, moved too %.1g; swept, the largest step %.3f (A's %.3f, B's %.3f, between them %.3f)\n", none, all, middle, on,
                    static_cast<double>(largest(s)), static_cast<double>(largest(a)), static_cast<double>(largest(its)), static_cast<double>(still));
        CHECK(middle < 2e-3 && on < 2e-3);
        CHECK(finite(s, 2) && largest(s) < 1.3f * std::max({largest(a), largest(its), still}));
    });
    // the presets: each value one it has, within its range, none twice; each heard, and none too loud
    {
        std::ifstream file("../src/POLY/VALVE/presets.lua");
        cell::Descriptor d{};
        describe(d);
        std::vector<std::string> names;
        for (std::string line; std::getline(file, line);) {
            if (line.rfind("{ \"", 0) != 0) continue;
            std::vector<std::string> q;
            for (std::size_t a = line.find('"'); a != std::string::npos; a = line.find('"', a + 1)) {
                const std::size_t b = line.find('"', a + 1);
                q.push_back(line.substr(a + 1, b - a - 1));
                a = b;
            }
            CHECK(q.size() == 5);
            CHECK(std::find(names.begin(), names.end(), q[0]) == names.end());
            names.push_back(q[0]);
            std::map<std::string, float> values;
            std::istringstream words(q[4]);
            int shows = 0;
            for (std::string w; words >> w;) {
                if (w[0] == '!') ++shows, w.erase(0, 1);
                const std::size_t e = w.find('=');
                const std::string id = w.substr(0, e);
                const float v = std::stof(w.substr(e + 1));
                bool good = false;
                for (std::uint32_t i = 0; i < d.paramCount; ++i)
                    if (id == d.params[i].id) good = v >= d.params[i].min && v <= d.params[i].max && v != d.params[i].def;
                if (!good || values.count(id)) std::printf("preset %s: %s\n", q[0].c_str(), w.c_str());
                CHECK(good && !values.count(id));
                values[id] = v;
            }
            CHECK(shows >= 1 && shows <= 3);
            parts.push_back([name = q[0], kind = q[1], values] {
                Rig r;
                for (const auto& [id, v] : values) r.set(id, v);
                r.soldered();
                const int n = kind == "BASS" ? 36 : kind == "LEAD" ? 67 : kind == "KEYS" ? 60 : 48;
                const Sound s = r.play(1.5, {message(0x90, n, 100)});
                float peak = 0;
                double loudest = -200;
                for (float x : s) peak = std::max(peak, std::fabs(x));
                for (long a = 0; a + 9600 <= static_cast<long>(s.size()); a += 4800) loudest = std::max(loudest, level(Sound(s.begin() + a, s.begin() + a + 9600)));
                const bool good = finite(s, 2) && peak < 1.3f && loudest > -26 && loudest < -8;
                if (!good) std::printf("preset %s: %.1f dB, peak %.2f\n", name.c_str(), loudest, peak);
                CHECK(good);
            });
        }
        CHECK(names.size() == 45);
    }
    // the files: each as it says, SPICE's own line, and what is wrong named
    parts.push_back([] {
        const Tube a = parse("name X\nkind triode\n+ PARAMS: MU=100 EX=1.4 KG1=1060 KP=600 KVB=300 RGI=2000\n"), b = parse("kind triode\nmu 100\nex 1.4\nkg 530 # half\nkp 600\nkvb 300");
        CHECK(a.error.empty() && b.error.empty() && a.name == "X");
        CHECK(std::fabs(a.at(-1.5, 250.0).p - b.at(-1.5, 250.0).p) < 1e-12);
        CHECK(std::fabs(a.at(-2.0, 250.0).p - 1.2e-3) < 0.35e-3);   // the ECC83's data sheet has 1.2 mA there
        CHECK(parse("kind triode\nmu 10").error == "NO kg1" && parse("kind lamp").error == "KIND?" && parse("").error != "");
        CHECK(parse("kind triode\nmu x\nex 1.4\nkg 1000\nkp 100\nkvb 1").error == "BAD mu" && parse("kind pentode\nmu 1e99").error != "");
        // the Nutube by its data sheet: 32 uA at 2 V and 12 V, 14.5 times
        std::ifstream f("../src/POLY/VALVE/tubes/NUTUBE.tube");
        std::stringstream s;
        s << f.rdbuf();
        const Tube n = parse(s.str());
        const auto p = n.at(2.0, 12.0);
        CHECK(n.error.empty() && std::fabs(p.p - 32e-6) < 4e-6 && std::fabs(p.pg / p.pp - 14.5) < 1.5);
        std::printf("nutube: %.1f uA, mu %.1f, gm %.0f uS (32, 14.5, 54)\n", p.p * 1e6, p.pg / p.pp, p.pg * 1e6);
    });
    // in tune, with every tube an oscillator takes
    for (const char* tube : {"2D21", "6N1P", "6AK5", "NUTUBE"})
        parts.push_back([tube] {
            Rig r;
            r.only("osc1");
            r.put(sOsc1, tube);
            double worst = 0.0;
            for (const int n : {24, 48, 69, 84, 96}) {
                const Sound s = r.note(n, 0.6);
                const double c = cents(s, hertz(n), r.rate, 30.0);
                worst = std::max(worst, std::fabs(c));
                CHECK(finite(s) && level(s) > -40.0);
            }
            CHECK(worst <= 3.0);
            std::printf("osc %s (%s): within %.0f cents, C1 to C7\n", tube, r.text("parts1").c_str(), worst);
        });
    // two notes: the lower has oscillator 1 and the sub, the higher oscillator 2; one alone has both
    parts.push_back([] {
        Rig r;
        r.only("osc1");
        r.set("mix.osc2", 0.7f), r.set("mix.sub", 0.7f), r.set("sub.oct", 1);
        r.play(0.2, {message(0x90, 60, 100)}), r.play(0.1, {message(0x90, 67, 100)});
        CHECK(r.cell.synth.target[0] == 60.0f && r.cell.synth.target[1] == 67.0f);
        const Sound two = r.play(1.0);
        CHECK(at(two, hertz(60), r.rate) > 0.02 && at(two, hertz(67), r.rate) > 0.02 && at(two, hertz(36), r.rate) > 0.02);
        r.play(0.1, {message(0x90, 48, 100)});
        CHECK(r.cell.synth.target[0] == 48.0f && r.cell.synth.target[1] == 67.0f);
        r.play(0.1, {message(0x80, 48, 0), message(0x80, 60, 0)});
        CHECK(r.cell.synth.target[0] == 67.0f && r.cell.synth.target[1] == 67.0f && r.cell.synth.held());
        r.play(0.05, {message(0xB0, 64, 127), message(0x80, 67, 0)});
        CHECK(r.cell.synth.held());
        r.play(0.05, {message(0xB0, 64, 0)});
        CHECK(!r.cell.synth.held());
        r.set("mode", 1);
        r.play(0.05, {message(0x90, 60, 100)}), r.play(0.05, {message(0x90, 55, 100)});
        CHECK(r.cell.synth.target[0] == 55.0f && r.cell.synth.target[1] == 55.0f);
        r.play(0.05, {message(0xB0, 123, 0)});
        CHECK(!r.cell.synth.held());
        // another channel chosen with a key down: its end would not be listened to
        r.set("mode", 0), r.play(0.05, {message(0x90, 60, 100)}), r.set("channel", 4), r.play(0.05);
        CHECK(!r.cell.synth.held());
        r.set("channel", 0);
        // bent, and glided
        r.set("mode", 0), r.set("mix.sub", 0), r.set("mix.osc2", 0);
        r.play(0.1, {message(0x90, 69, 100)}), r.play(0.1, {message(0xE0, 127, 127)});
        CHECK(std::fabs(cents(r.play(0.6), hertz(71), r.rate)) <= 3.0);
        r.play(0.1, {message(0xE0, 0, 64)});
        CHECK(std::fabs(cents(r.play(0.6), hertz(69), r.rate)) <= 3.0);
    });
    parts.push_back([] {   // duo through the ring modulator: a second key is another sound, and with it up the first is back
        Rig r;
        r.only("ring");
        r.set("osc1.shape", 1), r.set("osc2.shape", 1);
        const auto near = [&](const Sound& s, double hz) { return 20.0 * std::log10(at(s, hz, r.rate) + 1e-9); };
        const double c = hertz(60), g = hertz(67);
        r.play(0.2, {message(0x90, 60, 100)});
        const Sound one = r.play(0.5);
        r.play(0.1, {message(0x90, 67, 100)});
        const Sound two = r.play(0.5);
        r.play(0.1, {message(0x80, 67, 0)});
        const Sound back = r.play(0.5);
        std::printf("duo ring, C4 then G4 too: 2 C4 %.0f > %.0f dB, G4 - C4 %.0f > %.0f dB, C4 + G4 %.0f > %.0f dB\n", near(one, 2 * c), near(two, 2 * c), near(one, g - c), near(two, g - c), near(one, g + c), near(two, g + c));
        CHECK(near(two, g - c) > near(one, g - c) + 20.0 && near(two, g + c) > near(one, g + c) + 20.0 && near(one, 2 * c) > near(two, 2 * c) + 10.0);
        CHECK(std::fabs(near(back, 2 * c) - near(one, 2 * c)) < 1.0 && near(back, g - c) < near(two, g - c) - 20.0);
        r.play(0.05, {message(0x80, 60, 0)});
        CHECK(!r.cell.synth.held() && level(r.play(3.0)) < level(one));
        CHECK(level(r.play(0.2)) < -100.0);
    });
    parts.push_back([] {   // the sub: an octave, two, a triangle and a sine
        Rig r;
        r.only("sub");
        for (int oct = 0; oct < 2; ++oct)
            for (int shape = 0; shape < 2; ++shape) {
                r.set("sub.oct", static_cast<float>(oct)), r.set("sub.shape", static_cast<float>(shape));
                const Sound s = r.note(69);
                const double hz = 220.0 / (1 << oct), third = at(s, 3.0 * hz, r.rate) / at(s, hz, r.rate);
                CHECK(std::fabs(cents(s, hz, r.rate)) <= 2.0);
                CHECK(shape == 0 ? third > 0.06 && third < 0.2 : third < 0.06);
                std::printf("sub -%d %s: third harmonic %.1f %%\n", oct + 1, shape ? "sine" : "triangle", 100.0 * third);
            }
    });
    // the filter: where its cutoff is, how steep, and what it sings
    for (const char* tube : {"6N1P", "6AK5", "NUTUBE", "ECC83"})
        parts.push_back([tube] {
            Rig r;
            r.only("noise");
            r.put(sFilter, tube);
            r.set("drive", 0.05f), r.set("vca.drive", 0.05f), r.set("cutoff", 1000);
            const auto band = [&](const Sound& s, double hz) { double e = 0.0; for (int i = -20; i <= 20; ++i) e += std::pow(at(s, hz * (1.0 + 0.012 * i), r.rate), 2.0); return 10.0 * std::log10(e); };
            const Sound s4 = r.note(60, 2.0);
            r.set("slope", 0);
            const Sound s2 = r.note(60, 2.0);
            const double steep = band(s4, 200) - band(s4, 4000), flat = band(s2, 200) - band(s2, 4000);
            CHECK(steep > 40.0 && steep < 56.0 && flat > 19.0 && flat < 30.0);
            r.set("slope", 1), r.only("osc1"), r.set("mix.osc1", 0.0f), r.set("mix.noise", 0.05f), r.set("reso", 1.0f), r.set("drive", 0.35f);
            std::array<double, 3> sings{};
            int k = 0;
            for (const float cutoff : {200.0f, 1000.0f, 5000.0f}) {
                r.set("cutoff", cutoff);
                Sound s = r.note(60, 0.7);
                CHECK(finite(s));
                s.erase(s.begin(), s.end() - 4096);   // short, so that it need not be hit to the hertz
                double best = 0.0, most = 0.0;
                for (double hz = cutoff * 0.4; hz < cutoff * 1.6; hz *= 1.004)
                    if (const double x = at(s, hz, r.rate); x > most) most = x, best = hz;
                sings[static_cast<std::size_t>(k++)] = best;
                if (most <= 0.03) std::printf("  %s at %.0f: %.4f\n", tube, static_cast<double>(cutoff), most);
                CHECK(most > 0.03 && best > cutoff * 0.55 && best < cutoff * 1.35);
            }
            std::printf("filter %s (%s): two octaves over it %.0f dB down, %.0f at 12 dB; sings at %.0f, %.0f, %.0f Hz for 200, 1000, 5000\n", tube, r.text("parts6").c_str(), steep, flat, sings[0], sings[1], sings[2]);
        });
    // the ring modulator, whatever it is made of: sums and differences, the two themselves kept down
    for (const char* part : {"6N1P", "NUTUBE", "1N34A", "1N4148", "BAT41", "AD633", "MC1496", "CD4066"})
        parts.push_back([part] {
            Rig r;
            r.only("ring");
            r.put(sRing, part), r.put(sRingAmp, "TL072");
            r.set("osc2.semi", 6), r.set("ring.drive", 0.2f);   // no fifth: its harmonics' differences are the oscillators' own notes
            const Sound s = r.note(60);
            const double a = hertz(60), b = hertz(66), sum = at(s, a + b, r.rate), difference = at(s, b - a, r.rate), first = at(s, a, r.rate), second = at(s, b, r.rate);
            CHECK(finite(s) && level(s) > -32.0 && level(s) < -12.0 && std::min(sum, difference) > 2.0 * std::max(first, second));
            r.put(sIron, "STEEL");
            CHECK(finite(r.note(60)) && level(r.note(60)) > -40.0);
            std::printf("ring %-7s %.0f dB; the oscillators %.0f dB under its sum\n", part, level(s), 20.0 * std::log10(sum / std::max(first, second)));
        });
    // every part in every socket, matched and as drawn: it fits or it says why not, and nothing blows up
    for (int half = 0; half < 4; ++half)
        parts.push_back([half] {
            Rig r;
            r.set("reso", 0.8f), r.set("mix.ring", 0.6f), r.set("mix.sub", 0.6f), r.set("sub.shape", 1), r.set("osc1.wave", 0.5f), r.set("drive", 0.7f);
            r.set("parts", static_cast<float>(half & 1));
            int refused = 0, warned = 0, silent = 0;
            for (int s = half < 2 ? 0 : 5; s < (half < 2 ? 5 : static_cast<int>(sockets)); ++s) {
                for (int t = 0; t < ownCount; ++t) {
                    r.set("tube" + std::to_string(s + 1), static_cast<float>(t));
                    r.soldered();
                    const Tube& tube = (*r.cell.on().tubes)[static_cast<std::size_t>(t)];
                    const std::string warning = r.text("warning" + std::to_string(s + 1));
                    if (!fits(tube, s)) {
                        CHECK(warning != "-");
                        ++refused;
                    } else if (warning != "-") {
                        ++warned;
                    }
                    const Sound x = r.note(48, 0.06);
                    if (!finite(x)) std::printf("  %s in %s\n", ownTubes[t], socketNames[s]);
                    CHECK(finite(x));
                    if (level(x) < -60.0) ++silent;
                    if (fits(tube, s) && (half & 1)) {
                        if (level(x) <= -45.0) std::printf("  %s in %s: %.0f dB\n", ownTubes[t], socketNames[s], level(x));
                        CHECK(level(x) > -45.0);
                    }
                }
                r.set("tube" + std::to_string(s + 1), static_cast<float>(socketTubes[s]));
            }
            std::printf("sockets %d..: %s: %d refused, %d warned about, %d silent\n", half < 2 ? 1 : 6, half & 1 ? "matched" : "as drawn", refused, warned, silent);
        });
    // the folder, while it plays: a new file is there with the next number, a wrong one says so, a changed one is heard
    parts.push_back([] {
        char own[] = "/tmp/valve_own_XXXXXX";
        CHECK(mkdtemp(own) != nullptr);
        const std::string d2 = own;
        {
            Shelf shelf(d2);
            CHECK(std::filesystem::exists(d2 + "/README.txt") && !shelf.look());
            std::ofstream(d2 + "/ZED.tube") << "name zed\nkind triode\nMU=20 EX=1.3 KG1=1000 KP=100 KVB=300\n";
            CHECK(shelf.look() && shelf.all()[ownCount].name == "ZED" && shelf.all()[ownCount].error.empty());
            std::ofstream(d2 + "/ACE.tube") << "kind triode\nmu 20\n";
            CHECK(shelf.look() && shelf.all()[ownCount + 1].name == "ACE" && shelf.all()[ownCount + 1].error == "NO kg1");
            std::ofstream(d2 + "/ZED.tube") << "name zed2\nkind triode\nMU=30 EX=1.3 KG1=1000 KP=100 KVB=300\n";
            CHECK(shelf.look() && shelf.all()[ownCount].name == "ZED2" && !shelf.look());
        }
        {
            Shelf again(d2);   // the numbers are kept, whatever the names' order
            CHECK(again.all()[ownCount].name == "ZED2" && again.all()[ownCount + 1].name == "ACE");
            std::filesystem::remove(d2 + "/ZED.tube");
            CHECK(again.look() && again.all()[ownCount].name.empty());
            std::ofstream(d2 + "/6N1P.tube") << "name mine\nkind triode\nMU=33 EX=1.4 KG1=1040 KP=300 KVB=300\n";
            CHECK(again.look() && again.all()[1].name == "MINE");
        }
        std::filesystem::remove_all(d2);
    });
    parts.push_back([dir] {   // seen by a synth that is playing, and no click when it goes in
        Rig r;
        r.set("mix.osc2", 0), r.set("f.env1", 0), r.set("env2.s", 1), r.set("age", 0);   // one steady tone
        r.play(0.3, {message(0x90, 45, 100)});
        std::ofstream(dir + "/NEWCOMER.tube") << "name newcomer\nkind triode\nMU=20 EX=1.3 KG1=1000 KP=100 KVB=300\ncurrent 2e-3\n";
        const std::string id = "shelf" + std::to_string(ownCount);
        const auto from = std::chrono::steady_clock::now();
        while (r.text(id) != "TNEWCOMER" && std::chrono::steady_clock::now() - from < std::chrono::seconds(30)) r.play(0.02), std::this_thread::sleep_for(std::chrono::milliseconds(5));
        CHECK(r.text(id) == "TNEWCOMER");
        float jump = 0.0f, usual = 0.0f, was = 0.0f;
        const auto steps = [&](float& most) { for (const float x : r.play(0.02)) most = std::max(most, std::fabs(x - was)), was = x; };
        for (int i = 0; i < 20; ++i) steps(usual);
        r.set("tube6", static_cast<float>(ownCount));
        const auto asked = std::chrono::steady_clock::now();
        while (r.cell.on().used[sFilter] != ownCount && std::chrono::steady_clock::now() - asked < std::chrono::seconds(20)) steps(jump), std::this_thread::sleep_for(std::chrono::milliseconds(5));
        for (int i = 0; i < 20; ++i) steps(jump);
        CHECK(r.cell.on().used[sFilter] == ownCount && jump < 1.6f * usual && level(r.play(0.3)) > -40.0);
        std::printf("a new tube goes in while it plays: largest step %.3f, %.3f before\n", static_cast<double>(jump), static_cast<double>(usual));
    });
    // what moves what
    parts.push_back([] {
        Rig r;
        r.only("osc1");
        const auto differs = [&](const std::string& id, float x) {
            const float was = r.values[static_cast<std::size_t>(r.index(id))];
            const Sound a = r.note(57, 0.4);
            r.set(id, x);
            const Sound b = r.note(57, 0.4);
            r.set(id, was);
            double most = 0.0;
            for (double hz = 60; hz < 6000; hz *= 1.06) most = std::max(most, std::fabs(20.0 * std::log10((at(a, hz, r.rate) + 1e-4) / (at(b, hz, r.rate) + 1e-4))));
            if (!finite(b) || most < 1.0) std::printf("  %s does little: %.2f dB\n", id.c_str(), most);
            CHECK(finite(b) && most >= 1.0);
        };
        r.set("cutoff", 700), r.set("lfo1.rate", 90), r.set("lfo2.rate", 333), r.set("env1.s", 0.6f), r.set("mix.osc2", 0.5f), r.set("mix.sub", 0.4f), r.set("mix.ring", 0.4f), r.set("mix.noise", 0.2f);
        for (const char* id : {"p.lfo1", "p.lfo2", "p.env1", "p.env2", "p.noise", "f.lfo1", "f.lfo2", "f.env1", "f.env2", "p.env3", "f.env3", "f.noise", "f.osc1", "f.osc2", "v.lfo1", "v.lfo2", "v.env1", "v.noise"}) differs(id, 0.7f);
        for (const char* id : {"reso", "drive", "key", "vca.drive", "mix.osc1", "colour", "osc1.wave", "ring.drive", "wheel"}) if (std::string(id) != "wheel") differs(id, 0.95f);
        for (const char* id : {"osc1.oct", "osc2.semi", "sub.oct", "sub.shape", "lfo1.shape"}) if (std::string(id) != "lfo1.shape" && std::string(id) != "sub.shape") differs(id, 1.0f);
        // an audio-rate LFO on the pitch makes sidebands its own distance away
        Rig q;
        q.only("osc1");
        q.set("lfo1.rate", 100), q.set("p.lfo1", 0.4f);
        Sound s = q.note(69);
        s.resize(2048);   // short: moved by octaves a volt, its middle is some hertz higher
        CHECK(at(s, 540, q.rate) > 0.01 && at(s, 340, q.rate) > 0.01);
        // and one of 500 s moves all the same
        q.set("lfo1.rate", 0.002f);
        CHECK(finite(q.note(69)) && q.text("lfo1.rate") == "500 S");
    });
    // the third envelope: it speeds an LFO up and slows it down, and holds a sound of its own to its end
    parts.push_back([] {
        Rig r;
        r.only("osc1"), r.set("env3.a", 0.001f), r.set("env3.s", 1), r.set("lfo1.rate", 100), r.set("v.lfo1", 0.5f);
        const auto side = [&](double hz) { return at(r.note(69, 0.6), 440.0 + hz, r.rate); };
        CHECK(side(100.0) > 0.01);
        r.set("lfo1.env3", 0.5f);   // two octaves
        CHECK(r.text("lfo1.env3") == "+2.0 OCT" && side(400.0) > 0.01 && side(100.0) < 0.002);
        r.set("lfo1.env3", -0.35355f);   // one down
        CHECK(side(50.0) > 0.01 && side(100.0) < 0.5 * side(50.0));   // the VCA, full, bends it a little
        r.set("lfo1.env3", 0), r.set("v.lfo1", 0), r.set("v.env2", 0), r.set("v.env3", 1), r.set("env3.r", 4);
        r.cell.reset();
        r.play(0.3, {message(0x90, 50, 100)}), r.play(1.5, {message(0x80, 50, 0)});
        CHECK(level(r.play(0.2)) > -45.0 && !r.cell.rests());
        r.set("v.env3", 0), r.set("v.env2", 1), r.set("env3.r", 20);   // not heard: not waited for
        r.play(0.3, {message(0x90, 50, 100)}), r.play(3.0, {message(0x80, 50, 0)});
        CHECK(r.cell.rests());
    });
    parts.push_back([] {   // started again by an LFO, by the clock, or only by keys
        Rig r;
        r.only("osc1"), r.set("env3.a", 0.001f), r.set("env3.d", 0.06f), r.set("env3.s", 0), r.set("v.env2", 0), r.set("v.env3", 1), r.set("lfo1.rate", 5);
        const auto bursts = [&](std::vector<cell::MidiEvent> midi) {   // in two seconds
            const Sound s = r.play(2.0, std::move(midi));
            int n = 0;
            bool loud = false;
            for (std::size_t i = 0; i + 960 <= s.size(); i += 960) {
                const double l = level(Sound(s.begin() + static_cast<long>(i), s.begin() + static_cast<long>(i) + 960));
                if (l > -26.0 && !loud) ++n, loud = true;
                if (l < -34.0) loud = false;
            }
            return n;
        };
        const int key = bursts({message(0x90, 57, 110)});
        r.set("env3.by", 1);
        const int slow = bursts({});
        r.set("env3.by", 3), r.set("env3.every", 3);
        const int beats = bursts({});
        r.set("env3.every", 2);
        const int eighths = bursts({});
        const int none = (bursts({message(0x80, 57, 0)}), bursts({}));
        std::printf("env 3 in two seconds: %d by the key, %d by an LFO of 5 Hz, %d by beats at 120, %d by eighths, %d with no key\n", key, slow, beats, eighths, none);
        CHECK(key == 1 && slow >= 9 && slow <= 11 && beats >= 4 && beats <= 5 && eighths >= 7 && eighths <= 9 && none == 0);
        r.set("open", 0.01f);   // open with no key: it is started all the same
        r.play(0.1);
        CHECK(bursts({}) >= 7);
        r.set("open", 0), r.play(2.0);
        CHECK(r.cell.rests());
    });
    parts.push_back([] {   // the oscillators bend each other, and the folder
        Rig r;
        r.only("osc1"), r.set("osc2.oct", 1);
        const auto third = [&](const Sound& s) { return at(s, 3.0 * hertz(57), r.rate) / at(s, hertz(57), r.rate); };
        r.set("osc1.shape", 1);
        const Sound plain = r.note(57);
        CHECK(std::fabs(third(plain) - 0.111) < 0.03);
        r.set("osc1.fold", 0.5f);
        const Sound folded = r.note(57);
        CHECK(finite(folded) && third(folded) > 1.0 && std::fabs(cents(folded, hertz(57), r.rate)) <= 2.0);
        r.set("osc1.fold", 0), r.set("osc1.fold.move", 0.5f), r.set("osc1.by", 3);   // ENV 2 stands at 1
        CHECK(third(r.note(57)) > 1.0);
        r.set("osc1.fold.move", 0), r.set("osc1.shape", 0), r.set("osc2.semi", 5);   // not in tune with it: sidebands
        const double c = hertz(57), m = hertz(57 + 17);
        const auto sides = [&](const Sound& s) { return std::max(at(s, m - c, r.rate), at(s, 2.0 * m - c, r.rate)); };
        const double before = sides(r.note(57));
        r.set("osc1.fm", 0.6f);
        const Sound fm = r.note(57);
        CHECK(finite(fm) && sides(fm) > 5.0 * before && at(fm, c, r.rate) > 0.01);   // linear: the note stays
        r.set("osc1.fm", 0), r.set("osc1.cross", 0.6f);
        const Sound cross = r.note(57);
        CHECK(finite(cross) && level(cross) > -40.0 && at(cross, c, r.rate) < 0.7 * at(fm, c, r.rate) + 0.05);
        r.set("osc2.cross", 1), r.set("osc2.fm", 1), r.set("osc1.cross", 1), r.set("osc1.fm", 1), r.set("osc1.fold", 1), r.set("osc2.fold", 1), r.set("mix.osc2", 1);
        CHECK(finite(r.note(90)) && finite(r.note(30)) && level(r.note(30)) > -40.0);
    });
    // the power: nothing where it is as drawn, and what each of it does; between two supplies as if made for that one
    parts.push_back([] {
        const auto rig = [](Rig& r) {
            r.only("osc1");
            r.set("mix.sub", 0.6f), r.set("sub.shape", 1), r.set("cutoff", 6000), r.set("vca.drive", 0.6f);
        };
        Rig r;
        rig(r), r.soldered();
        const double usual = level(r.note(45, 0.4));
        const auto with = [&](const std::string& id, float x) {
            const float was = r.values[static_cast<std::size_t>(r.index(id))];
            r.set(id, x);
            r.play(id == "heater" ? 25.0 : 0.05);   // they cool slowly
            const Sound s = r.note(45, 0.4);
            CHECK(finite(s));
            r.set(id, was);
            r.play(id == "heater" ? 25.0 : 0.05);
            return s;
        };
        const double second = at(r.note(45, 0.4), 165.0, r.rate);   // the triangle's: a sine has little of it
        CHECK(at(with("supply", 40), 165.0, r.rate) > 3.0 * second);
        CHECK(level(with("supply", 20)) < usual - 10.0 && level(with("current", 0.1f)) < usual - 10.0 && level(with("current", 1.5f)) > usual + 1.0);
        CHECK(level(with("heater", 0.5f)) < usual - 1.0 && level(with("heater", 0.4f)) < usual - 20.0);
        const Sound hum = with("hum", 1), sag = with("sag", 1);
        CHECK(at(hum, 210.0, r.rate) > 4.0 * at(r.note(45, 0.4), 210.0, r.rate));   // 110 and 100
        CHECK(std::fabs(level(sag) - usual) > 1.0);
        CHECK(std::fabs(level(r.note(45, 0.4)) - usual) < 0.1);   // and all of it back
        // the cathodes: seconds, not at once
        r.set("heater", 0.4f), r.play(0.3);
        CHECK(r.cell.synth.power.kelvin[0] > 0.95);
        r.play(70.0);
        CHECK(std::fabs(r.cell.synth.power.kelvin[0] - std::pow(0.4, 2.0 / 5.2)) < 0.01);
        r.set("heater", 1), r.play(30.0);
        CHECK(r.cell.synth.power.kelvin[0] > 0.999);
        // whose it is
        r.set("power.to", 1), r.set("current", 0.1f);
        CHECK(std::fabs(level(r.note(45, 0.4)) - usual) < 0.5);
        r.set("power.to", 2);
        CHECK(level(r.note(45, 0.4)) < usual - 10.0);
        // a plate with too much is named, and only while it has
        r.set("current", 1), r.set("power.to", 0), r.set("supply", 250);
        CHECK(r.text("supply") == "250 V");   // the 6AK5 bears 180
        CHECK(r.text("warning8").rfind("OVER ITS", 0) == 0);
        r.set("supply", 150);
        CHECK(r.text("warning8").rfind("OVER ITS", 0) != 0);
    });
    parts.push_back([] {   // the volts moved by each, at audio rate too: finite, heard, no more at the end than it was
        Rig r;
        r.only("osc1"), r.set("lfo1.rate", 300), r.set("lfo2.rate", 4), r.set("supply", 110), r.set("reso", 0.7f), r.set("cutoff", 2000), r.soldered();
        const Sound still = r.note(45, 0.4);
        for (const char* id : {"s.env1", "s.env2", "s.env3", "s.lfo1", "s.lfo2", "s.noise", "s.osc1"}) {
            r.set(id, 1.0f);
            const Sound s = r.note(45, 0.4);
            r.set(id, 0.0f);
            double other = 0.0;
            for (std::size_t i = 0; i < s.size(); ++i) other += std::pow(static_cast<double>(s[i] - still[i]), 2.0);
            CHECK(finite(s) && 10.0 * std::log10(other / static_cast<double>(s.size())) > level(still) - 25.0);
        }
    });
    for (const char* tube : {"6N1P", "ECC82", "NUTUBE"})
        parts.push_back([tube] {
            std::ifstream f(std::string("../src/POLY/VALVE/tubes/") + tube + ".tube");
            std::stringstream s;
            s << f.rdbuf();
            const Tube t = parse(s.str());
            const Parts p = pairParts(t);
            Pair all;
            all.make(t, p);
            double worst = 200.0;
            for (const double share : {0.25, 0.36, 0.55, 0.8, 1.4}) {
                Parts own = p;
                own.supply *= share;
                Pair exact;
                exact.make(t, own, 0.03, false);
                double e = 0.0, whole = 0.0;
                for (const float y : {0.2f, 0.5f, 1.0f, 1.2f})
                    for (float x = -1.0f; x <= 1.0f; x += 0.05f) {
                        const float v = x * static_cast<float>(all.reach), a = all.at(v, y, Rail::at(share), 0.0f), b = exact.at(v, y);
                        e += static_cast<double>((a - b) * (a - b)), whole += static_cast<double>(b * b);
                    }
                worst = std::min(worst, 10.0 * std::log10(whole / (e + 1e-30)));
            }
            CHECK(worst > 30.0);
            std::printf("%s between two supplies: %.0f dB under it at worst\n", tube, worst);
        });
    // resting, a wild value, other rates, open with no key
    parts.push_back([] {
        Rig r;
        r.play(0.2, {message(0x90, 50, 100)});
        CHECK(!r.cell.rests());
        r.play(3.0, {message(0x80, 50, 0)});
        CHECK(r.cell.rests() && level(r.play(0.1)) < -190.0);
        r.play(0.05, {message(0xD0, 90, 0), message(0xB0, 1, 90)});
        CHECK(r.cell.rests());
        CHECK(level(r.play(0.3, {message(0x90, 50, 100)})) > -40.0);
        r.set("cutoff", std::numeric_limits<float>::quiet_NaN());
        CHECK(finite(r.play(0.2)) && level(r.play(0.2)) > -40.0);
        r.play(3.0, {message(0x80, 50, 0)});
        r.set("open", 0.8f);
        r.play(0.2);
        CHECK(level(r.play(0.3)) > -40.0);
        r.set("open", 0.0f), r.set("hit", 1);
        r.play(0.1);
        CHECK(r.cell.synth.held());
        r.set("hit", 0), r.play(0.1);
        CHECK(!r.cell.synth.held());
        r.set("channel", 3);
        r.play(0.05, {message(0x90, 50, 100)});
        CHECK(!r.cell.synth.held());
        r.play(0.05, {message(0x92, 50, 100)});
        CHECK(r.cell.synth.held());
        for (const double rate : {44100.0, 96000.0}) {
            Rig q(rate);
            q.only("osc1");
            CHECK(std::fabs(cents(q.note(69, 0.6), 440.0, rate)) <= 2.0);
        }
        // every value at its ends, all at once and one by one
        Rig w;
        for (const bool high : {false, true}) {
            for (int i = 0; i < vSocket; ++i) w.values[static_cast<std::size_t>(i)] = high ? w.d.params[i].max : w.d.params[i].min;
            w.give(), w.soldered();
            CHECK(finite(w.play(0.5, {message(0x90, 40, 127), message(0x90, 90, 127)}), 60.0f));
        }
    });
    std::vector<std::thread> each;
    std::atomic<std::size_t> next{0};
    for (unsigned i = std::clamp(std::thread::hardware_concurrency(), 4u, 14u) - 2; i > 0; --i)
        each.emplace_back([&] { for (std::size_t p; (p = next.fetch_add(1)) < parts.size();) parts[p](); });
    for (std::thread& t : each) t.join();

    // the program itself, as the core has it
    {
        CellHost host("valve", "./valve_test", 0);
        const auto by = [](double seconds, const std::function<bool()>& done) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
            while (!done() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            return done();
        };
        CHECK(by(20.0, [&] { return host.live(); }));
        CHECK(host.paramIndex("cutoff") >= 0 && host.paramIndex("tube11") == vSocket + 10 && host.paramIndex("shelf47") == vTube + 47 && host.paramIndex("b.cutoff") == vBank && host.paramIndex("morph") < cell::modParams);
    }
    std::filesystem::remove_all(dir);
    std::printf(failures ? "%d FAILED\n" : "test_valve: ok\n", failures.load());
    return failures ? 1 : 0;
}
