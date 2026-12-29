#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

/// @file Backlight.hpp
/// @brief A panel's backlight, set through sysfs.

/// @brief A panel's backlight (/sys/class/backlight): the DSI strip's; the HDMI screens have none.
///
/// Writing it needs the udev rule 90-twonk-backlight.rules, which gives the file to the video group.
class Backlight {
public:
    /// @brief Find the first backlight under @p root. @return whether there is one to set.
    bool open(const std::string& root = "/sys/class/backlight")
    {
        file.clear();
        std::error_code ec;
        for (std::filesystem::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            std::ifstream in(it->path() / "max_brightness");
            int top = 0;
            if (!(in >> top) || top <= 0) continue;
            const std::string path = (it->path() / "brightness").string();
            if (!std::ofstream(path, std::ios::app)) continue;   // not ours to write
            maximum = top;
            file = path;
            break;
        }
        return present();
    }
    bool present() const { return !file.empty(); }   ///< @brief Whether @ref open found one.
    /// @brief Set it to @p percent of full; never below 5, so it cannot be lost in the dark.
    void set(int percent)
    {
        if (!present()) return;
        std::ofstream(file) << std::max(1, maximum * std::clamp(percent, 5, 100) / 100) << '\n';
    }

private:
    std::string file;   ///< its "brightness"
    int maximum = 255;  ///< its "max_brightness"
};
