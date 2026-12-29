#include "ModView.hpp"

#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file ModView.cpp
/// @brief The routes drawn, a row each.

ModView::ModView(ModMatrix& matrix) : matrix(matrix) {}

void ModView::draw(ImVec2 pos, ImVec2 size)
{
    const double now = ImGui::GetTime();
    if (now - drawnAt > 0.5) openedAt = now;
    drawnAt = now;
    if (look && now - openedAt < 3.0) look();   // which controls are connected, for the lists
    const float pad = Theme::px(6.0f);
    const float gap = Theme::px(6.0f);
    const float headH = Theme::px(30.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);
    const float inner = size.x - 2.0f * pad;

    widgets::textLeft(at, ImVec2(at.x + inner * 0.5f, at.y + headH), "MODULATION   SOURCE  x  AMOUNT  ->  DESTINATION",
                      Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    const float addW = Theme::px(110.0f);
    ImGui::SetCursorScreenPos(ImVec2(at.x + inner - addW, at.y));
    const bool full = static_cast<int>(matrix.routes().size()) >= ModMatrix::maxRoutes;
    if (widgets::button("add", "+  ADD", ImVec2(addW, headH), false, full))
        matrix.add();

    // the routes, scrolling when there are more than fit
    const ImVec2 listPos(at.x, at.y + headH + gap);
    const ImVec2 listSize(inner, size.y - 2.0f * pad - headH - gap);
    std::vector<ModMatrix::Route>& routes = matrix.routes();
    if (routes.empty()) {
        widgets::textCentered(listPos, ImVec2(listPos.x + listSize.x, listPos.y + listSize.y),
                              "No routes yet. ADD makes one: an LFO, an envelope, a control or a signal drives a parameter, or the LEDs or the DAC.",
                              Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    const widgets::ScrollStyle scroll;
    ImGui::SetCursorScreenPos(listPos);
    ImGui::BeginChild("routes", listSize, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float rowH = Theme::px(44.0f);
    const float width = listSize.x - scroll.width - gap;
    const float delW = Theme::px(40.0f);
    const float amountW = Theme::px(150.0f);
    const float valueW = Theme::px(46.0f);
    const float endW = (width - amountW - valueW - delW - 4.0f * gap) * 0.5f;

    int removeAt = -1;
    float y = origin.y;
    for (std::size_t r = 0; r < routes.size(); ++r) {
        ModMatrix::Route& route = routes[r];
        ImGui::PushID(static_cast<int>(r));
        float x = origin.x;
        char title[48];

        std::snprintf(title, sizeof title, "MOD %zu  ->  SOURCE", r + 1);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::pathChoice("src", title, route.source, path(route.source), sources, ImVec2(endW, rowH), meter))
            route.lastSource = -1.0f;   // a new source writes at once
        x += endW + gap;

        // the amount, with the route's live output under it
        const float barH = Theme::px(4.0f);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        float amount = route.amount;
        if (widgets::bipolarSlider("amount", ImVec2(amountW, rowH - barH - Theme::px(2.0f)), &amount)) {
            route.amount = amount;
            route.lastSource = -1.0f;
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 bar0(x, y + rowH - barH), bar1(x + amountW, y + rowH);
        draw->AddRectFilled(bar0, bar1, Theme::ink(Theme::idleAlpha), Theme::px(2.0f));
        const bool live = !route.source.empty() && !route.destination.empty();
        if (live)
            draw->AddRectFilled(bar0, ImVec2(x + amountW * route.output, bar1.y), Theme::ink(Theme::enabledAlpha), Theme::px(2.0f));
        x += amountW + gap;
        char value[16];
        std::snprintf(value, sizeof value, "%+.0f%%", static_cast<double>(route.amount * 100.0f));
        widgets::textLeft(ImVec2(x, y), ImVec2(x + valueW, y + rowH), value, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
        x += valueW + gap;

        std::snprintf(title, sizeof title, "MOD %zu  ->  DESTINATION", r + 1);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::pathChoice("dst", title, route.destination, path(route.destination), targets, ImVec2(endW, rowH)))
            route.lastSource = -1.0f;
        x += endW + gap;

        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::button("del", "X", ImVec2(delW, rowH)))
            removeAt = static_cast<int>(r);
        ImGui::PopID();
        y += rowH + gap;
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
    ImGui::Dummy(ImVec2(width, gap));
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        !widgets::pathsOpen() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
        ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
    ImGui::EndChild();
    if (removeAt >= 0)
        matrix.remove(removeAt);
}
