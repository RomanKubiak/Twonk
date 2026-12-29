#include "SamplerView.hpp"

#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "DRUMS/TrackParams.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>

/// @file SamplerView.cpp
/// @brief A sampler track's properties and its sound picker: see SamplerView.hpp.

using namespace trackparams;

namespace {

// Format a real parameter as an integer percentage of its range, for the slider value readout.
void percentText(char* out, int size, const Parameter& param)
{
    std::snprintf(out, static_cast<std::size_t>(size), "%d%%", static_cast<int>(std::lround(param.normalized() * 100.0f)));
}

}  // namespace

SamplerView::SamplerView(Sequencer& sequencer, Parameters& params, SamplePacks& packs)
    : SequencerView(sequencer, params, Sequencer::Kind::sampler)
    , packs(packs)
{
}

const Sound* SamplerView::trackSound(int index) const
{
    const int m = packs.clampMachine(params.at(trackParamIndex(index, pMachine)).intValue());
    const int sound = m >= 0 ? packs.clampSound(m, params.at(trackParamIndex(index, pSound)).intValue()) : -1;
    return sound >= 0 ? &packs.machines()[static_cast<std::size_t>(m)].sounds[static_cast<std::size_t>(sound)] : nullptr;
}

const TrackPalette& SamplerView::trackPalette(int index) const
{
    static const TrackPalette defaults;
    const Sound* sound = trackSound(index);
    return sound ? sound->palette : defaults;
}

SequencerView::TrackNames SamplerView::trackNames(int index) const
{
    const Sound* sound = trackSound(index);
    if (!sound)
        return {std::to_string(index + 1), ""};
    const int m = packs.clampMachine(params.at(trackParamIndex(index, pMachine)).intValue());
    return {sound->shortName, packs.machines()[static_cast<std::size_t>(m)].shortName};
}

const char* SamplerView::pickerTitle() const
{
    return pickerSound ? "SOUND" : "MACHINE";
}

std::string SamplerView::pickerListKey(int index) const
{
    if (!pickerSound)
        return "machine";
    const int m = packs.clampMachine(params.at(trackParamIndex(index, pMachine)).intValue());
    return m >= 0 ? "sound." + packs.machines()[static_cast<std::size_t>(m)].shortName : "sound";
}

int SamplerView::pickerCount(int index) const
{
    if (!pickerSound)
        return static_cast<int>(packs.machines().size());
    const int machine = packs.clampMachine(params.at(trackParamIndex(index, pMachine)).intValue());
    return machine >= 0 ? packs.soundCount(machine) : 0;
}

int SamplerView::pickerCurrent(int index) const
{
    const int machine = packs.clampMachine(params.at(trackParamIndex(index, pMachine)).intValue());
    if (!pickerSound)
        return machine;
    return machine >= 0 ? packs.clampSound(machine, params.at(trackParamIndex(index, pSound)).intValue()) : -1;
}

std::string SamplerView::pickerName(int index, int item) const
{
    if (item < 0 || item >= pickerCount(index)) return {};
    if (!pickerSound)
        return packs.machines()[static_cast<std::size_t>(item)].displayName;
    const int machine = packs.clampMachine(params.at(trackParamIndex(index, pMachine)).intValue());
    return packs.machines()[static_cast<std::size_t>(machine)].sounds[static_cast<std::size_t>(item)].name;
}

void SamplerView::pickerChoose(int index, int item)
{
    if (pickerSound) {
        params.at(trackParamIndex(index, pSound)).set(static_cast<float>(item));
        if (audition) audition(index);   // heard at once: the picker stays open for the next
    } else {
        params.at(trackParamIndex(index, pMachine)).set(static_cast<float>(item));
        params.at(trackParamIndex(index, pSound)).set(0.0f);  // reset to the new machine's first sound
        pickerSound = true;   // its sounds next
    }
}

const std::vector<std::string>& SamplerView::groupsOf(int index) const
{
    const int machine = pickerSound ? packs.clampMachine(params.at(trackParamIndex(index, pMachine)).intValue()) : -1;
    if (machine == groupsFor && groupsAt == packs.machines().size()) return groups;
    groupsFor = machine;
    groupsAt = packs.machines().size();
    groups.clear();
    if (machine < 0) {
        groups = packs.categories();
    } else {
        for (const Sound& s : packs.machines()[static_cast<std::size_t>(machine)].sounds)
            if (std::find(groups.begin(), groups.end(), s.group) == groups.end()) groups.push_back(s.group);
    }
    return groups;
}

int SamplerView::pickerGroupCount(int index) const { return static_cast<int>(groupsOf(index).size()); }

std::string SamplerView::pickerGroupName(int index, int group) const
{
    const std::vector<std::string>& g = groupsOf(index);
    return group >= 0 && group < static_cast<int>(g.size()) ? g[static_cast<std::size_t>(group)] : std::string();
}

int SamplerView::pickerGroupOf(int index, int item) const
{
    const std::vector<std::string>& g = groupsOf(index);
    const std::vector<Machine>& machines = packs.machines();
    const std::string* name = nullptr;
    if (groupsFor < 0) {
        if (item >= 0 && item < static_cast<int>(machines.size())) name = &machines[static_cast<std::size_t>(item)].category;
    } else {
        const std::vector<Sound>& sounds = machines[static_cast<std::size_t>(groupsFor)].sounds;
        if (item >= 0 && item < static_cast<int>(sounds.size())) name = &sounds[static_cast<std::size_t>(item)].group;
    }
    const auto it = name ? std::find(g.begin(), g.end(), *name) : g.end();
    return it == g.end() ? 0 : static_cast<int>(it - g.begin());
}

void SamplerView::sliderRow(const char* id, const char* label, Parameter& param, const char* valueText,
                              ImVec2 pos, float width)
{
    const float rowH = Theme::px(34.0f);
    const float labelW = Theme::px(84.0f);
    const float valueW = Theme::px(56.0f);
    const ImU32 labelColor = Theme::ink(Theme::labelAlpha);
    widgets::textLeft(pos, ImVec2(pos.x + labelW, pos.y + rowH), label, Theme::px(12.0f), labelColor);

    const float sliderX = pos.x + labelW;
    const float sliderW = width - labelW - valueW;
    ImGui::SetCursorScreenPos(ImVec2(sliderX, pos.y));
    float t = param.normalized();
    if (widgets::slider(id, ImVec2(sliderW, rowH), &t))
        param.setNormalized(t);

    widgets::textLeft(ImVec2(sliderX + sliderW + Theme::px(8.0f), pos.y),
                      ImVec2(pos.x + width, pos.y + rowH), valueText, Theme::px(13.0f),
                      Theme::ink(Theme::textAlpha));
}

void SamplerView::drawProperties(int index, ImVec2 pos, ImVec2 size)
{
    if (index < 0 || index >= static_cast<int>(sequencer.tracks().size()))
        return;  // defensive: never index the parameter list with an invalid track

    const Theme::AccentScope accent(trackPalette(index).accent);

    // Edited-track properties, laid out top to bottom. A wide, always-visible scrollbar (as in the
    // settings view) scrolls the panel if the controls overflow the available height.
    const float scrollbar = Theme::px(28.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, scrollbar);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, Theme::px(6.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, Theme::ink(Theme::idleAlpha * 0.6f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, Theme::ink(Theme::outlineAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, Theme::ink(Theme::touchedAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, Theme::ink(Theme::enabledAlpha));

    // panel backdrop
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                                              Theme::ink(Theme::idleAlpha * 0.6f), Theme::px(7.0f));

    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("properties", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();

    const float pad = Theme::px(10.0f);
    const float gap = Theme::px(8.0f);
    const float rowH = Theme::px(34.0f);
    const float left = origin.x + pad;
    const float width = size.x - 2.0f * pad - scrollbar;
    float y = origin.y + pad;

    auto P = [&](int which) -> Parameter& { return params.at(trackParamIndex(index, which)); };
    char value[32];

    const float groupChrome = Theme::px(26.0f);  // groupBox title strip + bottom pad

    // TRACK group: the general track properties, tightened. MACHINE + SOUND share the top row; then
    // velocity; then LENGTH/MUTE/OUT share a row; then DIVISION.
    {
        const int rows = 2 + commonRows;   // pickers, velocity, then the common rows
        const float innerH = static_cast<float>(rows) * rowH + static_cast<float>(rows - 1) * gap;
        const bool beside = grooveBeside(width);
        const float trackW = beside ? (width - gap) * 0.4f : width;
        const ImVec4 in = widgets::groupBox(ImVec2(left, y), ImVec2(trackW, innerH + groupChrome), "TRACK");
        const float tx = in.x;
        const float tw = in.z - in.x;
        float ty = in.y;

        // Row 1: MACHINE + SOUND pickers.
        const float pickerW = (tw - gap) / 2.0f;
        const int machine = packs.clampMachine(P(pMachine).intValue());
        const char* machineName = machine >= 0 ? packs.machines()[static_cast<std::size_t>(machine)].displayName.c_str()
                                               : "(no packs)";
        ImGui::SetCursorScreenPos(ImVec2(tx, ty));
        if (widgets::button("pickmachine", machineName, ImVec2(pickerW, rowH)))
            { pickerOpen = true; pickerSound = false; }
        const int soundIdx = machine >= 0 ? packs.clampSound(machine, P(pSound).intValue()) : -1;
        const char* soundName = soundIdx >= 0
            ? packs.machines()[static_cast<std::size_t>(machine)].sounds[static_cast<std::size_t>(soundIdx)].name.c_str()
            : "-";
        ImGui::SetCursorScreenPos(ImVec2(tx + pickerW + gap, ty));
        if (widgets::button("picksound", soundName, ImVec2(pickerW, rowH)))
            { pickerOpen = true; pickerSound = true; }
        ty += rowH + gap;

        std::snprintf(value, sizeof value, "%d", P(pVelocity).intValue());
        sliderRow("vel", "VELOCITY", P(pVelocity), value, ImVec2(tx, ty), tw);
        ty += rowH + gap;

        drawCommonRows(index, tx, ty, tw);
        if (beside) drawGroove(index, ImVec2(left + trackW + gap, y), ImVec2(width - trackW - gap, innerH + groupChrome));

        y += innerH + groupChrome + gap;
        if (!beside) {
            drawGroove(index, ImVec2(left, y), ImVec2(width, grooveHeight(width)));
            y += grooveHeight(width) + gap;
        }
    }

    // FILTER + AMP ENVELOPE in one row below: knobs, each section in its function's colour
    {
        const auto knobs = [&](const int* which, const char* const* labels, int count, float x0, float x1, float y0, float y1) {
            const float cell = (x1 - x0) / static_cast<float>(count);
            const float kw = std::min(cell, Theme::px(104.0f));
            const float kh = std::min(y1 - y0, kw * 1.45f);
            for (int k = 0; k < count; ++k) {
                Parameter& target = P(which[k]);
                char v[16];
                percentText(v, sizeof v, target);
                float t = target.normalized();
                ImGui::SetCursorScreenPos(ImVec2(x0 + cell * static_cast<float>(k) + (cell - kw) * 0.5f, y0 + (y1 - y0 - kh) * 0.5f));
                ImGui::PushID(which[k]);
                if (widgets::knob("k", ImVec2(kw, kh), &t, labels[k], v, widgets::KnobStyle::silver, false))
                    target.setNormalized(t);
                ImGui::PopID();
            }
        };
        const float shapeH = Theme::px(150.0f);
        const float filterW = (width - gap) * 0.42f;
        const float envW = width - gap - filterW;

        // FILTER: OFF/LP/HP/BP as a column, CUTOFF and RESO beside it
        {
            const Theme::AccentScope tint(widgets::colours::filter);
            const ImVec4 in = widgets::colourBox(ImVec2(left, y), ImVec2(filterW, shapeH), "FILTER", widgets::colours::filter);
            const float ih = in.w - in.y;
            Parameter& filter = P(pFilter);
            const float typeW = Theme::px(64.0f);
            const float btnGap = Theme::px(4.0f);
            const float btnH = (ih - 3.0f * btnGap) / 4.0f;
            for (std::size_t f = 0; f < filter.options().size(); ++f) {
                ImGui::SetCursorScreenPos(ImVec2(in.x, in.y + static_cast<float>(f) * (btnH + btnGap)));
                ImGui::PushID(static_cast<int>(f));
                if (widgets::button("flt", filter.options()[f].c_str(), ImVec2(typeW, btnH),
                                    filter.intValue() == static_cast<int>(f)))
                    filter.set(static_cast<float>(f));
                ImGui::PopID();
            }
            static constexpr int which[] = {pCutoff, pReso};
            static constexpr const char* labels[] = {"CUTOFF", "RESO"};
            knobs(which, labels, 2, in.x + typeW + gap, in.z, in.y, in.w);
        }

        // AMP ENVELOPE: ATTACK / DECAY / SUSTAIN / RELEASE
        {
            const Theme::AccentScope tint(widgets::colours::envelope);
            const ImVec4 in = widgets::colourBox(ImVec2(left + filterW + gap, y), ImVec2(envW, shapeH), "AMP ENVELOPE", widgets::colours::envelope);
            static constexpr int which[] = {pEnvA, pEnvD, pEnvS, pEnvR};
            static constexpr const char* labels[] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
            knobs(which, labels, 4, in.x, in.z, in.y, in.w);
        }
        y += shapeH + gap;
    }

    ImGui::SetCursorScreenPos(ImVec2(left, y));
    ImGui::Dummy(ImVec2(width, gap));
    ImGui::EndChild();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
}
