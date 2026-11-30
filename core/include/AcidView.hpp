#pragma once

#include "Mc202Panel.hpp"
#include "ProOnePanel.hpp"
#include "Tb303View.hpp"
#include "View.hpp"

/// @brief The ACID page: the four 303s on one page, the two Pro-Ones one above the other, or the
///        MC-202 - chosen along its top.
class AcidView : public View {
public:
    AcidView(Tb303View& tb303, Engine& engine, Parameters& params);

    const char* name() const override { return "ACID"; }
    const char* alias() const override { return "303"; }
    TabColours tabColours() const override { return tb303.tabColours(); }
    void draw(ImVec2 pos, ImVec2 size) override;

    enum Which { tb303s, proOnes, mc202 };
    void show(Which w) { which = w; }

private:
    Tb303View& tb303;
    ProOnePanel proOne1, proOne2;
    Mc202Panel mc202Panel;
    Which which = tb303s;
};
