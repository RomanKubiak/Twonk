#include "Vcs3.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>

/// @file Vcs3.cpp
/// @brief The VCS3's controls, presets and circuits (Vcs3.hpp).

using soviet::blep;
using soviet::softTanh;

namespace {
constexpr float pi = 3.14159265f;
constexpr const char* dash = "-";

const Vcs3::Spec panelSpecs[Vcs3::pins] = {
    {"freq1", "OSC 1 FREQUENCY", 0, 0.604442f}, {"shape1", "OSC 1 SHAPE", 0, 0.5f}, {"sine1", "OSC 1 SINE", 0, 0.5f}, {"ramp1", "OSC 1 RAMP", 0, 0.75f},
    {"freq2", "OSC 2 FREQUENCY", 0, 0.529179f}, {"shape2", "OSC 2 SHAPE", 0, 0.4f}, {"square2", "OSC 2 SQUARE", 0, 0.7f}, {"tri2", "OSC 2 TRIANGLE", 0, 0.5f},
    {"freq3", "OSC 3 FREQUENCY", 0, 0.5f}, {"shape3", "OSC 3 SHAPE", 0, 0.5f}, {"square3", "OSC 3 SQUARE", 0, 0.5f}, {"tri3", "OSC 3 TRIANGLE", 0, 0.5f},
    {"colour", "NOISE COLOUR", 0, 0.5f}, {"noise", "NOISE LEVEL", 0, 0.5f}, {"keysin", "INPUT 1: KEYS", 0, 0.5f}, {"touchin", "INPUT 2: TOUCH", 0, 0.5f},
    {"ring", "RING MOD LEVEL", 0, 0.7f}, {"cutoff", "FILTER FREQUENCY", 0, 0.5f}, {"response", "FILTER RESPONSE", 0, 0.35f}, {"filter", "FILTER LEVEL", 0, 0.8f},
    {"attack", "ATTACK", 0, 0.1f}, {"ontime", "ON", 0, 0.1f}, {"decay", "DECAY", 0, 0.6f}, {"off", "OFF", 0, 1.0f},
    {"trapezoid", "TRAPEZOID LEVEL", 0, 0.75f}, {"signal", "ENVELOPE SIGNAL", 0, 0.8f},
    {"mix", "REVERB MIX", 0, 0.3f}, {"reverb", "REVERB LEVEL", 0, 0.7f}, {"tone1", "OUTPUT FILTER 1", 0, 0.5f}, {"tone2", "OUTPUT FILTER 2", 0, 0.5f},
    {"mute1", "MUTE 1", 2, 0.0f}, {"mute2", "MUTE 2", 2, 0.0f},
    {"rangex", "STICK RANGE X", 0, 0.5f}, {"rangey", "STICK RANGE Y", 0, 0.5f}, {"stickx", "STICK X", 0, 0.5f}, {"sticky", "STICK Y", 0, 0.5f},
    {"level1", "OUTPUT 1 LEVEL", 0, 0.7f}, {"pan1", "OUTPUT 1 PAN", 0, 0.35f}, {"pan2", "OUTPUT 2 PAN", 0, 0.65f}, {"level2", "OUTPUT 2 LEVEL", 0, 0.7f},
    {"glide", "GLIDE", 0, 0.0f}, {"octave", "OCTAVE", 5, 2.0f}, {"retrig", "TRIGGER", 2, 1.0f}, {"drift", "DRIFT", 0, 0.2f},
};
const Vcs3::Spec lateSpecs[Vcs3::sqKnobs - Vcs3::volume] = {
    {"volume", "VOLUME", 0, 0.7f}, {"bendto", "WHEEL TO", 2, 0.0f}, {"button", "ATTACK BUTTON", 2, 0.0f}, {"meterto", "METER", 2, 0.0f},
};

/// The board of a preset: "10D 8Iy" is a white pin in row 10 of column D, a yellow one in row 8 of I.
std::array<float, Vcs3::rows * 2> board(const char* text)
{
    std::array<float, Vcs3::rows * 2> b{};
    for (const char* c = text; *c;) {
        int row = 0;
        while (*c >= '0' && *c <= '9') row = row * 10 + (*c++ - '0');
        const int column = *c ? *c++ - 'A' : 0;
        const int pin = *c == 'y' ? Vcs3::yellow : *c == 'g' ? Vcs3::green : Vcs3::white;
        if (*c && *c != ' ') ++c;
        while (*c == ' ') ++c;
        float& half = b[static_cast<std::size_t>((row - 1) * 2 + column / 8)];
        half = Vcs3::withPin(half, column, pin);
    }
    return b;
}
constexpr const char* firstBoard = "1H 2H 3H 8I 8J 8Ny 11Ny 10D 12G 14B 14C";

/// What the sequencer's pages can go to past OFF and PITCH: the sound's knobs.
const std::vector<int>& destKnobs()
{
    static const std::vector<int> list = [] {
        std::vector<int> d;
        for (int c = 0; c <= Vcs3::volume; ++c)
            if (Vcs3::spec(c).positions == 0) d.push_back(c);
        return d;
    }();
    return list;
}
float square(float k) { return k * k; }

/// A wave's corner, rounded (polyBLAMP): what to add at phase @p t past or before one, for a slope that grows by 1 a step.
float corner(float t, float dt)
{
    if (t < dt) { const float x = 1.0f - t / dt; return x * x * x / 6.0f; }
    if (t > 1.0f - dt) { const float x = 1.0f - (1.0f - t) / dt; return x * x * x / 6.0f; }
    return 0.0f;
}
float wrapped(float t) { return t < 0.0f ? t + 1.0f : t; }
/// Oscillators 2 and 3: a pulse of width @p w, -1..1. Its middle moves with the width, as the circuit's does.
float pulse(float p, float dt, float w) { return (p < w ? 1.0f : -1.0f) + blep(p, dt) - blep(wrapped(p - w), dt); }
/// ... and the wave that rises for as long as that is up and falls for the rest: a saw, a triangle, the saw turned round.
/// (The library integrates the pulse through a leak, in which a slow one dies away.)
float slope(float p, float dt, float w)
{
    const float up = 2.0f / w, down = 2.0f / (1.0f - w), y = p < w ? up * p - 1.0f : 1.0f - down * (p - w);
    return y + (up + down) * dt * (corner(p, dt) - corner(wrapped(p - w), dt));
}
}  // namespace

int Vcs3::sqDestCount() { return 2 + static_cast<int>(destKnobs().size()); }
int Vcs3::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    const std::size_t k = static_cast<std::size_t>(d - 2);
    return k < destKnobs().size() ? destKnobs()[k] : -1;
}

const Vcs3::Spec& Vcs3::spec(int c)
{
    struct Panel {
        std::array<Spec, sqKnobs> specs{};
        std::array<std::string, rows * 2> keys, names;
        Panel()
        {
            for (int k = 0; k < pins; ++k) specs[static_cast<std::size_t>(k)] = panelSpecs[k];
            for (int k = volume; k < sqKnobs; ++k) specs[static_cast<std::size_t>(k)] = lateSpecs[k - volume];
            const auto first = board(firstBoard);
            for (int k = 0; k < rows * 2; ++k) {
                const std::size_t i = static_cast<std::size_t>(k);
                keys[i] = "pins" + std::to_string(k / 2 + 1) + (k % 2 ? "i" : "a");
                names[i] = "PINS " + std::to_string(k / 2 + 1) + (k % 2 ? " I-P" : " A-H");
                specs[static_cast<std::size_t>(pins + k)] = {keys[i].c_str(), names[i].c_str(), 65536, first[i]};
            }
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
            const float destDef[StepSeq::pages] = {1.0f, place(cutoff), place(shape2)};
            const float amountDef[StepSeq::pages] = {1.0f, 0.7f, 0.7f};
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

const char* Vcs3::positionName(int c, int p)
{
    if (c >= sqDest && c < sqDest + StepSeq::pages) {
        const int d = sqDestControl(p);
        return d == -1 ? "OFF" : d == -2 ? "PITCH" : spec(d).name;
    }
    if (c >= sqKnobs) return StepSeq::positionName(c - sqKnobs, p);
    if (c >= pins && c < volume) return dash;
    static constexpr const char* octaves[5] = {"-2", "-1", "0", "+1", "+2"};
    switch (c) {
    case octave: return octaves[std::clamp(p, 0, 4)];
    case retrig: return p ? "EACH KEY" : "FIRST KEY";
    case bendTo: return p ? "STICK" : "KEYS";
    case meterTo: return p ? "SIGNAL LEVELS" : "CONTROL VOLTAGES";
    default: return p ? "ON" : "OFF";
    }
}

std::string Vcs3::valueText(int c, float k)
{
    char t[24];
    const auto time = [&t](float s) {
        if (s < 0.0995f) std::snprintf(t, sizeof t, "%.0f MS", static_cast<double>(s * 1000.0f));
        else std::snprintf(t, sizeof t, s < 9.95f ? "%.2f S" : "%.1f S", static_cast<double>(s));
        return std::string(t);
    };
    const auto cycles = [&t](float f) {
        if (f < 10.0f) std::snprintf(t, sizeof t, "%.2f HZ", static_cast<double>(f));
        else if (f < 1000.0f) std::snprintf(t, sizeof t, "%.1f HZ", static_cast<double>(f));
        else std::snprintf(t, sizeof t, "%.2f KHZ", static_cast<double>(f / 1000.0f));
        return std::string(t);
    };
    const auto about = [&t](float x, const char* low, const char* high) {   // a knob with nothing in its middle
        if (std::fabs(x - 0.5f) < 0.005f) return std::string("0");
        std::snprintf(t, sizeof t, "%s %.1f", x < 0.5f ? low : high, static_cast<double>(std::fabs(x - 0.5f) * 20.0f));
        return std::string(t);
    };
    switch (c) {
    case freq1:
    case freq2: return cycles(hz(k));
    case freq3: return cycles(hz3(k));
    case cutoff: return cycles(cutoffHz(k));
    case attack: return time(attackSeconds(k));
    case onTime: return time(onSeconds(k));
    case decay: return time(decaySeconds(k));
    case off: return manual(k) ? "MANUAL" : time(offSeconds(k));
    case glide: return glideSeconds(k) <= 0.0f ? "OFF" : time(glideSeconds(k));
    case trapezoid: return about(k, "-", "+");
    case colour:
    case tone1:
    case tone2: return about(k, "LOW", "HIGH");
    case pan1:
    case pan2: return about(k, "L", "R");
    case keysIn:
        if (std::fabs(k - 0.5f) < 0.002f) return "IN TUNE";
        std::snprintf(t, sizeof t, "X %.2f", static_cast<double>(k * 2.0f));
        return t;
    default: std::snprintf(t, sizeof t, "%.1f", static_cast<double>(k * 10.0f)); return t;   // the panel's 0 to 10
    }
}

const char* Vcs3::rowName(int r)
{
    static constexpr const char* names[rows] = {"OSC 1 SINE", "OSC 1 RAMP", "OSC 2 SQUARE", "OSC 2 TRIANGLE", "OSC 3 SQUARE", "OSC 3 TRIANGLE", "NOISE", "IN 1: KEYS",
                                                "IN 2: TOUCH", "FILTER", "TRAPEZOID", "ENVELOPE", "RING MOD", "REVERB", "STICK X", "STICK Y"};
    return names[std::clamp(r, 0, rows - 1)];
}
const char* Vcs3::columnName(int c)
{
    static constexpr const char* names[columns] = {"METER", "OUTPUT 1", "OUTPUT 2", "ENVELOPE", "RING MOD A", "RING MOD B", "REVERB", "FILTER",
                                                   "OSC 1 FREQ", "OSC 2 FREQ", "OSC 3 FREQ", "DECAY", "REVERB MIX", "FILTER FREQ", "OUT 1 LEVEL", "OUT 2 LEVEL"};
    return names[std::clamp(c, 0, columns - 1)];
}

const std::vector<Vcs3::Preset>& Vcs3::presets()
{
    static const std::vector<Preset> list = [] {
        std::vector<Preset> all;
        const auto sound = [&all](const char* name, const char* holes, std::vector<std::pair<int, float>> values) {
            const auto b = board(holes);
            for (int k = 0; k < rows * 2; ++k) values.emplace_back(pins + k, b[static_cast<std::size_t>(k)]);
            all.push_back({name, std::move(values)});
        };
        constexpr float c2 = 65.406f, c3 = 130.813f, c4 = 261.626f;
        sound("LONDON 1969", firstBoard, {});
        // played on the keys
        sound("RUNNING IN CIRCLES", "1H 3H 6N 8I 8J 10D 12B 12C 7H",
              {{freq1, dial(c3)}, {sine1, 0.0f}, {ramp1, 0.0f}, {freq2, dial(c3)}, {shape2, 0.5f}, {square2, 0.8f}, {freq3, dial3(0.31f)}, {tri3, 0.75f}, {noise, 0.22f}, {cutoff, 0.52f}, {response, 0.62f}, {attack, 0.0f}, {onTime, 0.05f}, {decay, 0.42f}, {level1, 0.58f}, {level2, 0.58f}});
        sound("PUTNEY BASS", "2H 3H 10D 8I 8J 11N 12B 12C",
              {{freq1, dial(c2)}, {ramp1, 0.85f}, {freq2, dial(c2 * 1.004f)}, {shape2, 0.35f}, {square2, 0.8f}, {cutoff, 0.28f}, {response, 0.55f}, {trapezoid, 0.8f}, {attack, 0.0f}, {onTime, 0.0f}, {decay, 0.52f}});
        sound("DIODE SQUELCH", "2H 10D 8I 11N 9N 12B 12C",
              {{freq1, dial(c2)}, {ramp1, 1.0f}, {cutoff, 0.26f}, {response, 0.72f}, {trapezoid, 0.88f}, {touchIn, 0.3f}, {attack, 0.0f}, {onTime, 0.0f}, {decay, 0.44f}, {glide, 0.3f}, {retrig, 0.0f}});
        sound("STRING OF LIGHTS", "2H 4H 10D 8I 8J 8Ny 6Ig 6Jg 12G 14B 14C",
              {{freq1, dial(c4)}, {ramp1, 0.7f}, {freq2, dial(c4 * 1.006f)}, {shape2, 0.0f}, {tri2, 0.75f}, {freq3, dial3(5.2f)}, {tri3, 0.4f}, {cutoff, 0.66f}, {response, 0.2f}, {attack, 0.72f}, {onTime, 0.3f}, {decay, 0.72f}, {mix, 0.45f}, {drift, 0.4f}});
        sound("WHISTLE IN THE DARK", "10D 8N 6Ng 12G 14B 14C",
              {{cutoff, 0.47505f}, {response, 0.85f}, {filter, 0.6f}, {freq3, dial3(5.8f)}, {tri3, 0.45f}, {attack, 0.35f}, {onTime, 0.25f}, {decay, 0.6f}, {mix, 0.5f}, {glide, 0.45f}, {retrig, 0.0f}});
        sound("TIN BELLS", "1E 4F 13D 8I 8J 12G 14B 14C 1Dg",
              {{freq1, dial(c4)}, {sine1, 0.8f}, {freq2, dial(c4 * 3.53f)}, {shape2, 0.5f}, {tri2, 0.8f}, {ring, 0.85f}, {signal, 0.85f}, {reverb, 0.8f}, {attack, 0.0f}, {onTime, 0.0f}, {decay, 0.78f}, {mix, 0.45f}, {level1, 0.9f}, {level2, 0.9f}});
        sound("DIALLED BRASS", "2H 3H 10D 8I 8J 8Ny 11N 12B 12C",
              {{freq1, dial(c3)}, {ramp1, 0.8f}, {freq2, dial(c3 * 1.003f)}, {shape2, 0.5f}, {square2, 0.6f}, {cutoff, 0.36f}, {response, 0.25f}, {trapezoid, 0.82f}, {attack, 0.5f}, {onTime, 0.2f}, {decay, 0.52f}});
        sound("KITCHEN FM", "4Iy 1H 10D 8I 8J 11N 12B 12C",
              {{freq1, dial(c3)}, {sine1, 0.9f}, {freq2, dial(c3 * 1.5f)}, {shape2, 0.5f}, {tri2, 0.7f}, {cutoff, 0.5f}, {response, 0.2f}, {trapezoid, 0.72f}, {attack, 0.0f}, {onTime, 0.0f}, {decay, 0.62f}});
        sound("RADIOPHONIC DOOR", "1E 3F 13H 10D 8I 8J 8N 6J 12G 14B 14C",
              {{freq1, dial(c3)}, {sine1, 0.8f}, {freq2, dial(c3 * 1.41f)}, {square2, 0.7f}, {freq3, dial3(0.16f)}, {tri3, 0.4f}, {cutoff, 0.6f}, {response, 0.5f}, {attack, 0.45f}, {decay, 0.68f}, {mix, 0.6f}});
        sound("HI HAT TRAIN", "7H 10D 12B 12C 5N",
              {{colour, 0.85f}, {noise, 0.8f}, {cutoff, 0.82f}, {response, 0.5f}, {freq3, dial3(6.0f)}, {square3, 0.5f}, {attack, 0.0f}, {onTime, 0.0f}, {decay, 0.36f}});
        // these play by themselves
        sound("WIND OVER BARNES", "7H 10B 10C 6N 7Kg 10G 14C",
              {{colour, 0.35f}, {noise, 0.65f}, {cutoff, 0.54f}, {response, 0.68f}, {filter, 0.7f}, {freq3, dial3(0.11f)}, {tri3, 0.68f}, {mix, 0.6f}});
        sound("SEA AT NIGHT", "7H 10D 12B 11N 12G 14C",
              {{colour, 0.3f}, {noise, 1.0f}, {filter, 1.0f}, {signal, 1.0f}, {level1, 1.0f}, {level2, 1.0f}, {cutoff, 0.6f}, {response, 0.1f}, {trapezoid, 0.66f}, {attack, 1.0f}, {onTime, 0.35f}, {decay, 0.8f}, {off, 0.6f}, {mix, 0.4f}});
        sound("MACHINE THAT GOES PING", "1D 11I 12G 14B 14C",
              {{freq1, dial(880.0f)}, {shape1, 0.5f}, {sine1, 0.8f}, {trapezoid, 0.52f}, {attack, 0.0f}, {onTime, 0.05f}, {decay, 0.6f}, {off, 0.75f}, {mix, 0.45f}});
        sound("TELEPRINTER", "3D 5J 11J 7Jg 12B 12C 12G 14C",
              {{freq2, dial(660.0f)}, {shape2, 0.4f}, {square2, 0.6f}, {freq3, dial3(7.3f)}, {square3, 0.55f}, {trapezoid, 0.62f}, {noise, 0.5f}, {attack, 0.0f}, {onTime, 0.02f}, {decay, 0.24f}, {off, 0.3f}, {mix, 0.3f}});
        sound("DALEK LUNCH", "2H 10E 5F 13D 11I 6I 12B 12C",
              {{freq1, dial(92.0f)}, {ramp1, 0.9f}, {cutoff, 0.6f}, {response, 0.55f}, {freq3, dial3(31.0f)}, {square3, 0.8f}, {tri3, 0.16f}, {ring, 0.9f}, {trapezoid, 0.57f}, {attack, 0.4f}, {onTime, 0.18f}, {decay, 0.45f}, {off, 0.35f}});
        sound("UFO PARKING", "1H 6I 10B 10C 10G 14B 15I 16N",
              {{freq1, dial(420.0f)}, {shape1, 0.3f}, {sine1, 0.8f}, {freq3, dial3(2.1f)}, {tri3, 0.6f}, {cutoff, 0.72f}, {response, 0.3f}, {mix, 0.55f}});
        sound("THREE EQUATIONS", "4J 4K 1J 6I 4I 1B 3C 2G 14C",
              {{freq1, dial(170.0f)}, {sine1, 0.55f}, {ramp1, 0.5f}, {freq2, dial(60.0f)}, {shape2, 0.3f}, {square2, 0.6f}, {tri2, 0.5f}, {freq3, dial3(0.9f)}, {tri3, 0.6f}, {mix, 0.4f}, {level1, 1.0f}, {level2, 0.95f}});
        sound("SPRING EATS ITSELF", "7Dy 12G 14H 10Gy 14B 10C 6N",
              {{noise, 0.6f}, {reverb, 0.9f}, {mix, 0.9f}, {cutoff, 0.58f}, {response, 0.45f}, {filter, 0.75f}, {freq3, dial3(0.23f)}, {tri3, 0.55f}, {attack, 0.0f}, {onTime, 0.0f}, {decay, 0.3f}, {off, 0.7f}, {level1, 0.55f}, {level2, 0.55f}});
        sound("CROSS FADE ON THE THAMES", "1B 4C 6O 11P 1G 4G 14C",
              {{freq1, dial(c3)}, {shape1, 0.35f}, {sine1, 0.7f}, {freq2, dial(c3 * 1.5f)}, {shape2, 0.5f}, {tri2, 0.7f}, {freq3, dial3(0.2f)}, {tri3, 0.85f}, {trapezoid, 0.85f}, {attack, 1.0f}, {onTime, 0.5f}, {decay, 0.75f}, {off, 0.7f}, {level1, 0.35f}, {level2, 0.2f}, {pan1, 0.1f}, {pan2, 0.9f}, {mix, 0.5f}});
        sound("STICK SHIFT", "2H 3H 10B 10C 15I 15J 16N 10G 14B",
              {{freq1, dial(c2)}, {ramp1, 0.7f}, {freq2, dial(c2 * 1.008f)}, {shape2, 0.3f}, {square2, 0.7f}, {level1, 0.58f}, {level2, 0.58f}, {cutoff, 0.5f}, {response, 0.68f}, {rangeX, 0.5f}, {rangeY, 0.8f}, {mix, 0.3f}});
        sound("ALL PINS OUT", "", {});   // the board as it is bought
        return all;
    }();
    return list;
}

// --- the circuits ------------------------------------------------------------------------------------------
Vcs3::Vcs3()
{
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
}

float Vcs3::dice(std::uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(static_cast<std::int32_t>(s)) * (1.0f / 2147483648.0f);
}

void Vcs3::Tone::tune(float k, float rate, float floorHz)
{
    const float low = k < 0.5f ? 150.0f * std::pow(130.0f, 2.0f * k) : 1e6f, high = k > 0.505f ? 12.0f * std::pow(400.0f, 2.0f * k - 1.0f) : floorHz;
    gl = low > 0.45f * rate || k > 0.495f ? 1.0f : 1.0f - std::exp(-2.0f * pi * low / rate);
    gh = high <= 0.0f ? 0.0f : 1.0f - std::exp(-2.0f * pi * high / rate);
}

/// The four capacitors' voltages w (each by twice the diodes' own): the input pair's current u goes in at the first, each pair
/// of diodes carries tanh of what stands across it to the next, and three in a row lead out of the last. The last one's
/// voltage is fed back. With those diodes it whistles at k = 9.8, at 0.973 of the rate r.
float Vcs3::Ladder::run(float in, float hzNow, float k, float dt)
{
    const float r = 2.0f * pi / 0.973f * hzNow * dt;
    const int parts = std::clamp(static_cast<int>(r / 0.35f) + 1, 1, 6);
    const float h = r / static_cast<float>(parts), by = 1.0f / static_cast<float>(parts);
    float x = last;
    const float dx = (in - last) * by;
    last = in;
    for (int n = 0; n < parts; ++n) {
        const auto currents = [k](float now, float a, float b, float c, float d, float (&f)[4]) {
            const float u = softTanh(now - k * d), ab = softTanh(b - a), bc = softTanh(c - b), cd = softTanh(d - c), out = softTanh(d * (1.0f / 3.0f));
            f[0] = u + ab, f[1] = bc - ab, f[2] = cd - bc, f[3] = -out - cd;
        };
        float f[4];
        currents(x, a, b, c, d, f);
        const float g = 0.5f * h;
        currents(x + 0.5f * dx, a + g * f[0], b + g * f[1], c + g * f[2], d + g * f[3], f);
        a += h * f[0], b += h * f[1], c += h * f[2], d += h * f[3];
        x += dx;
    }
    return d * (k + 1.0f / 3.0f);   // the output is the fed back one's amplifier's: what resonance takes from the lows is made up
}

void Vcs3::Spring::prepare(float rate, float seconds)
{
    stretch = std::clamp(static_cast<int>(rate / 2.0f / 4300.0f + 0.5f), 1, 8);
    for (auto& s : x) s.fill(0.0f);
    for (auto& s : y) s.fill(0.0f);
    line.assign(static_cast<std::size_t>(rate * seconds), 0.0f);
    at = 0;
    phase = 0;
    tone = block = 0.0f;
}

float Vcs3::Spring::run(float in)
{
    constexpr float bend = 0.62f;   // how much later the highs are
    const float back = line[at];
    tone += 0.5f * (back - tone);
    block += 0.012f * (tone - block);
    float s = in - 0.88f * (tone - block);
    const std::size_t p = static_cast<std::size_t>(phase);
    for (std::size_t k = 0; k < stages; ++k) {
        const float out = bend * (s - y[k][p]) + x[k][p];
        x[k][p] = s;
        y[k][p] = out;
        s = out;
    }
    if (++phase >= stretch) phase = 0;
    line[at] = s;
    if (++at >= line.size()) at = 0;
    return tone - block;
}

float Vcs3::Halve::run(float first, float second)
{
    // two chains of all-passes, half a sample apart: in step below a quarter of the rate, against each other above it
    static constexpr float one[4] = {0.07711507983241622f, 0.4820706250610472f, 0.7968204713315797f, 0.9412514277740471f};
    static constexpr float two[4] = {0.2659685265210946f, 0.6651041532634957f, 0.8841015085506159f, 0.9820054141886075f};
    const auto chain = [this](float s, const float (&c)[4], std::size_t from) {
        for (std::size_t k = 0; k < 4; ++k) {
            const float out = c[k] * (s - y[from + k]) + x[from + k];
            x[from + k] = s;
            y[from + k] = out;
            s = out;
        }
        return s;
    };
    return 0.5f * (chain(second, one, 0) + chain(first, two, 4));
}

void Vcs3::prepare(unsigned int sampleRate)
{
    rate = static_cast<float>(sampleRate ? sampleRate : 48000);
    over = rate < 64000.0f ? 2 : 1;
    inner = rate * static_cast<float>(over);
    springs[0].prepare(rate, 0.050f);   // 25 and 30 ms, there and back
    springs[1].prepare(rate, 0.060f);
    v.fill(0.0f);
    for (Oscillator& o : osc) o = {};
    ladder = {};
    noiseTone = tone1Of = tone2Of = {};
    halveL = halveR = {};
    springIn = springOut = springWas = 0.0f;
    stage = waiting;
    env = stageTime = meterNow = volNow = quiet = 0.0f;
    for (int c = 0; c < sqKnobs; ++c) knob[static_cast<std::size_t>(c)] = get(c);
}

bool Vcs3::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    if (panic.exchange(false, std::memory_order_acq_rel)) heldCount = 0, seq.keysUp();
    keys.peek([this](const soviet::KeyQueue::Event& k) { seq.key(k.on, k.note); });
    seq.begin(&controls[static_cast<std::size_t>(sqKnobs)], rate);
    const bool driving = powered && seq.driving();
    bool fresh = false;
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
        heldCount = kept;
        if (e.on) {
            if (heldCount == static_cast<int>(held.size())) {
                std::copy(held.begin() + 1, held.end(), held.begin());
                --heldCount;
            }
            held[static_cast<std::size_t>(heldCount++)] = e.note;
            touch = static_cast<float>(struck[e.note].load(std::memory_order_relaxed)) / 127.0f;
            fresh = true;
        }
    }
    if (!powered || driving) heldCount = 0;
    const bool pressed = powered && get(button) >= 0.5f;
    if (quiet > 0.0f) {   // a pin put in, a knob turned: it may sound again
        bool moved = false;
        for (int c = 0; c < sqKnobs; ++c) moved = std::exchange(asRested[static_cast<std::size_t>(c)], get(c)) != get(c) || moved;
        if (moved) quiet = 0.0f;
    }
    // off and faded, or so long silent that not even oscillator 3's slowest turn will bring it back
    if ((!powered && volNow < 1e-4f) || (quiet > 45.0f && !driving && !pressed && heldCount == 0)) {
        for (unsigned int i = 0; i < frames; ++i) seq.sample(i);
        seq.end();
        gate = buttonWas = false;
        gateLed.store(false, std::memory_order_relaxed);
        for (auto& l : lamps) l.store(0.0f, std::memory_order_relaxed);
        if (!powered) quiet = 0.0f;
        return false;
    }

    const auto knobs = [&] {
        modOff.fill(0.0f);
        seq.addTo(modOff.data(), destKnobs());
    };
    knobs();
    const auto sw = [this](int c) { return static_cast<int>(this->get(c) + 0.5f); };

    // the board: for each column the rows that have a pin in it
    struct Joint { int row; float gain; };
    std::array<std::array<Joint, rows>, columns> joints;
    std::array<int, columns> count{};
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c)
            if (const int pin = pinOf(get(pinControl(r, c)), c)) joints[static_cast<std::size_t>(c)][static_cast<std::size_t>(count[static_cast<std::size_t>(c)]++)] = {r, pinGain[pin]};
    const auto bus = [&](Column c) {
        float sum = 0.0f;
        for (int k = 0; k < count[c]; ++k) {
            const Joint& j = joints[c][static_cast<std::size_t>(k)];
            sum += v[static_cast<std::size_t>(j.row)] * j.gain;
        }
        return sum;
    };
    const auto octaves = [](float volts) { return std::exp2(std::clamp(volts * (1.0f / octaveVolts), -24.0f, 24.0f)); };

    const float smooth = 1.0f - std::exp(-static_cast<float>(chunk) / (0.006f * rate)), dt = 1.0f / inner;
    std::array<float, rows> peaks{};
    float peak1 = 0.0f, peak2 = 0.0f, loudest = 0.0f, hzNow[3] = {}, cutNow = 0.0f;
    const bool toStick = sw(bendTo) == 1, signals = sw(meterTo) == 1;

    for (unsigned int start = 0; start < frames; start += chunk) {
        const unsigned int n = std::min<unsigned int>(chunk, frames - start);
        // the notes: the sequencer's or the keys'; the red button holds the shaper open too
        bool trig = false;
        for (unsigned int i = 0; i < n; ++i) trig = seq.sample(start + i) || trig;
        const bool was = gate;
        bool keyed;
        if (driving) {
            keyed = seq.gate();
            target = seq.semis() - 12.0f;
            touch = 0.8f;
            knobs();
        } else {
            keyed = heldCount > 0;
            if (keyed) target = static_cast<float>(held[static_cast<std::size_t>(heldCount - 1)] - 60);
            trig = std::exchange(fresh, false) && sw(retrig) == 1;
        }
        gate = powered && (keyed || pressed);
        if ((gate && (!was || trig)) || (pressed && !buttonWas)) stage = rising, stageTime = 0.0f;
        buttonWas = pressed;
        const float seconds = static_cast<float>(n) / rate, slide = glideSeconds(std::clamp(get(glide) + modOff[glide], 0.0f, 1.0f));
        pitch += (target - pitch) * (slide <= 0.0f ? 1.0f : 1.0f - std::exp(-seconds * 3.0f / slide));   // a lag: it nears and nears the note

        // the knobs, and how far each that is a level goes over this chunk
        std::array<float, pins> from;
        std::copy_n(knob.begin(), pins, from.begin());
        for (int c = 0; c < pins; ++c) {
            const std::size_t i = static_cast<std::size_t>(c);
            if (panelSpecs[c].positions == 0) knob[i] += (std::clamp(get(c) + modOff[i], 0.0f, 1.0f) - knob[i]) * smooth;
        }
        enum { gSine1, gRamp1, gSquare2, gTri2, gSquare3, gTri3, gNoise, gRing, gFilter, gSignal, gReverb, gOut1, gOut2, gTrap, gains };
        static constexpr int of[gains] = {sine1, ramp1, square2, tri2, square3, tri3, noise, ring, filter, signal, reverb, level1, level2, trapezoid};
        static constexpr float most[gains] = {3.0f, 4.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.0f};
        std::array<float, gains> g, dg;
        const float per = 1.0f / static_cast<float>(n * static_cast<unsigned>(over));
        for (int k = 0; k < gTrap; ++k) {
            const std::size_t i = static_cast<std::size_t>(k), c = static_cast<std::size_t>(of[k]);
            g[i] = most[k] * square(from[c]);
            dg[i] = (most[k] * square(knob[c]) - g[i]) * per;
        }
        const auto centred = [](float k) { return (2.0f * k - 1.0f) * std::fabs(2.0f * k - 1.0f) * 3.0f; };   // none in the middle, -3 or 3 volts at the ends
        g[gTrap] = centred(from[trapezoid]), dg[gTrap] = (centred(knob[trapezoid]) - g[gTrap]) * per;

        const float wander = square(knob[drift]) * 1.2f;   // semitones
        for (Oscillator& o : osc) {
            if (--o.driftIn <= 0) o.driftIn = static_cast<int>((0.3f + 0.25f * dice(seed)) * rate / static_cast<float>(chunk)) + 1, o.driftTo = dice(seed);
            o.drift += (o.driftTo - o.drift) * std::min(1.0f, seconds * 1.6f);
        }
        const float base1 = hz(knob[freq1]) * std::exp2(osc[0].drift * wander / 12.0f), base2 = hz(knob[freq2]) * std::exp2(osc[1].drift * wander / 12.0f),
                    base3 = hz3(knob[freq3]) * std::exp2(osc[2].drift * wander / 12.0f), baseF = cutoffHz(knob[cutoff]), k4 = 13.0f * knob[response];
        const float round1 = 0.5f * std::sin(knob[shape1] * pi), half1 = std::cos(knob[shape1] * pi);
        const float attackStep = dt / attackSeconds(knob[attack]), decayStep = dt / decaySeconds(knob[decay]), onFor = onSeconds(knob[onTime]), offFor = offSeconds(knob[off]);
        const bool again = !manual(knob[off]) && powered;
        noiseTone.tune(knob[colour], inner, 0.0f);
        tone1Of.tune(knob[tone1], inner, 12.0f);
        tone2Of.tune(knob[tone2], inner, 12.0f);
        const float noiseUp = 1.0f + 5.0f * std::max(0.0f, 1.0f - 2.0f * knob[colour]);
        const float bend = midiBend.load(std::memory_order_relaxed), follow = 1.0f - std::exp(-dt / 0.0004f);
        const float keyVolts = ((pitch + 12.0f * static_cast<float>(sw(octave) - 2) + (toStick ? 0.0f : 2.0f * bend)) * octaveVolts / 12.0f) * 2.0f * knob[keysIn];
        const float touchVolts = 3.0f * touch * square(knob[touchIn]) * 2.0f;
        const float stickXVolts = std::clamp(2.0f * knob[stickX] - 1.0f + (toStick ? bend : 0.0f), -1.0f, 1.0f) * 2.0f * knob[rangeX], stickYVolts = (2.0f * knob[stickY] - 1.0f) * 2.0f * knob[rangeY];
        const bool still1 = count[cFreq1] == 0, still2 = count[cFreq2] == 0, still3 = count[cFreq3] == 0, stillF = count[cCutoff] == 0, stillD = count[cDecay] == 0;
        const bool rings = count[cRingA] > 0 && count[cRingB] > 0;
        const float volTo = powered ? square(get(volume)) * 1.3f : 0.0f, meterBy = signals ? 1.0f - std::exp(-dt / 0.15f) : 1.0f - std::exp(-dt / 0.03f);
        const float l1 = std::cos(knob[pan1] * pi * 0.5f) * 1.2f, r1 = std::sin(knob[pan1] * pi * 0.5f) * 1.2f, l2 = std::cos(knob[pan2] * pi * 0.5f) * 1.2f, r2 = std::sin(knob[pan2] * pi * 0.5f) * 1.2f;
        const float open1 = sw(mute1) ? 0.0f : 1.0f, open2 = sw(mute2) ? 0.0f : 1.0f;
        const float fastest = std::min(20000.0f, 0.4f * inner), widest = std::min(18000.0f, 0.3f * inner);

        for (unsigned int i = 0; i < n; ++i) {
            float outL[2] = {}, outR[2] = {}, sent = 0.0f;
            for (int o = 0; o < over; ++o) {
                for (std::size_t k = 0; k < gains; ++k) g[k] += dg[k];
                v[rKeys] += (keyVolts - v[rKeys]) * follow;
                v[rTouch] += (touchVolts - v[rTouch]) * follow;
                v[rStickX] += (stickXVolts - v[rStickX]) * follow;
                v[rStickY] += (stickYVolts - v[rStickY]) * follow;
                v[rNoise] = noiseTone.run(dice(seed)) * noiseUp * g[gNoise];

                const auto turn = [&](Oscillator& w, float f) {
                    const float step = std::min(f, fastest) * dt;
                    w.phase += static_cast<double>(step);
                    if (w.phase >= 1.0) w.phase -= 1.0;
                    return step;
                };
                {
                    const float f = still3 ? base3 : base3 * octaves(bus(cFreq3)), step = turn(osc[2], f), p = static_cast<float>(osc[2].phase);
                    const float least = std::max(0.02f, 2.0f * step), w = std::clamp(knob[shape3], least, 1.0f - least);
                    v[rOsc3Square] = pulse(p, step, w) * g[gSquare3];
                    v[rOsc3Tri] = slope(p, step, w) * g[gTri3];
                    hzNow[2] = f;
                }
                {   // the library's osc 1: a sine, turned by SHAPE into the halves of a slower one, upright or upside down
                    const float f = still1 ? base1 : base1 * octaves(bus(cFreq1)), step = turn(osc[0], f), p = static_cast<float>(osc[0].phase);
                    const float s = std::sin(pi * p), c = std::cos(pi * p);
                    v[rOsc1Sine] = (2.0f * s * c * round1 + (2.0f / pi - s - 2.0f * pi * step * corner(p, step)) * half1) * g[gSine1];
                    v[rOsc1Ramp] = (p - 0.5f - 0.5f * blep(p, step)) * g[gRamp1];
                    hzNow[0] = f;
                }
                {
                    const float f = still2 ? base2 : base2 * octaves(bus(cFreq2)), step = turn(osc[1], f), p = static_cast<float>(osc[1].phase);
                    const float least = std::max(0.02f, 2.0f * step), w = std::clamp(knob[shape2], least, 1.0f - least);
                    v[rOsc2Square] = pulse(p, step, w) * g[gSquare2];
                    v[rOsc2Tri] = slope(p, step, w) * g[gTri2];
                    hzNow[1] = f;
                }

                // the shaper's trapezoid
                switch (stage) {
                case rising:
                    env += attackStep;
                    if (env >= 1.0f) env = 1.0f, stage = open, stageTime = 0.0f;
                    break;
                case open:
                    stageTime += dt;
                    if (stageTime >= onFor && !gate) stage = falling;
                    break;
                case falling:
                    env -= stillD ? decayStep : decayStep * std::exp2(std::clamp(-3.0f * bus(cDecay), -8.0f, 8.0f));   // a volt is three octaves of time
                    if (env <= 0.0f) env = 0.0f, stage = waiting, stageTime = 0.0f;
                    break;
                default:
                    stageTime += dt;
                    if (again && stageTime >= offFor) stage = rising;
                    break;
                }
                v[rTrapezoid] = env * g[gTrap];
                v[rRing] = rings ? 6.0f * softTanh(bus(cRingA) * bus(cRingB) * (1.0f / 9.0f)) * g[gRing] : 0.0f;
                if (count[cFilter] > 0 || k4 > 9.0f) {
                    const float f = std::clamp(stillF ? baseF : baseF * octaves(bus(cCutoff)), 3.0f, widest);
                    // a breath of noise, for it to begin to whistle from
                    v[rFilter] = 4.0f * softTanh(ladder.run(0.3f * bus(cFilter) + 1e-4f * dice(seed), f, k4, dt) * (1.0f / (0.3f * 4.0f))) * g[gFilter];
                    cutNow = f;
                } else v[rFilter] = 0.0f, cutNow = baseF;
                v[rSignal] = 6.0f * softTanh(bus(cEnvelope) * env * g[gSignal] * (1.0f / 6.0f));
                const float toSpring = bus(cReverb);
                sent += toSpring;
                const float wet = springWas + (springOut - springWas) * (static_cast<float>(o + 1) / static_cast<float>(over));
                const float m = std::clamp(knob[mix] + (count[cMix] ? 0.3f * bus(cMix) : 0.0f), 0.0f, 1.0f);
                v[rReverb] = 6.0f * softTanh((toSpring * (1.0f - m) + 2.6f * wet * m) * g[gReverb] * (1.0f / 6.0f));

                // out: a voltage on O or P opens an output over its knob, or closes it
                const float a = softTanh(tone1Of.run(bus(cOut1)) * std::clamp(g[gOut1] + (count[cLevel1] ? 0.5f * bus(cLevel1) : 0.0f), 0.0f, 2.0f) * 0.22f) * open1;
                const float b = softTanh(tone2Of.run(bus(cOut2)) * std::clamp(g[gOut2] + (count[cLevel2] ? 0.5f * bus(cLevel2) : 0.0f), 0.0f, 2.0f) * 0.22f) * open2;
                peak1 = std::max(peak1, std::fabs(a));
                peak2 = std::max(peak2, std::fabs(b));
                outL[o] = a * l1 + b * l2;
                outR[o] = a * r1 + b * r2;
                const float seen = bus(cMeter);
                meterNow += ((signals ? std::fabs(seen) : seen) - meterNow) * meterBy;
                volNow += (volTo - volNow) * 0.0008f;
            }
            for (std::size_t r = 0; r < rows; ++r) peaks[r] = std::max(peaks[r], std::fabs(v[r]));
            springWas = springOut;
            const float in = 3.0f * softTanh(sent / (3.0f * static_cast<float>(over)));
            springIn += 0.45f * (in - springIn);   // nothing over 5 kHz gets down a spring
            springOut = 0.5f * (springs[0].run(springIn) + springs[1].run(springIn));
            const float l = over == 2 ? halveL.run(outL[0], outL[1]) : outL[0], r = over == 2 ? halveR.run(outR[0], outR[1]) : outR[0];
            left[start + i] = softTanh(l * volNow);
            right[start + i] = softTanh(r * volNow);
        }
    }
    loudest = std::max(peak1, peak2);
    quiet = loudest > 1e-4f || gate || !manual(get(off)) ? 0.0f : quiet + static_cast<float>(frames) / rate;
    gateLed.store(gate, std::memory_order_relaxed);
    const auto show = [this](int l, float x) { lamps[static_cast<std::size_t>(l)].store(x, std::memory_order_relaxed); };
    const float fall = std::exp(-static_cast<float>(frames) / (0.10f * rate));
    for (int r = 0; r < rows; ++r) show(r, std::max(peaks[static_cast<std::size_t>(r)], light(r) * fall));
    show(lTrapezoid, env);
    show(lMeter, meterNow);
    show(lOut1, std::max(peak1, light(lOut1) * fall));
    show(lOut2, std::max(peak2, light(lOut2) * fall));
    show(lHz1, hzNow[0]);
    show(lHz2, hzNow[1]);
    show(lHz3, hzNow[2]);
    show(lCutoff, cutNow);
    seq.end();
    return true;
}
