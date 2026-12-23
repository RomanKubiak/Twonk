#pragma once

#include "Sequencer.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

/// @file DrumTabs.hpp
/// @brief The DRUMS screen's kit tabs: named sets of sampler tracks, beside the free MAIN view.

/// @brief One kit tab: a drum kit laid out on tracks of its own, or an empty set to fill.
struct DrumTab {
    std::string name;      ///< Shown on the tab ("TR-909", "CUSTOM 1", a saved pack's name).
    std::string machine;   ///< The pack it was made from (its id), "cell:<id>" for a drum machine (drm::tabMachine), or "" for a custom tab.
    std::vector<int> tracks;   ///< Its sampler tracks, or the machine's, in the order shown.
};

/// @brief The kit tabs of a set. MAIN, which is not one of them, shows every track no tab holds.
///
/// Kept with the session as one record per tab (see @ref capture). Tracks the sequencer has
/// taken out of use are dropped by @ref prune. Control thread.
class DrumTabs {
public:
    std::vector<DrumTab> tabs;   ///< In the order shown after MAIN.
    int current = -1;            ///< The tab shown: -1 for MAIN.

    /// @brief The tab holding @p track, or -1 (MAIN).
    int tabOf(int track) const
    {
        for (std::size_t t = 0; t < tabs.size(); ++t)
            if (std::find(tabs[t].tracks.begin(), tabs[t].tracks.end(), track) != tabs[t].tracks.end())
                return static_cast<int>(t);
        return -1;
    }

    /// @brief Forget tracks the sequencer no longer uses, and a current tab that is gone.
    void prune(const Sequencer& sequencer)
    {
        for (DrumTab& tab : tabs)
            tab.tracks.erase(std::remove_if(tab.tracks.begin(), tab.tracks.end(), [&](int t) { return !sequencer.isActive(t); }),
                             tab.tracks.end());
        if (current >= static_cast<int>(tabs.size()))
            current = -1;
    }

    /// @brief The tabs as session records: "drumtab <machine|-> <t,t,...|-> <name>".
    std::string capture() const
    {
        std::string out;
        for (const DrumTab& tab : tabs) {
            std::string list;
            for (int t : tab.tracks)
                list += (list.empty() ? "" : ",") + std::to_string(t);
            out += "drumtab " + (tab.machine.empty() ? std::string("-") : tab.machine) + " " + (list.empty() ? std::string("-") : list) +
                   " " + tab.name + "\n";
        }
        return out;
    }

    /// @brief Read one record's fields (after "drumtab "); a track outside the pool, or held by an
    ///        earlier tab, is left out. @return whether it made a tab.
    bool applyRecord(const std::string& fields)
    {
        std::istringstream in(fields);
        std::string machine, list;
        if (!(in >> machine >> list))
            return false;
        DrumTab tab;
        tab.machine = machine == "-" ? std::string() : machine;
        std::getline(in >> std::ws, tab.name);
        if (tab.name.empty())
            tab.name = tab.machine.empty() ? "CUSTOM" : tab.machine;
        if (list != "-") {
            std::istringstream items(list);
            std::string item;
            while (std::getline(items, item, ',')) {
                const int t = std::atoi(item.c_str());
                if (t >= 0 && t < Sequencer::trackTotal && fits(tab, t) && tabOf(t) < 0 &&
                    std::find(tab.tracks.begin(), tab.tracks.end(), t) == tab.tracks.end())
                    tab.tracks.push_back(t);
            }
        }
        tabs.push_back(std::move(tab));
        return true;
    }

    /// @brief Whether track @p t can be on @p tab: a sampler's, and on a drum machine's the machine's own.
    static bool fits(const DrumTab& tab, int t)
    {
        const int machine = drm::ofTab(tab.machine);
        if (machine < 0) return Sequencer::kindOf(t) == Sequencer::Kind::sampler;
        return Sequencer::kindOf(t) == Sequencer::Kind::machine && drm::machineOfTrack(Sequencer::slotOf(t)) == machine;
    }

    /// @brief No tabs, MAIN shown.
    void clear()
    {
        tabs.clear();
        current = -1;
    }

    /// @brief A name for a new custom tab: "CUSTOM n" with the lowest n not taken.
    std::string customName() const
    {
        for (int n = 1;; ++n) {
            const std::string name = "CUSTOM " + std::to_string(n);
            if (std::none_of(tabs.begin(), tabs.end(), [&](const DrumTab& t) { return t.name == name; }))
                return name;
        }
    }
};
