#include "SynthPatches.hpp"

#include <algorithm>

SynthPatches::SynthPatches()
{
    reset();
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
    const int at = indexOf(id);
    if (at < 0) return 0;
    if (isGlobal(id)) return shared[static_cast<std::size_t>(at)];
    const int v = std::clamp(voice, 0, voiceCount - 1);
    return perVoice[static_cast<std::size_t>(v)][static_cast<std::size_t>(at)];
}

void SynthPatches::set(int voice, odyssey::Param id, std::uint16_t value)
{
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
    for (int v = 0; v < voiceCount; ++v)
        link.sendPatch(v, perVoice[static_cast<std::size_t>(v)].data(), odyssey::paramInfoCount);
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
