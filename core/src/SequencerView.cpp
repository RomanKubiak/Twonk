#include "SequencerView.hpp"

#include "Parameters.hpp"
#include "StepGrid.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr float rowGap = 2.0f;
constexpr float propertiesHeight = 152.0f;
constexpr float expandSpeed = 12.0f;

// Parameter layout mirrors App::registerParameters(): index 0 is tempo, then paramsPerTrack per track.
constexpr int paramsPerTrack = 9;
enum TrackParam { pSource, pTune, pDecay, pInstrument, pVariation, pLength, pDivision, pMute, pOutput };
int trackParamIndex(int track, TrackParam which) { return 1 + track * paramsPerTrack + which; }

}

SequencerView::SequencerView(Sequencer& sequencer, Parameters& params)
    : sequencer(sequencer)
    , params(params)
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
        drawProperties(index, panelPos, width);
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

void SequencerView::drawProperties(int index, ImVec2 pos, float width)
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
    Parameter& length = params.at(trackParamIndex(index, pLength));
    std::snprintf(value, sizeof value, "%d", length.intValue());
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (const int delta = Widgets::stepper("length", value, ImVec2(Theme::px(130.0f), controlHeight)))
        length.nudge(delta);
    x += Theme::px(130.0f) + Theme::px(18.0f);

    label(x, y, "DIVISION");
    x += Theme::px(66.0f);
    Parameter& division = params.at(trackParamIndex(index, pDivision));
    for (size_t i = 0; i < Track::divisions.size(); ++i) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::PushID(static_cast<int>(i));
        if (Widgets::button("division", Track::divisions[i].label, ImVec2(Theme::px(62.0f), controlHeight),
                            division.intValue() == static_cast<int>(i)))
            division.set(static_cast<float>(i));
        ImGui::PopID();
        x += Theme::px(62.0f) + Theme::px(4.0f);
    }

    // second row: mute and output
    x = left + pad;
    y += controlHeight + pad;
    Parameter& mute = params.at(trackParamIndex(index, pMute));
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (Widgets::button("mute", "MUTE", ImVec2(Theme::px(90.0f), controlHeight), mute.boolValue()))
        mute.set(mute.boolValue() ? 0.0f : 1.0f);
    x += Theme::px(90.0f) + Theme::px(18.0f);

    label(x, y, "OUT");
    x += Theme::px(36.0f);
    Parameter& output = params.at(trackParamIndex(index, pOutput));
    std::snprintf(value, sizeof value, "%d", output.intValue());
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (const int delta = Widgets::stepper("output", value, ImVec2(Theme::px(120.0f), controlHeight)))
        output.nudge(delta);

    // third row: sound source and its parameters, edited through the parameter model so MIDI /
    // I2C-HUI can automate the same values.
    x = left + pad;
    y += controlHeight + pad;
    Parameter& source = params.at(trackParamIndex(index, pSource));
    label(x, y, "SOURCE");
    x += Theme::px(66.0f);
    for (int s = 0; s < 2; ++s) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::PushID(100 + s);
        if (Widgets::button("src", source.options()[static_cast<size_t>(s)].c_str(),
                            ImVec2(Theme::px(82.0f), controlHeight), source.intValue() == s))
            source.set(static_cast<float>(s));
        ImGui::PopID();
        x += Theme::px(82.0f) + Theme::px(4.0f);
    }
    x += Theme::px(16.0f);

    auto knob = [&](const char* id, const char* name, Parameter& param, float labelW, float stepW) {
        label(x, y, name);
        x += labelW;
        if (param.kind() == ParamKind::option)
            std::snprintf(value, sizeof value, "%s", param.optionLabel());
        else if (param.kind() == ParamKind::real)
            std::snprintf(value, sizeof value, "%d%%", static_cast<int>(std::lround(param.value() * 100.0f)));
        else
            std::snprintf(value, sizeof value, "%d", param.intValue());
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (const int delta = Widgets::stepper(id, value, ImVec2(stepW, controlHeight)))
            param.nudge(delta);
        x += stepW + Theme::px(16.0f);
    };

    if (source.intValue() == 0) {
        knob("tune", "TUNE", params.at(trackParamIndex(index, pTune)), Theme::px(44.0f), Theme::px(118.0f));
        knob("decay", "DECAY", params.at(trackParamIndex(index, pDecay)), Theme::px(52.0f), Theme::px(118.0f));
    } else {
        knob("inst", "INST", params.at(trackParamIndex(index, pInstrument)), Theme::px(40.0f), Theme::px(210.0f));
        knob("var", "VAR", params.at(trackParamIndex(index, pVariation)), Theme::px(38.0f), Theme::px(90.0f));
    }
}
