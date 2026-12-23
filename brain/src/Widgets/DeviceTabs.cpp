#include "Widgets/DeviceTabs.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>

/// @file DeviceTabs.cpp
/// @brief The tabs of a page whose devices come and go.
namespace widgets {

namespace {
constexpr ImU32 band = IM_COL32(190, 156, 112, 255);
}

float DeviceTabs::height() { return Theme::px(40.0f); }

void DeviceTabs::draw(const char* id, ImVec2 pos, float width, const std::vector<Tab>& tabs, int now, const char* removable, float keep)
{
    tapped = -1;
    removed = false;
    const float pad = Theme::px(6.0f), h = Theme::px(34.0f), addW = Theme::px(100.0f), removeW = Theme::px(210.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::PushID(id);
    // the tabs, then + ADD; at the right REMOVE for the one shown. More than fit: narrower, then dragged along
    const float room = width - keep - removeW - addW - 4.0f * pad;
    const float count = static_cast<float>(std::max<std::size_t>(1, tabs.size()));
    const float w = std::clamp(room / count - pad, Theme::px(116.0f), Theme::px(140.0f));
    const float total = static_cast<float>(tabs.size()) * (w + pad), over = std::max(0.0f, total - room);
    const float left = pos.x + pad, top0 = pos.y + pad * 0.5f;
    if (reveal && now >= 0) {
        const float at = static_cast<float>(now) * (w + pad);
        if (at < scroll) scroll = at;
        if (at + w > scroll + room) scroll = at + w - room;
    }
    reveal = false;
    scroll = std::clamp(scroll, 0.0f, over);
    d->PushClipRect(ImVec2(left, pos.y), ImVec2(left + std::max(0.0f, room), top0 + h), true);
    for (std::size_t k = 0; k < tabs.size(); ++k) {
        const ImVec2 at(left + static_cast<float>(k) * (w + pad) - scroll, top0);
        const float seen0 = std::max(at.x, left), seen1 = std::min(at.x + w, left + room);
        if (seen1 - seen0 < Theme::px(8.0f)) continue;
        ImGui::SetCursorScreenPos(ImVec2(seen0, at.y));
        ImGui::PushID(static_cast<int>(8600 + k));
        if (ImGui::InvisibleButton("tab", ImVec2(seen1 - seen0, h)) && isTap()) tapped = static_cast<int>(k);
        const bool pressed = ImGui::IsItemActive();
        if (pressed && over > 0.0f) scroll -= ImGui::GetIO().MouseDelta.x;
        const bool on = static_cast<int>(k) == now && !adding;
        const ImU32 fill = on ? band : Theme::mix(Theme::background(), band, pressed ? 0.5f : 0.2f);
        d->AddRectFilled(at, ImVec2(at.x + w, at.y + h), fill, Theme::px(6.0f));
        textCentered(at, ImVec2(at.x + w, at.y + h), tabs[k].name.c_str(), Theme::px(14.0f), on ? Theme::contrastOn(band) : Theme::ink(Theme::textAlpha));
        if (tabs[k].lamp > 0)
            d->AddCircleFilled(ImVec2(at.x + w - Theme::px(8.0f), at.y + Theme::px(8.0f)), Theme::px(4.0f),
                               tabs[k].lamp > 1 ? IM_COL32(40, 190, 100, 255) : Theme::ink(Theme::outlineAlpha));
        ImGui::PopID();
    }
    d->PopClipRect();
    ImGui::SetCursorScreenPos(ImVec2(left + std::min(total, room), top0));
    if (button("add", "+ ADD", ImVec2(addW, h), adding)) {
        adding = !adding;
        removing = false;
    }
    if (!adding && removable) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + width - keep - pad - removeW, top0));
        const std::string label = removing ? "REMOVE " + std::string(removable) + "?" : "REMOVE";
        if (button("remove", label.c_str(), ImVec2(removeW, h), removing)) {
            removed = removing;
            removing = !removing;
        }
    }
    d->AddLine(ImVec2(pos.x, pos.y + height() - 1.0f), ImVec2(pos.x + width, pos.y + height() - 1.0f), Theme::mix(Theme::background(), band, 0.6f), Theme::px(2.0f));
    ImGui::PopID();
}

int DeviceTabs::drawAdd(ImVec2 at, ImVec2 area, const char* title, const std::vector<Kind>& kinds)
{
    int chosenKind = -1;
    float y = at.y + Theme::px(20.0f);
    textLeft(ImVec2(at.x + Theme::px(20), y), ImVec2(at.x + area.x, y + Theme::px(24)), title, Theme::px(16.0f), Theme::ink(Theme::labelAlpha));
    y += Theme::px(40.0f);
    for (std::size_t k = 0; k < kinds.size(); ++k) {
        const ImVec2 size(Theme::px(220.0f), Theme::px(48.0f));
        if (kinds[k].can) {
            ImGui::SetCursorScreenPos(ImVec2(at.x + Theme::px(20), y));
            ImGui::PushID(static_cast<int>(k));
            if (button("kind", kinds[k].name.c_str(), size)) chosenKind = static_cast<int>(k);
            ImGui::PopID();
        } else {
            textCentered(ImVec2(at.x + Theme::px(20), y), ImVec2(at.x + Theme::px(20) + size.x, y + size.y), kinds[k].name.c_str(), Theme::px(15.0f), Theme::ink(Theme::labelAlpha));
        }
        textLeft(ImVec2(at.x + Theme::px(260), y), ImVec2(at.x + area.x, y + size.y), kinds[k].what.c_str(), Theme::px(15.0f), Theme::ink(Theme::textAlpha));
        y += Theme::px(56.0f);
    }
    return chosenKind;
}

}  // namespace widgets
