#include "Avr.hpp"

#include "ACID/SovietParts.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>

/// @file Avr.cpp
/// @brief The AVR's controls, programs, presets and sound (Avr.hpp).

// the programs it comes with, as .hex: what an Arduino is flashed with (programs/build.sh makes them)
#define TWONK_FIRMWARE(name) \
    asm(".pushsection .rodata\n.globl twonk_avr_" #name "\n.hidden twonk_avr_" #name "\ntwonk_avr_" #name ":\n.incbin \"ACID/AVR/programs/" #name ".hex\"\n.byte 0\n.popsection\n"); \
    extern "C" __attribute__((visibility("hidden"))) const unsigned char twonk_avr_##name[];
TWONK_FIRMWARE(poly)
TWONK_FIRMWARE(acid)
TWONK_FIRMWARE(beats)
TWONK_FIRMWARE(grain)
TWONK_FIRMWARE(drums)
TWONK_FIRMWARE(fm)
TWONK_FIRMWARE(pluck)
TWONK_FIRMWARE(city)
TWONK_FIRMWARE(onebit)
TWONK_FIRMWARE(chaos)
TWONK_FIRMWARE(vowel)

namespace {
template <class T, std::size_t n> constexpr int countOf(const T (&)[n]) { return static_cast<int>(n); }
constexpr int programs = Avr::ownFrom + Avr::ownCount;
constexpr double crystals[] = {1e6, 4e6, 8e6, 12e6, 16e6, 20e6};
constexpr int gatePins[] = {-1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
constexpr double clockBeats[] = {1.0, 0.5, 0.25, 0.125, 1.0 / 24.0};
constexpr const char* jackNames[Avr::jacks] = {"AUTO", "D3", "D5", "D6", "D8", "D9", "D10", "D11", "D9+D10 FINE", "D9 L D10 R", "D3 L D11 R", "D0-D7 R-2R", "SPI DAC", "I2C DAC"};

using A = Avr;
const A::Spec headSpecs[A::pots] = {
    {"program", "PROGRAM", programs, 0.0f}, {"out", "OUTPUT", A::jacks, 0.0f}, {"mhz", "CRYSTAL", countOf(crystals), 4.0f}, {"warp", "WARP", 0, 0.5f}, {"warpkeys", "KEYS WARP", 2, 0.0f}};
const A::Spec tailSpecs[A::sqKnobs - A::serial] = {
    {"serial", "MIDI TO D0", 2, 1.0f}, {"gateto", "GATE TO", countOf(gatePins), 0.0f}, {"gateis", "GATE IS", 2, 1.0f}, {"pitchto", "PITCH TO", 9, 0.0f}, {"touchto", "VELOCITY TO", 9, 0.0f},
    {"clockto", "CLOCK TO", countOf(gatePins), 0.0f}, {"clockevery", "CLOCK EVERY", countOf(clockBeats), 2.0f},
    {"rc", "RC LOW PASS", 0, 0.9f}, {"drive", "DRIVE", 0, 0.0f}, {"filter", "FILTER", 4, 0.0f}, {"cutoff", "CUTOFF", 0, 0.75f}, {"res", "RESONANCE", 0, 0.2f}, {"envto", "FILTER ENV", 0, 0.0f}, {"envdecay", "ENV DECAY", 0, 0.5f},
    {"keysas", "VCA", 2, 0.0f}, {"attack", "ATTACK", 0, 0.1f}, {"release", "RELEASE", 0, 0.3f}, {"glide", "GLIDE", 0, 0.0f}, {"octave", "OCTAVE", 5, 2.0f}, {"restart", "RESTART", 3, 0.0f}, {"flips", "BIT FLIPS", 0, 0.0f},
    {"volume", "VOLUME", 0, 0.7f}, {"reset", "RESET", 2, 0.0f}};

const std::vector<int>& destKnobs()
{
    static const std::vector<int> list = [] {
        std::vector<int> v;
        for (int k = 0; k < 8; ++k) v.push_back(A::pots + k);
        v.insert(v.end(), {A::warp, A::cutoff, A::res, A::drive, A::envTo, A::envDecay, A::rc, A::flips, A::volume});
        return v;
    }();
    return list;
}
}  // namespace

// --- the controls --------------------------------------------------------------------------------------------
int Avr::sqDestCount() { return 2 + static_cast<int>(destKnobs().size()); }
int Avr::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    return destKnobs()[static_cast<std::size_t>(std::min(d - 2, static_cast<int>(destKnobs().size()) - 1))];
}

double Avr::crystal(int position) { return crystals[std::clamp(position, 0, countOf(crystals) - 1)]; }

const Avr::Spec& Avr::spec(int c)
{
    struct All {
        std::array<Spec, controlCount> specs{};
        std::array<std::string, controlCount> keys, names;
        All()
        {
            const auto made = [this](int c, std::string key, std::string name, int positions, float def) {
                const std::size_t i = static_cast<std::size_t>(c);
                keys[i] = std::move(key), names[i] = std::move(name);
                specs[i] = {keys[i].c_str(), names[i].c_str(), positions, def};
            };
            for (int k = 0; k < pots; ++k) specs[static_cast<std::size_t>(k)] = headSpecs[k];
            static constexpr float turned[8] = {0.66f, 0.3f, 0.1f, 0.5f, 0.8f, 0.3f, 0.0f, 0.0f};
            for (int k = 0; k < 8; ++k) made(pots + k, "a" + std::to_string(k), "KNOB A" + std::to_string(k), 0, turned[k]);
            for (int k = 0; k < 14; ++k) made(pinHolds + k, "d" + std::to_string(k), "PIN D" + std::to_string(k), 3, 0.0f);
            for (int k = serial; k < sqKnobs; ++k) specs[static_cast<std::size_t>(k)] = tailSpecs[k - serial];
            const auto place = [](int control) { return static_cast<float>(std::find(destKnobs().begin(), destKnobs().end(), control) - destKnobs().begin() + 2); };
            const float destDef[StepSeq::pages] = {1.0f, place(pots), place(pots + 1)};
            const float amountDef[StepSeq::pages] = {1.0f, 0.75f, 0.7f};
            for (int o = 0; o < StepSeq::count; ++o) {
                std::string key, name;
                int positions = 0;
                float def = 0.0f;
                StepSeq::describe(o, key, name, positions, def, sqDestCount(), destDef, amountDef);
                made(sqKnobs + o, key, name, positions, def);
            }
        }
    };
    static const All all;
    return all.specs[static_cast<std::size_t>(std::clamp(c, 0, controlCount - 1))];
}

const char* Avr::positionName(int c, int at)
{
    if (c >= sqDest && c < sqDest + StepSeq::pages) {
        const int d = sqDestControl(at);
        return d == -1 ? "OFF" : d == -2 ? "PITCH" : spec(d).name;
    }
    if (c >= sqKnobs) return StepSeq::positionName(c - sqKnobs, at);
    const auto of = [at](const auto& list) { return list[static_cast<std::size_t>(std::clamp(at, 0, countOf(list) - 1))]; };
    static constexpr const char* mhzNames[] = {"1 MHZ", "4 MHZ", "8 MHZ", "12 MHZ", "16 MHZ", "20 MHZ"};
    static constexpr const char* holds[] = {"OPEN", "LOW", "HIGH"};
    static constexpr const char* digital[] = {"OFF", "D2", "D3", "D4", "D5", "D6", "D7", "D8", "D9", "D10", "D11", "D12"};
    static constexpr const char* analogue[] = {"OFF", "A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7"};
    static constexpr const char* every[] = {"1/4", "1/8", "1/16", "1/32", "24 A BEAT"};
    static constexpr const char* filters[] = {"OFF", "LP", "BP", "HP"};
    static constexpr const char* octaves[] = {"-2", "-1", "0", "+1", "+2"};
    static constexpr const char* again[] = {"NEVER", "1ST KEY", "ANY KEY"};
    if (c >= pinHolds && c < serial) return of(holds);
    switch (c) {
    case program: {
        static const std::array<std::string, programs> names = [] {
            std::array<std::string, programs> n;
            for (int k = 0; k < programs; ++k)
                n[static_cast<std::size_t>(k)] = k < static_cast<int>(firmwares().size()) ? firmwares()[static_cast<std::size_t>(k)].name : k < ownFrom ? "-" : "FILE " + std::to_string(k - ownFrom + 1);
            return n;
        }();
        return names[static_cast<std::size_t>(std::clamp(at, 0, programs - 1))].c_str();
    }
    case out: return of(jackNames);
    case mhz: return of(mhzNames);
    case gateTo:
    case clockTo: return of(digital);
    case gateIs: return at ? "HIGH" : "LOW";
    case pitchTo:
    case touchTo: return of(analogue);
    case clockEvery: return of(every);
    case filter: return of(filters);
    case keysAs: return at ? "KEYS" : "OPEN";
    case octave: return of(octaves);
    case restart: return of(again);
    default: return at ? "ON" : "OFF";
    }
}

std::string Avr::valueText(int c, float k)
{
    char s[24];
    const auto say = [&s](const char* how, float v) { std::snprintf(s, sizeof s, how, static_cast<double>(v)); return std::string(s); };
    const auto time = [&say](float seconds) { return seconds < 0.0995f ? say("%.0f MS", seconds * 1000.0f) : say("%.2f S", seconds); };
    const auto cycles = [&say](float f) { return f < 1000.0f ? say("%.0f HZ", f) : say("%.1f KHZ", f / 1000.0f); };
    if (spec(c).positions > 0) return positionName(c, static_cast<int>(k + 0.5f));
    if (c >= pots && c < pinHolds) return say("%.2f V", 5.0f * k);
    switch (c) {
    case warp: return std::fabs(k - 0.5f) < 0.005f ? "AS IT IS" : say("X%.2f", warpOf(k));
    case cutoff: return cycles(cutoffHz(k));
    case rc: return k >= 0.995f ? "NONE" : cycles(rcHz(k));
    case drive: return say("X%.1f", driveOf(k));
    case attack: return time(attackSeconds(k));
    case release: return time(releaseSeconds(k));
    case envDecay: return time(decaySeconds(k));
    case glide: return k <= 0.005f ? "OFF" : time(glideSeconds(k));
    case flips: return k <= 0.005f ? "NONE" : flipsPerSecond(k) < 10.0f ? say("%.1f/S", flipsPerSecond(k)) : say("%.0f/S", flipsPerSecond(k));
    default: return say("%.0f %%", 100.0f * k);
    }
}

// --- the programs --------------------------------------------------------------------------------------------
const std::vector<Avr::Firmware>& Avr::firmwares()
{
    static const std::vector<Firmware> list = {
        {"POLY 4", "FOUR VOICES OUT OF ONE TABLE", {"WAVE", "DETUNE", "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "VIBRATO", "INTERVAL"}, "poly.c"},
        {"ACID BOX", "A SAW, A SQUARE AND A FILTER THAT SCREAMS", {"CUTOFF", "RESO", "ENV", "DECAY", "SQUARE", "GLIDE", "DRIVE", "SUB"}, "acid.c"},
        {"BYTEBEATS", "TWELVE LINES OF ARITHMETIC", {"WHICH", "RATE", "P", "Q", "FEWER BITS", nullptr, nullptr, nullptr}, "beats.c"},
        {"GRAINS", "TWO TRIANGLES THAT START AGAIN AND AGAIN", {"NOTE", "GRAIN 1", "DECAY 1", "GRAIN 2", "DECAY 2", "FOLD", "WOBBLE", nullptr}, "grain.c"},
        {"DRUM CHIP", "FOUR DRUMS AND SEVEN PATTERNS", {"TUNE", "DECAY", "PATTERN", "SNAP", "TEMPO", "CRUSH", nullptr, nullptr}, "drums.c"},
        {"FM 14 BIT", "TWO SINES, TWO PINS, ONE FINE OUTPUT", {"RATIO", "DEPTH", "ITS DECAY", "FEEDBACK", "DECAY", "SUSTAIN", "FINE", "GLIDE"}, "fm.c"},
        {"PLUCK", "THREE STRINGS INTO A 12-BIT CONVERTER", {"DAMPING", "HARDNESS", "TUNE", "TEMPO", "BODY", nullptr, nullptr, nullptr}, "pluck.c"},
        {"R-2R CITY", "EIGHT PINS INTO A LADDER OF RESISTORS", {"RATE B", "RATE C", "HOW THEY MEET", "DICE", "DARK", "DECAY", nullptr, "PITCH A"}, "city.c"},
        {"ONE BIT", "A PIN, HIGH OR LOW, AND FOUR NOTES", {"WIDTH", "THINNING", "TUNE", "TEMPO", "DETUNE", nullptr, nullptr, nullptr}, "onebit.c"},
        {"CHAOS WIRE", "SUMS THAT NEVER SETTLE, ON I2C", {"PACE", "HOW WILD", "WHICH SUM", "SOFTNESS", nullptr, nullptr, nullptr, nullptr}, "chaos.c"},
        {"CHIP CHOIR", "A THROAT AND THREE SINES", {"A E I O U", "MOUTH", "VIBRATO", "BREATH", "GLIDE", "TENSE", "ATTACK", nullptr}, "vowel.c"},
    };
    return list;
}

const std::vector<std::uint8_t>& Avr::image(int k)
{
    static const std::vector<std::vector<std::uint8_t>> all = [] {
        const unsigned char* const files[] = {twonk_avr_poly, twonk_avr_acid, twonk_avr_beats, twonk_avr_grain, twonk_avr_drums, twonk_avr_fm, twonk_avr_pluck, twonk_avr_city, twonk_avr_onebit, twonk_avr_chaos, twonk_avr_vowel};
        std::vector<std::vector<std::uint8_t>> v;
        std::string why;
        for (const unsigned char* f : files) v.push_back(avr::image(f, std::strlen(reinterpret_cast<const char*>(f)), why));
        v.emplace_back();   // none
        return v;
    }();
    return all[static_cast<std::size_t>(k >= 0 && k < static_cast<int>(firmwares().size()) ? k : static_cast<int>(firmwares().size()))];
}

const Avr::Owns* Avr::setOwns(const Owns* list)
{
    const Owns* const was = owns;
    owns = list;
    return was;
}

// --- presets -------------------------------------------------------------------------------------------------
const std::vector<Avr::Preset>& Avr::presets()
{
    static const std::vector<Preset> list = [] {
        using V = std::vector<std::pair<int, float>>;
        std::vector<Preset> all;
        const auto sound = [&all](const char* name, int which, std::array<float, 8> knobs, V more = {}) {
            V v{{program, static_cast<float>(which)}};
            for (int k = 0; k < 8; ++k) v.push_back({pots + k, knobs[static_cast<std::size_t>(k)]});
            v.insert(v.end(), more.begin(), more.end());
            all.push_back({name, std::move(v)});
        };
        enum { poly, acid, beats, grain, drums, fm, pluck, city, onebit, chaos, vowel };
        const auto cut = [](float hz) { return std::log(hz / 30.0f) / std::log(600.0f); };
        sound("UNO ORGAN", poly, {0.66f, 0.3f, 0.1f, 0.5f, 0.8f, 0.3f, 0.0f, 0.0f}, {{volume, 0.86f}});
        sound("SOLDERED PAD", poly, {0.62f, 0.5f, 0.45f, 0.6f, 1.0f, 0.72f, 0.12f, 0.0f}, {{drive, 0.15f}, {filter, 1}, {cutoff, cut(3200)}, {res, 0.15f}, {volume, 0.86f}});
        sound("BREADBOARD KEYS", poly, {0.16f, 0.12f, 0.0f, 0.62f, 0.05f, 0.35f, 0.0f, 0.5f}, {{volume, 0.86f}});
        sound("FIVE VOLT BRASS", poly, {0.5f, 0.35f, 0.28f, 0.5f, 0.7f, 0.3f, 0.08f, 0.0f}, {{drive, 0.25f}, {filter, 1}, {cutoff, cut(1800)}, {envTo, 0.35f}, {envDecay, 0.5f}, {volume, 0.65f}});
        sound("ACID BOX", acid, {0.3f, 0.86f, 0.6f, 0.55f, 0.0f, 0.55f, 0.3f, 0.0f}, {{volume, 0.83f}});
        sound("SQUARE SNAKE", acid, {0.38f, 0.92f, 0.5f, 0.7f, 1.0f, 0.7f, 0.5f, 0.3f}, {{drive, 0.3f}, {volume, 0.49f}});
        sound("USB BASS", acid, {0.36f, 0.35f, 0.35f, 0.35f, 1.0f, 0.1f, 0.6f, 0.9f}, {{volume, 0.79f}});
        sound("42 AGAIN", beats, {0.02f, 0.2f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f}, {{volume, 0.58f}});
        sound("STAIRS OF 8 BITS", beats, {0.21f, 0.2f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f}, {{rc, 0.75f}, {volume, 0.86f}});
        sound("PRIME TIME", beats, {0.29f, 0.2f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f}, {{volume, 0.56f}});
        sound("FLOPPY PARADE", beats, {0.46f, 0.2f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f}, {{drive, 0.2f}, {volume, 0.51f}});
        sound("KEYED ARITHMETIC", beats, {0.79f, 0.5f, 0.5f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f}, {{warpKeys, 1}, {keysAs, 1}, {filter, 1}, {cutoff, cut(900)}, {res, 0.5f}, {envTo, 0.4f}, {release, 0.4f}, {volume, 0.56f}});
        sound("GRAIN DRONE", grain, {0.2f, 0.3f, 0.3f, 0.5f, 0.2f, 0.0f, 0.2f, 0.0f}, {{rc, 0.7f}, {volume, 0.76f}});
        sound("GRAIN LEAD", grain, {0.4f, 0.45f, 0.15f, 0.7f, 0.35f, 0.25f, 0.1f, 0.0f}, {{volume, 0.61f}});
        sound("FOLDED PAPER", grain, {0.15f, 0.6f, 0.1f, 0.2f, 0.1f, 0.9f, 0.5f, 0.0f}, {{filter, 1}, {cutoff, cut(1500)}, {res, 0.6f}, {volume, 0.84f}});
        sound("DRUM CHIP", drums, {0.3f, 0.5f, 0.2f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f}, {{clockTo, 1}});
        sound("FOUR BIT BREAK", drums, {0.4f, 0.55f, 0.7f, 0.7f, 0.5f, 0.55f, 0.0f, 0.0f}, {{clockTo, 1}, {drive, 0.3f}, {volume, 0.52f}});
        sound("DRUMS FOR KEYS", drums, {0.3f, 0.6f, 0.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f});
        sound("TWO PIN PIANO", fm, {0.2f, 0.45f, 0.6f, 0.0f, 0.55f, 0.0f, 0.02f, 0.0f}, {{volume, 0.65f}});
        sound("SOLDER BELL", fm, {0.72f, 0.55f, 0.75f, 0.0f, 0.72f, 0.0f, 0.3f, 0.0f}, {{volume, 0.55f}});
        sound("FEEDBACK BASS", fm, {0.07f, 0.5f, 0.4f, 0.55f, 0.4f, 0.5f, 0.0f, 0.15f}, {{octave, 1}, {volume, 0.61f}});
        sound("STRINGS OF RAM", pluck, {0.25f, 0.6f, 0.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f}, {{drive, 0.22f}, {volume, 0.85f}});
        sound("IT PLAYS ALONE", pluck, {0.2f, 0.7f, 0.3f, 0.78f, 0.4f, 0.0f, 0.0f, 0.0f}, {{drive, 0.18f}, {volume, 0.85f}});
        sound("R-2R CITY", city, {0.55f, 0.3f, 0.45f, 0.2f, 0.4f, 0.6f, 0.0f, 0.4f}, {{pitchTo, 8}, {volume, 0.55f}});
        sound("LADDER LEAD", city, {0.3f, 0.1f, 0.15f, 0.0f, 0.3f, 0.65f, 0.0f, 0.4f}, {{pitchTo, 8}, {gateTo, 7}, {glide, 0.3f}, {volume, 0.55f}});
        sound("RESISTOR STORM", city, {0.8f, 0.6f, 0.95f, 0.7f, 0.1f, 0.6f, 0.0f, 0.3f}, {{filter, 1}, {cutoff, cut(2200)}, {res, 0.7f}, {volume, 0.78f}});
        sound("ONE BIT CHORD", onebit, {0.3f, 0.25f, 0.0f, 0.5f, 0.15f, 0.0f, 0.0f, 0.0f});
        sound("BEEPER 1984", onebit, {0.35f, 0.5f, 0.3f, 0.75f, 0.1f, 0.0f, 0.0f, 0.0f}, {{volume, 0.53f}});
        sound("CHAOS WIRE", chaos, {0.5f, 0.75f, 0.1f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f});
        sound("TURNING PAIR", chaos, {0.7f, 0.4f, 0.6f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f}, {{filter, 1}, {cutoff, cut(3000)}, {res, 0.3f}, {volume, 0.65f}});
        sound("CHIP CHOIR", vowel, {0.05f, 0.5f, 0.35f, 0.1f, 0.5f, 0.3f, 0.3f, 0.0f}, {{volume, 0.82f}});
        sound("SMALL MOUTH", vowel, {0.55f, 0.85f, 0.5f, 0.25f, 0.6f, 0.15f, 0.1f, 0.0f}, {{octave, 3}});
        sound("DYING UNO", poly, {0.45f, 0.6f, 0.2f, 0.6f, 0.8f, 0.5f, 0.3f, 0.0f}, {{flips, 0.3f}, {warp, 0.42f}, {restart, 1}, {volume, 0.86f}});
        return all;
    }();
    return list;
}

// --- the sound -----------------------------------------------------------------------------------------------
Avr::Avr()
{
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
    image(0), firmwares(), positionName(program, 0), presets();   // made now, not while it plays
}

void Avr::prepare(unsigned int sampleRate)
{
    outRate = static_cast<float>(sampleRate ? sampleRate : 48000u);
    chip.sound.clear();
    running = -2, wired = -1, found = -1, resetWas = -1.0f;
    heldCount = 0, seqNote = -1, hears = clockWas = false;
    sinceLook = sinceShown = 0;
    owed = 0.0, pitch = 60.0f, amp = env = volNow = bendWas = flipsOwed = 0.0f;
    dice = 0x2545F491u;
    dcIn = dcOut = rcAt = s1 = s2 = {};
    for (auto& l : lamps) l.store(0.0f);
    lamps[lProgram].store(-1.0f);
}

void Avr::noteOn(int note, int velocity)
{
    const unsigned t = keyTail.load(std::memory_order_relaxed);
    if (t - keyHead.load(std::memory_order_acquire) >= keys.size()) return;
    keys[t % keys.size()] = {static_cast<std::uint8_t>(note & 127), static_cast<std::uint8_t>(std::clamp(velocity, 0, 127))};
    keyTail.store(t + 1, std::memory_order_release);
}

void Avr::boot()
{
    const int wanted = static_cast<int>(get(program) + 0.5f);
    const std::vector<std::uint8_t>* bytes = &image(wanted);
    std::uint32_t stamp = 0;
    if (wanted >= ownFrom && wanted < programs && owns) {
        const Own& o = (*owns)[static_cast<std::size_t>(wanted - ownFrom)];
        bytes = &o.bytes, stamp = o.stamp;
    }
    running = wanted, runningStamp = stamp, runningBytes = bytes->size();
    chip.load(bytes->data(), bytes->size());
    hears = false, found = -1, mostFine = 0;
    movesWas = chip.moves;
    sinceLook = 0;
    lamps[lProgram].store(bytes->empty() ? -1.0f : static_cast<float>(wanted), std::memory_order_relaxed);
}

void Avr::wireUp(int jack)
{
    wired = jack;
    std::array<float, avr::sources> l{}, r{};
    const auto both = [&](int s, float v) { l[static_cast<std::size_t>(s)] = r[static_cast<std::size_t>(s)] = v; };
    switch (jack) {
    case pinD3: both(avr::d3, 1); break;
    case pinD5: both(avr::d5, 1); break;
    case pinD6: both(avr::d6, 1); break;
    case pinD8: both(avr::d8, 1); break;
    case pinD9: both(avr::d9, 1); break;
    case pinD10: both(avr::d10, 1); break;
    case pinD11: both(avr::d11, 1); break;
    case fine: both(avr::d9, 1), both(avr::d10, 1.0f / 128.0f); break;
    case stereo9: l[avr::d9] = r[avr::d10] = 1; break;
    case stereo3: l[avr::d3] = r[avr::d11] = 1; break;
    case ladder: for (int b = 0; b < 8; ++b) both(b, static_cast<float>(1 << b) / 255.0f); break;
    case spi: l[avr::spiA] = 1, r[avr::spiB] = 1; break;
    case wire: both(avr::i2c, 1); break;
    default: if (jack >= jacks) both(jack - jacks, 1); break;   // AUTO found a pin that is not on the list
    }
    if (jack == spi && chip.moves[avr::spiB] == 0) r[avr::spiA] = 1, r[avr::spiB] = 0;   // the one of one channel
    chip.wire(l, r);
    charging = 48;
}

void Avr::listenWhere()
{
    std::array<std::uint32_t, avr::sources> d{};
    for (std::size_t s = 0; s < avr::sources; ++s) d[s] = chip.moves[s] - movesWas[s];
    movesWas = chip.moves;
    mostFine = std::max<int>(mostFine, chip.peek(0x8A) | chip.peek(0x8B) << 8);
    constexpr std::uint32_t busy = 8;   // in a fiftieth of a second
    constexpr int pwm[6] = {avr::d9, avr::d10, avr::d3, avr::d11, avr::d6, avr::d5};
    constexpr int jackOf[6] = {pinD9, pinD10, pinD3, pinD11, pinD6, pinD5};
    int to = -1, kind = 2;   // the better the kind, the surer it is the sound: a converter, a pulse width, eight pins, one switched by hand
    if (d[avr::spiA] + d[avr::spiB] > busy) to = spi, kind = 3;
    else if (d[avr::i2c] > busy) to = wire, kind = 3;
    else {
        std::uint32_t most = busy;
        std::array<bool, 6> lively{};
        for (std::size_t k = 0; k < 6; ++k) {
            const std::size_t p = static_cast<std::size_t>(pwm[k]);
            if (!chip.pulses(pwm[k]) || !chip.isOutput(pwm[k])) continue;
            lively[k] = d[p] > busy;
            if (d[p] > most + most / 8) most = d[p], to = jackOf[k];
        }
        if (lively[0] && lively[1]) to = mostFine < 128 ? fine : stereo9;
        else if (lively[2] && lively[3]) to = stereo3;
        if (to < 0) {
            bool whole = true;
            std::uint32_t port = 0;
            for (std::size_t b = 0; b < 8; ++b) whole = whole && chip.isOutput(static_cast<int>(b)), port += d[b];
            if (whole && port > 2 * busy) to = ladder, kind = 1;
        }
        if (to < 0) {   // a pin that is switched by hand, or by a timer that is left alone
            kind = 0;
            for (int p = 2; p < avr::pins; ++p)
                if (chip.isOutput(p) && d[static_cast<std::size_t>(p)] > most) most = d[static_cast<std::size_t>(p)], to = jacks + p;
            if (to < 0 && found < 0)
                for (int p = 2; p < 12; ++p) if (chip.pulses(p) && chip.isOutput(p)) to = jacks + p;
            for (std::size_t k = 0; k < 6; ++k) if (to == jacks + pwm[k]) to = jackOf[k];
            if (to == jacks + avr::d8) to = pinD8;
        }
    }
    // what plays may fall silent while the program goes on switching a lamp or a select line: that is not where the sound went
    if (to < 0 || to == found || (found >= 0 && kind < foundKind)) return;
    found = to, foundKind = kind;
}

void Avr::strike(int note, int velocity)
{
    lift(note);
    if (heldCount == static_cast<int>(held.size())) {
        std::copy(held.begin() + 1, held.end(), held.begin());
        --heldCount;
    }
    held[static_cast<std::size_t>(heldCount++)] = {static_cast<std::uint8_t>(note), static_cast<std::uint8_t>(velocity)};
    if (hears) chip.serialIn(0x90), chip.serialIn(static_cast<std::uint8_t>(note)), chip.serialIn(static_cast<std::uint8_t>(velocity));
}

void Avr::lift(int note)
{
    int kept = 0;
    for (int k = 0; k < heldCount; ++k)
        if (held[static_cast<std::size_t>(k)].note != note) held[static_cast<std::size_t>(kept++)] = held[static_cast<std::size_t>(k)];
    if (kept != heldCount && hears) chip.serialIn(0x80), chip.serialIn(static_cast<std::uint8_t>(note)), chip.serialIn(64);
    heldCount = kept;
}

void Avr::sendHeld()   // a program that has just opened its port knows nothing of the keys that are down
{
    for (int k = 0; k < heldCount; ++k) chip.serialIn(0x90), chip.serialIn(held[static_cast<std::size_t>(k)].note), chip.serialIn(held[static_cast<std::size_t>(k)].velocity);
    bendWas = 0.0f;
}

void Avr::show()
{
    char text[64];
    const unsigned n = chip.serialOut(text, sizeof text);
    if (!view) return;
    if (n > 0) {
        const std::uint32_t at = view->said.load(std::memory_order_relaxed);
        for (unsigned i = 0; i < n; ++i) view->text[(at + i) % View::talk].store(text[i], std::memory_order_relaxed);
        view->said.store(at + n, std::memory_order_release);
    }
    if (++sinceShown < 8) return;
    sinceShown = 0;
    const std::uint8_t* const ram = chip.ram();
    for (std::size_t i = 0; i < 2048; ++i) view->ram[i].store(ram[i], std::memory_order_relaxed);
    for (int p = 0; p < 20; ++p) {
        view->bright[static_cast<std::size_t>(p)].store(static_cast<std::uint8_t>(chip.shown(p) * 255.0f), std::memory_order_relaxed);
        view->mode[static_cast<std::size_t>(p)].store(static_cast<std::uint8_t>(!chip.isOutput(p) ? 0 : chip.pulses(p) ? 2 : 1), std::memory_order_relaxed);
    }
    view->pc.store(chip.pc() * 2, std::memory_order_relaxed), view->stack.store(chip.stack(), std::memory_order_relaxed);
    view->bytes.store(static_cast<std::uint32_t>(runningBytes), std::memory_order_relaxed);
}

bool Avr::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    const auto sw = [this](int c) { return static_cast<int>(this->get(c) + 0.5f); };
    const auto at = [this](int c) { return std::clamp(get(c) + modOff[static_cast<std::size_t>(c)], 0.0f, 1.0f); };

    // the program
    const int wanted = sw(program);
    const std::uint32_t stamp = wanted >= ownFrom && wanted < programs && owns ? (*owns)[static_cast<std::size_t>(wanted - ownFrom)].stamp : 0;
    if (powered && (wanted != running || stamp != runningStamp)) boot();
    if (const float b = get(resetButton); b != resetWas) {
        if (resetWas >= 0.0f) chip.reset(), hears = false, found = -1, mostFine = 0;
        resetWas = b;
    }
    hears = hears && chip.listens() && sw(serial) == 1;

    // the keys
    if (panic.exchange(false, std::memory_order_acq_rel)) {
        while (heldCount > 0) lift(held[0].note);
        seqNote = -1, seq.keysUp();
    }
    const unsigned tail = keyTail.load(std::memory_order_acquire);
    unsigned head = keyHead.load(std::memory_order_relaxed);
    for (unsigned k = head; k != tail; ++k) seq.key(keys[k % keys.size()].velocity > 0, keys[k % keys.size()].note);
    seq.begin(&controls[static_cast<std::size_t>(sqKnobs)], outRate);
    const bool driving = powered && seq.driving();
    bool any = false, first = false;
    for (; head != tail; ++head) {
        const Key e = keys[head % keys.size()];
        if (driving) {
            if (e.velocity) seq.keyShift(std::clamp(static_cast<int>(e.note) - 48, -36, 36));
            continue;
        }
        if (e.velocity) {
            first = first || heldCount == 0, any = true;
            const int note = std::clamp(e.note + 12 * (sw(octave) - 2), 0, 127);
            if (sentAs[e.note] && sentAs[e.note] - 1 != note) lift(sentAs[e.note] - 1);
            sentAs[e.note] = static_cast<std::uint8_t>(note + 1);
            strike(note, e.velocity);
        } else if (sentAs[e.note]) lift(std::exchange(sentAs[e.note], std::uint8_t{0}) - 1);
    }
    keyHead.store(tail, std::memory_order_release);
    if (!powered) while (heldCount > 0) lift(held[0].note);
    if (!driving && seqNote >= 0) lift(std::exchange(seqNote, -1));
    const bool keyed = sw(keysAs) == 1;
    if (amp < 1e-4f && (!powered || (keyed && !driving && heldCount == 0))) {   // nobody hears it: the chip stands still
        for (unsigned int i = 0; i < frames; ++i) seq.sample(i);
        seq.end();
        volNow = amp = 0.0f;
        gateLed.store(false, std::memory_order_relaxed);
        lamps[lLeft].store(0.0f, std::memory_order_relaxed), lamps[lRight].store(0.0f, std::memory_order_relaxed);
        return false;
    }

    const auto knobs = [&] {
        modOff.fill(0.0f);
        seq.addTo(modOff.data(), destKnobs());
    };
    knobs();
    constexpr unsigned int chunk = 16;
    const float keep = 1.0f - 6.2831853f * 12.0f / outRate, slide = glideSeconds(get(glide));
    const float up = 1.0f / (attackSeconds(get(attack)) * outRate), down = std::exp(-1.0f / (0.2f * releaseSeconds(get(release)) * outRate));
    const int gatePin = gatePins[std::clamp(sw(gateTo), 0, countOf(gatePins) - 1)], clockPin = gatePins[std::clamp(sw(clockTo), 0, countOf(gatePins) - 1)];
    const double every = clockBeats[std::clamp(sw(clockEvery), 0, countOf(clockBeats) - 1)];
    std::array<float, 2> peaks{};
    bool open = false;
    for (unsigned int start = 0; start < frames; start += chunk) {
        const unsigned int n = std::min(chunk, frames - start);
        bool trig = false;
        for (unsigned int i = 0; i < n; ++i) trig = seq.sample(start + i) || trig;
        bool one = std::exchange(first, false), struck = std::exchange(any, false);
        if (driving) {
            const bool gate = seq.gate();
            const int note = std::clamp(static_cast<int>(std::lround(48.0f + seq.semis())) + 12 * (sw(octave) - 2), 0, 127);
            if (gate && (trig || seqNote < 0)) {
                one = seqNote < 0, struck = true;
                const int was = std::exchange(seqNote, note);
                strike(note, 100);   // the new one first: a tied step slides
                if (was >= 0 && was != note) lift(was);
            } else if (gate && note != seqNote) { const int was = std::exchange(seqNote, note); strike(note, 100), lift(was); }
            else if (!gate && seqNote >= 0) lift(std::exchange(seqNote, -1));
            knobs();
        }
        open = powered && (heldCount > 0 || (!keyed && !driving));
        if (struck) {
            env = 1.0f;
            if (sw(restart) == 2 || (sw(restart) == 1 && one)) chip.reset(), hears = false;
        }
        const float target = heldCount > 0 ? static_cast<float>(held[static_cast<std::size_t>(heldCount - 1)].note) : pitch;
        pitch = slide <= 0.0f || (one && amp < 0.01f) ? target : pitch + (target - pitch) * (1.0f - std::exp(-static_cast<float>(n) / (0.3f * slide * outRate)));

        // what is soldered to it
        const int pitchPin = sw(pitchTo) - 1, touchPin = sw(touchTo) - 1;
        const float bendNow = midiBend.load(std::memory_order_relaxed), sung = pitch + 2.0f * bendNow;
        for (int a = 0; a < 8; ++a) {
            const float v = a == pitchPin ? (sung - 24.0f) * (1024.0f / 60.0f) : a == touchPin ? (heldCount > 0 ? static_cast<float>(held[static_cast<std::size_t>(heldCount - 1)].velocity) * 8.05f : 0.0f) : at(pots + a) * 1023.0f;
            chip.analog(a, static_cast<int>(std::lround(v)));
        }
        const double beat = beatNow + perFrame * start;
        bool clock = false;
        if (rolling) {
            const double through = beat / every;
            clock = through - std::floor(through) < 0.5;
        }
        for (int p = 0; p < 14; ++p) {
            int level = sw(pinHolds + p) - 1;
            if (level < 0) level = -1;
            if (p == clockPin) level = clock ? 1 : 0;
            if (p == gatePin) level = (heldCount > 0) == (sw(gateIs) == 1) ? 1 : 0;
            chip.hold(p, level);
        }
        if (const bool listens = chip.listens() && sw(serial) == 1; listens != hears) {
            hears = listens;
            if (hears) sendHeld();
        }
        if (hears) {
            if (std::fabs(bendNow - bendWas) > 1.0f / 256.0f) {
                bendWas = bendNow;
                const int v = std::clamp(static_cast<int>(std::lround(8192.0f + 8191.0f * bendNow)), 0, 16383);
                chip.serialIn(0xE0), chip.serialIn(static_cast<std::uint8_t>(v & 127)), chip.serialIn(static_cast<std::uint8_t>(v >> 7));
            }
            if (rolling != clockWas) chip.serialIn(rolling ? 0xFA : 0xFC), tickWas = static_cast<std::int64_t>(std::floor(beat * 24.0));
            if (rolling)
                if (const std::int64_t tick = static_cast<std::int64_t>(std::floor(beat * 24.0)); tick != tickWas) tickWas = tick, chip.serialIn(0xF8);
        }
        clockWas = rolling;
        if (const float rate = flipsPerSecond(at(flips)); rate > 0.0f) {
            for (flipsOwed += rate * static_cast<float>(n) / outRate; flipsOwed >= 1.0f; flipsOwed -= 1.0f) {
                dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
                chip.flip(dice >> 8, dice & 7);
            }
        }

        // the chip, for as long as these samples last
        double hz = crystal(sw(mhz)) * static_cast<double>(warpOf(at(warp)));
        if (sw(warpKeys) == 1) hz *= std::exp2(static_cast<double>(sung - 60.0f) / 12.0);
        hz = std::clamp(hz, 50e3, fastest);
        const int jack = sw(out) <= automatic ? std::max(found, 0) : std::min(sw(out), jacks - 1);
        if (jack != wired) wireUp(jack);
        const double perCycle = static_cast<double>(outRate) / hz;
        owed += n / perCycle;
        float l[chunk], r[chunk];
        if (runningBytes > 0) {
            const double whole = std::floor(owed);
            chip.timeIs(static_cast<double>(n) - owed * perCycle, perCycle);
            const std::uint64_t before = chip.now(), to = before + static_cast<std::uint64_t>(std::max(whole, 0.0));
            if (to > before) chip.run(to);
            owed -= static_cast<double>(chip.now() - before);
        } else owed = 0.0;
        chip.sound.take(l, r, static_cast<int>(n));
        if ((sinceLook += n) >= static_cast<unsigned>(outRate) / 50) sinceLook = 0, listenWhere();

        // behind the jack
        env *= std::exp(-static_cast<float>(n) / (0.4343f * decaySeconds(at(envDecay)) * outRate));
        const float rcK = at(rc), one1 = rcK >= 0.995f ? 1.0f : 1.0f - std::exp(-6.2831853f * rcHz(rcK) / outRate);
        const float gain = driveOf(at(drive));
        const int kind = sw(filter);
        const float fc = std::min(cutoffHz(at(cutoff)) * std::exp2(8.0f * at(envTo) * env), 0.45f * outRate);
        const float g = std::tan(3.14159265f * fc / outRate), q = 2.0f - 1.94f * at(res), h = 1.0f / (1.0f + g * (g + q));
        const float level = at(volume), volTo = powered ? level * level * 2.4f : 0.0f;
        const std::uint32_t written = view ? view->written.load(std::memory_order_relaxed) : 0;
        for (unsigned int i = 0; i < n; ++i) {
            if (open) amp = std::min(1.0f, amp + up);
            else amp *= down;
            volNow += (volTo - volNow) * 0.001f;
            const bool charged = charging <= 0 || --charging <= 0;
            for (std::size_t c = 0; c < 2; ++c) {
                float x = c ? r[i] : l[i];
                dcOut[c] = (charged ? x - dcIn[c] : 0.0f) + keep * dcOut[c], dcIn[c] = x;   // a pin is never below the ground: the capacitor to the jack
                rcAt[c] += (dcOut[c] - rcAt[c]) * one1;
                x = rcAt[c];
                if (gain > 1.01f) x = 0.5f * soviet::softTanh(2.0f * x * gain);
                if (kind > 0) {
                    const float high = (x - (g + q) * s1[c] - s2[c]) * h, band = g * high + s1[c], low = g * band + s2[c];
                    s1[c] = soviet::softTanh(g * high + band), s2[c] = g * band + low;
                    x = kind == 1 ? low : kind == 2 ? band : high;
                }
                const float y = x * amp;
                if (view) (c ? view->right : view->left)[(written + i) % View::size].store(static_cast<std::int8_t>(std::clamp(y * 200.0f, -127.0f, 127.0f)), std::memory_order_relaxed);
                const float z = soviet::softTanh(y * volNow);
                peaks[c] = std::max(peaks[c], std::fabs(z));
                (c ? right : left)[start + i] = z;
            }
        }
        if (view) view->written.store(written + n, std::memory_order_release);
        lamps[lMhz].store(static_cast<float>(hz * 1e-6), std::memory_order_relaxed);
    }
    show();
    gateLed.store(heldCount > 0, std::memory_order_relaxed);
    const float fall = std::exp(-static_cast<float>(frames) / (0.10f * outRate));
    lamps[lLeft].store(std::max(peaks[0], light(lLeft) * fall), std::memory_order_relaxed);
    lamps[lRight].store(std::max(peaks[1], light(lRight) * fall), std::memory_order_relaxed);
    lamps[lJack].store(static_cast<float>(wired), std::memory_order_relaxed);
    lamps[lResets].store(static_cast<float>(chip.resets), std::memory_order_relaxed);
    seq.end();
    return true;
}
