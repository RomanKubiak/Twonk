#pragma once

#include "DarkTime.hpp"
#include "DarkTimeView.hpp"
#include "View.hpp"

#include <array>
#include <vector>

class Parameters;
class SequenceView;

/// @file NotesView.hpp
/// @brief The NOTES page: the sources of notes, each instance under a tab of its own.

/// @brief Everything that plays notes, as tabs along the top, added and removed on demand: the
///        piano roll, the two 1601s, the Schaltwerk, the HIVE, and up to four
///        Dark Times. A source that is not on the page does not play; its settings stay (they
///        are parameters), so adding it again brings it back as it was.
///
/// The tabs are "notes.tab.N" parameters, so a session keeps them; a session from before them
/// opens on the roll, the 1601s, the Schaltwerk and the HIVE.
class NotesView : public View {
public:
    /// @brief What a tab can be (its parameter's value).
    enum Kind : int {
        none = 0, roll, arp1, arp2, schaltwerk, hive,
        chipRetired,     ///< was CHIP, now a tab of the bottom bar again: ignored
        darkTime = 10,   ///< + unit (0 - 3)
    };
    static constexpr int maxTabs = 16;

    NotesView(Parameters& params, View& roll, SequenceView& sequences, View& hive, std::array<DarkTime, DarkTime::units>& darkTimes);

    static void registerParameters(Parameters& params);

    const char* name() const override { return "NOTES"; }
    const char* alias() const override { return "notes"; }
    TabColours tabColours() const override { return {{IM_COL32(166, 122, 84, 255), IM_COL32(190, 156, 112, 255), IM_COL32(200, 150, 60, 255)}, 3}; }
    LiveTarget liveTarget() const override;
    void draw(ImVec2 pos, ImVec2 size) override;
    bool selectInside(const char* name) override;
    const char* shownName() const override;

    /// @brief The tabs from the parameters, once a frame (before the scheduler asks @ref has).
    void refresh();
    bool has(int kind) const;          ///< @brief A tab of it is on the page: it plays.
    static const char* kindName(int kind);

private:
    void add(int kind);
    void remove(std::size_t tab);
    void writeTabs();
    View* viewOf(int kind) const;

    Parameters& params;
    View& rollPage;
    SequenceView& sequences;
    View& hivePage;
    std::array<DarkTime, DarkTime::units>& darkTimes;
    DarkTimeView darkTimeView;
    std::vector<int> tabs;
    std::size_t current = 0;
    bool adding = false;      ///< the list of what can be added is open
    int removing = -1;        ///< the tab whose REMOVE was tapped once: a second tap removes it
};
