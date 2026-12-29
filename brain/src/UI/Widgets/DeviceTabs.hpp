#pragma once

#include "imgui.h"

#include <string>
#include <vector>

/// @file DeviceTabs.hpp
/// @brief The tabs of a page whose devices come and go.

namespace widgets {

/// @brief The band along the top of a page whose devices come and go (NOTES, ACID, POLY): a tab for
///        each, + ADD after them, and REMOVE for the one shown, which asks once more.
///
/// The page owns the devices; this is only what is drawn and touched. More tabs than fit get
/// narrower, then are dragged along.
class DeviceTabs {
public:
    /// @brief One device's tab.
    struct Tab {
        std::string name;   ///< as shown
        int lamp = 0;   ///< 0 none, 1 a lamp, 2 lit
    };
    /// @brief One kind of device that ADD offers.
    struct Kind {
        /// @brief Its name, "WASP".
        std::string name, what;   ///< what it is, in a few words
        bool can = true;          ///< Whether another can be added.
    };

    /// @brief The band, @p width wide and @ref height tall. @p now: the tab shown, -1 none. @p removable: its
    ///        name for REMOVE, null when it always stays. @p keep: room kept free at the right end.
    void draw(const char* id, ImVec2 pos, float width, const std::vector<Tab>& tabs, int now, const char* removable, float keep = 0.0f);
    int tapped = -1;        ///< After draw(): the tab touched, -1 none.
    bool removed = false;   ///< After draw(): REMOVE, said twice.

    bool adding = false;    ///< The page is to show @ref drawAdd in place of a device.
    /// @brief What can be added, a button each. @return the one touched, -1 none.
    int drawAdd(ImVec2 at, ImVec2 area, const char* title, const std::vector<Kind>& kinds);
    /// @brief Another device is shown: neither adding nor removing, its tab brought into view.
    void chosen() { adding = removing = false, reveal = true; }

    static float height();   ///< The band's, in pixels.

private:
    bool removing = false, reveal = false;
    float scroll = 0.0f;
};

}  // namespace widgets
