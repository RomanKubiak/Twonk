#include "XyPadView.hpp"

#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Glitch.hpp"
#include "UI/Widgets/Knob.hpp"
#include "UI/Widgets/Touch.hpp"
#include "XyPad.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

/// @file XyPadView.cpp
/// @brief The X/Y pad drawn and played.

namespace g = widgets::glitch;

XyPadView::XyPadView(XyPad& pad, Parameters& params, int source)
    : pad(pad)
    , params(params)
    , source(source)
{
}

unsigned XyPadView::colourOf(int point)
{
    static constexpr ImU32 colours[XyPad::points] = {g::pink, g::cyan, g::lime};
    return colours[std::clamp(point, 0, XyPad::points - 1)];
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

void XyPadView::fingers(ImVec2 pos, ImVec2 size)
{
    // every finger on the pad: the first (ImGui's pointer) and those after it
    struct Touch { long long id; ImVec2 at; };
    std::vector<Touch> on;
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("pad", size);
    if (ImGui::IsItemActive()) on.push_back({-1, ImGui::GetIO().MousePos});
    for (const widgets::touch::Finger* f : widgets::touch::dragAll()) on.push_back({f->id, f->pos});
    const auto isOn = [&](long long id) { return std::any_of(on.begin(), on.end(), [id](const Touch& t) { return t.id == id; }); };
    // a finger gone lets its point go
    for (int p = 0; p < XyPad::points; ++p)
        if (held[static_cast<std::size_t>(p)] != none && !isOn(held[static_cast<std::size_t>(p)])) {
            pad.finger(p, false, 0.0f, 0.0f, source);
            held[static_cast<std::size_t>(p)] = none;
        }
    // a new one takes the first point free (not held here, nor by a finger on another screen)
    for (const Touch& t : on) {
        if (std::find(held.begin(), held.end(), t.id) != held.end()) continue;
        for (int p = 0; p < XyPad::points; ++p)
            if (held[static_cast<std::size_t>(p)] == none && !(pad.fingerDown(p) && pad.fingerSource(p) != source)) {
                held[static_cast<std::size_t>(p)] = t.id;
                break;
            }
    }
    for (const Touch& t : on)
        for (int p = 0; p < XyPad::points; ++p)
            if (held[static_cast<std::size_t>(p)] == t.id)
                pad.finger(p, true, std::clamp((t.at.x - pos.x) / size.x, 0.0f, 1.0f), std::clamp(1.0f - (t.at.y - pos.y) / size.y, 0.0f, 1.0f), source);
}

void XyPadView::drawPad(ImVec2 pos, ImVec2 size)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    const Parameter* modeP = params.find("xypad.mode");
    const int mode = modeP ? modeP->intValue() : XyPad::hold;
    const bool kaoss = mode == XyPad::kaoss;
    float touch = 0.0f;
    for (int p = 0; p < XyPad::points; ++p) touch = std::max(touch, pad.point(p).touch);

    // the plate, a neon grid (brighter in KAOSS with the depth)
    draw->AddRectFilled(pos, end, g::plate);
    const ImU32 grid = g::alpha(kaoss ? g::purple : g::cyan, kaoss ? 0.12f + 0.35f * touch : 0.13f);
    for (int i = 1; i < 8; ++i) {
        const float t = static_cast<float>(i) / 8.0f;
        const float w = i == 4 ? Theme::px(2.0f) : Theme::px(1.0f);
        const ImU32 c = i == 4 ? g::alpha(kaoss ? g::purple : g::cyan, 0.3f) : grid;
        draw->AddLine(ImVec2(pos.x + size.x * t, pos.y), ImVec2(pos.x + size.x * t, end.y), c, w);
        draw->AddLine(ImVec2(pos.x, pos.y + size.y * t), ImVec2(end.x, pos.y + size.y * t), c, w);
    }
    const auto toScreen = [&](float x, float y) { return ImVec2(pos.x + x * size.x, pos.y + (1.0f - y) * size.y); };
    const float block = Theme::px(6.0f);   // the 8-bit pixel
    const auto pixel = [&](ImVec2 c, float half, ImU32 colour) {   // snapped to the pixel grid
        const float x = pos.x + std::floor((c.x - pos.x) / block) * block, y = pos.y + std::floor((c.y - pos.y) / block) * block;
        draw->AddRectFilled(ImVec2(x - half + block * 0.5f, y - half + block * 0.5f), ImVec2(x + half + block * 0.5f, y + half + block * 0.5f), colour);
    };

    // the take's paths, faint, each point's in its colour
    const auto& take = pad.takePoints();
    if (!take.empty()) {
        const std::size_t stride = std::max<std::size_t>(1, take.size() / 300);
        for (int p = 0; p < XyPad::points; ++p) {
            if (!pad.used(p)) continue;
            for (std::size_t i = stride; i < take.size(); i += stride) {
                const XyPad::Point& a = take[i - stride][static_cast<std::size_t>(p)];
                const XyPad::Point& b = take[i][static_cast<std::size_t>(p)];
                draw->AddLine(toScreen(a.x, a.y), toScreen(b.x, b.y), g::alpha(colourOf(p), 0.22f), Theme::px(1.5f));
            }
        }
    }
    // each finger's trail: pixels that fade
    for (int p = 0; p < XyPad::points; ++p) {
        const auto& trail = pad.trail(p);
        for (std::size_t i = 0; i < trail.size(); ++i) {
            const float a = static_cast<float>(i + 1) / static_cast<float>(trail.size());
            pixel(toScreen(trail[i].x, trail[i].y), block * (0.3f + 0.5f * a), g::alpha(colourOf(p), 0.6f * a));
        }
    }
    // the points: cross-hairs, then a hexagon turned as far as it is, whose colours split as it is played
    const float r = Theme::px(18.0f);
    const auto corner = [](ImVec2 c, float radius, float turn, int k) {   // clockwise on the screen, 0 at the top
        const float a = (turn + static_cast<float>(k) / 6.0f) * 6.2831853f;
        return ImVec2(c.x + std::sin(a) * radius, c.y - std::cos(a) * radius);
    };
    const auto hexagon = [&](ImVec2 c, float radius, float turn, ImU32 colour) {
        ImVec2 at[6];
        for (int k = 0; k < 6; ++k) at[k] = corner(c, radius, turn, k);
        draw->AddConvexPolyFilled(at, 6, colour);
    };
    for (int p = XyPad::points - 1; p >= 0; --p) {
        if (p > 0 && !pad.used(p)) continue;
        const XyPad::Point pt = pad.point(p);
        const ImU32 colour = colourOf(p);
        const ImVec2 c = toScreen(pt.x, pt.y);
        const bool down = pad.fingerDown(p);
        draw->AddLine(ImVec2(pos.x, c.y), ImVec2(end.x, c.y), g::alpha(colour, down ? 0.45f : 0.2f), Theme::px(1.0f));
        draw->AddLine(ImVec2(c.x, pos.y), ImVec2(c.x, end.y), g::alpha(colour, down ? 0.45f : 0.2f), Theme::px(1.0f));
        const float lit = kaoss ? 0.35f + 0.65f * pt.touch : (down ? 1.0f : 0.75f);
        if (kaoss || down)
            for (int k = 3; k >= 1; --k)
                hexagon(c, r * (1.0f + 0.5f * static_cast<float>(k)), pt.turn, g::alpha(colour, 0.06f * lit));
        const float split = down ? Theme::px(3.0f) : Theme::px(1.0f);
        hexagon(ImVec2(c.x - split, c.y), r, pt.turn, g::alpha(IM_COL32(255, 30, 90, 255), 0.45f * lit));
        hexagon(ImVec2(c.x + split, c.y), r, pt.turn, g::alpha(g::cyan, 0.45f * lit));
        hexagon(c, r, pt.turn, g::alpha(colour, lit));
        // its first corner lit and a hand out of it: six sides look alike, this shows how far it has turned
        const ImVec2 tip = corner(c, r, pt.turn, 0);
        const auto along = [&](ImVec2 to, float t) { return ImVec2(tip.x + (to.x - tip.x) * t, tip.y + (to.y - tip.y) * t); };
        draw->AddTriangleFilled(tip, along(corner(c, r, pt.turn, 1), 0.55f), along(corner(c, r, pt.turn, 5), 0.55f), IM_COL32(255, 255, 255, 230));
        draw->AddLine(tip, corner(c, r * 1.6f, pt.turn, 0), g::alpha(IM_COL32_WHITE, 0.9f * lit), Theme::px(2.0f));
        char n[4];
        std::snprintf(n, sizeof n, "%d", p + 1);
        widgets::textCentered(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), n, Theme::px(14.0f), g::plate);
    }
    if (mode == XyPad::spring)   // the middle they go back to
        draw->AddRect(ImVec2(toScreen(0.5f, 0.5f).x - Theme::px(5.0f), toScreen(0.5f, 0.5f).y - Theme::px(5.0f)),
                      ImVec2(toScreen(0.5f, 0.5f).x + Theme::px(5.0f), toScreen(0.5f, 0.5f).y + Theme::px(5.0f)), g::alpha(g::cyan, 0.6f), 0.0f,
                      Theme::px(1.5f));
    g::scanlines(draw, pos, end, 0.8f);
    g::frame(draw, pos, end, g::pink);
}

void XyPadView::draw(ImVec2 pos, ImVec2 size)
{
    const float gap = Theme::px(6.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), g::plate);
    const Theme::PaletteScope look(g::inkColour(), g::plateColour());

    // the pad, 70 % of the page
    const ImVec2 padSize(size.x * 0.7f - gap, size.y);
    fingers(pos, padSize);
    drawPad(pos, padSize);

    // the right column: the points; MODE; the mode's knobs; the take
    const float x0 = pos.x + padSize.x + gap * 2.0f;
    const float w = pos.x + size.x - x0;
    float y = pos.y;
    const float rowH = Theme::px(16.0f);
    for (int p = 0; p < XyPad::points; ++p) {   // a line a point, in its colour
        const XyPad::Point pt = pad.point(p);
        char text[64];
        std::snprintf(text, sizeof text, "X%d %3.0f Y%d %3.0f T%d %3.0f R%d %3.0f", p + 1, static_cast<double>(pt.x * 100.0f), p + 1,
                      static_cast<double>(pt.y * 100.0f), p + 1, static_cast<double>(pt.touch * 100.0f), p + 1,
                      static_cast<double>(std::floor(pt.turn * 360.0f)));   // R: the turn, in degrees
        ImFont* mono = Theme::mono ? Theme::mono : ImGui::GetFont();   // the digits all one width
        d->AddText(mono, Theme::px(12.0f), ImVec2(x0, y + Theme::px(1.0f)), g::alpha(colourOf(p), pad.fingerDown(p) ? 1.0f : 0.7f), text);
        y += rowH;
    }
    y += Theme::px(4.0f);

    Parameter* modeP = params.find("xypad.mode");
    const int mode = modeP ? modeP->intValue() : 0;
    static const char* const modes[XyPad::modeCount] = {"HOLD", "SPRING", "BOUNCE", "KAOSS"};
    const float bh = std::clamp((size.y - Theme::px(220.0f)) / 6.0f, Theme::px(30.0f), Theme::px(40.0f));
    const float bw2 = (w - gap) * 0.5f;
    for (int m = 0; m < XyPad::modeCount; ++m) {
        ImGui::SetCursorScreenPos(ImVec2(x0 + static_cast<float>(m % 2) * (bw2 + gap), y + static_cast<float>(m / 2) * (bh + gap)));
        ImGui::PushID(m);
        if (widgets::button("mode", modes[m], ImVec2(bw2, bh), mode == m) && modeP) modeP->set(static_cast<float>(m));
        ImGui::PopID();
    }
    y += 2.0f * (bh + gap);

    // that mode's settings
    const float kh = std::clamp(size.y - y + pos.y - 4.0f * (bh + gap) - Theme::px(26.0f), Theme::px(56.0f), Theme::px(84.0f));
    const float kw = (w - 2.0f * gap) / 3.0f;
    switch (mode) {
    case XyPad::spring:
        settingKnob("return", "RETURN", ImVec2(x0, y), ImVec2(kw, kh));
        break;
    case XyPad::bounce: {
        const float k4 = (w - 3.0f * gap) / 4.0f;
        static constexpr const char* knobs[4][2] = {{"gravity", "GRAVITY"}, {"bounce", "BOUNCE"}, {"friction", "FRICT"}, {"spin", "SPIN"}};
        for (int k = 0; k < 4; ++k) settingKnob(knobs[k][0], knobs[k][1], ImVec2(x0 + static_cast<float>(k) * (k4 + gap), y), ImVec2(k4, kh));
        break;
    }
    case XyPad::kaoss: {
        settingKnob("fade", "FADE", ImVec2(x0, y), ImVec2(kw, kh));
        Parameter* hold = params.find("xypad.hold");
        ImGui::SetCursorScreenPos(ImVec2(x0 + kw + gap, y + (kh - bh) * 0.5f));
        if (hold && widgets::button("hold", "HOLD", ImVec2(kw * 2.0f + gap, bh), hold->boolValue())) hold->set(hold->boolValue() ? 0.0f : 1.0f);
        break;
    }
    default:
        g::text(ImVec2(x0, y), ImVec2(x0 + w, y + kh), "STAYS WHERE IT IS LET GO", Theme::px(12.0f), g::alpha(g::cyan, 0.8f));
        break;
    }
    y += kh + gap;

    // the take
    widgets::textLeft(ImVec2(x0, y), ImVec2(x0 + w, y + Theme::px(16.0f)), "RECORD / REPLAY", Theme::px(11.0f), g::alpha(g::pink, 0.9f));
    y += Theme::px(18.0f);
    const XyPad::Rec rec = pad.recState();
    const bool blink = std::fmod(ImGui::GetTime(), 0.5) < 0.25;
    ImGui::SetCursorScreenPos(ImVec2(x0, y));
    if (widgets::button("rec", rec == XyPad::Rec::recording ? "REC  STOP" : rec == XyPad::Rec::armed ? "ARMED" : "REC", ImVec2(bw2, bh),
                        rec == XyPad::Rec::recording || (rec == XyPad::Rec::armed && blink)))
        pad.record();
    if (rec != XyPad::Rec::idle)
        d->AddRectFilled(ImVec2(x0 + Theme::px(8.0f), y + bh * 0.5f - Theme::px(4.0f)), ImVec2(x0 + Theme::px(16.0f), y + bh * 0.5f + Theme::px(4.0f)),
                         IM_COL32(255, 40, 70, rec == XyPad::Rec::armed && !blink ? 80 : 255));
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
    // where the take is: a row of pixels
    const ImVec2 b0(x0, y), b1(x0 + w, std::min(y + Theme::px(6.0f), pos.y + size.y));
    d->AddRectFilled(b0, b1, g::panel);
    if (pad.hasTake() || rec == XyPad::Rec::recording)
        d->AddRectFilled(b0, ImVec2(x0 + w * pad.takePosition(), b1.y), rec == XyPad::Rec::recording ? IM_COL32(255, 40, 70, 255) : g::cyan);
    g::scanlines(d, ImVec2(x0 - gap, pos.y), ImVec2(pos.x + size.x, pos.y + size.y), 0.5f);
}
