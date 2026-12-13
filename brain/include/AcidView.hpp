#pragma once

#include "Mc202Panel.hpp"
#include "PifPanel.hpp"
#include "ProOnePanel.hpp"
#include "Tb303View.hpp"
#include "WaspPanel.hpp"
#include "View.hpp"

/// @brief The ACID page: the four 303s on one page, the two Pro-Ones one above the other, the
///        MC-202, the Wasp, or the PIF and the Laika - chosen along its top.
class AcidView : public View {
public:
    AcidView(Tb303View& tb303, Engine& engine, Parameters& params);

    const char* name() const override { return "ACID"; }
    const char* alias() const override { return "303"; }
    TabColours tabColours() const override { return tb303.tabColours(); }
    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief The instrument chosen along the top; of the 303s and the Pro-Ones, the one last touched.
    LiveTarget liveTarget() const override;

    enum Which { tb303s, proOnes, mc202, wasp, pif };
    void show(Which w) { which = w; }

private:
    Tb303View& tb303;
    ProOnePanel proOne;
    Mc202Panel mc202Panel;
    WaspPanel waspPanel;
    PifPanel pifPanel;
    Which which = tb303s;
    bool proOneSeq = false;   ///< under the Pro-One its step sequencer, not its keys
    bool waspSeq = false;     ///< likewise under the Wasp
    bool laika = false;       ///< of the PIF and the Laika, the Laika
    bool pifSeq[2] = {};      ///< the sequencer under the PIF, under the Laika
};
