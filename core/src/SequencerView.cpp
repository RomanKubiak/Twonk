#include "SequencerView.hpp"

#include "StepGrid.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr float rowGap = 2.0f;
constexpr float propertiesHeight = 104.0f;
constexpr float expandSpeed = 12.0f;

}

SequencerView::SequencerView(Sequencer& sequencer)
    : sequencer(sequencer)
    , expanded(sequencer.tracks().size(), false)
    , expandAmount(sequencer.tracks().size(), 0.0f)
{
}

void SequencerView::setExpanded(int trackIndex, bool expand, bool animate)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(expanded.size()))
        return;
    expanded[trackIndex] = expand;
    if (!animate)
        expandAmount[trackIndex] = expand ? 1.0f : 0.0f;
}

void SequencerView::draw(ImVec2 pos, ImVec2 size)
{
    const float dt = ImGui::GetIO().DeltaTime;
    for (size_t i = 0; i < expanded.size(); ++i) {
        const float target = expanded[i] ? 1.0f : 0.0f;
        expandAmount[i] += (target - expandAmount[i]) * std::min(1.0f, dt * expandSpeed);
        if (std::abs(target - expandAmount[i]) < 0.002f)
            expandAmount[i] = target;
    }

    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("tracks", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    // full view width: the thin scrollbar sits in the grid's right margin
    const float width = size.x;
    ImVec2 rowPos = ImGui::GetCursorScreenPos();
    rowPos.y += Theme::px(rowGap);

    std::vector<Track>& tracks = sequencer.tracks();
    for (size_t i = 0; i < tracks.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        rowPos.y += drawTrack(tracks[i], static_cast<int>(i), rowPos, width);
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(rowPos);
    ImGui::Dummy(ImVec2(width, Theme::px(rowGap)));

    // touch: dragging anywhere in the list scrolls it (taps were suppressed by Widgets::isTap)
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
        ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);

    ImGui::EndChild();
}

float SequencerView::drawTrack(Track& track, int index, ImVec2 pos, float width)
{
    drawHeader(track, index, pos, width);
    drawSteps(track, pos, width);

    float used = StepGrid::rowHeight(width);
    const float amount = expandAmount[index];
    if (amount > 0.0f) {
        const float panelHeight = Theme::px(propertiesHeight) * amount;
        const ImVec2 panelPos(pos.x, pos.y + used + Theme::px(rowGap));
        ImGui::PushClipRect(panelPos, ImVec2(panelPos.x + width, panelPos.y + panelHeight), true);
        drawProperties(track, panelPos, width);
        ImGui::PopClipRect();
        used += Theme::px(rowGap) + panelHeight;
    }
    return used + Theme::px(rowGap);
}

void SequencerView::drawHeader(Track& track, int index, ImVec2 pos, float width)
{
    const bool open = expanded[index];
    char label[16];
    std::snprintf(label, sizeof label, "%d", index + 1);
    ImGui::SetCursorScreenPos(ImVec2(StepGrid::headerX(pos.x), pos.y));
    if (Widgets::hexOptions("options", ImVec2(StepGrid::cellWidth(width), StepGrid::rowHeight(width)), open, label,
                            track.isMuted()))
        expanded[index] = !open;
}

void SequencerView::drawSteps(Track& track, ImVec2 pos, float width)
{
    const float cellWidth = StepGrid::cellWidth(width);
    const ImVec2 cellSize(cellWidth, StepGrid::rowHeight(width));
    const int firstStep = sequencer.page() * Sequencer::stepsPerPage;

    for (int column = 0; column < Sequencer::stepsPerPage; ++column) {
        const int step = firstStep + column;
        const float x = StepGrid::stepX(pos.x, width, column);
        if (step >= track.length()) {
            // beyond the track length: a faint marker, not editable
            Widgets::hexMarker(ImVec2(x + cellWidth * 0.5f, pos.y + cellSize.y * 0.5f), cellWidth * 0.18f,
                               Theme::ink(Theme::idleAlpha));
            continue;
        }
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
        ImGui::PushID(step);
        const bool grouped = (column / Sequencer::stepsPerBeat) % 2 == 0;
        if (Widgets::hexStep("step", cellSize, track.step(step), track.position() == step, grouped))
            track.toggleStep(step);
        ImGui::PopID();
    }
}

void SequencerView::drawProperties(Track& track, ImVec2 pos, float width)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float left = StepGrid::headerX(pos.x);
    drawList->AddRectFilled(ImVec2(left, pos.y), ImVec2(pos.x + width - StepGrid::margin(),
                                                        pos.y + Theme::px(propertiesHeight)),
                            Theme::ink(Theme::idleAlpha * 0.6f), Theme::px(7.0f));

    const float pad = Theme::px(8.0f);
    const float controlHeight = Theme::px(40.0f);
    const float labelSize = Theme::px(12.0f);
    const ImU32 labelColor = Theme::ink(Theme::labelAlpha);
    char value[32];

    auto label = [&](float x, float y, const char* text) {
        Widgets::textLeft(ImVec2(x, y), ImVec2(x, y + controlHeight), text, labelSize, labelColor);
    };

    // first row: length and division
    float x = left + pad;
    float y = pos.y + pad;
    label(x, y, "LENGTH");
    x += Theme::px(56.0f);
    std::snprintf(value, sizeof value, "%d", track.length());
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (const int delta = Widgets::stepper("length", value, ImVec2(Theme::px(130.0f), controlHeight)))
        track.setLength(track.length() + delta);
    x += Theme::px(130.0f) + Theme::px(18.0f);

    label(x, y, "DIVISION");
    x += Theme::px(66.0f);
    for (size_t i = 0; i < Track::divisions.size(); ++i) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::PushID(static_cast<int>(i));
        if (Widgets::button("division", Track::divisions[i].label, ImVec2(Theme::px(62.0f), controlHeight),
                            track.division() == static_cast<int>(i)))
            track.setDivision(static_cast<int>(i));
        ImGui::PopID();
        x += Theme::px(62.0f) + Theme::px(4.0f);
    }

    // second row: mute, Teensy sample and output
    x = left + pad;
    y += controlHeight + pad;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (Widgets::button("mute", "MUTE", ImVec2(Theme::px(90.0f), controlHeight), track.isMuted()))
        track.setMuted(!track.isMuted());
    x += Theme::px(90.0f) + Theme::px(18.0f);

    label(x, y, "SAMPLE");
    x += Theme::px(56.0f);
    std::snprintf(value, sizeof value, "#%04d", track.sampleTrack());
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (const int delta = Widgets::stepper("sample", value, ImVec2(Theme::px(150.0f), controlHeight)))
        track.setSampleTrack(track.sampleTrack() + delta);
    x += Theme::px(150.0f) + Theme::px(18.0f);

    label(x, y, "OUT");
    x += Theme::px(36.0f);
    std::snprintf(value, sizeof value, "%d", track.output());
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (const int delta = Widgets::stepper("output", value, ImVec2(Theme::px(120.0f), controlHeight)))
        track.setOutput(track.output() + delta);
}
