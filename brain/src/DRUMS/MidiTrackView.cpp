#include "MidiTrackView.hpp"

#include "MIDI/MidiHub.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "TrackParams.hpp"
#include "UI/Widgets.hpp"

#include <cmath>
#include <cstdio>

/// @file MidiTrackView.cpp
/// @brief A MIDI track's properties and its MIDI OUT picker: see MidiTrackView.hpp.

using namespace trackparams;

namespace {

/// @brief A cable-patch green, apart from the sampler's and drum synth's colours.
TrackPalette midiPalette()
{
    TrackPalette p;
    p.on = p.header = p.accent = IM_COL32(26, 150, 128, 255);
    p.backdrop = IM_COL32(232, 242, 239, 255);
    p.off = IM_COL32(214, 228, 224, 255);
    p.offAlt = IM_COL32(197, 215, 210, 255);
    return p;
}

std::string noteName(int key)
{
    static constexpr const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(names[((key % 12) + 12) % 12]) + std::to_string(key / 12 - 1);
}

}  // namespace

MidiTrackView::MidiTrackView(Sequencer& sequencer, Parameters& params)
    : SequencerView(sequencer, params, Sequencer::Kind::midi)
{
}

SequencerView::TrackNames MidiTrackView::trackNames(int index) const
{
    const int destination = params.at(trackParamIndex(index, pMidiDest)).intValue();
    const int channel = params.at(trackParamIndex(index, pMidiChannel)).intValue();
    char sub[32];
    std::snprintf(sub, sizeof sub, "%s CH%d", MidiHub::destinationName(destination), channel);
    return {noteName(params.at(trackParamIndex(index, pMidiNote)).intValue()), sub};
}

const TrackPalette& MidiTrackView::trackPalette(int /*index*/) const
{
    static const TrackPalette palette = midiPalette();
    return palette;
}

// the picker lists what CONFIG > MIDI makes available, and the track's own pick whatever it is
int MidiTrackView::pickerCount(int index) const
{
    return static_cast<int>(MidiHub::outputChoices(params.at(trackParamIndex(index, pMidiDest)).intValue()).size());
}

int MidiTrackView::pickerCurrent(int index) const
{
    const int d = params.at(trackParamIndex(index, pMidiDest)).intValue();
    const std::vector<int> list = MidiHub::outputChoices(d);
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i] == d) return static_cast<int>(i);
    return 0;
}

std::string MidiTrackView::pickerName(int index, int item) const
{
    const std::vector<int> list = MidiHub::outputChoices(params.at(trackParamIndex(index, pMidiDest)).intValue());
    return item >= 0 && item < static_cast<int>(list.size()) ? MidiHub::destinationName(list[static_cast<std::size_t>(item)]) : "";
}

void MidiTrackView::pickerChoose(int index, int item)
{
    const std::vector<int> list = MidiHub::outputChoices(params.at(trackParamIndex(index, pMidiDest)).intValue());
    if (item >= 0 && item < static_cast<int>(list.size()))
        params.at(trackParamIndex(index, pMidiDest)).set(static_cast<float>(list[static_cast<std::size_t>(item)]));
}

void MidiTrackView::drawProperties(int index, ImVec2 pos, ImVec2 size)
{
    if (index < 0 || index >= static_cast<int>(sequencer.tracks().size()))
        return;
    const Theme::AccentScope accent(trackPalette(index).accent);
    const float rowH = Theme::px(34.0f);
    const float gap = Theme::px(8.0f);
    const float labelW = Theme::px(84.0f);
    const ImU32 labelColor = Theme::ink(Theme::labelAlpha);
    auto P = [&](int which) -> Parameter& { return params.at(trackParamIndex(index, which)); };

    const int rows = 2 + commonRows;
    const float boxH = static_cast<float>(rows) * rowH + static_cast<float>(rows - 1) * gap + Theme::px(26.0f);
    const bool beside = size.x >= Theme::px(1150.0f) || size.y < boxH + gap + grooveHeight(size.x);
    const float boxW = beside ? (size.x - gap) * 0.42f : size.x;
    const ImVec4 in = widgets::groupBox(pos, ImVec2(boxW, std::min(size.y, boxH)), "MIDI TRACK");
    const float tw = in.z - in.x;
    float y = in.y;

    // VELOCITY: what a step at full level sends; its own level scales it down
    auto slider = [&](const char* id, const char* label, Parameter& param, const char* value) {
        widgets::textLeft(ImVec2(in.x, y), ImVec2(in.x + labelW, y + rowH), label, Theme::px(12.0f), labelColor);
        const float valueW = Theme::px(64.0f);
        ImGui::SetCursorScreenPos(ImVec2(in.x + labelW, y));
        float t = param.normalized();
        if (widgets::slider(id, ImVec2(tw - labelW - valueW, rowH), &t))
            param.setNormalized(t);
        widgets::textLeft(ImVec2(in.z - valueW + Theme::px(8.0f), y), ImVec2(in.z, y + rowH), value, Theme::px(13.0f),
                          Theme::ink(Theme::textAlpha));
        y += rowH + gap;
    };
    char value[16];
    std::snprintf(value, sizeof value, "%d", P(pMidiVelocity).intValue());
    slider("velocity", "VELOCITY", P(pMidiVelocity), value);
    std::snprintf(value, sizeof value, "%d%%", static_cast<int>(std::lround(P(pMidiGate).value() * 100.0f)));
    slider("gate", "GATE", P(pMidiGate), value);

    drawCommonRows(index, in.x, y, tw);
    if (beside) drawGroove(index, ImVec2(pos.x + boxW + gap, pos.y), ImVec2(size.x - boxW - gap, std::min(size.y, boxH)));
    else drawGroove(index, ImVec2(pos.x, pos.y + boxH + gap), ImVec2(size.x, grooveHeight(size.x)));
}
