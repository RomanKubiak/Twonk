#include "SessionDialog.hpp"

#include "Session.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Typing.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <utility>

/// @file SessionDialog.cpp
/// @brief The sessions' dialog drawn, with its keyboard.

namespace {

constexpr std::size_t maxNameLength = 24;
constexpr const char* keyRows[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_"};

void timeText(std::int64_t seconds, char* out, std::size_t size)
{
    const std::time_t time = static_cast<std::time_t>(seconds);
    std::tm local{};
    localtime_r(&time, &local);
    std::strftime(out, size, "%d.%m.%Y  %H:%M:%S", &local);
}

}  // namespace

SessionDialog::SessionDialog(Session& session, SessionStore& store)
    : session(session)
    , store(store)
{
}

void SessionDialog::show(Mode newMode)
{
    mode = newMode;
    named = store.active() ? store.sessions() : std::vector<SessionStore::Entry>{};
    autosaved = store.active() ? store.autosaves() : std::vector<SessionStore::Entry>{};
    if (mode == Mode::save)
        name = currentName.empty() ? nextFreeName() : currentName;
}

bool SessionDialog::takeEmptyRequest()
{
    return std::exchange(emptyRequest, false);
}

std::string SessionDialog::takeOpenRequest()
{
    return std::exchange(openRequest, std::string());
}

std::string SessionDialog::nextFreeName() const
{
    char candidate[32];
    for (int i = 1; i < 1000; ++i) {
        std::snprintf(candidate, sizeof candidate, "SESSION-%02d", i);
        if (std::none_of(named.begin(), named.end(), [&](const SessionStore::Entry& e) { return e.name == candidate; }))
            break;
    }
    return candidate;
}

void SessionDialog::draw(ImVec2 pos, ImVec2 size)
{
    if (mode == Mode::closed)
        return;

    // Own child window, submitted last, so it sits over every view.
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("sessiondialog", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::background());

    const float pad = Theme::px(10.0f);
    const float headH = Theme::px(44.0f);
    widgets::textLeft(ImVec2(pos.x + pad, pos.y + pad), ImVec2(pos.x + Theme::px(120.0f), pos.y + pad + headH),
                      mode == Mode::open ? "OPEN" : "SAVE", Theme::px(22.0f), Theme::ink(Theme::textAlpha));

    const float closeW = Theme::px(96.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - closeW, pos.y + pad));
    if (widgets::button("sessionclose", "CANCEL", ImVec2(closeW, headH)))
        mode = Mode::closed;

    // EMPTY is not a file - a clean start, with no tracks at all - so it is offered even
    // with no storage to read from. It sits after where the open tabs go.
    if (mode == Mode::open) {
        const float tabW = Theme::px(130.0f);
        ImGui::SetCursorScreenPos(ImVec2(pos.x + Theme::px(120.0f) + 2.0f * (tabW + Theme::px(6.0f)), pos.y + pad));
        if (widgets::button("empty", "EMPTY", ImVec2(tabW, headH))) {
            emptyRequest = true;
            currentName.clear();
            mode = Mode::closed;
        }
    }

    const ImVec2 bodyPos(pos.x + pad, pos.y + pad + headH + pad);
    const ImVec2 bodySize(size.x - 2.0f * pad, size.y - headH - 3.0f * pad);
    if (!store.active()) {
        widgets::textCentered(bodyPos, ImVec2(bodyPos.x + bodySize.x, bodyPos.y + bodySize.y), "NO STORAGE AVAILABLE",
                              Theme::px(17.0f), Theme::ink(Theme::labelAlpha));
    } else if (mode == Mode::open) {
        // the tabs sit in the header, between the title and CANCEL
        const float tabW = Theme::px(130.0f);
        const float tabX = pos.x + Theme::px(120.0f);
        ImGui::SetCursorScreenPos(ImVec2(tabX, pos.y + pad));
        if (widgets::button("tabsessions", "SESSIONS", ImVec2(tabW, headH), !showAutosaves))
            showAutosaves = false;
        ImGui::SetCursorScreenPos(ImVec2(tabX + tabW + Theme::px(6.0f), pos.y + pad));
        if (widgets::button("tabauto", "AUTOSAVE", ImVec2(tabW, headH), showAutosaves))
            showAutosaves = true;
        drawOpen(bodyPos, bodySize);
    } else if (mode == Mode::save) {
        drawSave(bodyPos, bodySize);
    }
    ImGui::EndChild();
}

int SessionDialog::drawList(const char* id, const std::vector<SessionStore::Entry>& entries, ImVec2 pos, ImVec2 size, bool showTime)
{
    if (entries.empty()) {
        widgets::textCentered(pos, ImVec2(pos.x + size.x, pos.y + size.y), "NOTHING SAVED YET", Theme::px(15.0f),
                              Theme::ink(Theme::labelAlpha));
        return -1;
    }

    int tapped = -1;
    const widgets::ScrollStyle scroll;
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild(id, size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float rowH = Theme::px(44.0f);
    const float gap = Theme::px(5.0f);
    const float rowW = size.x - scroll.width - Theme::px(6.0f);
    const float pad = Theme::px(12.0f);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const SessionStore::Entry& entry = entries[i];
        const ImVec2 rowPos(origin.x, origin.y + static_cast<float>(i) * (rowH + gap));
        ImGui::SetCursorScreenPos(rowPos);
        ImGui::PushID(static_cast<int>(i));
        // a damaged file is listed, so the gap is explained, but cannot be chosen
        if (widgets::button("row", "", ImVec2(rowW, rowH), false, !entry.valid))
            tapped = static_cast<int>(i);
        ImGui::PopID();

        char right[48] = "DAMAGED";
        if (entry.valid && showTime)
            timeText(entry.time, right, sizeof right);
        else if (entry.valid)
            right[0] = '\0';
        char left[48];
        if (entry.seq > 0)
            std::snprintf(left, sizeof left, "#%llu", static_cast<unsigned long long>(entry.seq));
        else
            std::snprintf(left, sizeof left, "%s", entry.name.c_str());
        const ImU32 color = Theme::ink(entry.valid ? Theme::textAlpha : Theme::outlineAlpha);
        const ImVec2 rowMax(rowPos.x + rowW, rowPos.y + rowH);
        widgets::textLeft(ImVec2(rowPos.x + pad, rowPos.y), rowMax, left, Theme::px(15.0f), color);
        const float rightW = widgets::textSize(right, Theme::px(13.0f)).x;
        widgets::textLeft(ImVec2(rowMax.x - pad - rightW, rowPos.y), rowMax, right, Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(entries.size()) * (rowH + gap)));
    ImGui::Dummy(ImVec2(rowW, gap));

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
        ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
    ImGui::EndChild();
    return tapped;
}

void SessionDialog::drawOpen(ImVec2 pos, ImVec2 size)
{
    const std::vector<SessionStore::Entry>& entries = showAutosaves ? autosaved : named;
    const int tapped = drawList(showAutosaves ? "autolist" : "namedlist", entries, pos, size, true);
    if (tapped < 0)
        return;
    const SessionStore::Entry& entry = entries[static_cast<std::size_t>(tapped)];
    openRequest = entry.path;
    if (!showAutosaves)
        currentName = entry.name;
    mode = Mode::closed;
}

void SessionDialog::drawSave(ImVec2 pos, ImVec2 size)
{
    const float gap = Theme::px(10.0f);
    const float listW = size.x * 0.32f;
    const int tapped = drawList("savelist", named, pos, ImVec2(listW, size.y), false);
    if (tapped >= 0)
        name = named[static_cast<std::size_t>(tapped)].name;

    const float x = pos.x + listW + gap;
    const float w = size.x - listW - gap;
    const float fieldH = Theme::px(50.0f);
    const float buttonW = Theme::px(130.0f);

    // name field, with the save button beside it
    const ImVec2 fieldMax(x + w - buttonW - gap, pos.y + fieldH);
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->AddRectFilled(ImVec2(x, pos.y), fieldMax, Theme::ink(Theme::idleAlpha), Theme::px(7.0f));
    list->AddRect(ImVec2(x, pos.y), fieldMax, Theme::ink(Theme::outlineAlpha), Theme::px(7.0f), Theme::px(2.0f));
    const auto key = widgets::typing::append(name, maxNameLength, "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM_");
    const std::string shown = name + "_";
    widgets::textLeft(ImVec2(x + Theme::px(12.0f), pos.y), fieldMax, shown.c_str(), Theme::px(19.0f), Theme::ink(Theme::textAlpha));

    const bool validName = SessionStore::validName(name);
    const bool overwrite = validName && store.exists(name);
    ImGui::SetCursorScreenPos(ImVec2(x + w - buttonW, pos.y));
    if (widgets::button("sessionsave", overwrite ? "OVERWRITE" : "SAVE", ImVec2(buttonW, fieldH), true, !validName) || (key == widgets::typing::Key::enter && validName && !overwrite)) {   // over another: only by the button

        store.save(name, session.capture());
        currentName = name;
        mode = Mode::closed;
    }

    const float keyboardY = pos.y + fieldH + gap;
    drawKeyboard(ImVec2(x, keyboardY), ImVec2(w, pos.y + size.y - keyboardY));
}

void SessionDialog::drawKeyboard(ImVec2 pos, ImVec2 size)
{
    const float gap = Theme::px(4.0f);
    const int rows = static_cast<int>(sizeof keyRows / sizeof keyRows[0]);
    const float keyW = (size.x - 9.0f * gap) / 10.0f;
    const float keyH = (size.y - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows);
    for (int row = 0; row < rows; ++row) {
        const float y = pos.y + static_cast<float>(row) * (keyH + gap);
        int column = 0;
        for (const char* key = keyRows[row]; *key; ++key, ++column) {
            const char label[2] = {*key, '\0'};
            ImGui::SetCursorScreenPos(ImVec2(pos.x + static_cast<float>(column) * (keyW + gap), y));
            ImGui::PushID(*key);
            if (widgets::button("key", label, ImVec2(keyW, keyH)) && name.size() < maxNameLength)
                name += *key;
            ImGui::PopID();
        }
        if (row == rows - 1) {  // the last row is short: delete fills the rest of it
            const float x = pos.x + static_cast<float>(column) * (keyW + gap);
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::button("keydelete", "DEL", ImVec2(pos.x + size.x - x, keyH)) && !name.empty())
                name.pop_back();
        }
    }
}
