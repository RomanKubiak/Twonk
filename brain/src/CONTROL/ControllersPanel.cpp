#include "ControllersPanel.hpp"

#include "Bluetooth.hpp"
#include "AUDIO/BtHeadphones.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cstdio>

/// @file ControllersPanel.cpp
/// @brief The BLUETOOTH tab drawn.

void ControllersPanel::draw(ImVec2 pos, ImVec2 size)
{
    if (!bluetooth || !pads) return;
    bluetooth->want();
    const float gap = Theme::px(16.0f);
    const float left = std::min(size.x * 0.5f, Theme::px(860.0f));
    drawFound(pos, ImVec2(left, size.y));
    float y = pos.y;
    const float right = pos.x + left + gap, width = size.x - left - gap;
    if (headphones && headphones->status().phase != BtHeadphones::Phase::off) y = drawHeadphones(ImVec2(right, y), width, 0.0f) + Theme::px(14.0f);
    drawPads(ImVec2(right, y), ImVec2(width, pos.y + size.y - y));
}

float ControllersPanel::drawHeadphones(ImVec2 at, float width, float labelW)
{
    const BtHeadphones::Status s = headphones->status();
    const float small = Theme::px(12.0f), rowH = Theme::px(34.0f), x = at.x + labelW, valueW = Theme::px(60.0f);
    char line[200];
    const char* name = s.name.empty() ? s.address.c_str() : s.name.c_str();
    if (s.phase == BtHeadphones::Phase::playing)
        std::snprintf(line, sizeof line, "%s: PLAYING THE MASTER   %u Hz   ABOUT %.0f ms LATE   %u GAPS", name, s.rate, static_cast<double>(s.delayMs), s.gaps);
    else if (!s.error.empty()) std::snprintf(line, sizeof line, "%s: CONNECTED, BUT NO SOUND: %s", name, s.error.c_str());
    else std::snprintf(line, sizeof line, "%s: NOT CONNECTED. Switch them on; they play as soon as they are.", name);
    widgets::textLeft(ImVec2(x + Theme::px(6.0f), at.y), ImVec2(at.x + width, at.y + Theme::px(22.0f)), line, small,
                      s.error.empty() ? Theme::ink(Theme::textAlpha) : Theme::accent(Theme::enabledAlpha));
    at.y += Theme::px(24.0f);
    const float nameW = labelW > 0.0f ? 0.0f : Theme::px(60.0f);
    widgets::textLeft(ImVec2(labelW > 0.0f ? at.x : x + Theme::px(6.0f), at.y), ImVec2(x + nameW + labelW, at.y + rowH), "LEVEL", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    float level = headphones->levelNow();
    ImGui::SetCursorScreenPos(ImVec2(x + nameW, at.y));
    if (widgets::slider("btlevel", ImVec2(width - labelW - nameW - valueW, rowH), &level)) headphones->setLevel(level);
    std::snprintf(line, sizeof line, "%.0f %%", static_cast<double>(level) * 100.0);
    widgets::textLeft(ImVec2(at.x + width - valueW + Theme::px(8.0f), at.y), ImVec2(at.x + width, at.y + rowH), line, small, Theme::ink(Theme::textAlpha));
    return at.y + rowH + Theme::px(4.0f);
}

void ControllersPanel::drawFound(ImVec2 pos, ImVec2 size)
{
    const Bluetooth::State s = bluetooth->state();
    const float rowH = Theme::px(40.0f), gap = Theme::px(6.0f), small = Theme::px(12.0f), text = Theme::px(14.0f);
    float y = pos.y;
    ImGui::SetCursorScreenPos(ImVec2(pos.x, y));
    if (widgets::button("scan", s.scanning ? "STOP" : "SCAN", ImVec2(Theme::px(120.0f), rowH), s.scanning, !s.ready)) bluetooth->scan(!s.scanning);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + Theme::px(126.0f), y));
    if (widgets::button("all", "SHOW ALL DEVICES", ImVec2(Theme::px(190.0f), rowH), all)) all = !all;
    widgets::textLeft(ImVec2(pos.x + Theme::px(330.0f), y), ImVec2(pos.x + size.x, y + rowH),
                      !s.ready && s.message.empty() ? "Waiting for Bluetooth" : s.message.c_str(), Theme::px(13.0f),
                      s.failed ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::textAlpha));
    y += rowH + gap;
    widgets::textLeft(ImVec2(pos.x, y), ImVec2(pos.x + size.x, y + Theme::px(22.0f)),
                      "Controller or headphones: hold the button that pairs them till they blink, then SCAN and PAIR.",
                      small, Theme::ink(Theme::labelAlpha));
    y += Theme::px(22.0f) + gap;

    ImGui::SetCursorScreenPos(ImVec2(pos.x, y));
    ImGui::BeginChild("btfound", ImVec2(size.x, pos.y + size.y - y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = size.x - Theme::px(20.0f), cardH = Theme::px(52.0f), buttonW = Theme::px(130.0f);
    float at = origin.y;
    int hidden = 0, shown = 0;
    for (const Bluetooth::Device& d : s.devices) {
        if (!all && !d.controller && !d.headphones) { ++hidden; continue; }
        if (all && d.name.empty() && !d.paired) { ++hidden; continue; }   // a street full of nameless beacons
        ++shown;
        ImGui::PushID(d.address.c_str());
        const ImVec2 a(origin.x, at), b(origin.x + width, at + cardH);
        dl->AddRectFilled(a, b, Theme::ink(d.connected ? 0.12f : 0.05f), Theme::px(6.0f));
        const float textW = width - 2.0f * (buttonW + gap) - Theme::px(20.0f);
        widgets::textLeft(ImVec2(a.x + Theme::px(12.0f), a.y + Theme::px(5.0f)), ImVec2(a.x + textW, a.y + Theme::px(27.0f)),
                          d.name.empty() ? "(no name)" : d.name.c_str(), text, Theme::ink(Theme::textAlpha));
        char line[96];
        const char* kind = d.headphones ? "headphones   " : "";
        if (d.rssi && !d.connected) std::snprintf(line, sizeof line, "%s%s   %s   %d dBm", kind, d.address.c_str(), d.paired ? "paired" : "new", d.rssi);
        else std::snprintf(line, sizeof line, "%s%s   %s", kind, d.address.c_str(), d.connected ? "connected" : d.paired ? "paired" : "new");
        widgets::textLeft(ImVec2(a.x + Theme::px(12.0f), a.y + Theme::px(27.0f)), ImVec2(a.x + textW, a.y + Theme::px(47.0f)), line, small, Theme::ink(Theme::labelAlpha));
        const bool busy = !s.busy.empty();
        const ImVec2 bs(buttonW, cardH - 2.0f * gap);
        ImGui::SetCursorScreenPos(ImVec2(b.x - gap - buttonW, a.y + gap));
        if (s.busy == d.address) {
            widgets::button("busy", "...", bs, true, true);
        } else if (!d.paired) {
            if (widgets::button("pair", "PAIR", bs, false, busy)) bluetooth->pair(d.address);
        } else {
            if (widgets::button("link", d.connected ? "DISCONNECT" : "CONNECT", bs, d.connected, busy)) {
                const bool mine = headphones && headphones->status().address == d.address;
                if (d.connected && mine) headphones->leave();   // or they are fetched back
                if (d.connected) bluetooth->disconnect(d.address);
                else bluetooth->connect(d.address);
            }
            ImGui::SetCursorScreenPos(ImVec2(b.x - 2.0f * (gap + buttonW), a.y + gap));
            const bool sure = forgetting == d.address;
            if (widgets::button("forget", sure ? "FORGET?" : "FORGET", bs, sure, busy)) {   // twice
                if (sure && headphones && headphones->status().address == d.address) headphones->choose({}, {});
                if (sure) bluetooth->forget(d.address);
                forgetting = sure ? std::string() : d.address;
            }
        }
        ImGui::PopID();
        at += cardH + gap;
    }
    if (shown == 0 || hidden > 0) {
        char line[96];
        if (hidden > 0) std::snprintf(line, sizeof line, "%d other device%s not shown%s", hidden, hidden == 1 ? "" : "s", all ? " (without a name)" : "");
        else std::snprintf(line, sizeof line, "%s", s.scanning ? "Nothing yet" : "Nothing known: SCAN looks for controllers and headphones");
        widgets::textLeft(ImVec2(origin.x, at), ImVec2(origin.x + width, at + Theme::px(26.0f)), line, small, Theme::ink(Theme::labelAlpha));
        at += Theme::px(26.0f);
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, at - origin.y));
    ImGui::EndChild();
}

void ControllersPanel::drawPads(ImVec2 pos, ImVec2 size)
{
    pads->read(list, version);
    const float small = Theme::px(12.0f), rowH = Theme::px(30.0f), gap = Theme::px(6.0f);
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("btpads", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = size.x - Theme::px(20.0f);
    float y = origin.y;
    if (list.empty()) {
        widgets::textLeft(ImVec2(origin.x, y), ImVec2(origin.x + width, y + Theme::px(40.0f)), "No controller connected", Theme::px(14.0f), Theme::ink(Theme::labelAlpha));
        y += Theme::px(40.0f);
    }
    const int columns = std::max(1, static_cast<int>(width / Theme::px(240.0f)));
    const float cw = (width - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    for (const BtPads::Device& d : list) {
        char title[160];
        std::snprintf(title, sizeof title, "%s   %zu MOD SOURCES", d.name.c_str(), d.controls.size());
        widgets::textLeft(ImVec2(origin.x, y), ImVec2(origin.x + width, y + Theme::px(28.0f)), title, Theme::px(15.0f), Theme::ink(Theme::textAlpha));
        y += Theme::px(30.0f);
        for (std::size_t i = 0; i < d.controls.size(); ++i) {
            const BtPads::Control& c = d.controls[i];
            const int column = static_cast<int>(i) % columns;
            if (i > 0 && column == 0) y += rowH + gap;
            const ImVec2 a(origin.x + (cw + gap) * static_cast<float>(column), y), b(a.x + cw, y + rowH);
            dl->AddRectFilled(a, b, Theme::ink(0.06f), Theme::px(5.0f));
            if (c.value > 0.0f) dl->AddRectFilled(a, ImVec2(a.x + cw * c.value, b.y), Theme::accent(Theme::enabledAlpha * 0.5f), Theme::px(5.0f));
            widgets::textLeft(ImVec2(a.x + Theme::px(8.0f), a.y), ImVec2(b.x - Theme::px(44.0f), b.y), c.label.c_str(), small, Theme::ink(Theme::textAlpha));
            char v[8];
            std::snprintf(v, sizeof v, c.button ? "%.0f" : "%.2f", static_cast<double>(c.value));
            const ImVec2 vs = widgets::textSize(v, small);
            widgets::text(ImVec2(b.x - Theme::px(8.0f) - vs.x, a.y + (rowH - vs.y) * 0.5f), v, small, Theme::ink(Theme::labelAlpha));
        }
        y += rowH + Theme::px(16.0f);
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, y - origin.y));
    ImGui::EndChild();
}
