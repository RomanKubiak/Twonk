#include "DrumPresets.hpp"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

/// @file DrumPresets.cpp
/// @brief The preset table. BLAST values are written in Hz, seconds, ratios and semitones, ATTACK
///        values as the RackAttack's own numbers.

namespace {

using S = DrumSynth;
using Setting = std::pair<int, float>;

/// @brief @p amount of the way from @p a to @p b, on packed colours.
std::uint32_t blend(std::uint32_t a, std::uint32_t b, float amount)
{
    std::uint32_t out = 0xFF000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        const float ca = static_cast<float>((a >> shift) & 0xFFu);
        const float cb = static_cast<float>((b >> shift) & 0xFFu);
        out |= static_cast<std::uint32_t>(ca + (cb - ca) * amount + 0.5f) << shift;
    }
    return out;
}

/// @brief An RGB colour as a packed ImU32.
constexpr std::uint32_t rgb(std::uint32_t value)
{
    return 0xFF000000u | ((value & 0xFFu) << 16) | (value & 0xFF00u) | ((value >> 16) & 0xFFu);
}

/// @brief Whether near-black text reads better than white on @p color.
bool lightColor(std::uint32_t color)
{
    const float r = static_cast<float>(color & 0xFFu);
    const float g = static_cast<float>((color >> 8) & 0xFFu);
    const float b = static_cast<float>((color >> 16) & 0xFFu);
    return 0.299f * r + 0.587f * g + 0.114f * b > 150.0f;
}

/// @brief A track's colours from its key colour, on the app's light backgrounds.
TrackPalette paletteFor(std::uint32_t key)
{
    TrackPalette palette;
    palette.backdrop = blend(rgb(0xF3F3F4u), key, 0.05f);
    palette.off = blend(rgb(0xE9EAEBu), key, 0.08f);
    palette.offAlt = blend(rgb(0xDBDCDEu), key, 0.08f);
    palette.on = key;
    palette.playhead = rgb(0x111111u);
    palette.mark = rgb(0x111111u);
    palette.header = key;
    palette.headerText = lightColor(key) ? rgb(0x111111u) : rgb(0xFFFFFFu);
    palette.accent = key;
    return palette;
}

/// @brief A preset: the defaults, then @p settings, each in the parameter's own unit.
DrumPreset make(const char* name, const char* shortName, std::uint32_t color, std::initializer_list<Setting> settings)
{
    DrumPreset preset;
    preset.name = name;
    preset.shortName = shortName;
    preset.palette = paletteFor(rgb(color));
    for (int p = 0; p < S::paramCount; ++p)
        preset.values[static_cast<std::size_t>(p)] = S::info(p).def;
    for (const Setting& setting : settings) {
        const S::ParamInfo& info = S::info(setting.first);
        preset.values[static_cast<std::size_t>(setting.first)] =
            info.kind == ParamKind::real ? S::valueFor(setting.first, setting.second) : setting.second;
    }
    return preset;
}

/// @brief An ATTACK preset: a RackAttack sound's values, in Param order from raO1Shape (see tools/rack_kits.py).
DrumPreset rack(const char* name, const char* shortName, std::uint32_t color, const char* group,
                std::initializer_list<int> values)
{
    DrumPreset preset = make(name, shortName, color, {});
    preset.group = group;
    int p = S::raO1Shape;
    for (const int value : values)
        preset.values[static_cast<std::size_t>(p++)] = static_cast<float>(value);
    return preset;
}

/// @brief A GEONKICK preset (see tools/geonkick_presets.py): its knobs, filed under its pack.
DrumPreset geonkick(const char* name, const char* shortName, std::uint32_t color, const char* group,
                    std::initializer_list<Setting> settings)
{
    DrumPreset preset = make(name, shortName, color, settings);
    preset.values[static_cast<std::size_t>(S::model)] = static_cast<float>(S::modelGeonkick);
    preset.group = group;
    return preset;
}

/// @brief A BELL preset: Nijimon Bell's five knobs (0..1), TUNE in semitones, filed under @p group.
DrumPreset bell(const char* name, const char* shortName, float bite, float decay, float tone, float drive, float gain,
                float tune = 0.0f, const char* group = "NIJIMON BELL")
{
    DrumPreset preset = make(name, shortName, 0xC23BE0u, {{S::nbBite, bite}, {S::nbDecay, decay}, {S::nbTone, tone},
                                                         {S::nbDrive, drive}, {S::nbGain, gain}, {S::nbTune, tune}});
    preset.values[static_cast<std::size_t>(S::model)] = static_cast<float>(S::modelBell);
    preset.group = group;
    return preset;
}

/// @brief A MESH preset: every one of its controls, in MeshDrum's order and each in its own unit
///        (Hz, seconds, an option's number, semitones), filed under @p group.
DrumPreset meshDrum(const char* name, const char* shortName, std::uint32_t color, std::initializer_list<float> values,
                    const char* group = "PHYSICAL")
{
    std::vector<Setting> settings;
    int p = S::pmFirst;
    for (const float v : values) settings.emplace_back(p++, v);
    DrumPreset preset = make(name, shortName, color, {});
    for (const Setting& setting : settings) {
        const S::ParamInfo& info = S::info(setting.first);
        preset.values[static_cast<std::size_t>(setting.first)] =
            info.kind == ParamKind::real ? S::valueFor(setting.first, setting.second) : setting.second;
    }
    preset.values[static_cast<std::size_t>(S::model)] = static_cast<float>(S::modelMesh);
    preset.group = group;
    return preset;
}

/// @brief An ACOUSTIC preset, filed under @p group: {its control (AcousticDrum's number), its value}
///        for what differs from the drum as it was recorded.
DrumPreset acousticDrum(const char* name, const char* shortName, std::uint32_t color, const char* group,
                        std::initializer_list<Setting> values)
{
    DrumPreset preset = make(name, shortName, color, {});
    for (const Setting& setting : values) preset.values[static_cast<std::size_t>(S::acFirst + setting.first)] = setting.second;
    preset.values[static_cast<std::size_t>(S::model)] = static_cast<float>(S::modelAcoustic);
    preset.group = group;
    return preset;
}

/// @brief GEONKICK control @p c (src/DRUMS/GEONKICK's number) as a row.
constexpr int gk(int c) { return S::gkFirst + c; }

// BLAST: one instrument of the OPL3 rhythm section each
constexpr float blast = 1;
constexpr float bd = 0, sd = 1, tom = 2, hat = 3, cym = 4;
constexpr float oplSine = 0, oplHalf = 1, oplAbs = 2, oplSquare = 6;
constexpr float drill3 = 2;

constexpr std::uint32_t colorKick = 0xD9381Eu, colorSnare = 0x2563C9u, colorClap = 0xB02A78u, colorClosed = 0xB8901Au,
                        colorOpen = 0x7E9413u, colorTom = 0x1F8F80u, colorBell = 0x6B46A8u, colorOther = 0x4A5566u;

const std::vector<DrumPreset>& table()
{
    static const std::vector<DrumPreset> presets{
#include "RACKATTACK/RackBasic.inc"  // the first presets: RackAttack sounds where the old ATTACK presets were
        make("BLAST KICK", "BK", colorKick, {
            {S::model, blast}, {S::bbInstrument, bd}, {S::bbTune, 150.0f}, {S::bbFall, 0.71f}, {S::bbDecay, 8.0f},
            {S::bbModLevel, 34.0f}, {S::bbModDecay, 6.0f}, {S::bbModFall, 0.55f}, {S::bbFeedback, 3.0f}}),
        make("BLAST SNARE", "BS", colorSnare, {
            {S::model, blast}, {S::bbInstrument, sd}, {S::bbTune, 220.0f}, {S::bbMult, 2.0f}, {S::bbFall, 0.45f},
            {S::bbDecay, 7.0f}}),
        make("BLAST TOM", "BT", colorTom, {
            {S::model, blast}, {S::bbInstrument, tom}, {S::bbTune, 130.0f}, {S::bbFall, 0.55f}, {S::bbDecay, 8.0f}}),
        make("BLAST CLOSED HAT", "BH", colorClosed, {
            {S::model, blast}, {S::bbInstrument, hat}, {S::bbLevel, 58.0f}, {S::bbTune, 420.0f}, {S::bbFall, 0.0f},
            {S::bbDecay, 5.0f}, {S::bbModTune, 640.0f}}),
        make("BLAST OPEN HAT", "BO", colorOpen, {
            {S::model, blast}, {S::bbInstrument, hat}, {S::bbLevel, 56.0f}, {S::bbTune, 420.0f}, {S::bbFall, 0.0f},
            {S::bbDecay, 8.0f}, {S::bbModTune, 640.0f}}),
        make("BLAST CYMBAL", "BC", colorOpen, {
            {S::model, blast}, {S::bbInstrument, cym}, {S::bbLevel, 56.0f}, {S::bbTune, 640.0f}, {S::bbFall, 0.0f},
            {S::bbDecay, 10.0f}, {S::bbModTune, 420.0f}}),
        make("BLAST ZAP KICK", "BZ", colorKick, {
            {S::model, blast}, {S::bbInstrument, bd}, {S::bbWave, oplAbs}, {S::bbTune, 300.0f}, {S::bbFall, 0.79f},
            {S::bbDecay, 8.0f}, {S::bbModLevel, 48.0f}, {S::bbModMult, 4.0f}, {S::bbModFall, 0.74f}, {S::bbFeedback, 7.0f}}),
        make("BLAST DRILL SNARE", "BR", colorSnare, {
            {S::model, blast}, {S::bbInstrument, sd}, {S::bbWave, oplHalf}, {S::bbTune, 260.0f}, {S::bbMult, 3.0f},
            {S::bbDecay, 6.0f}, {S::bbDrill, drill3}, {S::bbWiggle, 0.3f}}),
        make("BLAST WOBBLE TOM", "BW", colorTom, {
            {S::model, blast}, {S::bbInstrument, tom}, {S::bbWave, oplSquare}, {S::bbTune, 98.0f}, {S::bbFall, 0.39f},
            {S::bbDecay, 9.0f}, {S::bbVibRate, 9.0f}, {S::bbVibDepth, 0.12f}, {S::bbTremRate, 14.0f}, {S::bbTremDepth, 0.35f},
            {S::bbTremShape, 4.0f}}),
        make("BLAST FROZEN CYMBAL", "BF", colorBell, {
            {S::model, blast}, {S::bbInstrument, cym}, {S::bbWave, oplSine}, {S::bbTune, 900.0f}, {S::bbMult, 3.0f},
            {S::bbDecay, 12.0f}, {S::bbModTune, 333.0f}, {S::bbModFall, 0.63f}, {S::bbFreeze, 0.06f}}),
#include "BLAST/BlastKits.inc"  // the Blast Beats factory kits, one preset per voice
#include "RACKATTACK/RackKits.inc"   // the RackAttack factory programs, one preset per sound
#include "GEONKICK/GeonkickKits.inc"   // geonkick's factory preset packs, one preset per instrument
        // BELL: Nijimon Bell's own five (its State.h), and a few tunings of them
        bell("MIDNIGHT FART", "MF", 0.32f, 0.24f, 0.34f, 0.38f, 0.76f),
        bell("CARPET SALE", "CS", 0.42f, 0.42f, 0.69f, 0.42f, 0.69f),
        bell("PIGEON JACUZZI", "PJ", 0.34f, 0.75f, 0.22f, 0.48f, 0.75f),
        bell("TACO DRIFT", "TD", 0.61f, 0.84f, 0.37f, 0.65f, 0.72f),
        bell("SMOKE VOMIT", "SV", 0.88f, 0.92f, 0.52f, 0.82f, 0.69f),
        bell("808 BELL LOW", "BL", 0.32f, 0.40f, 0.30f, 0.30f, 0.76f, -5.0f, "TUNED"),
        bell("808 BELL HIGH", "BH", 0.40f, 0.30f, 0.45f, 0.35f, 0.72f, 7.0f, "TUNED"),
        bell("AGOGO TICK", "AT", 0.70f, 0.08f, 0.70f, 0.20f, 0.70f, 12.0f, "TUNED"),
        bell("COWBASS", "CB", 0.25f, 1.00f, 0.15f, 0.70f, 0.74f, -24.0f, "TUNED"),
        bell("PARKING LOT CLANG", "PL", 0.95f, 0.60f, 0.80f, 1.00f, 0.90f, -2.0f, "TUNED"),
        // MESH: ours. EXCITER HARD POSITION PRESSURE ATTACK | BODY FREQ DECAY DAMP SPREAD BEND |
        // MESH SIZE M DECAY M TONE NONLIN | TO MESH TO BODY | DRIVE LEVEL TUNE
        meshDrum("KICK DRUM", "KD", 0xE8782Au, {1, 0.7f, 0.1f, 0.5f, 0.05f, 1, 52, 0.45f, 0.6f, 0.5f, 0.45f, 0.05f, 0.9f, 0.3f, 2000, 0, 0.1f, 0, 0.25f, 0.85f, 0}),
        meshDrum("FLOOR TOM", "FT", 0xE8902Au, {0, 0.5f, 0.3f, 0.5f, 0.05f, 1, 82, 0.9f, 0.5f, 0.5f, 0.3f, 0.15f, 0.8f, 0.5f, 3000, 0, 0.2f, 0, 0.1f, 0.8f, 0}),
        meshDrum("RACK TOM", "RT", 0xE8A82Au, {0, 0.55f, 0.3f, 0.5f, 0.05f, 1, 140, 0.6f, 0.5f, 0.5f, 0.25f, 0.15f, 0.6f, 0.4f, 4000, 0, 0.2f, 0, 0.1f, 0.8f, 0}),
        meshDrum("TIMPANI", "TI", 0xC8862Au, {1, 0.4f, 0.25f, 0.5f, 0.05f, 1, 98, 3.0f, 0.35f, 0.5f, 0.1f, 0.2f, 0.9f, 1.5f, 2500, 0, 0.2f, 0.05f, 0, 0.8f, 0}),
        meshDrum("CONGA", "CG", 0xB8682Au, {2, 0.6f, 0.5f, 0.5f, 0.05f, 0, 210, 0.35f, 0.6f, 0.5f, 0.15f, 0.1f, 0.4f, 0.2f, 5000, 0, 0.1f, 0, 0.05f, 0.9f, 0}),
        meshDrum("TALKING HAND", "TH", 0xB8502Au, {2, 0.7f, 0.6f, 0.5f, 0.05f, 1, 330, 1.2f, 0.3f, 0.45f, 0.6f, 0.1f, 0.3f, 0.3f, 6000, 0, 0.1f, 0, 0.05f, 0.9f, 0}),
        meshDrum("SNARE", "SN", 0xD8D8D8u, {0, 0.85f, 0.4f, 0.5f, 0.05f, 0, 200, 0.25f, 0.7f, 0.55f, 0.1f, 0.55f, 0.25f, 0.35f, 12000, 0.4f, 0.6f, 0.1f, 0.2f, 0.8f, 0}),
        meshDrum("BRUSH SNARE", "BS", 0xB8B8C8u, {3, 0.6f, 0.7f, 0.5f, 0.01f, 0, 190, 0.35f, 0.7f, 0.55f, 0, 0.6f, 0.3f, 0.4f, 9000, 0.3f, 0.5f, 0.1f, 0.1f, 0.8f, 0}),
        meshDrum("MARIMBA", "MR", 0xA0602Au, {1, 0.55f, 0.4f, 0.5f, 0.05f, 3, 262, 1.2f, 0.6f, 0.5f, 0, 0, 0.45f, 0.6f, 6000, 0, 0, 0, 0, 0.8f, 0}),
        meshDrum("GLOCKENSPIEL", "GL", 0xC0C8E0u, {0, 0.8f, 0.3f, 0.5f, 0.05f, 2, 784, 2.5f, 0.4f, 0.5f, 0, 0, 0.45f, 0.6f, 6000, 0, 0, 0, 0, 0.75f, 0}),
        meshDrum("STEEL TONGUE", "ST", 0x90A8C0u, {1, 0.6f, 0.4f, 0.5f, 0.05f, 2, 392, 3.0f, 0.5f, 0.45f, 0, 0, 0.45f, 0.6f, 6000, 0, 0, 0, 0, 0.8f, 0}),
        meshDrum("WOOD BLOCK", "WB", 0xC09050u, {0, 0.9f, 0.4f, 0.5f, 0.05f, 7, 900, 0.12f, 0.8f, 0.5f, 0, 0, 0.45f, 0.6f, 6000, 0, 0, 0, 0, 0.85f, 0}),
        meshDrum("CHURCH BELL", "CB", 0xD0A040u, {0, 0.7f, 0.5f, 0.5f, 0.05f, 5, 220, 6.0f, 0.3f, 0.5f, 0, 0.1f, 0.2f, 2.0f, 8000, 0.2f, 0.1f, 0, 0, 0.8f, 0}),
        meshDrum("SINGING BOWL", "SB", 0xD0B060u, {4, 0.5f, 0.5f, 0.6f, 0.4f, 6, 330, 8.0f, 0.2f, 0.5f, 0, 0, 0.45f, 0.6f, 6000, 0, 0, 0, 0, 0.8f, 0}),
        meshDrum("GONG", "GO", 0xB09030u, {1, 0.45f, 0.5f, 0.5f, 0.05f, 4, 70, 5.0f, 0.3f, 0.5f, 0.05f, 0.6f, 1.0f, 5.0f, 4000, 0.7f, 0.5f, 0.2f, 0.15f, 0.8f, 0}),
        meshDrum("CYMBAL", "CY", 0xE0D070u, {0, 0.9f, 0.7f, 0.5f, 0.05f, 4, 420, 2.5f, 0.3f, 0.6f, 0, 0.85f, 0.05f, 2.5f, 15000, 0.85f, 0.7f, 0.3f, 0.1f, 0.75f, 0}),
        meshDrum("BOWED PLATE", "BP", 0x9070C0u, {4, 0.5f, 0.5f, 0.5f, 0.3f, 4, 180, 6.0f, 0.3f, 0.5f, 0, 0.4f, 0.5f, 4.0f, 9000, 0.4f, 0.5f, 0.1f, 0, 0.8f, 0}),
        // ACOUSTIC: ours. 0 DRUM 1 HARD 2 POSITION 3 STROKE 4 BEND 5 TUNE 6 SIZE 7 SHELL 8 DECAY 9 DAMP
        // 10 WIRES 11 W DECAY 12 RATTLE 13 HUMAN 14 WIDTH 15 DRIVE 16 LEVEL
        acousticDrum("KICK", "KD", colorKick, "REAL KIT", {{0, 0}}),
        acousticDrum("SNARE", "SD", colorSnare, "REAL KIT", {{0, 1}}),
        acousticDrum("SNARE OFF", "SO", colorSnare, "REAL KIT", {{0, 2}}),
        acousticDrum("SIDESTICK", "SS", colorClap, "REAL KIT", {{0, 3}}),
        acousticDrum("RIMSHOT", "RS", colorClap, "REAL KIT", {{0, 4}}),
        acousticDrum("HIGH TOM", "HT", colorTom, "REAL KIT", {{0, 5}}),
        acousticDrum("MID TOM", "MT", colorTom, "REAL KIT", {{0, 6}}),
        acousticDrum("FLOOR TOM", "FT", colorTom, "REAL KIT", {{0, 7}}),
        acousticDrum("CLOSED HAT", "CH", colorClosed, "REAL KIT", {{0, 8}}),
        acousticDrum("OPEN HAT", "OH", colorOpen, "REAL KIT", {{0, 9}, {14, 0.6f}}),
        acousticDrum("RIDE", "RD", colorOpen, "REAL KIT", {{0, 10}, {14, 0.6f}}),
        acousticDrum("RIDE BELL", "RB", colorBell, "REAL KIT", {{0, 11}, {14, 0.6f}}),
        acousticDrum("CRASH", "CR", colorOpen, "REAL KIT", {{0, 12}, {14, 0.6f}}),
        acousticDrum("JAZZ KICK", "JK", colorKick, "TUNED KIT", {{0, 0}, {1, 0.35f}, {5, 7}, {6, 0.42f}, {8, 0.6f}}),
        acousticDrum("STUDIO KICK", "SK", colorKick, "TUNED KIT", {{0, 0}, {1, 0.7f}, {3, 0.75f}, {8, 0.35f}, {9, 0.15f}, {15, 0.1f}}),
        acousticDrum("ARENA KICK", "AK", colorKick, "TUNED KIT", {{0, 0}, {1, 0.6f}, {4, 0.7f}, {5, -3}, {6, 0.6f}, {7, 0.55f}, {8, 0.65f}, {15, 0.2f}}),
        acousticDrum("PICCOLO SNARE", "PS", colorSnare, "TUNED KIT", {{0, 1}, {1, 0.6f}, {5, 6}, {6, 0.42f}, {10, 0.55f}}),
        acousticDrum("FAT SNARE", "FS", colorSnare, "TUNED KIT", {{0, 1}, {1, 0.4f}, {5, -4}, {6, 0.6f}, {7, 0.6f}, {9, 0.15f}, {15, 0.15f}}),
        acousticDrum("TOWEL SNARE", "TS", colorSnare, "TUNED KIT", {{0, 1}, {1, 0.35f}, {5, -3}, {7, 0.6f}, {9, 0.5f}, {10, 0.6f}}),
        acousticDrum("LOOSE WIRES", "LW", colorSnare, "TUNED KIT", {{0, 1}, {10, 0.65f}, {11, 0.65f}, {12, 0.5f}}),
        acousticDrum("BUZZING TOM", "BT", colorTom, "TUNED KIT", {{0, 7}, {8, 0.55f}, {12, 0.4f}}),
        acousticDrum("ROTO TOM", "RT", colorTom, "TUNED KIT", {{0, 5}, {1, 0.6f}, {4, 0.9f}, {5, 7}, {8, 0.6f}}),
        acousticDrum("CONCERT TOM", "CT", colorTom, "TUNED KIT", {{0, 7}, {1, 0.35f}, {5, -4}, {6, 0.65f}, {8, 0.65f}, {14, 0.6f}}),
        acousticDrum("SPLASH", "SP", colorOpen, "TUNED KIT", {{0, 12}, {6, 0.25f}, {8, 0.3f}, {11, 0.3f}, {14, 0.5f}}),
        acousticDrum("CHINA GONG", "CG", colorOpen, "TUNED KIT", {{0, 12}, {1, 0.45f}, {5, -7}, {6, 0.8f}, {7, 0.65f}, {8, 0.65f}, {14, 0.7f}}),
        acousticDrum("TINY HAT", "TH", colorClosed, "TUNED KIT", {{0, 8}, {1, 0.6f}, {5, 5}, {11, 0.4f}}),
    };
    return presets;
}

constexpr int defaults[8] = {0, 1, 2, 3, 4, 5, 6, 7};  // the kit, again for every further eight voices

}  // namespace

int DrumPresets::count()
{
    return static_cast<int>(table().size());
}

const DrumPreset& DrumPresets::at(int index)
{
    return table()[static_cast<std::size_t>(std::clamp(index, 0, count() - 1))];
}

int DrumPresets::defaultFor(int voice)
{
    return defaults[std::max(0, voice) % 8];
}
