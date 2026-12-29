#include "StripPresets.hpp"

#include "CORE/Parameters.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

/// @file StripPresets.cpp
/// @brief A strip's presets and their file: see StripPresets.hpp.

std::vector<std::string> StripPresets::suffixes()
{
    std::vector<std::string> out = {"level", "pan", "trim", "phase", "send.a", "send.b", "send.c", "send.d", "eq.on", "comp.on"};
    for (int v = 1; v <= 6; ++v) {
        out.push_back("eq.p" + std::to_string(v));
        out.push_back("comp.p" + std::to_string(v));
    }
    for (int i = 1; i <= 8; ++i)
        out.push_back("fx" + std::to_string(i) + ".type");   // an insert's values are its cell's
    return out;
}

void StripPresets::load(std::string file)
{
    path = std::move(file);
    list.clear();
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("preset ", 0) == 0) {
            list.push_back(Preset{line.substr(7), {}});
            continue;
        }
        std::istringstream fields(line);
        std::string suffix;
        float value = 0.0f;
        if (!list.empty() && fields >> suffix >> value)
            list.back().values.emplace_back(suffix, value);
    }
}

std::vector<std::string> StripPresets::names() const
{
    std::vector<std::string> out;
    for (const Preset& p : list)
        out.push_back(p.name);
    return out;
}

void StripPresets::save(const std::string& name, Parameters& params, const std::string& owner)
{
    Preset preset{name, {}};
    for (const std::string& suffix : suffixes())
        if (const Parameter* p = params.find(owner + "." + suffix))
            preset.values.emplace_back(suffix, p->value());
    const auto it = std::find_if(list.begin(), list.end(), [&](const Preset& p) { return p.name == name; });
    if (it != list.end())
        *it = std::move(preset);
    else
        list.push_back(std::move(preset));
    write();
}

bool StripPresets::apply(const std::string& name, Parameters& params, const std::string& owner) const
{
    const auto it = std::find_if(list.begin(), list.end(), [&](const Preset& p) { return p.name == name; });
    if (it == list.end())
        return false;
    // the types first, so an insert has its effect before its values arrive
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& [suffix, value] : it->values) {
            const bool type = suffix.size() > 5 && suffix.compare(suffix.size() - 5, 5, ".type") == 0;
            if ((pass == 0) != type)
                continue;
            if (Parameter* p = params.find(owner + "." + suffix))
                p->set(value);
        }
    return true;
}

void StripPresets::remove(const std::string& name)
{
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Preset& p) { return p.name == name; }), list.end());
    write();
}

void StripPresets::write() const
{
    if (path.empty())
        return;
    std::ofstream out(path);
    for (const Preset& p : list) {
        out << "preset " << p.name << "\n";
        for (const auto& [suffix, value] : p.values)
            out << suffix << " " << value << "\n";
    }
}
