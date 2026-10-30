#pragma once

#include "View.hpp"

#include <string>

// Stand-in for views that are not built yet.
class PlaceholderView : public View {
public:
    PlaceholderView(std::string name, std::string description);

    const char* name() const override { return viewName.c_str(); }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    std::string viewName;
    std::string viewDescription;
};
