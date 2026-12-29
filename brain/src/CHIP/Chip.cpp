#include "ChipCommon.hpp"

#include <cstring>

/// @file Chip.cpp
/// @brief The chips' names, and which driver each type has (Chip.hpp).

namespace chip {

const char* typeName(Type type)
{
    static constexpr const char* names[] = {"EMPTY", "OPL3", "OPLL", "OPM", "OPN2", "OPZ", "OPQ", "SID 6581", "SID 8580",
                                            "AY-3-8910", "SN76489", "NES 2A03", "GAME BOY", "POKEY", "SCC", "CZ (uPD933)", "MT-65 (uPD931)", "ESQ-1", "SP0256-AL2", "VOTRAX SC-01", "TMS5220"};
    const int i = static_cast<int>(type);
    return i >= 0 && i < static_cast<int>(Type::count) ? names[i] : "?";
}

const char* typeTitle(Type type)
{
    static constexpr const char* titles[] = {
        "No chip",
        "Yamaha YMF262 - Sound Blaster 2-op FM, 18 voices",
        "Yamaha YM2413 - PortaSound / MSX-MUSIC, 15 instruments + custom, 9 voices",
        "Yamaha YM2151 - DX21 / X68000 4-op FM, 8 voices",
        "Yamaha YM2612 - Mega Drive 4-op FM, 6 voices",
        "Yamaha YM2414 - TX81Z / DX11 4-op FM with 8 waves, 8 voices",
        "Yamaha YM3806 - PSR-60/70 4-op FM, 8 voices",
        "MOS 6581 - Commodore 64 SID, 3 voices and the old filter",
        "MOS 8580 - Commodore 64C SID, 3 voices and the new filter",
        "General Instrument AY-3-8910 / YM2149 - Schneider CPC, Spectrum, Atari ST",
        "Texas Instruments SN76489 - Master System, BBC Micro",
        "Ricoh 2A03 - Nintendo NES: pulses, triangle, noise",
        "Nintendo Game Boy - pulses, wavetable, noise",
        "Atari POKEY - Atari 400/800 and arcades",
        "Konami SCC - MSX cartridges, 5 wavetable voices",
        "NEC/Casio uPD933 - CZ-101 Phase Distortion, 8 voices or 4 doubled",
        "NEC/Casio uPD931 - MT-65 / CT-8000 home keyboard, 8 voices",
        "Ensoniq ESQ-1 - the whole machine on its own OS ROM, 8 voices; its panel below",
        "GI SP0256-AL2 Narrator - each note says a word, in allophones",
        "Votrax SC-01A - each note says a word, in phonemes",
        "TI TMS5220 - LPC speech: the phrases of Zaccaria's Zankor pinball",
    };
    const int i = static_cast<int>(type);
    return i >= 0 && i < static_cast<int>(Type::count) ? titles[i] : "";
}

const std::vector<ParamSpec>& params(Type type)
{
    static const std::vector<ParamSpec> none;
    switch (type) {
    case Type::opl3:
    case Type::opll:
    case Type::opm:
    case Type::opn2:
    case Type::opz:
    case Type::opq: return yamahaParams(type);
    case Type::sid6581:
    case Type::sid8580: return sidParams();
    case Type::ay:
    case Type::sn76489:
    case Type::nes:
    case Type::gameboy:
    case Type::pokey:
    case Type::scc: return psgParams(type);
    case Type::cz:
    case Type::mt65: return casioParams(type);
    case Type::esq1: return esq1Params();
    case Type::sp0256:
    case Type::votrax:
    case Type::tms5220: return speechParams(type);
    default: return none;
    }
}

const std::vector<Preset>& presets(Type type)
{
    static const std::vector<Preset> none;
    switch (type) {
    case Type::opl3:
    case Type::opll:
    case Type::opm:
    case Type::opn2:
    case Type::opz:
    case Type::opq: return yamahaPresets(type);
    case Type::sid6581:
    case Type::sid8580: return sidPresets();
    case Type::ay:
    case Type::sn76489:
    case Type::nes:
    case Type::gameboy:
    case Type::pokey:
    case Type::scc: return psgPresets(type);
    case Type::cz:
    case Type::mt65: return casioPresets(type);
    case Type::esq1: return esq1Presets();
    case Type::sp0256:
    case Type::votrax:
    case Type::tms5220: return speechPresets(type);
    default: return none;
    }
}

std::vector<int> presetValues(Type type, int index)
{
    const std::vector<ParamSpec>& specs = params(type);
    std::vector<int> v = defaults(specs);
    const std::vector<Preset>& list = presets(type);
    if (index < 0 || index >= static_cast<int>(list.size()))
        return v;
    for (const auto& [key, value] : list[static_cast<std::size_t>(index)].values)
        for (std::size_t i = 0; i < specs.size(); ++i)
            if (std::strcmp(specs[i].key, key) == 0)
                v[i] = std::clamp(value, specs[i].min, specs[i].max);
    return v;
}

std::unique_ptr<Chip> make(Type type)
{
    switch (type) {
    case Type::opl3:
    case Type::opll:
    case Type::opm:
    case Type::opn2:
    case Type::opz:
    case Type::opq: return makeYamaha(type);
    case Type::sid6581:
    case Type::sid8580: return makeSid(type);
    case Type::ay:
    case Type::sn76489:
    case Type::nes:
    case Type::gameboy:
    case Type::pokey:
    case Type::scc: return makePsg(type);
    case Type::cz:
    case Type::mt65: return makeCasio(type);
    case Type::esq1: return makeEsq1();
    case Type::sp0256:
    case Type::votrax:
    case Type::tms5220: return makeSpeech(type);
    default: return nullptr;
    }
}

}  // namespace chip
