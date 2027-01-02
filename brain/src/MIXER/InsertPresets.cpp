#include "InsertPresets.hpp"

#include "CELLS/CellRack.hpp"
#include "CELLS/CellUi.hpp"
#include "Effects.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

/// @file InsertPresets.cpp
/// @brief The insert effects' presets, their file and their categories: see InsertPresets.hpp.

namespace {

constexpr const char* categories[] = {"FILTER", "DYNAMICS", "DRIVE", "MODULATION", "SPACE", "RESONATORS", "LO-FI", "GLITCH", "UTILITY"};
constexpr int categoryTotal = static_cast<int>(sizeof categories / sizeof categories[0]);

std::string trimmed(std::string s)
{
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    const std::size_t from = s.find_first_not_of(" \t");
    return from == std::string::npos ? std::string() : s.substr(from);
}

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

int InsertPresets::categoryCount() { return categoryTotal; }

const char* InsertPresets::categoryName(int category) { return categories[std::clamp(category, 0, categoryTotal - 1)]; }

int InsertPresets::categoryOf(int type)
{
    switch (type) {
    case fx::ladder:
    case fx::eq:
    case fx::pulteq:
    case fx::openfilter:
    case fx::sher: return 0;
    case fx::comp:
    case fx::tube2k2m:
    case fx::comp3630:
    case fx::bbe362:
    case fx::riot:
    case fx::fcomp:
    case fx::endless:
    case fx::stardust: return 1;
    case fx::drive:
    case fx::openrig:
    case fx::tube2k2drive:
    case fx::metasonix: return 2;
    case fx::vacmod:
    case fx::choruz:
    case fx::dingdong:
    case fx::ps101: return 3;
    case fx::reverb:
    case fx::spring:
    case fx::quadraverb:
    case fx::lex224:
    case fx::jd990:
    case fx::delay:
    case fx::bbd: return 4;
    case fx::resonator:
    case fx::tresonator:
    case fx::comb: return 5;
    case fx::alienator:
    case fx::drop: return 6;
    case fx::glitch:
    case fx::grains: return 7;
    default: return 8;   // TUNER, EXTERNAL, and what comes next until it is filed
    }
}

std::vector<InsertPresets::Preset> InsertPresets::parse(const std::string& text)
{
    std::vector<Preset> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = trimmed(line);
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("effect ", 0) == 0) break;   // the next effect's, in the user's file
        if (line.rfind("preset ", 0) == 0) {
            const std::string name = trimmed(line.substr(7));
            if (!name.empty()) out.push_back({name, {}, false});
            continue;
        }
        std::istringstream fields(line);
        std::string id;
        float value = 0.0f;
        if (!out.empty() && fields >> id >> value && std::isfinite(value)) out.back().values.emplace_back(id, value);
    }
    return out;
}

void InsertPresets::load(std::string file)
{
    path = std::move(file);
    user.clear();
    merged.clear();
    ++changes;
    std::ifstream in(path);
    std::string line, program, block;
    const auto flush = [&] {
        if (!program.empty())
            for (Preset& p : parse(block)) {
                p.mine = true;
                user[program].push_back(std::move(p));
            }
        block.clear();
    };
    while (std::getline(in, line)) {
        const std::string t = trimmed(line);
        if (t.rfind("effect ", 0) == 0) {
            flush();
            program = trimmed(t.substr(7));
        } else {
            block += line + "\n";
        }
    }
    flush();
}

std::vector<InsertPresets::Preset>& InsertPresets::cached(int type)
{
    auto it = own.find(type);
    if (it != own.end()) return it->second;
    std::vector<Preset>& list = own[type];
    const char* program = CellRack::program(type);
    if (program && where) {
        cellui::Sections sections;
        std::string error;
        if (cellui::readSections(where(program), sections, error)) list = parse(sections.presets);
    }
    return list;
}

const std::vector<InsertPresets::Preset>& InsertPresets::of(int type)
{
    auto it = merged.find(type);
    if (it != merged.end()) return it->second;
    std::vector<Preset> all = cached(type);
    if (const char* program = CellRack::program(type)) {
        std::vector<Preset> mine = user[program];
        std::sort(mine.begin(), mine.end(), [](const Preset& a, const Preset& b) { return lower(a.name) < lower(b.name); });
        all.insert(all.end(), mine.begin(), mine.end());
    }
    return merged[type] = std::move(all);
}

bool InsertPresets::save(int type, const std::string& name, std::vector<std::pair<std::string, float>> values)
{
    const char* program = CellRack::program(type);
    return program && keep(program, name, std::move(values));
}

void InsertPresets::remove(int type, const std::string& name)
{
    if (const char* program = CellRack::program(type)) drop(program, name);
}

std::vector<CellUi::Host::Preset> InsertPresets::kept(const std::string& program) const
{
    std::vector<CellUi::Host::Preset> out;
    if (const auto it = user.find(program); it != user.end())
        for (const Preset& p : it->second) out.push_back({p.name, p.values});
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return lower(a.name) < lower(b.name); });
    return out;
}

bool InsertPresets::keep(const std::string& program, const std::string& name, std::vector<std::pair<std::string, float>> values)
{
    const std::string tidy = trimmed(name);
    if (program.empty() || tidy.empty()) return false;
    std::vector<Preset>& list = user[program];
    const auto at = std::find_if(list.begin(), list.end(), [&](const Preset& p) { return lower(p.name) == lower(tidy); });
    if (at != list.end()) at->name = tidy, at->values = std::move(values);
    else list.push_back({tidy, std::move(values), true});
    merged.clear();
    ++changes;
    write();
    return true;
}

void InsertPresets::drop(const std::string& program, const std::string& name)
{
    std::vector<Preset>& list = user[program];
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Preset& p) { return p.name == name; }), list.end());
    merged.clear();
    ++changes;
    write();
}

void InsertPresets::write() const
{
    if (path.empty()) return;
    const std::string fresh = path + ".new";
    {
        std::ofstream out(fresh);
        out << "# The user's insert presets, by effect (InsertPresets.hpp)\n";
        for (const auto& [program, list] : user) {
            if (list.empty()) continue;
            out << "effect " << program << "\n";
            for (const Preset& p : list) {
                out << "preset " << p.name << "\n";
                for (const auto& [id, value] : p.values) out << id << " " << value << "\n";
            }
        }
        out.flush();
        if (!out) {
            std::fprintf(stderr, "insert presets: %s could not be written\n", fresh.c_str());
            return;
        }
    }
    if (std::rename(fresh.c_str(), path.c_str()) != 0) std::fprintf(stderr, "insert presets: %s could not be written\n", path.c_str());
}
