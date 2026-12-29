// The QuadraVerb Plus insert, with the firmware in it (built only when the ROM is there:
// src/MIXER/QUADRAVERB/rom/README.md). The cell's class is driven directly: every control in every
// configuration and type, set and read back from the firmware's own memory and off its display; programs
// and what follows them; then the sound - MIX, DRY, POWER, resting, the sampler, a NaN.
#define main quadraverbMain
#include "MIXER/QUADRAVERB/main.cpp"
#undef main

#include "CELLS/CellHost.hpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <functional>
#include <random>
#include <set>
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

constexpr double rate = 44100.0;
constexpr unsigned int frames = 128;
using Sound = std::vector<float>;

struct Rig {
    Quadraverb cell;
    cell::Descriptor d{};
    std::vector<float> values;
    std::array<float, meterCount> meters{};
    Rig()
    {
        describe(d);
        CHECK(static_cast<int>(d.paramCount) == valueCount);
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
    void set(const std::string& id, float x)
    {
        values[static_cast<std::size_t>(index(id))] = x;
        cell.setParams(values.data(), valueCount);
    }
    float get(const std::string& id) const { return values[static_cast<std::size_t>(index(id))]; }
    std::string text(const std::string& id) const
    {
        const int i = index(id);
        char t[cell::textSize] = "";
        const cell::ParamInfo& p = d.params[i];
        if (p.kind == cell::option) std::snprintf(t, sizeof t, "%s", p.optionNames[static_cast<int>(get(id))]);
        cell.paramText(i, get(id), t, sizeof t);
        return t;
    }
    void fresh()
    {
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values[i] = d.params[i].def;
        cell.setParams(values.data(), valueCount);
    }
    void run(Sound& l, Sound& r)
    {
        for (std::size_t i = 0; i + frames <= l.size(); i += frames) {
            cell::Io io{};
            for (int c = 0; c < cell::maxChannels; ++c) io.in[c] = c & 1 ? &r[i] : &l[i];
            float a[frames], b[frames];
            io.out[0] = a, io.out[1] = b;
            io.frames = frames;
            cell.process(io);
            std::copy(a, a + frames, &l[i]);
            std::copy(b, b + frames, &r[i]);
            std::array<float, meterCount> now{};
            cell.readMeters(now.data(), meterCount);
            meters = now;
        }
    }
    void idle(double seconds)
    {
        Sound l(static_cast<std::size_t>(seconds * rate) / frames * frames + frames, 0.0f), r = l;
        run(l, r);
    }
    /// @brief Until the firmware has all it should; how long it took.
    double settle()
    {
        double t = 0.0;
        for (idle(0.01); cell.working() && t < 20.0; t += 0.01) idle(0.01);
        CHECK(t < 20.0);
        return t;
    }
    int raw(const Control& c) const { return c.bytes == 2 ? cell.buffer()[c.at] * 256 + cell.buffer()[c.at + 1] : cell.buffer()[c.at]; }
};

double level(const Sound& s, std::size_t from = 0)
{
    double sum = 0.0;
    for (std::size_t i = from; i < s.size(); ++i) sum += static_cast<double>(s[i]) * static_cast<double>(s[i]);
    return 10.0 * std::log10(sum / static_cast<double>(s.size() - from) + 1e-20);
}
Sound drums(double seconds)
{
    static std::minstd_rand dice(11);
    Sound s(static_cast<std::size_t>(seconds * rate) / frames * frames);
    for (std::size_t i = 0; i < s.size(); ++i) {
        const double t = std::fmod(static_cast<double>(i) / rate, 0.25);
        s[i] = static_cast<float>(std::exp(-t * 14.0) * (0.6 * std::sin(2.0 * M_PI * 70.0 * t) + 0.2 * (static_cast<double>(dice()) / 1073741824.0 - 1.0)));
    }
    return s;
}
bool finite(const Sound& s) { return std::all_of(s.begin(), s.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 8.0f; }); }

/// @brief One configuration with every type it has: each control on its pages, set at random and to its ends.
void controlsOf(int config, int& tested, std::set<int>& seen)
{
    Rig rig;
    std::mt19937 dice(static_cast<unsigned>(100 + config));
    double slowest = 0.0;
    const bool pitch = config == cfgQuad || config == cfgFiveBand, noReverb = config == cfgGraphic || config == cfgFiveBand || config == cfgSampling;
    for (int round = 0; round < 6; ++round) {
        rig.fresh();
        rig.set("program", static_cast<float>((round * 17 + config) % programs));
        rig.set("config", static_cast<float>(config));
        if (!noReverb) rig.set("rev.type", static_cast<float>(round % 5));
        if (config != cfgThreeBand && config != cfgSampling) rig.set("dly.type", static_cast<float>(round % (config == cfgFiveBand ? 4 : 3)));
        if (pitch) rig.set("pch.mode", static_cast<float>(round)), rig.set("mix.source", static_cast<float>(round % 4));
        if (config == cfgThreeBand) rig.set("pch.chorus", static_cast<float>(round % 2));
        rig.settle();
        CHECK(rig.cell.buffer()[configAt] == config);
        const Places places = rig.cell.where();
        std::vector<int> want(static_cast<std::size_t>(places.count));
        for (int turn = 0; turn < 3; ++turn) {
            for (int i = 0; i < places.count; ++i) {
                const Place& p = places.list[static_cast<std::size_t>(i)];
                const Control& c = controls[p.control];
                seen.insert(p.control);
                const std::string id = c.id;
                if (id == "rev.type" || id == "dly.type" || id == "pch.mode" || id == "pch.chorus" || id == "mix.source") {
                    want[static_cast<std::size_t>(i)] = rig.raw(c);
                    continue;
                }
                int top = c.max;
                if (id == "dly.time" || id == "dly.time.r") top = longest(config, rig.raw(controls[find("dly.type")]));
                if (p.tap > 0 && c.bytes == 2) top = 180;   // eight of them share the memory
                int low = 0;
                if (c.show == Show::hertz) low = c.at == 0x09 || c.at == 0x13 ? 2000 : c.at == 0x04 ? 200 : c.at == 0x42 ? 1 : 20;
                if (c.show == Show::octaves) low = 20;
                if (c.show == Show::millis) low = 1;
                if (id == "smp.length") low = 5;
                if (id == "rev.in1") low = config == cfgQuad || config == cfgThreeBand ? 0 : 1, top = config == cfgThreeBand ? 1 : 3;
                int x = turn == 0 ? low + static_cast<int>(dice() % static_cast<unsigned>(top - low + 1)) : turn == 1 ? top : low;
                if (c.show == Show::target) x = targetOf(rig.cell.now(), x);
                if (config == cfgSampling && (c.at == 0x18 || c.at == 0x19)) x = turn == 0 ? 30 : turn == 1 ? 60 : 10;   // start and length share the memory
                want[static_cast<std::size_t>(i)] = x;
                rig.set(id, static_cast<float>(x));
            }
            const double took = rig.settle();
            if (turn == 0) slowest = std::max(slowest, took / places.count);
            for (int i = 0; i < places.count; ++i) {
                const Control& c = controls[places.list[static_cast<std::size_t>(i)].control];
                ++tested;
                if (rig.raw(c) != want[static_cast<std::size_t>(i)]) {
                    std::printf("  config %d round %d turn %d: %s is %d, not %d (page %d)\n", config, round, turn, c.id, rig.raw(c),
                                want[static_cast<std::size_t>(i)], places.list[static_cast<std::size_t>(i)].page);
                    CHECK(false);
                }
            }
        }
        // let go of everything: the program again
        for (int i = 0; i < places.count; ++i) rig.set(controls[places.list[static_cast<std::size_t>(i)].control].id, -1.0f);
        rig.settle();
        const Places back = rig.cell.where();
        for (int i = 0; i < back.count; ++i) {
            const int k = back.list[static_cast<std::size_t>(i)].control;
            const float has = rig.cell.stands(ownFirst + k, -1.0f);
            if (rig.raw(controls[k]) != static_cast<int>(has)) std::printf("  config %d round %d: %s back to %d, the program has %.0f\n", config, round, controls[k].id, rig.raw(controls[k]), static_cast<double>(has));
            CHECK(rig.raw(controls[k]) == static_cast<int>(has));
        }
    }
    std::printf("quadraverb: configuration %d, %.0f ms an edit\n", config, slowest * 1000.0);
}

/// @brief The texts against the unit's own display, control by control.
void texts()
{
    Rig rig;
    int named = 0, wrong = 0;
    const auto shown = [&](const char* id, float x, const char* ours, const char* theirs) {
        rig.set(id, x);
        rig.idle(0.15);
        const std::string lines = rig.cell.line(0) + "|" + rig.cell.line(1);
        if (rig.text(id) != ours || lines.find(theirs) == std::string::npos) std::printf("  %s: '%s' (%s), the unit '%s' (%s)\n", id, rig.text(id).c_str(), ours, lines.c_str(), theirs);
        CHECK(rig.text(id) == ours && lines.find(theirs) != std::string::npos);
    };
    rig.set("program", 0), rig.idle(0.5);
    CHECK(rig.text("program") == "EQ+CRS+DLY+RVB");
    shown("rev.decay", 42, "42", "42");
    shown("rev.diffusion", 4, "5", "5");
    shown("rev.low", 13, "-47", "-47");
    shown("rev.premix", 9, "< 90", "90  POST");
    shown("dly.time", 333, "333 ms", "333 milli");
    shown("eq.low.gain", 100, "-9.00 dB", "-09.00dB");
    shown("eq.mid.width", 150, "1.50 oct", "1.50 OCT");
    shown("eq.high.freq", 9000, "9000 Hz", "09000Hz");
    shown("pch.speed", 10, "11", "11");
    shown("mod1.amount", 119, "+20", "+20");
    shown("mod1.source", 5, "MOD WHEEL", "CONTROLLER 001");
    shown("rev.in1", 2, "PITCH OUT", "PITCH OUTPUT");
    shown("rev.type", 2, "CHAMBER", "CHAMBER");
    shown("dly.type", 2, "PING PONG", "PING PONG");
    shown("pch.mode", 5, "PHASER", "PHASE SHIFTER");
    const char* const units[] = {"LOW EQ FREQUENCY", "LOW EQ AMPLITUDE", "MID EQ FREQUENCY", "MID EQ BANDWIDTH", "MID EQ AMPLITUDE", "HI EQ FREQUENCY", "HI EQ AMPLITUDE"};
    const char* const oursIs[] = {"LOW FREQ", "LOW GAIN", "MID FREQ", "MID WIDTH", "MID GAIN", "HIGH FREQ", "HIGH GAIN"};
    for (int i = 0; i < 7; ++i) shown("mod1.target", static_cast<float>(48 + i), oursIs[i], units[i]);
    // every target of every configuration: ours, and the unit's name for it
    for (int c = 0; c < cfgSampling; ++c)
        for (int type = 0; type < 5; ++type) {
            rig.set("program", static_cast<float>(type * 7)), rig.set("config", static_cast<float>(c));
            rig.set("rev.type", static_cast<float>(type)), rig.set("dly.type", static_cast<float>(std::min(type, c == cfgFiveBand ? 3 : 2)));
            rig.set("pch.mode", static_cast<float>(type + 1)), rig.set("mix.source", static_cast<float>(type & 1));
            rig.settle();
            for (int raw = 0; raw <= 68; ++raw) {
                const char* name = targetName(rig.cell.now(), raw);
                if (!name) continue;
                rig.set("mod1.target", static_cast<float>(raw));
                rig.settle();
                rig.idle(0.05);   // its display is written after its memory
                std::string unit = rig.cell.line(1), key = name;
                const std::size_t space = key.rfind(' ');
                // the last word's first letters are in the unit's too, however either shortens it
                const std::string last = key.substr(space == std::string::npos ? 0 : space + 1).substr(0, 3), first = key.substr(0, 2);
                const bool level = raw >= 64, right = key.back() == 'R' || key.back() == 'L';
                const std::string its = c == cfgGraphic && raw >= 48 && raw < 64 ? key.substr(0, space) + (key.find("KHZ") != std::string::npos ? "KHz" : "Hz")
                                        : last == "WID" ? (unit.find("WDTH") != std::string::npos ? "WDTH" : "WID") : last == "SEP" ? "STEREO"
                                        : last == "HIG" ? " HI " : last == "GAI" ? "AMP" : last == "DEC" && rig.cell.now().reverb == 4 && raw == 3 ? "TIME" : last;
                const bool fits = rig.raw(controls[find("mod1.target")]) == raw && unit.find(level || right ? first == "DL" ? "DEL" : first == "EF" ? "EFFECT" : first == "DI" ? "DIRECT" : first : its) != std::string::npos;
                if (!fits) std::printf("  config %d type %d target %d: '%s', the unit '%s'\n", c, type, raw, name, unit.c_str());
                ++named, wrong += !fits;
            }
        }
    std::printf("quadraverb: %d targets, %d read otherwise on the unit\n", named, wrong);
    CHECK(wrong == 0);
    rig.fresh();
    rig.set("program", 88), rig.idle(0.5);
    CHECK(rig.text("config") == "RING MOD");
    shown("ring.shift", 77, "77 Hz", "77Hz");
    rig.set("program", 89), rig.idle(0.5);
    CHECK(rig.text("config") == "RESONATOR");
    shown("res.3", 31, "+7 st", "+07 SEMI");
    rig.set("program", 80), rig.idle(0.5);
    shown("tap5.pan", 121, "> 22", "TAP 5 PANNING");
    rig.set("program", 85), rig.idle(0.5);
    CHECK(rig.text("config") == "SAMPLING");
    shown("smp.length", 120, "1.20 s", "1.20 SECONDS");
}

void sound()
{
    Rig rig;
    // every program: what comes out, against what went in
    double least = 99.0, most = -99.0;
    for (int p = 0; p < programs; ++p) {
        rig.set("program", static_cast<float>(p));
        rig.idle(0.4);
        Sound l = drums(1.0), r = l;
        const double in = level(l);
        rig.run(l, r);
        CHECK(finite(l) && finite(r));
        const double by = 10.0 * std::log10((std::pow(10.0, level(l) / 10.0) + std::pow(10.0, level(r) / 10.0)) / 2.0) - in;
        if (p != 85) least = std::min(least, by), most = std::max(most, by);   // 85 waits for its sampler
        if (by < -14.0 || by > 6.0) std::printf("  program %d %s: %+.1f dB\n", p, rig.text("program").c_str(), by);
    }
    std::printf("quadraverb: the programs play %+.1f to %+.1f dB of what goes in\n", least, most);
    CHECK(most < 12.0 && least > -40.0);

    // MIX at nothing, and POWER off: the sound that went in, late by the unit's own delay and nothing else
    for (const char* how : {"mix", "power"}) {
        rig.fresh();
        rig.set(how, 0);
        rig.idle(0.3);
        const Sound in = drums(0.5);
        Sound l = in, r = in;
        rig.run(l, r);
        std::size_t lag = 0;
        double best = 1e9;
        for (std::size_t k = 0; k < 400; ++k) {
            double e = 0.0;
            for (std::size_t i = 4000; i < 8000; ++i) e += std::fabs(static_cast<double>(l[i]) - static_cast<double>(in[i - k]));
            if (e < best) best = e, lag = k;
        }
        std::printf("quadraverb: %s 0 is the dry sound, %zu samples late\n", how, lag);
        CHECK(best == 0.0 && l == r);
        CHECK(lag > 0 && lag < 400);
    }
    // the unit's own direct signal lines up with the dry one: half of each does not comb
    rig.fresh();
    rig.set("program", 0);
    rig.idle(0.4);
    for (const char* id : {"mix.eq", "mix.pitch", "mix.delay", "mix.reverb"}) rig.set(id, 0);
    rig.set("mix.source", 0), rig.set("mix.effects", 0), rig.set("mix.eq", 60);   // from before the EQ its level is that of the direct signal
    rig.settle();
    double direct[3];
    for (int k = 0; k < 3; ++k) {
        rig.set("mix", static_cast<float>(k) * 0.5f);
        Sound l(static_cast<std::size_t>(0.5 * rate) / frames * frames), r;
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = static_cast<float>(0.2 * std::sin(2.0 * M_PI * 5000.0 * static_cast<double>(i) / rate));
        r = l;
        rig.run(l, r);
        direct[k] = level(l, l.size() / 2);
    }
    std::printf("quadraverb: 5 kHz dry %.1f, half %.1f, unit's direct %.1f dBFS\n", direct[0], direct[1], direct[2]);
    CHECK(direct[1] > direct[0] - 1.0);
    // DRY killed: with the effects at nothing, nothing
    rig.set("dry", 0), rig.set("mix", 1);
    {
        Sound l = drums(1.0), r = l;
        const double in = level(l);
        rig.run(l, r);
        std::printf("quadraverb: the direct signal killed: %.0f dB\n", level(l, l.size() / 2) - in);
        CHECK(level(l, l.size() / 2) - in < -40.0);
    }
    // it rests: silence in, the tail out, then nothing, to the bit; and a sound wakes it
    rig.fresh();
    rig.idle(0.3);
    {
        Sound l = drums(0.5), r = l;
        rig.run(l, r);
        Sound tail(static_cast<std::size_t>(rate) / frames * frames, 0.0f), tail2 = tail;
        rig.run(tail, tail2);
        CHECK(level(tail) > -70.0);   // the hall rings on
        int seconds = 1;
        for (; seconds < 40; ++seconds) {
            Sound a(static_cast<std::size_t>(rate) / frames * frames, 0.0f), b = a;
            rig.run(a, b);
            if (std::all_of(a.begin(), a.end(), [](float x) { return x == 0.0f; }) && std::all_of(b.begin(), b.end(), [](float x) { return x == 0.0f; })) break;
        }
        std::printf("quadraverb: silent %d s after the sound\n", seconds);
        CHECK(seconds < 40);
        Sound again = drums(0.5), again2 = again;
        const double in = level(again);
        rig.run(again, again2);
        CHECK(level(again) > in - 20.0);
        rig.set("hiss", 1);
        for (const char* id : {"mix.effects", "mix.eq"}) rig.set(id, 0);
        rig.settle();
        Sound quietly(static_cast<std::size_t>(0.3 * rate) / frames * frames, 0.0f), other = quietly;
        rig.run(quietly, other);
        std::printf("quadraverb: with HISS, %.0f dBFS behind the sound\n", level(quietly));
        CHECK(level(quietly) > -130.0 && level(quietly) < -60.0);
    }
    // the sampler: RECORD, a sound, then it plays it with nothing going in
    rig.fresh();
    rig.set("program", 85);
    rig.idle(0.5);
    rig.set("smp.audio", 0), rig.set("smp.mode", 0);
    rig.idle(0.3);
    rig.set("smp.record", 1), rig.idle(0.02), rig.set("smp.record", 0);   // a short tap
    {
        Sound l = drums(1.0), r = l;
        rig.run(l, r);
        CHECK(rig.meters[mSampler] == 2.0f);
        rig.idle(1.2);
        CHECK(rig.meters[mSampler] == 3.0f);
        Sound a(static_cast<std::size_t>(rate) / frames * frames, 0.0f), b = a;
        rig.run(a, b);
        std::printf("quadraverb: the sampler plays back at %.1f dBFS\n", level(a));
        CHECK(level(a) > -40.0);
        rig.set("smp.play", 1), rig.idle(0.02), rig.set("smp.play", 0), rig.idle(0.3);
        CHECK(rig.meters[mSampler] == 4.0f);
    }
    // a NaN is no sound, and does not stay
    rig.fresh();
    rig.idle(0.5);
    {
        Sound l = drums(0.3), r = l;
        l[1000] = NAN, r[2000] = INFINITY;
        rig.run(l, r);
        CHECK(finite(l) && finite(r));
    }
    // a control turned without pause: the last value, soon
    rig.set("program", 0), rig.idle(0.5);
    for (int i = 0; i < 300; ++i) rig.set("rev.decay", static_cast<float>(i % 100)), rig.idle(0.001);
    rig.set("rev.decay", 37), rig.idle(0.12);
    CHECK(rig.raw(controls[find("rev.decay")]) == 37);
}

void presetFile()
{
    Rig rig;
    std::ifstream in("../src/MIXER/QUADRAVERB/presets.txt");
    int count = 0;
    std::string name;
    for (std::string l; std::getline(in, l);) {
        if (l.empty() || l[0] == '#') continue;
        if (l.rfind("preset ", 0) == 0) {
            ++count, name = l.substr(7);
            CHECK(name.size() < 24);
            continue;
        }
        std::istringstream f(l);
        std::string id;
        float x = 0.0f;
        CHECK(static_cast<bool>(f >> id >> x));
        const cell::ParamInfo& p = rig.d.params[rig.index(id)];
        CHECK(x >= p.min && x <= p.max);
    }
    CHECK(count >= programs);
    std::printf("quadraverb: %d presets\n", count);
}

/// @brief The program itself, sent no sound at all: what is asked of it lands, and is told.
void unheard()
{
    CellHost host("quadraverb", "./quadraverb_test", 0);
    const auto by = [](double seconds, const std::function<bool()>& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (!done() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return done();
    };
    CHECK(by(5.0, [&] { return host.live(); }));
    const int program = host.paramIndex("program"), config = host.paramIndex("config"), low = host.paramIndex("geq.16"), decay = host.paramIndex("rev.decay");
    const auto at = [&](int i) { float v = -9.0f; host.stands(0, i, v); return static_cast<int>(v); };
    const auto begun = std::chrono::steady_clock::now();
    CHECK(by(3.0, [&] { return at(config) == cfgThreeBand; }));   // CONCERT HALL 2, the first
    const int was = at(decay);
    host.setParam(0, config, cfgGraphic);
    CHECK(by(3.0, [&] { return at(config) == cfgGraphic && at(low) == 14; }));
    host.setParam(0, config, -1.0f);
    host.setParam(0, program, 88.0f);
    CHECK(by(3.0, [&] { return at(config) == cfgRing && at(decay) != was; }));
    std::printf("quadraverb: three programs without a sound in %.2f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
}

}  // namespace

int main(int argc, char** argv)
{
    const std::string part = argc > 1 ? argv[1] : "";
    const auto begun = std::chrono::steady_clock::now();
    if (part.empty() || part == "controls") {
        // a configuration a thread: each has a unit of its own
        std::array<int, configCount> each{};
        std::array<std::set<int>, configCount> of;
        std::vector<std::thread> threads;
        for (int c = 0; c < configCount; ++c) threads.emplace_back([&, c] { controlsOf(c, each[static_cast<std::size_t>(c)], of[static_cast<std::size_t>(c)]); });
        for (std::thread& t : threads) t.join();
        int tested = 0;
        std::set<int> seen;
        for (std::size_t c = 0; c < configCount; ++c) tested += each[c], seen.insert(of[c].begin(), of[c].end());
        std::printf("quadraverb: %d settings read back from the firmware, %zu of %d controls\n", tested, seen.size(), controlCount);
        for (int i = 0; i < controlCount; ++i)
            if (!seen.count(i)) {
                std::printf("  never placed: %s\n", controls[i].id);
                CHECK(false);
            }
    }
    if (part.empty() || part == "sound") texts(), sound(), presetFile(), unheard();
    std::printf("quadraverb: %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
    if (failures) std::printf("%d FAILED\n", failures.load());
    else std::printf("all quadraverb tests passed\n");
    return failures ? 1 : 0;
}
