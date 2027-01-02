#pragma once

#include "LAMA/LamaPanel.hpp"
#include "MC202/Mc202Panel.hpp"
#include "PIF/PifPanel.hpp"
#include "PROONE/ProOnePanel.hpp"
#include "CELLS/Synths.hpp"
#include "TB303/Tb303View.hpp"
#include "VCS3/Vcs3Panel.hpp"
#include "MANGLER/ManglerPanel.hpp"
#include "AVR/AvrPanel.hpp"
#include "UI/View.hpp"
#include "WASP/WaspPanel.hpp"
#include "UI/Widgets/DeviceTabs.hpp"

#include <array>
#include <memory>
#include <string>
#include <vector>

/// @file AcidView.hpp
/// @brief The ACID page: a tab for each instrument, and what is under it.

/// @brief The ACID page: the four 303s on one page, which are always there, an MC-202, and as many
///        Pro-Ones, Wasps, PIFs, Laikas, Acid Lamas, VCS3s, MANGLERs and AVRs as were added (Synths.hpp), a tab each.
class AcidView : public View {
public:
    /// @brief Over the 303s' page, the engine and the parameters (none owned).
    AcidView(Tb303View& tb303, Engine& engine, Parameters& params);

    const char* name() const override { return "ACID"; }
    const char* alias() const override { return "303"; }
    TabColours tabColours() const override { return tb303.tabColours(); }
    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief The instrument under the tab chosen; of the 303s, the one last touched.
    LiveTarget liveTarget() const override;
    /// @brief "MC-202", "WASP 2"; one of which there is none is added.
    bool selectInside(const char* name) override;

private:
    /// @brief The tab chosen: a synth that is a cell, or one the core runs: the 303s, always there, and the MC-202.
    enum Fixed { tb303s = -2, mc202 = -1 };
    struct Which {
        int kind = tb303s;   ///< Fixed, or a synths::Kind
        int index = 0;
        bool operator==(const Which& o) const { return kind == o.kind && index == o.index; }
    };
    Which current() const;              ///< the one chosen, the 303s when it is gone
    std::vector<Which> all() const;     ///< in the tabs' order
    static bool goes(Which w) { return w.kind != tb303s; }   ///< whether it can be removed
    void choose(Which w) { which = w, tabs.chosen(); }
    void drawSynth(Which w, ImVec2 at, ImVec2 room);
    /// @brief The recording row under a synth's step sequencer: takes its height off @p room.
    template <class Cell> void recordRow(const std::string& owner, Cell& cell, ImVec2 at, ImVec2& room);

    Tb303View& tb303;
    Engine& engine;
    Parameters& params;
    Mc202Panel mc202Panel;
    std::array<std::unique_ptr<ProOnePanel>, synths::each> proOnes;
    std::array<std::unique_ptr<WaspPanel>, synths::each> wasps;
    std::array<std::unique_ptr<PifPanel>, synths::each> pifs;   ///< the PIF's and the Laika's of each number
    std::array<std::unique_ptr<LamaPanel>, synths::each> lamas;
    std::array<std::unique_ptr<Vcs3Panel>, synths::each> vcs3s;
    std::array<std::unique_ptr<ManglerPanel>, synths::each> manglers;
    std::array<std::unique_ptr<AvrPanel>, synths::each> avrs;
    Which which;
    widgets::DeviceTabs tabs;
    std::string wanted;                 ///< a name to select at the first draw (screenshots)
    std::array<std::array<bool, synths::each>, synths::poly> sequencer{};   ///< under a synth its step sequencer, not its keys
};
