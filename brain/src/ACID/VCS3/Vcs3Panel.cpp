#include "Vcs3Panel.hpp"

#include "AUDIO/Engine.hpp"
#include "CELLS/Synths.hpp"
#include "CORE/Parameters.hpp"
#include "MIDI/LiveKeys.hpp"
#include "NOTES/KeyArp.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

/// @file Vcs3Panel.cpp
/// @brief The VCS3 drawn and played (Vcs3Panel.hpp).

namespace {
using N = widgets::Neon;
constexpr float pi = 3.14159265f, tau = 6.28318531f;
constexpr float faceWidth = 2000.0f, faceHeight = 770.0f, keysHeight = 230.0f;
constexpr float top = 76.0f, foot = faceHeight - 16.0f;       ///< the two panels'
constexpr float upLeft = 18.0f, upRight = 1000.0f, deskLeft = 1012.0f, deskRight = 1982.0f;
constexpr float cellW = (upRight - upLeft) / 8.0f, rowH = (foot - top) / 4.0f;
constexpr float pinW = 31.0f, pinH = 28.0f;

// the knobs' caps, as the later ones had them
constexpr ImU32 frequencyHue = N::blue, shapeHue = N::green, levelHue = N::white, toneHue = N::yellow, envelopeHue = N::red;

/// A source's own light, on the board as on its panel.
constexpr ImU32 rowHue[Vcs3::rows] = {N::cyan, N::cyan, N::blue, N::blue, N::violet, N::violet, N::white, N::yellow,
                                      N::yellow, N::orange, N::red, N::red, N::pink, N::green, N::cyan, N::cyan};
constexpr const char* rowShort[Vcs3::rows] = {"OSC1 SINE", "OSC1 RAMP", "OSC2 SQR", "OSC2 TRI", "OSC3 SQR", "OSC3 TRI", "NOISE", "IN1 KEYS",
                                              "IN2 TOUCH", "FILTER", "TRAPEZOID", "ENV SIGNL", "RING MOD", "REVERB", "STICK X", "STICK Y"};
constexpr const char* columnShort[Vcs3::columns] = {"METER", "OUT 1", "OUT 2", "ENVELP", "RING A", "RING B", "REVERB", "FILTER",
                                                    "OSC 1", "OSC 2", "OSC 3", "DECAY", "RV MIX", "FILTER", "LEVEL1", "LEVEL2"};
constexpr const char* columnTiny[Vcs3::columns] = {"MTR", "O1", "O2", "ENV", "R A", "R B", "REV", "FLT", "F1", "F2", "F3", "DEC", "MIX", "FLT", "L1", "L2"};   // where it is low
constexpr ImU32 pinHue[Vcs3::pinKinds] = {0, N::white, N::yellow, N::green};

float ease(float from, float to, float seconds) { return from + (to - from) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime / seconds)); }
float nowSeconds() { return static_cast<float>(std::fmod(ImGui::GetTime(), 3600.0)); }
}  // namespace

Parameter* Vcs3Panel::p(int control) const { return params.find(synths::owner(synths::vcs3, index) + "." + Vcs3::spec(control).key); }
int Vcs3Panel::sw(int control) const { const Parameter* q = p(control); return q ? q->intValue() : 0; }
float Vcs3Panel::value(int control) const { const Parameter* q = p(control); return q ? q->value() : Vcs3::spec(control).def; }

// --- what the cell shows -----------------------------------------------------------------------------------
void Vcs3Panel::lights()
{
    auto& synth = engine.vcs3(index);
    static const char* const demo = std::getenv("TWONK_VCS3_DEMO");   // a picture for the documentation, with no sound running: the sound's number
    if (demo && preset != std::atoi(demo) % static_cast<int>(Vcs3::presets().size())) choosePreset(std::atoi(demo));
    for (int l = 0; l < Vcs3::lights; ++l) {
        float x = synth.state(cell::stMemory + l);
        if (demo) x = l < Vcs3::rows ? 0.4f + 2.2f * N::share(l * 5 + 3) : l == Vcs3::lTrapezoid ? 0.8f : l == Vcs3::lMeter ? 1.1f : l <= Vcs3::lOut2 ? 0.9f : 0.0f;
        lamp[static_cast<std::size_t>(l)] = x;
    }
    for (int r = 0; r < Vcs3::rows; ++r) {
        float& g = glow[static_cast<std::size_t>(r)];
        const float to = std::min(1.0f, std::sqrt(std::fabs(lamp[static_cast<std::size_t>(r)]) / 2.5f));
        g = ease(g, to, to > g ? 0.02f : 0.12f);
    }
    needle = ease(needle, std::clamp(lamp[Vcs3::lMeter], -4.0f, 4.0f), 0.09f);
    const float out = std::min(1.0f, std::max(std::fabs(lamp[Vcs3::lOut1]), std::fabs(lamp[Vcs3::lOut2])));
    loud = ease(loud, out, out > loud ? 0.02f : 0.15f);
}

// --- its parts -------------------------------------------------------------------------------------------------
void Vcs3Panel::title(const char* name, float x, float y, float w, char letter)
{
    const float letters = static_cast<float>(std::string(name).size()) * 6.0f * std::max(2.0f, std::floor(ui.px(2.0f) + 0.5f));   // pixels
    const float bar = std::min(letters / (ui.s * ui.wide) + 18.0f, letter ? w - 26.0f : w);
    ui.fill(x, y, bar, 19, N::tint(N::cyan, 0.24f));
    ui.fill(x, y, 4, 19, N::cyan);
    ui.write(name, x + 8, y + 10, bar - 8, 2.0f, N::white, -1);
    if (letter) tag(std::string(1, letter), x + bar + 14, y + 10, true, 0.0f);
}

void Vcs3Panel::tag(const std::string& text, float x, float y, bool round, float lit)
{
    const ImVec2 c = ui.at(x, y);
    const float r = std::max(ui.px(9.0f), 8.0f), half = text.size() > 1 ? r * 1.45f : r;
    const ImU32 plate = N::mix(IM_COL32(200, 205, 235, 255), N::yellow, lit);
    if (round) ui.dl->AddCircleFilled(c, r * 1.1f, plate, 18);
    else ui.dl->AddRectFilled(ImVec2(c.x - half, c.y - r), ImVec2(c.x + half, c.y + r), plate);
    const float w = 2.0f * half / (ui.s * ui.wide);
    ui.write(text, x - w * 0.5f, y, w, 2.0f, N::night);
}

void Vcs3Panel::wave(Wave kind, float shape, float x, float y, float w, float h, ImU32 colour)
{
    if (kind == Wave::none) return;
    constexpr int points = 41;
    ImVec2 q[points];
    const float at = std::clamp(shape, 0.03f, 0.97f);
    for (int k = 0; k < points; ++k) {
        const float u = static_cast<float>(k) / static_cast<float>(points - 1) * 1.5f, c = u - std::floor(u);
        float v = 0.0f;
        switch (kind) {
        case Wave::sine: {   // at the knob's ends half of it is turned over: the cusps of the original
            const float s = std::sin(pi * c);
            v = std::sin(tau * c) * std::sin(shape * pi) + (1.27f - 2.0f * s) * std::cos(shape * pi);
            break;
        }
        case Wave::ramp: v = 1.0f - 2.0f * c; break;
        case Wave::square: v = c < at ? 1.0f : -1.0f; break;
        case Wave::triangle: v = c < at ? -1.0f + 2.0f * c / at : 1.0f - 2.0f * (c - at) / (1.0f - at); break;
        case Wave::none: break;
        }
        q[k] = ui.at(x + w * static_cast<float>(k) / static_cast<float>(points - 1), y - 0.5f * h * std::clamp(v, -1.0f, 1.0f));
    }
    ui.path(q, points, colour, 2.0f, 4.0f);
}

/// A black knob with a coloured cap and a white dot, over a scale of 0 to 10.
void Vcs3Panel::knob(int control, const char* label, float x, float y, float r, ImU32 colour, float room, Wave kind)
{
    Parameter* q = p(control);
    if (!q) return;
    const widgets::Neon u = ui.round(x);
    float v = q->value();
    bool held = false;
    ImGui::PushID(control);
    if (u.turn("k", x, y, r, v, q->defaultValue(), 260.0f, held)) q->set(v);
    ImGui::PopID();
    for (int k = 0; k <= 10; ++k) {
        const float a = 2.356f + 4.712f * static_cast<float>(k) / 10.0f;
        const bool lit = static_cast<float>(k) <= v * 10.0f + 0.05f;
        const float far = k % 5 == 0 ? 1.34f : 1.25f;
        u.line(x + std::cos(a) * r * 1.06f, y + std::sin(a) * r * 1.06f, x + std::cos(a) * r * far, y + std::sin(a) * r * far, N::tint(lit ? colour : N::dim, lit ? 1.0f : 0.4f), 2.0f);
    }
    ImDrawList* const dl = ui.dl;
    const ImVec2 c = u.at(x, y);
    dl->AddCircleFilled(c, u.px(r), IM_COL32(4, 4, 12, 255), 32);
    dl->AddCircle(c, u.px(r * 0.97f), N::tint(colour, held ? 1.0f : 0.8f), 32, std::max(1.0f, u.px(2.0f)));
    if (held) dl->AddCircle(c, u.px(r * 1.05f), N::tint(colour, 0.25f), 32, u.px(8.0f));
    dl->AddCircleFilled(c, u.px(r * 0.56f), N::tint(colour, held ? 0.75f : 0.42f), 28);
    dl->AddCircle(c, u.px(r * 0.56f), N::tint(colour, 0.9f), 28, 1.0f);
    const float a = 2.356f + 4.712f * v;
    dl->AddCircleFilled(u.at(x + std::cos(a) * r * 0.77f, y + std::sin(a) * r * 0.77f), std::max(2.0f, u.px(r * 0.13f)), N::white, 12);
    const float over = y - r * 1.25f - 12.0f, under = y + r * 1.25f + 7.0f;
    if (kind == Wave::none) ui.write(label, x - room * 0.5f, over, room, 2.0f, N::tint(N::white, 0.85f));
    const std::string text = Vcs3::valueText(control, v);
    ui.write(text, x - room * 0.5f, under, room, 2.0f, held ? N::white : N::tint(N::mix(colour, N::white, 0.5f), 0.9f), 0, held ? 5.0f : 0.0f);
}

/// The oscillators' vernier: a silver scale that turns under its mark, and a knob that turns it slowly. Its readout touched
/// puts it on the nearest note.
void Vcs3Panel::dial(int control, const char* label, char letter, float x, float y, float r, float room)
{
    Parameter* q = p(control);
    if (!q) return;
    const widgets::Neon u = ui.round(x);
    float v = q->value();
    bool held = false;
    ImGui::PushID(control);
    if (u.turn("k", x, y, r, v, q->defaultValue(), 900.0f, held)) q->set(v);
    ImDrawList* const dl = ui.dl;
    const ImVec2 c = u.at(x, y);
    dl->AddCircleFilled(c, u.px(r * 1.12f), IM_COL32(4, 4, 12, 255), 40);
    dl->AddCircleFilled(c, u.px(r * 1.05f), IM_COL32(52, 60, 104, 255), 40);
    dl->AddCircle(c, u.px(r * 1.1f), N::tint(frequencyHue, held ? 1.0f : 0.8f), 40, std::max(1.0f, u.px(held ? 4.0f : 2.5f)));
    for (int k = 0; k <= 50; ++k) {   // ten numbers over most of a turn, what the knob is at under the mark
        const float a = -0.5f * pi + (static_cast<float>(k) / 50.0f - v) * 5.4f;
        const bool whole = k % 5 == 0;
        const float in = whole ? 0.74f : 0.90f;
        u.line(x + std::cos(a) * r * in, y + std::sin(a) * r * in, x + std::cos(a) * r * 1.02f, y + std::sin(a) * r * 1.02f, N::tint(N::white, whole ? 0.95f : 0.45f), whole ? 2.0f : 1.0f);
    }
    dl->AddCircleFilled(c, u.px(r * 0.66f), IM_COL32(6, 6, 18, 255), 32);
    for (int k = 0; k < 8; ++k) {   // the knob's flutes, geared
        const float a = v * 5.4f * 5.0f + tau * static_cast<float>(k) / 8.0f;
        dl->AddCircleFilled(u.at(x + std::cos(a) * r * 0.50f, y + std::sin(a) * r * 0.50f), u.px(r * 0.13f), N::tint(frequencyHue, 0.8f), 12);
    }
    dl->AddCircleFilled(c, u.px(r * 0.40f), N::tint(frequencyHue, held ? 0.95f : 0.6f), 28);
    const ImVec2 mark[3] = {u.at(x - 7, y - r * 1.22f), u.at(x + 7, y - r * 1.22f), u.at(x, y - r * 0.92f)};
    dl->AddTriangleFilled(mark[0], mark[1], mark[2], N::yellow);

    const float over = y - r * 1.25f - 12.0f, under = y + r * 1.25f + 7.0f;
    ui.write(label, x - room * 0.5f, over, room - 24.0f, 2.0f, N::tint(N::white, 0.85f));
    tag(std::string(1, letter), x + room * 0.5f - 11.0f, over, false, 0.0f);
    ImGui::SetCursorScreenPos(ui.at(x - room * 0.5f, under - 9));
    if (widgets::touch::button("note", ImVec2(ui.across(room), ui.px(22)))) {
        const bool third = control == Vcs3::freq3, ladder = control == Vcs3::cutoff;
        const float hz = third ? Vcs3::hz3(v) : ladder ? Vcs3::cutoffHz(v) : Vcs3::hz(v);
        const float note = 440.0f * std::exp2(std::round(12.0f * std::log2(hz / 440.0f)) / 12.0f);
        q->set(std::clamp(third ? Vcs3::dial3(note) : ladder ? std::log2(note / 5.0f) / 11.5f : Vcs3::dial(note), 0.0f, 1.0f));
    }
    const bool touched = widgets::touch::hold().held;
    ui.write(Vcs3::valueText(control, v), x - room * 0.5f, under, room, 2.0f, held || touched ? N::white : N::mix(frequencyHue, N::white, 0.5f), 0, held || touched ? 5.0f : 0.0f);
    ImGui::PopID();
}

void Vcs3Panel::pick(int control, const char* label, float x, float y, float w, float h, ImU32 colour)
{
    Parameter* q = p(control);
    if (!q) return;
    const int n = std::max(2, Vcs3::spec(control).positions), v = std::clamp(q->intValue(), 0, n - 1);
    ui.write(label, x - 4, y - 9, w + 8, 2.0f, N::tint(colour, 0.95f));
    ImGui::PushID(control);
    if (ui.button("p", Vcs3::positionName(control, v), x, y, w, h, colour, false, 2.0f)) q->set(static_cast<float>((v + 1) % n));
    ImGui::PopID();
}

/// A toggle with a red bat, down when it is on.
void Vcs3Panel::toggle(int control, const char* label, float x, float y, ImU32 colour)
{
    Parameter* q = p(control);
    if (!q) return;
    const bool on = q->intValue() != 0;
    ImGui::PushID(control);
    ImGui::SetCursorScreenPos(ui.at(x - 50, y - 13));
    if (widgets::touch::button("t", ImVec2(ui.across(100), ui.px(30)))) q->set(on ? 0.0f : 1.0f);
    ImGui::PopID();
    const widgets::Neon u = ui.round(x);
    const float tx = x - 28;
    ui.dl->AddCircle(u.at(tx, y), u.px(8), N::dim, 16, std::max(1.0f, u.px(2.5f)));
    u.line(tx, y, tx, y + (on ? 13.0f : -13.0f), colour, 6.0f, on ? 8.0f : 0.0f);
    u.write(label, x - 12, y, 60, 2.0f, on ? colour : N::tint(N::white, 0.7f), -1, on ? 5.0f : 0.0f);
}

// --- the sounds ------------------------------------------------------------------------------------------------
void Vcs3Panel::choosePreset(int k)
{
    const auto& list = Vcs3::presets();
    preset = (k + static_cast<int>(list.size())) % static_cast<int>(list.size());
    for (int c = 0; c < Vcs3::volume; ++c) {
        float v = Vcs3::spec(c).def;
        for (const auto& [control, to] : list[static_cast<std::size_t>(preset)].values)
            if (control == c) v = to;
        if (Parameter* q = p(c); q && q->value() != v) q->set(v);
    }
}

void Vcs3Panel::presetBar(float x, float y, float w, float h)
{
    // the one its knobs are at, else the one it started from
    const auto& list = Vcs3::presets();
    const auto is = [&](const Vcs3::Preset& one) {
        for (int c = 0; c < Vcs3::volume; ++c) {
            float v = Vcs3::spec(c).def;
            for (const auto& [control, to] : one.values)
                if (control == c) v = to;
            if (const Parameter* q = p(c); q && std::fabs(q->value() - v) > 0.004f) return false;
        }
        return true;
    };
    bool own = !is(list[static_cast<std::size_t>(preset)]);
    if (own)
        for (std::size_t k = 0; k < list.size(); ++k)
            if (is(list[k])) preset = static_cast<int>(k), own = false;
    if (ui.button("prev", "<", x, y, h, h, N::cyan, false, 5.0f)) choosePreset(preset - 1);
    if (ui.button("next", ">", x + w - h, y, h, h, N::cyan, false, 5.0f)) choosePreset(preset + 1);
    ImGui::SetCursorScreenPos(ui.at(x + h + 6, y));
    if (widgets::touch::button("name", ImVec2(ui.across(w - 2 * h - 12), ui.px(h)))) choosePreset(preset);   // its name: as it was
    ui.box(x + h + 6, y, w - 2 * h - 12, h, N::pink, widgets::touch::hold().held);
    ui.torn(list[static_cast<std::size_t>(preset)].name, x + h + 16, y + h * 0.38f, w - 2 * h - 32, 3.0f, N::white, 1.5f + 4.0f * loud * loud, 0);
    char under[48];
    std::snprintf(under, sizeof under, own ? "%d / %d  CHANGED: TAP TO PUT IT BACK" : "%d / %d", preset + 1, static_cast<int>(list.size()));
    ui.write(under, x + h + 16, y + h - 11, w - 2 * h - 32, 2.0f, own ? N::yellow : N::dim);
}

// --- the cabinet -----------------------------------------------------------------------------------------------
void Vcs3Panel::cabinet(float height)
{
    // the wood, and its grain
    const ImU32 wood = IM_COL32(74, 30, 18, 255), dark = IM_COL32(40, 14, 16, 255);
    ui.dl->AddRectFilledMultiColor(ui.at(0, 0), ui.at(faceWidth, height), wood, dark, wood, dark);
    for (int k = 0; k < 9; ++k) {
        const float y = 3.0f + static_cast<float>(k) * 7.5f;
        ui.line(0, y + 2.0f * N::share(k), faceWidth, y + 5.0f * N::share(k + 30), N::tint(N::orange, 0.10f + 0.10f * N::share(k + 60)), 1.0f);
    }
    ui.frame(3, 3, faceWidth - 6, faceHeight - 6, N::tint(N::orange, 0.85f), 2.5f, 7.0f);
    // the two panels, brushed
    for (const auto& [l, r] : {std::pair{upLeft, upRight}, std::pair{deskLeft, deskRight}}) {
        ui.dl->AddRectFilledMultiColor(ui.at(l, top), ui.at(r, foot), IM_COL32(24, 26, 58, 255), IM_COL32(18, 18, 46, 255), IM_COL32(12, 10, 34, 255), IM_COL32(20, 16, 50, 255));
        ui.scanlines(l, top, r - l, foot - top, 0.22f);
        ui.frame(l, top, r - l, foot - top, N::tint(N::cyan, 0.8f), 2.0f, 5.0f);
    }
}

void Vcs3Panel::head()
{
    const int tick = static_cast<int>(nowSeconds() * 7.0f);
    const float slip = N::share(tick) > 0.94f ? 9.0f : 2.0f + 5.0f * loud * loud;
    ui.torn("VCS3", 20, 30, 190, 8.0f, N::white, slip);
    ui.write("LONDON 1969 - NO WIRES", 20, 64, 288, 2.0f, N::orange, -1);
    presetBar(310, 12, 690, 56);
    pick(Vcs3::octave, "OCTAVE", 1022, 30, 110, 36, N::cyan);
    pick(Vcs3::retrig, "TRIGGER", 1146, 30, 140, 36, N::cyan);
    pick(Vcs3::bendTo, "WHEEL TO", 1300, 30, 120, 36, N::cyan);
    knob(Vcs3::glide, "", 1480, 38, 20, N::pink, 1, Wave::sine);   // their words stand beside them: see below
    knob(Vcs3::drift, "", 1660, 38, 20, N::pink, 1, Wave::sine);
    knob(Vcs3::volume, "", 1840, 38, 20, N::orange, 1, Wave::sine);
    const auto beside = [&](int control, const char* name, float x) {
        ui.write(name, x, 27, 110, 2.0f, N::tint(N::white, 0.85f), -1);
        ui.write(Vcs3::valueText(control, value(control)), x, 48, 110, 2.0f, N::pink, -1);
    };
    beside(Vcs3::glide, "GLIDE", 1514);
    beside(Vcs3::drift, "DRIFT", 1694);
    beside(Vcs3::volume, "VOLUME", 1874);
}

// --- the panel that stands ----------------------------------------------------------------------------------------
void Vcs3Panel::upright()
{
    const auto cx = [](int k) { return upLeft + cellW * (static_cast<float>(k) + 0.5f); };
    const auto ry = [](int row) { return top + rowH * static_cast<float>(row); };
    const float knobY = 86.0f, r = 29.0f, room = cellW - 6.0f;
    const ImU32 rule = N::tint(N::cyan, 0.55f);
    const float mid = upLeft + 4 * cellW;
    // the lines between the sections, the original's
    for (int row = 1; row < 4; ++row) ui.line(upLeft, ry(row), row == 2 ? mid + 2 * cellW : upRight, ry(row), rule, 2.0f);
    ui.line(mid, top, mid, foot, rule, 3.0f);
    ui.line(mid + cellW, top, mid + cellW, ry(1), rule, 2.0f);
    ui.line(mid + 2 * cellW, ry(2), mid + 2 * cellW, foot, rule, 2.0f);
    ui.line(upLeft + 2 * cellW, ry(3), upLeft + 2 * cellW, foot, rule, 2.0f);

    // a knob that feeds a row: its number lights with it
    const auto level = [&](int control, const char* label, int cell, int row, int feeds, Wave kind = Wave::none, float shape = 0.5f) {
        const float y = ry(row) + knobY, x = cx(cell);
        knob(control, label, x, y, r, levelHue, room, kind);
        if (kind != Wave::none) wave(kind, shape, x - 42, y - r * 1.25f - 15.0f, 40, 15, N::mix(rowHue[feeds], N::white, 0.2f));
        tag(std::to_string(feeds + 1), kind != Wave::none ? x + 22 : x, kind != Wave::none ? y - r * 1.25f - 14.0f : y + r * 1.25f + 7.0f + std::max(18.0f, 15.0f / ui.s), false, glow[static_cast<std::size_t>(feeds)]);
    };

    static constexpr const char* names[3] = {"OSCILLATOR 1", "OSCILLATOR 2", "OSCILLATOR 3"};
    for (int o = 0; o < 3; ++o) {
        const int at = Vcs3::freq1 + 4 * o;
        title(names[o], upLeft + 4, ry(o) + 4, 2 * cellW);
        dial(at, "FREQ", static_cast<char>('I' + o), cx(0), ry(o) + knobY + 4, 31, room);
        knob(at + 1, "SHAPE", cx(1), ry(o) + knobY, r, shapeHue, room);
        const float shape = value(at + 1);
        level(at + 2, "", 2, o, 2 * o, o ? Wave::square : Wave::sine, shape);
        level(at + 3, "", 3, o, 2 * o + 1, o ? Wave::triangle : Wave::ramp, shape);
        ui.write("LEVEL", cx(2), ry(o) + 14, cellW, 2.0f, N::dim);
    }

    title("RING MOD", mid + 4, ry(0) + 4, cellW - 8);
    level(Vcs3::ring, "LEVEL", 4, 0, Vcs3::rRing);
    tag("E", mid + 14, ry(0) + 158, true, 0.0f);
    tag("F", mid + cellW - 14, ry(0) + 158, true, 0.0f);

    title("FILTER / OSCILLATOR", mid + cellW + 4, ry(0) + 4, 3 * cellW - 8, 'H');
    dial(Vcs3::cutoff, "FREQ", 'N', cx(5), ry(0) + knobY + 4, 31, room);
    knob(Vcs3::response, "RESPONSE", cx(6), ry(0) + knobY, r, toneHue, room);
    ui.write("LOW", cx(6) - 58, ry(0) + 148, 40, 2.0f, N::dim, -1);
    ui.write("OSC", cx(6) + 18, ry(0) + 148, 40, 2.0f, value(Vcs3::response) > 0.78f ? N::yellow : N::dim, 1);
    level(Vcs3::filter, "LEVEL", 7, 0, Vcs3::rFilter);

    title("ENVELOPE SHAPER", mid + 4, ry(1) + 4, 3 * cellW, 'D');
    knob(Vcs3::attack, "ATTACK", cx(4), ry(1) + knobY, r, envelopeHue, room);
    knob(Vcs3::onTime, "ON", cx(5), ry(1) + knobY, r, envelopeHue, room);
    knob(Vcs3::decay, "DECAY", cx(6), ry(1) + knobY, r, envelopeHue, room);
    tag("L", cx(6) + 49, ry(1) + knobY - r * 1.25f - 12.0f, false, 0.0f);
    knob(Vcs3::off, "OFF", cx(7), ry(1) + knobY, r, envelopeHue, room);
    {   // the red lamp between them, and the trapezoid along the foot with where it is now
        const float lit = std::clamp(lamp[Vcs3::lTrapezoid], 0.0f, 1.0f), x = 0.5f * (cx(4) + cx(5)), y = ry(1) + 36;
        ui.dl->AddCircleFilled(ui.at(x, y), ui.px(12 + 8 * lit), N::tint(N::red, 0.25f * lit), 24);
        ui.dl->AddCircleFilled(ui.at(x, y), ui.px(9), N::mix(IM_COL32(60, 8, 22, 255), N::red, lit), 20);
        const float a = Vcs3::attackSeconds(value(Vcs3::attack)), b = Vcs3::onSeconds(value(Vcs3::onTime)), d = Vcs3::decaySeconds(value(Vcs3::decay));
        const float all = std::sqrt(a) + std::sqrt(b) + std::sqrt(d), left = mid + 14, wide = 4 * cellW - 28, base = ry(2) - 6, high = 20;
        const float x1 = left + wide * 0.9f * std::sqrt(a) / all, x2 = x1 + wide * 0.9f * std::sqrt(b) / all, x3 = left + wide * 0.9f;
        const ImVec2 q[5] = {ui.at(left, base), ui.at(x1, base - high), ui.at(x2, base - high), ui.at(x3, base), ui.at(left + wide, base)};
        ui.path(q, 5, N::tint(N::red, 0.45f + 0.55f * lit), 2.0f, 6.0f * lit);
    }

    title("REVERBERATION", mid + 4, ry(2) + 4, 2 * cellW - 8, 'G');
    knob(Vcs3::mix, "MIX", cx(4), ry(2) + knobY, r, shapeHue, room);
    tag("M", cx(4) + 36, ry(2) + knobY - r * 1.25f - 12.0f, false, 0.0f);
    level(Vcs3::reverb, "LEVEL", 5, 2, Vcs3::rReverb);
    ui.write("ENVELOPE'S LEVELS", mid + 2 * cellW + 8, ry(2) + 14, 2 * cellW - 16, 2.0f, N::dim);
    level(Vcs3::trapezoid, "TRAPEZOID", 6, 2, Vcs3::rTrapezoid);
    level(Vcs3::signal, "SIGNAL", 7, 2, Vcs3::rSignal);

    title("NOISE GENERATOR", upLeft + 4, ry(3) + 4, 2 * cellW - 8);
    knob(Vcs3::colour, "COLOUR", cx(0), ry(3) + knobY, r, toneHue, room);
    level(Vcs3::noise, "LEVEL", 1, 3, Vcs3::rNoise);
    title("INPUT LEVEL", upLeft + 2 * cellW + 4, ry(3) + 4, 2 * cellW - 8);
    level(Vcs3::keysIn, "1 KEYS", 2, 3, Vcs3::rKeys);
    level(Vcs3::touchIn, "2 TOUCH", 3, 3, Vcs3::rTouch);
    title("OUTPUT FILTER", mid + 4, ry(3) + 4, 2 * cellW - 8);
    knob(Vcs3::tone1, "CH. 1", cx(4), ry(3) + knobY - 2, r, toneHue, room);
    knob(Vcs3::tone2, "CH. 2", cx(5), ry(3) + knobY - 2, r, toneHue, room);
    toggle(Vcs3::mute1, "MUTE", cx(4), ry(3) + 153, N::red);
    toggle(Vcs3::mute2, "MUTE", cx(5), ry(3) + 153, N::red);
    meter(mid + 2 * cellW + 10, ry(3) + 10, 2 * cellW - 20, rowH - 20);
}

void Vcs3Panel::meter(float x, float y, float w, float h)
{
    const bool signals = sw(Vcs3::meterTo) == 1;
    const float side = 92.0f, mw = w - side - 8, px = x + mw * 0.5f, py = y + h - 22, r = std::min(mw * 0.62f, h - 48.0f);
    ui.fill(x, y, mw, h, IM_COL32(6, 20, 26, 255));
    ui.frame(x, y, mw, h, N::green, 2.0f, 5.0f);
    const widgets::Neon u = ui.round(px);
    const auto angle = [](float at) { return -0.5f * pi + at * 0.85f; };   // -1..1
    for (int k = -10; k <= 10; ++k) {
        const float a = angle(static_cast<float>(k) * 0.1f), far = k % 5 == 0 ? 1.13f : 1.06f;
        u.line(px + std::cos(a) * r, py + std::sin(a) * r, px + std::cos(a) * r * far, py + std::sin(a) * r * far, N::tint(signals && k > 6 ? N::red : N::green, 0.9f), 2.0f);
    }
    const float at = signals ? std::clamp(needle * 0.8f - 1.0f, -1.05f, 1.05f) : std::clamp(needle * 0.4f, -1.05f, 1.05f);
    const float a = angle(at);
    u.line(px, py, px + std::cos(a) * r * 1.05f, py + std::sin(a) * r * 1.05f, N::pink, 3.0f, 8.0f);
    ui.dl->AddCircleFilled(u.at(px, py), u.px(8), N::pink, 16);
    ui.write(signals ? "0" : "-", x + 6, y + h - 12, 20, 2.0f, N::green, -1);
    ui.write(signals ? "MAX" : "+", x + mw - 46, y + h - 12, 40, 2.0f, N::green, 1);
    tag("A", x + 16, y + 16, true, 0.0f);

    // its switch
    Parameter* q = p(Vcs3::meterTo);
    if (!q) return;
    const float sx = x + mw + 8, cy = y + h * 0.5f;
    ImGui::SetCursorScreenPos(ui.at(sx, y));
    if (widgets::touch::button("meter", ImVec2(ui.across(side), ui.px(h)))) q->set(signals ? 0.0f : 1.0f);
    const float line = std::max(15.0f, 13.0f / ui.s);
    ui.write("CONTROL", sx, cy - 33 - line, side, 2.0f, signals ? N::dim : N::green);
    ui.write("VOLTS", sx, cy - 33, side, 2.0f, signals ? N::dim : N::green);
    ui.write("SIGNAL", sx, cy + 34, side, 2.0f, signals ? N::green : N::dim);
    ui.write("LEVELS", sx, cy + 34 + line, side, 2.0f, signals ? N::green : N::dim);
    const widgets::Neon t = ui.round(sx + side * 0.5f);
    ui.dl->AddCircle(t.at(sx + side * 0.5f, cy), t.px(9), N::dim, 16, std::max(1.0f, t.px(3)));
    t.line(sx + side * 0.5f, cy, sx + side * 0.5f, cy + (signals ? 17.0f : -17.0f), N::red, 7.0f, 6.0f);
}

// --- the one that lies before it: the board of pins, the stick, the outputs ------------------------------------------
void Vcs3Panel::board(float x, float y, float cw, float ch)
{
    const float w = cw * Vcs3::columns, h = ch * Vcs3::rows;
    std::array<float, Vcs3::rows * 2> holes{};
    for (int k = 0; k < Vcs3::rows * 2; ++k) holes[static_cast<std::size_t>(k)] = value(Vcs3::pins + k);
    const auto pinAt = [&](int r, int c) { return Vcs3::pinOf(holes[static_cast<std::size_t>(r * 2 + c / 8)], c); };
    const auto put = [&](int r, int c, int pin) {
        const int control = Vcs3::pinControl(r, c);
        float& now = holes[static_cast<std::size_t>(control - Vcs3::pins)];
        now = Vcs3::withPin(now, c, pin);
        if (Parameter* q = p(control)) q->set(now);
    };
    const auto cx = [&](int c) { return x + cw * (static_cast<float>(c) + 0.5f); };
    const auto cy = [&](int r) { return y + ch * (static_cast<float>(r) + 0.5f); };

    // a finger: down on a hole and up again puts a pin there or takes it out; drawn to another hole it takes the pin along,
    // drawn off the board it takes it away
    ImGui::SetCursorScreenPos(ui.at(x, y));
    ImGui::InvisibleButton("board", ImVec2(ui.across(w), ui.px(h)));
    const widgets::touch::Hold hand = widgets::touch::hold();
    const ImVec2 m = ui.under(hand.pos);
    const bool over = m.x >= x && m.x < x + w && m.y >= y && m.y < y + h;
    const int overRow = over ? std::clamp(static_cast<int>((m.y - y) / ch), 0, Vcs3::rows - 1) : -1, overColumn = over ? std::clamp(static_cast<int>((m.x - x) / cw), 0, Vcs3::columns - 1) : -1;
    if (hand.began) fromRow = overRow, fromColumn = overColumn;
    const bool held = hand.held && fromRow >= 0;
    const int carried = held ? pinAt(fromRow, fromColumn) : 0;
    if (hand.ended && fromRow >= 0) {
        const int was = pinAt(fromRow, fromColumn);
        if (overRow == fromRow && overColumn == fromColumn) put(fromRow, fromColumn, was == pinInHand ? Vcs3::empty : pinInHand);
        else {
            if (was) put(fromRow, fromColumn, Vcs3::empty);
            if (over) put(overRow, overColumn, was ? was : pinInHand);
        }
        fromRow = fromColumn = -1;
    }

    // the plate and its holes
    ui.fill(x - 3, y - 3, w + 6, h + 6, IM_COL32(3, 3, 9, 255));
    ui.frame(x - 3, y - 3, w + 6, h + 6, N::tint(N::violet, 0.9f), 2.0f, 6.0f);
    for (int c = 4; c < Vcs3::columns; c += 4) ui.line(x + cw * static_cast<float>(c), y, x + cw * static_cast<float>(c), y + h, N::tint(N::violet, c == 8 ? 0.8f : 0.28f), c == 8 ? 2.0f : 1.0f);
    for (int r = 4; r < Vcs3::rows; r += 4) ui.line(x, y + ch * static_cast<float>(r), x + w, y + ch * static_cast<float>(r), N::tint(N::violet, 0.28f), 1.0f);
    for (int r = 0; r < Vcs3::rows; ++r)
        for (int c = 0; c < Vcs3::columns; ++c) ui.dl->AddCircle(ui.at(cx(c), cy(r)), ui.px(4.5f), N::tint(N::dim, 0.55f), 8, 1.0f);

    // the signals: along the row to its last pin, and from each pin up its column
    std::array<float, Vcs3::columns> into{};
    std::array<ImU32, Vcs3::columns> hue{};
    for (int r = 0; r < Vcs3::rows; ++r) {
        int last = -1;
        const float g = glow[static_cast<std::size_t>(r)];
        for (int c = 0; c < Vcs3::columns; ++c)
            if (const int pin = pinAt(r, c)) {
                last = c;
                const float here = g * (0.35f + 0.65f * std::sqrt(Vcs3::pinGain[pin]));
                ui.line(cx(c), y, cx(c), cy(r), N::tint(rowHue[r], 0.18f + 0.6f * here), 2.0f, 9.0f * here);
                if (float& most = into[static_cast<std::size_t>(c)]; here + 0.05f > most) most = here + 0.05f, hue[static_cast<std::size_t>(c)] = rowHue[r];
            }
        if (last >= 0) ui.line(x, cy(r), cx(last), cy(r), N::tint(rowHue[r], 0.25f + 0.7f * g), 2.5f, 10.0f * g);
    }

    // the words: what comes out at the left, what it goes into along the top
    for (int r = 0; r < Vcs3::rows; ++r) {
        const float g = glow[static_cast<std::size_t>(r)];
        const bool pointed = held && overRow == r;
        ui.write(rowShort[r], x - 134, cy(r), 119, 2.0f, pointed ? N::white : N::mix(N::tint(N::white, 0.75f), rowHue[r], 0.25f + 0.75f * g), 1, pointed ? 5.0f : 0.0f);
        const ImVec2 arrow[3] = {ui.at(x - 13, cy(r) - 5), ui.at(x - 13, cy(r) + 5), ui.at(x - 5, cy(r))};
        ui.dl->AddTriangleFilled(arrow[0], arrow[1], arrow[2], N::tint(rowHue[r], 0.35f + 0.65f * g));
        tag(std::to_string(r + 1), x + w + 19, cy(r), false, pointed ? 1.0f : 0.0f);
    }
    const float step = std::max(12.5f, 12.0f / ui.s);
    for (int c = 0; c < Vcs3::columns; ++c) {
        const float g = std::min(1.0f, into[static_cast<std::size_t>(c)]);
        const bool pointed = held && overColumn == c;
        const ImU32 colour = pointed ? N::white : g > 0.0f ? N::mix(hue[static_cast<std::size_t>(c)], N::white, 0.35f) : N::tint(N::white, 0.55f);
        const std::string word = ui.s < 0.8f ? columnTiny[c] : columnShort[c];
        const float from = y - 18.0f - step * (static_cast<float>(word.size()) - 0.5f);
        for (std::size_t k = 0; k < word.size(); ++k) ui.write(word.substr(k, 1), cx(c) - cw * 0.5f, from + step * static_cast<float>(k), cw, 2.0f, colour);
        const ImVec2 arrow[3] = {ui.at(cx(c) - 5, y - 6), ui.at(cx(c) + 5, y - 6), ui.at(cx(c), y - 14)};
        ui.dl->AddTriangleFilled(arrow[0], arrow[1], arrow[2], g > 0.0f ? N::tint(hue[static_cast<std::size_t>(c)], 0.4f + 0.6f * g) : N::tint(N::dim, 0.6f));
        tag(std::string(1, static_cast<char>('A' + c)), cx(c), y + h + 16, true, pointed ? 1.0f : 0.0f);
    }

    // the pins
    const auto pinDrawn = [&](ImVec2 at, int pin, float g, float size) {
        ui.dl->AddCircleFilled(at, ui.px(size * (1.3f + 0.7f * g)), N::tint(pinHue[pin], 0.10f + 0.22f * g), 20);
        ui.dl->AddCircleFilled(at, ui.px(size), IM_COL32(8, 8, 20, 255), 20);
        ui.dl->AddCircleFilled(at, ui.px(size * 0.86f), N::tint(pinHue[pin], 0.6f + 0.4f * g), 20);
        ui.dl->AddCircleFilled(at, ui.px(size * 0.38f), IM_COL32(8, 8, 20, 255), 12);
    };
    for (int r = 0; r < Vcs3::rows; ++r)
        for (int c = 0; c < Vcs3::columns; ++c)
            if (const int pin = pinAt(r, c); pin && !(held && r == fromRow && c == fromColumn && (overRow != r || overColumn != c))) pinDrawn(ui.at(cx(c), cy(r)), pin, glow[static_cast<std::size_t>(r)], 9.5f);
    if (held) {
        if (over) {
            ui.line(x, cy(overRow), x + w, cy(overRow), N::tint(N::white, 0.5f), 1.5f);
            ui.line(cx(overColumn), y, cx(overColumn), y + h, N::tint(N::white, 0.5f), 1.5f);
        }
        if (carried || !over || overRow != fromRow || overColumn != fromColumn) pinDrawn(hand.pos, carried ? carried : pinInHand, 1.0f, 13.0f);
    }

    // what is being joined, in words
    char say[80];
    if (held && over) std::snprintf(say, sizeof say, "%d%c  %s > %s", overRow + 1, 'A' + overColumn, Vcs3::rowName(overRow), Vcs3::columnName(overColumn));
    else if (held) std::snprintf(say, sizeof say, "LET GO: THE PIN IS OUT");
    else {
        int count = 0;
        for (int r = 0; r < Vcs3::rows; ++r)
            for (int c = 0; c < Vcs3::columns; ++c) count += pinAt(r, c) != Vcs3::empty;
        std::snprintf(say, sizeof say, count ? "%d PINS IN" : "NO PINS: TAP A HOLE", count);
    }
    ui.write(say, x - 134, foot - 16, w + 134, 2.0f, held ? N::white : N::dim, -1, held ? 5.0f : 0.0f);

    // the tray they are kept in
    static constexpr const char* words[Vcs3::pinKinds] = {"", "FULL", "35 %", "8 %"};
    for (int k = 1; k < Vcs3::pinKinds; ++k) {
        ImGui::PushID(k);
        const float px = x - 134 + 150.0f * static_cast<float>(k - 1), py = y + h + 32, pw = 140, ph = 44;
        ImGui::SetCursorScreenPos(ui.at(px, py));
        if (widgets::touch::button("pin", ImVec2(ui.across(pw), ui.px(ph)))) pinInHand = k;
        ui.box(px, py, pw, ph, pinHue[k], pinInHand == k);
        pinDrawn(ui.at(px + 26, py + ph * 0.5f), k, pinInHand == k ? 1.0f : 0.1f, 11.0f);
        ui.write(words[k], px + 46, py + ph * 0.5f, pw - 50, 3.0f, pinInHand == k ? N::white : N::tint(pinHue[k], 0.8f));
        ImGui::PopID();
    }
}

void Vcs3Panel::stick(float x, float y, float w, float h)
{
    Parameter *const sx = p(Vcs3::stickX), *const sy = p(Vcs3::stickY);
    if (!sx || !sy) return;
    ImGui::SetCursorScreenPos(ui.at(x, y));
    ImGui::InvisibleButton("stick", ImVec2(ui.across(w), ui.px(h)));
    const widgets::touch::Hold hand = widgets::touch::hold();   // another finger than the one on the keys
    const bool held = hand.held;
    constexpr float edge = 22.0f;
    if (held) {
        const ImVec2 m = ui.under(hand.pos);
        sx->set(std::clamp((m.x - x - edge) / (w - 2 * edge), 0.0f, 1.0f));
        sy->set(std::clamp(1.0f - (m.y - y - edge) / (h - 2 * edge), 0.0f, 1.0f));
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) sx->set(0.5f), sy->set(0.5f);
    const float px = x + edge + (w - 2 * edge) * sx->value(), py = y + edge + (h - 2 * edge) * (1.0f - sy->value()), cx = x + w * 0.5f, cy = y + h * 0.5f;
    ui.fill(x, y, w, h, IM_COL32(4, 4, 12, 255));
    for (int k = 1; k <= 6; ++k) {   // the boot, its rings pulled towards the stick
        const float f = static_cast<float>(k) / 6.0f, in = (1.0f - f) * 0.9f;
        ui.dl->AddEllipse(ui.at(cx + (px - cx) * in, cy + (py - cy) * in), ImVec2(ui.across(w * 0.47f * f), ui.px(h * 0.47f * f)), N::tint(k % 2 ? N::cyan : N::violet, 0.3f + 0.5f * f), 0.0f, 40, std::max(1.0f, ui.px(2)));
    }
    ui.line(cx, cy, px, py, N::tint(N::white, 0.85f), 9.0f, held ? 10.0f : 0.0f);
    ui.dl->AddCircleFilled(ui.at(px, py), ui.px(held ? 20.0f : 15.0f), N::mix(N::cyan, N::white, held ? 0.8f : 0.4f), 24);
    ui.dl->AddCircle(ui.at(px, py), ui.px(held ? 27.0f : 20.0f), N::tint(N::cyan, 0.5f), 24, std::max(1.0f, ui.px(4)));
    ui.frame(x, y, w, h, held ? N::white : N::cyan, 2.0f, held ? 10.0f : 4.0f);
}

void Vcs3Panel::desk()
{
    const float bx = deskLeft + 142, by = top + 113;
    // the brackets over the columns: eight for signals, eight for controls
    for (int half = 0; half < 2; ++half) {
        const float x = bx + 8 * pinW * static_cast<float>(half);
        const ImU32 c = half ? N::pink : N::cyan;
        ui.write(half ? "CONTROL INPUTS" : "SIGNAL INPUTS", x, top + 9, 8 * pinW, 2.0f, c);
        ui.line(x + 4, top + 18, x + 8 * pinW - 4, top + 18, N::tint(c, 0.7f), 1.5f);
    }
    board(bx, by, pinW, pinH);

    const float rx = bx + 16 * pinW + 44, rw = deskRight - rx - 8;
    ui.line(rx - 4, top + 6, rx - 4, foot - 6, N::tint(N::cyan, 0.45f), 2.0f);

    // the red button, the stick between its ranges
    {
        const float x = rx + 56, y = top + 84;
        ui.write("ATTACK", x - 50, top + 32, 100, 2.0f, N::tint(N::white, 0.85f));
        ImGui::SetCursorScreenPos(ui.at(x - 44, y - 40));
        ImGui::InvisibleButton("attack", ImVec2(ui.across(88), ui.px(80)));
        const bool down = widgets::touch::hold().held;
        if (down != pressed)
            if (Parameter* q = p(Vcs3::button)) q->set(down ? 1.0f : 0.0f);
        pressed = down;
        const float lit = down ? 1.0f : std::clamp(lamp[Vcs3::lTrapezoid], 0.0f, 1.0f);
        ui.dl->AddCircleFilled(ui.at(x, y), ui.px(34), IM_COL32(4, 4, 12, 255), 32);
        ui.dl->AddCircle(ui.at(x, y), ui.px(34), N::dim, 32, std::max(1.0f, ui.px(3)));
        ui.dl->AddCircleFilled(ui.at(x, y), ui.px(28 + 10 * lit), N::tint(N::red, 0.25f * lit), 32);
        ui.dl->AddCircleFilled(ui.at(x, y), ui.px(down ? 21.0f : 24.0f), N::mix(IM_COL32(120, 14, 40, 255), N::red, 0.3f + 0.7f * lit), 32);
    }
    knob(Vcs3::rangeX, "RANGE X", rx + rw - 90, top + 84, 27, levelHue, 150);
    knob(Vcs3::rangeY, "RANGE Y", rx + 56, top + 236, 27, levelHue, 106);
    tag("15", rx + rw - 90 + 62, top + 38, false, 0.0f);
    tag("16", rx + 56, top + 300, false, 0.0f);
    stick(rx + 116, top + 152, rw - 120, 172);
    ui.write("TAP TWICE: 0", rx + 112, top + 336, rw - 112, 2.0f, N::tint(N::dim, 0.8f));

    // the outputs
    const float oy = top + 356, half = rw * 0.5f, each = half * 0.5f;
    for (int o = 0; o < 2; ++o) {
        const float x = rx + half * static_cast<float>(o);
        title(o ? "CH.2" : "CH.1", x, oy, half - 6, static_cast<char>('B' + o));
        const int first = o ? Vcs3::pan2 : Vcs3::level1, second = o ? Vcs3::level2 : Vcs3::pan1;
        knob(first, o ? "PAN" : "LEVEL", x + each * 0.5f, oy + 84, 25, o ? toneHue : levelHue, each - 2);
        knob(second, o ? "LEVEL" : "PAN", x + each * 1.5f, oy + 84, 25, o ? levelHue : toneHue, each - 2);
        tag(o ? "P" : "O", x + each * (o ? 1.5f : 0.5f), oy + 84 + 31 + 7 + std::max(18.0f, 15.0f / ui.s), false, 0.0f);
        // what goes out, in lamps
        const float out = std::min(1.0f, std::fabs(lamp[static_cast<std::size_t>(Vcs3::lOut1 + o)]));
        constexpr int lampsIn = 12;
        for (int k = 0; k < lampsIn; ++k) {
            const float at = static_cast<float>(k) / lampsIn, lw = (half - 10) / lampsIn;
            ui.fill(x + 2 + lw * static_cast<float>(k), oy + 162, lw - 3, 10, N::tint(k > 9 ? N::red : k > 7 ? N::yellow : N::green, out > at ? 0.95f : 0.14f));
        }
    }

    // the name plate, which will not hold still
    const float py = oy + 186, ph = foot - py - 10;
    const float t = nowSeconds();
    const bool shock = N::share(static_cast<int>(t * 9.0f) + 500) > 0.97f || loud > 0.92f;
    const int firstVertex = ui.dl->VtxBuffer.Size;
    ui.fill(rx + 4, py, rw - 4, ph, IM_COL32(6, 4, 20, 255));
    ui.frame(rx + 4, py, rw - 4, ph, N::pink, 2.0f, 6.0f);
    ui.torn("THE PUTNEY", rx + 10, py + ph * 0.34f, rw - 16, 4.0f, N::white, shock ? 9.0f : 2.0f, 0);
    ui.write("(VCS3)", rx + 10, py + ph * 0.58f, rw - 16, 3.0f, N::cyan);
    ui.write("AFTER E.M.S. LONDON", rx + 10, py + ph * 0.82f, rw - 16, 2.0f, N::orange);
    if (shock)
        for (int k = firstVertex; k < ui.dl->VtxBuffer.Size; ++k) {
            ImVec2& v = ui.dl->VtxBuffer[k].pos;
            const int band = static_cast<int>(ui.under(v).y / 9.0f);
            if (const float s = N::share(band * 3 + static_cast<int>(t * 18.0f)); s > 0.6f) v.x += (s - 0.8f) * ui.px(60.0f);
        }
}

// --- the face ------------------------------------------------------------------------------------------------------
void Vcs3Panel::face(float height, bool keysShown)
{
    lights();
    cabinet(keysShown ? height : faceHeight);
    head();
    upright();
    desk();
    if (keysShown) keyboard(8, faceHeight + 4, faceWidth - 16, keysHeight - 10);
}

void Vcs3Panel::keyboard(float x, float y, float w, float h)
{
    View::LiveTarget me;
    me.kind = View::LiveTarget::instrument;
    me.target = Seq1601::synthTarget(synths::vcs3, index);
    KeyArp& arp = KeyArp::of(me.target);
    std::bitset<128> lit = live::playing(me) ? live::heldNotes() : std::bitset<128>();
    widgets::arpKeyboard("keys", ui.at(x, y), ImVec2(ui.across(w), ui.px(h)), keys, lit, arp);
    auto& synth = engine.vcs3(index);
    const int now = arp.takes() ? -1 : keys.pointer;   // the arp plays the keys
    if (now == heldKey) return;
    if (now >= 0) synth.noteOn(now, 100);   // the new key first: a slide keeps the gate
    if (heldKey >= 0) synth.noteOff(heldKey);
    heldKey = now;
}

void Vcs3Panel::draw(ImVec2 pos, ImVec2 size, bool seq)
{
    ImGui::PushID("vcs3");
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), N::night);
    if (!seq) {
        ui.fit(pos, size, faceWidth, faceHeight + keysHeight);
        face(faceHeight + keysHeight, true);
    } else {
        if (heldKey >= 0) engine.vcs3(index).noteOff(std::exchange(heldKey, -1));
        constexpr float seqWidth = NeonSteps<Vcs3>::width, seqHeight = NeonSteps<Vcs3>::height;
        const float gap = 6.0f, under = std::min(size.x * seqHeight / seqWidth, size.y * 0.42f), above = size.y - under - gap;
        const float whole = std::max(faceWidth, size.x / (above / faceHeight));
        ui.fit(pos, ImVec2(size.x, above), whole, faceHeight);
        ui.stretch(0, whole / faceWidth);
        face(faceHeight, false);
        lower.draw(engine.vcs3(index), params, synths::owner(synths::vcs3, index), ImVec2(pos.x, pos.y + size.y - under), ImVec2(size.x, under), N::orange);
    }
    ImGui::PopID();
}
