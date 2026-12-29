#pragma once

#include <array>
#include <string>

#include "CORE/Parameters.hpp"
#include "ProOne.hpp"
#include "CELLS/Synths.hpp"

/// @file ProOneSession.hpp
/// @brief Sessions from before the ACID page's Pro-One was the board (ProOneBoard.hpp): their knobs, moved to where the
///        board sounds the nearest to what they had.

/// @brief The line a session has since then: without it the knobs in it are the old ones.
inline constexpr const char* proOneBoardLine = "proone board\n";

/// @brief After @p body is in @p params: the Pro-Ones it sets, converted when it is an old one.
///        Control thread.
/// @return How many were converted.
inline int convertProOnes(const std::string& body, Parameters& params)
{
    if (body.rfind(proOneBoardLine, 0) == 0 || body.find(std::string("\n") + proOneBoardLine) != std::string::npos) return 0;
    int converted = 0;
    for (int i = 0; i < synths::each; ++i) {
        const std::string p = "proone." + std::to_string(i + 1) + ".";
        if (body.find("param " + p + ProOne::spec(ProOne::cutoff).key + " ") == std::string::npos) continue;
        std::array<float, ProOne::controlCount> v{};
        const auto each = [&](auto&& f) {
            for (int c = 0; c < ProOne::controlCount; ++c)
                if (Parameter* q = params.find(p + ProOne::spec(c).key)) f(*q, v[static_cast<std::size_t>(c)]);
        };
        for (int c = 0; c < ProOne::controlCount; ++c) v[static_cast<std::size_t>(c)] = ProOne::spec(c).def;
        each([](Parameter& q, float& x) { x = q.value(); });
        ProOne::convert(v);
        each([](Parameter& q, float& x) { if (q.value() != x) q.set(x); });
        ++converted;
    }
    return converted;
}
