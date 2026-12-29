#include "Parameters.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

/// @file Parameters.cpp
/// @brief Parameter value handling and the registry.

Parameter::Parameter(std::string id, std::string label, ParamKind kind, float min, float max, float step,
                     float value, ParamRole role, int index, std::vector<std::string> options)
    : paramId(std::move(id))
    , paramLabel(std::move(label))
    , paramKind(kind)
    , paramMin(min)
    , paramMax(max)
    , paramStep(step)
    , paramDefault(value)
    , paramRole(role)
    , paramIndex(index)
    , paramOptions(std::move(options))
    , currentValue(clamp(value))
{
}

float Parameter::clamp(float v) const
{
    return std::min(paramMax, std::max(paramMin, v));
}

int Parameter::intValue() const
{
    return static_cast<int>(std::lround(value()));
}

const char* Parameter::optionLabel() const
{
    if (paramOptions.empty())
        return "";
    const int i = std::min(static_cast<int>(paramOptions.size()) - 1, std::max(0, intValue()));
    return paramOptions[i].c_str();
}

void Parameter::set(float v)
{
    float next = clamp(v);
    if (paramKind != ParamKind::real)
        next = std::round(next);
    currentValue.store(next, std::memory_order_relaxed);
    changeGeneration.fetch_add(1, std::memory_order_release);
    anyChange.fetch_add(1, std::memory_order_release);
}

void Parameter::nudge(int steps)
{
    set(value() + static_cast<float>(steps) * paramStep);
}

void Parameter::setRange(float min, float max)
{
    paramMin = min;
    paramMax = max >= min ? max : min;
    set(value());  // re-clamp into the new range and bump the generation
}

void Parameter::setNormalized(float t)
{
    set(paramMin + std::min(1.0f, std::max(0.0f, t)) * (paramMax - paramMin));
}

float Parameter::normalized() const
{
    return paramMax > paramMin ? (value() - paramMin) / (paramMax - paramMin) : 0.0f;
}

Parameter& Parameters::add(std::string id, std::string label, ParamKind kind, float min, float max, float step,
                           float value, ParamRole role, int index, std::vector<std::string> options)
{
    const auto pending = stashed.find(id);
    if (pending == stashed.end())
        return addNew(std::move(id), std::move(label), kind, min, max, step, value, role, index, std::move(options));
    const float stashedValue = pending->second;
    stashed.erase(pending);
    Parameter& p = addNew(std::move(id), std::move(label), kind, min, max, step, value, role, index, std::move(options));
    p.set(stashedValue);   // the default stays the one given
    return p;
}

Parameter& Parameters::addNew(std::string id, std::string label, ParamKind kind, float min, float max, float step,
                              float value, ParamRole role, int index, std::vector<std::string> options)
{
    ++layout;
    if (const auto r = retiredById.find(id); r != retiredById.end()) {
        const int at = r->second;
        Parameter& old = *list[static_cast<std::size_t>(at)];
        retiredById.erase(r);
        if (old.paramLabel == label && old.paramKind == kind && old.paramMin == min && old.paramMax == max && old.paramStep == step &&
            old.paramRole == role && old.paramIndex == index && old.paramOptions == options) {
            old.isRetired = false;
            old.paramDefault = value;
            old.paramGroup.clear();
            old.paramSection.clear();
            old.set(value);
            byId[id] = at;
            return old;
        }
    }
    // a numbered family ("track.0.x"): whether its numbers start at 0, for the folder names
    if (const std::size_t dot = id.find('.'), dot2 = dot == std::string::npos ? dot : id.find('.', dot + 1);
        dot2 != std::string::npos && dot2 > dot + 1 &&
        std::all_of(id.begin() + static_cast<std::ptrdiff_t>(dot + 1), id.begin() + static_cast<std::ptrdiff_t>(dot2),
                    [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
        bool& zero = zeroBased[id.substr(0, dot)];
        zero = zero || std::stoi(id.substr(dot + 1, dot2 - dot - 1)) == 0;
    }
    byId[id] = static_cast<int>(list.size());
    list.push_back(std::make_unique<Parameter>(std::move(id), std::move(label), kind, min, max, step,
                                               value, role, index, std::move(options)));
    return *list.back();
}

bool Parameters::retire(const std::string& id)
{
    const auto it = byId.find(id);
    if (it == byId.end())
        return false;
    list[static_cast<std::size_t>(it->second)]->isRetired = true;
    retiredById[id] = it->second;
    byId.erase(it);
    ++layout;
    return true;
}

std::string Parameters::groupOf(const Parameter& param) const
{
    if (!param.group().empty())
        return param.group();
    const std::string& id = param.id();
    const auto upper = [](std::string s) {
        for (char& c : s)
            c = c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    };
    const std::size_t dot = id.find('.');
    if (dot == std::string::npos)
        return "PARAMETERS";
    std::string group = upper(id.substr(0, dot));
    const std::size_t dot2 = id.find('.', dot + 1);
    if (dot2 != std::string::npos && dot2 > dot + 1 &&
        std::all_of(id.begin() + static_cast<std::ptrdiff_t>(dot + 1), id.begin() + static_cast<std::ptrdiff_t>(dot2),
                    [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
        const auto family = zeroBased.find(id.substr(0, dot));
        const bool shift = family != zeroBased.end() && family->second;
        group += " " + std::to_string(std::stoi(id.substr(dot + 1, dot2 - dot - 1)) + (shift ? 1 : 0));
    }
    return group;
}

namespace {
/// @brief The next name in a folder path, from @p at (moved past it); "" at the end.
std::string nextName(const std::string& path, std::size_t& at)
{
    while (at < path.size()) {
        const std::size_t slash = std::min(path.find('/', at), path.size());
        std::string name = path.substr(at, slash - at);
        at = slash + 1;
        if (!name.empty())
            return name;
    }
    return {};
}
}  // namespace

ParamFolder Parameters::tree() const
{
    ParamFolder root;
    for (int i = 0; i < count(); ++i) {
        const Parameter& p = at(i);
        if (p.retired())
            continue;
        ParamFolder* folder = &root;
        const std::string path = groupOf(p);
        std::size_t at = 0;
        for (std::string name = nextName(path, at); !name.empty(); name = nextName(path, at)) {
            auto sub = std::find_if(folder->folders.begin(), folder->folders.end(), [&](const ParamFolder& f) { return f.name == name; });
            if (sub == folder->folders.end()) {
                folder->folders.push_back(ParamFolder{name, {}, {}});
                sub = folder->folders.end() - 1;
            }
            folder = &*sub;
        }
        folder->params.push_back(i);
    }
    return root;
}

const ParamFolder* ParamFolder::find(const std::string& path) const
{
    const ParamFolder* folder = this;
    std::size_t at = 0;
    for (std::string name = nextName(path, at); !name.empty() && folder; name = nextName(path, at)) {
        const auto sub = std::find_if(folder->folders.begin(), folder->folders.end(), [&](const ParamFolder& f) { return f.name == name; });
        folder = sub == folder->folders.end() ? nullptr : &*sub;
    }
    return folder;
}

int ParamFolder::total() const
{
    int n = static_cast<int>(params.size());
    for (const ParamFolder& f : folders)
        n += f.total();
    return n;
}

Parameter* Parameters::find(const std::string& id)
{
    const auto it = byId.find(id);
    return it == byId.end() ? nullptr : list[it->second].get();
}

const Parameter* Parameters::find(const std::string& id) const
{
    return const_cast<Parameters*>(this)->find(id);
}
