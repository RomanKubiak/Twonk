#include "Groove.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

/// @file Groove.cpp
/// @brief The presets of GROOVE and what they make of a step: see Groove.hpp.

namespace groove {

namespace {

constexpr const char* groups[] = {"ANY", "CLOSED HAT", "OPEN HAT / RIDE", "KICK", "SNARE / CLAP", "PERCUSSION"};
enum { any, closedHat, openHat, kick, snare, percussion };

/// @brief A curve: a digit a sixteenth, each string repeated along the bar.
struct Preset {
    const char* name;
    int group;
    int swing;
    const char* level;   ///< 9 full, 0 a tenth
    const char* decay;   ///< 5 as it is, 12 % a digit
    const char* time;    ///< 5 on the grid, 4 % of a sixteenth a digit, above 5 late
};

// a session keeps the number: append only
constexpr Preset presets[] = {
    {"OFF", any, 50, "9", "5", "5"},
    {"FLAT", any, 50, "9", "5", "5"},
    {"MPC 58", any, 58, "9484", "5454", "5"},
    {"LAID BACK", any, 50, "9585", "5454", "5676"},
    {"PUSHED", any, 50, "8595", "5464", "5443"},
    {"DRUNK", any, 54, "9475846394857364", "5364536453645364", "5734628455378246"},
    {"RANDOM WALK", any, 50, "98765667787654345678765456789876", "5", "5"},

    {"8TH PUMP", closedHat, 50, "9473", "5362", "5"},
    {"OFFBEAT", closedHat, 50, "4293", "3272", "5"},
    {"16TH SHUFFLE", closedHat, 58, "9374", "5364", "5"},
    {"DISCO", closedHat, 50, "6194", "3294", "5"},
    {"TRAP", closedHat, 50, "9566856697568577", "4343434343434363", "5"},
    {"HAND PLAYED", closedHat, 52, "9373847392748364", "5363536354635352", "5465556454655565"},
    {"TRIPLET", closedHat, 50, "963863963853", "543", "5"},

    {"OFFBEAT LIFT", openHat, 50, "3195", "3174", "5"},
    {"RIDE BELL", openHat, 50, "9364836493648365", "6454", "5"},
    {"WASH", openHat, 50, "75869685", "7879", "5"},

    {"FOUR SOLID", kick, 50, "9346834693468347", "6343", "5"},
    {"ROLLING", kick, 50, "95678567", "6445", "5"},
    {"BROKEN", kick, 52, "9457639584567395", "6446546465446464", "5555565555556555"},
    {"HEARTBEAT", kick, 50, "9733", "6433", "5"},

    {"BACKBEAT", snare, 50, "2121913222219232", "2222622222226222", "5"},
    {"GHOST NOTES", snare, 54, "1213921314219334", "1212621212126212", "5"},
    {"LATE CLAP", snare, 50, "6666966666669666", "5", "5555855555558555"},
    {"BUILD UP", snare, 50, "1223344556677899", "2233344455566677", "5"},

    {"SHAKER", percussion, 54, "9475", "5344", "5645"},
    {"CONGA", percussion, 50, "4253824642538299", "3243524332435277", "5"},
    {"TRESILLO", percussion, 50, "9229229292292292", "6336336363363363", "5"},
    {"SON CLAVE", percussion, 50, "9229229222929222", "6336336333636333", "5"},
    {"SAMBA", percussion, 50, "8459", "5346", "5654"},
};
constexpr int count = static_cast<int>(sizeof presets / sizeof presets[0]);

const Preset& presetAt(int i) { return presets[i >= 0 && i < count ? i : 0]; }

float digit(const char* row, int at) { return static_cast<float>(row[static_cast<std::size_t>(at) % std::strlen(row)] - '0'); }

/// @brief A number from -1 to 1, mostly near 0, that is always the same for the same place.
float uneven(std::uint64_t seed, std::uint64_t place, std::uint64_t which)
{
    std::uint64_t x = seed * 0x9E3779B97F4A7C15ull ^ (place + 1) * 0xBF58476D1CE4E5B9ull ^ (which + 1) * 0x94D049BB133111EBull;
    const auto next = [&x] {
        x += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = x;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return static_cast<float>((z ^ (z >> 31)) >> 40) / 16777216.0f;
    };
    const float a = next(), b = next();
    return a + b - 1.0f;
}

}  // namespace

const FieldInfo& info(int field)
{
    static constexpr FieldInfo fields[fieldCount] = {
        {"preset", "Groove", 0, static_cast<float>(count - 1), 1, 0},
        {"amount", "Groove Amount", 0, 1.5f, 0.01f, 1},
        {"level", "Groove Level", 0, 1, 0.01f, 1},
        {"decay", "Groove Decay", -1, 1, 0.01f, 1},
        {"tone", "Groove Tone", -1, 1, 0.01f, 0.5f},
        {"time", "Groove Time", 0, 1, 0.01f, 1},
        {"human", "Humanize", 0, 1, 0.01f, 0.15f},
        {"loop", "Humanize Loop", 0, static_cast<float>(loopCount - 1), 1, 1},
        {"seed", "Humanize Dice", 0, 9999, 1, 0},
        {"makeup", "Groove Make-Up", 0, 1, 1, 1},
    };
    return fields[std::clamp(field, 0, static_cast<int>(fieldCount) - 1)];
}

Settings::Settings()
{
    for (int f = 0; f < fieldCount; ++f) v[static_cast<std::size_t>(f)] = info(f).def;
}

int presetCount() { return count; }
const char* presetName(int preset) { return presetAt(preset).name; }
int presetGroup(int preset) { return presetAt(preset).group; }
int presetSwing(int preset) { return presetAt(preset).swing; }
int groupCount() { return static_cast<int>(sizeof groups / sizeof groups[0]); }
const char* groupName(int group) { return group >= 0 && group < groupCount() ? groups[group] : ""; }

Point curve(int preset, int step, int ticksPerStep)
{
    const Preset& p = presetAt(preset);
    const int tps = std::max(1, ticksPerStep);
    step = std::max(0, step);
    int at = step;
    float softer = 1.0f, ofStep = 1.0f;
    if (tps == 3) {
        at = step / 2;
        if (step % 2 == 1) softer = 0.7f;
        ofStep = 2.0f;
    } else if (tps % 6 == 0) {
        at = step * (tps / 6);
        ofStep = 6.0f / static_cast<float>(tps);
    }
    Point out;
    out.level = (digit(p.level, at) + 1.0f) * 0.1f * softer;
    out.decay = (digit(p.decay, at) - 5.0f) * 0.12f;
    out.tone = out.level - 1.0f;
    out.time = (digit(p.time, at) - 5.0f) * 0.04f * ofStep;
    return out;
}

Point shaped(const Settings& s, int step, int ticksPerStep)
{
    if (!s.on()) return {};
    const Point c = curve(static_cast<int>(std::lround(s.v[preset])), step, ticksPerStep);
    const float all = s.v[amount];
    Point out;
    out.level = std::clamp(1.0f + (c.level - 1.0f) * all * s.v[level], 0.05f, 1.0f);   // soft, never gone
    out.decay = c.decay * all * s.v[decay];
    out.tone = c.tone * all * s.v[tone];
    out.time = c.time * all * s.v[timing];
    return out;
}

Point at(const Settings& s, int step, std::int64_t tick, int ticksPerStep)
{
    Point out = shaped(s, step, ticksPerStep);
    const float by = s.v[human] * s.v[amount];
    if (!s.on() || by <= 0.0f) return out;
    const int length = std::clamp(static_cast<int>(std::lround(s.v[loop])), 0, loopCount - 1);
    const std::uint64_t t = static_cast<std::uint64_t>(std::max<std::int64_t>(0, tick));
    const std::uint64_t place = length == loopCount - 1 ? t : t % static_cast<std::uint64_t>(barTicks << length);
    const std::uint64_t dice = static_cast<std::uint64_t>(std::lround(std::max(0.0f, s.v[seed])));
    out.level = std::clamp(out.level * (1.0f + 0.5f * by * uneven(dice, place, 0)), 0.05f, 1.0f);
    out.decay += 0.4f * by * uneven(dice, place, 1);
    out.tone += 0.25f * by * uneven(dice, place, 2);
    out.time += 0.25f * by * uneven(dice, place, 3);
    return out;
}

}  // namespace groove
