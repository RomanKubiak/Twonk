#include "DrumSynthView.hpp"

#include "BLAST/BlastDrum.hpp"
#include "DrumPresets.hpp"
#include "CORE/Parameters.hpp"
#include "RACKATTACK/RackDrum.hpp"
#include "UI/Theme.hpp"
#include "TrackParams.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstddef>
#include <cstdio>

/// @file DrumSynthView.cpp
/// @brief A drum synth track's properties, model by model: see DrumSynthView.hpp.

using namespace trackparams;

namespace {

using S = DrumSynth;
constexpr const char* attackPages[] = {"TRACK", "OSC", "MIX", "FILTER", "ENV", "LFO"};
constexpr const char* blastPages[] = {"TRACK", "VOICE", "MOD", "FX"};
constexpr const char* geonkickPages[] = {"TRACK", "MAIN", "OSC 1", "OSC 2", "OSC 3"};
constexpr const char* weirdPages[] = {"TRACK", "SOUND"};
constexpr const char* bellPages[] = {"TRACK", "BELL"};
constexpr const char* meshPages[] = {"TRACK", "MESH"};
constexpr const char* acousticPages[] = {"TRACK", "DRUM", "SHELL"};
constexpr int attackPageCount = sizeof attackPages / sizeof attackPages[0];
constexpr int blastPageCount = sizeof blastPages / sizeof blastPages[0];
constexpr int geonkickPageCount = sizeof geonkickPages / sizeof geonkickPages[0];
constexpr int weirdPageCount = sizeof weirdPages / sizeof weirdPages[0];
constexpr int bellPageCount = sizeof bellPages / sizeof bellPages[0];
constexpr int meshPageCount = sizeof meshPages / sizeof meshPages[0];
constexpr int acousticPageCount = sizeof acousticPages / sizeof acousticPages[0];
constexpr int maxPages = attackPageCount > blastPageCount ? attackPageCount : blastPageCount;

// the ATTACK controls, by section, in the RackAttack's order
constexpr int raOsc1[] = {S::raO1Shape, S::raO1Pitch, S::raO1Fine, S::raO1Start, S::raO1PitchMod, S::raO1PitchSrc, S::raO1PitchCtl, S::raO1PitchCtlSrc};
constexpr int raOsc2[] = {S::raO2Shape, S::raO2Pitch, S::raO2Fine, S::raO2Start, S::raO2PitchMod, S::raO2PitchSrc, S::raO2PitchCtl, S::raO2PitchCtlSrc};
constexpr int raFmBox[] = {S::raFm, S::raFmMod, S::raFmSrc, S::raFmCtl, S::raFmCtlSrc};
constexpr int raMixer[] = {S::raMix1, S::raMix2, S::raRing};
constexpr int raOsc2Level[] = {S::raO2Mod, S::raO2Src, S::raO2Ctl, S::raO2CtlSrc};
constexpr int raCrack[] = {S::raCrackMix, S::raCrackSpeed, S::raCrackLength};
constexpr int raFilter[] = {S::raFilterType, S::raCutoff, S::raReso, S::raDrive, S::raKeytrack};
constexpr int raCut1[] = {S::raCut1Mod, S::raCut1Src, S::raCut1Ctl, S::raCut1CtlSrc};
constexpr int raCut2[] = {S::raCut2Mod, S::raCut2Src, S::raCut2Ctl, S::raCut2CtlSrc};
constexpr int raEnv1[] = {S::raE1Attack, S::raE1Decay, S::raE1Sustain, S::raE1Release, S::raE1Shape};
constexpr int raEnv2[] = {S::raE2Attack, S::raE2Decay, S::raE2Sustain, S::raE2Release, S::raE2Shape};
constexpr int raAmp[] = {S::raVolume, S::raVolMod, S::raVolSrc, S::raTranspose};
constexpr int raPanBox[] = {S::raPan, S::raPanMod, S::raPanSrc, S::raPanCtl, S::raPanCtlSrc};
constexpr int raLfo1[] = {S::raL1Speed, S::raL1Shape, S::raL1Sync, S::raL1OneShot};
constexpr int raLfo2[] = {S::raL2Speed, S::raL2Shape, S::raL2Sync, S::raL2Mod, S::raL2CtlSrc};

template <std::size_t n>
constexpr int countOf(const int (&)[n]) { return static_cast<int>(n); }

float gapPx() { return Theme::px(8.0f); }

}  // namespace

DrumSynthView::DrumSynthView(Sequencer& sequencer, Parameters& params)
    : SequencerView(sequencer, params, Sequencer::Kind::drumSynth)
{
}

void DrumSynthView::setPage(int newPage)
{
    page = std::clamp(newPage, 0, maxPages - 1);
}

int DrumSynthView::pageCount(int index) const
{
    switch (model(index)) {
    case S::modelBlast: return blastPageCount;
    case S::modelGeonkick: return geonkickPageCount;
    case S::modelWeirdDrums: return weirdPageCount;
    case S::modelBell: return bellPageCount;
    case S::modelMesh: return meshPageCount;
    case S::modelAcoustic: return acousticPageCount;
    default: return attackPageCount;
    }
}

int DrumSynthView::model(int index) const
{
    return std::clamp(sound(index, S::model).intValue(), 0, S::modelCount - 1);
}

Parameter& DrumSynthView::sound(int index, int param) const
{
    return params.at(trackParamIndex(index, pSynth + param));
}

bool DrumSynthView::blast(int index) const
{
    return sound(index, S::model).intValue() == S::modelBlast;
}

void DrumSynthView::modelBar(int index, float x, float y, float width, float height)
{
    // two wide buttons, each opening its list over the page: MODEL, then the model's own presets
    const float gap = gapPx();
    const float modelW = (width - gap) * 0.42f;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const std::string modelText = "MODEL:  " + S::info(S::model).options[static_cast<std::size_t>(model(index))];
    if (widgets::button("pickmodel", modelText.c_str(), ImVec2(modelW, height))) {
        modelPicker = true;
        pickerOpen = true;
        pickerGroup = -1;
    }
    if (static bool demo = std::getenv("TWONK_DRUM_MODELS") != nullptr; demo) modelPicker = pickerOpen = true, demo = false;   // open on it (screenshots)
    // a sound from another model's (the model switched under it) is CUSTOM
    const std::vector<int>& list = modelPresets(index);
    const int now = presetIndex(index);
    const std::string presetText = "PRESET:  " + (std::find(list.begin(), list.end(), now) != list.end() ? DrumPresets::at(now).name : std::string("CUSTOM"));
    ImGui::SetCursorScreenPos(ImVec2(x + modelW + gap, y));
    if (widgets::button("pickpreset", presetText.c_str(), ImVec2(width - modelW - gap, height))) {
        modelPicker = false;
        pickerOpen = true;
        pickerGroup = -1;
    }
}

int DrumSynthView::presetIndex(int index) const
{
    return params.at(trackParamIndex(index, pPreset)).intValue();
}

namespace {

/// @brief A model's presets in table order, and the groups the picker files them in.
struct ModelIndex {
    std::vector<int> presets;          ///< Table indexes.
    std::vector<std::string> groups;   ///< Names, in the order they first come.
    std::vector<int> groupOf;          ///< For each of @ref presets.
};

/// @brief The index of @p model's presets, built once (the table never changes).
const ModelIndex& modelIndex(int model)
{
    static const std::vector<ModelIndex> indexes = [] {
        std::vector<ModelIndex> all(S::modelCount);
        for (int i = 0; i < DrumPresets::count(); ++i) {
            const DrumPreset& preset = DrumPresets::at(i);
            ModelIndex& index = all[static_cast<std::size_t>(std::clamp(static_cast<int>(preset.values[S::model] + 0.5f), 0, S::modelCount - 1))];
            const std::string group = preset.group.empty() ? "BASIC" : preset.group;
            auto at = std::find(index.groups.begin(), index.groups.end(), group);
            if (at == index.groups.end())
                at = index.groups.insert(index.groups.end(), group);
            index.presets.push_back(i);
            index.groupOf.push_back(static_cast<int>(at - index.groups.begin()));
        }
        return all;
    }();
    return indexes[static_cast<std::size_t>(std::clamp(model, 0, S::modelCount - 1))];
}

}  // namespace

const std::vector<int>& DrumSynthView::modelPresets(int index) const
{
    return modelIndex(sound(index, S::model).intValue()).presets;
}

std::string DrumSynthView::pickerListKey(int index) const
{
    if (modelPicker) return "drummodel";
    return "preset." + std::to_string(sound(index, S::model).intValue());
}

int DrumSynthView::pickerGroupCount(int index) const
{
    if (modelPicker) return 0;
    return static_cast<int>(modelIndex(sound(index, S::model).intValue()).groups.size());
}

std::string DrumSynthView::pickerGroupName(int index, int group) const
{
    const ModelIndex& model = modelIndex(sound(index, S::model).intValue());
    return group >= 0 && group < static_cast<int>(model.groups.size()) ? model.groups[static_cast<std::size_t>(group)] : std::string();
}

int DrumSynthView::pickerGroupOf(int index, int item) const
{
    const ModelIndex& model = modelIndex(sound(index, S::model).intValue());
    return item >= 0 && item < static_cast<int>(model.groupOf.size()) ? model.groupOf[static_cast<std::size_t>(item)] : 0;
}

SequencerView::TrackNames DrumSynthView::trackNames(int index) const
{
    return {DrumPresets::at(presetIndex(index)).shortName, "SYN"};
}

const TrackPalette& DrumSynthView::trackPalette(int index) const
{
    return DrumPresets::at(presetIndex(index)).palette;
}

int DrumSynthView::pickerCount(int index) const
{
    if (modelPicker) return S::modelCount;
    return static_cast<int>(modelPresets(index).size());
}

int DrumSynthView::pickerCurrent(int index) const
{
    if (modelPicker) return model(index);
    const std::vector<int>& list = modelPresets(index);
    const auto at = std::find(list.begin(), list.end(), presetIndex(index));
    return at == list.end() ? -1 : static_cast<int>(at - list.begin());
}

std::string DrumSynthView::pickerName(int index, int item) const
{
    if (modelPicker) {   // each with what it is
        static constexpr const char* what[S::modelCount] = {"RACKATTACK", "OPL3 FM", "KICK LAB", "ONE OSC + NOISE", "808 COWBELL", "PHYSICAL", "REAL KIT"};
        return item >= 0 && item < S::modelCount ? S::info(S::model).options[static_cast<std::size_t>(item)] + "  -  " + what[item] : std::string();
    }
    const std::vector<int>& list = modelPresets(index);
    return item >= 0 && item < static_cast<int>(list.size()) ? DrumPresets::at(list[static_cast<std::size_t>(item)]).name : std::string();
}

void DrumSynthView::pickerChoose(int index, int item)
{
    if (modelPicker) {   // the model, then its presets
        if (item < 0 || item >= S::modelCount) return;
        sound(index, S::model).set(static_cast<float>(item));
        modelPicker = false;
        return;
    }
    const std::vector<int>& list = modelPresets(index);
    if (item < 0 || item >= static_cast<int>(list.size())) return;
    const int chosen = list[static_cast<std::size_t>(item)];
    params.at(trackParamIndex(index, pPreset)).set(static_cast<float>(chosen));
    const DrumPreset& preset = DrumPresets::at(chosen);
    for (int p = 0; p < S::paramCount; ++p)
        sound(index, p).set(preset.values[static_cast<std::size_t>(p)]);
    if (audition) audition(index);   // heard at once: the picker stays open for the next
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
    // room for it all (the big display): one view, no pages
    if (size.x >= Theme::px(1300.0f) && size.y >= Theme::px(620.0f)) {
        drawAll(index, ImVec2(pos.x + pad, pos.y + pad), ImVec2(size.x - 2.0f * pad, size.y - 2.0f * pad));
        return;
    }
    const int pages = pageCount(index) + 1;   // the last: GROOVE
    page = std::min(page, pages - 1);
    const float tabW = Theme::px(84.0f);
    const float tabH = (size.y - 2.0f * pad - static_cast<float>(pages - 1) * gap) / static_cast<float>(pages);
    for (int i = 0; i < pages; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad, pos.y + pad + static_cast<float>(i) * (tabH + gap)));
        ImGui::PushID(i);
        const char* const* names = model(index) == S::modelBlast      ? blastPages
                                 : model(index) == S::modelGeonkick   ? geonkickPages
                                 : model(index) == S::modelWeirdDrums ? weirdPages
                                 : model(index) == S::modelBell       ? bellPages
                                 : model(index) == S::modelMesh       ? meshPages
                                 : model(index) == S::modelAcoustic   ? acousticPages
                                                                      : attackPages;
        if (widgets::button("drumpage", i == pages - 1 ? "GROOVE" : names[i], ImVec2(tabW, tabH), page == i))
            page = i;
        ImGui::PopID();
    }

    ImVec2 contentPos(pos.x + pad + tabW + gap, pos.y + pad);
    ImVec2 contentSize(size.x - 2.0f * pad - tabW - gap, size.y - 2.0f * pad);
    if (page == pages - 1) {
        drawGroove(index, contentPos, ImVec2(contentSize.x, std::min(contentSize.y, Theme::px(380.0f))));
        return;
    }
    if (page == 1) {   // the instrument's first page: its model and preset above its sound
        const float barH = Theme::px(34.0f) * 1.4f;
        modelBar(index, contentPos.x, contentPos.y, contentSize.x, barH);
        contentPos.y += barH + gap;
        contentSize.y -= barH + gap;
    }
    if (model(index) == S::modelGeonkick && page > 0) {
        drawGeonkickPanel(index, contentPos, contentSize, page - 1);
        return;
    }
    if (model(index) == S::modelWeirdDrums && page > 0) {
        drawWeirdPanel(index, contentPos, contentSize);
        return;
    }
    if (model(index) == S::modelAcoustic && page > 0) {
        drawAcousticPanel(index, contentPos, contentSize, page - 1);
        return;
    }
    if (model(index) == S::modelMesh && page > 0) {
        drawMeshPanel(index, contentPos, contentSize);
        return;
    }
    if (model(index) == S::modelBell && page > 0) {
        drawBellPanel(index, contentPos, contentSize);
        return;
    }
    if (blast(index) && page > 0) {
        if (page == 1) drawBlastVoicePage(index, contentPos, contentSize);
        else if (page == 2) drawBlastModPage(index, contentPos, contentSize);
        else drawBlastFxPage(index, contentPos, contentSize);
        return;
    }
    if (page > 0)
        drawAttackPage(index, page, contentPos, contentSize);
    else
        drawTrackPage(index, contentPos, contentSize);
}

void DrumSynthView::knobRow(int index, const int* list, int count, float x0, float x1, float y0, float y1, bool silver)
{
    if (count <= 0) return;
    const float cell = (x1 - x0) / static_cast<float>(count);
    const float kw = std::min(cell, Theme::px(104.0f));
    const float kh = std::min(y1 - y0, kw * 1.45f);
    const float ky = y0 + (y1 - y0 - kh) * 0.5f;
    for (int i = 0; i < count; ++i) {
        Parameter& target = sound(index, list[i]);
        char text[16];
        S::valueText(list[i], target.value(), text, sizeof text);
        float t = target.normalized();
        ImGui::SetCursorScreenPos(ImVec2(x0 + cell * static_cast<float>(i) + (cell - kw) * 0.5f, ky));
        ImGui::PushID(list[i]);
        if (widgets::knob("k", ImVec2(kw, kh), &t, S::info(list[i]).label, text, silver ? widgets::KnobStyle::silver : widgets::KnobStyle::dark, false))
            target.setNormalized(t);
        ImGui::PopID();
    }
}

void DrumSynthView::drawEnvelope(int index, int which, ImVec2 p0, ImVec2 p1)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p0, p1, Theme::ink(Theme::idleAlpha * 0.9f), Theme::px(5.0f));
    const int base = which == 0 ? S::raE1Attack : S::raE2Attack;
    const float a = RackDrum::attackSeconds(sound(index, base).value());
    const float dc = RackDrum::decaySeconds(sound(index, base + 1).value());
    const float s = std::clamp(sound(index, base + 2).value() / 127.0f, 0.0f, 1.0f);
    const float releaseValue = sound(index, base + 3).value();
    const float r = releaseValue > 0.0f ? RackDrum::decaySeconds(releaseValue) : (s > 0.0f ? dc : 0.0f);
    const float shape = std::clamp(sound(index, base + 4).value() / 127.0f, 0.0f, 1.0f);
    // the held stretch: as long as a step's gate, drawn as a share of the rest so it stays in view
    const float hold = s > 0.001f ? 0.25f * (a + dc + r) : 0.0f;
    const float total = std::max(0.001f, a + dc + hold + r);
    const float inset = Theme::px(8.0f);
    const ImVec2 g0(p0.x + inset, p0.y + inset + Theme::px(12.0f)), g1(p1.x - inset, p1.y - inset);
    const auto at = [&](float time, float level) {
        return ImVec2(g0.x + (g1.x - g0.x) * time / total, g1.y - (g1.y - g0.y) * std::clamp(level, 0.0f, 1.0f));
    };
    // the decay curves as the voice has them: exponential, linear, inverse, cosine, morphed
    const auto curve = [shape](float progress) {
        const float e = (std::pow(10.0f, -3.0f * (1.0f - progress)) - 0.001f) / 0.999f;
        const float i = (1.0f - std::pow(10.0f, -3.0f * progress)) / 0.999f;
        const float c = progress * progress * (3.0f - 2.0f * progress);
        if (shape < 1.0f / 3.0f) return e + (progress - e) * shape * 3.0f;
        if (shape < 2.0f / 3.0f) return progress + (i - progress) * (shape - 1.0f / 3.0f) * 3.0f;
        return i + (c - i) * (shape - 2.0f / 3.0f) * 3.0f;
    };
    d->AddLine(ImVec2(g0.x, g1.y), ImVec2(g1.x, g1.y), Theme::ink(Theme::outlineAlpha), 1.0f);
    constexpr int steps = 96;
    ImVec2 points[steps + 1];
    for (int i = 0; i <= steps; ++i) {
        const float time = total * static_cast<float>(i) / steps;
        float level;
        if (time < a) level = time / a;
        else if (time < a + dc) level = s + (1.0f - s) * curve(1.0f - (time - a) / dc);
        else if (time < a + dc + hold) level = s;
        else level = r > 0.0f ? s * curve(1.0f - (time - a - dc - hold) / r) : 0.0f;
        points[i] = at(time, level);
    }
    for (int i = 0; i < steps; ++i)   // the area under it, then the line
        d->AddQuadFilled(points[i], points[i + 1], ImVec2(points[i + 1].x, g1.y), ImVec2(points[i].x, g1.y), Theme::accent(0.18f));
    d->AddPolyline(points, steps + 1, Theme::accent(1.0f), Theme::px(2.0f));
    char text[64];
    std::snprintf(text, sizeof text, which == 0 ? "ENV 1   %.0fms" : "ENV 2 (AMP)   %.0fms", static_cast<double>(a + dc) * 1000.0);
    widgets::textLeft(ImVec2(p0.x + inset, p0.y + Theme::px(2.0f)), ImVec2(p1.x - inset, p0.y + Theme::px(18.0f)), text, Theme::px(11.0f),
                      Theme::ink(Theme::labelAlpha));
}

void DrumSynthView::boxRow(int index, const ParamBox* boxes, int count, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    int cells = 0;
    for (int b = 0; b < count; ++b) cells += boxes[b].count;
    const float unit = (size.x - gap * static_cast<float>(count - 1)) / static_cast<float>(std::max(1, cells));
    float x = pos.x;
    for (int b = 0; b < count; ++b) {
        const float w = unit * static_cast<float>(boxes[b].count);
        const ImVec4 in = widgets::groupBox(ImVec2(x, pos.y), ImVec2(w, size.y), boxes[b].title);
        ImGui::PushID(b);
        hexRow(index, boxes[b].params, boxes[b].count, in.x, in);
        ImGui::PopID();
        x += w + gap;
    }
}

void DrumSynthView::drawAttackPage(int index, int which, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const float rowH = (size.y - gap) * 0.5f;
    const ImVec2 rowSize(size.x, rowH);
    const ImVec2 second(pos.x, pos.y + rowH + gap);
    ImGui::PushID(which);
    switch (which) {
    case 1: {
        const ParamBox top[] = {{"OSCILLATOR 1", raOsc1, countOf(raOsc1)}};
        const ParamBox bottom[] = {{"OSCILLATOR 2", raOsc2, countOf(raOsc2)}};
        boxRow(index, top, 1, pos, rowSize);
        ImGui::PushID("b");
        boxRow(index, bottom, 1, second, rowSize);
        ImGui::PopID();
        break;
    }
    case 2: {
        const ParamBox top[] = {{"FM (OSC 2 > OSC 1)", raFmBox, countOf(raFmBox)}, {"MIXER", raMixer, countOf(raMixer)}};
        const ParamBox bottom[] = {{"OSC 2 LEVEL MOD", raOsc2Level, countOf(raOsc2Level)}, {"CRACK", raCrack, countOf(raCrack)}};
        boxRow(index, top, 2, pos, rowSize);
        ImGui::PushID("b");
        boxRow(index, bottom, 2, second, rowSize);
        ImGui::PopID();
        break;
    }
    case 3: {
        const ParamBox top[] = {{"FILTER", raFilter, countOf(raFilter)}};
        const ParamBox bottom[] = {{"CUTOFF MOD 1", raCut1, countOf(raCut1)}, {"CUTOFF MOD 2", raCut2, countOf(raCut2)}};
        boxRow(index, top, 1, pos, rowSize);
        ImGui::PushID("b");
        boxRow(index, bottom, 2, second, rowSize);
        ImGui::PopID();
        break;
    }
    case 4: {
        const ParamBox top[] = {{"ENVELOPE 1", raEnv1, countOf(raEnv1)}, {"ENVELOPE 2 (AMP)", raEnv2, countOf(raEnv2)}};
        const ParamBox bottom[] = {{"AMP", raAmp, countOf(raAmp)}, {"PAN", raPanBox, countOf(raPanBox)}};
        boxRow(index, top, 2, pos, rowSize);
        ImGui::PushID("b");
        boxRow(index, bottom, 2, second, rowSize);
        ImGui::PopID();
        break;
    }
    default: {
        const ParamBox top[] = {{"LFO 1", raLfo1, countOf(raLfo1)}};
        const ParamBox bottom[] = {{"LFO 2", raLfo2, countOf(raLfo2)}};
        boxRow(index, top, 1, pos, rowSize);
        ImGui::PushID("b");
        boxRow(index, bottom, 1, second, rowSize);
        ImGui::PopID();
        break;
    }
    }
    ImGui::PopID();
}

void DrumSynthView::drawAll(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const float rowH = Theme::px(34.0f);
    // the track: LEN, DIVISION and MIDI OUT, its GROOVE beside it
    const float trackH = static_cast<float>(commonRows) * (rowH + Theme::px(8.0f)) + Theme::px(30.0f) - Theme::px(8.0f);
    {
        const float trackW = (size.x - gap) * 0.36f;
        const ImVec4 in = widgets::groupBox(pos, ImVec2(trackW, trackH), "TRACK");
        drawCommonRows(index, in.x, in.y, in.z - in.x);
        drawGroove(index, ImVec2(pos.x + trackW + gap, pos.y), ImVec2(size.x - trackW - gap, trackH));
    }
    // the instrument: its model and preset, then its sound
    const float barH = rowH * 1.4f;
    modelBar(index, pos.x, pos.y + trackH + gap, size.x, barH);
    const float top = pos.y + trackH + gap + barH + gap;
    if (model(index) == S::modelGeonkick) {
        drawGeonkickPanel(index, ImVec2(pos.x, top), ImVec2(size.x, pos.y + size.y - top));
        return;
    }
    if (model(index) == S::modelWeirdDrums) {
        drawWeirdPanel(index, ImVec2(pos.x, top), ImVec2(size.x, pos.y + size.y - top));
        return;
    }
    if (model(index) == S::modelAcoustic) {
        drawAcousticPanel(index, ImVec2(pos.x, top), ImVec2(size.x, pos.y + size.y - top));
        return;
    }
    if (model(index) == S::modelMesh) {
        drawMeshPanel(index, ImVec2(pos.x, top), ImVec2(size.x, pos.y + size.y - top));
        return;
    }
    if (model(index) == S::modelBell) {
        drawBellPanel(index, ImVec2(pos.x, top), ImVec2(size.x, pos.y + size.y - top));
        return;
    }
    const float boxH = (pos.y + size.y - top - gap) * 0.5f;
    // a row of boxes, each as wide as what it holds: knobs, an option column, a graph
    struct Box {
        const char* title;
        int options;          ///< an option parameter shown as a column of buttons, or -1
        int optionColumns;
        float optionW;
        const int* knobs;
        int count;
        int env[5];           ///< an envelope to draw over its knobs: attack, decay, sustain, release, amount (-1: none)
    };
    const auto row = [&](float y, const Box* boxes, int n) {
        float units = 0.0f;
        for (int b = 0; b < n; ++b) units += static_cast<float>(std::max(1, boxes[b].count)) + boxes[b].optionW / Theme::px(100.0f);
        const float unit = (size.x - gap * static_cast<float>(n - 1)) / units;
        float x = pos.x;
        for (int b = 0; b < n; ++b) {
            const Box& box = boxes[b];
            const float w = unit * (static_cast<float>(std::max(1, box.count)) + box.optionW / Theme::px(100.0f));
            const ImVec4 in = widgets::groupBox(ImVec2(x, y), ImVec2(w, boxH), box.title);
            float kx = in.x;
            ImGui::PushID(b);
            if (box.options >= 0) {
                const float ow = std::min(box.optionW, in.z - in.x);
                kx = optionGrid(index, box.options, box.optionColumns, ow, in) + gap;
            }
            knobRow(index, box.knobs, box.count, kx, in.z, in.y, in.w);
            ImGui::PopID();
            x += w + gap;
        }
    };
    if (blast(index)) {
        constexpr int none[5] = {-1, -1, -1, -1, -1};
        static const int op[] = {S::bbLevel, S::bbMult, S::bbTune, S::bbFall, S::bbAttack, S::bbDecay};
        static const int mod[] = {S::bbModLevel, S::bbModMult, S::bbModFall, S::bbModAttack, S::bbModDecay, S::bbFeedback};
        static const int partner[] = {S::bbModMult, S::bbModTune, S::bbModFall};
        static const int multFall[] = {S::bbModFall};
        const int instrument = sound(index, S::bbInstrument).intValue();
        Box second{"MULT FALL", -1, 1, 0.0f, multFall, 1, {-1, -1, -1, -1, -1}};
        if (instrument == BlastDrum::bassDrum) second = Box{"MODULATOR", S::bbModWave, 2, Theme::px(130.0f), mod, 6, {-1, -1, -1, -1, -1}};
        else if (instrument == BlastDrum::hat || instrument == BlastDrum::cymbal) second = Box{"PHASE PARTNER", -1, 1, 0.0f, partner, 3, {-1, -1, -1, -1, -1}};
        const Box first[] = {
            {"INSTRUMENT", S::bbInstrument, 1, Theme::px(90.0f), nullptr, 0, {none[0], none[1], none[2], none[3], none[4]}},
            {"OPERATOR", S::bbWave, 2, Theme::px(130.0f), op, 6, {-1, -1, -1, -1, -1}},
            second,
        };
        row(top, first, 3);
        static const int trem[] = {S::bbTremRate, S::bbTremDepth};
        static const int vib[] = {S::bbVibRate, S::bbVibDepth};
        static const int perform[] = {S::bbBend, S::bbFreeze, S::bbWiggle};
        const Box fx[] = {
            {"TREMOLO", S::bbTremShape, 2, Theme::px(120.0f), trem, 2, {-1, -1, -1, -1, -1}},
            {"VIBRATO", S::bbVibShape, 2, Theme::px(120.0f), vib, 2, {-1, -1, -1, -1, -1}},
            {"DRILL", S::bbDrill, 1, Theme::px(80.0f), nullptr, 0, {-1, -1, -1, -1, -1}},
            {"PERFORM", -1, 1, 0.0f, perform, 3, {-1, -1, -1, -1, -1}},
        };
        ImGui::PushID("second");
        row(top + boxH + gap, fx, 4);
        ImGui::PopID();
        return;
    }
    // ATTACK: four rows of knobs, the envelopes drawn above theirs
    const float rowH4 = (pos.y + size.y - top - 3.0f * gap) / 4.0f;
    struct KnobBox {
        const char* title;
        const int* knobs;
        int count;
        int env;   ///< the envelope drawn beside the knobs, or -1
        int units; ///< its width, in knobs
    };
    const auto knobBoxes = [&](float y, const KnobBox* boxes, int n) {
        int cells = 0;
        for (int b = 0; b < n; ++b) cells += boxes[b].units;
        const float unit = (size.x - gap * static_cast<float>(n - 1)) / static_cast<float>(cells);
        float x = pos.x;
        for (int b = 0; b < n; ++b) {
            const KnobBox& box = boxes[b];
            const float w = unit * static_cast<float>(box.units);
            const ImVec4 in = widgets::groupBox(ImVec2(x, y), ImVec2(w, rowH4), box.title);
            ImGui::PushID(box.title);
            if (box.env >= 0) {
                const float graphW = (in.z - in.x) * 0.3f;
                drawEnvelope(index, box.env, ImVec2(in.x, in.y), ImVec2(in.x + graphW, in.w));
                knobRow(index, box.knobs, box.count, in.x + graphW + gap, in.z, in.y, in.w);
            } else {
                knobRow(index, box.knobs, box.count, in.x, in.z, in.y, in.w);
            }
            ImGui::PopID();
            x += w + gap;
        }
    };
    const KnobBox r1[] = {{"OSCILLATOR 1", raOsc1, countOf(raOsc1), -1, countOf(raOsc1)}, {"OSCILLATOR 2", raOsc2, countOf(raOsc2), -1, countOf(raOsc2)}};
    const KnobBox r2[] = {{"FM", raFmBox, countOf(raFmBox), -1, countOf(raFmBox)}, {"MIXER", raMixer, countOf(raMixer), -1, countOf(raMixer)},
                          {"OSC 2 LEVEL MOD", raOsc2Level, countOf(raOsc2Level), -1, countOf(raOsc2Level)}, {"CRACK", raCrack, countOf(raCrack), -1, countOf(raCrack)}};
    const KnobBox r3[] = {{"FILTER", raFilter, countOf(raFilter), -1, countOf(raFilter)}, {"CUTOFF MOD 1", raCut1, countOf(raCut1), -1, countOf(raCut1)},
                          {"CUTOFF MOD 2", raCut2, countOf(raCut2), -1, countOf(raCut2)}, {"AMP", raAmp, countOf(raAmp), -1, countOf(raAmp)}};
    const KnobBox r4[] = {{"ENVELOPE 1", raEnv1, countOf(raEnv1), 0, countOf(raEnv1) + 3}, {"ENVELOPE 2 (AMP)", raEnv2, countOf(raEnv2), 1, countOf(raEnv2) + 3},
                          {"LFO 1", raLfo1, countOf(raLfo1), -1, countOf(raLfo1)}, {"LFO 2", raLfo2, countOf(raLfo2), -1, countOf(raLfo2)}, {"PAN", raPanBox, countOf(raPanBox), -1, countOf(raPanBox)}};
    knobBoxes(top, r1, 2);
    knobBoxes(top + rowH4 + gap, r2, 4);
    knobBoxes(top + 2.0f * (rowH4 + gap), r3, 4);
    knobBoxes(top + 3.0f * (rowH4 + gap), r4, 5);
}

void DrumSynthView::drawTrackPage(int index, ImVec2 pos, ImVec2 size)
{
    const ImVec4 in = widgets::groupBox(pos, size, "TRACK");
    drawCommonRows(index, in.x, in.y, in.z - in.x);
}

void DrumSynthView::drawBlastVoicePage(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const float rowH = (size.y - gap) * 0.5f;
    {
        const float instW = (size.x - gap) * 0.32f;
        const ImVec4 inst = widgets::groupBox(pos, ImVec2(instW, rowH), "INSTRUMENT");
        optionGrid(index, S::bbInstrument, 3, inst.z - inst.x, inst);

        const ImVec4 op = widgets::groupBox(ImVec2(pos.x + instW + gap, pos.y), ImVec2(size.x - instW - gap, rowH), "OPERATOR");
        const int opParams[] = {S::bbLevel, S::bbMult, S::bbTune, S::bbFall};
        hexRow(index, opParams, 4, op.x, op);
    }
    const ImVec4 env = widgets::groupBox(ImVec2(pos.x, pos.y + rowH + gap), ImVec2(size.x, rowH), "WAVE & ENVELOPE");
    const float right = optionGrid(index, S::bbWave, 4, Theme::px(300.0f), env);
    const int envParams[] = {S::bbAttack, S::bbDecay};
    hexRow(index, envParams, 2, right + gap, env);
}

void DrumSynthView::drawBlastModPage(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const int instrument = sound(index, S::bbInstrument).intValue();
    if (instrument == BlastDrum::bassDrum) {
        const float rowH = (size.y - gap) * 0.5f;
        const ImVec4 mod = widgets::groupBox(pos, ImVec2(size.x, rowH), "MODULATOR");
        const float right = optionGrid(index, S::bbModWave, 4, Theme::px(300.0f), mod);
        const int modParams[] = {S::bbModLevel, S::bbModMult, S::bbModFall};
        hexRow(index, modParams, 3, right + gap, mod);
        const ImVec4 env = widgets::groupBox(ImVec2(pos.x, pos.y + rowH + gap), ImVec2(size.x, rowH), "MODULATOR ENVELOPE");
        const int envParams[] = {S::bbModAttack, S::bbModDecay, S::bbFeedback};
        hexRow(index, envParams, 3, env.x, env);
        return;
    }
    if (instrument == BlastDrum::hat || instrument == BlastDrum::cymbal) {
        // the chip mixes the phases of operators 13 and 17 into these two: the other one's pitch
        const ImVec4 partner = widgets::groupBox(pos, size, "PHASE PARTNER");
        const int partnerParams[] = {S::bbModMult, S::bbModTune, S::bbModFall};
        hexRow(index, partnerParams, 3, partner.x, partner);
        return;
    }
    const ImVec4 fall = widgets::groupBox(pos, size, "SINGLE OPERATOR");
    const int fallParams[] = {S::bbModFall};
    hexRow(index, fallParams, 1, fall.x + (fall.z - fall.x) * 0.3f, ImVec4(fall.x, fall.y, fall.z - (fall.z - fall.x) * 0.3f, fall.w));
}

void DrumSynthView::drawBlastFxPage(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const float rowH = (size.y - gap) * 0.5f;
    const float halfW = (size.x - gap) * 0.5f;
    // ten shapes are too many buttons for a finger here: the shape is a slider that names it
    const ImVec4 trem = widgets::groupBox(pos, ImVec2(halfW, rowH), "TREMOLO");
    const int tremParams[] = {S::bbTremShape, S::bbTremRate, S::bbTremDepth};
    hexRow(index, tremParams, 3, trem.x, trem);
    const ImVec4 vib = widgets::groupBox(ImVec2(pos.x + halfW + gap, pos.y), ImVec2(halfW, rowH), "VIBRATO");
    const int vibParams[] = {S::bbVibShape, S::bbVibRate, S::bbVibDepth};
    hexRow(index, vibParams, 3, vib.x, vib);

    const float y = pos.y + rowH + gap;
    const float drillW = (size.x - gap) * 0.3f;
    const ImVec4 drill = widgets::groupBox(ImVec2(pos.x, y), ImVec2(drillW, rowH), "DRILL");
    optionGrid(index, S::bbDrill, 3, drill.z - drill.x, drill);
    const ImVec4 perform = widgets::groupBox(ImVec2(pos.x + drillW + gap, y), ImVec2(size.x - drillW - gap, rowH), "PERFORM");
    const int performParams[] = {S::bbBend, S::bbFreeze, S::bbWiggle};
    hexRow(index, performParams, 3, perform.x, perform);
}
