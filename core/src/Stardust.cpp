#include "Stardust.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace stardust {

namespace {

constexpr const char* phaseNames[] = {"OFF", "2 POLE", "4 POLE", "8 POLE"};

enum Unit { plain, hz, khz, db, ms, ratio };

struct Entry {
    Param param;
    Unit unit;
};

// CC 1..22 in order. The defaults are program 0 of MiniHost_Stardust.fxb on the stick, its
// plugin parameters 1-6, 8-13 and 16-25 (0, 7, 14 and 15, unmapped, are the section switches).
const std::array<Entry, paramCount> table = {{
    {{0, "bass.phase", "PHASE ROT", 0, 3, 4, 2.0f}, plain},     // 0.548 in the program: 4 POLE
    {{0, "bass.freq", "FREQ", 50, 150, 0, 0.300f}, hz},
    {{0, "bass.q", "Q", 0.2f, 2.0f, 0, 0.667f}, plain},
    {{0, "bass.gain", "GAIN", 0, 12, 0, 0.500f}, db},
    {{1, "stereo.wide", "WIDE", 0, 1, 0, 0.500f}, plain},
    {{1, "stereo.delay", "DELAY", 0, 20, 0, 0.500f}, ms},
    {{2, "mb.input", "INPUT", -36.12f, 36.12f, 0, 0.500f}, db},
    {{2, "mb.thresh", "THRESH", -36.12f, 0, 0, 1.000f}, db},
    {{2, "mb.ratio", "RATIO", 0, 1, 0, 0.000f}, ratio},
    {{2, "mb.attack", "ATTACK", 0.1f, 200, 0, 0.333f}, ms},
    {{2, "mb.release", "RELEASE", 50, 3000, 0, 0.333f}, ms},
    {{2, "mb.output", "OUTPUT", -36.12f, 36.12f, 0, 0.500f}, db},
    {{3, "wb.input", "INPUT", -36.12f, 36.12f, 0, 0.500f}, db},
    {{3, "wb.thresh", "THRESH", -36.12f, 0, 0, 0.667f}, db},
    {{3, "wb.ratio", "RATIO", 0, 1, 0, 1.000f}, ratio},
    {{3, "wb.attack", "ATTACK", 0.1f, 200, 0, 0.313f}, ms},
    {{3, "wb.release", "RELEASE", 50, 3000, 0, 0.270f}, ms},
    {{3, "wb.output", "OUTPUT", -36.12f, 36.12f, 0, 0.500f}, db},
    {{4, "treble.phase", "PHASE ROT", 0, 3, 4, 0.000f}, plain},
    {{4, "treble.freq", "FREQ", 10, 15, 0, 0.500f}, khz},
    {{4, "treble.q", "Q", 0.2f, 2.0f, 0, 0.500f}, plain},
    {{4, "treble.gain", "GAIN", 0, 12, 0, 0.250f}, db},
}};

}  // namespace

const Param& param(int index)
{
    return table[static_cast<std::size_t>(std::clamp(index, 0, paramCount - 1))].param;
}

std::string paramId(int unit, int index)
{
    return unit <= 0 ? std::string("stardust.") + param(index).key
                     : "stardust." + std::to_string(unit + 1) + "." + param(index).key;
}

const char* groupName(int group)
{
    static constexpr const char* names[groupCount] = {"BASS ENHANCER", "STEREO ENHANCER", "MULTIBAND COMPRESSOR",
                                                      "WIDEBAND COMPRESSOR", "TREBLE ENHANCER"};
    return names[std::clamp(group, 0, groupCount - 1)];
}

int ccValue(int index, float value)
{
    const Param& p = param(index);
    const float t = p.options > 1 ? value / static_cast<float>(p.options - 1) : value;
    return std::clamp(static_cast<int>(std::lround(std::clamp(t, 0.0f, 1.0f) * 127.0f)), 0, 127);
}

void valueText(int index, float value, char* out, std::size_t size)
{
    const Entry& e = table[static_cast<std::size_t>(std::clamp(index, 0, paramCount - 1))];
    const Param& p = e.param;
    if (p.options > 0) {
        const int choice = std::clamp(static_cast<int>(std::lround(value)), 0, p.options - 1);
        std::snprintf(out, size, "%s", phaseNames[choice]);
        return;
    }
    // what the plugin receives is the CC, so show the value that CC stands for
    const float t = static_cast<float>(ccValue(index, value)) / 127.0f;
    const double v = static_cast<double>(p.min + (p.max - p.min) * t);
    switch (e.unit) {
    case hz: std::snprintf(out, size, "%.0fHz", v); return;
    case khz: std::snprintf(out, size, "%.1fk", v); return;
    case db: std::snprintf(out, size, "%+.1fdB", v); return;
    case ms: std::snprintf(out, size, v >= 1000.0 ? "%.2fs" : (v >= 10.0 ? "%.0fms" : "%.1fms"), v >= 1000.0 ? v / 1000.0 : v); return;
    case ratio:  // the plugin's curve from 1:1 to limiting is not published: its position
        if (t <= 0.0f) std::snprintf(out, size, "1:1");
        else if (t >= 1.0f) std::snprintf(out, size, "LIMIT");
        else std::snprintf(out, size, "%.0f%%", static_cast<double>(t) * 100.0);
        return;
    default: std::snprintf(out, size, "%.2f", v); return;
    }
}

}  // namespace stardust
