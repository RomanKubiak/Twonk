#include "SynthPatches.hpp"

#include <algorithm>

/// @file SynthPatches.cpp
/// @brief The odyssey patches (SynthPatches.hpp).

SynthPatches::SynthPatches()
{
    reset();
}

namespace {

/// The destination each panel slot drives, in slot order. The panel shows a depth
/// slider and a source switch beside what is being modulated, so the destination is
/// part of the layout rather than something to edit.
constexpr odyssey::ModDst slotDestination[SynthPatches::modSlots] = {
    odyssey::ModDst::vco1Pitch, odyssey::ModDst::vco1Pwm,
    odyssey::ModDst::vco2Pitch, odyssey::ModDst::vco2Pwm,
    odyssey::ModDst::cutoff,    odyssey::ModDst::vca,
    odyssey::ModDst::lfoRate,   odyssey::ModDst::vca,
};

/// @brief The wire value that selects option @p index of @p count.
std::uint16_t optionValue(int index, int count)
{
    const float mid = (static_cast<float>(index) + 0.5f) / static_cast<float>(count);
    return static_cast<std::uint16_t>(mid * 65535.0f);
}

}  // namespace

std::uint16_t SynthPatches::modDefault(odyssey::Param id)
{
    const int offset = static_cast<int>(id) - static_cast<int>(odyssey::Param::modBase);
    const int slot = offset / 3;
    switch (offset % 3) {
        case 0:   // source: the LFO, which is what most of the panel's switches start on
            return optionValue(static_cast<int>(odyssey::ModSrc::lfo),
                               static_cast<int>(odyssey::ModSrc::count));
        case 1:   // destination: fixed by the panel
            return optionValue(static_cast<int>(slotDestination[slot]),
                               static_cast<int>(odyssey::ModDst::count));
        default:  // depth: bipolar, so the middle is none
            return 32768;
    }
}

void SynthPatches::reset()
{
    ++bulkGeneration;
    for (std::size_t i = 0; i < odyssey::paramInfoCount; ++i) {
        const odyssey::ParamInfo& info = odyssey::paramInfoTable[i];
        const std::uint16_t value = odyssey::paramFromValue(info, info.def);
        shared[i] = value;
        for (auto& voice : perVoice) voice[i] = value;
    }
    for (int slot = 0; slot < modSlots; ++slot)
        for (int field = 0; field < 3; ++field) {
            const auto id = static_cast<odyssey::Param>(
                static_cast<int>(odyssey::Param::modBase) + slot * 3 + field);
            const std::uint16_t value = modDefault(id);
            for (auto& voice : perVoiceMods)
                voice[static_cast<std::size_t>(slot * 3 + field)] = value;
        }
}

int SynthPatches::indexOf(odyssey::Param id)
{
    for (std::size_t i = 0; i < odyssey::paramInfoCount; ++i)
        if (odyssey::paramInfoTable[i].id == id) return static_cast<int>(i);
    return -1;
}

bool SynthPatches::isGlobal(odyssey::Param id)
{
    return static_cast<std::uint16_t>(id) >= static_cast<std::uint16_t>(odyssey::Param::chorusRate);
}

std::uint16_t SynthPatches::raw(int voice, odyssey::Param id) const
{
    if (odyssey::isModParam(id)) {
        const int at = static_cast<int>(id) - static_cast<int>(odyssey::Param::modBase);
        const int v = std::clamp(voice, 0, voiceCount - 1);
        return perVoiceMods[static_cast<std::size_t>(v)][static_cast<std::size_t>(at)];
    }
    const int at = indexOf(id);
    if (at < 0) return 0;
    if (isGlobal(id)) return shared[static_cast<std::size_t>(at)];
    const int v = std::clamp(voice, 0, voiceCount - 1);
    return perVoice[static_cast<std::size_t>(v)][static_cast<std::size_t>(at)];
}

void SynthPatches::set(int voice, odyssey::Param id, std::uint16_t value)
{
    if (odyssey::isModParam(id)) {
        const int at = static_cast<int>(id) - static_cast<int>(odyssey::Param::modBase);
        const int v = std::clamp(voice, 0, voiceCount - 1);
        perVoiceMods[static_cast<std::size_t>(v)][static_cast<std::size_t>(at)] = value;
        return;
    }
    const int at = indexOf(id);
    if (at < 0) return;
    if (isGlobal(id)) {
        shared[static_cast<std::size_t>(at)] = value;
        return;
    }
    const int v = std::clamp(voice, 0, voiceCount - 1);
    perVoice[static_cast<std::size_t>(v)][static_cast<std::size_t>(at)] = value;
}

void SynthPatches::pushAll(OdysseyLink& link) const
{
    for (int v = 0; v < voiceCount; ++v) {
        link.sendPatch(v, perVoice[static_cast<std::size_t>(v)].data(), odyssey::paramInfoCount);
        // the mod slots are not in the table, so they go one at a time
        for (int i = 0; i < modSlots * 3; ++i) {
            const auto id = static_cast<odyssey::Param>(
                static_cast<int>(odyssey::Param::modBase) + i);
            link.setParam(v, id, perVoiceMods[static_cast<std::size_t>(v)][static_cast<std::size_t>(i)]);
        }
    }
    link.sendPatch(odyssey::globalVoice, shared.data(), odyssey::paramInfoCount);
}

void SynthPatches::syncTo(OdysseyLink& link)
{
    if (!link.isOpen()) {
        sentToBoard = false;        // so a board plugged back in gets them again
        return;
    }
    if (sentToBoard && sentGeneration == bulkGeneration) return;
    pushAll(link);
    sentToBoard = true;
    sentGeneration = bulkGeneration;
}

const std::array<std::uint16_t, odyssey::paramInfoCount>& SynthPatches::voiceValues(int voice) const
{
    return perVoice[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))];
}

const std::array<std::uint16_t, odyssey::paramInfoCount>& SynthPatches::globalValues() const
{
    return shared;
}

const std::array<std::uint16_t, SynthPatches::modSlots * 3>& SynthPatches::modValues(int voice) const
{
    return perVoiceMods[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))];
}
