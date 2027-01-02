#include "PositionBar.hpp"

#include "ARRANGE/Arrange.hpp"

#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file PositionBar.cpp
/// @brief The row that shows where the pattern is.

namespace {

/// Steps covered by the whole bar: every page, end to end.
constexpr int totalSteps = Sequencer::pageCount * Sequencer::stepsPerPage;

}  // namespace

PositionBar::PositionBar(Sequencer& sequencer, const Arrange& song, std::function<void(double)> locate)
    : song(song)
    , locate(std::move(locate))
    , sequencer(sequencer)
{
}

float PositionBar::height()
{
    return Theme::px(20.0f);
}

void PositionBar::draw(ImVec2 pos, float width)
{
    // One strip for the whole pattern rather than a page selector and sixteen dots:
    // four sections, one per page, with the page being edited framed as a window over
    // them and the playhead running through whichever section it is in. Tapping a
    // section moves the window, which is what the old P button did.
    const float pad = Theme::px(3.0f);
    const float gap = Theme::px(3.0f);
    const float margin = Theme::px(6.0f);
    const float barH = height() - pad * 2.0f;
    const float songLength = static_cast<float>(song.length());
    const bool songShown = song.on() && songLength > 0.0f;
    const float usable = (songShown ? width * 0.25f : width) - margin * 2.0f;
    const float sectionW = (usable - gap * static_cast<float>(Sequencer::pageCount - 1)) /
                           static_cast<float>(Sequencer::pageCount);

    const std::int64_t globalStep = sequencer.globalStep();
    const int at = globalStep < 0 ? -1 : static_cast<int>(globalStep % totalSteps);
    const int playingPage = at < 0 ? -1 : at / Sequencer::stepsPerPage;
    const int editPage = sequencer.page();

    ImDrawList* draw = ImGui::GetWindowDrawList();

    for (int p = 0; p < Sequencer::pageCount; ++p) {
        const float x = pos.x + margin + static_cast<float>(p) * (sectionW + gap);
        const ImVec2 a(x, pos.y + pad);
        const ImVec2 b(x + sectionW, pos.y + pad + barH);

        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(p);
        const widgets::detail::Touch touch = widgets::detail::touchItem("page", ImVec2(sectionW, barH));
        ImGui::PopID();
        if (touch.tapped) sequencer.setPage(p);

        draw->AddRectFilled(a, b, Theme::ink(touch.held ? Theme::touchedAlpha : Theme::idleAlpha),
                            Theme::px(3.0f));

        // the beats, so a glance tells you where in the page the playhead is
        for (int beat = 1; beat < Sequencer::stepsPerPage / Sequencer::stepsPerBeat; ++beat) {
            const float bx = a.x + sectionW * static_cast<float>(beat) /
                             static_cast<float>(Sequencer::stepsPerPage / Sequencer::stepsPerBeat);
            draw->AddLine(ImVec2(bx, a.y + Theme::px(3.0f)), ImVec2(bx, b.y - Theme::px(3.0f)),
                          Theme::ink(Theme::idleAlpha * 1.8f), 1.0f);
        }

        // how far through this section the playhead has got
        if (p == playingPage) {
            const float t = static_cast<float>(at % Sequencer::stepsPerPage) /
                            static_cast<float>(Sequencer::stepsPerPage);
            draw->AddRectFilled(a, ImVec2(a.x + sectionW * t, b.y), Theme::accent(0.30f),
                                Theme::px(3.0f));
            const float hx = a.x + sectionW * t;
            draw->AddRectFilled(ImVec2(hx, a.y), ImVec2(hx + Theme::px(2.0f), b.y),
                                Theme::accent(Theme::enabledAlpha), 1.0f);
        }

        char label[4];
        std::snprintf(label, sizeof label, "%d", p + 1);
        widgets::textCentered(a, b, label, Theme::baseFontSize * 0.58f,
                              p == editPage ? Theme::ink(Theme::textAlpha)
                                            : Theme::ink(Theme::labelAlpha));

        // the window: which page the editor below is showing
        if (p == editPage)
            draw->AddRect(ImVec2(a.x - Theme::px(1.0f), a.y - Theme::px(1.0f)),
                          ImVec2(b.x + Theme::px(1.0f), b.y + Theme::px(1.0f)),
                          Theme::accent(Theme::enabledAlpha), Theme::px(4.0f), Theme::px(2.0f));
    }

    if (songShown) {   // the song from end to end: a tap or a drag goes there
        const float x = pos.x + width * 0.25f, w = width * 0.75f - margin;
        const ImVec2 a(x, pos.y + pad), b(x + w, pos.y + pad + barH);
        ImGui::SetCursorScreenPos(a);
        ImGui::InvisibleButton("song", ImVec2(w, barH));
        if (ImGui::IsItemDeactivated() && locate) locate(std::floor(static_cast<double>(std::clamp((ImGui::GetIO().MousePos.x - x) / w, 0.0f, 1.0f) * songLength) / Arrange::bar) * Arrange::bar);
        draw->AddRectFilled(a, b, Theme::ink(Theme::idleAlpha), Theme::px(3.0f));
        const auto xOf = [&](double t) { return x + w * static_cast<float>(std::clamp(t / static_cast<double>(songLength), 0.0, 1.0)); };
        if (song.cycle) draw->AddRectFilled(ImVec2(xOf(song.cycleFrom), a.y), ImVec2(xOf(song.cycleTo), b.y), Theme::accent(0.18f));
        const int bars = static_cast<int>(static_cast<double>(songLength) / Arrange::bar), every = std::max(1, static_cast<int>(std::ceil(static_cast<float>(bars) * Theme::px(26.0f) / w / 4.0f)) * 4);
        for (int k = 0; k < bars; k += every) {
            const float bx = xOf(k * Arrange::bar);
            draw->AddLine(ImVec2(bx, a.y), ImVec2(bx, b.y), Theme::ink(Theme::idleAlpha * 1.8f), 1.0f);
            char n[12];
            std::snprintf(n, sizeof n, "%d", k + 1);
            widgets::text(ImVec2(bx + Theme::px(3.0f), a.y + Theme::px(1.0f)), n, Theme::baseFontSize * 0.5f, Theme::ink(Theme::labelAlpha));
        }
        for (const Arrange::Marker& m : song.song.markers) draw->AddRectFilled(ImVec2(xOf(m.at), a.y), ImVec2(xOf(m.at) + Theme::px(3.0f), b.y), IM_COL32(255, 226, 52, 220));
        const double at = song.heard();
        const float hx = xOf(at >= 0.0 ? at : song.cursor);
        draw->AddRectFilled(ImVec2(hx, a.y), ImVec2(hx + Theme::px(3.0f), b.y), at >= 0.0 ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::textAlpha), 1.0f);
    }

    draw->AddLine(ImVec2(pos.x, pos.y + height() - 1.0f),
                  ImVec2(pos.x + width, pos.y + height() - 1.0f),
                  Theme::ink(Theme::idleAlpha), 1.0f);
}
