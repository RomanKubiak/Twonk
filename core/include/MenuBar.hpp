#pragma once

#include "View.hpp"

#include <vector>

// Global bottom bar switching between the views.
class MenuBar {
public:
    explicit MenuBar(std::vector<View*> views);

    static float height();
    void draw(ImVec2 pos, float width);

    View& current() { return *viewList[currentIndex]; }
    bool select(const char* name);

private:
    std::vector<View*> viewList;
    size_t currentIndex = 0;
};
