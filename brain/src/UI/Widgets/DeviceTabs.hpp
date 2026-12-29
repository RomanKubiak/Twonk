#pragma once

#include "imgui.h"

#include <string>
#include <vector>

namespace widgets {

/// @brief The band along the top of a page whose devices come and go (NOTES, ACID, POLY): a tab for
///        each, + ADD after them, and REMOVE for the one shown, which asks once more.
///
/// The page owns the devices; this is only what is drawn and touched. More tabs than fit get
/// narrower, then are dragged along.
class DeviceTabs {
public:
    struct Tab {
        std::string name;
        int lamp = 0;   ///< 0 none, 1 a lamp, 2 lit
    };
    struct Kind {
        std::string name, what;   ///< "WASP", and what it is
        bool can = true;          ///< Whether another can be added.
    };

    /// @brief The band, @p width wide and @ref height tall. @p now: the tab shown, -1 none. @p removable: its
    ///        name for REMOVE, null when it always stays. @p keep: room kept free at the right end.
    void draw(const char* id, ImVec2 pos, float width, const std::vector<Tab>& tabs, int now, const char* removable, float keep = 0.0f);
    int tapped = -1;        ///< After @ref draw: the tab touched, -1 none.
    bool removed = false;   ///< After @ref draw: REMOVE, said twice.

    bool adding = false;    ///< The page is to show @ref drawAdd in place of a device.
    /// @brief What can be added, a button each. @return the one touched, -1 none.
    int drawAdd(ImVec2 at, ImVec2 area, const char* title, const std::vector<Kind>& kinds);
    /// @brief Another device is shown: neither adding nor removing, its tab brought into view.
    void chosen() { adding = removing = false, reveal = true; }

    static float height();

private:
    bool removing = false, reveal = false;
    float scroll = 0.0f;
};

}  // namespace widgets
