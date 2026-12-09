#include "DrumPresets.hpp"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

/// @file DrumPresets.cpp
/// @brief The preset table. Values are written in Hz, seconds, ratios and semitones.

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

constexpr float sine = 0, triangle = 1, saw = 2, square = 3, pulse = 4, metal = 5;
constexpr float modNoise = 4;
constexpr float white = 0, pink = 1, digital = 2, crackle = 3;
constexpr float lowPass = 1, highPass = 2, bandPass = 3;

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
        make("KICK", "BD", colorKick, {
            {S::oscPitch, 48.0f}, {S::pitchAmount, 34.0f}, {S::pitchDecay, 0.06f}, {S::ampDecay, 0.55f},
            {S::click, 0.3f}, {S::drive, 0.2f}}),
        make("SNARE", "SD", colorSnare, {
            {S::oscShape, triangle}, {S::oscPitch, 185.0f}, {S::oscLevel, 0.75f}, {S::oscDecay, 0.12f},
            {S::pitchAmount, 9.0f}, {S::pitchDecay, 0.03f}, {S::ampDecay, 0.35f},
            {S::noiseLevel, 0.8f}, {S::noiseTone, 0.6f}, {S::noiseDecay, 0.22f}, {S::drive, 0.15f}}),
        make("CLAP", "CP", colorClap, {
            {S::oscLevel, 0.0f}, {S::ampDecay, 0.6f}, {S::noiseLevel, 1.0f}, {S::noiseDecay, 0.26f},
            {S::noiseBursts, 4.0f}, {S::noiseGap, 0.2f},
            {S::filterType, bandPass}, {S::filterCutoff, 1250.0f}, {S::filterReso, 0.3f}, {S::drive, 0.4f}}),
        make("CLOSED HAT", "CH", colorClosed, {
            {S::oscShape, metal}, {S::oscPitch, 410.0f}, {S::oscLevel, 0.85f}, {S::ampDecay, 0.06f},
            {S::noiseLevel, 0.35f},
            {S::filterType, highPass}, {S::filterCutoff, 7200.0f}, {S::filterReso, 0.15f}}),
        make("OPEN HAT", "OH", colorOpen, {
            {S::oscShape, metal}, {S::oscPitch, 410.0f}, {S::oscLevel, 0.85f}, {S::ampDecay, 0.42f},
            {S::noiseLevel, 0.3f}, {S::noiseDecay, 0.42f},
            {S::filterType, highPass}, {S::filterCutoff, 6500.0f}, {S::filterReso, 0.15f}}),
        make("LOW TOM", "LT", colorTom, {
            {S::oscPitch, 92.0f}, {S::pitchAmount, 12.0f}, {S::pitchDecay, 0.09f}, {S::ampDecay, 0.4f},
            {S::noiseLevel, 0.12f}, {S::noiseTone, 0.3f}, {S::noiseDecay, 0.06f}, {S::click, 0.15f}}),
        make("HIGH TOM", "HT", colorTom, {
            {S::oscPitch, 165.0f}, {S::pitchAmount, 12.0f}, {S::pitchDecay, 0.07f}, {S::ampDecay, 0.28f},
            {S::noiseLevel, 0.12f}, {S::noiseTone, 0.35f}, {S::noiseDecay, 0.05f}, {S::click, 0.15f}}),
        make("COWBELL", "CB", colorBell, {
            {S::oscShape, square}, {S::oscPitch, 540.0f}, {S::oscLevel, 0.8f}, {S::ampDecay, 0.2f},
            {S::ringShape, square}, {S::ringRatio, 1.48f}, {S::ringAmount, 0.5f},
            {S::filterType, bandPass}, {S::filterCutoff, 1200.0f}, {S::filterReso, 0.35f}}),
        make("PUNCH KICK", "PK", colorKick, {
            {S::oscPitch, 60.0f}, {S::pitchAmount, 40.0f}, {S::pitchDecay, 0.035f}, {S::ampDecay, 0.24f},
            {S::click, 0.55f}, {S::drive, 0.42f}}),
        make("RIM", "RS", colorSnare, {
            {S::oscShape, triangle}, {S::oscPitch, 1650.0f}, {S::ampDecay, 0.03f},
            {S::ringRatio, 0.27f}, {S::ringAmount, 0.6f}, {S::noiseLevel, 0.25f}, {S::noiseDecay, 0.015f},
            {S::filterType, highPass}, {S::filterCutoff, 380.0f}}),
        make("CONGA", "CG", colorTom, {
            {S::oscPitch, 230.0f}, {S::pitchAmount, 5.0f}, {S::pitchDecay, 0.025f}, {S::ampDecay, 0.17f}, {S::click, 0.2f}}),
        make("CLAVE", "CL", colorBell, {
            {S::oscPitch, 2400.0f}, {S::oscLevel, 0.85f}, {S::ampDecay, 0.035f}}),
        make("SHAKER", "SH", colorClosed, {
            {S::oscLevel, 0.0f}, {S::ampAttack, 0.012f}, {S::ampDecay, 0.07f}, {S::noiseLevel, 0.8f}, {S::noiseTone, 0.85f}}),
        make("CRASH", "CY", colorOpen, {
            {S::oscShape, metal}, {S::oscPitch, 620.0f}, {S::oscLevel, 0.8f}, {S::ampDecay, 1.8f},
            {S::fmShape, modNoise}, {S::fmAmount, 0.12f}, {S::fmDecay, 1.8f},
            {S::noiseLevel, 0.4f}, {S::noiseDecay, 1.5f},
            {S::filterType, highPass}, {S::filterCutoff, 3800.0f}}),
        make("ZAP", "ZP", colorOther, {
            {S::oscPitch, 90.0f}, {S::pitchAmount, 48.0f}, {S::pitchDecay, 0.14f}, {S::ampDecay, 0.2f}, {S::drive, 0.3f}}),
        make("FM PERC", "FM", colorOther, {
            {S::oscPitch, 180.0f}, {S::ampDecay, 0.25f},
            {S::fmRatio, 3.53f}, {S::fmAmount, 0.5f}, {S::fmDecay, 0.12f}, {S::click, 0.12f}}),
        make("METAL HIT", "MT", colorBell, {
            {S::oscShape, triangle}, {S::oscPitch, 310.0f}, {S::ampDecay, 0.7f},
            {S::fmRatio, 2.76f}, {S::fmAmount, 0.55f}, {S::fmDecay, 0.5f}, {S::fmFeedback, 0.2f},
            {S::ringRatio, 1.41f}, {S::ringAmount, 0.5f}}),
        make("DIGI NOISE", "DN", colorOther, {
            {S::oscLevel, 0.0f}, {S::oscPitch, 900.0f}, {S::ampDecay, 0.18f},
            {S::noiseType, digital}, {S::noiseLevel, 0.7f}, {S::noiseDecay, 0.18f}}),
        make("CRACKLE", "CR", colorOther, {
            {S::oscLevel, 0.0f}, {S::ampDecay, 0.3f},
            {S::noiseType, crackle}, {S::noiseLevel, 1.0f}, {S::noiseDecay, 0.25f},
            {S::filterType, bandPass}, {S::filterCutoff, 3000.0f}, {S::filterReso, 0.4f}, {S::drive, 0.4f}}),
        make("SUB DROP", "SB", colorKick, {
            {S::oscPitch, 36.0f}, {S::pitchAmount, 14.0f}, {S::pitchDecay, 0.45f}, {S::ampDecay, 1.3f}, {S::drive, 0.1f}}),
        make("PINK BURST", "PB", colorClap, {
            {S::oscLevel, 0.0f}, {S::ampDecay, 0.4f},
            {S::noiseType, pink}, {S::noiseLevel, 0.9f}, {S::noiseDecay, 0.3f},
            {S::filterType, lowPass}, {S::filterCutoff, 700.0f}, {S::filterEnv, 4.0f}, {S::filterDecay, 0.12f}, {S::filterReso, 0.2f}}),
        make("PULSE PERC", "PP", colorBell, {
            {S::oscShape, pulse}, {S::oscPitch, 330.0f}, {S::oscLevel, 0.8f}, {S::pitchAmount, 7.0f}, {S::pitchDecay, 0.04f},
            {S::ampDecay, 0.16f}, {S::filterType, lowPass}, {S::filterCutoff, 900.0f}, {S::filterEnv, 3.5f}, {S::filterDecay, 0.08f}, {S::filterReso, 0.45f}}),
        make("SAW TOM", "ST", colorTom, {
            {S::oscShape, saw}, {S::oscPitch, 120.0f}, {S::oscLevel, 0.8f}, {S::pitchAmount, 12.0f}, {S::pitchDecay, 0.08f}, {S::ampDecay, 0.3f},
            {S::filterType, lowPass}, {S::filterCutoff, 500.0f}, {S::filterEnv, 3.0f}, {S::filterDecay, 0.1f}, {S::filterReso, 0.3f}}),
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
