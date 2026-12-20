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

/// @brief GEONKICK control @p c (cells/geonkick's number) as a row.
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
#include "RackBasic.inc"  // the first presets: RackAttack sounds where the old ATTACK presets were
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
#include "BlastKits.inc"  // the Blast Beats factory kits, one preset per voice
#include "RackKits.inc"   // the RackAttack factory programs, one preset per sound
#include "GeonkickKits.inc"   // geonkick's factory preset packs, one preset per instrument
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
