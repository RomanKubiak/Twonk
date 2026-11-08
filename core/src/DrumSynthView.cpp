#include "DrumSynthView.hpp"

#include "DrumPresets.hpp"
#include "Parameters.hpp"
#include "Theme.hpp"
#include "TrackParams.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cstddef>

using namespace trackparams;

namespace {

using S = DrumSynth;
constexpr const char* pageNames[] = {"TRACK", "TONE", "MOD", "NOISE"};
constexpr int pageCount = static_cast<int>(sizeof pageNames / sizeof pageNames[0]);

float gapPx() { return Theme::px(8.0f); }

}  // namespace

DrumSynthView::DrumSynthView(Sequencer& sequencer, Parameters& params)
    : SequencerView(sequencer, params, Sequencer::samplerTracks, Sequencer::drumSynthTracks)
{
}

void DrumSynthView::setPage(int newPage)
{
    page = std::clamp(newPage, 0, pageCount - 1);
}

Parameter& DrumSynthView::sound(int index, int param) const
{
    return params.at(trackParamIndex(index, pSynth + param));
}

SequencerView::TrackNames DrumSynthView::trackNames(int index) const
{
    return {DrumPresets::at(pickerCurrent(index)).shortName, "SYN"};
}

const TrackPalette& DrumSynthView::trackPalette(int index) const
{
    return DrumPresets::at(pickerCurrent(index)).palette;
}

int DrumSynthView::pickerCount(int) const
{
    return DrumPresets::count();
}

int DrumSynthView::pickerCurrent(int index) const
{
    return params.at(trackParamIndex(index, pPreset)).intValue();
}

std::string DrumSynthView::pickerName(int, int item) const
{
    return DrumPresets::at(item).name;
}

void DrumSynthView::pickerChoose(int index, int item)
{
    params.at(trackParamIndex(index, pPreset)).set(static_cast<float>(item));
    const DrumPreset& preset = DrumPresets::at(item);
    for (int p = 0; p < S::paramCount; ++p)
        sound(index, p).set(preset.values[static_cast<std::size_t>(p)]);
}

void DrumSynthView::hexParam(int index, int param, ImVec2 pos, ImVec2 size)
{
    Parameter& target = sound(index, param);
    char text[16];
    S::valueText(param, target.value(), text, sizeof text);
    ImGui::SetCursorScreenPos(pos);
    float t = target.normalized();
    if (widgets::hexSlider(S::info(param).id, size, &t, text, S::info(param).label, widgets::Side::bottom))
        target.setNormalized(t);
}

void DrumSynthView::hexRow(int index, const int* list, int count, float x, const ImVec4& in)
{
    const float gap = gapPx();
    const float cellW = (in.z - x - static_cast<float>(count - 1) * gap) / static_cast<float>(count);
    for (int i = 0; i < count; ++i)
        hexParam(index, list[i], ImVec2(x + static_cast<float>(i) * (cellW + gap), in.y), ImVec2(cellW, in.w - in.y));
}

float DrumSynthView::optionGrid(int index, int param, int columns, float width, const ImVec4& in)
{
    Parameter& target = sound(index, param);
    const int count = static_cast<int>(target.options().size());
    const int rows = (count + columns - 1) / columns;
    const float gap = Theme::px(5.0f);
    const float buttonW = (width - static_cast<float>(columns - 1) * gap) / static_cast<float>(columns);
    const float buttonH = (in.w - in.y - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows);
    ImGui::PushID(param);
    for (int i = 0; i < count; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(in.x + static_cast<float>(i % columns) * (buttonW + gap),
                                         in.y + static_cast<float>(i / columns) * (buttonH + gap)));
        ImGui::PushID(i);
        if (widgets::button("option", target.options()[static_cast<std::size_t>(i)].c_str(), ImVec2(buttonW, buttonH),
                            target.intValue() == i))
            target.set(static_cast<float>(i));
        ImGui::PopID();
    }
    ImGui::PopID();
    return in.x + width;
}

void DrumSynthView::drawProperties(int index, ImVec2 pos, ImVec2 size)
{
    const Theme::AccentScope accent(trackPalette(index).accent);
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                                              Theme::ink(Theme::idleAlpha * 0.6f), Theme::px(7.0f));

    const float pad = Theme::px(8.0f);
    const float gap = gapPx();
    const float tabW = Theme::px(84.0f);
    const float tabH = (size.y - 2.0f * pad - static_cast<float>(pageCount - 1) * gap) / static_cast<float>(pageCount);
    for (int i = 0; i < pageCount; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad, pos.y + pad + static_cast<float>(i) * (tabH + gap)));
        ImGui::PushID(i);
        if (widgets::button("page", pageNames[i], ImVec2(tabW, tabH), page == i))
            page = i;
        ImGui::PopID();
    }

    const ImVec2 contentPos(pos.x + pad + tabW + gap, pos.y + pad);
    const ImVec2 contentSize(size.x - 2.0f * pad - tabW - gap, size.y - 2.0f * pad);
    switch (page) {
    case 1: drawTonePage(index, contentPos, contentSize); break;
    case 2: drawModPage(index, contentPos, contentSize); break;
    case 3: drawNoisePage(index, contentPos, contentSize); break;
    default: drawTrackPage(index, contentPos, contentSize); break;
    }
}

void DrumSynthView::drawTrackPage(int index, ImVec2 pos, ImVec2 size)
{
    const ImVec4 in = widgets::groupBox(pos, size, "TRACK");
    const float rowH = Theme::px(34.0f);
    const float gap = gapPx();
    const float width = in.z - in.x;
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    if (widgets::button("pickpreset", DrumPresets::at(pickerCurrent(index)).name.c_str(), ImVec2(width, rowH * 1.4f)))
        pickerOpen = true;
    drawCommonRows(index, in.x, in.y + rowH * 1.4f + gap, width);
}

void DrumSynthView::drawTonePage(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const float rowH = (size.y - gap) * 0.5f;
    {
        const float oscW = (size.x - gap) * 0.52f;
        const ImVec4 osc = widgets::groupBox(pos, ImVec2(oscW, rowH), "OSCILLATOR");
        const float right = optionGrid(index, S::oscShape, 2, Theme::px(100.0f), osc);
        const int oscParams[] = {S::oscPitch, S::oscLevel, S::oscDecay};
        hexRow(index, oscParams, 3, right + gap, osc);

        const ImVec4 amp = widgets::groupBox(ImVec2(pos.x + oscW + gap, pos.y), ImVec2(size.x - oscW - gap, rowH), "AMP ENVELOPE");
        const int ampParams[] = {S::ampAttack, S::ampDecay, S::ampSustain, S::ampRelease};
        hexRow(index, ampParams, 4, amp.x, amp);
    }
    {
        const float y = pos.y + rowH + gap;
        const float pitchW = (size.x - gap) * 0.8f;
        const ImVec4 pitch = widgets::groupBox(ImVec2(pos.x, y), ImVec2(pitchW, rowH), "PITCH ENVELOPE");
        const int pitchParams[] = {S::pitchAmount, S::pitchAttack, S::pitchDecay, S::pitchSustain, S::pitchRelease};
        hexRow(index, pitchParams, 5, pitch.x, pitch);

        const ImVec4 hit = widgets::groupBox(ImVec2(pos.x + pitchW + gap, y), ImVec2(size.x - pitchW - gap, rowH), "TRANSIENT");
        const int clickParams[] = {S::click};
        hexRow(index, clickParams, 1, hit.x, hit);
    }
}

void DrumSynthView::drawModPage(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const float rowH = (size.y - gap) * 0.5f;
    const ImVec4 fm = widgets::groupBox(pos, ImVec2(size.x, rowH), "FM");
    const float fmRight = optionGrid(index, S::fmShape, 3, Theme::px(180.0f), fm);
    const int fmParams[] = {S::fmRatio, S::fmAmount, S::fmDecay, S::fmFeedback};
    hexRow(index, fmParams, 4, fmRight + gap, fm);

    const ImVec4 ring = widgets::groupBox(ImVec2(pos.x, pos.y + rowH + gap), ImVec2(size.x, rowH), "RING MOD");
    const float ringRight = optionGrid(index, S::ringShape, 2, Theme::px(180.0f), ring);
    const int ringParams[] = {S::ringRatio, S::ringAmount};
    hexRow(index, ringParams, 2, ringRight + gap, ring);
}

void DrumSynthView::drawNoisePage(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const float rowH = (size.y - gap) * 0.5f;
    const ImVec4 noise = widgets::groupBox(pos, ImVec2(size.x, rowH), "NOISE");
    const float noiseRight = optionGrid(index, S::noiseType, 2, Theme::px(130.0f), noise);
    const int noiseParams[] = {S::noiseLevel, S::noiseTone, S::noiseDecay, S::noiseBursts, S::noiseGap};
    hexRow(index, noiseParams, 5, noiseRight + gap, noise);

    const float y = pos.y + rowH + gap;
    const float filterW = (size.x - gap) * 0.84f;
    const ImVec4 filter = widgets::groupBox(ImVec2(pos.x, y), ImVec2(filterW, rowH), "FILTER");
    const float filterRight = optionGrid(index, S::filterType, 2, Theme::px(130.0f), filter);
    const int filterParams[] = {S::filterCutoff, S::filterReso, S::filterEnv, S::filterDecay};
    hexRow(index, filterParams, 4, filterRight + gap, filter);

    const ImVec4 out = widgets::groupBox(ImVec2(pos.x + filterW + gap, y), ImVec2(size.x - filterW - gap, rowH), "OUTPUT");
    const int driveParams[] = {S::drive};
    hexRow(index, driveParams, 1, out.x, out);
}
