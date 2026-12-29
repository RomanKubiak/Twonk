#pragma once

#include "ExternalLoop.hpp"

#include <array>
#include <string>
#include <vector>

/// @file ExternalDevices.hpp
/// @brief The effects on the desk by name: where each is cabled and the settings it is used with.

/// @brief The library, in one file beside the preferences. An insert slot has a device by its number
///        (external::device), which a session keeps: a number is never given twice, and a renamed
///        device keeps its own. Control thread.
class ExternalDevices {
public:
    using Values = std::array<float, external::fieldCount>;   ///< Settings by external::Field.
    /// @brief One effect on the desk.
    struct Device {
        int id = 0;   ///< From 1; what a slot and a session keep.
        std::string name;   ///< Tidy, and no other device's.
        Values values{};   ///< Where it is cabled and how it is set.
    };
    static constexpr std::size_t longestName = 32;   ///< Characters of a name, at most.

    /// @brief Whether a device holds @p field (all but ON and the device's number).
    static bool holds(int field) { return field != external::on && field != external::device; }
    /// @brief @p name without spaces round it and control characters, cut to @ref longestName.
    static std::string tidy(const std::string& name);

    void load(std::string file);   ///< @brief Missing: an empty library. Later changes are written there.
    const std::vector<Device>& list() const { return devices; }   ///< @brief A to Z.
    const Device* find(int id) const;   ///< @brief The device of number @p id, or null.
    const Device* find(const std::string& name) const;   ///< @brief Upper and lower case alike.
    /// @brief Keep @p values as @p name; a device of that name is changed. @return its number, 0 when
    ///        the name is empty or there are too many.
    int save(const std::string& name, const Values& values);
    bool rename(int id, const std::string& name);   ///< @return false when the name is empty or another's.
    void remove(int id);   ///< @brief Take it out of the library; its number is not given again.
    /// @brief Whether @p values are what device @p d holds.
    static bool same(const Device& d, const Values& values);

private:
    void write();
    std::vector<Device> devices;
    int next = 1;
    std::string path;
};
