#include "XyPadView.hpp"

#include "Parameters.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"
#include "Widgets/Knob.hpp"
#include "XyPad.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

XyPadView::XyPadView(XyPad& pad, Parameters& params, int source)
    : pad(pad)
    , params(params)
    , source(source)
{
}

void XyPadView::settingKnob(const char* key, const char* label, ImVec2 pos, ImVec2 size)
{
    Parameter* p = params.find(std::string("xypad.") + key);
    if (!p) return;
    float v = p->value();
    char text[16];
    std::snprintf(text, sizeof text, "%.0f%%", static_cast<double>(v * 100.0f));
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(key);
    if (widgets::knob("k", size, &v, label, text, widgets::KnobStyle::dark, true)) p->set(v);
    ImGui::PopID();
}

void XyPadView::drawPad(ImVec2 pos, float side)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + side, pos.y + side);
    const Parameter* modeP = params.find("xypad.mode");
    const int mode = modeP ? modeP->intValue() : XyPad::hold;
    const bool kaoss = mode == XyPad::kaoss;
    const XyPad::Point pt = pad.point();

    // the surface: dark, a grid; KAOSS's glows with the depth
    draw->AddRectFilled(pos, end, kaoss ? IM_COL32(18, 10, 28, 255) : IM_COL32(22, 24, 28, 255), Theme::px(8.0f));
    const ImU32 grid = kaoss ? IM_COL32(150, 90, 255, static_cast<int>(40 + 90 * pt.touch)) : IM_COL32(255, 255, 255, 28);
    for (int i = 1; i < 8; ++i) {
        const float t = static_cast<float>(i) / 8.0f;
        const float w = i == 4 ? Theme::px(1.5f) : Theme::px(1.0f);
        draw->AddLine(ImVec2(pos.x + side * t, pos.y), ImVec2(pos.x + side * t, end.y), grid, w);
        draw->AddLine(ImVec2(pos.x, pos.y + side * t), ImVec2(end.x, pos.y + side * t), grid, w);
    }
    const auto toScreen = [&](float x, float y) { return ImVec2(pos.x + x * side, pos.y + (1.0f - y) * side); };

    // the take's path, faint, and where it is
    const auto& take = pad.takePoints();
    if (!take.empty()) {
        const std::size_t stride = std::max<std::size_t>(1, take.size() / 400);
        for (std::size_t i = stride; i < take.size(); i += stride)
            draw->AddLine(toScreen(take[i - stride].x, take[i - stride].y), toScreen(take[i].x, take[i].y),
                          IM_COL32(255, 170, 60, 60), Theme::px(1.5f));
    }
    // the finger's trail
    const auto& trail = pad.trail();
    for (std::size_t i = 1; i < trail.size(); ++i) {
        const int a = static_cast<int>(200.0f * static_cast<float>(i) / static_cast<float>(trail.size()));
        draw->AddLine(toScreen(trail[i - 1].x, trail[i - 1].y), toScreen(trail[i].x, trail[i].y),
                      kaoss ? IM_COL32(190, 120, 255, a) : IM_COL32(120, 200, 255, a), Theme::px(3.0f));
    }
    // the point: cross-hairs, then the ball
    const ImVec2 c = toScreen(pt.x, pt.y);
    const ImU32 hair = IM_COL32(255, 255, 255, 70);
    draw->AddLine(ImVec2(pos.x, c.y), ImVec2(end.x, c.y), hair, Theme::px(1.0f));
    draw->AddLine(ImVec2(c.x, pos.y), ImVec2(c.x, end.y), hair, Theme::px(1.0f));
    const float r = Theme::px(14.0f);
    if (kaoss) {
        for (int k = 3; k >= 1; --k)
            draw->AddCircleFilled(c, r * (1.0f + 0.6f * static_cast<float>(k)), IM_COL32(170, 90, 255, static_cast<int>(30.0f * pt.touch)), 32);
        draw->AddCircleFilled(c, r, IM_COL32(200, 140, 255, static_cast<int>(90 + 165 * pt.touch)), 32);
    } else {
        draw->AddCircleFilled(ImVec2(c.x + Theme::px(2.0f), c.y + Theme::px(3.0f)), r, IM_COL32(0, 0, 0, 90), 32);
        draw->AddCircleFilled(c, r, pad.fingerDown() ? IM_COL32(255, 130, 50, 255) : IM_COL32(240, 240, 240, 255), 32);
        draw->AddCircleFilled(ImVec2(c.x - r * 0.3f, c.y - r * 0.3f), r * 0.35f, IM_COL32(255, 255, 255, 160), 16);
    }
    if (mode == XyPad::spring)   // the middle it goes back to
        draw->AddCircle(toScreen(0.5f, 0.5f), Theme::px(6.0f), IM_COL32(255, 255, 255, 90), 16, Theme::px(1.5f));
    draw->AddRect(pos, end, IM_COL32(255, 255, 255, 50), Theme::px(8.0f), Theme::px(1.0f));

    // the finger
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("pad", ImVec2(side, side));
    if (ImGui::IsItemActive()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        pad.finger(true, (m.x - pos.x) / side, 1.0f - (m.y - pos.y) / side, source);
    } else if (pad.fingerDown() && pad.fingerSource() == source) {
        pad.finger(false, 0.0f, 0.0f, source);
    }
}

void XyPadView::draw(ImVec2 pos, ImVec2 size)
{
    const float gap = Theme::px(6.0f);
    const float side = std::min(size.y, size.x * 0.6f);
    drawPad(pos, side);

    // the right column: X, Y, TOUCH; MODE; the mode's knobs; the take
    const float x0 = pos.x + side + Theme::px(10.0f);
    const float w = pos.x + size.x - x0;
    float y = pos.y;
    const XyPad::Point pt = pad.point();
    char text[64];
    std::snprintf(text, sizeof text, "X %3.0f%%   Y %3.0f%%   TOUCH %3.0f%%", static_cast<double>(pt.x * 100.0f),
                  static_cast<double>(pt.y * 100.0f), static_cast<double>(pt.touch * 100.0f));
    widgets::textLeft(ImVec2(x0, y), ImVec2(x0 + w, y + Theme::px(18.0f)), text, Theme::px(12.0f), Theme::ink(Theme::textAlpha));
    y += Theme::px(20.0f);

    Parameter* modeP = params.find("xypad.mode");
    const int mode = modeP ? modeP->intValue() : 0;
    static const char* const modes[XyPad::modeCount] = {"HOLD", "SPRING", "BOUNCE", "KAOSS"};
    const float bh = Theme::px(32.0f);
    const float bw2 = (w - gap) * 0.5f;
    for (int m = 0; m < XyPad::modeCount; ++m) {
        ImGui::SetCursorScreenPos(ImVec2(x0 + static_cast<float>(m % 2) * (bw2 + gap), y + static_cast<float>(m / 2) * (bh + gap)));
        ImGui::PushID(m);
        if (widgets::button("mode", modes[m], ImVec2(bw2, bh), mode == m) && modeP) modeP->set(static_cast<float>(m));
        ImGui::PopID();
    }
    y += 2.0f * (bh + gap);

    // that mode's settings
    const float kh = Theme::px(84.0f);
    const float kw = (w - 2.0f * gap) / 3.0f;
    switch (mode) {
    case XyPad::spring:
        settingKnob("return", "RETURN", ImVec2(x0, y), ImVec2(kw, kh));
        break;
    case XyPad::bounce:
        settingKnob("gravity", "GRAVITY", ImVec2(x0, y), ImVec2(kw, kh));
        settingKnob("bounce", "BOUNCE", ImVec2(x0 + kw + gap, y), ImVec2(kw, kh));
        settingKnob("friction", "FRICTION", ImVec2(x0 + 2.0f * (kw + gap), y), ImVec2(kw, kh));
        break;
    case XyPad::kaoss: {
        settingKnob("fade", "FADE", ImVec2(x0, y), ImVec2(kw, kh));
        Parameter* hold = params.find("xypad.hold");
        ImGui::SetCursorScreenPos(ImVec2(x0 + kw + gap, y + Theme::px(20.0f)));
        if (hold && widgets::button("hold", "HOLD", ImVec2(kw * 2.0f + gap, bh), hold->boolValue())) hold->set(hold->boolValue() ? 0.0f : 1.0f);
        break;
    }
    default:
        widgets::textLeft(ImVec2(x0, y), ImVec2(x0 + w, y + kh), "stays where it is let go", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        break;
    }
    y += kh + gap;

    // the take
    widgets::textLeft(ImVec2(x0, y), ImVec2(x0 + w, y + Theme::px(16.0f)), "RECORD / REPLAY", Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    y += Theme::px(18.0f);
    const XyPad::Rec rec = pad.recState();
    const bool blink = std::fmod(ImGui::GetTime(), 0.5) < 0.25;
    ImGui::SetCursorScreenPos(ImVec2(x0, y));
    if (widgets::button("rec", rec == XyPad::Rec::recording ? "REC  STOP" : rec == XyPad::Rec::armed ? "ARMED" : "REC", ImVec2(bw2, bh),
                        rec == XyPad::Rec::recording || (rec == XyPad::Rec::armed && blink)))
        pad.record();
    if (rec != XyPad::Rec::idle) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddCircleFilled(ImVec2(x0 + Theme::px(12.0f), y + bh * 0.5f), Theme::px(5.0f), IM_COL32(235, 40, 30, rec == XyPad::Rec::armed && !blink ? 80 : 255));
    }
    Parameter* play = params.find("xypad.play");
    ImGui::SetCursorScreenPos(ImVec2(x0 + bw2 + gap, y));
    if (play && widgets::button("play", "PLAY", ImVec2(bw2, bh), play->boolValue(), !pad.hasTake())) play->set(play->boolValue() ? 0.0f : 1.0f);
    y += bh + gap;
    Parameter* sync = params.find("xypad.sync");
    ImGui::SetCursorScreenPos(ImVec2(x0, y));
    if (sync && widgets::button("sync", "SYNC", ImVec2(bw2, bh), sync->boolValue())) sync->set(sync->boolValue() ? 0.0f : 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(x0 + bw2 + gap, y));
    if (widgets::button("clear", "CLEAR", ImVec2(bw2, bh), false, !pad.hasTake())) pad.clearTake();
    y += bh + gap;
    Parameter* bars = params.find("xypad.bars");
    static const char* const barNames[4] = {"1 BAR", "2", "4", "8"};
    const float bw4 = (w - 3.0f * gap) / 4.0f;
    for (int b = 0; b < 4 && bars; ++b) {
        ImGui::SetCursorScreenPos(ImVec2(x0 + static_cast<float>(b) * (bw4 + gap), y));
        ImGui::PushID(20 + b);
        if (widgets::button("bars", barNames[b], ImVec2(bw4, bh), bars->intValue() == b)) bars->set(static_cast<float>(b));
        ImGui::PopID();
    }
    y += bh + gap;
    // where the take is
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 b0(x0, y), b1(x0 + w, y + Theme::px(6.0f));
    draw->AddRectFilled(b0, b1, Theme::ink(Theme::idleAlpha), Theme::px(3.0f));
    if (pad.hasTake() || rec == XyPad::Rec::recording)
        draw->AddRectFilled(b0, ImVec2(x0 + w * pad.takePosition(), b1.y),
                            rec == XyPad::Rec::recording ? IM_COL32(235, 40, 30, 255) : Theme::ink(Theme::enabledAlpha), Theme::px(3.0f));
}
