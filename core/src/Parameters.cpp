#include "Parameters.hpp"

#include <algorithm>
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
    byId[id] = static_cast<int>(list.size());
    list.push_back(std::make_unique<Parameter>(std::move(id), std::move(label), kind, min, max, step,
                                               value, role, index, std::move(options)));
    return *list.back();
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
