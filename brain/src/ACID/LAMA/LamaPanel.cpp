#include "LamaPanel.hpp"

#include "ACID/LAMA/Faces.hpp"
#include "AUDIO/Engine.hpp"
#include "NOTES/KeyArp.hpp"
#include "MIDI/LiveKeys.hpp"
#include "NOTES/NoteRecorder.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/RecordStrip.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "CELLS/Synths.hpp"
#include "UI/View.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

/// @file LamaPanel.cpp
/// @brief The ACID LAMA drawn and played (LamaPanel.hpp).

namespace {
using N = widgets::Neon;
constexpr float pi = 3.14159265f, tau = 6.28318531f;
constexpr float faceWidth = 2000.0f, faceHeight = 770.0f, keysHeight = 230.0f;
constexpr float seqWidth = 2000.0f, seqHeight = 520.0f;
float ease(float from, float to, float seconds) { return from + (to - from) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime / seconds)); }
std::string noteName(int n)
{
    static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(names[(n % 12 + 12) % 12]) + std::to_string(n / 12 - 1);
}
const char* shortName(int c)   // for a knob's top: the whole name is in the parameter lists
{
    switch (c) {
    case Lama::head: return "HEAD";
    case Lama::vibDepth: return "VIBR";
    case Lama::vibRate: return "V RATE";
    case Lama::chantRate: return "RATE";
    case Lama::chantSync: return "CLOCK";
    case Lama::chantShape: return "SHAPE";
    case Lama::sustain: return "SUST";
    case Lama::release: return "REL";
    case Lama::waveShape: return "SHAPE";
    case Lama::reso: return "RESO";
    case Lama::envAmt: return "ENV";
    case Lama::envDecay: return "DECAY";
    case Lama::glitchRate: return "RATE";
    case Lama::echoTime: return "TIME";
    case Lama::echoSync: return "CLOCK";
    case Lama::echoBack: return "BACK";
    case Lama::padScale: return "SCALE";
    case Lama::padSpan: return "SPAN";
    case Lama::bendTo: return "WHEEL";
    default: return Lama::spec(c).name;
    }
}
}  // namespace

Parameter* LamaPanel::p(int control) const { return params.find(synths::owner(synths::lama, index) + "." + Lama::spec(control).key); }
int LamaPanel::sw(int control) const { const Parameter* q = p(control); return q ? q->intValue() : 0; }

void LamaPanel::knob(int control, float x, float y, float r, ImU32 colour, float room)
{
    Parameter* q = p(control);
    if (!q) return;
    float v = q->value();
    std::string text = Lama::valueText(control, v);
    if ((control == Lama::echoTime && sw(Lama::echoSync) == 1) || (control == Lama::chantRate && sw(Lama::chantSync) == 1)) text = Lama::divisionName(v);
    else if (control == Lama::chantRate) { char t[16]; std::snprintf(t, sizeof t, "%.1f HZ", static_cast<double>(Lama::chantHz(v))); text = t; }
    else if (control == Lama::echoTime) { char t[16]; std::snprintf(t, sizeof t, "%.0f MS", static_cast<double>(Lama::echoSeconds(v) * 1000.0f)); text = t; }
    ImGui::PushID(control);
    if (ui.knob("k", shortName(control), text, x, y, r, colour, v, q->defaultValue(), room)) q->set(v);
    ImGui::PopID();
}

void LamaPanel::pick(int control, float x, float y, float w, float h, ImU32 colour)
{
    Parameter* q = p(control);
    if (!q) return;
    const int n = std::max(2, Lama::spec(control).positions), v = std::clamp(q->intValue(), 0, n - 1);
    ui.write(shortName(control), x - 6, y - 11, w + 12, 2.0f, N::tint(colour, 0.95f));
    ImGui::PushID(control);
    if (ui.button("p", Lama::positionName(control, v), x, y, w, h, colour, n == 2 && v == 1, 2.5f)) q->set(static_cast<float>((v + 1) % n));
    ImGui::PopID();
    if (n > 2)
        for (int k = 0; k < n; ++k) ui.fill(x + w * 0.5f + (static_cast<float>(k) - 0.5f * static_cast<float>(n)) * 9.0f + 2.0f, y + h - 7, 5, 3, N::tint(colour, k == v ? 1.0f : 0.3f));
}

// --- the sounds ------------------------------------------------------------------------------------------
void LamaPanel::choosePreset(int k)
{
    const auto& list = Lama::presets();
    preset = (k + static_cast<int>(list.size())) % static_cast<int>(list.size());
    for (int c = 0; c < Lama::volume; ++c) {
        float v = Lama::spec(c).def;
        for (const auto& [control, value] : list[static_cast<std::size_t>(preset)].values)
            if (control == c) v = value;
        if (Parameter* q = p(c); q && q->value() != v) q->set(v);
    }
}

void LamaPanel::presetBar(float x, float y, float w, float h)
{
    // the one its knobs are at, else the one it started from
    const auto& list = Lama::presets();
    const auto is = [&](const Lama::Preset& one) {
        for (int c = 0; c < Lama::volume; ++c) {
            float v = Lama::spec(c).def;
            for (const auto& [control, value] : one.values)
                if (control == c) v = value;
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
    if (ImGui::InvisibleButton("name", ImVec2(ui.across(w - 2 * h - 12), ui.px(h)))) choosePreset(preset);   // its name: as it was
    ui.box(x + h + 6, y, w - 2 * h - 12, h, N::pink, ImGui::IsItemActive());
    ui.torn(list[static_cast<std::size_t>(preset)].name, x + h + 20, y + h * 0.42f, w - 2 * h - 40, 4.0f, N::white, trick ? 4.0f : 1.5f, 0);
    char under[48];
    std::snprintf(under, sizeof under, own ? "%d / %d  CHANGED: TAP TO PUT IT BACK" : "%d / %d", preset + 1, static_cast<int>(list.size()));
    ui.write(under, x + h + 20, y + h - 11, w - 2 * h - 40, 2.0f, own ? N::yellow : N::dim);
}

// --- the picture -----------------------------------------------------------------------------------------
void LamaPanel::scene(float x, float y, float w, float h)
{
    const double t = ImGui::GetTime();
    const float horizon = y + h * 0.66f, cx = x + w * 0.5f;
    const ImVec2 a = ui.at(x, y), b = ui.at(x + w, y + h);
    ImDrawList* const dl = ui.dl;
    dl->PushClipRect(a, b, true);
    dl->AddRectFilledMultiColor(a, ui.at(x + w, horizon), IM_COL32(8, 4, 30, 255), IM_COL32(8, 4, 30, 255), IM_COL32(120, 16, 110, 255), IM_COL32(70, 12, 120, 255));
    ui.fill(x, horizon, w, h, IM_COL32(9, 3, 26, 255));
    for (int k = 0; k < 60; ++k) {   // the stars
        const float glint = 0.35f + 0.65f * std::fabs(std::sin(static_cast<float>(t) * (0.4f + N::share(k + 200)) + static_cast<float>(k)));
        const float d = 2.0f + 2.0f * N::share(k + 90);
        ui.fill(x + w * N::share(k), y + h * 0.5f * N::share(k + 40), d, d, N::tint(k % 4 ? N::white : N::cyan, 0.7f * glint));
    }
    // the sun: slats that open towards its foot, brighter as he sings
    const float r = h * 0.40f, sy = horizon - r * 0.62f;
    dl->AddCircleFilled(ui.at(cx, sy), ui.px(r * 1.18f + 14.0f * level), N::tint(N::pink, 0.10f + 0.08f * level), 64);
    dl->AddCircleFilled(ui.at(cx, sy), ui.px(r * 1.08f + 7.0f * level), N::tint(N::orange, 0.12f + 0.08f * level), 64);
    constexpr int slats = 150;
    for (int k = 0; k < slats; ++k) {
        const float v = (static_cast<float>(k) + 0.5f) / slats * 2.0f - 1.0f, yy = sy + v * r;
        if (yy > horizon) break;
        const float drift = std::fmod(static_cast<float>(t) * 0.35f, 1.0f);
        if (v > -0.1f && std::fmod(v * 5.5f + 6.0f - drift, 1.0f) < 0.12f + 0.5f * (v + 0.1f)) continue;
        const float half = r * std::sqrt(std::max(0.0f, 1.0f - v * v));
        const ImU32 c = N::mix(N::yellow, N::pink, (v + 1.0f) * 0.62f);
        ui.fill(cx - half, yy - r / slats - 0.6f, half * 2.0f, 2.0f * r / slats + 1.2f, c);
    }
    // the mountains, then the floor that comes towards us with the beat
    for (int side = 0; side < 2; ++side) {
        const float from = side ? x + w : x, dir = side ? -1.0f : 1.0f;
        const float ridge[7] = {0.05f, 0.17f, 0.11f, 0.20f, 0.09f, 0.12f, 0.0f};
        for (int k = 0; k < 6; ++k) {
            const float x0 = from + dir * w * 0.052f * static_cast<float>(k), x1 = from + dir * w * 0.052f * static_cast<float>(k + 1);
            const ImVec2 q[4] = {ui.at(x0, horizon), ui.at(x0, horizon - h * ridge[k]), ui.at(x1, horizon - h * ridge[k + 1]), ui.at(x1, horizon)};
            dl->AddConvexPolyFilled(q, 4, IM_COL32(16, 6, 44, 255));
            ui.path(q + 1, 2, N::cyan, 2.0f, 4.0f);
            dl->AddLine(q[1], q[3], N::tint(N::cyan, 0.35f), 1.0f);
        }
    }
    ui.line(x, horizon, x + w, horizon, N::pink, 3.0f, 8.0f);
    for (int k = -14; k <= 14; ++k) ui.line(cx + static_cast<float>(k) * w * 0.035f, horizon, cx + static_cast<float>(k) * w * 0.20f, y + h, N::tint(N::pink, 0.55f), 1.5f);
    const float run = std::fmod(static_cast<float>(t) * 0.5f, 1.0f);
    for (int k = 0; k < 9; ++k) {
        const float z = (static_cast<float>(k) + run) / 9.0f;
        ui.line(x, horizon + (y + h - horizon) * z * z, x + w, horizon + (y + h - horizon) * z * z, N::tint(N::pink, 0.25f + 0.5f * z), 1.5f + z);
    }
    // what he sang goes out in rings, as his echoes do
    for (const double since : rings) {
        const float age = static_cast<float>(t - since);
        if (since <= 0.0 || age > 2.2f) continue;
        for (int k = 0; k < 3; ++k) {
            const float g = age - 0.31f * static_cast<float>(k);
            if (g > 0.0f) dl->AddCircle(ui.at(cx, y + h * 0.40f), ui.px(90.0f + 330.0f * g), N::tint(k % 2 ? N::pink : N::cyan, 0.5f * std::max(0.0f, 1.0f - g / 1.6f) / static_cast<float>(k + 1)), 64, std::max(1.0f, ui.px(4.0f)));
        }
    }
    const int first = dl->VtxBuffer.Size;
    const int who = std::clamp(sw(Lama::singer), 0, static_cast<int>(Lama::people) - 1);
    const float top = y + h * 0.065f, s = h / 750.0f;
    if (who == Lama::monk) monk(cx, top, s);
    else lama::someone(ui, {who, vowel, pitch, level, open, third, trick, blinked()}, cx, top, s);
    shaken(first, cx, top, s);
    ui.scanlines(x, y, w, h, 0.16f);
    dl->PopClipRect();
    ui.frame(x, y, w, h, N::pink, 2.0f, 6.0f);
}

void LamaPanel::monk(float cx, float top, float s)
{
    ImDrawList* const dl = ui.dl;
    const float t = static_cast<float>(ImGui::GetTime());
    const float up = std::clamp((pitch - 48.0f) / 24.0f, -1.0f, 1.0f);   // a high note lifts him
    const float sway = std::sin(t * 0.9f) * 5.0f + std::sin(t * 7.0f) * 3.0f * level;
    const float hx = cx + sway * s, hy = top + (232.0f - 10.0f * up * level - 3.0f * std::sin(t * 1.7f)) * s;   // his head's middle
    std::vector<ImVec2> q;
    const auto at = [&](float x, float y) { return ui.at(cx + x * s, top + y * s); };
    const auto on = [&](float x, float y) { return ui.at(hx + (x + y * 0.02f * sway * 0.2f) * s, hy + y * s); };   // on his head
    const auto shape = [&](ImU32 body, ImU32 edge, float thick, float glow, bool concave = false) {
        concave ? dl->AddConcavePolyFilled(q.data(), static_cast<int>(q.size()), body) : dl->AddConvexPolyFilled(q.data(), static_cast<int>(q.size()), body);
        if (thick > 0.0f) ui.path(q.data(), static_cast<int>(q.size()), edge, thick, glow, true);
    };
    const auto curve = [&](ImVec2 a, ImVec2 b, ImVec2 c, ImU32 colour, float thick, float glow) {
        ImVec2 l[13];
        for (int k = 0; k <= 12; ++k) {
            const float u = static_cast<float>(k) / 12.0f, v = 1.0f - u;
            l[k] = ImVec2(v * v * a.x + 2 * u * v * b.x + u * u * c.x, v * v * a.y + 2 * u * v * b.y + u * u * c.y);
        }
        ui.path(l, 13, colour, thick, glow);
    };
    const ImU32 skin = IM_COL32(58, 20, 78, 255), shade = IM_COL32(38, 12, 60, 255), robe = IM_COL32(196, 74, 22, 255), sash = IM_COL32(128, 14, 72, 255);

    // the halo: a wheel that turns, a tick for each of twelve notes, the one he sings lit
    const float hr = 196.0f + 8.0f * level;
    for (int k = 0; k < 3; ++k) dl->AddCircle(on(0, -8), ui.px((hr + 5.0f * static_cast<float>(k)) * s), N::tint(k == 1 ? N::pink : N::cyan, 0.25f + 0.55f * level), 72, std::max(1.0f, ui.px(3.0f * s)));
    const int sung = (static_cast<int>(std::lround(pitch)) % 12 + 12) % 12;
    for (int k = 0; k < 12; ++k) {
        const float a = tau * static_cast<float>(k) / 12.0f - pi * 0.5f;
        const bool lit = k == sung && level > 0.05f;
        const float r0 = hr + 18.0f, r1 = r0 + (lit ? 34.0f : 14.0f);
        ui.line(hx + std::cos(a) * r0 * s, hy - 8 * s + std::sin(a) * r0 * s, hx + std::cos(a) * r1 * s, hy - 8 * s + std::sin(a) * r1 * s, lit ? N::yellow : N::tint(N::violet, 0.8f), lit ? 8.0f * s : 4.0f * s, lit ? 10.0f : 0.0f);
    }

    // his robe over one shoulder, the other bare
    q = {at(-70, 352), at(-150, 388), at(-246, 440), at(-300, 560), at(-330, 770), at(330, 770), at(300, 560), at(246, 440), at(150, 388), at(70, 352)};
    shape(robe, N::orange, 5.0f * s, 8.0f, true);
    q = {at(-70, 352), at(-150, 388), at(-246, 440), at(-300, 560), at(-312, 640), at(-170, 610), at(-60, 480)};
    shape(skin, N::cyan, 4.0f * s, 6.0f, true);
    q = {at(74, 350), at(190, 402), at(-40, 770), at(-250, 770), at(-120, 560)};
    shape(sash, N::pink, 4.0f * s, 6.0f, true);
    for (int k = 0; k < 4; ++k) {
        const float f = static_cast<float>(k);
        curve(at(96 + 24 * f, 366 + 14 * f), at(30 + 10 * f, 540 + 26 * f), at(-190 + 36 * f, 770), N::tint(N::pink, 0.55f), 3.0f * s, 0.0f);
        curve(at(236 - 12 * f, 470 + 34 * f), at(270 - 22 * f, 600), at(200 - 6 * f, 770), N::tint(N::yellow, 0.45f), 3.0f * s, 0.0f);
    }
    // the neck
    q = {at(-52, 290), at(-60, 372), at(0, 412), at(60, 372), at(52, 290)};
    shape(shade, N::tint(N::violet, 0.9f), 3.0f * s, 0.0f, true);

    // the ears, long as they should be, and their rings
    for (const float d : {-1.0f, 1.0f}) {
        q = {on(d * 116, -36), on(d * 146, -50), on(d * 156, -20), on(d * 148, 34), on(d * 138, 78), on(d * 120, 74), on(d * 112, 30)};
        shape(skin, d < 0 ? N::cyan : N::pink, 4.0f * s, 6.0f, true);
        curve(on(d * 122, -20), on(d * 144, -24), on(d * 132, 26), N::tint(N::violet, 0.9f), 3.0f * s, 0.0f);
        dl->AddCircle(on(d * 131 + 3 * std::sin(t * 3.0f), 92), ui.px(13 * s), N::yellow, 20, std::max(1.0f, ui.px(4 * s)));
    }
    // the head: an egg, its jaw let down as he sings
    const float jaw = open * 20.0f;
    q.clear();
    for (int k = 0; k < 48; ++k) {
        const float a = tau * static_cast<float>(k) / 48.0f, sn = std::sin(a), cs = std::cos(a);   // from the crown, clockwise
        const float below = std::max(0.0f, -cs);
        q.push_back(on(sn * (124.0f - 26.0f * below * below), -cs * (cs > 0 ? 142.0f : 128.0f + jaw)));
    }
    dl->AddConvexPolyFilled(q.data(), 48, skin);
    ui.path(q.data(), 25, N::pink, 5.0f * s, 9.0f);          // lit from both sides
    ui.path(q.data() + 24, 24, N::cyan, 5.0f * s, 9.0f);
    const ImVec2 crown[2] = {q[47], q[0]};
    ui.path(crown, 2, N::cyan, 5.0f * s, 0.0f);
    for (int k = 0; k < 34; ++k) {   // stubble
        const float a = -1.15f + 2.3f * N::share(k + 11), r = 88.0f + 40.0f * N::share(k + 61);
        const ImVec2 c = on(std::sin(a) * r * 0.92f, -std::cos(a) * r);
        dl->AddRectFilled(c, ImVec2(c.x + ui.px(3 * s), c.y + ui.px(3 * s)), N::tint(N::violet, 0.8f));
    }

    // his third eye: it opens as the filter does
    {
        const float o = 3.0f + 15.0f * third, y = -84.0f;
        q.clear();
        for (int k = 0; k < 24; ++k) {
            const float a = tau * static_cast<float>(k) / 24.0f;
            q.push_back(on(std::cos(a) * 24.0f, y + std::sin(a) * o * std::fabs(std::sin(a))));
        }
        shape(IM_COL32(20, 4, 40, 255), N::green, 3.0f * s, 4.0f + 12.0f * third, true);
        if (third > 0.15f)
            for (int k = 0; k < 26; ++k) {   // a spiral in it
                const float a = static_cast<float>(k) * 0.5f - t * 5.0f, r = static_cast<float>(k) * 0.42f * std::min(1.0f, third * 1.3f);
                dl->AddCircleFilled(on(std::cos(a) * r, y + std::sin(a) * r), ui.px(1.9f * s), k % 2 ? N::green : N::yellow, 6);
            }
    }

    // the eyes: heavy lids, up a little with the note; the brows go with them
    const bool shut = blinked();
    const float lids = shut ? 0.0f : std::clamp(0.30f + 0.25f * up + 0.35f * level + (trick ? 0.5f : 0.0f), 0.1f, 1.0f);
    for (const float d : {-1.0f, 1.0f}) {
        const float ex = d * 52.0f, ey = -12.0f, h = 19.0f * lids;
        q.clear();
        for (int k = 0; k <= 10; ++k) { const float u = static_cast<float>(k) / 10.0f; q.push_back(on(ex - 34 + 68 * u, ey - h * std::sin(pi * u))); }
        for (int k = 1; k < 10; ++k) { const float u = static_cast<float>(k) / 10.0f; q.push_back(on(ex + 34 - 68 * u, ey + 9.0f * std::sin(pi * u) * std::min(1.0f, lids * 3.0f))); }
        if (!shut) {
            dl->AddConcavePolyFilled(q.data(), static_cast<int>(q.size()), IM_COL32(230, 236, 255, 255));
            const float look = 7.0f * std::sin(t * 0.6f) + up * d * 2.0f, r = std::min(12.0f, 6.0f + h * 0.55f);
            if (trick)
                for (int k = 0; k < 4; ++k) dl->AddCircle(on(ex + look, ey - 2), ui.px((3.0f + 3.4f * std::fmod(static_cast<float>(k) + t * 6.0f, 4.0f)) * s), k % 2 ? N::pink : N::green, 16, std::max(1.0f, ui.px(2.5f * s)));
            else {
                dl->AddCircleFilled(on(ex + look, ey - 2), ui.px(r * s), IM_COL32(16, 90, 150, 255), 18);
                dl->AddCircleFilled(on(ex + look, ey - 2), ui.px(r * 0.55f * s), IM_COL32(6, 4, 20, 255), 14);
                dl->AddCircleFilled(on(ex + look + 3, ey - 6), ui.px(2.2f * s), N::white, 8);
            }
        }
        curve(on(ex - 38, ey), on(ex, ey - h * 2.0f - 2), on(ex + 38, ey), N::white, 6.0f * s, 5.0f);
        curve(on(ex - 34, ey + 2), on(ex, ey + 20), on(ex + 34, ey + 2), N::tint(N::violet, 0.9f), 3.0f * s, 0.0f);
        const float lift = -44.0f - 12.0f * up - 9.0f * level * std::fabs(std::sin(t * 2.0f + d));
        curve(on(ex - d * 34, ey + lift + 16), on(ex, ey + lift - 10), on(ex + d * 42, ey + lift + 6), N::orange, 9.0f * s, 6.0f);
    }
    // the nose, the cheeks
    curve(on(-10, 4), on(-26, 40), on(-14, 48), N::tint(N::cyan, 0.9f), 4.0f * s, 3.0f);
    curve(on(-14, 48), on(0, 58), on(14, 48), N::tint(N::pink, 0.9f), 4.0f * s, 3.0f);
    curve(on(-46, 46), on(-68, 70), on(-60, 98), N::tint(N::violet, 0.8f), 3.0f * s, 0.0f);
    curve(on(46, 46), on(68, 70), on(60, 98), N::tint(N::violet, 0.8f), 3.0f * s, 0.0f);

    // the mouth: OOH round and small, AH wide open, EE a slit from ear to ear
    {
        static constexpr float wides[5] = {17, 24, 36, 44, 50}, highs[5] = {13, 24, 36, 19, 9};
        const float f = std::clamp(vowel, 0.0f, 1.0f) * 4.0f;
        const int k = std::min(3, static_cast<int>(f));
        const float x = f - static_cast<float>(k);
        const float w = (30.0f + (wides[k] + (wides[k + 1] - wides[k]) * x - 30.0f) * std::min(1.0f, open * 3.0f)), h = (highs[k] + (highs[k + 1] - highs[k]) * x) * open;
        const float my = 78.0f + jaw * 0.45f;
        q.clear();
        for (int i = 0; i < 28; ++i) { const float a = tau * static_cast<float>(i) / 28.0f; q.push_back(on(std::cos(a) * w, my + std::sin(a) * std::max(1.5f, h))); }
        dl->AddConvexPolyFilled(q.data(), 28, IM_COL32(20, 0, 22, 255));
        if (h > 6.0f && f > 1.6f) {   // teeth
            const ImVec2 teeth[4] = {on(-w * 0.72f, my - h * 0.62f), on(w * 0.72f, my - h * 0.62f), on(w * 0.58f, my - h * 0.62f + std::min(8.0f, h * 0.5f)), on(-w * 0.58f, my - h * 0.62f + std::min(8.0f, h * 0.5f))};
            dl->AddConvexPolyFilled(teeth, 4, N::white);
        }
        if (h > 14.0f) dl->AddEllipseFilled(on(0, my + h * 0.55f), ImVec2(ui.px(w * 0.55f * s), ui.px(h * 0.3f * s)), N::red, 0.0f, 18);
        ui.path(q.data(), 28, N::red, 6.0f * s, 4.0f + 6.0f * level, true);
        if (open < 0.12f) curve(on(-w - 8, my - 5), on(0, my + 9), on(w + 8, my - 5), N::red, 5.0f * s, 3.0f);
    }

    // his hands together before him, and a light between them
    const float beat = 3.0f * std::sin(t * 2.2f) + 6.0f * level;
    for (const float d : {-1.0f, 1.0f}) {
        q = {at(d * 250, 560), at(d * 268, 660), at(d * 90, 730), at(d * 20, 700), at(d * 40, 636)};   // the forearm in its sleeve
        shape(d < 0 ? skin : robe, d < 0 ? N::cyan : N::orange, 4.0f * s, 5.0f, true);
        q = {at(d * (5 + beat), 474), at(d * (17 + beat), 470), at(d * (27 + beat), 500), at(d * (42 + beat), 566), at(d * 56, 640), at(d * 40, 700), at(d * 10, 706), at(d * (4 + beat * 0.6f), 600)};
        shape(skin, d < 0 ? N::cyan : N::pink, 4.0f * s, 7.0f, true);
        for (int k = 0; k < 3; ++k) {
            const float f = static_cast<float>(k);
            curve(at(d * (14 + beat + 7 * f), 500 + 14 * f), at(d * (18 + beat + 8 * f), 548 + 8 * f), at(d * (18 + 9 * f), 604), N::tint(N::violet, 0.9f), 3.0f * s, 0.0f);
        }
        curve(at(d * 50, 610), at(d * 76, 588), at(d * (30 + beat), 566), d < 0 ? N::cyan : N::pink, 4.0f * s, 4.0f);   // the thumb
    }
    if (level > 0.04f) ui.line(cx, top + 470 * s, cx, top + 640 * s, N::tint(N::yellow, 0.9f * level), 5.0f * s, 16.0f);

    // the beads round his neck
    for (int k = 0; k <= 14; ++k) {
        const float u = static_cast<float>(k) / 14.0f, x = -92.0f + 184.0f * u, y = 372.0f + 92.0f * std::sin(pi * u);
        dl->AddCircleFilled(at(x, y), ui.px(8.5f * s), k % 2 ? N::green : N::yellow, 12);
        dl->AddCircle(at(x, y), ui.px(8.5f * s), IM_COL32(20, 4, 30, 255), 12, 1.0f);
    }
}

bool LamaPanel::blinked()
{
    const double now = ImGui::GetTime();
    if (now > blink + 0.16) blink = now + 1.5 + 4.0 * static_cast<double>(N::share(static_cast<int>(now * 10.0)));
    return now > blink;
}

void LamaPanel::shaken(int first, float cx, float top, float s)
{
    ImDrawList* const dl = ui.dl;
    const float t = static_cast<float>(ImGui::GetTime());
    // the glitch box shakes the picture as it does the sound: slices slip, a reversed one is seen from behind the mirror
    if (trick != Lama::none) {
        const int tick = static_cast<int>(t * 14.0f);
        const float mid = ui.at(cx, 0).x, base = ui.at(0, top + 770 * s).y, unit = ui.px(1.0f);
        for (int k = first; k < dl->VtxBuffer.Size; ++k) {
            ImVec2& v = dl->VtxBuffer[k].pos;
            const int band = static_cast<int>((v.y - ui.at(0, top).y) / (unit * (trick == Lama::chop ? 24.0f : 52.0f)));
            const float slip = N::share(band * 7 + tick);
            if (trick == Lama::reverse) v.x = 2.0f * mid - v.x;
            if (trick == Lama::crush) v.x = mid + std::round((v.x - mid) / (unit * 13.0f)) * unit * 13.0f, v.y = std::round(v.y / (unit * 13.0f)) * unit * 13.0f;
            else if (trick == Lama::brake) v.x += unit * 26.0f * std::sin(static_cast<float>(band) * 0.8f + t * 9.0f), v.y += (base - v.y) * 0.06f;
            else if (slip > 0.55f) v.x += (slip - 0.75f) * 190.0f * unit;
        }
    }
}

// --- the pad: along it the pitch, up it the vowel ------------------------------------------------------------
void LamaPanel::pad(float x, float y, float w, float h)
{
    ImGui::SetCursorScreenPos(ui.at(x, y));
    ImGui::InvisibleButton("pad", ImVec2(ui.across(w), ui.px(h)));
    const bool held = ImGui::IsItemActive();
    Parameter *const onIt = p(Lama::padOn), *const px = p(Lama::padX), *const up = p(Lama::vowel);
    if (held && px && up) {
        const ImVec2 m = ui.under(ImGui::GetIO().MousePos);
        px->set(std::clamp((m.x - x) / w, 0.0f, 1.0f));
        up->set(std::clamp(1.0f - (m.y - y) / h, 0.0f, 1.0f));
    }
    if (onIt && held != padHeld) onIt->set(held ? 1.0f : 0.0f);
    padHeld = held;

    // rays from where he is sung now, over a night
    ImDrawList* const dl = ui.dl;
    const ImVec2 a = ui.at(x, y), b = ui.at(x + w, y + h);
    const int span = 12 * (sw(Lama::padSpan) + 1);
    const float shift = 12.0f * static_cast<float>(sw(Lama::octave) - 2);
    const float sungX = x + w * std::clamp((pitch - shift - 48.0f) / static_cast<float>(span), 0.0f, 1.0f), sungY = y + h * (1.0f - vowel);
    dl->PushClipRect(a, b, true);
    dl->AddRectFilledMultiColor(a, b, IM_COL32(24, 6, 60, 255), IM_COL32(60, 6, 70, 255), IM_COL32(10, 4, 34, 255), IM_COL32(6, 10, 44, 255));
    const float turn = static_cast<float>(ImGui::GetTime()) * 0.12f;
    for (int k = 0; k < 24; k += 2) {
        const float a0 = turn + tau * static_cast<float>(k) / 24.0f, a1 = a0 + tau / 24.0f;
        dl->AddTriangleFilled(ui.at(sungX, sungY), ui.at(sungX + 1400 * std::cos(a0), sungY + 1400 * std::sin(a0)), ui.at(sungX + 1400 * std::cos(a1), sungY + 1400 * std::sin(a1)),
                              N::tint(k % 4 ? N::cyan : N::pink, 0.10f + 0.12f * level));
    }
    static constexpr const char* names[5] = {"OOH", "OH", "AH", "EH", "EE"};
    for (int k = 0; k < 5; ++k) {
        const float yy = y + h * (1.0f - static_cast<float>(k) / 4.0f);
        ui.line(x, yy, x + w, yy, N::tint(N::violet, 0.35f), 1.5f);
        ui.write(names[k], x + 8, std::clamp(yy, y + 14, y + h - 14), 60, 3.0f, N::tint(N::white, 0.75f), -1);
    }
    for (int n = 0; n <= span; ++n) {
        const float xx = x + w * static_cast<float>(n) / static_cast<float>(span);
        const bool black = n % 12 == 1 || n % 12 == 3 || n % 12 == 6 || n % 12 == 8 || n % 12 == 10;
        ui.line(xx, y + h - (n % 12 == 0 ? h : black ? 12.0f : 26.0f), xx, y + h, N::tint(n % 12 == 0 ? N::cyan : N::white, n % 12 == 0 ? 0.55f : 0.45f), 1.5f);
    }
    ui.line(sungX, y, sungX, y + h, N::tint(N::yellow, 0.25f + 0.5f * level), 2.0f);
    ui.line(x, sungY, x + w, sungY, N::tint(N::yellow, 0.25f + 0.5f * level), 2.0f);
    dl->AddCircleFilled(ui.at(sungX, sungY), ui.px(12 + 16 * level), N::tint(N::yellow, 0.85f), 28);
    dl->AddCircle(ui.at(sungX, sungY), ui.px(22 + 22 * level), N::tint(N::orange, 0.9f), 28, std::max(1.0f, ui.px(3)));
    if (!held && level < 0.02f) ui.write("TOUCH TO SING", x + 60, y + h * 0.5f + 40, w - 80, 3.0f, N::tint(N::white, 0.55f));
    dl->PopClipRect();
    ui.frame(x, y, w, h, held ? N::yellow : N::cyan, 3.0f, held ? 12.0f : 6.0f);
}

// --- the face ------------------------------------------------------------------------------------------------
void LamaPanel::face(float height, float wide, bool keysShown)
{
    auto& synth = engine.lama(index);
    // what he sings now
    float v = synth.state(cell::stLfo), note = synth.state(cell::stNote), loud = synth.state(cell::stMemory);
    trick = static_cast<int>(synth.state(cell::stStep) + 0.5f);
    bool gate = synth.gateShown();
    static const bool demo = std::getenv("TWONK_LAMA_DEMO") != nullptr;   // a picture for the documentation, with no sound running
    static const int shown = demo ? std::atoi(std::getenv("TWONK_LAMA_DEMO")) : 0;
    if (demo) {
        v = static_cast<float>(shown % 10) / 4.0f, note = 55.0f, loud = 0.85f, gate = true, trick = shown / 10 % 10;
        if (Parameter* q = p(Lama::singer)) q->set(static_cast<float>(shown / 100 % Lama::people));
    }
    if (loud <= 0.0f && !gate) v = p(Lama::vowel) ? p(Lama::vowel)->value() : 0.5f;
    vowel = ease(vowel, v, 0.04f);
    if (note > 0.0f) pitch = ease(pitch, note, 0.03f);
    level = ease(level, std::min(1.0f, loud * 1.5f), loud > level ? 0.02f : 0.10f);
    open = ease(open, gate ? 1.0f : std::min(0.6f, level), gate ? 0.04f : 0.12f);
    const float cut = p(Lama::cutoff) ? p(Lama::cutoff)->value() : 1.0f, res = p(Lama::reso) ? p(Lama::reso)->value() : 0.0f, mod = p(Lama::envAmt) ? p(Lama::envAmt)->value() : 0.0f;
    third = ease(third, std::clamp((1.0f - cut) * 0.5f + res * 0.7f + mod * level * 0.6f, 0.0f, 1.0f), 0.08f);
    if (gate && !wasGate) rings[static_cast<std::size_t>(nextRing)] = ImGui::GetTime(), nextRing = (nextRing + 1) % static_cast<int>(rings.size());
    wasGate = gate;

    ui.fill(0, 0, faceWidth, height, N::night);
    scene(12, 12, 846, faceHeight - 24);
    ui.stretch(876, wide);

    const float t = static_cast<float>(ImGui::GetTime());
    const float slip = trick ? 8.0f * N::share(static_cast<int>(t * 16)) : N::share(static_cast<int>(t * 5)) > 0.93f ? 6.0f : 2.0f;
    ui.torn("ACID LAMA", 876, 44, 430, 8.0f, N::white, slip);
    ui.write("ONE NOTE AT A TIME, AND EACH ONE MEANT", 876, 82, 430, 2.0f, N::orange, -1);
    presetBar(1320, 16, 668, 76);

    pad(876, 104, 500, 340);
    pick(Lama::padScale, 876, 468, 180, 34, N::cyan);
    pick(Lama::padSpan, 1066, 468, 110, 34, N::cyan);
    pick(Lama::octave, 1186, 468, 90, 34, N::cyan);
    pick(Lama::bendTo, 1286, 468, 90, 34, N::cyan);
    // who sings, over the picture's foot
    if (Parameter* q = p(Lama::singer)) {
        const int v = std::clamp(q->intValue(), 0, static_cast<int>(Lama::people) - 1);
        ImGui::PushID("who");
        if (const int by = ui.stepper("singer", Lama::positionName(Lama::singer, v), 28, faceHeight - 82, 400, 54, N::pink)) q->set(static_cast<float>((v + by + Lama::people) % Lama::people));
        ImGui::PopID();
    }
    if (Parameter* q = p(Lama::says)) {
        static constexpr int words = static_cast<int>(lama::Say::count);
        const int v = std::clamp(q->intValue(), 0, words - 1);
        for (int k = 0; k < words; ++k) {
            ImGui::PushID(k);
            if (ui.button("says", Lama::positionName(Lama::says, k), 446 + 100.0f * static_cast<float>(k), faceHeight - 82, 94, 54, N::cyan, k == v, 3.0f)) q->set(static_cast<float>(k));
            ImGui::PopID();
        }
    }

    // rows of knobs: `n` cells across a group
    const auto row = [&](const char* title, float x, float y, float w, float h, ImU32 c, std::initializer_list<int> list) {
        ui.group(title, x, y, w, h, c);
        const float each = w / static_cast<float>(list.size()), r = std::min(each * 0.32f, (h - 62.0f) * 0.40f);
        float cx = x + each * 0.5f;
        for (const int k : list) {
            const float cy = y + 20.0f + (h - 20.0f) * 0.5f;
            if (Lama::spec(k).positions > 0) pick(k, cx - each * 0.42f, cy - 17, each * 0.84f, 40, c);
            else knob(k, cx, cy, r, c, each * 0.92f);
            cx += each;
        }
    };
    row("THROAT", 1388, 104, 600, 132, N::orange, {Lama::head, Lama::breath, Lama::throat, Lama::glide, Lama::vibDepth, Lama::vibRate});
    row("CHANT: THE VOWEL MOVES", 1388, 242, 600, 132, N::yellow, {Lama::vowel, Lama::chantDepth, Lama::chantRate, Lama::chantSync, Lama::chantShape});
    row("BROTHERS", 1388, 380, 296, 126, N::violet, {Lama::choir, Lama::detune, Lama::spread});
    row("THE NOTE", 1692, 380, 296, 126, N::blue, {Lama::attack, Lama::decay, Lama::sustain, Lama::release});
    row("ACID", 876, 512, 720, 124, N::green, {Lama::wave, Lama::waveShape, Lama::cutoff, Lama::reso, Lama::envAmt, Lama::envDecay, Lama::drive});
    row("GLITCH", 1604, 512, 384, 124, N::red, {Lama::glitch, Lama::glitchRate, Lama::glitchHold});
    row("SPACE", 876, 642, 720, 116, N::cyan, {Lama::chorus, Lama::echo, Lama::echoTime, Lama::echoSync, Lama::echoBack});
    ui.group("OUT", 1604, 642, 384, 116, N::pink);
    knob(Lama::volume, 1670, 712, 23, N::pink, 120);
    if (Parameter* power = params.find(synths::owner(synths::lama, index) + ".on")) {
        const bool on = power->boolValue();
        if (ui.button("power", on ? "AWAKE" : "ASLEEP", 1740, 680, 236, 60, on ? N::green : N::red, on, 4.0f)) power->set(on ? 0.0f : 1.0f);
    }
    if (keysShown) keyboard(12, faceHeight, faceWidth - 24, keysHeight - 10);
}

void LamaPanel::keyboard(float x, float y, float w, float h)
{
    View::LiveTarget me;
    me.kind = View::LiveTarget::instrument;
    me.target = Seq1601::synthTarget(synths::lama, index);
    KeyArp& arp = KeyArp::of(me.target);
    std::bitset<128> lit = live::playing(me) ? live::heldNotes() : std::bitset<128>();
    widgets::arpKeyboard("keys", ui.at(x, y), ImVec2(ui.across(w), ui.px(h)), keys, lit, arp);
    auto& synth = engine.lama(index);
    const int now = arp.takes() ? -1 : keys.pointer;   // the arp plays the keys
    if (now == heldKey) return;
    if (now >= 0) synth.noteOn(now, 100);   // the new key first: a slide keeps the gate
    if (heldKey >= 0) synth.noteOff(heldKey);
    heldKey = now;
}

// --- the step sequencer: its page's values are bars to draw over ------------------------------------------------
void LamaPanel::sequencer(ImVec2 pos, ImVec2 size)
{
    using S = Lama;
    auto& synth = engine.lama(index);
    const std::string owner = synths::owner(synths::lama, index);
    ui.fit(pos, size, size.x / (size.y / seqHeight), seqHeight);
    ui.stretch(0, size.x / (size.y / seqHeight) / seqWidth);
    ImGui::PushID("seq");
    ui.fill(0, 0, seqWidth, seqHeight, N::night);
    ui.frame(4, 4, seqWidth - 8, seqHeight - 8, N::tint(N::pink, 0.7f));
    static constexpr ImU32 pageHues[StepSeq::pages] = {N::pink, N::yellow, N::green};
    const int page = std::clamp(sw(S::sqPage), 0, StepSeq::pages - 1), length = std::clamp(sw(S::sqLength) + 1, 1, StepSeq::steps), now = synth.sqStepShown();
    const ImU32 hue = pageHues[page];
    const bool pitched = S::sqDestControl(sw(S::sqDest + page)) == -2;
    const float amount = p(S::sqAmount + page) ? p(S::sqAmount + page)->value() * 2.0f - 1.0f : 1.0f;
    const auto noteOf = [&](float v) {   // what a pitch page's bar sings
        static constexpr float octaves[3] = {1, 2, 5};
        static constexpr int shifts[3] = {12, 0, -12};
        return 48 + 12 * (sw(S::octave) - 2) + shifts[std::clamp(sw(S::sqTranspose), 0, 2)] + static_cast<int>(std::lround(amount * v * octaves[std::clamp(sw(S::sqRange), 0, 2)] * 12.0f));
    };

    // the pages, at the left: a tap shows one
    for (int pg = 0; pg < StepSeq::pages; ++pg) {
        ImGui::PushID(pg);
        const char letter[2] = {static_cast<char>('A' + pg), 0};
        if (ui.button("show", letter, 16, 16 + 92.0f * static_cast<float>(pg), 116, 84, pageHues[pg], pg == page, 8.0f))
            if (Parameter* q = p(S::sqPage)) q->set(static_cast<float>(pg));
        ui.write(S::positionName(S::sqDest + pg, sw(S::sqDest + pg)), 20, 90 + 92.0f * static_cast<float>(pg), 108, 2.0f, N::white);
        ImGui::PopID();
    }

    // the steps
    const float x0 = 146, stepW = (seqWidth - 16 - x0) / StepSeq::steps, barTop = 16, barH = 170;
    {   // the bars as one: a finger drawn along them sets each it passes
        ImGui::SetCursorScreenPos(ui.at(x0, barTop));
        ImGui::InvisibleButton("bars", ImVec2(ui.across(stepW * StepSeq::steps), ui.px(barH)));
        if (ImGui::IsItemActive()) {
            const ImVec2 to = ui.under(ImGui::GetIO().MousePos);
            const ImVec2 by(ImGui::GetIO().MouseDelta.x / (ui.s * ui.wide), ImGui::GetIO().MouseDelta.y / ui.s);
            const ImVec2 from = ImGui::IsItemActivated() ? to : ImVec2(to.x - by.x, to.y - by.y);
            const int last = std::clamp(static_cast<int>((to.x - x0) / stepW), 0, StepSeq::steps - 1), firstStep = std::clamp(static_cast<int>((from.x - x0) / stepW), 0, StepSeq::steps - 1);
            for (int st = std::min(firstStep, last); st <= std::max(firstStep, last); ++st)
                if (Parameter* q = p(S::sqKnob(page, st))) {
                    float v = std::clamp(1.0f - (to.y - barTop - 6) / (barH - 12), 0.0f, 1.0f);
                    if (pitched && sw(S::sqQuant) > 0) {   // onto the notes
                        static constexpr float octaves[3] = {1, 2, 5};
                        const float semis = octaves[std::clamp(sw(S::sqRange), 0, 2)] * 12.0f;
                        v = std::round(v * semis) / semis;
                    }
                    q->set(v);
                }
        }
    }
    const double t = ImGui::GetTime();
    for (int st = 0; st < StepSeq::steps; ++st) {
        const float x = x0 + stepW * static_cast<float>(st), w = stepW - 6;
        const bool lit = st == now, in = st < length;
        const Parameter* const q = p(S::sqKnob(page, st));
        const float v = q ? q->value() : 0.0f, h = (barH - 12) * v;
        Parameter *const g = p(S::sqGate(st)), *const f = p(S::sqFlow(st));
        const int on = g ? g->intValue() : 2;
        const float shine = !in ? 0.15f : on == 0 ? 0.15f : on == 1 ? 0.4f : 1.0f;
        ImGui::PushID(st);
        ui.fill(x, barTop, w, barH, N::tint(st % 4 ? IM_COL32(20, 16, 50, 255) : IM_COL32(34, 22, 70, 255), 1.0f));
        ui.fill(x + 5, barTop + barH - 6 - h, w - 10, h, N::tint(hue, 0.45f * shine));
        ui.fill(x + 5, barTop + barH - 8 - h, w - 10, 5, N::tint(N::white, shine));
        char word[12];
        if (pitched) std::snprintf(word, sizeof word, "%s", noteName(noteOf(v)).c_str());
        else std::snprintf(word, sizeof word, "%.0f", static_cast<double>(v * amount * 100.0f));
        ui.write(word, x + 2, barTop + 16, w - 4, 3.0f, N::tint(N::white, std::max(0.3f, shine)));
        ui.frame(x, barTop, w, barH, lit ? N::white : N::tint(hue, in ? 0.5f : 0.2f), lit ? 4.0f : 2.0f, lit ? 9.0f : 0.0f);
        // the step's number is its JUMP; then SKIP / OFF / ON and STOP / CONT
        std::snprintf(word, sizeof word, "%d", st + 1);
        if (ui.button("jump", word, x, 192, w, 34, N::cyan, lit || t < jumped[static_cast<std::size_t>(st)], 3.0f)) {
            synth.sqJump(st);
            jumped[static_cast<std::size_t>(st)] = t + 0.18;
        }
        static constexpr const char* gates[3] = {"SKIP", "OFF", "ON"};
        if (g && ui.button("gate", gates[std::clamp(on, 0, 2)], x, 230, w, 34, on == 2 ? N::green : on == 1 ? N::violet : N::red, on == 2, 2.5f)) g->set(static_cast<float>(on == 2 ? 1 : on == 1 ? 0 : 2));
        const bool stops = f && f->intValue() == 0;
        if (f && ui.button("flow", stops ? "STOP" : "CONT", x, 268, w, 26, stops ? N::red : N::dim, stops, 2.0f)) f->set(stops ? 1.0f : 0.0f);
        if (st == rec::Recorder::get().cursor(owner)) widgets::recordCursor(ui.at(x, barTop), ui.at(x + w, 294));
        ImGui::PopID();
    }

    const auto cycle = [&](const char* id, int control, float x, float y, float w, float h, ImU32 c, const std::string& before = "") {
        Parameter* q = p(control);
        if (!q) return;
        const int n = S::spec(control).positions, v = q->intValue();
        ImGui::PushID(control);
        if (const int by = ui.stepper(id, before + S::positionName(control, v), x, y, w, h, c)) q->set(static_cast<float>((v + by + n) % n));
        ImGui::PopID();
    };
    // where each page goes, and how much of it
    ui.group("PAGES", 16, 304, 604, 204, N::pink);
    for (int pg = 0; pg < StepSeq::pages; ++pg) {
        const float y = 332 + 58.0f * static_cast<float>(pg);
        ui.write(std::string(1, static_cast<char>('A' + pg)), 24, y + 24, 36, 5.0f, pageHues[pg]);
        cycle("dest", S::sqDest + pg, 66, y, 280, 48, pageHues[pg]);
        if (Parameter* q = p(S::sqAmount + pg)) {
            float v = q->value();
            char word[16];
            std::snprintf(word, sizeof word, "%+.0f%%", static_cast<double>((v * 2.0f - 1.0f) * 100.0f));
            ImGui::PushID(pg + 40);
            if (ui.bar("amount", word, 356, y, 252, 48, pageHues[pg], v)) q->set(std::fabs(v - 0.5f) < 0.02f ? 0.5f : v);
            ImGui::PopID();
        }
    }
    ui.group("CLOCK", 632, 304, 330, 204, N::cyan);
    if (Parameter* q = p(S::sqClock)) {
        float v = q->value();
        char word[24];
        if (sw(S::sqSync) == 1) std::snprintf(word, sizeof word, "%s", StepSeq::divisionName(v));
        else std::snprintf(word, sizeof word, "%.1f HZ", static_cast<double>(StepSeq::hz(v)));
        if (ui.knob("clock", "RATE", word, 700, 408, 34, N::cyan, v, q->defaultValue())) q->set(v);
    }
    if (Parameter* q = p(S::sqWidth)) {
        float v = q->value();
        char word[16];
        std::snprintf(word, sizeof word, v >= 0.98f ? "TIED" : "%.0f%%", static_cast<double>(v * 100.0f));
        if (ui.knob("width", "LENGTH", word, 808, 408, 34, N::cyan, v, q->defaultValue())) q->set(v);
    }
    if (Parameter* q = p(S::sqSync))
        if (ui.button("sync", q->boolValue() ? "TEMPO" : "FREE", 866, 384, 88, 48, N::cyan, q->boolValue(), 2.5f)) q->set(q->boolValue() ? 0.0f : 1.0f);
    ui.group("PITCH", 974, 304, 330, 204, N::orange);
    cycle("t", S::sqTranspose, 986, 332, 306, 48, N::orange, "OCT ");
    cycle("r", S::sqRange, 986, 390, 306, 48, N::orange, "RANGE ");
    cycle("q", S::sqQuant, 986, 448, 306, 48, N::orange, "TO ");
    ui.group("ORDER", 1316, 304, 330, 204, N::yellow);
    cycle("d", S::sqDir, 1328, 332, 306, 48, N::yellow);
    if (Parameter* q = p(S::sqLength)) {
        float v = static_cast<float>(length) / 16.0f;
        if (ui.bar("len", std::to_string(length) + " STEPS", 1328, 390, 306, 48, N::yellow, v)) q->set(static_cast<float>(std::clamp(static_cast<int>(std::ceil(v * 16.0f)), 1, 16) - 1));
    }
    {
        char line[48];
        if (synth.sqHaltedShown() && now >= 0) std::snprintf(line, sizeof line, "STOPPED AT %d", now + 1);
        else if (now >= 0) std::snprintf(line, sizeof line, "STEP %d OF %d", now + 1, length);
        else std::snprintf(line, sizeof line, "STANDING");
        ui.write(line, 1328, 474, 306, 3.0f, N::white);
    }
    ui.group("RUN", 1658, 304, 326, 204, N::green);
    if (Parameter* q = p(S::sqRun))
        if (ui.button("run", q->boolValue() ? "STOP" : "START", 1670, 332, 302, 70, N::green, q->boolValue(), 6.0f)) q->set(q->boolValue() ? 0.0f : 1.0f);
    if (ui.button("reset", "RESET", 1670, 410, 146, 42, N::green, false, 3.0f)) synth.sqReset();
    if (ui.button("step", "STEP", 1826, 410, 146, 42, N::green, false, 3.0f)) synth.sqAdvance();
    if (ui.button("dice", "DICE THE PAGE", 1670, 460, 302, 38, hue, false, 2.5f))
        for (int st = 0; st < StepSeq::steps; ++st)
            if (Parameter* q = p(S::sqKnob(page, st))) {
                float v = N::share(static_cast<int>(t * 977.0) + st * 31);
                if (pitched) {   // a minor chord and its neighbours over the range
                    static constexpr float notes[10] = {0, 0, 0, 3, 5, 7, 7, 10, 12, 12};
                    static constexpr float octaves[3] = {1, 2, 5};
                    v = std::min(1.0f, notes[static_cast<int>(v * 9.99f)] / (12.0f * octaves[std::clamp(sw(S::sqRange), 0, 2)]));
                }
                q->set(v);
            }
    ui.scanlines(0, 0, seqWidth, seqHeight, 0.08f);
    ImGui::PopID();
}

void LamaPanel::draw(ImVec2 pos, ImVec2 size, bool seq)
{
    ImGui::PushID("lama");
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), N::night);
    if (!seq) {
        ui.fit(pos, size, faceWidth, faceHeight + keysHeight);
        face(faceHeight + keysHeight, 1.0f, true);
    } else {
        if (heldKey >= 0) engine.lama(index).noteOff(std::exchange(heldKey, -1));
        const float gap = 6.0f, under = std::min(size.x * seqHeight / seqWidth, size.y * 0.42f), above = size.y - under - gap;
        const float whole = std::max(faceWidth, size.x / (above / faceHeight));
        ui.fit(pos, ImVec2(size.x, above), whole, faceHeight);
        face(faceHeight, (whole - 888.0f) / (faceWidth - 888.0f), false);
        sequencer(ImVec2(pos.x, pos.y + size.y - under), ImVec2(size.x, under));
    }
    ImGui::PopID();
}
