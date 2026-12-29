#pragma once

#include <string>
#include <utility>
#include <vector>

class Parameters;

/// @file StripPresets.hpp
/// @brief Named channel strip settings, kept across sessions.

/// @brief A library of channel strip presets, saved in one file beside the preferences.
///
/// A preset is what a strip sounds like: its trim and phase, pan and level, its sends, its EQ
/// and compressor (on or off and every value) and its inserts. It is stored by parameter name
/// relative to the strip ("trim", "eq.p3", "fx2.type"), so any strip can load any preset.
class StripPresets {
public:
    /// @brief Read the library from @p file (missing: an empty library). Later saves go there.
    void load(std::string file);
    /// @brief The presets' names, in the order they were made.
    std::vector<std::string> names() const;
    /// @brief Store the settings of the strip whose parameters start with @p owner ("track.3")
    ///        as @p name, replacing a preset of that name, and write the file.
    void save(const std::string& name, Parameters& params, const std::string& owner);
    /// @brief Give the strip @p owner the settings of preset @p name. @return whether it exists.
    bool apply(const std::string& name, Parameters& params, const std::string& owner) const;
    /// @brief Forget preset @p name and write the file.
    void remove(const std::string& name);

private:
    struct Preset {
        std::string name;
        std::vector<std::pair<std::string, float>> values;   ///< suffix, value
    };
    /// @brief The parameters a preset holds, by suffix.
    static std::vector<std::string> suffixes();
    void write() const;

    std::vector<Preset> list;
    std::string path;
};
