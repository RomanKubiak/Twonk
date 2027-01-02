#include "Choice.hpp"

#include "Typing.hpp"

#include "UI/Theme.hpp"
#include "Button.hpp"
#include "Common.hpp"
#include "Overlay.hpp"
#include "PathPicker.hpp"
#include "Text.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>

/// @file Choice.cpp
/// @brief The choice control and the one list window it opens.

namespace widgets {

namespace {

/// The one list window there can be. A control opens it; the picker draws it on top of
/// everything at the end of the frame; the pick is handed back when the control is next
/// drawn, matched by its ImGui id.
struct Picker {
    ImGuiID owner = 0;                ///< the control that opened it; 0 when closed
    ImGuiContext* context = nullptr;  ///< the screen it was opened on: drawn there, not on the other
    std::string title;
    std::vector<std::string> names;   ///< copied, so the caller need not outlive the frame
    int current = 0;
    bool scrollToCurrent = false;     ///< bring the selected entry into view on opening
    ImGuiID pickedBy = 0;             ///< a pick waiting for its control
    int picked = -1;
    std::string query;                ///< the search text; empty shows everything
};

Picker picker;

/// Lists longer than this get a search box: stepping through two thousand parameters, or
/// scrolling them, is no way to find one.
constexpr std::size_t searchFrom = 30;

/// Whether @p text contains @p query, ignoring case.
bool matches(const std::string& text, const std::string& query)
{
    if (query.empty()) return true;
    const auto lower = [](unsigned char c) { return static_cast<char>(std::tolower(c)); };
    return std::search(text.begin(), text.end(), query.begin(), query.end(),
                       [&](char a, char b) { return lower(static_cast<unsigned char>(a)) == lower(static_cast<unsigned char>(b)); })
           != text.end();
}

/// The keyboard beside a long list: a QWERTY, its rows staggered as a real one's, with the
/// digits on top and the characters parameter names use besides letters.
void drawSearchKeys(ImVec2 pos, ImVec2 size, std::string& query)
{
    struct Key { const char* label; float span; };
    struct Row { float indent; std::vector<Key> keys; };   // indent and spans in key widths
    static const std::vector<Row> rows = {
        {0.0f, {{"1", 1}, {"2", 1}, {"3", 1}, {"4", 1}, {"5", 1}, {"6", 1}, {"7", 1}, {"8", 1}, {"9", 1}, {"0", 1}}},
        {0.0f, {{"Q", 1}, {"W", 1}, {"E", 1}, {"R", 1}, {"T", 1}, {"Y", 1}, {"U", 1}, {"I", 1}, {"O", 1}, {"P", 1}}},
        {0.3f, {{"A", 1}, {"S", 1}, {"D", 1}, {"F", 1}, {"G", 1}, {"H", 1}, {"J", 1}, {"K", 1}, {"L", 1}}},
        {0.6f, {{"Z", 1}, {"X", 1}, {"C", 1}, {"V", 1}, {"B", 1}, {"N", 1}, {"M", 1}, {".", 1}, {"DEL", 1.4f}}},
        {0.0f, {{"_", 1}, {"-", 1}, {"SPACE", 5}, {"CLEAR", 3}}},
    };
    constexpr float columns = 10.0f;
    const float gap = Theme::px(4.0f);
    const float fieldH = Theme::px(40.0f);

    // the search text, as it stands
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRect(pos, ImVec2(pos.x + size.x, pos.y + fieldH), Theme::ink(Theme::outlineAlpha), Theme::px(6.0f), Theme::px(1.5f));
    const std::string shown = query.empty() ? std::string("SEARCH") : query + "_";
    textLeft(ImVec2(pos.x + Theme::px(10.0f), pos.y), ImVec2(pos.x + size.x, pos.y + fieldH), shown.c_str(), Theme::px(16.0f),
             Theme::ink(query.empty() ? Theme::labelAlpha : Theme::textAlpha));

    const float keysTop = pos.y + fieldH + gap * 2.0f;
    const float n = static_cast<float>(rows.size());
    const float keyW = (size.x - (columns - 1.0f) * gap) / columns;
    const float keyH = std::min(Theme::px(52.0f), (pos.y + size.y - keysTop - (n - 1.0f) * gap) / n);
    int id = 0;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        float x = pos.x + rows[r].indent * (keyW + gap);
        const float y = keysTop + static_cast<float>(r) * (keyH + gap);
        for (const Key& k : rows[r].keys) {
            const float w = keyW * k.span + gap * (k.span - 1.0f);
            const std::string key = k.label;
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            ImGui::PushID(id++);
            if (button("key", key.c_str(), ImVec2(w, keyH))) {
                if (key == "DEL") { if (!query.empty()) query.pop_back(); }
                else if (key == "CLEAR") query.clear();
                else if (key == "SPACE") query += ' ';
                else query += static_cast<char>(std::tolower(static_cast<unsigned char>(key[0])));
            }
            ImGui::PopID();
            x += w + gap;
        }
    }
}

}  // namespace

namespace {
int lastStep = 0;   ///< see choiceStep
}  // namespace

int choiceStep()
{
    return lastStep;
}

int textKeyboard(ImVec2 pos, ImVec2 size, std::string& text)
{
    const typing::Key::Kind end = typing::append(text);
    drawSearchKeys(pos, size, text);
    return end == typing::Key::enter ? 1 : end == typing::Key::escape ? -1 : 0;
}

bool choice(const char* id, const char* title, int& index, int count, const ChoiceName& name,
            ImVec2 size, bool wrap)
{
    ImGui::PushID(id);
    const ImGuiID self = ImGui::GetID("choice");
    const int before = index;
    lastStep = 0;

    if (picker.pickedBy == self) {
        if (picker.picked >= 0 && picker.picked < count) index = picker.picked;
        picker.pickedBy = 0;
        picker.picked = -1;
    }

    const ImVec2 start = ImGui::GetCursorScreenPos();
    // with no room for the name between - and +, the name has it all and opens the list
    const bool steppers = size.x >= 2.5f * size.y;
    const float buttonWidth = steppers ? size.y : 0.0f;
    const auto step = [&](int delta) {
        if (count <= 0) return;
        lastStep = delta;
        index = wrap ? ((index + delta) % count + count) % count : std::clamp(index + delta, 0, count - 1);
    };
    if (steppers) {
        if (button("minus", "-", ImVec2(buttonWidth, size.y)))
            step(-1);
        ImGui::SameLine(0.0f, 0.0f);
    }
    const ImVec2 middleMin = ImGui::GetCursorScreenPos();
    const ImVec2 middleSize(size.x - 2.0f * buttonWidth, size.y);
    const bool listOpen = picker.owner == self;
    if (ImGui::InvisibleButton("name", middleSize) && isTap() && count > 0) {
        picker.owner = self;
        picker.context = ImGui::GetCurrentContext();
        picker.title = title;
        picker.names.clear();
        picker.names.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) picker.names.push_back(name(i));
        picker.current = index;
        picker.scrollToCurrent = true;
        picker.query.clear();
        picker.pickedBy = 0;   // a pick left over for a control no longer drawn is forgotten
    }
    const bool pressed = ImGui::IsItemActive();
    if (steppers) {
        ImGui::SameLine(0.0f, 0.0f);
        if (button("plus", "+", ImVec2(buttonWidth, size.y)))
            step(1);
    }

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 middleMax(middleMin.x + middleSize.x, middleMin.y + middleSize.y);
    if (pressed || listOpen)  // the name is a button now, so it answers a touch like one
        drawList->AddRectFilled(middleMin, middleMax, Theme::ink(Theme::touchedAlpha * 0.5f));
    drawList->AddRect(start, ImVec2(start.x + size.x, start.y + size.y), Theme::ink(Theme::groupAlpha),
                      Theme::px(detail::rounding));
    const std::string label = count > 0 ? name(std::clamp(index, 0, count - 1)) : std::string();
    textCentered(middleMin, middleMax, label.c_str(), ImGui::GetFontSize(), Theme::ink(Theme::textAlpha));
    ImGui::PopID();
    return index != before;
}

bool combo(const char* id, int& index, int count, const ChoiceName& name, ImVec2 size)
{
    ImGui::PushID(id);
    const int before = index;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + size.x, a.y + size.y);
    if (ImGui::InvisibleButton("box", size) && isTap() && count > 0)
        ImGui::OpenPopup("drop");
    const bool pressed = ImGui::IsItemActive();
    const bool open = ImGui::IsPopupOpen("drop");
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float r = Theme::px(detail::rounding);
    if (pressed || open)
        d->AddRectFilled(a, b, Theme::ink(Theme::touchedAlpha * 0.5f), r);
    d->AddRect(a, b, Theme::ink(Theme::groupAlpha), r);
    // the name, and the arrow at the right: down closed, up open
    const float arrow = std::min(size.y * 0.28f, Theme::px(9.0f));
    const float pad = Theme::px(8.0f);
    const std::string label = count > 0 ? name(std::clamp(index, 0, count - 1)) : std::string();
    textLeft(ImVec2(a.x + pad, a.y), ImVec2(b.x - 2.0f * arrow - pad, b.y), label.c_str(), ImGui::GetFontSize(), Theme::ink(Theme::textAlpha));
    const ImVec2 c(b.x - pad - arrow, (a.y + b.y) * 0.5f);
    if (open)
        d->AddTriangleFilled(ImVec2(c.x - arrow, c.y + arrow * 0.5f), ImVec2(c.x + arrow, c.y + arrow * 0.5f), ImVec2(c.x, c.y - arrow * 0.5f),
                             Theme::ink(Theme::textAlpha));
    else
        d->AddTriangleFilled(ImVec2(c.x - arrow, c.y - arrow * 0.5f), ImVec2(c.x + arrow, c.y - arrow * 0.5f), ImVec2(c.x, c.y + arrow * 0.5f),
                             Theme::ink(Theme::textAlpha));

    // the list: under the box, or above it when it would run off the bottom
    const float rowH = std::max(size.y, Theme::px(34.0f));
    const float gap = Theme::px(2.0f);
    const float listH = static_cast<float>(count) * (rowH + gap) + gap;
    const float screenH = ImGui::GetIO().DisplaySize.y;
    const float y = b.y + listH <= screenH ? b.y : std::max(0.0f, a.y - listH);
    ImGui::SetNextWindowPos(ImVec2(a.x, y));
    ImGui::SetNextWindowSize(ImVec2(size.x, listH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(gap, gap));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, gap));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(0, 0, 0, 0));   // no window behind them: only the options' own rounded boxes
    if (ImGui::BeginPopup("drop", ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoTitleBar)) {
        for (int i = 0; i < count; ++i) {
            ImGui::PushID(i);
            // each option a rounded box of its own: the page's colour under the button's tint, so
            // what lies beneath does not show through, and an outline
            const ImVec2 p0 = ImGui::GetCursorScreenPos(), p1(p0.x + size.x - 2.0f * gap, p0.y + rowH);
            ImDrawList* pd = ImGui::GetWindowDrawList();
            pd->AddRectFilled(p0, p1, Theme::background(), r);
            pd->AddRect(p0, p1, Theme::ink(Theme::outlineAlpha), r);
            if (button("o", name(i).c_str(), ImVec2(size.x - 2.0f * gap, rowH), i == index)) {
                index = i;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    ImGui::PopID();
    return index != before;
}

bool choiceRange(const char* id, const char* title, int& value, int lowest, int highest,
                 const char* format, ImVec2 size)
{
    int index = std::clamp(value, lowest, highest) - lowest;
    const std::string fmt = format;
    if (!choice(id, title, index, highest - lowest + 1, [&](int i) {
            char text[48];
            std::snprintf(text, sizeof text, fmt.c_str(), lowest + i);
            return std::string(text);
        }, size))
        return false;
    value = lowest + index;
    return true;
}

void drawChoicePicker(ImVec2 pos, ImVec2 size)
{
    drawPathPicker(pos, size);
    if (picker.owner == 0 || picker.context != ImGui::GetCurrentContext())
        return;
    bool open = true;
    const ImVec4 in = beginOverlay("choicepicker", pos, size, picker.title.c_str(), open);

    // The same list as the presets and the settings devices: rows that are buttons, and a
    // wide scrollbar, which on the touch panel is far easier to drag than the rows. The
    // scrollbar style is scoped to the list: popped after the overlay's EndChild, ImGui
    // reported the overlay as ending with styles still pushed and drew its error window.
    // a long list gets a search column on the right, and shows only what matches it
    const bool searchable = picker.names.size() > searchFrom;
    float listRight = in.z;
    if (searchable) {
        const float searchW = std::min(Theme::px(440.0f), (in.z - in.x) * 0.55f);   // ten keys a row, each a finger wide
        drawSearchKeys(ImVec2(in.z - searchW, in.y), ImVec2(searchW, in.w - in.y), picker.query);
        listRight = in.z - searchW - Theme::px(12.0f);
    }
    {
        const ScrollStyle scroll;
        ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
        ImGui::BeginChild("choicelist", ImVec2(listRight - in.x, in.w - in.y), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        const ImVec2 origin = ImGui::GetCursorScreenPos();   // scroll-adjusted
        const float gap = Theme::px(6.0f);
        const float rowH = Theme::px(44.0f);
        const float width = listRight - in.x - scroll.width - gap;
        float y = origin.y;
        int shown = 0;
        for (int i = 0; i < static_cast<int>(picker.names.size()); ++i) {
            if (!matches(picker.names[static_cast<std::size_t>(i)], picker.query))
                continue;
            ++shown;
            ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
            ImGui::PushID(i);
            if (button("option", picker.names[static_cast<std::size_t>(i)].c_str(), ImVec2(width, rowH),
                       i == picker.current)) {
                picker.pickedBy = picker.owner;
                picker.picked = i;
                open = false;
            }
            if (i == picker.current && picker.scrollToCurrent) {
                ImGui::SetScrollHereY(0.5f);
                picker.scrollToCurrent = false;
            }
            ImGui::PopID();
            y += rowH + gap;
        }
        if (shown == 0)
            textCentered(ImVec2(origin.x, origin.y), ImVec2(origin.x + width, origin.y + rowH * 2.0f), "NOTHING MATCHES",
                         Theme::px(14.0f), Theme::ink(Theme::labelAlpha));
        ImGui::SetCursorScreenPos(ImVec2(origin.x, y));   // so the list can actually scroll
        ImGui::Dummy(ImVec2(width, gap));
        ImGui::EndChild();
    }
    ImGui::EndChild();  // overlay

    if (!open)
        picker.owner = 0;
}

}  // namespace widgets
