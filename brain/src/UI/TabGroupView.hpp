#pragma once

#include "View.hpp"

#include <string>
#include <vector>

/// @file TabGroupView.hpp
/// @brief A tab of the bottom bar holding several pages, chosen by tabs along its top.

/// @brief Pages under one tab: the MIX tab's MIX, MXR, TASCAM and ROUTING. Its tabs along the
///        top choose the page; each page draws in the rest as it would on its own.
class TabGroupView : public View {
public:
    /// @param pages  The pages, in tab order (not owned).
    /// @param labels Their tabs' names; empty: each page's own name.
    /// @param name   The tab's name in the bottom bar.
    /// @param alias  The short name used where the tab is narrow.
    /// @param colours The tab's colours.
    TabGroupView(const char* name, const char* alias, TabColours colours, std::vector<View*> pages, std::vector<std::string> labels = {});

    const char* name() const override { return groupName; }
    const char* alias() const override { return groupAlias; }
    TabColours tabColours() const override { return colours; }
    /// @brief The page's that is shown.
    LiveTarget liveTarget() const override { return pages[current]->liveTarget(); }
    void draw(ImVec2 pos, ImVec2 size) override;
    bool selectInside(const char* name) override;
    const char* shownName() const override { return pages[current]->shownName(); }
    void home() override;   ///< @brief The first page, at its own start.

    static float barHeight();   ///< @brief The row of tabs along the top.

private:
    const char* groupName;
    const char* groupAlias;
    TabColours colours;
    std::vector<View*> pages;
    std::vector<std::string> labels;
    std::size_t current = 0;
};

/// @brief The TASCAM page: the US-16x08's own mixer (its hardware monitor mix), whole-page.
class TascamView : public View {
public:
    /// @brief Over the mixer view, which draws it (not owned).
    explicit TascamView(class MixerView& mixer) : mixer(mixer) {}
    const char* name() const override { return "TASCAM"; }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    class MixerView& mixer;
};
