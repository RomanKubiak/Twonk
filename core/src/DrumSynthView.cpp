#include "DrumSynthView.hpp"

#include "BlastDrum.hpp"
#include "DrumPresets.hpp"
#include "Parameters.hpp"
#include "Theme.hpp"
#include "TrackParams.hpp"
#include "Widgets.hpp"
#include "Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>

using namespace trackparams;

namespace {

using S = DrumSynth;
constexpr const char* attackPages[] = {"TRACK", "TONE", "MOD", "NOISE"};
constexpr const char* blastPages[] = {"TRACK", "VOICE", "MOD", "FX"};
constexpr int pageCount = 4;  // both models have four pages
static_assert(sizeof attackPages / sizeof attackPages[0] == pageCount && sizeof blastPages / sizeof blastPages[0] == pageCount);

float gapPx() { return Theme::px(8.0f); }

}  // namespace

DrumSynthView::DrumSynthView(Sequencer& sequencer, Parameters& params)
    : SequencerView(sequencer, params, Sequencer::Kind::drumSynth)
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

bool DrumSynthView::blast(int index) const
{
    return sound(index, S::model).intValue() == S::modelBlast;
}

void DrumSynthView::modelBar(int index, float x, float y, float width, float height)
{
    const float gap = gapPx();
    const float modelW = std::min(Theme::px(200.0f), width * 0.4f);
    optionGrid(index, S::model, 2, modelW, ImVec4(x, y, x + modelW, y + height));
    // the model's own presets; a sound from the other model's (the model switched under it) is CUSTOM
    const int current = pickerCurrent(index);
    ImGui::SetCursorScreenPos(ImVec2(x + modelW + gap, y));
    if (widgets::button("pickpreset", current >= 0 ? pickerName(index, current).c_str() : "CUSTOM", ImVec2(width - modelW - gap, height)))
        pickerOpen = true;
}

int DrumSynthView::presetIndex(int index) const
{
    return params.at(trackParamIndex(index, pPreset)).intValue();
}

std::vector<int> DrumSynthView::modelPresets(int index) const
{
    const int model = sound(index, S::model).intValue();
    std::vector<int> list;
    for (int i = 0; i < DrumPresets::count(); ++i)
        if (static_cast<int>(DrumPresets::at(i).values[S::model] + 0.5f) == model)
            list.push_back(i);
    return list;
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
    return static_cast<int>(modelPresets(index).size());
}

int DrumSynthView::pickerCurrent(int index) const
{
    const std::vector<int> list = modelPresets(index);
    const auto at = std::find(list.begin(), list.end(), presetIndex(index));
    return at == list.end() ? -1 : static_cast<int>(at - list.begin());
}

std::string DrumSynthView::pickerName(int index, int item) const
{
    const std::vector<int> list = modelPresets(index);
    return item >= 0 && item < static_cast<int>(list.size()) ? DrumPresets::at(list[static_cast<std::size_t>(item)]).name : std::string();
}

void DrumSynthView::pickerChoose(int index, int item)
{
    const std::vector<int> list = modelPresets(index);
    if (item < 0 || item >= static_cast<int>(list.size())) return;
    const int chosen = list[static_cast<std::size_t>(item)];
    params.at(trackParamIndex(index, pPreset)).set(static_cast<float>(chosen));
    const DrumPreset& preset = DrumPresets::at(chosen);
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
    // room for it all (the big display): one view, no pages
    if (size.x >= Theme::px(1300.0f) && size.y >= Theme::px(620.0f)) {
        drawAll(index, ImVec2(pos.x + pad, pos.y + pad), ImVec2(size.x - 2.0f * pad, size.y - 2.0f * pad));
        return;
    }
    const float tabW = Theme::px(84.0f);
    const float tabH = (size.y - 2.0f * pad - static_cast<float>(pageCount - 1) * gap) / static_cast<float>(pageCount);
    for (int i = 0; i < pageCount; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad, pos.y + pad + static_cast<float>(i) * (tabH + gap)));
        ImGui::PushID(i);
        if (widgets::button("drumpage", (blast(index) ? blastPages : attackPages)[i], ImVec2(tabW, tabH), page == i))
            page = i;
        ImGui::PopID();
    }

    ImVec2 contentPos(pos.x + pad + tabW + gap, pos.y + pad);
    ImVec2 contentSize(size.x - 2.0f * pad - tabW - gap, size.y - 2.0f * pad);
    if (page == 1) {   // the instrument's first page: its model and preset above its sound
        const float barH = Theme::px(34.0f) * 1.4f;
        modelBar(index, contentPos.x, contentPos.y, contentSize.x, barH);
        contentPos.y += barH + gap;
        contentSize.y -= barH + gap;
    }
    if (blast(index) && page > 0) {
        if (page == 1) drawBlastVoicePage(index, contentPos, contentSize);
        else if (page == 2) drawBlastModPage(index, contentPos, contentSize);
        else drawBlastFxPage(index, contentPos, contentSize);
        return;
    }
    switch (page) {
    case 1: drawTonePage(index, contentPos, contentSize); break;
    case 2: drawModPage(index, contentPos, contentSize); break;
    case 3: drawNoisePage(index, contentPos, contentSize); break;
    default: drawTrackPage(index, contentPos, contentSize); break;
    }
}

void DrumSynthView::knobRow(int index, const int* list, int count, float x0, float x1, float y0, float y1)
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
        if (widgets::knob("k", ImVec2(kw, kh), &t, S::info(list[i]).label, text, widgets::KnobStyle::dark, false))
            target.setNormalized(t);
        ImGui::PopID();
    }
}

void DrumSynthView::drawEnvelope(int index, int attack, int decay, int sustain, int release, int amount, ImVec2 p0, ImVec2 p1)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p0, p1, Theme::ink(Theme::idleAlpha * 0.9f), Theme::px(5.0f));
    const float a = std::max(0.0005f, S::physical(attack, sound(index, attack).value()));
    const float dc = std::max(0.001f, S::physical(decay, sound(index, decay).value()));
    const float s = std::clamp(sound(index, sustain).value(), 0.0f, 1.0f);
    const float r = std::max(0.001f, S::physical(release, sound(index, release).value()));
    // the held stretch: as long as a step's gate, drawn as a share of the rest so it stays in view
    const float hold = s > 0.001f ? 0.25f * (a + dc + r) : 0.0f;
    const float total = a + dc + hold + r;
    const float inset = Theme::px(8.0f);
    const ImVec2 g0(p0.x + inset, p0.y + inset + Theme::px(12.0f)), g1(p1.x - inset, p1.y - inset - Theme::px(12.0f));
    const auto at = [&](float time, float level) {
        return ImVec2(g0.x + (g1.x - g0.x) * time / total, g1.y - (g1.y - g0.y) * std::clamp(level, 0.0f, 1.0f));
    };
    // the grid: the stages' boundaries, faint
    for (const float time : {a, a + dc, a + dc + hold})
        d->AddLine(ImVec2(at(time, 0).x, g0.y), ImVec2(at(time, 0).x, g1.y), Theme::ink(Theme::idleAlpha * 2.0f), 1.0f);
    d->AddLine(ImVec2(g0.x, g1.y), ImVec2(g1.x, g1.y), Theme::ink(Theme::outlineAlpha), 1.0f);
    // the curve: attack linear, decay and release falling to -60 dB over their times
    constexpr int steps = 96;
    ImVec2 points[steps + 1];
    for (int i = 0; i <= steps; ++i) {
        const float time = total * static_cast<float>(i) / steps;
        float level;
        if (time < a) level = time / a;
        else if (time < a + dc) level = s + (1.0f - s) * std::exp(-6.9077553f * (time - a) / dc);
        else if (time < a + dc + hold) level = s;
        else {
            const float from = hold > 0.0f ? s : s + (1.0f - s) * std::exp(-6.9077553f);
            level = from * std::exp(-6.9077553f * (time - a - dc - hold) / r);
        }
        points[i] = at(time, level);
    }
    const ImU32 line = Theme::accent(1.0f);
    for (int i = 0; i < steps; ++i)   // the area under it, then the line
        d->AddQuadFilled(points[i], points[i + 1], ImVec2(points[i + 1].x, g1.y), ImVec2(points[i].x, g1.y), Theme::accent(0.18f));
    d->AddPolyline(points, steps + 1, line, Theme::px(2.0f));
    // its times along the top, its depth in the corner
    char text[64];
    const auto ms = [](float sec) { static char b[16]; std::snprintf(b, sizeof b, sec < 1.0f ? "%.0fms" : "%.2fs", sec < 1.0f ? sec * 1000.0f : sec); return std::string(b); };
    std::snprintf(text, sizeof text, "A %s   D %s   S %.0f%%   R %s", ms(a).c_str(), ms(dc).c_str(), s * 100.0f, ms(r).c_str());
    widgets::textLeft(ImVec2(p0.x + inset, p0.y + Theme::px(2.0f)), ImVec2(p1.x - inset, p0.y + Theme::px(18.0f)), text, Theme::px(11.0f),
                      Theme::ink(Theme::labelAlpha));
    if (amount >= 0) {
        char depth[16];
        S::valueText(amount, sound(index, amount).value(), depth, sizeof depth);
        widgets::textLeft(ImVec2(p1.x - Theme::px(90.0f), p1.y - Theme::px(18.0f)), ImVec2(p1.x - inset, p1.y - Theme::px(2.0f)), depth,
                          Theme::px(11.0f), Theme::ink(Theme::textAlpha));
    }
    std::snprintf(text, sizeof text, "%s", ms(total).c_str());
    widgets::textLeft(ImVec2(p0.x + inset, p1.y - Theme::px(18.0f)), ImVec2(p0.x + Theme::px(120.0f), p1.y - Theme::px(2.0f)), "0", Theme::px(10.0f),
                      Theme::ink(Theme::labelAlpha));
}

void DrumSynthView::drawAll(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const float rowH = Theme::px(34.0f);
    // the track: LEN, DIVISION, SWING and MIDI OUT
    const float trackH = static_cast<float>(commonRows) * (rowH + Theme::px(8.0f)) + Theme::px(30.0f) - Theme::px(8.0f);
    {
        const ImVec4 in = widgets::groupBox(pos, ImVec2(size.x, trackH), "TRACK");
        drawCommonRows(index, in.x, in.y, in.z - in.x);
    }
    // the instrument: its model and preset, then its sound
    const float barH = rowH * 1.4f;
    modelBar(index, pos.x, pos.y + trackH + gap, size.x, barH);
    const float top = pos.y + trackH + gap + barH + gap;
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
            if (box.env[0] >= 0) {   // the envelope over time above, its knobs under it
                const float graphH = (in.w - in.y) * 0.5f;
                drawEnvelope(index, box.env[0], box.env[1], box.env[2], box.env[3], box.env[4], ImVec2(kx, in.y), ImVec2(in.z, in.y + graphH));
                knobRow(index, box.knobs, box.count, kx, in.z, in.y + graphH + gap, in.w);
            } else {
                knobRow(index, box.knobs, box.count, kx, in.z, in.y, in.w);
            }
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
    static const int osc[] = {S::oscPitch, S::oscLevel, S::oscDecay};
    static const int amp[] = {S::ampAttack, S::ampDecay, S::ampSustain, S::ampRelease};
    static const int pitch[] = {S::pitchAmount, S::pitchAttack, S::pitchDecay, S::pitchSustain, S::pitchRelease};
    static const int click[] = {S::click};
    const Box first[] = {
        {"OSCILLATOR", S::oscShape, 1, Theme::px(90.0f), osc, 3, {-1, -1, -1, -1, -1}},
        {"AMP ENVELOPE", -1, 1, 0.0f, amp, 4, {S::ampAttack, S::ampDecay, S::ampSustain, S::ampRelease, -1}},
        {"PITCH ENVELOPE", -1, 1, 0.0f, pitch, 5, {S::pitchAttack, S::pitchDecay, S::pitchSustain, S::pitchRelease, S::pitchAmount}},
        {"TRANSIENT", -1, 1, 0.0f, click, 1, {-1, -1, -1, -1, -1}},
    };
    row(top, first, 4);
    static const int fm[] = {S::fmRatio, S::fmAmount, S::fmDecay, S::fmFeedback};
    static const int ring[] = {S::ringRatio, S::ringAmount};
    static const int noise[] = {S::noiseLevel, S::noiseTone, S::noiseDecay, S::noiseBursts, S::noiseGap};
    static const int filter[] = {S::filterCutoff, S::filterReso, S::filterEnv, S::filterDecay};
    static const int drive[] = {S::drive};
    const Box second[] = {
        {"FM", S::fmShape, 2, Theme::px(150.0f), fm, 4, {-1, -1, -1, -1, -1}},
        {"RING MOD", S::ringShape, 1, Theme::px(90.0f), ring, 2, {-1, -1, -1, -1, -1}},
        {"NOISE", S::noiseType, 1, Theme::px(90.0f), noise, 5, {-1, -1, -1, -1, -1}},
        {"FILTER", S::filterType, 1, Theme::px(70.0f), filter, 4, {-1, -1, -1, -1, -1}},
        {"OUTPUT", -1, 1, 0.0f, drive, 1, {-1, -1, -1, -1, -1}},
    };
    ImGui::PushID("second");
    row(top + boxH + gap, second, 5);
    ImGui::PopID();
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
