// Plays one of the brain's instruments or effects from a written score into a file, as fast as it goes and always the
// same: what the sound examples of the manual are made with (sounds.py beside this; `make render_sounds` in brain/test).
//
//   render_sounds < SCORE          render_sounds --values KIND NAME    what can be set, its range and its default
//
// The score, a thing a line; times are beats:
//   play KIND NAME      cell NAME (an effect, a POLY synth, a drum machine, the modular), acid NAME, drums, tb303,
//                       mc202, drone, swarm, partials, chip NUMBER (chip::Type)
//   out FILE            stereo, 32 bit floats, 48 kHz      in FILE   the same, into an effect
//   tempo BPM           seconds S       lead S (played before the file begins: programs load, effects settle)
//   set ID VALUE        at BEAT ID VALUE       ramp BEAT ID VALUE (from its last value or ramp, in a straight line)
//   note BEAT LENGTH KEY VELOCITY [CHANNEL]      midi BEAT B0 B1 B2
//   patch ID=VALUE ...  the modular's, as its patches.lua has them; a value that begins with a letter is a cable
//   preset NAME         an acid lama's, a vcs3's, a mangler's, an avr's or a chip's       voice N NAME   drums: voice N plays that preset (or #M: model M as it starts); its KEY is N
//   step N KEY OCTAVE ACCENT SLIDE GATE          tb303's pattern
#include "ACID/MC202/Mc202.hpp"
#include "ACID/TB303/Tb303.hpp"
#include "CELLS/SynthCell.hpp"
#include "CHIP/ChipRack.hpp"
#include "DRONE/Additive.hpp"
#include "DRONE/Drone.hpp"
#include "DRONE/Swarmatron.hpp"
#include "DRUMS/DrumMachines.hpp"
#include "DRUMS/DrumPresets.hpp"
#include "DRUMS/DrumSynth.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <thread>

int jackCode(const std::string& out);   // jacks.cpp

namespace {

constexpr unsigned rate = 48000;
[[noreturn]] void fail(const std::string& why)
{
    std::fprintf(stderr, "render_sounds: %s\n", why.c_str());
    std::exit(1);
}
void nap() { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
std::int64_t patient() { return CellHost::nowNs() + 20000000000; }

struct Source {
    unsigned frames = 64;   ///< a block
    virtual ~Source() = default;
    virtual void set(const std::string& id, float v) = 0;
    virtual void note(int key, int velocity, int channel, unsigned at) = 0;   ///< velocity 0: off
    virtual void midi(int, int, int, unsigned) { fail("it takes no midi"); }
    virtual void preset(const std::string& name) { fail("no preset " + name); }
    virtual void voice(int, const std::string&) { fail("it has no voices to choose"); }
    virtual void step(int, const Tb303::Step&) { fail("it has no steps"); }
    virtual void values() const {}
    virtual void render(float* l, float* r, const cell::Transport& t) = 0;
};

void row(const char* id, float min, float max, float def, const std::string& more = "") { std::printf("%-26s %10g .. %-10g %10g  %s\n", id, static_cast<double>(min), static_cast<double>(max), static_cast<double>(def), more.c_str()); }

/// Any program that runs as a cell and describes itself.
struct Cell final : Source {
    CellHost host;
    std::unique_ptr<cell::Descriptor> d = std::make_unique<cell::Descriptor>();
    int machine;
    explicit Cell(const std::string& name) : host(name, CellHost::defaultPath(name), 0), machine(drm::find(name))
    {
        frames = 256;   // their notes come at their own frame
        for (int i = 0; i < 10000 && !host.live(); ++i) nap();
        if (!host.live() || !host.descriptor(*d)) fail(name + " does not start: " + host.lastEvent());
        host.setSynchronous(true);
        for (unsigned i = 0; i < d->paramCount; ++i) host.setParam(0, static_cast<int>(i), d->params[i].def);
    }
    void set(const std::string& id, float v) override
    {
        const int i = host.paramIndex(id);
        if (i < 0) fail("no value " + id);
        const cell::ParamInfo& p = d->params[i];
        if (v < p.min - 1e-4f || v > p.max + 1e-4f) fail(id + " goes from " + std::to_string(p.min) + " to " + std::to_string(p.max));
        host.setParam(0, i, v);
    }
    void midi(int a, int b, int c, unsigned at) override
    {
        cell::MidiEvent e{};
        e.frame = at, e.bytes[0] = static_cast<std::uint8_t>(a), e.bytes[1] = static_cast<std::uint8_t>(b), e.bytes[2] = static_cast<std::uint8_t>(c);
        host.sendMidi(0, e);
    }
    void note(int key, int velocity, int channel, unsigned at) override { midi((velocity ? 0x90 : 0x80) | channel, key, velocity, at); }
    void values() const override
    {
        for (unsigned i = 0; i < d->paramCount; ++i) {
            const cell::ParamInfo& p = d->params[i];
            std::string names;
            for (unsigned o = 0; o < std::min<unsigned>(p.options, cell::maxOptions); ++o) names += std::string(o ? " | " : "") + p.optionNames[o];
            row(p.id, p.min, p.max, p.def, names);
        }
    }
    void render(float* l, float* r, const cell::Transport& t) override
    {
        CellHost::BlockOptions o;
        o.deadlineNs = patient();
        const bool rack = std::strcmp(d->name, "modular") == 0;
        // in two halves the outputs beyond the first two are there; whole, an effect gets its input
        if (machine >= 0 || rack ? !host.beginBlock(0, frames, t, o) || !host.endBlock(0, l, r, frames, o.deadlineNs) : !host.process(0, l, r, frames, t, o)) fail("a block was lost: " + host.lastEvent());
        if (machine >= 0) {   // its strips, in the middle or as the pair they are
            std::fill(l, l + frames, 0.0f), std::fill(r, r + frames, 0.0f);
            for (int k = 0; k < drm::outsOf(machine); ++k) {
                const drm::Out& out = drm::list[machine].outs[k];
                const float *const a = host.output(0, out.left), *const b = out.right < 0 ? a : host.output(0, out.right);
                for (unsigned i = 0; a && b && i < frames; ++i) l[i] += a[i], r[i] += b[i];
            }
        } else if (rack)
            for (int pair = 1; pair < 4; ++pair)
                if (const float *a = host.output(0, 2 * pair), *b = host.output(0, 2 * pair + 1); a && b)
                    for (unsigned i = 0; i < frames; ++i) l[i] += a[i], r[i] += b[i];
    }
};

/// The ACID page's synths that run as cells.
template <class S, class C> struct Acid final : Source {
    C synth;
    Acid(const char* program, bool named) : synth(make(program, named))
    {
        synth.on.store(true);
        for (int i = 0; i < 5000 && !(synth.cell() && synth.cell()->live()); ++i) synth.poll(rate), nap();
        if (!synth.cell() || !synth.cell()->live()) fail(std::string(program) + " does not start");
        synth.poll(rate);
    }
    static C make(const char* program, bool named)
    {
        if constexpr (std::is_same_v<C, ProOneCell>) return (void)program, (void)named, C("sounds");
        else return C(program, "sounds");
    }
    int find(const std::string& id) const
    {
        for (int c = 0; c < S::controlCount; ++c)
            if (id == S::spec(c).key) return c;
        fail("no value " + id);
    }
    void set(const std::string& id, float v) override { synth.set(find(id), v); }
    void note(int key, int velocity, int, unsigned) override { velocity ? synth.noteOn(key, velocity) : synth.noteOff(key); }
    void preset(const std::string& name) override
    {
        if constexpr (std::is_same_v<S, Lama> || std::is_same_v<S, Vcs3> || std::is_same_v<S, Mangler> || std::is_same_v<S, Avr>) {
            for (const auto& p : S::presets())
                if (name == p.name) {
                    for (const auto& [c, v] : p.values) synth.set(c, v);
                    return;
                }
        }
        fail("no preset " + name);
    }
    void values() const override
    {
        for (int c = 0; c < S::controlCount; ++c) {
            const auto& s = S::spec(c);
            std::string names;
            for (int k = 0; k < std::min(s.positions, 8); ++k) names += std::string(k ? " | " : "") + S::positionName(c, k);
            row(s.key, 0, s.positions ? static_cast<float>(s.positions - 1) : 1.0f, s.def, names);
        }
        if constexpr (std::is_same_v<S, Lama> || std::is_same_v<S, Vcs3> || std::is_same_v<S, Mangler> || std::is_same_v<S, Avr>)
            for (const auto& p : S::presets()) std::printf("preset %s\n", p.name);
    }
    void render(float* l, float* r, const cell::Transport& t) override
    {
        synth.begin(frames, t);
        if (!synth.end(l, r, frames, patient())) std::fill(l, l + frames, 0.0f), std::fill(r, r + frames, 0.0f);
    }
};

/// The DRUMSYNTH's voices.
struct Drums final : Source {
    std::unique_ptr<DrumSynth> synth = std::make_unique<DrumSynth>();
    std::vector<int> used;
    void set(const std::string& id, float v) override   // "0.cutoff"
    {
        const std::size_t dot = id.find('.');
        for (int p = 0; dot != std::string::npos && p < DrumSynth::paramCount; ++p)
            if (id.substr(dot + 1) == DrumSynth::info(p).id) return synth->setParam(std::atoi(id.c_str()), p, v);
        fail("no value " + id);
    }
    void voice(int n, const std::string& name) override
    {
        std::array<float, DrumSynth::paramCount> v{};
        bool found = name[0] == '#';
        for (int i = 0; i < DrumSynth::paramCount; ++i) v[static_cast<std::size_t>(i)] = i == DrumSynth::model && found ? std::stof(name.substr(1)) : DrumSynth::info(i).def;
        for (int k = 0; k < DrumPresets::count() && !found; ++k)
            if (const DrumPreset& p = DrumPresets::at(k); p.name == name || p.group + "/" + p.name == name) {
                found = true;
                for (std::size_t i = 0; i < v.size(); ++i) v[i] = p.values[i];
            }
        if (!found) fail("no drum " + name);
        for (int i = 0; i < DrumSynth::paramCount; ++i) synth->setParam(n, i, v[static_cast<std::size_t>(i)]);
        synth->setVoiceActive(n, true);
        InstrumentCell* const c = synth->cells()[static_cast<std::size_t>(n * DrumSynth::modelCount) + static_cast<std::size_t>(v[DrumSynth::model])];
        std::vector<float> none(frames * 2);
        for (int i = 0; i < 5000 && !(c->cell() && c->cell()->live()); ++i) {
            for (InstrumentCell* each : synth->cells()) each->poll(rate);
            synth->begin(frames, {});
            synth->end(none.data(), frames, 2, patient());
            nap();
        }
        if (!c->cell() || !c->cell()->live()) fail(name + " does not start");
        for (InstrumentCell* each : synth->cells()) each->poll(rate);
    }
    void note(int key, int velocity, int, unsigned at) override
    {
        DrumSynth::Hit h;
        h.level = static_cast<float>(velocity) / 127.0f, h.gate = rate / 10;
        if (velocity) synth->hit(key & 15, h, at);
    }
    void values() const override
    {
        for (int k = 0; k < DrumPresets::count(); ++k) std::printf("%s/%s  model %d\n", DrumPresets::at(k).group.c_str(), DrumPresets::at(k).name.c_str(), static_cast<int>(DrumPresets::at(k).values[DrumSynth::model]));
    }
    void render(float* l, float* r, const cell::Transport& t) override
    {
        std::vector<float> both(frames * 2, 0.0f);
        synth->begin(frames, t);
        synth->end(both.data(), frames, 2, patient());
        for (unsigned i = 0; i < frames; ++i) l[i] = both[2 * i], r[i] = both[2 * i + 1];
    }
};

struct Acid303 final : Source {
    Tb303 synth;
    bool started = false;
    Acid303()
    {
        synth.setSampleRate(rate);
        for (int p = 0; p < Tb303::paramCount; ++p) set(Tb303::key(p), Tb303::defaultPosition(p));
        for (int k = 0; k < Tb303::steps; ++k) synth.setStep(k, {});
    }
    void set(const std::string& id, float v) override   // a knob's position
    {
        for (int p = 0; p < Tb303::paramCount; ++p)
            if (id == Tb303::key(p)) return synth.setParam(p, p == Tb303::model ? v : Tb303::toUnits(p, v));
        fail("no value " + id);
    }
    void note(int key, int velocity, int, unsigned) override { synth.liveNote(key, velocity > 0); }
    void step(int n, const Tb303::Step& s) override { synth.setStep(n, s), started = true; }
    void values() const override
    {
        for (int p = 0; p < Tb303::paramCount; ++p) row(Tb303::key(p), 0, p == Tb303::model ? 2 : 1, Tb303::defaultPosition(p), Tb303::label(p));
    }
    void render(float* l, float* r, const cell::Transport& t) override
    {
        synth.setTransport(started && t.beat >= 0.0, t.tempo);
        synth.render(l, frames);
        std::copy(l, l + frames, r);
    }
};

struct RolandMc202 final : Source {
    Mc202 synth;
    RolandMc202() { synth.prepare(rate), synth.on.store(true); }
    void set(const std::string& id, float v) override
    {
        for (int c = 0; c < Mc202::controlCount; ++c)
            if (id == Mc202::spec(c).key) return synth.set(c, v);
        fail("no value " + id);
    }
    void note(int key, int velocity, int, unsigned) override { velocity ? synth.noteOn(key, velocity) : synth.noteOff(key); }
    void values() const override
    {
        for (int c = 0; c < Mc202::controlCount; ++c) row(Mc202::spec(c).key, 0, Mc202::spec(c).positions ? static_cast<float>(Mc202::spec(c).positions - 1) : 1.0f, Mc202::spec(c).def, Mc202::spec(c).name);
    }
    void render(float* l, float* r, const cell::Transport&) override { synth.render(l, r, frames); }
};

struct Granular final : Source {
    Drone synth;
    Granular()
    {
        synth.prepare(rate), synth.on.store(true);
        synth.setSource(Drone::builtin(0, rate));
    }
    void set(const std::string& id, float v) override
    {
        const int n = static_cast<int>(v);
        for (int k = 0; k < Drone::valueCount; ++k)
            if (std::string name = Drone::valueName(k); std::replace(name.begin(), name.end(), ' ', '_'), id == name) return synth.setValue(k, v);
        if (id == "TABLE") return synth.setSource(Drone::builtin(n, rate));
        if (id == "MODE") return synth.mode.store(n);
        if (id == "MOVE") return synth.scanMode.store(n);
        if (id == "WINDOW") return synth.window.store(n);
        if (id == "QUANTIZE") return synth.quantize.store(n);
        if (id == "CHORD") return synth.chord.store(n);
        if (id == "VOICES") return synth.voices.store(n);
        fail("no value " + id);
    }
    void note(int key, int velocity, int, unsigned) override { synth.keys.store(true), synth.noteEvent(key, velocity); }
    void values() const override
    {
        for (int k = 0; k < Drone::valueCount; ++k) row(Drone::valueName(k), 0, 1, synth.valueOf(k));
        for (int k = 0; k < Drone::builtinCount; ++k) std::printf("TABLE %d %s\n", k, Drone::builtinName(k));
        for (int k = 0; k < Drone::chordCount; ++k) std::printf("CHORD %d %s\n", k, Drone::chordName(k));
    }
    void render(float* l, float* r, const cell::Transport& t) override
    {
        std::fill(l, l + frames, 0.0f), std::fill(r, r + frames, 0.0f);
        synth.render(l, r, frames, t.beat, t.beatsPerFrame, true);
    }
};

struct Swarm final : Source {
    Swarmatron synth;
    Swarm()
    {
        synth.prepare(rate), synth.on.store(true);
        for (auto& v : synth.voiceOn) v.store(true);
    }
    void set(const std::string& id, float v) override
    {
        if (id == "swarm") return synth.swarmRibbon.store(v);
        if (id == "pitch") return synth.pitchRibbon.store(v);
        if (id == "press") return synth.pitchDown.store(v >= 0.5f);
        if (id == "sine") return synth.sine.store(v >= 0.5f);
        for (int k = 0; k < Swarmatron::knobCount; ++k)
            if (id == Swarmatron::knobKey(k)) return synth.setKnob(k, v);
        fail("no value " + id);
    }
    void note(int key, int velocity, int, unsigned) override { synth.noteEvent(key, velocity); }
    void values() const override
    {
        for (int k = 0; k < Swarmatron::knobCount; ++k) row(Swarmatron::knobKey(k), 0, 1, synth.knob(k), Swarmatron::knobName(k));
        for (const char* more : {"swarm", "pitch", "press", "sine"}) row(more, 0, 1, 0);
    }
    void render(float* l, float* r, const cell::Transport&) override { synth.render(l, r, frames); }
};

struct Partials final : Source {
    Additive synth;
    Partials() { synth.prepare(rate), synth.on.store(true); }
    void set(const std::string& id, float v) override
    {
        for (int k = 0; k < Additive::knobCount; ++k)
            if (id == Additive::spec(k).key) return synth.set(k, v);
        fail("no value " + id);
    }
    void note(int key, int velocity, int, unsigned) override { velocity ? synth.noteOn(key, velocity) : synth.noteOff(key); }
    void values() const override { for (int k = 0; k < Additive::knobCount; ++k) row(Additive::spec(k).key, 0, 1, Additive::spec(k).def, Additive::spec(k).name); }
    void render(float* l, float* r, const cell::Transport&) override { synth.render(l, r, frames); }
};

struct ChipSlot final : Source {
    ChipRack rack;
    chip::Type type;
    explicit ChipSlot(int t) : type(static_cast<chip::Type>(t))
    {
        const char *const roms = std::getenv("TWONK_ROMS"), *const data = std::getenv("TWONK_DATA");
        chip::setFolders(roms ? roms : "roms", data ? data : ".");
        rack.setSampleRate(rate);
        rack.setType(0, type);
        const auto& list = chip::params(type);
        for (std::size_t k = 0; k < list.size(); ++k) rack.setParam(0, static_cast<int>(k), list[k].def);
    }
    void set(const std::string& id, float v) override
    {
        const auto& list = chip::params(type);
        for (std::size_t k = 0; k < list.size(); ++k)
            if (id == list[k].key) return rack.setParam(0, static_cast<int>(k), static_cast<int>(v));
        fail("no value " + id);
    }
    void preset(const std::string& name) override
    {
        const auto& all = chip::presets(type);
        for (std::size_t k = 0; k < all.size(); ++k)
            if (name == all[k].name) {
                const std::vector<int> v = chip::presetValues(type, static_cast<int>(k));
                for (std::size_t i = 0; i < v.size(); ++i) rack.setParam(0, static_cast<int>(i), v[i]);
                return;
            }
        fail("no preset " + name);
    }
    void note(int key, int velocity, int, unsigned) override { rack.note(0, key, velocity); }
    void values() const override
    {
        for (const auto& p : chip::params(type)) row(p.key, static_cast<float>(p.min), static_cast<float>(p.max), static_cast<float>(p.def), p.label);
        for (const auto& p : chip::presets(type)) std::printf("preset %s\n", p.name);
    }
    void render(float* l, float* r, const cell::Transport&) override { rack.render(0, l, r, frames); }
};

std::unique_ptr<Source> source(const std::string& kind, const std::string& name)
{
    if (kind == "cell") return std::make_unique<Cell>(name);
    if (kind == "drums") return std::make_unique<Drums>();
    if (kind == "tb303") return std::make_unique<Acid303>();
    if (kind == "mc202") return std::make_unique<RolandMc202>();
    if (kind == "drone") return std::make_unique<Granular>();
    if (kind == "swarm") return std::make_unique<Swarm>();
    if (kind == "partials") return std::make_unique<Partials>();
    if (kind == "chip") return std::make_unique<ChipSlot>(std::atoi(name.c_str()));
    if (kind == "acid") {
        if (name == "proone") return std::make_unique<Acid<ProOne, ProOneCell>>("proone", true);
        if (name == "wasp") return std::make_unique<Acid<Wasp, SynthCell<Wasp>>>("wasp", false);
        if (name == "pif") return std::make_unique<Acid<Pif, SynthCell<Pif>>>("pif", false);
        if (name == "laika") return std::make_unique<Acid<Laika, SynthCell<Laika>>>("laika", false);
        if (name == "lama") return std::make_unique<Acid<Lama, SynthCell<Lama>>>("lama", false);
        if (name == "vcs3") return std::make_unique<Acid<Vcs3, SynthCell<Vcs3>>>("vcs3", false);
        if (name == "mangler") return std::make_unique<Acid<Mangler, SynthCell<Mangler>>>("mangler", false);
        if (name == "avr") return std::make_unique<Acid<Avr, SynthCell<Avr>>>("avr", false);
    }
    fail("nothing called " + kind + " " + name);
}

std::vector<float> readFile(const std::string& path)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) fail("cannot read " + path);
    std::vector<float> x;
    float some[4096];
    for (std::size_t n; (n = std::fread(some, sizeof(float), 4096, f)) > 0;) x.insert(x.end(), some, some + n);
    std::fclose(f);
    return x;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc >= 3 && std::strcmp(argv[1], "--values") == 0) {
        source(argv[2], argc > 3 ? argv[3] : "")->values();
        return 0;
    }
    std::unique_ptr<Source> s;
    std::string out;
    std::vector<float> in;
    double tempo = 120.0, seconds = 8.0, lead = 0.3;
    struct Event { double beat; int order; std::function<void(unsigned)> act; };
    std::vector<Event> events;
    struct Ramp { double beat; float value; };
    std::map<std::string, std::vector<Ramp>> ramps;
    std::map<std::string, float> last;
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream f(line);
        std::string word, id;
        if (!(f >> word) || word[0] == '#') continue;
        const auto rest = [&f] { std::string r; std::getline(f >> std::ws, r); return r; };
        double beat = 0, v = 0, length = 0;
        if (word == "play") { std::string kind, name; f >> kind >> name; s = source(kind, name); continue; }
        if (word == "out") { out = rest(); continue; }
        if (word == "in") { in = readFile(rest()); continue; }
        if (word == "tempo") { f >> tempo; continue; }
        if (word == "seconds") { f >> seconds; continue; }
        if (word == "lead") { f >> lead; continue; }
        if (!s) fail("what plays comes first");
        Source* const p = s.get();
        if (word == "set" && f >> id >> v) p->set(id, static_cast<float>(v)), last[id] = static_cast<float>(v);
        else if (word == "at" && f >> beat >> id >> v) events.push_back({beat, 1, [p, id, v](unsigned) { p->set(id, static_cast<float>(v)); }});
        else if (word == "ramp" && f >> beat >> id >> v) {
            auto& r = ramps[id];
            if (r.empty()) r.push_back({0.0, last.count(id) ? last[id] : static_cast<float>(v)});
            r.push_back({beat, static_cast<float>(v)});
        } else if (word == "note") {
            int key = 0, velocity = 0, channel = 0;
            if (!(f >> beat >> length >> key >> velocity)) fail(line);
            f >> channel;
            events.push_back({beat, 2, [=](unsigned at) { p->note(key, velocity, channel, at); }});
            events.push_back({beat + length, 0, [=](unsigned at) { p->note(key, 0, channel, at); }});
        } else if (word == "midi") {
            int a = 0, b = 0, c = 0;
            if (!(f >> beat >> a >> b >> c)) fail(line);
            events.push_back({beat, 1, [=](unsigned at) { p->midi(a, b, c, at); }});
        } else if (word == "patch") {
            while (f >> id) {
                const std::size_t eq = id.find('=');
                const std::string to = id.substr(0, eq), from = id.substr(eq + 1);
                const bool cable = std::isalpha(static_cast<unsigned char>(from[0]));
                p->set(cable ? to + ".from" : to, cable ? static_cast<float>(jackCode(from)) : std::stof(from));
            }
        } else if (word == "preset") p->preset(rest());
        else if (word == "voice") { int n = 0; f >> n; p->voice(n, rest()); }
        else if (word == "step") {
            int n = 0, key = 0, octave = 0, accent = 0, slide = 0, gate = 0;
            if (!(f >> n >> key >> octave >> accent >> slide >> gate)) fail(line);
            p->step(n, {key, octave, accent != 0, slide != 0, gate != 0, false});
        } else fail("what is: " + line);
    }
    if (!s || out.empty()) fail("a score needs `play` and `out`");
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.beat != b.beat ? a.beat < b.beat : a.order < b.order; });
    const unsigned n = s->frames;
    const double perFrame = tempo / 60.0 / rate;
    const long before = static_cast<long>(std::ceil(lead * rate / n)), blocks = static_cast<long>(std::ceil(seconds * rate / n));
    std::vector<float> l(n), r(n), both;
    std::size_t next = 0;
    for (long b = -before; b < blocks; ++b) {
        cell::Transport t{};
        const double from = static_cast<double>(b * static_cast<long>(n)) * perFrame, to = from + n * perFrame;
        t.beat = from, t.beatsPerFrame = perFrame, t.tempo = tempo, t.beatsPerBar = 4, t.beatUnit = 4;
        t.frame = static_cast<std::uint64_t>((b + before) * static_cast<long>(n)), t.flags = b >= 0 ? cell::transportRunning : 0;
        for (const auto& [id, points] : ramps)
            for (std::size_t k = 1; k < points.size(); ++k)
                if (from >= points[k - 1].beat && from < points[k].beat + (to - from))
                    s->set(id, points[k - 1].value + (points[k].value - points[k - 1].value) * static_cast<float>(std::clamp((from - points[k - 1].beat) / std::max(1e-9, points[k].beat - points[k - 1].beat), 0.0, 1.0)));
        for (; b >= 0 && next < events.size() && events[next].beat < to; ++next)
            events[next].act(static_cast<unsigned>(std::clamp((events[next].beat - from) / perFrame, 0.0, static_cast<double>(n - 1))));
        for (unsigned i = 0; i < n; ++i) {
            const std::size_t at = 2 * (static_cast<std::size_t>(std::max(0L, b)) * n + i);
            l[i] = b >= 0 && at + 1 < in.size() ? in[at] : 0.0f, r[i] = b >= 0 && at + 1 < in.size() ? in[at + 1] : 0.0f;
        }
        s->render(l.data(), r.data(), t);
        for (unsigned i = 0; b >= 0 && i < n; ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) fail("not a number");
            both.push_back(l[i]), both.push_back(r[i]);
        }
    }
    std::FILE* f = std::fopen(out.c_str(), "wb");
    if (!f || std::fwrite(both.data(), sizeof(float), both.size(), f) != both.size()) fail("cannot write " + out);
    std::fclose(f);
    return 0;
}
