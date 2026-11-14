#include "Widgets/Choice.hpp"

#include "Theme.hpp"
#include "Widgets/Button.hpp"
#include "Widgets/Common.hpp"
#include "Widgets/Overlay.hpp"
#include "Widgets/Text.hpp"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace widgets {

namespace {

/// The one list window there can be. A control opens it; the picker draws it on top of
/// everything at the end of the frame; the pick is handed back when the control is next
/// drawn, matched by its ImGui id.
struct Picker {
    ImGuiID owner = 0;                ///< the control that opened it; 0 when closed
    std::string title;
    std::vector<std::string> names;   ///< copied, so the caller need not outlive the frame
    int current = 0;
    bool scrollToCurrent = false;     ///< bring the selected entry into view on opening
    ImGuiID pickedBy = 0;             ///< a pick waiting for its control
    int picked = -1;
};

Picker picker;

}  // namespace

bool choice(const char* id, const char* title, int& index, int count, const ChoiceName& name,
            ImVec2 size, bool wrap)
{
    ImGui::PushID(id);
    const ImGuiID self = ImGui::GetID("choice");
    const int before = index;

    if (picker.pickedBy == self) {
        if (picker.picked >= 0 && picker.picked < count) index = picker.picked;
        picker.pickedBy = 0;
        picker.picked = -1;
    }

    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float buttonWidth = size.y;
    const auto step = [&](int delta) {
        if (count <= 0) return;
        index = wrap ? ((index + delta) % count + count) % count : std::clamp(index + delta, 0, count - 1);
    };
    if (button("minus", "-", ImVec2(buttonWidth, size.y)))
        step(-1);
    ImGui::SameLine(0.0f, 0.0f);
    const ImVec2 middleMin = ImGui::GetCursorScreenPos();
    const ImVec2 middleSize(size.x - 2.0f * buttonWidth, size.y);
    const bool listOpen = picker.owner == self;
    if (ImGui::InvisibleButton("name", middleSize) && isTap() && count > 0) {
        picker.owner = self;
        picker.title = title;
        picker.names.clear();
        picker.names.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) picker.names.push_back(name(i));
        picker.current = index;
        picker.scrollToCurrent = true;
    }
    const bool pressed = ImGui::IsItemActive();
    ImGui::SameLine(0.0f, 0.0f);
    if (button("plus", "+", ImVec2(buttonWidth, size.y)))
        step(1);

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
    if (picker.owner == 0)
        return;
    bool open = true;
    const ImVec4 in = beginOverlay("choicepicker", pos, size, picker.title.c_str(), open);

    // The same list as the presets and the settings devices: rows that are buttons, and a
    // wide scrollbar, which on the touch panel is far easier to drag than the rows.
    const ScrollStyle scroll;
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    ImGui::BeginChild("choicelist", ImVec2(in.z - in.x, in.w - in.y), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();   // scroll-adjusted
    const float gap = Theme::px(6.0f);
    const float rowH = Theme::px(44.0f);
    const float width = in.z - in.x - scroll.width - gap;
    float y = origin.y;
    for (int i = 0; i < static_cast<int>(picker.names.size()); ++i) {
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
    ImGui::SetCursorScreenPos(ImVec2(origin.x, y));   // so the list can actually scroll
    ImGui::Dummy(ImVec2(width, gap));
    ImGui::EndChild();
    ImGui::EndChild();  // overlay

    if (!open)
        picker.owner = 0;
}

}  // namespace widgets
