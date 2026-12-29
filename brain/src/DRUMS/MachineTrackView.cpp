#include "MachineTrackView.hpp"

#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "TrackParams.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cstdio>

/// @file MachineTrackView.cpp
/// @brief A drum machine track's names and properties: see MachineTrackView.hpp.

using namespace trackparams;

namespace {

/// @brief The TR-707's front: its orange pads on its two greys.
TrackPalette tr707Palette()
{
    TrackPalette p;
    p.on = p.header = p.accent = IM_COL32(238, 98, 34, 255);
    p.backdrop = IM_COL32(222, 222, 217, 255);
    p.off = IM_COL32(194, 195, 190, 255);
    p.offAlt = IM_COL32(168, 170, 166, 255);
    return p;
}
/// @brief The HR-16:B's: its red on black, the pads pale.
TrackPalette hr16bPalette()
{
    TrackPalette p;
    p.on = p.header = p.accent = IM_COL32(204, 34, 62, 255);
    p.backdrop = IM_COL32(214, 214, 224, 255);
    p.off = IM_COL32(182, 183, 198, 255);
    p.offAlt = IM_COL32(152, 154, 174, 255);
    return p;
}
/// @brief The R-100's: the green of its lamps on its steel.
TrackPalette r100Palette()
{
    TrackPalette p;
    p.on = p.header = p.accent = IM_COL32(20, 140, 116, 255);
    p.backdrop = IM_COL32(212, 219, 222, 255);
    p.off = IM_COL32(180, 190, 196, 255);
    p.offAlt = IM_COL32(150, 162, 170, 255);
    return p;
}
/// @brief The RY30's: the violet of its print on its graphite.
TrackPalette ry30Palette()
{
    TrackPalette p;
    p.on = p.header = p.accent = IM_COL32(112, 78, 196, 255);
    p.backdrop = IM_COL32(214, 212, 222, 255);
    p.off = IM_COL32(184, 181, 196, 255);
    p.offAlt = IM_COL32(155, 151, 171, 255);
    return p;
}
/// @brief MACHINA's: the neon cyan of its panel, on the night's blue greys.
TrackPalette machinaPalette()
{
    TrackPalette p;
    p.on = p.header = p.accent = IM_COL32(16, 142, 176, 255);
    p.backdrop = IM_COL32(210, 214, 226, 255);
    p.off = IM_COL32(178, 184, 202, 255);
    p.offAlt = IM_COL32(148, 155, 178, 255);
    return p;
}

}  // namespace

MachineTrackView::MachineTrackView(Sequencer& sequencer, Parameters& params) : SequencerView(sequencer, params, Sequencer::Kind::machine) {}

SequencerView::TrackNames MachineTrackView::trackNames(int index) const
{
    const int slot = Sequencer::slotOf(index);
    const drm::Sound* sound = drm::soundOf(slot);
    return sound ? TrackNames{sound->name, drm::list[drm::machineOfTrack(slot)].name} : TrackNames{"-", ""};
}

const TrackPalette& MachineTrackView::trackPalette(int index) const
{
    static const TrackPalette palettes[drm::machines] = {tr707Palette(), hr16bPalette(), r100Palette(), ry30Palette(), machinaPalette()};
    return palettes[std::clamp(drm::machineOfTrack(Sequencer::slotOf(index)), 0, drm::machines - 1)];
}

void MachineTrackView::drawProperties(int index, ImVec2 pos, ImVec2 size)
{
    if (index < 0 || index >= static_cast<int>(sequencer.tracks().size()) || !drm::soundOf(Sequencer::slotOf(index)))
        return;
    const Theme::AccentScope accent(trackPalette(index).accent);
    const float rowH = Theme::px(34.0f), gap = Theme::px(8.0f), labelW = Theme::px(84.0f);
    const int slot = Sequencer::slotOf(index);
    const drm::Machine& machine = drm::list[drm::machineOfTrack(slot)];

    const int rows = 2 + commonRows;
    const float boxH = static_cast<float>(rows) * rowH + static_cast<float>(rows - 1) * gap + Theme::px(26.0f);
    const bool beside = size.x >= Theme::px(1150.0f) || size.y < boxH + gap + grooveHeight(size.x);
    const float boxW = beside ? (size.x - gap) * 0.42f : size.x;
    const ImVec4 in = widgets::groupBox(pos, ImVec2(boxW, std::min(size.y, boxH)), machine.name);
    const float tw = in.z - in.x;
    float y = in.y;
    // VELOCITY: what a step at full level hits with; its own level scales it down
    Parameter& velocity = params.at(trackParamIndex(index, pMachineVelocity));
    widgets::textLeft(ImVec2(in.x, y), ImVec2(in.x + labelW, y + rowH), "VELOCITY", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    const float valueW = Theme::px(64.0f);
    ImGui::SetCursorScreenPos(ImVec2(in.x + labelW, y));
    float t = velocity.normalized();
    if (widgets::slider("velocity", ImVec2(tw - labelW - valueW, rowH), &t)) velocity.setNormalized(t);
    char value[16];
    std::snprintf(value, sizeof value, "%d", velocity.intValue());
    widgets::textLeft(ImVec2(in.z - valueW + Theme::px(8.0f), y), ImVec2(in.z, y + rowH), value, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
    y += rowH + gap;
    ImGui::SetCursorScreenPos(ImVec2(in.x, y));
    if (widgets::button("hit", "HIT", ImVec2(Theme::px(120.0f), rowH)) && audition) audition(index);
    const std::string where = machine.routed ? std::string("ITS OUTPUT IS SET ON THE PANEL") : std::string("COMES OUT OF ") + machine.outs[drm::soundOf(slot)->out].name;
    widgets::textLeft(ImVec2(in.x + Theme::px(136.0f), y), ImVec2(in.z, y + rowH), where.c_str(), Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    y += rowH + gap;

    drawCommonRows(index, in.x, y, tw);
    if (beside) drawGroove(index, ImVec2(pos.x + boxW + gap, pos.y), ImVec2(size.x - boxW - gap, std::min(size.y, boxH)));
    else drawGroove(index, ImVec2(pos.x, pos.y + boxH + gap), ImVec2(size.x, grooveHeight(size.x)));
}
