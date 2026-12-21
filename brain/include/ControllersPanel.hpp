#pragma once

#include "BtPads.hpp"

#include "imgui.h"

#include <string>
#include <vector>

class Bluetooth;

/// @brief CONFIG > CONTROL > BLUETOOTH: on the left what Bluetooth finds, to pair, connect and
///        forget; on the right the controllers connected, every control they have moving as it is
///        played. Each of those is a source on the MOD page.
class ControllersPanel {
public:
    void attach(Bluetooth* b, const BtPads* p) { bluetooth = b, pads = p; }   ///< Not owned.
    void draw(ImVec2 pos, ImVec2 size);

private:
    void drawFound(ImVec2 pos, ImVec2 size);
    void drawPads(ImVec2 pos, ImVec2 size);

    Bluetooth* bluetooth = nullptr;
    const BtPads* pads = nullptr;
    std::vector<BtPads::Device> list;
    std::uint64_t version = 0;
    bool all = false;             ///< not only what looks like a controller
    std::string forgetting;       ///< the address whose FORGET was tapped once
};
