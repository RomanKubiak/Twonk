#include "Prefs.hpp"

#include <cstdio>
#include <fstream>

/// @file Prefs.cpp
/// @brief The preferences file.

void Prefs::load(std::string path)
{
    filePath = std::move(path);
    values.clear();
    if (filePath.empty())
        return;
    std::ifstream in(filePath);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const std::size_t equals = line.find('=');
        if (line.empty() || line[0] == '#' || equals == std::string::npos)
            continue;
        values[line.substr(0, equals)] = line.substr(equals + 1);
    }
}

std::string Prefs::get(const std::string& key, const std::string& fallback) const
{
    const auto it = values.find(key);
    return it == values.end() ? fallback : it->second;
}

void Prefs::set(const std::string& key, const std::string& value)
{
    const auto it = values.find(key);
    if (value.empty()) {
        if (it == values.end())
            return;
        values.erase(it);
    } else {
        if (it != values.end() && it->second == value)
            return;
        values[key] = value;
    }
    save();
}

void Prefs::save() const
{
    if (filePath.empty())
        return;
    // written whole to a temporary and renamed over, so a power cut mid-write cannot
    // leave a half file that loses every setting
    const std::string temporary = filePath + ".tmp";
    {
        std::ofstream out(temporary, std::ios::trunc);
        if (!out)
            return;
        for (const auto& [key, value] : values)
            out << key << '=' << value << '\n';
        if (!out)
            return;
    }
    if (std::rename(temporary.c_str(), filePath.c_str()) != 0)
        std::remove(temporary.c_str());
}
