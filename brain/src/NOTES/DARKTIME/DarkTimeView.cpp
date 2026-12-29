#include "DarkTimeView.hpp"

#include "DarkTime.hpp"
#include "NOTES/NoteRecorder.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/RecordStrip.hpp"
#include "UI/Theme.hpp"
#include "NOTES/TargetChoice.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Hardware.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <string>

/// @file DarkTimeView.cpp
/// @brief The Dark Time's panel (dark_time.jpg).

namespace {
constexpr ImU32 panelBlack = IM_COL32(22, 22, 24, 255);
constexpr ImU32 print = IM_COL32(236, 236, 232, 255);
constexpr float pi = 3.14159265f;

ImU32 wood(float shade) { return IM_COL32(static_cast<int>(150 * shade), static_cast<int>(70 * shade), static_cast<int>(34 * shade), 255); }

void text(ImVec2 centre, const char* s, float size, ImU32 colour = print)
{
    const ImVec2 t = widgets::textSize(s, size);
    widgets::textCentered(ImVec2(centre.x - t.x, centre.y - size), ImVec2(centre.x + t.x, centre.y + size), s, size, colour);
}

/// @brief A wooden cheek: the grain in streaks along it.
void cheek(ImVec2 a, ImVec2 b)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(a, b, wood(1.0f), Theme::px(3.0f));
    const float w = b.x - a.x;
    for (int k = 0; k < 9; ++k) {
        const float x = a.x + w * (0.08f + 0.1f * static_cast<float>(k));
        const float wobble = std::sin(static_cast<float>(k) * 2.3f) * w * 0.03f;
        d->AddLine(ImVec2(x + wobble, a.y + Theme::px(4.0f)), ImVec2(x - wobble, b.y - Theme::px(4.0f)), wood(0.78f + 0.05f * static_cast<float>(k % 3)),
                   std::max(1.0f, w * 0.025f));
    }
    d->AddRect(a, b, wood(0.55f), Theme::px(3.0f), Theme::px(1.5f));
}
}  // namespace

Parameter* DarkTimeView::p(int unit, const std::string& what) const { return params.find(DarkTime::key(unit, what)); }

void DarkTimeView::knob(Parameter* q, ImVec2 c, float r, bool led, bool lit)
{
    if (!q) return;
    ImDrawList* d = ImGui::GetWindowDrawList();
    // the scale: ticks and 0 - 10 round it
    for (int k = 0; k <= 10; ++k) {
        const float a = (-135.0f + 27.0f * static_cast<float>(k)) * pi / 180.0f - pi * 0.5f;
        const ImVec2 dir(std::cos(a), std::sin(a));
        d->AddLine(ImVec2(c.x + dir.x * r * 1.12f, c.y + dir.y * r * 1.12f), ImVec2(c.x + dir.x * r * 1.26f, c.y + dir.y * r * 1.26f), print,
                   Theme::px(1.2f));
        char n[4];
        std::snprintf(n, sizeof n, "%d", k);
        text(ImVec2(c.x + dir.x * r * 1.48f, c.y + dir.y * r * 1.48f), n, std::max(Theme::px(9.0f), r * 0.26f));
    }
    if (led) {   // red, lit while its step plays
        const ImVec2 l(c.x, c.y - r * 1.5f);
        if (lit) d->AddCircleFilled(l, r * 0.3f, IM_COL32(255, 40, 30, 70), 16);
        d->AddCircleFilled(l, r * 0.14f, lit ? IM_COL32(255, 60, 40, 255) : IM_COL32(90, 14, 12, 255), 12);
    }
    // turning it: up and down, a finger each
    const float t = (q->value() - q->min()) / std::max(1e-6f, q->max() - q->min());
    ImGui::SetCursorScreenPos(ImVec2(c.x - r * 1.2f, c.y - r * 1.2f));
    ImGui::PushID(q->id().c_str());
    ImGui::InvisibleButton("knob", ImVec2(r * 2.4f, r * 2.4f));
    const widgets::touch::Finger* finger = widgets::touch::drag();
    float dy = 0.0f;
    if (finger) dy = finger->delta.y;
    else if (ImGui::IsItemActive()) dy = ImGui::GetIO().MouseDelta.y;
    if (dy != 0.0f) {
        float* kept = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("t"), t);
        if (ImGui::IsItemActivated() || (finger && finger->fresh)) *kept = t;
        *kept = std::clamp(*kept - dy / (r * 7.0f), 0.0f, 1.0f);
        q->set(q->min() + *kept * (q->max() - q->min()));
    } else if (ImGui::IsItemActivated()) {
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("t"), t);
    }
    ImGui::PopID();
    widgets::flutedKnob(d, c, r, t);
}

void DarkTimeView::toggle(Parameter* q, ImVec2 c, float nutR, const char* above, const char* beside, const char* below, int positions)
{
    if (!q) return;
    const int at = std::clamp(q->intValue(), 0, positions - 1);
    const float fs = std::max(Theme::px(10.0f), nutR * 0.95f);
    text(ImVec2(c.x, c.y - nutR * 2.6f), above, fs);
    text(ImVec2(c.x, c.y + nutR * 2.6f), below, fs);
    if (beside && *beside) widgets::textVertical(ImVec2(c.x + nutR * 1.45f, c.y - nutR * 2.0f), ImVec2(c.x + nutR * 2.6f, c.y + nutR * 2.0f), beside, fs * 0.9f, print);
    // a tap on its upper part throws it up, on its lower part down, in the middle to the middle
    ImGui::SetCursorScreenPos(ImVec2(c.x - nutR * 1.6f, c.y - nutR * 3.0f));
    ImGui::PushID(q->id().c_str());
    if (ImGui::InvisibleButton("toggle", ImVec2(nutR * 3.2f, nutR * 6.0f)) && widgets::isTap()) {
        const float y = (ImGui::GetIO().MousePos.y - (c.y - nutR * 3.0f)) / (nutR * 6.0f);
        int to = positions == 2 ? (y < 0.5f ? 0 : 1) : (y < 0.36f ? 0 : y > 0.64f ? 2 : 1);
        if (to == at && positions == 3) to = 1;   // tapped where it already is: back to the middle
        q->set(static_cast<float>(to));
    }
    ImGui::PopID();
    const int dir = positions == 2 ? (at == 0 ? -1 : 1) : at - 1;
    widgets::chromeToggle(ImGui::GetWindowDrawList(), c, nutR, dir);
}

bool DarkTimeView::button(const char* id, ImVec2 c, float w, const char* above)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float h = w * 1.45f;
    text(ImVec2(c.x, c.y - h * 0.5f - Theme::px(12.0f)), above, Theme::px(15.0f));
    ImGui::SetCursorScreenPos(ImVec2(c.x - w * 0.6f, c.y - h * 0.6f));
    const bool tapped = ImGui::InvisibleButton(id, ImVec2(w * 1.2f, h * 1.2f)) && widgets::isTap();
    const bool down = ImGui::IsItemActive();
    d->AddEllipseFilled(ImVec2(c.x + w * 0.05f, c.y + h * 0.07f), ImVec2(w * 0.5f, h * 0.5f), IM_COL32(0, 0, 0, 120), 0.0f, 32);
    d->AddEllipseFilled(c, ImVec2(w * 0.5f, h * 0.5f), down ? IM_COL32(52, 52, 56, 255) : IM_COL32(30, 30, 33, 255), 0.0f, 32);
    d->AddEllipseFilled(ImVec2(c.x - w * 0.1f, c.y - h * 0.16f), ImVec2(w * 0.22f, h * 0.24f), IM_COL32(255, 255, 255, down ? 14 : 26), 0.0f, 24);
    d->AddEllipse(c, ImVec2(w * 0.5f, h * 0.5f), IM_COL32(70, 70, 76, 255), 0.0f, 32, Theme::px(1.2f));
    return tapped;
}

void DarkTimeView::draw(DarkTime& dt, int unit, ImVec2 pos, ImVec2 size)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float stripH = Theme::px(64.0f), pad = Theme::px(8.0f);
    // the case: the panel between its cheeks, as wide as it may be at the photo's proportions
    const float caseH = size.y - stripH - pad * 2.0f;
    const float caseW = std::min(size.x - pad * 2.0f, caseH * 1.95f);
    const ImVec2 a(pos.x + (size.x - caseW) * 0.5f, pos.y + pad), b(a.x + caseW, a.y + caseH);
    const float cheekW = caseW * 0.05f;
    cheek(ImVec2(a.x, a.y - pad * 0.5f), ImVec2(a.x + cheekW, b.y + pad * 0.5f));
    cheek(ImVec2(b.x - cheekW, a.y - pad * 0.5f), ImVec2(b.x, b.y + pad * 0.5f));
    const ImVec2 pa(a.x + cheekW, a.y), pb(b.x - cheekW, b.y);
    const float W = pb.x - pa.x, H = pb.y - pa.y;
    d->AddRectFilled(pa, pb, panelBlack);
    const float scale = H / 600.0f;   // the panel's own units: 600 high
    const auto X = [&](float u) { return pa.x + u * W / 1000.0f; };
    const auto Y = [&](float u) { return pa.y + u * scale; };

    // the names along the top
    widgets::textLeft(ImVec2(X(40), Y(12)), ImVec2(X(400), Y(46)), "DARK TIME", 30.0f * scale, print);
    {
        const ImVec2 t = widgets::textSize("DOEPFER", 30.0f * scale);
        const ImVec2 o(X(960) - t.x, Y(14));
        for (const ImVec2& dd : {ImVec2(-1, 0), ImVec2(1, 0), ImVec2(0, -1), ImVec2(0, 1)})   // outlined, as printed
            widgets::textLeft(ImVec2(o.x + dd.x, o.y + dd.y), ImVec2(o.x + t.x + 4, o.y + t.y + dd.y), "DOEPFER", 30.0f * scale, print);
        widgets::textLeft(o, ImVec2(o.x + t.x + 4, o.y + t.y), "DOEPFER", 30.0f * scale, panelBlack);
    }

    // the two rows: a frame round each, eight knobs, each with its two switches
    const float colW = 920.0f / 8.0f;
    for (int row = 0; row < 2; ++row) {
        const float top = 52.0f + static_cast<float>(row) * 176.0f;
        d->AddRect(ImVec2(X(30), Y(top)), ImVec2(X(970), Y(top + 172)), print, 0.0f, std::max(1.0f, 1.4f * scale));
        for (int c = 0; c < 8; ++c) {
            const int s = row * 8 + c;
            const float cx = 40.0f + colW * (static_cast<float>(c) + 0.5f);
            const std::string n = std::to_string(s + 1);
            const bool lit = dt.shownStep(row) == s || (dt.shownStep(0) == s);
            knob(p(unit, "k" + n), ImVec2(X(cx), Y(top + 60)), 24.0f * scale, true, lit);
            {   // recorded step by step: where it goes next
                const rec::Recorder& r = rec::Recorder::get();
                const int at = r.cursor("darktime." + std::to_string(unit + 1));
                if (at >= 0 && (dt.linked() == DarkTime::sixteen ? at == s : at % 8 == c && (r.duo() || std::min(r.lane(), 1) == row)))
                    widgets::recordCursor(ImVec2(X(cx - colW * 0.48f), Y(top + 4)), ImVec2(X(cx + colW * 0.48f), Y(top + 168)));
            }
            ImGui::PushID(s);
            toggle(p(unit, "pad" + n), ImVec2(X(cx - 26), Y(top + 134)), 8.5f * scale, "Skip", "Off", "On", 3);
            toggle(p(unit, "flow" + n), ImVec2(X(cx + 26), Y(top + 134)), 8.5f * scale, "Stop", "Cont.", "Jump", 3);
            ImGui::PopID();
        }
    }

    // the bottom row: its switches, CLOCK and PULSEWIDTH, and the buttons
    const float sy = 500.0f, ts = 9.5f * scale;
    const auto heading = [&](float x0, float x1, const char* t, bool line) {
        text(ImVec2(X((x0 + x1) * 0.5f), Y(sy - 64)), t, 16.0f * scale);
        if (line) d->AddLine(ImVec2(X(x0), Y(sy - 54)), ImVec2(X(x1), Y(sy - 54)), print, std::max(1.0f, scale));
    };
    heading(40, 160, "Transpose", true);
    text(ImVec2(X(70), Y(sy - 44)), "1-8", 12.0f * scale);
    text(ImVec2(X(130), Y(sy - 44)), "9-16", 12.0f * scale);
    toggle(p(unit, "transa"), ImVec2(X(70), Y(sy)), ts, "+1", "0", "-1", 3);
    toggle(p(unit, "transb"), ImVec2(X(130), Y(sy)), ts, "+1", "0", "-1", 3);
    heading(175, 235, "Range", false);
    toggle(p(unit, "range"), ImVec2(X(205), Y(sy)), ts, "1V", "2V", "5V", 3);
    heading(245, 315, "Quantize", false);
    toggle(p(unit, "quant"), ImVec2(X(280), Y(sy)), ts, "Off", "Scale", "On", 3);
    heading(325, 445, "Direction", true);
    text(ImVec2(X(355), Y(sy - 44)), "1-8", 12.0f * scale);
    text(ImVec2(X(415), Y(sy - 44)), "9-16", 12.0f * scale);
    toggle(p(unit, "dira"), ImVec2(X(355), Y(sy)), ts, "Up", "Random", "Down", 3);
    toggle(p(unit, "dirb"), ImVec2(X(415), Y(sy)), ts, "Up", "Random", "Down", 3);
    heading(455, 515, "Link", false);
    toggle(p(unit, "link"), ImVec2(X(485), Y(sy)), ts, "2x(1-8)", "", "1-16", 2);
    heading(525, 595, "Sync", false);
    toggle(p(unit, "sync"), ImVec2(X(560), Y(sy)), ts, "Internal", "", "Transport", 2);
    heading(615, 695, "Clock", false);
    knob(p(unit, "clock"), ImVec2(X(655), Y(sy + 8)), 24.0f * scale, true, dt.shownStep(0) >= 0 && dt.shownStep(0) % 2 == 0);
    text(ImVec2(X(655), Y(sy + 62)), dt.clockText().c_str(), 12.0f * scale);
    heading(715, 795, "Pulsewidth", false);
    knob(p(unit, "width"), ImVec2(X(755), Y(sy + 8)), 24.0f * scale, false, false);
    const float bw = 26.0f * scale;
    if (button("startstop", ImVec2(X(825), Y(sy + 4)), bw, "Start/Stop")) dt.startStop(params);
    if (dt.running()) d->AddCircleFilled(ImVec2(X(825), Y(sy + 48)), 4.0f * scale, IM_COL32(255, 60, 40, 255), 10);
    if (button("cont", ImVec2(X(872), Y(sy + 4)), bw, "Cont.")) dt.cont();
    if (button("reset", ImVec2(X(918), Y(sy + 4)), bw, "Reset")) dt.reset();
    if (button("step", ImVec2(X(962), Y(sy + 4)), bw, "Step")) dt.step();

    // under it: where the rows play
    const float y = b.y + pad * 1.5f, h = stripH - pad, cw = Theme::px(330.0f), nw = Theme::px(200.0f);
    float x = pos.x + pad;
    const bool sixteen = p(unit, "link") && p(unit, "link")->intValue() == DarkTime::sixteen;
    for (int row = 0; row < (sixteen ? 1 : 2); ++row) {
        const char* r = row == 0 ? "a" : "b";
        Parameter* target = p(unit, std::string("target") + r);
        Parameter* root = p(unit, std::string("root") + r);
        if (!target || !root) continue;
        ImGui::PushID(700 + row);
        int t = target->intValue();
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        const char* title = sixteen ? "1-16 PLAYS" : row == 0 ? "1-8 PLAYS" : "9-16 PLAYS";
        if (widgets::targetChoice("target", title, t, ImVec2(cw, h)))
            target->set(static_cast<float>(t));
        widgets::textLeft(ImVec2(x, y - Theme::px(16)), ImVec2(x + cw, y), title, Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        x += cw + pad;
        int n = root->intValue();
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        if (widgets::choice("root", "ROOT", n, 128, [](int k) { return std::string(names[k % 12]) + std::to_string(k / 12 - 1); }, ImVec2(nw, h)))
            root->set(static_cast<float>(n));
        widgets::textLeft(ImVec2(x, y - Theme::px(16)), ImVec2(x + nw, y), "ROOT (knob at 0)", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        x += nw + pad * 4.0f;
        ImGui::PopID();
    }
    if (Parameter* vel = p(unit, "vel")) {
        int v = vel->intValue();
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::choiceRange("vel", "VELOCITY", v, 1, 127, "%d", ImVec2(nw, h))) vel->set(static_cast<float>(v));
        widgets::textLeft(ImVec2(x, y - Theme::px(16)), ImVec2(x + nw, y), "VELOCITY", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    }
}
