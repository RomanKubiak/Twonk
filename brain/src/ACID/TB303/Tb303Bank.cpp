#include "Tb303Bank.hpp"

#include "CORE/Parameters.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <vector>

/// @file Tb303Bank.cpp
/// @brief The 303s' patterns kept, saved and made at random (Tb303Bank.hpp).

namespace {

constexpr const char* fields[6] = {"key", "oct", "accent", "slide", "gate", "tie"};

std::string prefix(int voice) { return "tb303." + std::to_string(voice + 1) + "."; }

/// @brief A small, fixed random sequence: the same seed gives the same pattern on any machine.
struct Rng {
    std::uint32_t state;
    explicit Rng(int seed) : state(static_cast<std::uint32_t>(seed) * 2654435761u + 0x9E3779B9u) {}
    float next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state >> 8) / 16777216.0f;
    }
};

}  // namespace

Tb303Pattern& Tb303Bank::at(int voice, int pattern)
{
    return bank[static_cast<std::size_t>(std::clamp(voice, 0, voices - 1))][static_cast<std::size_t>(std::clamp(pattern, 0, patterns - 1))];
}

const Tb303Pattern& Tb303Bank::at(int voice, int pattern) const
{
    return bank[static_cast<std::size_t>(std::clamp(voice, 0, voices - 1))][static_cast<std::size_t>(std::clamp(pattern, 0, patterns - 1))];
}

Tb303Pattern Tb303Bank::edited(Parameters& params, int voice)
{
    Tb303Pattern p;
    const std::string pre = prefix(voice);
    for (int s = 0; s < Tb303::steps; ++s) {
        const std::string q = pre + "step." + std::to_string(s + 1) + ".";
        Tb303::Step& st = p.steps[static_cast<std::size_t>(s)];
        if (const Parameter* f = params.find(q + "key")) st.key = f->intValue();
        if (const Parameter* f = params.find(q + "oct")) st.octave = f->intValue();
        if (const Parameter* f = params.find(q + "accent")) st.accent = f->boolValue();
        if (const Parameter* f = params.find(q + "slide")) st.slide = f->boolValue();
        if (const Parameter* f = params.find(q + "gate")) st.gate = f->boolValue();
        if (const Parameter* f = params.find(q + "tie")) st.tie = f->boolValue();
    }
    if (const Parameter* len = params.find(pre + "length"))
        p.length = 1 + static_cast<int>(std::lround(len->value() * 15.0f));   // as Tb303::toUnits(length)
    return p;
}

void Tb303Bank::load(Parameters& params, int voice, const Tb303Pattern& pattern)
{
    const std::string pre = prefix(voice);
    for (int s = 0; s < Tb303::steps; ++s) {
        const std::string q = pre + "step." + std::to_string(s + 1) + ".";
        const Tb303::Step& st = pattern.steps[static_cast<std::size_t>(s)];
        const float values[6] = {static_cast<float>(st.key), static_cast<float>(st.octave), st.accent ? 1.0f : 0.0f,
                                 st.slide ? 1.0f : 0.0f, st.gate ? 1.0f : 0.0f, st.tie ? 1.0f : 0.0f};
        for (int f = 0; f < 6; ++f)
            if (Parameter* p = params.find(q + fields[f]))
                p->set(values[f]);
    }
    if (Parameter* len = params.find(pre + "length"))
        len->set(static_cast<float>(std::clamp(pattern.length, 1, Tb303::steps) - 1) / 15.0f);
}

void Tb303Bank::store(Parameters& params, int voice)
{
    const Parameter* current = params.find(prefix(voice) + "pattern");
    at(voice, current ? current->intValue() : 0) = edited(params, voice);
}

void Tb303Bank::select(Parameters& params, int voice, int pattern)
{
    Parameter* current = params.find(prefix(voice) + "pattern");
    if (!current || current->intValue() == pattern)
        return;
    store(params, voice);
    current->set(static_cast<float>(std::clamp(pattern, 0, patterns - 1)));
    load(params, voice, at(voice, pattern));
}

std::string Tb303Bank::capture(Parameters& params)
{
    std::string out;
    for (int v = 0; v < voices; ++v) {
        store(params, v);
        for (int p = 0; p < patterns; ++p) {
            const Tb303Pattern& pat = at(v, p);
            bool used = pat.length != Tb303::steps;
            for (const Tb303::Step& st : pat.steps)
                used = used || st.gate || st.key != 0 || st.octave != 0 || st.accent || st.slide || st.tie;
            if (!used)
                continue;   // an empty pattern is the default: nothing to write
            out += "tb303pat " + std::to_string(v) + " " + std::to_string(p) + " " + std::to_string(pat.length);
            for (const Tb303::Step& st : pat.steps)
                out += " " + std::to_string(st.key) + "." + std::to_string(st.octave + 1) + "." + (st.accent ? "1" : "0") + "." +
                       (st.slide ? "1" : "0") + "." + (st.gate ? "1" : "0") + "." + (st.tie ? "1" : "0");
            out += "\n";
        }
    }
    return out;
}

bool Tb303Bank::apply(const std::string& line)
{
    if (line.rfind("tb303pat ", 0) != 0)
        return false;
    std::istringstream in(line.substr(9));
    int v = 0, p = 0, length = Tb303::steps;
    in >> v >> p >> length;
    Tb303Pattern& pat = at(v, p);
    pat.length = std::clamp(length, 1, Tb303::steps);
    for (Tb303::Step& st : pat.steps) {
        std::string token;
        if (!(in >> token))
            break;
        int k = 0, o = 1, a = 0, s = 0, g = 0, t = 0;
        if (std::sscanf(token.c_str(), "%d.%d.%d.%d.%d.%d", &k, &o, &a, &s, &g, &t) >= 5) {
            st.key = std::clamp(k, 0, 12);
            st.octave = std::clamp(o - 1, -1, 1);
            st.accent = a != 0;
            st.slide = s != 0;
            st.gate = g != 0;
            st.tie = t != 0;
        }
    }
    return true;
}

void Tb303Bank::clear()
{
    bank = {};
    ++clearCount;
}

Tb303Bank::Random Tb303Bank::randomOf(Parameters& params, int voice)
{
    Random r;
    const std::string pre = prefix(voice) + "rand.";
    if (const Parameter* p = params.find(pre + "root")) r.root = p->intValue();
    if (const Parameter* p = params.find(pre + "scale")) r.scale = static_cast<std::uint16_t>(p->intValue());
    if (const Parameter* p = params.find(pre + "oct")) r.octaves = p->intValue();
    if (const Parameter* p = params.find(pre + "note")) r.note = p->value();
    if (const Parameter* p = params.find(pre + "gate")) r.gate = p->value();
    if (const Parameter* p = params.find(pre + "slide")) r.slide = p->value();
    if (const Parameter* p = params.find(pre + "accent")) r.accent = p->value();
    if (const Parameter* p = params.find(pre + "seed")) r.seed = p->intValue();
    return r;
}

Tb303Pattern Tb303Bank::generate(const Random& r, int length)
{
    Tb303Pattern pat;
    pat.length = std::clamp(length, 1, Tb303::steps);
    // the notes it may use, the root twice so the line keeps coming home
    std::vector<int> notes;
    for (int n = 0; n < 12; ++n)
        if (r.scale & (1u << n))
            notes.push_back(n);
    if (notes.empty())
        notes.push_back(r.root);
    if (std::find(notes.begin(), notes.end(), r.root) != notes.end())
        notes.push_back(r.root);
    std::vector<int> octaves;
    for (int o = 0; o < 3; ++o)
        if (r.octaves & (1 << o))
            octaves.push_back(o - 1);
    if (octaves.empty())
        octaves.push_back(0);

    Rng rng(r.seed);
    int key = r.root, octave = octaves.front();
    for (int s = 0; s < Tb303::steps; ++s) {
        Tb303::Step& st = pat.steps[static_cast<std::size_t>(s)];
        // every draw is made on every step, so the gate amount does not reshuffle the notes
        const float gate = rng.next(), change = rng.next(), pick = rng.next(), pickOct = rng.next();
        const float slide = rng.next(), accent = rng.next();
        if (s == 0 || change < r.note) {
            key = notes[std::min(notes.size() - 1, static_cast<std::size_t>(pick * static_cast<float>(notes.size())))];
            octave = octaves[std::min(octaves.size() - 1, static_cast<std::size_t>(pickOct * static_cast<float>(octaves.size())))];
        }
        st.key = key;
        st.octave = octave;
        st.gate = gate < r.gate;
        st.slide = st.gate && slide < r.slide;
        st.accent = st.gate && accent < r.accent;
    }
    return pat;
}

Tb303Pattern Tb303Bank::fixScale(const Tb303Pattern& pattern, const Random& r)
{
    Tb303Pattern out = pattern;
    if ((r.scale & 0xFFF) == 0)
        return out;
    for (Tb303::Step& st : out.steps) {
        const int pc = st.key % 12;
        // the nearest allowed note, below first on a tie
        for (int d = 0; d < 12; ++d) {
            if (r.scale & (1u << ((pc - d + 12) % 12))) { st.key = std::max(0, st.key - d); break; }
            if (r.scale & (1u << ((pc + d) % 12))) { st.key = std::min(12, st.key + d); break; }
        }
    }
    return out;
}
