#pragma once
/// @file JuceHeader.h
/// @brief Stands in for JUCE: the one number of it PluginFx.cpp takes.
namespace juce {
template <class T>
struct MathConstants {
    static constexpr T pi = static_cast<T>(3.14159265358979323846L);
};
}  // namespace juce
