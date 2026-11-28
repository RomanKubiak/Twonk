#pragma once

#include "ProOnePanel.hpp"
#include "Tb303View.hpp"
#include "View.hpp"

/// @brief The ACID page: the four 303s on one page, or the two Pro-Ones one above the other -
///        chosen along its top.
class AcidView : public View {
public:
    AcidView(Tb303View& tb303, Engine& engine, Parameters& params);

    const char* name() const override { return "ACID"; }
    const char* alias() const override { return "303"; }
    TabColours tabColours() const override { return tb303.tabColours(); }
    void draw(ImVec2 pos, ImVec2 size) override;

    enum Which { tb303s, proOnes };
    void show(Which w) { which = w; }

private:
    Tb303View& tb303;
    ProOnePanel proOne1, proOne2;
    Which which = tb303s;
};
