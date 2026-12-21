#pragma once

#include "NoteSources.hpp"
#include "View.hpp"

/// @file NotesView.hpp
/// @brief The NOTES page: the sources of notes, each instance under a tab of its own.

/// @brief Everything that plays notes, as tabs along the top, added and removed on demand: the
///        piano roll, and any number of 1601s, Schaltwerks, HIVEs and Dark Times (NoteSources).
class NotesView : public View {
public:
    explicit NotesView(NoteSources& sources) : sources(sources) {}

    const char* name() const override { return "NOTES"; }
    const char* alias() const override { return "notes"; }
    TabColours tabColours() const override { return {{IM_COL32(166, 122, 84, 255), IM_COL32(190, 156, 112, 255), IM_COL32(200, 150, 60, 255)}, 3}; }
    LiveTarget liveTarget() const override;
    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief "HIVE", "DARK TIME 2"; a kind of which there is none is added.
    bool selectInside(const char* name) override;
    const char* shownName() const override;
    /// @brief The one under the tab chosen, null for none.
    NoteSource* current() const;

private:
    void choose(const NoteSource& s);

    NoteSources& sources;
    int kind = NoteSource::roll, number = 1;   ///< the tab chosen: by name, as a session may bring others
    float scroll = 0.0f;                       ///< the tabs, when there are more than fit
    bool reveal = true;                        ///< ... the one chosen into view
    bool adding = false;                       ///< the list of what can be added is open
    bool removing = false;                     ///< REMOVE was tapped once: a second tap removes it
    mutable std::string shown;                 ///< @ref shownName's
};
