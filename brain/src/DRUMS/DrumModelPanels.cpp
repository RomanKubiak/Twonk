/// @file DrumModelPanels.cpp
/// @brief The panels of the DRUMSYNTH models that are cells of other people's synths, GEONKICK
///        and WEIRD: each on one screen, laid out as the original's editor groups its controls,
///        drawn with the insert effects' widgets (silver knobs, option buttons), and each section
///        in a colour of its own: a function keeps its colour wherever it is (a filter is cyan,
///        a distortion red), so a glance finds it.
#include "DrumSynthView.hpp"

#include "DrumSynth.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"
#include "cell/AcousticDrums.hpp"
#include "cell/MeshBodies.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

namespace {

using S = DrumSynth;

// the colours, by function
const ImU32 kickColour = IM_COL32(240, 144, 42, 255);
const ImU32 filterColour = widgets::colours::filter;
const ImU32 distColour = IM_COL32(232, 71, 90, 255);
const ImU32 humanColour = IM_COL32(160, 112, 224, 255);
const ImU32 layerColour = IM_COL32(222, 196, 56, 255);
const ImU32 oscColours[3] = {IM_COL32(74, 140, 240, 255), IM_COL32(60, 200, 140, 255), IM_COL32(224, 96, 176, 255)};

// GEONKICK, by its place in src/DRUMS/GEONKICK's order (Geonkick::Layout)
constexpr int gk(int c) { return S::gkFirst + c; }
constexpr int gkLayer(int layer, int k) { return gk(16 + layer * 4 + k); }
constexpr int gkOsc(int osc, int k) { return gk(28 + osc * 16 + k); }

// WEIRDDRUMS, by its place in src/DRUMS/WEIRDDRUMS' order (WeirdDrums::Control)
constexpr int wd(int c) { return S::wdFirst + c; }
constexpr int pm(int c) { return S::pmFirst + c; }
constexpr int ac(int c) { return S::acFirst + c; }   // src/DRUMS/ACOUSTICDRUM's order (AcousticDrum::Control)

template <std::size_t n>
constexpr int countOf(const int (&)[n]) { return static_cast<int>(n); }

float gapPx() { return Theme::px(8.0f); }

ImU32 withAlpha(ImU32 colour, float alpha)
{
    return (colour & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f) << IM_COL32_A_SHIFT);
}

/// @brief A section's box: tinted in @p colour, its title on a strip of it. @return the room inside.
ImVec4 section(ImVec2 pos, ImVec2 size, const char* title, ImU32 colour) { return widgets::colourBox(pos, size, title, colour); }

/// @brief Whether option parameter @p target is an OFF/ON switch.
bool isToggle(Parameter& target)
{
    return target.options().size() == 2 && target.options()[0] == "OFF";
}

}  // namespace

float DrumSynthView::buttonGrid(int index, const int* list, int count, int columns, float width, const ImVec4& in)
{
    struct Item {
        int param;
        int option;   ///< -1: the toggle
    };
    Item items[16];
    int n = 0;
    for (int k = 0; k < count; ++k) {
        Parameter& target = sound(index, list[k]);
        if (isToggle(target)) {
            if (n < 16) items[n++] = {list[k], -1};
            continue;
        }
        for (int o = 0; o < static_cast<int>(target.options().size()) && n < 16; ++o) items[n++] = {list[k], o};
    }
    if (n == 0) return in.x;
    const int rows = (n + columns - 1) / columns;
    const float gap = Theme::px(4.0f);
    const float buttonW = (width - static_cast<float>(columns - 1) * gap) / static_cast<float>(columns);
    const float buttonH = std::min(Theme::px(40.0f), (in.w - in.y - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows));
    const float y0 = in.y + (in.w - in.y - (static_cast<float>(rows) * (buttonH + gap) - gap)) * 0.5f;
    for (int i = 0; i < n; ++i) {
        Parameter& target = sound(index, items[i].param);
        const bool toggle = items[i].option < 0;
        // the section's own switch is ON (its title says what), any other switch is named
        const char* label = toggle ? (i == 0 ? "ON" : S::info(items[i].param).label)
                                   : target.options()[static_cast<std::size_t>(items[i].option)].c_str();
        const bool lit = toggle ? target.intValue() != 0 : target.intValue() == items[i].option;
        ImGui::SetCursorScreenPos(ImVec2(in.x + static_cast<float>(i % columns) * (buttonW + gap), y0 + static_cast<float>(i / columns) * (buttonH + gap)));
        ImGui::PushID(items[i].param);
        ImGui::PushID(items[i].option);
        if (widgets::button("b", label, ImVec2(buttonW, buttonH), lit))
            target.set(toggle ? (lit ? 0.0f : 1.0f) : static_cast<float>(items[i].option));
        ImGui::PopID();
        ImGui::PopID();
    }
    return in.x + width;
}

void DrumSynthView::sectionRow(int index, const Section* sections, int count, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    // a graph gives up most of its room on a small screen: the knobs need it more
    const float graphShare = size.x < Theme::px(1200.0f) ? 0.4f : 1.0f;
    const auto units = [graphShare](const Section& s) { return static_cast<float>(s.knobCount) + (s.buttonW + s.graphW * graphShare) / 100.0f; };
    float total = 0.0f;
    for (int i = 0; i < count; ++i) total += units(sections[i]);
    const float unit = (size.x - gap * static_cast<float>(count - 1)) / std::max(total, 0.1f);
    float x = pos.x;
    for (int i = 0; i < count; ++i) {
        const Section& s = sections[i];
        const float w = unit * units(s);
        const Theme::AccentScope accent(s.colour);
        const ImVec4 in = section(ImVec2(x, pos.y), ImVec2(w, size.y), s.title, s.colour);
        ImGui::PushID(i);
        float kx = in.x;
        if (s.buttonCount > 0) kx = buttonGrid(index, s.buttons, s.buttonCount, s.columns, std::min(Theme::px(s.buttonW), in.z - in.x), in) + gap;
        if (s.graph >= 0) {
            const float gw = std::min(unit * s.graphW * graphShare / 100.0f, in.z - kx);
            if (s.graph == 20) drawAcousticGraph(index, ImVec2(kx, in.y), ImVec2(kx + gw - gap, in.w));
            else if (s.graph >= 10) drawMeshGraph(index, s.graph - 10, ImVec2(kx, in.y), ImVec2(kx + gw - gap, in.w));
            else drawWeirdGraph(index, s.graph, ImVec2(kx, in.y), ImVec2(kx + gw - gap, in.w));
            kx += gw;
        }
        knobRow(index, s.knobs, s.knobCount, kx, in.z, in.y, in.w, true);
        ImGui::PopID();
        x += w + gap;
    }
}

void DrumSynthView::geonkickLayers(int index, ImVec2 pos, ImVec2 size)
{
    const float gap = gapPx();
    const Theme::AccentScope accent(layerColour);
    const ImVec4 in = section(pos, size, "LAYERS", layerColour);
    const float colW = (in.z - in.x - 2.0f * gap) / 3.0f;
    for (int l = 0; l < 3; ++l) {
        const float x = in.x + static_cast<float>(l) * (colW + gap);
        const float buttonsW = colW * 0.48f;
        const float buttonH = std::min(Theme::px(40.0f), (in.w - in.y - Theme::px(4.0f)) * 0.5f);
        ImGui::PushID(l);
        char name[16];
        std::snprintf(name, sizeof name, "LAYER %d", l + 1);
        ImGui::SetCursorScreenPos(ImVec2(x, in.y + (in.w - in.y) * 0.5f - buttonH - Theme::px(2.0f)));
        if (widgets::button("show", name, ImVec2(buttonsW, buttonH), gkLayerShown == l))
            gkLayerShown = l;
        Parameter& on = sound(index, gkLayer(l, 0));
        ImGui::SetCursorScreenPos(ImVec2(x, in.y + (in.w - in.y) * 0.5f + Theme::px(2.0f)));
        if (widgets::button("on", "ON", ImVec2(buttonsW, buttonH), on.intValue() != 0))
            on.set(on.intValue() != 0 ? 0.0f : 1.0f);
        const int amp[] = {gkLayer(l, 1)};
        knobRow(index, amp, 1, x + buttonsW + Theme::px(4.0f), x + colW, in.y, in.w, true);
        ImGui::PopID();
    }
}

void DrumSynthView::drawGeonkickPanel(int index, ImVec2 pos, ImVec2 size, int part)
{
    const float gap = gapPx();
    ImGui::PushID("geonkick");
    // the kick as a whole: geonkick's "General" controls
    static const int play[] = {gk(11)};
    static const int kick[] = {gk(0), gk(1), gk(2)};
    static const int filterButtons[] = {gk(3), gk(4)};
    static const int filterKnobs[] = {gk(5), gk(6)};
    static const int distButtons[] = {gk(7)};
    static const int distKnobs[] = {gk(14), gk(8), gk(9), gk(10)};
    static const int human[] = {gk(12), gk(13)};
    const Section general[] = {
        {"KICK", kickColour, play, 1, 1, 96.0f, kick, countOf(kick)},
        {"FILTER", filterColour, filterButtons, 2, 2, 110.0f, filterKnobs, countOf(filterKnobs)},
        {"DISTORTION", distColour, distButtons, 1, 1, 60.0f, distKnobs, countOf(distKnobs)},
        {"HUMANIZE", humanColour, nullptr, 0, 1, 0.0f, human, countOf(human)},
    };
    // oscillator k of the layer shown: its wave, its sound, its own filter and distortion
    const int layer = std::clamp(gkLayerShown, 0, 2);
    const auto oscillator = [&](int k, ImVec2 at, ImVec2 room, bool stacked) {
        const int osc = layer * 3 + k;
        const int wave[] = {gkOsc(osc, 0), gkOsc(osc, 1), gkOsc(osc, 13)};
        const int sound[] = {gkOsc(osc, 2), gkOsc(osc, 3), gkOsc(osc, 4), gkOsc(osc, 5), gkOsc(osc, 6)};
        const int oscFilterButtons[] = {gkOsc(osc, 7), gkOsc(osc, 8)};
        const int oscFilterKnobs[] = {gkOsc(osc, 9), gkOsc(osc, 10)};
        const int oscDistButtons[] = {gkOsc(osc, 11)};
        const int oscDistKnobs[] = {gkOsc(osc, 12)};
        char title[32];
        std::snprintf(title, sizeof title, "LAYER %d  OSCILLATOR %d", layer + 1, k + 1);
        const Section row[] = {
            {title, oscColours[k], wave, 3, 5, 330.0f, sound, countOf(sound)},
            {"FILTER", filterColour, oscFilterButtons, 2, 2, 110.0f, oscFilterKnobs, countOf(oscFilterKnobs)},
            {"DISTORTION", distColour, oscDistButtons, 1, 1, 60.0f, oscDistKnobs, countOf(oscDistKnobs)},
        };
        ImGui::PushID(osc);
        if (stacked) {   // a page of its own: the sound above, the filter and distortion under it
            const float h = (room.y - gap) * 0.5f;
            sectionRow(index, row, 1, at, ImVec2(room.x, h));
            sectionRow(index, row + 1, 2, ImVec2(at.x, at.y + h + gap), ImVec2(room.x, h));
        } else {
            sectionRow(index, row, 3, at, room);
        }
        ImGui::PopID();
    };
    if (part == 0) {   // a page: the kick, then humanize and the layers
        const float h = (size.y - gap) * 0.5f;
        sectionRow(index, general, 3, pos, ImVec2(size.x, h));
        ImGui::PushID("b");
        sectionRow(index, general + 3, 1, ImVec2(pos.x, pos.y + h + gap), ImVec2(size.x * 0.3f, h));
        geonkickLayers(index, ImVec2(pos.x + size.x * 0.3f + gap, pos.y + h + gap), ImVec2(size.x * 0.7f - gap, h));
        ImGui::PopID();
    } else if (part > 0) {
        oscillator(std::min(part, 3) - 1, pos, size, true);
    } else {
        // all of it: the kick and the layers across the top, the layer's oscillators a row each
        const float topH = std::min(Theme::px(150.0f), (size.y - 3.0f * gap) * 0.3f);
        const float layersW = size.x * 0.27f;
        sectionRow(index, general, 4, pos, ImVec2(size.x - layersW - gap, topH));
        geonkickLayers(index, ImVec2(pos.x + size.x - layersW, pos.y), ImVec2(layersW, topH));
        const float oscTop = pos.y + topH + gap;
        const float rowH = (pos.y + size.y - oscTop - 2.0f * gap) / 3.0f;
        for (int k = 0; k < 3; ++k)
            oscillator(k, ImVec2(pos.x, oscTop + static_cast<float>(k) * (rowH + gap)), ImVec2(size.x, rowH), false);
    }
    ImGui::PopID();
}

void DrumSynthView::drawWeirdPanel(int index, ImVec2 pos, ImVec2 size)
{
    // WeirdDrums' editor: the oscillator with its pitch envelope and LFO, the noise with its
    // filter and envelope, and the mix of the two
    const float gap = gapPx();
    const float rowH = (size.y - gap) * 0.5f;
    static const int oscWave[] = {wd(3)};
    static const int osc[] = {wd(2), wd(0), wd(1)};
    static const int pitch[] = {wd(4), wd(5)};
    static const int lfo[] = {wd(6), wd(7)};
    static const int noiseType[] = {wd(8)};
    static const int noise[] = {wd(9), wd(10), wd(11), wd(12)};
    static const int out[] = {wd(13), wd(14), wd(15)};
    const Section top[] = {
        {"OSCILLATOR", oscColours[0], oscWave, 1, 1, 90.0f, osc, countOf(osc), 0, 380.0f},
        {"PITCH ENVELOPE", humanColour, nullptr, 0, 1, 0.0f, pitch, countOf(pitch)},
        {"LFO", layerColour, nullptr, 0, 1, 0.0f, lfo, countOf(lfo)},
    };
    const Section bottom[] = {
        {"NOISE", filterColour, noiseType, 1, 1, 90.0f, noise, countOf(noise), 1, 380.0f},
        {"OUTPUT", kickColour, nullptr, 0, 1, 0.0f, out, countOf(out)},
    };
    ImGui::PushID("weird");
    sectionRow(index, top, 3, pos, ImVec2(size.x, rowH));
    ImGui::PushID("b");
    // the plugin's bottom bar: INIT and RAND, beside the output
    const float patchW = std::min(Theme::px(150.0f), size.x * 0.14f);
    sectionRow(index, bottom, 2, ImVec2(pos.x, pos.y + rowH + gap), ImVec2(size.x - patchW - gap, rowH));
    {
        const ImU32 patchColour = IM_COL32(150, 156, 170, 255);
        const Theme::AccentScope accent(patchColour);
        const ImVec4 in = section(ImVec2(pos.x + size.x - patchW, pos.y + rowH + gap), ImVec2(patchW, rowH), "PATCH", patchColour);
        const float buttonH = std::min(Theme::px(52.0f), (in.w - in.y - gap) * 0.5f);
        const float y0 = in.y + (in.w - in.y - 2.0f * buttonH - gap) * 0.5f;
        ImGui::SetCursorScreenPos(ImVec2(in.x, y0));
        if (widgets::button("init", "INIT", ImVec2(in.z - in.x, buttonH)))
            for (int c = 0; c < S::weirdDrumsControls; ++c) sound(index, wd(c)).set(S::info(wd(c)).def);
        ImGui::SetCursorScreenPos(ImVec2(in.x, y0 + buttonH + gap));
        if (widgets::button("rand", "RAND", ImVec2(in.z - in.x, buttonH)))
            randomizeWeird(index);
    }
    ImGui::PopID();
    ImGui::PopID();
}

void DrumSynthView::drawWeirdGraph(int index, int which, ImVec2 p0, ImVec2 p1)
{
    // the cell's envelopes (WeirdDrums::Envelope): from a floor of 1e-4 up to 1 and back, each
    // stretch exponential; the pitch sweeps from FREQ + 1 kHz x P ENV down to FREQ in P RATE
    const auto physical = [&](int c) { return S::physical(wd(c), sound(index, wd(c)).value()); };
    const float oscA = std::max(physical(0), 0.0001f), oscD = std::max(physical(1), 0.0001f);
    const float noiseA = std::max(physical(11), 0.0001f), noiseD = std::max(physical(12), 0.0001f);
    const float rate = std::max(physical(5), 0.001f);
    const float amount = std::clamp(sound(index, wd(4)).value(), 0.0f, 1.0f);
    const float freq = std::max(physical(2), 20.0f);
    const float total = std::max(oscA + oscD, noiseA + noiseD);
    const auto level = [](float t, float a, float d) {
        constexpr float floorDb = -9.21034f;   // ln(1e-4)
        if (t < a) return std::exp(floorDb * (1.0f - t / a));
        if (t < a + d) return std::exp(floorDb * (t - a) / d);
        return 0.0f;
    };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 70), Theme::px(5.0f));
    const float inset = Theme::px(8.0f);
    const ImVec2 g0(p0.x + inset, p0.y + inset + Theme::px(14.0f)), g1(p1.x - inset, p1.y - inset);
    dl->AddLine(ImVec2(g0.x, g1.y), ImVec2(g1.x, g1.y), IM_COL32(255, 255, 255, 60), 1.0f);
    constexpr int steps = 120;
    const auto plot = [&](auto value, ImU32 colour, bool fill) {
        ImVec2 points[steps + 1];
        for (int i = 0; i <= steps; ++i) {
            const float t = total * static_cast<float>(i) / steps;
            points[i] = ImVec2(g0.x + (g1.x - g0.x) * static_cast<float>(i) / steps, g1.y - (g1.y - g0.y) * std::clamp(value(t), 0.0f, 1.0f));
        }
        if (fill)
            for (int i = 0; i < steps; ++i)
                dl->AddQuadFilled(points[i], points[i + 1], ImVec2(points[i + 1].x, g1.y), ImVec2(points[i].x, g1.y), withAlpha(colour, 0.2f));
        dl->AddPolyline(points, steps + 1, colour, Theme::px(2.0f));
    };
    char text[64];
    if (which == 0) {
        plot([&](float t) { return level(t, oscA, oscD); }, oscColours[0], true);
        // the pitch, on a scale up to where the sweep starts
        const float top = freq + 1000.0f * amount;
        if (amount > 0.0f)
            plot([&](float t) { return (freq + (top - freq) * level(t, rate, rate)) / top; }, humanColour, false);
        std::snprintf(text, sizeof text, "LEVEL %.0f ms   PITCH %.0f > %.0f Hz", static_cast<double>(oscA + oscD) * 1000.0,
                      static_cast<double>(top), static_cast<double>(freq));
    } else {
        plot([&](float t) { return level(t, noiseA, noiseD); }, filterColour, true);
        std::snprintf(text, sizeof text, "NOISE %.0f ms", static_cast<double>(noiseA + noiseD) * 1000.0);
    }
    widgets::textLeft(ImVec2(p0.x + inset, p0.y + Theme::px(3.0f)), ImVec2(p1.x - inset, p0.y + Theme::px(20.0f)), text, Theme::px(11.0f),
                      IM_COL32(230, 230, 230, 200));
}

void DrumSynthView::randomizeWeird(int index)
{
    // as the plugin's RAND: every control anywhere over its range (on its own curve, so a time
    // or a frequency spreads as the knob does), but the output level, which it leaves alone
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int c = 0; c < S::weirdDrumsControls; ++c) {
        if (wd(c) == wd(15)) continue;   // LEVEL
        Parameter& target = sound(index, wd(c));
        const int options = static_cast<int>(target.options().size());
        if (options > 0) target.set(static_cast<float>(std::min(options - 1, static_cast<int>(unit(rng) * static_cast<float>(options)))));
        else target.setNormalized(unit(rng));
    }
}

void DrumSynthView::drawMeshPanel(int index, ImVec2 pos, ImVec2 size)
{
    // MESH: what strikes it and the body it strikes, above; the mesh, how the two feed each
    // other, and the output, below. Each section in its own colour.
    const float gap = gapPx();
    const float rowH = (size.y - gap) * 0.5f;
    static const int exciterButton[] = {pm(0)};
    static const int exciter[] = {pm(1), pm(2), pm(3), pm(4)};
    static const int bodyButton[] = {pm(5)};
    static const int body[] = {pm(6), pm(7), pm(8), pm(9), pm(10)};
    static const int meshKnobs[] = {pm(11), pm(12), pm(13), pm(14), pm(15)};
    static const int couple[] = {pm(16), pm(17)};
    static const int out[] = {pm(18), pm(19), pm(20)};
    const ImU32 exciterColour = IM_COL32(236, 120, 64, 255), bodyColour = IM_COL32(222, 178, 64, 255);
    const ImU32 meshColour = IM_COL32(72, 180, 220, 255), coupleColour = IM_COL32(160, 112, 224, 255);
    const Section top[] = {
        {"EXCITER", exciterColour, exciterButton, 1, 1, 100.0f, exciter, countOf(exciter)},
        {"BODY", bodyColour, bodyButton, 1, 1, 110.0f, body, countOf(body), 10, 260.0f},
    };
    const Section bottom[] = {
        {"MESH", meshColour, nullptr, 0, 1, 0.0f, meshKnobs, countOf(meshKnobs), 11, 150.0f},
        {"COUPLING", coupleColour, nullptr, 0, 1, 0.0f, couple, countOf(couple)},
        {"OUTPUT", kickColour, nullptr, 0, 1, 0.0f, out, countOf(out)},
    };
    ImGui::PushID("mesh");
    sectionRow(index, top, 2, pos, ImVec2(size.x, rowH));
    ImGui::PushID("b");
    sectionRow(index, bottom, 3, ImVec2(pos.x, pos.y + rowH + gap), ImVec2(size.x, rowH));
    ImGui::PopID();
    ImGui::PopID();
}

void DrumSynthView::drawMeshGraph(int index, int which, ImVec2 p0, ImVec2 p1)
{
    const auto physical = [&](int c) { return S::physical(pm(c), sound(index, pm(c)).value()); };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 70), Theme::px(5.0f));
    const float inset = Theme::px(8.0f);
    const ImVec2 g0(p0.x + inset, p0.y + inset + Theme::px(14.0f)), g1(p1.x - inset, p1.y - inset);
    char text[64];
    if (which == 0) {
        // the modes: a line each at its frequency (20 Hz .. 20 kHz, log), as tall as a strike
        // there sounds it, as bright as it rings long
        const int bodyNow = std::clamp(static_cast<int>(std::lround(sound(index, pm(5)).value())), 0, mesh::bodyCount - 1);
        const double f0 = std::max(10.0f, physical(6)) * std::exp2(sound(index, pm(20)).value() / 12.0);
        const double decay = std::max(0.004f, physical(7));
        const double damping = 1.6 * std::clamp(sound(index, pm(8)).value(), 0.0f, 1.0f);
        const double stretch = 0.8 + 0.4 * std::clamp(sound(index, pm(9)).value(), 0.0f, 1.0f);
        const double where = std::clamp(sound(index, pm(2)).value(), 0.0f, 1.0f);
        const auto xOf = [&](double f) { return g0.x + (g1.x - g0.x) * static_cast<float>(std::log(f / 20.0) / std::log(1000.0)); };
        for (double f : {100.0, 1000.0, 10000.0}) dl->AddLine(ImVec2(xOf(f), g0.y), ImVec2(xOf(f), g1.y), IM_COL32(255, 255, 255, 30), 1.0f);
        dl->AddLine(ImVec2(g0.x, g1.y), ImVec2(g1.x, g1.y), IM_COL32(255, 255, 255, 60), 1.0f);
        const ImU32 colour = Theme::accent(1.0f);
        for (int k = 0; k < mesh::modeCount; ++k) {
            const double ratio = std::pow(mesh::ratio(bodyNow, k), stretch);
            const double f = f0 * ratio;
            if (f < 20.0 || f > 20000.0) continue;
            const double t60 = std::max(0.004, decay * std::pow(ratio, -damping));
            const float bright = static_cast<float>(std::clamp(0.3 + 0.7 * std::log10(1.0 + 9.0 * std::min(1.0, t60 / 2.0)), 0.3, 1.0));
            const float h = static_cast<float>(mesh::weight(k, where)) * (g1.y - g0.y);
            const float x = xOf(f);
            dl->AddLine(ImVec2(x, g1.y), ImVec2(x, g1.y - h), withAlpha(colour, bright), Theme::px(k == 0 ? 3.0f : 2.0f));
            dl->AddCircleFilled(ImVec2(x, g1.y - h), Theme::px(2.5f), withAlpha(colour, bright));
        }
        std::snprintf(text, sizeof text, "%s  %.0f Hz", mesh::bodyNames[bodyNow], f0);
        widgets::text(ImVec2(p0.x + inset, p0.y + Theme::px(4.0f)), text, Theme::px(13.0f), IM_COL32(255, 255, 255, 170));
        return;
    }
    // the mesh: its junctions, where the stick lands (the POSITION along the middle row), the two
    // places it is heard (L, R); the rim as thick as it is bent; a ripple out from the strike
    constexpr int side = 8;
    const float cell = std::min((g1.x - g0.x), (g1.y - g0.y)) / side;
    const ImVec2 o(g0.x + ((g1.x - g0.x) - cell * side) * 0.5f, g0.y + ((g1.y - g0.y) - cell * side) * 0.5f);
    const float nonlin = std::clamp(sound(index, pm(15)).value(), 0.0f, 1.0f);
    const float mix = std::clamp(sound(index, pm(11)).value(), 0.0f, 1.0f);
    const ImU32 colour = Theme::accent(1.0f);
    dl->AddRect(o, ImVec2(o.x + cell * side, o.y + cell * side), withAlpha(colour, 0.35f + 0.65f * nonlin), Theme::px(4.0f),
                Theme::px(1.0f + 4.0f * nonlin));
    const int strikeCol = 3 - static_cast<int>(std::lround(std::clamp(sound(index, pm(2)).value(), 0.0f, 1.0f) * 3.0f));
    const float t = static_cast<float>(ImGui::GetTime());
    for (int row = 0; row < side; ++row)
        for (int col = 0; col < side; ++col) {
            const ImVec2 c(o.x + cell * (static_cast<float>(col) + 0.5f), o.y + cell * (static_cast<float>(row) + 0.5f));
            const float d = std::hypot(static_cast<float>(col - strikeCol), static_cast<float>(row - 3));
            const float ripple = 0.5f + 0.5f * std::sin(6.0f * t - 1.6f * d);
            dl->AddCircleFilled(c, Theme::px(2.5f) + cell * 0.12f * ripple * mix, withAlpha(colour, 0.6f + 0.4f * mix * ripple), 12);
        }
    const auto mark = [&](int row, int col, const char* label, ImU32 c) {
        const ImVec2 at(o.x + cell * (static_cast<float>(col) + 0.5f), o.y + cell * (static_cast<float>(row) + 0.5f));
        dl->AddCircle(at, cell * 0.38f, c, 16, Theme::px(2.0f));
        widgets::text(ImVec2(at.x + cell * 0.3f, at.y - cell * 0.6f), label, Theme::px(11.0f), c);
    };
    mark(3, strikeCol, "HIT", IM_COL32(255, 200, 80, 255));
    mark(2, 5, "L", IM_COL32(255, 255, 255, 200));
    mark(5, 2, "R", IM_COL32(255, 255, 255, 200));
    const int segment = 1 + static_cast<int>(std::lround(std::clamp(sound(index, pm(12)).value(), 0.0f, 1.0f) * 15.0f));
    std::snprintf(text, sizeof text, "8 x 8, %d SAMPLES A SEGMENT", segment);
    widgets::text(ImVec2(p0.x + inset, p0.y + Theme::px(4.0f)), text, Theme::px(13.0f), IM_COL32(255, 255, 255, 170));
}

void DrumSynthView::drawAcousticPanel(int index, ImVec2 pos, ImVec2 size, int part)
{
    // ACOUSTIC: which drum, a button each, and what was measured of it; under it how it is struck,
    // what rings, what rattles, and the output. A smaller screen has it on two pages.
    const float gap = gapPx();
    static const int stroke[] = {ac(1), ac(2), ac(3), ac(4)};
    static const int shell[] = {ac(5), ac(6), ac(7), ac(8), ac(9)};
    static const int wires[] = {ac(10), ac(11), ac(12)};
    static const int out[] = {ac(13), ac(14), ac(15), ac(16)};
    const ImU32 drumColour = IM_COL32(222, 178, 64, 255), strokeColour = IM_COL32(236, 120, 64, 255);
    const ImU32 shellColour = IM_COL32(72, 180, 220, 255), wireColour = IM_COL32(160, 112, 224, 255);
    const Section middle[] = {
        {"STROKE", strokeColour, nullptr, 0, 1, 0.0f, stroke, countOf(stroke)},
        {"SHELL", shellColour, nullptr, 0, 1, 0.0f, shell, countOf(shell)},
    };
    const Section bottom[] = {
        {"WIRES", wireColour, nullptr, 0, 1, 0.0f, wires, countOf(wires)},
        {"OUTPUT", kickColour, nullptr, 0, 1, 0.0f, out, countOf(out)},
    };
    ImGui::PushID("acoustic");
    const auto drums = [&](float height) {
        const ImVec4 in = section(pos, ImVec2(size.x, height), "DRUM", drumColour);
        const float right = optionGrid(index, ac(0), 5, (in.z - in.x) * (part < 0 ? 0.62f : 0.72f), in);
        drawAcousticGraph(index, ImVec2(right + gap, in.y), ImVec2(in.z, in.w));
    };
    if (part == 0) {
        const float topH = (size.y - gap) * 0.55f;
        drums(topH);
        sectionRow(index, middle, 1, ImVec2(pos.x, pos.y + topH + gap), ImVec2(size.x, size.y - topH - gap));
    } else if (part > 0) {
        const float rowH = (size.y - gap) * 0.5f;
        sectionRow(index, middle + 1, 1, pos, ImVec2(size.x, rowH));
        ImGui::PushID("b");
        sectionRow(index, bottom, 2, ImVec2(pos.x, pos.y + rowH + gap), ImVec2(size.x, rowH));
        ImGui::PopID();
    } else {
        const float topH = (size.y - 2.0f * gap) * 0.40f, rowH = (size.y - 2.0f * gap) * 0.30f;
        drums(topH);
        sectionRow(index, middle, 2, ImVec2(pos.x, pos.y + topH + gap), ImVec2(size.x, rowH));
        ImGui::PushID("b");
        sectionRow(index, bottom, 2, ImVec2(pos.x, pos.y + topH + rowH + 2.0f * gap), ImVec2(size.x, rowH));
        ImGui::PopID();
    }
    ImGui::PopID();
}

void DrumSynthView::drawAcousticGraph(int index, ImVec2 p0, ImVec2 p1)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 70), Theme::px(5.0f));
    const float inset = Theme::px(8.0f);
    const ImVec2 g0(p0.x + inset, p0.y + inset), g1(p1.x - inset, p1.y - inset);
    if (g1.x - g0.x < Theme::px(60.0f)) return;
    const int which = std::clamp(sound(index, ac(0)).intValue(), 0, acoustic::drumCount - 1);
    const acoustic::Drum& d = acoustic::drums[which];
    const float larger = std::exp2(2.0f * (sound(index, ac(6)).value() - 0.5f));
    const float pitch = std::exp2(sound(index, ac(5)).value() / 12.0f) / larger;
    const float noisePitch = which >= acoustic::firstCymbal ? pitch : 1.0f / std::sqrt(larger);
    const auto around = [](float v) { return 20.0f * std::log10(std::max(1e-4f, 4.0f * v * v)); };
    const float shellDb = around(sound(index, ac(7)).value()), wiresDb = around(sound(index, ac(10)).value());
    const auto xOf = [&](float f) { return g0.x + (g1.x - g0.x) * std::log(f / 20.0f) / std::log(1000.0f); };
    const auto yOf = [&](float db) { return g1.y - (g1.y - g0.y) * std::clamp((db + 66.0f) / 66.0f, 0.0f, 1.0f); };
    for (float f : {100.0f, 1000.0f, 10000.0f}) dl->AddLine(ImVec2(xOf(f), g0.y), ImVec2(xOf(f), g1.y), IM_COL32(255, 255, 255, 30), 1.0f);
    // the noise behind: a bar a band, its stroke and its wash together
    for (const acoustic::Band& b : d.bands) {
        const float level = std::hypot(b.stroke[2], b.wash[2]);
        if (level <= 0.0f) continue;
        const float f0 = b.f * noisePitch * 0.87f, f1 = b.f * noisePitch * 1.15f;
        if (f0 < 20.0f || f1 > 20000.0f) continue;
        dl->AddRectFilled(ImVec2(xOf(f0), yOf(20.0f * std::log10(level) + wiresDb)), ImVec2(xOf(f1), g1.y), IM_COL32(160, 112, 224, 110));
    }
    // the modes: a line each, as tall as it sounds at a hard hit, brighter the longer it rings
    const ImU32 colour = Theme::accent(1.0f);
    for (const acoustic::Mode& m : d.modes) {
        const float f = m.f * pitch;
        if (f < 20.0f || f > 20000.0f || m.level[2] <= 0.0f) continue;
        const float bright = std::clamp(0.35f + 0.65f * std::log10(1.0f + 9.0f * std::min(1.0f, m.t60)), 0.35f, 1.0f);
        dl->AddLine(ImVec2(xOf(f), g1.y), ImVec2(xOf(f), yOf(20.0f * std::log10(m.level[2]) + shellDb)), withAlpha(colour, bright), Theme::px(1.5f));
    }
    dl->AddLine(ImVec2(g0.x, g1.y), ImVec2(g1.x, g1.y), IM_COL32(255, 255, 255, 60), 1.0f);
}
