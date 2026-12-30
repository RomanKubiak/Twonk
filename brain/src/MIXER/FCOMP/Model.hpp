#pragma once

/// @file Model.hpp
/// @brief What FCOMP's cell and the tool that writes its tables (tables.cpp) share: the values' order, how a knob's 0..1
///        becomes upstream's own unit, and the words a model has for a value, in letters the panels have.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "fcdsp/modes/ModeDescriptor.h"
#include "fcdsp/modes/Registry.h"
#include "fcdsp/params/HostParams.h"
#include "fcdsp/params/Pid.h"
#include "fcdsp/params/Resolve.h"
#include "fcdsp/params/Text.h"

namespace fcomp {

constexpr int models = 14;                                              ///< Upstream's Modes, by slot.
constexpr int own = static_cast<int>(fcdsp::kNumModeParams);            ///< The values a model gives its own meaning (upstream's Pid order).
/// @brief The cell's values: the model, its 22, and what is the insert's.
enum Value : int { vModel = 0, vFirst = 1, vSidechain = vFirst + own, vListen, vDelta, vQuality, vOutput, valueCount };

inline fcdsp::Pid pid(int i) { return static_cast<fcdsp::Pid>(i); }
inline const fcdsp::ModeEntry& entryOf(int model) { return *fcdsp::bySlot(model < 0 ? 0 : model >= models ? models - 1 : model); }

/// @brief Every value of @p model in upstream's units, from the knobs' 0..1 at @p knobs.
inline fcdsp::RawParams rawOf(int model, const float* knobs)
{
    fcdsp::RawParams raw;
    raw.modeSlot = static_cast<std::uint8_t>(model);
    raw.budget = fcdsp::LookaheadBudget::ms20;   // the words and the panel show the whole lookahead there is
    for (int i = 0; i < own; ++i) raw.v[static_cast<std::size_t>(i)] = fcdsp::toPlain(pid(i), knobs[i]);
    return raw;
}

/// @brief Upstream's words in the panels' letters: a plain minus, no sign for infinity, micro or between.
inline std::string plainWords(const char* from)
{
    static constexpr struct { const char *is, *to; } signs[] = {{"\u2212", "-"}, {"\u2013", "-"}, {"\u221e", "INF"}, {"\u00b5", "u"}, {"\u00b7", "-"}, {"\u2264", "<"}, {"\u2026", "-"}, {"\u2192", ">"}, {"\u2265", ">"}, {"\u2044", "/"}, {"\u00d7", "x"}};
    std::string out;
    while (*from) {
        bool found = false;
        for (const auto& s : signs)
            if (std::strncmp(from, s.is, std::strlen(s.is)) == 0) {
                out += s.to, from += std::strlen(s.is), found = true;
                break;
            }
        if (found) continue;
        if (static_cast<unsigned char>(*from) < 128) out += *from;
        ++from;
    }
    return out;
}
inline std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
    return s;
}
/// @brief What @p model calls its value @p i when the knob is at @p knob and the rest as in @p raw.
inline std::string wordsOf(int model, const fcdsp::RawParams& raw, int i, float knob)
{
    char text[64] = "";
    fcdsp::formatHost(entryOf(model), raw, pid(i), fcdsp::toPlain(pid(i), knob), text, sizeof text);
    return plainWords(text);
}

}  // namespace fcomp
