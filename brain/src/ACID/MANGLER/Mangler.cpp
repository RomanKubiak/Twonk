#include "Mangler.hpp"

extern "C" {
#include "pico/src/bytebeat.h"
#include "pico/src/dsp.h"
#include "pico/src/fx.h"
#include "pico/src/osc.h"
#include "pico/src/pitch.h"
#include "pico/src/stereo.h"
}

#include <algorithm>
#include <cstdio>
#include <cstring>

/// @file Mangler.cpp
/// @brief The MANGLER's controls, presets and sound (Mangler.hpp).

namespace {
constexpr int rateList[Mangler::rates] = {8000, 11025, 16000, 22050, 32000, 44100, 48000};
constexpr float ratios[] = {1, 1.5f, 2, 3, 4, 6, 8, 12, 20, 100}, attacks[] = {0.1f, 0.3f, 1, 3, 10, 30, 100};
constexpr float releases[] = {10, 30, 60, 100, 150, 250, 400, 800}, decimals[] = {1, 1.5f, 2, 3, 4, 6, 8, 12, 16, 24, 32};
template <class T, std::size_t n> constexpr int countOf(const T (&)[n]) { return static_cast<int>(n); }
template <std::size_t n> float pick(const float (&list)[n], float position) { return list[static_cast<std::size_t>(std::clamp(static_cast<int>(position + 0.5f), 0, static_cast<int>(n) - 1))]; }

constexpr int st = 24;   ///< SPEED's and SHIFT's middle
/// Where a knob stands for a frequency.
float cut(float hz) { return std::log(hz / 20.0f) / std::log(1000.0f); }
float wobble(float hz) { return std::log(hz / 0.05f) / std::log(40000.0f); }
float ringAt(float hz) { return std::log(hz) / std::log(5000.0f); }

const Mangler::Spec panelSpecs[Mangler::text] = {
    {"p", "P", 0, 0.5f}, {"q", "Q", 0, 0.5f}, {"rate", "RATE", Mangler::rates, 0.0f}, {"clock", "CLOCK", 3, 0.0f}, {"smooth", "SMOOTH", 2, 0.0f},
    {"speed", "SPEED", 2 * st + 1, st}, {"shift", "PITCH SHIFT", 2 * st + 1, st}, {"snap", "SNAP TO NOTES", 2, 0.0f}, {"looplength", "LOOP LENGTH", 10, 6.0f}, {"quant", "LOOP ON THE BEAT", 2, 1.0f},
    {"sub", "SUB", SUB_COUNT, 0.0f}, {"suboct", "SUB OCTAVES", 2, 0.0f}, {"submix", "SUB MIX", 0, 0.5f},
    {"fm", "FM DEPTH", 0, 0.0f}, {"fmhz", "FM RATE", 0, 0.43f}, {"fmtrack", "FM FOLLOWS", OSC_NTRACK, 0.0f},
    {"shape", "SHAPER", SHAPE_COUNT, 0.0f}, {"drive", "DRIVE", 0, 0.1667f}, {"filter", "FILTER", FILT_COUNT, 0.0f}, {"cutoff", "CUTOFF", 0, 0.5663f}, {"res", "RESONANCE", 0, 0.3f},
    {"track", "CUTOFF FOLLOWS", 17, 0.0f}, {"envto", "ENVELOPE TO CUTOFF", 0, 0.0f}, {"envdecay", "ENVELOPE DECAY", 0, 0.45f},
    {"ring", "RING MOD", 0, 0.0f}, {"ringhz", "RING RATE", 0, 0.633f}, {"ringtrack", "RING FOLLOWS", OSC_NTRACK, 0.0f},
    {"comp", "COMPRESSOR", 2, 0.0f}, {"threshold", "THRESHOLD", 0, 0.625f}, {"ratio", "RATIO", countOf(ratios), 4.0f}, {"attackms", "COMPRESSOR ATTACK", countOf(attacks), 3.0f}, {"releasems", "COMPRESSOR RELEASE", countOf(releases), 4.0f}, {"makeup", "MAKEUP", 0, 0.25f},
    {"decimate", "DECIMATE", countOf(decimals), 0.0f}, {"bits", "BITS", 8, 7.0f},
    {"width", "WIDTH", 0, 0.5f}, {"haas", "RIGHT LATER", 0, 0.0f}, {"pan", "PAN", 0, 0.5f},
    {"attack", "ATTACK", 0, 0.1f}, {"release", "RELEASE", 0, 0.2f}, {"glide", "GLIDE", 0, 0.0f}, {"octave", "OCTAVE", 5, 2.0f}, {"keysas", "KEYS", 2, 0.0f}, {"restart", "T STARTS OVER", 3, 1.0f},
};
constexpr const char* firstFormula = "t*(t>>10&42)";

/// What the sequencer's pages can go to past OFF and PITCH: the sound's knobs.
const std::vector<int>& destKnobs()
{
    static const std::vector<int> list = [] {
        std::vector<int> d;
        for (int c = 0; c <= Mangler::volume; ++c)
            if (Mangler::spec(c).positions == 0) d.push_back(c);
        return d;
    }();
    return list;
}
}  // namespace

// --- the controls --------------------------------------------------------------------------------------------
int Mangler::sqDestCount() { return 2 + static_cast<int>(destKnobs().size()); }
int Mangler::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    return destKnobs()[static_cast<std::size_t>(std::min(d - 2, static_cast<int>(destKnobs().size()) - 1))];
}

const Mangler::Spec& Mangler::spec(int c)
{
    struct Panel {
        std::array<Spec, sqKnobs> specs{};
        std::array<std::string, textControls> keys, names;
        Panel()
        {
            for (int k = 0; k < text; ++k) specs[static_cast<std::size_t>(k)] = panelSpecs[k];
            const auto first = packed(firstFormula);
            for (int k = 0; k < textControls; ++k) {
                const std::size_t i = static_cast<std::size_t>(k);
                keys[i] = "text" + std::to_string(k + 1);
                names[i] = "FORMULA " + std::to_string(k * 3 + 1) + "-" + std::to_string(k * 3 + 3);
                specs[static_cast<std::size_t>(text + k)] = {keys[i].c_str(), names[i].c_str(), 1 << 18, first[i]};
            }
            specs[volume] = {"volume", "VOLUME", 0, 0.7f};
            specs[loop] = {"loop", "LOOP", 2, 0.0f};
        }
    };
    static const Panel panel;
    if (c < sqKnobs) return panel.specs[static_cast<std::size_t>(std::max(c, 0))];
    struct Sequencer {
        std::array<Spec, StepSeq::count> specs{};
        std::array<std::string, StepSeq::count> keys, names;
        Sequencer()
        {
            const auto place = [](int control) { return static_cast<float>(std::find(destKnobs().begin(), destKnobs().end(), control) - destKnobs().begin() + 2); };
            const float destDef[StepSeq::pages] = {1.0f, place(p), place(cutoff)};
            const float amountDef[StepSeq::pages] = {1.0f, 0.75f, 0.7f};
            for (int o = 0; o < StepSeq::count; ++o) {
                const std::size_t i = static_cast<std::size_t>(o);
                int positions = 0;
                float def = 0.0f;
                StepSeq::describe(o, keys[i], names[i], positions, def, sqDestCount(), destDef, amountDef);
                specs[i] = {keys[i].c_str(), names[i].c_str(), positions, def};
            }
        }
    };
    static const Sequencer sequencer;
    return sequencer.specs[static_cast<std::size_t>(std::min(c, controlCount - 1) - sqKnobs)];
}

const char* Mangler::positionName(int c, int at)
{
    if (c >= sqDest && c < sqDest + StepSeq::pages) {
        const int d = sqDestControl(at);
        return d == -1 ? "OFF" : d == -2 ? "PITCH" : spec(d).name;
    }
    if (c >= sqKnobs) return StepSeq::positionName(c - sqKnobs, at);
    if (c >= text && c < volume) return "-";
    const auto of = [at](const auto& list) { return list[static_cast<std::size_t>(std::clamp(at, 0, countOf(list) - 1))]; };
    static constexpr const char* rateNames[] = {"8 KHZ", "11 KHZ", "16 KHZ", "22 KHZ", "32 KHZ", "44 KHZ", "48 KHZ"};
    static constexpr const char* clocks[] = {"AS IS", "IN TUNE", "TEMPO"};
    static constexpr const char* lengths[] = {"256", "512", "1K", "2K", "4K", "8K", "16K", "32K", "64K", "128K"};
    static constexpr const char* subs[] = {"OFF", "FORMULA", "SQUARE", "SHIFT"};
    static constexpr const char* shapes[] = {"OFF", "CLIP", "SOFT", "FUZZ", "FOLD", "TRIFOLD", "CHEBY"};
    static constexpr const char* filters[] = {"OFF", "LP", "HP", "BP", "NOTCH"};
    static constexpr const char* follows[] = {"OFF", "X1/4", "X1/2", "X1", "X1.5", "X2", "X3", "X4"};
    static constexpr const char* times[] = {"OFF", "X1", "X2", "X3", "X4", "X5", "X6", "X7", "X8", "X9", "X10", "X11", "X12", "X13", "X14", "X15", "X16"};
    static constexpr const char* ratioNames[] = {"1:1", "1.5:1", "2:1", "3:1", "4:1", "6:1", "8:1", "12:1", "20:1", "LIMIT"};
    static constexpr const char* attackNames[] = {"0.1 MS", "0.3 MS", "1 MS", "3 MS", "10 MS", "30 MS", "100 MS"};
    static constexpr const char* releaseNames[] = {"10 MS", "30 MS", "60 MS", "100 MS", "150 MS", "250 MS", "400 MS", "800 MS"};
    static constexpr const char* decimalNames[] = {"OFF", "/1.5", "/2", "/3", "/4", "/6", "/8", "/12", "/16", "/24", "/32"};
    static constexpr const char* bitNames[] = {"1 BIT", "2 BITS", "3 BITS", "4 BITS", "5 BITS", "6 BITS", "7 BITS", "8 BITS"};
    static constexpr const char* octaves[] = {"-2", "-1", "0", "+1", "+2"};
    static constexpr const char* again[] = {"NEVER", "1ST KEY", "ANY KEY"};
    static constexpr const char* semitones[] = {"-24", "-23", "-22", "-21", "-20", "-19", "-18", "-17", "-16", "-15", "-14", "-13", "-12", "-11", "-10", "-9", "-8", "-7", "-6", "-5", "-4", "-3", "-2", "-1", "0",
                                                "+1", "+2", "+3", "+4", "+5", "+6", "+7", "+8", "+9", "+10", "+11", "+12", "+13", "+14", "+15", "+16", "+17", "+18", "+19", "+20", "+21", "+22", "+23", "+24"};
    switch (c) {
    case rate: return of(rateNames);
    case clock: return of(clocks);
    case speed:
    case shift: return of(semitones);
    case loopLength: return of(lengths);
    case sub: return of(subs);
    case subOct: return at ? "2 DOWN" : "1 DOWN";
    case fmTrack:
    case ringTrack: return of(follows);
    case shape: return of(shapes);
    case filter: return of(filters);
    case track: return of(times);
    case ratio: return of(ratioNames);
    case attackMs: return of(attackNames);
    case releaseMs: return of(releaseNames);
    case decimate: return of(decimalNames);
    case bits: return of(bitNames);
    case octave: return of(octaves);
    case keysAs: return at ? "GATE" : "DRONE";
    case restart: return of(again);
    default: return at ? "ON" : "OFF";
    }
}

std::string Mangler::valueText(int c, float k)
{
    char s[24];
    const auto say = [&s](const char* how, float v) { std::snprintf(s, sizeof s, how, static_cast<double>(v)); return std::string(s); };
    const auto time = [&say](float seconds) { return seconds < 0.0995f ? say("%.0f MS", seconds * 1000.0f) : say("%.2f S", seconds); };
    const auto cycles = [&say](float f) { return f < 10.0f ? say("%.2f HZ", f) : f < 1000.0f ? say("%.0f HZ", f) : say("%.1f KHZ", f / 1000.0f); };
    if (spec(c).positions > 0) return positionName(c, static_cast<int>(k + 0.5f));
    switch (c) {
    case p:
    case q: return std::to_string(byte(k));
    case fmHz: return cycles(logHz(k, 0.05f, 2000.0f));
    case cutoff: return cycles(cutoffHz(k));
    case ringHz: return cycles(logHz(k, 1.0f, 5000.0f));
    case drive: return say("X%.1f", driveOf(k));
    case res: return say("%.0f %%", k * 95.0f);
    case threshold: return say("%.0f DB", -48.0f * (1.0f - k));
    case makeup: return say("+%.0f DB", 24.0f * k);
    case width: return say("%.0f %%", 200.0f * k);
    case haas: return say("%.0f MS", 30.0f * k);
    case pan: return std::fabs(k - 0.5f) < 0.005f ? "MIDDLE" : say(k < 0.5f ? "L %.0f" : "R %.0f", std::fabs(k - 0.5f) * 200.0f);
    case attack: return time(attackSeconds(k));
    case release: return time(releaseSeconds(k));
    case envDecay: return time(decaySeconds(k));
    case glide: return k <= 0.005f ? "OFF" : time(glideSeconds(k));
    default: return say("%.0f %%", 100.0f * k);
    }
}

// --- the formula ---------------------------------------------------------------------------------------------
std::array<float, Mangler::textControls> Mangler::packed(std::string_view formula)
{
    std::array<int, textControls> v{};
    int n = 0;
    for (const char c : formula) {
        const std::size_t l = letters.find(c);
        if (l == std::string_view::npos || n == longest) continue;
        v[static_cast<std::size_t>(n / 3)] |= (static_cast<int>(l) + 1) << (6 * (n % 3));
        ++n;
    }
    std::array<float, textControls> out{};
    for (std::size_t k = 0; k < out.size(); ++k) out[k] = static_cast<float>(v[k]);
    return out;
}

void Mangler::setFormula(std::string_view formula)
{
    const auto v = packed(formula);
    for (int k = 0; k < textControls; ++k) set(text + k, v[static_cast<std::size_t>(k)]);
}

int Mangler::wrong(const std::string& formula, std::string& why)
{
    bb_prog prog;
    const char* err = nullptr;
    const int at = bb_parse(formula.c_str(), &prog, &err);
    why = at && err ? err : "";
    return at;
}

std::vector<std::uint8_t> Mangler::drawn(const std::string& formula, int pNow, int qNow, int c, std::uint32_t from, std::uint32_t step, int count)
{
    bb_prog prog;
    if (bb_parse(formula.c_str(), &prog, nullptr)) return {};
    std::vector<std::uint8_t> out(static_cast<std::size_t>(count));
    const bb_vars v{static_cast<std::uint32_t>(pNow), static_cast<std::uint32_t>(qNow), static_cast<std::uint32_t>(c)};
    for (std::uint8_t& b : out) b = bb_eval(&prog, from, &v), from += step;
    return out;
}

int Mangler::rateHz(int position) { return rateList[std::clamp(position, 0, rates - 1)]; }

double Mangler::pace(int clock, double hz, double beatsPerSecond)
{
    double by = 1.0;
    if (clock == tuned) by = 261.625565 * 256.0 / hz;        // t & 255 is a C
    else if (clock == tempo && beatsPerSecond > 0.0) by = beatsPerSecond * 4096.0 / hz;
    return by * std::exp2(-std::round(std::log2(by)));       // the nearest octave of it
}

// --- presets -------------------------------------------------------------------------------------------------
const std::vector<Mangler::Preset>& Mangler::presets()
{
    static const std::vector<Preset> list = [] {
        std::vector<Preset> all;
        const auto sound = [&all](const char* name, const char* formula, std::vector<std::pair<int, float>> values) {
            const auto v = packed(formula);
            for (int k = 0; k < textControls; ++k) values.push_back({text + k, v[static_cast<std::size_t>(k)]});
            all.push_back({name, std::move(values)});
        };
        // the limb's own, as they come
        sound("42 MELODY", firstFormula, {});
        sound("CROWD", "t*(t>>5|t>>8)", {});
        sound("SIERPINSKI", "t&t>>8", {});
        sound("BASS", "t*3&t>>9", {{filter, FILT_HP}, {cutoff, cut(25)}, {res, 0.0f}, {comp, 1}, {threshold, 1.0f}, {ratio, 2}, {makeup, 0.45f}});
        sound("VIZNUT", "t*(((t>>12)|(t>>8))&(63&(t>>4)))", {});
        sound("TEJEEZ", "(t*(t>>5|t>>8))>>(t>>16)", {});
        sound("STEPHTH", "(t*9&t>>4|t*5&t>>7|t*3&t/1024)-1", {});
        sound("POT SHIFT", "(t>>p%16)*t", {{p, 9.0f / 255}});
        sound("POT MELODY", "t*((t>>12|t>>8)&p&t>>4)", {{p, 63.0f / 255}});
        // tunes that play themselves, in time
        sound("RAIN ON TIN", "t*(t>>11&t>>8&123&t>>3)", {{clock, tempo}, {haas, 0.4f}, {filter, FILT_LP}, {cutoff, cut(3200)}});
        sound("LONG STAIRS", "(t*5&t>>7)|(t*3&t>>10)", {{clock, tempo}, {width, 0.5f}, {haas, 0.25f}});
        sound("NUMBER STATION", "(t|(t>>9|t>>7))*t&(t>>11|t>>9)", {{clock, tempo}, {filter, FILT_BP}, {cutoff, cut(1400)}, {res, 0.5f}, {makeup, 0.7f}, {comp, 1}});
        sound("LEFT AND RIGHT", "t*(t>>(10+c)&42)", {{clock, tempo}, {width, 0.65f}});
        sound("PRIMES AT WORK", "t*((t>>9|t>>13)&15)&129", {{clock, tempo}, {shape, SHAPE_SOFT}, {drive, 0.35f}, {filter, FILT_LP}, {cutoff, cut(2500)}, {res, 0.4f}});
        sound("TWO TAPES", "(t>>6|t|t>>(t>>16))*10+((t>>11)&7)", {{clock, tempo}, {haas, 0.5f}});
        sound("FLOPPY TECHNO", "(t*(t>>12&7)&128)|(t<<1&t>>6&63)", {{clock, tempo}, {shape, SHAPE_CLIP}, {drive, 0.3f}, {filter, FILT_LP}, {cutoff, cut(1800)}, {res, 0.5f}, {comp, 1}, {threshold, 0.5f}, {makeup, 0.5f}});
        sound("SUB MACHINE", "t*(t>>10&42)", {{clock, tempo}, {sub, SUB_FORMULA}, {subOct, 1}, {subMix, 0.7f}, {filter, FILT_LP}, {cutoff, cut(900)}, {res, 0.45f}});
        sound("CRUMBLING", "t*(t>>8&t>>(p>>5))", {{clock, tempo}, {p, 0.6f}, {decimate, 3}, {bits, 3}, {shape, SHAPE_FUZZ}, {drive, 0.3f}});
        sound("SHIFT WORK", "t*(t>>9&10|t>>12&5)", {{clock, tempo}, {shift, st + 7}, {haas, 0.3f}, {filter, FILT_LP}, {cutoff, cut(4000)}});
        // for the keys: in tune
        const auto keyed = [](std::vector<std::pair<int, float>> v) {
            v.insert(v.end(), {{clock, tuned}, {keysAs, 1}, {rate, 4}, {smooth, 1}});
            return v;
        };
        sound("ACID SAW", "t", keyed({{filter, FILT_LP}, {cutoff, cut(260)}, {res, 0.86f}, {envTo, 0.55f}, {envDecay, 0.42f}, {shape, SHAPE_SOFT}, {drive, 0.3f}, {glide, 0.35f}, {attack, 0.0f}}));
        sound("ACID PULSE", "((t&255)>p)*255", keyed({{p, 0.5f}, {filter, FILT_LP}, {cutoff, cut(220)}, {res, 0.9f}, {envTo, 0.6f}, {envDecay, 0.35f}, {glide, 0.3f}, {attack, 0.0f}}));
        sound("PULSE OF P", "((t&255)>p)*255", keyed({{p, 0.3f}, {filter, FILT_LP}, {cutoff, cut(5000)}}));
        sound("FAT SAWS", "((t*(256+c)>>8&255)+(t*(253-c)>>8&255)+(t*(259+c*2)>>8&255))/3", keyed({{width, 0.8f}, {filter, FILT_LP}, {cutoff, cut(3000)}, {release, 0.5f}}));
        sound("XOR BELL", "t^t*3^t*q/16", keyed({{q, 0.32f}, {filter, FILT_LP}, {cutoff, cut(1500)}, {envTo, 0.35f}, {envDecay, 0.55f}, {release, 0.6f}}));
        sound("BIT ORGAN", "(t&128)+(t*2&64)+(t*3&32)+(t*8&31)", keyed({{width, 0.5f}, {haas, 0.3f}}));
        sound("METAL LEAD", "t*2&t>>4*c|t", keyed({{ring, 0.45f}, {ringTrack, 4}, {shape, SHAPE_FOLD}, {drive, 0.25f}, {filter, FILT_LP}, {cutoff, cut(2500)}, {envTo, 0.3f}, {glide, 0.3f}}));
        sound("RAZOR BASS", "t&127|(t*129>>7&128)", keyed({{octave, 1}, {shape, SHAPE_TRIFOLD}, {drive, 0.28f}, {filter, FILT_LP}, {cutoff, cut(500)}, {res, 0.6f}, {envTo, 0.4f}, {envDecay, 0.3f}, {attack, 0.0f}}));
        sound("FM SCREAM", "t", keyed({{fm, 0.7f}, {fmTrack, 5}, {shape, SHAPE_CHEBY}, {drive, 0.2f}, {filter, FILT_LP}, {cutoff, cut(2200)}, {res, 0.5f}, {envTo, 0.3f}}));
        sound("ARPEGGIO CHIP", "t*(4+(t>>11&1)+(t>>12&1)*2)/4&128", keyed({{restart, 2}, {filter, FILT_LP}, {cutoff, cut(6000)}}));
        // noises
        sound("DIAL-UP", "t*(t^t+(t>>15|1)^(t-1280^t)>>10)", {{filter, FILT_BP}, {cutoff, cut(1900)}, {res, 0.3f}, {comp, 1}, {makeup, 0.4f}});
        sound("ENGINE ROOM", "(t*t>>p%8+6)|t>>5", {{p, 0.02f}, {speed, st - 12}, {filter, FILT_LP}, {cutoff, cut(700)}, {res, 0.6f}, {fm, 0.3f}, {fmHz, wobble(0.3f)}, {haas, 0.6f}});
        sound("RADIO TEETH", "t*(t>>9|t>>13)&q", {{q, 0.6f}, {ring, 0.8f}, {ringHz, ringAt(700)}, {filter, FILT_HP}, {cutoff, cut(500)}, {comp, 1}, {makeup, 0.5f}});
        sound("ONE BIT WAR", "t*(t>>10&42)", {{clock, tempo}, {bits, 0}, {filter, FILT_LP}, {cutoff, cut(2600)}, {width, 0.5f}, {haas, 0.2f}});
        return all;
    }();
    return list;
}

// --- the sound -----------------------------------------------------------------------------------------------
struct Mangler::Engine {
    static constexpr int most = 96;              ///< its samples at once
    static constexpr std::uint32_t loopSize = 1u << 17;
    std::array<std::vector<std::uint8_t>, 2> memory;
    std::array<fx_state, 2> fx{};
    std::array<dsp_state, 2> dsp{};
    stereo_state stereo{};
    bb_prog prog{};
    int hz = 0;
    int size = 16, at = 0, sincePitch = 0;       ///< samples rendered, the one that is next
    bool looping = false;
    std::array<std::uint32_t, most> frames{};    ///< left high, right low
};

Mangler::Mangler() : engine(std::make_unique<Engine>())
{
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
    for (auto& m : engine->memory) m.resize(Engine::loopSize);
}
Mangler::~Mangler() = default;

void Mangler::prepare(unsigned int sampleRate)
{
    outRate = static_cast<float>(sampleRate ? sampleRate : 48000u);
    Engine& e = *engine;
    for (std::size_t c = 0; c < 2; ++c) {
        fx_init(&e.fx[c], e.memory[c].data(), Engine::loopSize, 8000);
        dsp_init(&e.dsp[c], 8000, 13);
    }
    stereo_init(&e.stereo, 8000);
    e.hz = 8000, e.at = e.size = 16, e.looping = false, e.sincePitch = 0;
    e.prog.n = 0;
    playing.fill(-1.0f), heard.fill(-1.0f);
    for (auto& l : lamps) l.store(0.0f);
    heldCount = 0, gate = started = false;
    pitch = target = amp = env = volNow = quiet = 0.0f;
    phase = 1.0;
    now = before = dcIn = dcOut = {};
}

void Mangler::listen()
{
    bool stands = true, other = false;
    for (std::size_t k = 0; k < heard.size(); ++k) {
        const float v = get(text + static_cast<int>(k));
        stands = stands && v == heard[k];
        heard[k] = v;
        other = other || v != playing[k];
    }
    if (!other || (!stands && engine->prog.n > 0)) return;   // half of it may be the next one's
    char s[longest + 1];
    int n = 0;
    for (std::size_t k = 0; k < heard.size(); ++k) {
        const int v = static_cast<int>(heard[k] + 0.5f);
        int l = 0;
        for (int i = 0; i < 3 && (l = v >> (6 * i) & 63) > 0 && l <= static_cast<int>(letters.size()); ++i) s[n++] = letters[static_cast<std::size_t>(l - 1)];
        if (l == 0 || l > static_cast<int>(letters.size())) break;
    }
    s[n] = 0;
    bb_prog next;
    playing = heard;
    if (bb_parse(s, &next, nullptr) == 0) engine->prog = next;
}

void Mangler::block()
{
    Engine& e = *engine;
    const auto at = [this](int c) { return std::clamp(get(c) + modOff[static_cast<std::size_t>(c)], 0.0f, 1.0f); };
    const auto sw = [this](int c) { return static_cast<int>(this->get(c) + 0.5f); };
    const int hz = rateHz(sw(rate));
    if (hz != e.hz) {
        e.hz = hz;
        for (std::size_t c = 0; c < 2; ++c) fx_set_fs(&e.fx[c], static_cast<std::uint32_t>(hz)), dsp_set_fs(&e.dsp[c], static_cast<std::uint32_t>(hz));
        stereo_set_fs(&e.stereo, static_cast<std::uint32_t>(hz));
    }
    e.size = std::clamp(hz / 500, 16, Engine::most);
    const float seconds = static_cast<float>(e.size) / static_cast<float>(hz);

    fx_params f;
    fx_default_params(&f);
    f.loop_len = 256u << std::clamp(sw(loopLength), 0, 9);
    f.loop_quant = sw(quant) == 1;
    f.shift_st = static_cast<std::int8_t>(std::clamp(sw(shift) - st, -st, st));
    f.snap = sw(snap) == 1;
    f.sub_type = static_cast<std::uint8_t>(std::clamp(sw(sub), 0, static_cast<int>(SUB_COUNT) - 1));
    f.sub_oct = static_cast<std::uint8_t>(sw(subOct) + 1);
    f.sub_mix = static_cast<std::uint8_t>(byte(at(subMix)));
    f.fm_depth = static_cast<std::uint8_t>(std::lround(at(fm) * 100.0f));
    f.fm_hz = logHz(at(fmHz), 0.05f, 2000.0f);
    f.fm_track = static_cast<std::uint8_t>(std::clamp(sw(fmTrack), 0, OSC_NTRACK - 1));
    f.fm_os = 4;
    dsp_params d;
    dsp_default_params(&d);
    d.shape = static_cast<std::uint8_t>(std::clamp(sw(shape), 0, static_cast<int>(SHAPE_COUNT) - 1));
    d.drive = std::exp2(std::round(std::log2(driveOf(at(drive))) * 24.0f) / 24.0f);   // a new curve only when it is heard
    d.shape_os = 4;
    d.filt = static_cast<std::uint8_t>(std::clamp(sw(filter), 0, static_cast<int>(FILT_COUNT) - 1));
    d.cutoff_hz = std::min(20000.0f, cutoffHz(at(cutoff)) * std::exp2(8.0f * at(envTo) * env));
    d.res = 0.95f * at(res);
    d.filt_track = static_cast<std::uint8_t>(std::clamp(sw(track), 0, 16));
    d.ring_mix = static_cast<std::uint8_t>(byte(at(ring)));
    d.ring_hz = logHz(at(ringHz), 1.0f, 5000.0f);
    d.ring_track = static_cast<std::uint8_t>(std::clamp(sw(ringTrack), 0, OSC_NTRACK - 1));
    d.ring_os = 2;
    d.comp = sw(comp) == 1;
    d.comp_thr_db = -48.0f * (1.0f - at(threshold));
    d.comp_ratio = pick(ratios, get(ratio));
    d.comp_att_ms = pick(attacks, get(attackMs));
    d.comp_rel_ms = pick(releases, get(releaseMs));
    d.comp_makeup_db = 24.0f * at(makeup);
    d.decim_q8 = static_cast<std::uint16_t>(std::lround(pick(decimals, get(decimate)) * 256.0f));
    d.bits = static_cast<std::uint8_t>(std::clamp(sw(bits) + 1, 1, 8));
    stereo_params s;
    s.width = static_cast<std::uint8_t>(std::lround(200.0f * at(width)));
    s.haas_ms = 30.0f * at(haas);
    s.pan = static_cast<std::int8_t>(std::lround(200.0f * at(pan) - 100.0f));
    s.vol = 100;
    stereo_set_params(&e.stereo, &s);

    const bool wanted = sw(loop) == 1;
    const double semis = static_cast<double>(pitch) + sw(speed) - st + 12.0 * (sw(octave) - 2) + 2.0 * static_cast<double>(midiBend.load(std::memory_order_relaxed));
    const double fast = std::clamp(pace(sw(clock), hz, perFrame * static_cast<double>(outRate)) * std::exp2(semis / 12.0), 1.0 / 4096, 256.0);
    std::uint8_t eight[2][Engine::most];
    std::uint16_t thirteen[2][Engine::most];
    std::int16_t sixteen[2][Engine::most];
    for (std::size_t c = 0; c < 2; ++c) {
        fx_state& x = e.fx[c];
        if (wanted != e.looping) fx_loop(&x, wanted);
        fx_set_params(&x, &f);
        const bb_vars v{static_cast<std::uint32_t>(byte(at(p))), static_cast<std::uint32_t>(byte(at(q))), static_cast<std::uint32_t>(c)};
        if (e.prog.n > 0) {
            fx_render(&x, &e.prog, &v, eight[c], 0);   // takes the settings in; its speed is in whole semitones: ours is finer
            x.speed_q16 = static_cast<std::uint32_t>(fast * 65536.0);
            fx_render(&x, &e.prog, &v, eight[c], e.size);
        } else std::memset(eight[c], 128, sizeof eight[c]);
        dsp_set_params(&e.dsp[c], &d);
        dsp_set_pitch(&e.dsp[c], e.fx[0].conf >= FX_LOCK ? e.fx[0].hz : 0.0f, e.fx[0].conf);   // the left one's, for both
        dsp_process(&e.dsp[c], eight[c], thirteen[c], e.size);
        for (int i = 0; i < e.size; ++i) sixteen[c][i] = static_cast<std::int16_t>((static_cast<int>(thirteen[c][i]) - 4096) * 8);
    }
    e.looping = wanted;
    stereo_process(&e.stereo, sixteen[0], sixteen[1], e.frames.data(), e.size);
    env *= std::exp(-seconds / (0.4343f * decaySeconds(at(envDecay))));

    if ((e.sincePitch += e.size) >= hz / 25) {   // what note it is, 25 times a second
        e.sincePitch = 0;
        const fx_state& l = e.fx[0];
        std::uint8_t x[PITCH_NEED];
        for (std::uint32_t i = 0; i < PITCH_NEED; ++i) x[i] = l.an_ring[(l.an_w - PITCH_NEED + i) & (FX_AN_RING - 1)];
        const float fa = static_cast<float>(hz) / static_cast<float>(l.an_div);
        float period = 0.0f, conf = 0.0f;
        const bool ok = pitch_yin(x, static_cast<int>(fa / 1000.0f), std::min(static_cast<int>(fa / 40.0f), PITCH_TAU_MAX), &period, &conf);
        for (fx_state& s2 : e.fx) fx_set_pitch(&s2, ok ? period * static_cast<float>(l.an_div) : 0.0f, ok ? conf : 0.0f);
        lamps[lHz].store(ok && conf >= FX_LOCK ? fa / period : 0.0f, std::memory_order_relaxed);
    }
    lamps[lLooping].store(e.fx[0].looping ? 2.0f : e.fx[0].capture_pending ? 1.0f : 0.0f, std::memory_order_relaxed);
    lamps[lLoopAt].store(static_cast<float>(e.fx[0].loop_pos) / 255.0f, std::memory_order_relaxed);
    if (view) {
        const std::uint32_t w = view->written.load(std::memory_order_relaxed);
        for (int i = 0; i < e.size; ++i) {
            const std::uint32_t both = e.frames[static_cast<std::size_t>(i)];
            const std::size_t k = (w + static_cast<std::uint32_t>(i)) % View::size;
            view->left[k].store(static_cast<std::int8_t>(static_cast<std::int16_t>(both >> 16) >> 8), std::memory_order_relaxed);
            view->right[k].store(static_cast<std::int8_t>(static_cast<std::int16_t>(both & 0xffff) >> 8), std::memory_order_relaxed);
        }
        view->written.store(w + static_cast<std::uint32_t>(e.size), std::memory_order_release);
        view->t.store(static_cast<std::uint32_t>(e.fx[0].t_fp >> 16), std::memory_order_relaxed);
    }
    e.at = 0;
}

bool Mangler::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    const auto sw = [this](int c) { return static_cast<int>(this->get(c) + 0.5f); };
    if (panic.exchange(false, std::memory_order_acq_rel)) heldCount = 0, seq.keysUp();
    keys.peek([this](const soviet::KeyQueue::Event& k) { seq.key(k.on, k.note); });
    seq.begin(&controls[static_cast<std::size_t>(sqKnobs)], outRate);
    const bool driving = powered && seq.driving();
    bool fresh = false, first = false;
    soviet::KeyQueue::Event e;
    while (keys.pop(e)) {
        if (driving) {
            if (e.on) seq.keyShift(std::clamp(static_cast<int>(e.note) - 48, -36, 36));
            continue;
        }
        // the last key struck plays; let go of, the one before it
        int kept = 0;
        for (int k = 0; k < heldCount; ++k)
            if (held[static_cast<std::size_t>(k)] != e.note) held[static_cast<std::size_t>(kept++)] = held[static_cast<std::size_t>(k)];
        first = first || (e.on && kept == 0);
        heldCount = kept;
        if (e.on) {
            if (heldCount == static_cast<int>(held.size())) {
                std::copy(held.begin() + 1, held.end(), held.begin());
                --heldCount;
            }
            held[static_cast<std::size_t>(heldCount++)] = e.note;
            fresh = true;
        }
    }
    if (!powered || driving) heldCount = 0;
    const bool keyed = sw(keysAs) == 1;
    listen();
    const bool rolls = std::exchange(started, false) && sw(clock) == tempo;
    const auto silent = [&] {   // nobody hears it: t stands still
        gateLed.store(false, std::memory_order_relaxed);
        lamps[lLeft].store(0.0f, std::memory_order_relaxed), lamps[lRight].store(0.0f, std::memory_order_relaxed);
    };
    if (amp < 1e-4f && (!powered || (keyed && !driving && heldCount == 0))) {
        for (unsigned int i = 0; i < frames; ++i) seq.sample(i);
        seq.end();
        gate = false, volNow = amp = 0.0f;
        silent();
        return false;
    }

    const auto reset = [this] { for (fx_state& x : engine->fx) fx_reset_t(&x); };
    if (rolls) reset();   // with the bar
    const auto knobs = [&] {
        modOff.fill(0.0f);
        seq.addTo(modOff.data(), destKnobs());
    };
    knobs();
    constexpr unsigned int chunk = 16;
    const double step = static_cast<double>(rateHz(sw(rate))) / static_cast<double>(outRate);
    const bool soft = sw(smooth) == 1;
    const float keep = 1.0f - 6.2831853f * 12.0f / outRate, slide = glideSeconds(get(glide)), up = 1.0f / (attackSeconds(get(attack)) * outRate), down = std::exp(-1.0f / (0.2f * releaseSeconds(get(release)) * outRate));
    std::array<float, 2> peaks{};
    for (unsigned int start = 0; start < frames; start += chunk) {
        const unsigned int n = std::min(chunk, frames - start);
        bool trig = false;
        for (unsigned int i = 0; i < n; ++i) trig = seq.sample(start + i) || trig;
        const bool was = gate;
        bool open, one = false;
        if (driving) {
            open = seq.gate();
            target = seq.semis() - 12.0f;
            one = open && (!was || trig);
            knobs();
        } else {
            open = heldCount > 0 || !keyed;
            if (heldCount > 0) target = static_cast<float>(held[static_cast<std::size_t>(heldCount - 1)] - 60);
            one = std::exchange(first, false);
            trig = std::exchange(fresh, false);
        }
        gate = powered && open;
        if (one || trig) {
            env = 1.0f;
            if (sw(restart) == 2 || (sw(restart) == 1 && one)) reset();
            if (slide <= 0.0f || (one && amp < 0.01f)) pitch = target;
        }
        pitch = slide <= 0.0f ? target : pitch + (target - pitch) * (1.0f - std::exp(-static_cast<float>(n) / (0.3f * slide * outRate)));
        const float level = std::clamp(get(volume) + modOff[volume], 0.0f, 1.0f), volTo = powered ? level * level * 0.9f : 0.0f;
        for (unsigned int i = 0; i < n; ++i) {
            phase += step;
            while (phase >= 1.0) {
                phase -= 1.0;
                if (engine->at >= engine->size) block();
                const std::uint32_t both = engine->frames[static_cast<std::size_t>(engine->at++)];
                before = now;
                now = {static_cast<float>(static_cast<std::int16_t>(both >> 16)) / 32768.0f, static_cast<float>(static_cast<std::int16_t>(both & 0xffff)) / 32768.0f};
            }
            if (gate) amp = std::min(1.0f, amp + up);
            else amp *= down;
            volNow += (volTo - volNow) * 0.001f;
            for (std::size_t c = 0; c < 2; ++c) {
                const float x = soft ? before[c] + (now[c] - before[c]) * static_cast<float>(phase) : now[c];
                dcOut[c] = x - dcIn[c] + keep * dcOut[c];   // a formula's middle is anywhere
                dcIn[c] = x;
                const float y = soviet::softTanh(dcOut[c] * amp * volNow);
                peaks[c] = std::max(peaks[c], std::fabs(y));
                (c ? right : left)[start + i] = y;
            }
        }
    }
    gateLed.store(gate, std::memory_order_relaxed);
    const float fall = std::exp(-static_cast<float>(frames) / (0.10f * outRate));
    lamps[lLeft].store(std::max(peaks[0], light(lLeft) * fall), std::memory_order_relaxed);
    lamps[lRight].store(std::max(peaks[1], light(lRight) * fall), std::memory_order_relaxed);
    lamps[lEnvelope].store(env, std::memory_order_relaxed);
    seq.end();
    return true;
}
