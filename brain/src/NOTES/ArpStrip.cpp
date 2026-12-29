#include "KeyArp.hpp"

#include "UI/Theme.hpp"
#include "UI/Widgets/Button.hpp"
#include "UI/Widgets/Choice.hpp"
#include "UI/Widgets/Common.hpp"
#include "UI/Widgets/Text.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

/// @file ArpStrip.cpp
/// @brief The strip over a keyboard: the arpeggiator's buttons and choices (KeyArp.hpp).

namespace widgets {

float arpStripHeight() { return Theme::px(34.0f); }

namespace {
/// "-  2.4 Hz  +": a tenth a tap, or on and on while held; the number is dragged sideways (or
/// wheeled), as finely at 0.3 Hz as at 20.
void freeRate(ImVec2 at, ImVec2 size, KeyArp& arp)
{
    const bool steppers = size.x >= 2.5f * size.y;
    const float side = steppers ? size.y : 0.0f;
    const auto stepper = [&](const char* id, const char* label, float x, float by) {
        ImGui::SetCursorScreenPos(ImVec2(x, at.y));
        const bool tapped = button(id, label, ImVec2(side, size.y));
        const float held = ImGui::IsItemActive() ? ImGui::GetIO().MouseDownDuration[0] : 0.0f;
        const bool again = held > 0.4f && static_cast<int>(held * 15.0f) != static_cast<int>((held - ImGui::GetIO().DeltaTime) * 15.0f);
        if (tapped || again) arp.setHz(arp.hz + by);
    };
    if (steppers) {
        stepper("slower", "-", at.x, -0.1f);
        stepper("faster", "+", at.x + size.x - side, 0.1f);
    }
    const ImVec2 a(at.x + side, at.y), b(at.x + size.x - side, at.y + size.y);
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("hz", ImVec2(b.x - a.x, b.y - a.y));
    static float dragged = 0.0f;   // the rate under the finger, between the tenths
    if (ImGui::IsItemActivated()) dragged = arp.hz;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (ImGui::IsItemActive()) {
        const float dx = ImGui::GetIO().MouseDelta.x;
        if (dx != 0.0f) {
            const float px = dx / Theme::px(1.0f);   // a tenth every 6 px at the bottom, 1.5% a pixel higher up
            dragged = std::clamp(dragged + px * std::max(0.1f / 6.0f, dragged * 0.015f), KeyArp::slowest, KeyArp::fastest);
            arp.setHz(dragged);
        }
        dl->AddRectFilled(a, b, Theme::ink(Theme::touchedAlpha * 0.5f));
    } else if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) {
        arp.setHz(arp.hz + (ImGui::GetIO().MouseWheel > 0.0f ? 0.1f : -0.1f));
    }
    dl->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), Theme::ink(Theme::groupAlpha), Theme::px(detail::rounding));
    char t[16];
    std::snprintf(t, sizeof t, "%.1f Hz", static_cast<double>(arp.hz));
    textCentered(a, b, t, ImGui::GetFontSize(), Theme::ink(Theme::textAlpha));
}
}  // namespace

void arpStrip(const char* id, ImVec2 pos, ImVec2 size, KeyArp& arp)
{
    ImGui::PushID(id);
    const float gap = Theme::px(4.0f);
    // on a light bed of its own, readable on any panel
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(pos.x - Theme::px(3.0f), pos.y - Theme::px(3.0f)),
                                              ImVec2(pos.x + size.x + Theme::px(3.0f), pos.y + size.y + Theme::px(3.0f)), Theme::background(), Theme::px(7.0f));
    // ARP LATCH SYNC  - rate +  - mode +  - scale +  OCT
    const float weights[7] = {0.8f, 0.9f, 0.8f, 2.0f, 2.0f, 3.0f, 0.9f};
    float total = 0.0f;
    for (const float w : weights) total += w;
    const float unit = (size.x - gap * 6.0f) / total;
    float x = pos.x;
    int cell = 0;
    const auto next = [&]() {
        const ImVec2 sz(unit * weights[cell], size.y);
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
        x += sz.x + gap;
        ++cell;
        return sz;
    };
    if (button("arp", "ARP", next(), arp.on)) arp.on = !arp.on;
    if (button("hold", "LATCH", next(), arp.hold)) arp.hold = !arp.hold;
    if (button("sync", arp.sync ? "SYNC" : "FREE", next(), arp.sync)) arp.sync = !arp.sync;
    {
        const ImVec2 at(x, pos.y), sz = next();
        if (arp.sync) choice("division", "ARP  ->  STEP", arp.division, KeyArp::divisionCount, [](int d) { return std::string(KeyArp::divisionName(d)); }, sz);
        else freeRate(at, sz, arp);
    }
    choice("mode", "ARP  ->  MODE", arp.mode, KeyArp::modeCount, [](int m) { return std::string(KeyArp::modeName(m)); }, next(), true);
    {
        const ImVec2 sz = next();
        const bool wide = sz.x - 2.0f * sz.y > ImGui::GetFontSize() * 11.0f;   // room for where it is from (and to search for it by)
        choice("scale", "ARP  ->  SCALE FROM THE LOWEST KEY", arp.scale, KeyArp::scaleCount(), [wide](int s) {
            const KeyArp::Scale& scale = KeyArp::scaleAt(s);
            return wide && scale.group[0] ? std::string(scale.group) + " " + scale.name : std::string(scale.name);
        }, sz, true);
    }
    char oct[12];
    std::snprintf(oct, sizeof oct, "OCT %d", std::clamp(arp.octaves, 1, 4));
    if (button("oct", oct, next(), false)) arp.octaves = arp.octaves % 4 + 1;
    ImGui::PopID();
}

KeyboardResult arpKeyboard(const char* id, ImVec2 pos, ImVec2 size, Keyboard& kb, std::bitset<128> lit, KeyArp& arp)
{
    const float strip = arpStripHeight(), gap = Theme::px(4.0f);
    ImGui::PushID(id);
    arpStrip("arp", pos, ImVec2(size.x, strip), arp);
    ImGui::PopID();
    // a controller's note beyond the keys drawn: they move to show it (the arp's own notes move nothing)
    kb.follow = -1;
    for (int n = 0; n < 128; ++n)
        if (lit[static_cast<std::size_t>(n)] && !kb.played[static_cast<std::size_t>(n)]) kb.follow = n;
    kb.played = lit;
    lit |= arp.lit();
    // while the arp has the keys, every finger on them counts (the screen takes ten)
    const bool chord = kb.chord;
    if (arp.takes()) kb.chord = true;
    const KeyboardResult r = keyboard(id, ImVec2(pos.x, pos.y + strip + gap), ImVec2(size.x, size.y - strip - gap), kb, lit);
    kb.chord = chord;
    arp.input(r.held);
    return r;
}

}  // namespace widgets
