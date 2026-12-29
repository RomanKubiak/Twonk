#pragma once

#include "imgui.h"

#include <functional>
#include <string>
#include <vector>

/// @file PathPicker.hpp
/// @brief Picking one of thousands by its path: a column for each level, as a file browser has.

namespace widgets {

/// @brief One thing to pick: what is stored, and where it is ({"MIXER", "TRK 3 BD", "CHANNEL", "PAN"}).
struct PathEntry {
    std::string key;   ///< what is stored, and given back
    std::vector<std::string> path;   ///< from the outermost level in, its own name last
};

/// @brief What there is to pick, in the order the columns list it.
using PathEntries = std::vector<PathEntry>;
/// @brief What an entry gives now, 0..1, drawn as a line along its button; none when empty.
using PathMeter = std::function<float(const std::string& key)>;

/// @brief Open the browser on this screen, at @p current. @p picked is called with the key, once, from @ref drawPathPicker.
void openPaths(const std::string& title, PathEntries entries, const std::string& current, std::function<void(const std::string& key)> picked, PathMeter meter = {});
/// @brief Whether it is open on this screen.
bool pathsOpen();
/// @brief A field with the path of what @p key is; a tap opens the browser over @p entries, asked for then.
/// @return @c true when @p key changed this frame.
bool pathChoice(const char* id, const char* title, std::string& key, const std::vector<std::string>& path,
                const std::function<PathEntries()>& entries, ImVec2 size, const PathMeter& meter = {});
/// @brief The browser, if it is open on this screen: once per frame, last (@ref drawChoicePicker calls it).
void drawPathPicker(ImVec2 pos, ImVec2 size);

}  // namespace widgets
