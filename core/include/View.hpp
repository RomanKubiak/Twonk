#pragma once

#include "imgui.h"

// One screen selectable from the bottom menu bar.
class View {
public:
    virtual ~View() = default;
    virtual const char* name() const = 0;
    virtual void draw(ImVec2 pos, ImVec2 size) = 0;
};
