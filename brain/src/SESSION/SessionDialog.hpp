#pragma once

#include "SessionStore.hpp"

#include "imgui.h"

#include <string>
#include <vector>

class Session;

/// @file SessionDialog.hpp
/// @brief The touch file browser for opening and saving sessions.

/// @brief Full-screen open and save dialogs.
///
/// Open lists the named sessions or the autosave ring; tapping a row opens it, and EMPTY starts clean. Save lists the
/// named sessions next to a name field and an on-screen keyboard; tapping a row copies its name.
class SessionDialog {
public:
    /// @brief Which dialog is showing.
    enum class Mode { closed, open, save };

    /// @brief Construct over the session state and its files (not owned).
    SessionDialog(Session& session, SessionStore& store);

    /// @brief Show a dialog (re-reads the file lists).
    void show(Mode mode);

    /// @brief Draw the dialog, if one is showing, over everything else.
    void draw(ImVec2 pos, ImVec2 size);

    /// @brief Take the path of the file the user chose to open.
    /// @return The path once, or "" when nothing is waiting.
    std::string takeOpenRequest();

    /// @brief Whether the user chose EMPTY, to start clean.
    /// @return @c true once per choice.
    bool takeEmptyRequest();

private:
    void drawOpen(ImVec2 pos, ImVec2 size);  ///< @brief The open dialog's contents.
    void drawSave(ImVec2 pos, ImVec2 size);  ///< @brief The save dialog's contents.
    /// @brief A scrolling list of @p entries. @return the tapped index, or -1.
    int drawList(const char* id, const std::vector<SessionStore::Entry>& entries, ImVec2 pos, ImVec2 size, bool showTime);
    void drawKeyboard(ImVec2 pos, ImVec2 size);   ///< @brief The name keyboard.
    std::string nextFreeName() const;             ///< @brief The first unused SESSION-NN.

    Session& session;      ///< Captured when saving (not owned).
    SessionStore& store;   ///< The files (not owned).
    Mode mode = Mode::closed;  ///< Current dialog.
    bool showAutosaves = false;  ///< The open dialog lists the ring instead of the named sessions.
    std::vector<SessionStore::Entry> named;      ///< Named sessions, read when the dialog opened.
    std::vector<SessionStore::Entry> autosaved;  ///< Ring entries, read when the dialog opened.
    std::string name;            ///< Text in the save dialog's name field.
    std::string currentName;     ///< Session last opened or saved by name.
    std::string openRequest;     ///< Path waiting for @ref takeOpenRequest.
    bool emptyRequest = false;   ///< EMPTY chosen, waiting for @ref takeEmptyRequest.
};
