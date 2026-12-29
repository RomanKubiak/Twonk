// The DEXED, its class driven directly: against the engine played as Dexed's own loop plays it, sample for sample; its
// notes in tune; all 1056 voices; the pedal, MONO, UNISON, the glide, the wheels; a value turned while a note sounds;
// the panel's algorithms against the engine's; cartridges from a folder; resting; then the program in a process of its own.
// `test_dexed levels` prints how loud the voices are.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#define main dexedMain
#include "../cells/dexed/main.cpp"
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

using Wave = std::vector<float>;

cell::MidiEvent message(int status, int a, int b, unsigned frame = 0)
{
    cell::MidiEvent e{};
    e.frame = frame;
    e.bytes[0] = static_cast<std::uint8_t>(status), e.bytes[1] = static_cast<std::uint8_t>(a), e.bytes[2] = static_cast<std::uint8_t>(b);
    return e;
}

struct Rig {
    std::unique_ptr<DexedCell> made = std::make_unique<DexedCell>();
    DexedCell& cell = *made;
    cell::Descriptor d{};
    std::vector<float> values;
    Wave right;
    Rig()
    {
        describe(d);
        CHECK(static_cast<int>(d.paramCount) == valueCount && static_cast<int>(d.meterCount) == meterCount);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values.push_back(d.params[i].def);
        values[vProgram] = values[vBank] = 0.0f;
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
    void sine()   // one plain operator
    {
        for (int i = 0; i < voiceValues; ++i) values[static_cast<std::size_t>(voiceFirst + i)] = static_cast<float>(plain()[order()[static_cast<std::size_t>(i)]]);
        give();
    }
    std::string text(const std::string& id) const
    {
        char t[cell::textSize] = "";
        const int i = index(id);
        cell.paramText(i, values[static_cast<std::size_t>(i)], t, sizeof t);
        return t;
    }
    Wave play(double seconds, std::vector<cell::MidiEvent> midi = {}, unsigned frames = 128)
    {
        Wave s;
        right.clear();
        std::array<std::array<float, 512>, 2> out{};
        while (static_cast<double>(s.size()) < seconds * 48000.0) {
            cell::Io io{};
            io.frames = frames;
            for (std::size_t c = 0; c < 2; ++c) io.out[c] = out[c].data();
            io.midi = midi.data(), io.midiCount = static_cast<unsigned>(midi.size());
            cell.process(io);
            midi.clear();
            s.insert(s.end(), out[0].begin(), out[0].begin() + frames), right.insert(right.end(), out[1].begin(), out[1].begin() + frames);
        }
        return s;
    }
};

double level(const Wave& s, std::size_t from = 0, std::size_t to = ~std::size_t{0})
{
    double e = 0.0;
    to = std::min(to, s.size());
    for (std::size_t i = from; i < to; ++i) e += static_cast<double>(s[i]) * static_cast<double>(s[i]);
    return 10.0 * std::log10(e / static_cast<double>(std::max<std::size_t>(to - from, 1)) + 1e-20);
}
float peak(const Wave& s)
{
    float p = 0.0f;
    for (const float x : s) p = std::isfinite(x) ? std::max(p, std::fabs(x)) : 1e9f;
    return p;
}
double hertz(const Wave& s, std::size_t from)   // of a sine: from the first to the last rise through nothing
{
    double first = -1.0, last = 0.0;
    int n = 0;
    for (std::size_t i = from + 1; i < s.size(); ++i)
        if (s[i - 1] <= 0.0f && s[i] > 0.0f) {
            last = static_cast<double>(i) - static_cast<double>(s[i]) / static_cast<double>(s[i] - s[i - 1]);
            if (first < 0.0) first = last;
            else ++n;
        }
    return n > 0 ? 48000.0 * n / (last - first) : 0.0;
}
double cents(double hz, double note) { return 1200.0 * std::log2(hz / 440.0) - 100.0 * (note - 69.0); }

/// @brief A voice as Dexed's processBlock plays it: a chord, let go after a while.
Wave reference(int program, int engine, const std::vector<int>& keys, int velocity, int blocks, int off)
{
    const Voice v = unpack(dexed_voices + program / 32 * cardBytes, program % 32);
    FmCore modern;
    EngineMkI one;
    EngineOpl opl;
    Controllers c{};
    c.pitch_cc = 0x2000;
    c.core = engine == 1 ? static_cast<FmCore*>(&one) : engine == 2 ? static_cast<FmCore*>(&opl) : &modern;
    c.wheel.range = 50, c.wheel.pitch = true;
    c.refresh();
    Lfo lfo{};
    lfo.reset(v.data() + 137);
    const auto tuning = std::make_shared<Tempered>();
    std::vector<std::unique_ptr<Dx7Note>> notes;
    for (const int k : keys) {
        if (notes.empty()) lfo.keydown();
        notes.push_back(std::make_unique<Dx7Note>(tuning, nullptr));
        notes.back()->init(v.data(), k + v[144] - 24, velocity, 0, &c);
        notes.back()->oscSync();
    }
    Wave s;
    for (int b = 0; b < blocks; ++b) {
        if (b == off) for (auto& n : notes) n->keyup();
        std::array<float, 64> sum{};
        const std::int32_t value = lfo.getsample(), delay = lfo.getdelay();
        for (auto& n : notes) {
            alignas(16) std::int32_t buf[64] = {};
            n->compute(buf, value, delay, &c);
            for (std::size_t i = 0; i < 64; ++i) {
                const std::int32_t val = buf[i] >> 4;
                const int clip = val < -(1 << 24) ? -0x8000 : val >= (1 << 24) ? 0x7fff : val >> 9;
                sum[i] += static_cast<float>(clip) / 32768.0f;
            }
        }
        s.insert(s.end(), sum.begin(), sum.end());
    }
    return s;
}

void theEngine()
{
    for (int engine = 0; engine < 3; ++engine)
        for (const int program : {0, 5, 33, 40, 200, 517, 1000}) {
            Rig r;
            r.set("width", 0.0f), r.set("engine", static_cast<float>(engine)), r.set("program", static_cast<float>(program));
            r.cell.reset();
            // the same key sync for all, or the phases are those of the notes before
            r.set("key.sync", 1.0f);
            Wave ours = r.play(64.0 * 700 / 48000.0, {message(0x90, 48, 100), message(0x90, 55, 100), message(0x90, 64, 100)}, 64);
            const Wave tail = r.play(64.0 * 300 / 48000.0, {message(0x80, 48, 0), message(0x80, 55, 0), message(0x80, 64, 0)}, 64);
            ours.insert(ours.end(), tail.begin(), tail.end());
            Wave theirs = reference(program, engine, {48, 55, 64}, 100, 1000, 700);
            PluginFx fx;   // its way out takes the constant away
            fx.init(48000);
            for (std::size_t i = 0; i < theirs.size(); i += 64) fx.process(theirs.data() + i, 64);
            double off = 0.0, all = 0.0;
            for (std::size_t i = 9600; i < std::min(ours.size(), theirs.size()); ++i) {   // our gain has settled
                const double a = static_cast<double>(ours[i]), b = 0.7 * static_cast<double>(theirs[i]);
                off += (a - b) * (a - b), all += b * b;
            }
            const double apart = 10.0 * std::log10((off + 1e-20) / (all + 1e-20));
            if (apart > -60.0) std::printf("  engine %d, voice %d: %.1f dB from Dexed's\n", engine, program, apart);
            CHECK(apart < -60.0 && all > 1e-6);
        }
}

void tuned()
{
    Rig r;
    r.sine();
    for (const int note : {36, 57, 69, 81}) {
        r.cell.reset();
        const Wave s = r.play(0.7, {message(0x90, note, 100)});
        CHECK(std::fabs(cents(hertz(s, 12000), note)) < 2.0);
    }
    r.cell.reset();
    CHECK(std::fabs(cents(hertz(r.play(0.7, {message(0x90, 69, 100), message(0xE0, 127, 127)}), 12000), 71.0)) < 3.0);
    r.play(0.1, {message(0xE0, 0, 64)});
    r.set("tune", 50.0f);
    CHECK(std::fabs(cents(hertz(r.play(0.7), 12000), 69.5)) < 3.0);
    r.set("tune", 0.0f), r.set("transpose", 12.0f), r.cell.reset();
    CHECK(std::fabs(cents(hertz(r.play(0.7, {message(0x90, 69, 100)}), 12000), 57.0)) < 3.0);
}

void voices()
{
    Rig r;
    float loudest = 0.0f;
    int silent = 0;
    r.set("engine", 0.0f);
    for (int p = 0; p < ownCards * cardVoices; ++p) {
        r.cell.reset();
        r.set("program", static_cast<float>(p));
        const Wave s = r.play(0.25, {message(0x90, 48, 110), message(0x90, 60, 110), message(0x90, 67, 110)}, 512);
        loudest = std::max(loudest, peak(s));
        silent += peak(s) < 1e-4f;
        r.play(0.02, {message(0x80, 48, 0), message(0x80, 60, 0), message(0x80, 67, 0)});
    }
    std::printf("  1056 voices, chords of three: the loudest peaks at %.2f, %d are silent for the first quarter second\n", static_cast<double>(loudest), silent);
    CHECK(loudest < 2.0f && silent < 40);
    // whatever a cartridge holds, it plays
    std::array<std::uint8_t, cardBytes> noise{};
    unsigned seed = 1;
    for (auto& b : noise) b = static_cast<std::uint8_t>((seed = seed * 1103515245u + 12345u) >> 16);
    for (int i = 0; i < 32; ++i) {
        const Voice v = unpack(noise.data(), i);
        for (int b = 0; b < nameAt; ++b) CHECK(v[static_cast<std::size_t>(b)] <= mostOf(b));
        r.cell.synth.setPatch(v, true);
        std::array<float, 4096> l{}, rr{};
        r.cell.synth.key(60, 127);
        r.cell.synth.run(l.data(), rr.data(), 4096);
        CHECK(std::all_of(l.begin(), l.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 40.0f; }));
        r.cell.synth.allOff();
    }
    // packed and unpacked again it is the same
    for (int p = 0; p < ownCards * cardVoices; p += 37) {
        const Voice v = unpack(dexed_voices + p / 32 * cardBytes, p % 32);
        std::array<std::uint8_t, packedBytes> b{};
        pack(v.data(), b.data());
        CHECK(unpack(b.data(), 0) == v);
    }
}

void keys()
{
    Rig r;
    r.sine();
    r.play(0.2, {message(0x90, 60, 100), message(0xB0, 64, 127)});
    r.play(0.3, {message(0x80, 60, 0)});
    CHECK(level(r.play(0.1)) > -40.0);   // the pedal keeps it
    r.play(0.3, {message(0xB0, 64, 0)});
    CHECK(level(r.play(0.1)) < -80.0);
    r.play(0.5);
    CHECK(r.cell.rests());
    CHECK(peak(r.play(0.1, {message(0xB0, 1, 90), message(0xD0, 60, 0)})) == 0.0f && r.cell.rests());   // a hand on a wheel wakes nothing
    CHECK(level(r.play(0.2, {message(0xB0, 1, 0), message(0x90, 60, 100)})) > -40.0 && !r.cell.rests());
    // more keys than there are: the oldest goes, nothing breaks
    r.set("voices", 4.0f);
    r.cell.reset();
    std::vector<cell::MidiEvent> many;
    for (int k = 40; k < 60; ++k) many.push_back(message(0x90, k, 100));
    r.play(0.1, many);
    CHECK(r.cell.synth.sounding() == 4);
    for (auto& e : many) e.bytes[0] = 0x80;
    r.play(0.5, many);
    CHECK(!r.cell.synth.anyDown());
    // MONO: the newest, then the one before again, without a new attack; and the glide between them
    r.set("voices", 16.0f), r.set("mode", 1.0f);
    r.cell.reset();
    r.play(0.2, {message(0x90, 57, 100)});
    CHECK(std::fabs(cents(hertz(r.play(0.5, {message(0x90, 69, 100)}), 4800), 69)) < 3.0 && r.cell.synth.sounding() == 1);
    CHECK(std::fabs(cents(hertz(r.play(0.5, {message(0x80, 69, 0)}), 4800), 57)) < 3.0);
    r.play(0.4, {message(0x80, 57, 0)});
    CHECK(level(r.play(0.1)) < -80.0);
    r.set("glide", 70.0f);
    r.play(0.3, {message(0x90, 57, 100)});
    const double on = cents(hertz(r.play(0.1, {message(0x90, 69, 100)}), 0), 57);
    CHECK(on > 20.0 && on < 1180.0);
    r.play(3.0);
    CHECK(std::fabs(cents(hertz(r.play(0.3), 0), 69)) < 3.0);
    // UNISON: four a key, apart from each other, on both sides
    r.set("glide", 0.0f), r.set("mode", 0.0f), r.set("unison", 3.0f), r.set("detune", 1.0f), r.set("width", 1.0f);
    r.cell.reset();
    const Wave l = r.play(1.0, {message(0x90, 57, 100)});
    CHECK(r.cell.synth.sounding() == 4);
    double same = 0.0;
    for (std::size_t i = 0; i < l.size(); ++i) same = std::max(same, static_cast<double>(std::fabs(l[i] - r.right[i])));
    CHECK(same > 0.05);
    r.play(0.4, {message(0x80, 57, 0)});
    CHECK(level(r.play(0.1)) < -80.0);
    // another MIDI channel is not for it, unless it is sent to it alone
    r.set("channel", 3.0f);
    r.cell.reset();
    CHECK(peak(r.play(0.1, {message(0x90, 57, 100)})) == 0.0f);
    cell::MidiEvent e = message(0x90, 57, 100);
    e.bytes[3] = 1;
    CHECK(peak(r.play(0.1, {e})) > 0.01f);
    CHECK(peak(r.play(0.1, {message(0x82, 57, 0)})) > 0.0f);
    r.set("channel", 0.0f);
    r.cell.reset();
    r.set("hit", 1.0f);
    CHECK(level(r.play(0.2)) > -40.0);
    r.set("hit", 0.0f);
    r.play(0.5);
    CHECK(r.cell.rests());
}

void turned()
{
    Rig r;
    // while a note sounds its values can be turned: the envelope goes on from where it is
    r.sine();
    r.set("op1.r2", 30.0f), r.set("op1.l2", 60.0f), r.set("op1.l3", 0.0f), r.set("op1.r3", 20.0f);
    r.cell.reset();
    const Wave plainly = r.play(1.5, {message(0x90, 60, 100)});
    r.cell.reset();
    Wave moved = r.play(0.1, {message(0x90, 60, 100)});
    for (int i = 0; i < 100; ++i) {
        r.set("lfo.speed", static_cast<float>(i % 90));
        const Wave more = r.play(0.01);
        moved.insert(moved.end(), more.begin(), more.end());
    }
    CHECK(std::fabs(level(plainly, 40000, 44000) - level(moved, 40000, 44000)) < 1.0);
    // BRIGHT bends more, and leaves what is heard as it is
    Rig b;
    for (const float x : {-1.0f, 0.0f, 1.0f}) {
        b.set("bright", x);
        const Voice v = b.cell.voice();
        const Voice as = unpack(dexed_voices, 0);
        for (int op = 0; op < 6; ++op) {
            const int was = as[static_cast<std::size_t>(opAt(op) + fLevel)], is = v[static_cast<std::size_t>(opAt(op) + fLevel)];
            const bool heard = Routes::heard(as[134], 5 - op);
            CHECK(heard || was == 0 || x == 0.0f ? is == was : x > 0.0f ? is >= was : is < was);
        }
    }
    // an operator that is off, and values that stand as the program has them
    b.set("bright", 0.0f), b.set("op1.on", 0.0f);
    CHECK((b.cell.voice()[155] & 32) == 0 && (b.cell.voice()[155] & 31) == 31);
    b.set("op1.on", 1.0f);
    CHECK(b.cell.stands(b.index("algorithm"), -1.0f) == static_cast<float>(unpack(dexed_voices, 0)[134]));
    CHECK(b.text("algorithm") == std::to_string(unpack(dexed_voices, 0)[134] + 1));
    b.set("op1.coarse", 3.0f), b.set("op1.fine", 50.0f), b.set("op1.fixed", 0.0f);
    CHECK(b.text("op1.coarse") == "X 4.50" && b.text("name0") == nameOf(dexed_voices + 118) && b.text("bank") == "DEXED");
    b.set("op1.fixed", 1.0f);
    CHECK(b.text("op1.coarse") == "3162 HZ");
    // the wheel: vibrato
    Rig w;
    w.sine();
    const Wave still = w.play(1.0, {message(0x90, 69, 100)});
    double most = 0.0;
    w.set("wheel.mod", 1.0f);
    for (int i = 0; i < 40; ++i) most = std::max(most, std::fabs(cents(hertz(w.play(0.025), 0), 69)));
    CHECK(most > 10.0);
    w.set("wheel.mod", 0.0f);
    // the filter
    Rig f;
    f.set("program", 33.0f);
    const Wave open = f.play(0.5, {message(0x90, 48, 110)});
    f.cell.reset();
    f.set("cutoff", 0.05f);
    CHECK(level(f.play(0.5, {message(0x90, 48, 110)})) < level(open) - 3.0);
    // it can be modulated in every block, in full
    Rig z;
    z.play(0.05, {message(0x90, 48, 110), message(0x90, 52, 110)});
    for (int i = 0; i < 400; ++i) {
        for (const char* id : {"bright", "attack", "op3.coarse", "feedback", "cutoff", "algorithm", "op2.level"}) {
            const int k = z.index(id);
            const auto& p = z.d.params[k];
            const float low = p.follows ? 0.0f : p.min;
            z.values[static_cast<std::size_t>(k)] = low + (p.max - low) * (0.5f + 0.5f * std::sin(0.3f * static_cast<float>(i + k)));
        }
        z.give();
        CHECK(peak(z.play(0.002)) < 4.0f);
    }
    CHECK(order()[0] == 135);
    int coarse = 0;
    for (int i = 0; i < cell::modParams; ++i) coarse += std::strstr(z.d.params[i].id, ".coarse") != nullptr;
    CHECK(coarse == 6);   // where the core can reach them
}

void algorithms()   // the panel's table, read back as text, against the engine's flags
{
    std::ifstream f("../cells/dexed/algorithms.lua");
    std::string line;
    int k = 0;
    while (std::getline(f, line)) {
        if (line.find("{ to = ") == std::string::npos) continue;
        const std::size_t at = line.find("heard = {"), end = line.find('}', at);
        for (int op = 1; op <= 6; ++op) {
            const bool heard = line.substr(at + 9, end - at - 9).find(std::to_string(op)) != std::string::npos;
            CHECK(heard == Routes::heard(k, 6 - op));
        }
        ++k;
    }
    CHECK(k == 32);
}

void shelf()
{
    namespace fs = std::filesystem;
    const std::string dir = "dx_obj/cards";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto write = [&](const std::string& name, const std::vector<std::uint8_t>& d) { std::ofstream(dir + "/" + name, std::ios::binary).write(reinterpret_cast<const char*>(d.data()), static_cast<std::streamsize>(d.size())); };
    std::vector<std::uint8_t> card;
    card.reserve(5000);
    for (const int b : {0xF0, 0x43, 0, 9, 0x20, 0}) card.push_back(static_cast<std::uint8_t>(b));
    card.insert(card.end(), dexed_voices + 5 * cardBytes, dexed_voices + 6 * cardBytes);
    card.push_back(0), card.push_back(0xF7);
    write("my_bank.syx", card);
    write("junk.syx", std::vector<std::uint8_t>(5000, 0x41));
    write("empty.syx", {});
    std::vector<std::uint8_t> one;
    one.reserve(200);
    for (const int b : {0xF0, 0x43, 0, 0, 1, 0x1B}) one.push_back(static_cast<std::uint8_t>(b));
    const Voice v = unpack(dexed_voices + 7 * cardBytes, 3);
    one.insert(one.end(), v.begin(), v.begin() + 155);
    one.push_back(0), one.push_back(0xF7);
    write("one.syx", one);
    Shelf s(dir);
    int at = -1, single = -1, all = 0;
    for (int i = 0; i < userCards; ++i)
        if (s.all()[static_cast<std::size_t>(i)]) {
            ++all;
            if (s.all()[static_cast<std::size_t>(i)]->name == "MY BANK") at = i;
            if (s.all()[static_cast<std::size_t>(i)]->name == "ONE") single = i;
        }
    CHECK(all == 2 && at >= 0 && single >= 0 && !s.look());
    if (at < 0 || single < 0) return;
    CHECK(std::equal(dexed_voices + 5 * cardBytes, dexed_voices + 6 * cardBytes, s.all()[static_cast<std::size_t>(at)]->voices.begin()));
    CHECK(unpack(s.all()[static_cast<std::size_t>(single)]->voices.data(), 0) == v && unpack(s.all()[static_cast<std::size_t>(single)]->voices.data(), 1) == plain());
    write("a_new_one.syx", card);   // before the others in the alphabet, and yet their numbers stay
    CHECK(s.look() && s.all()[static_cast<std::size_t>(at)]->name == "MY BANK");
    fs::remove(dir + "/my_bank.syx");
    CHECK(s.look() && !s.all()[static_cast<std::size_t>(at)]);
    // in the cell: put there while it runs
    setenv("TWONK_CARTRIDGES", dir.c_str(), 1);
    {
        Rig r;
        r.set("program", static_cast<float>((ownCards + at) * cardVoices + 2)), r.set("bank", static_cast<float>(ownCards + at));
        CHECK(r.text("program") == "NOT HERE" && r.cell.voice() == plain());
        write("my_bank.syx", card);
        bool came = false;
        for (int i = 0; i < 100 && !came; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50)), r.cell.idle(), came = r.cell.changed() && r.text("program") != "NOT HERE";
        CHECK(came && r.text("program") == nameOf(dexed_voices + 5 * cardBytes + 2 * packedBytes + 118) && r.text("bank") == "MY BANK");
        CHECK(r.text("card" + std::to_string(at)) == "MY BANK" && r.cell.voice() == unpack(dexed_voices + 5 * cardBytes, 2));
    }
    setenv("TWONK_CARTRIDGES", "dx_obj/none", 1);
}

void process()   // the program itself, in a process of its own
{
    CellHost host("dexed", "./dexed_test", 0);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!host.live() && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(host.live() && host.paramIndex("level") == 0 && host.paramIndex("program") == vProgram && host.paramIndex("hit") == vHit);
}

}  // namespace

int main(int argc, char** argv)
{
    setenv("TWONK_CARTRIDGES", "dx_obj/none", 1);
    if (argc > 1 && std::strcmp(argv[1], "levels") == 0) {
        Rig r;
        std::vector<double> all;
        for (int p = 0; p < ownCards * cardVoices; ++p) {
            r.cell.reset(), r.set("program", static_cast<float>(p));
            all.push_back(level(r.play(0.6, {message(0x90, 60, 100)}, 512)));
        }
        std::sort(all.begin(), all.end());
        for (const double q : {0.05, 0.25, 0.5, 0.75, 0.95, 0.999}) std::printf("%.0f%%: %.1f dB\n", 100.0 * q, all[static_cast<std::size_t>(q * static_cast<double>(all.size()))]);
        return 0;
    }
    theEngine();
    tuned();
    voices();
    keys();
    turned();
    algorithms();
    shelf();
    process();
    std::printf(failures ? "%d failures\n" : "test_dexed: all right\n", failures);
    return failures != 0;
}
