#include "SchaltwerkView.hpp"

#include "Schaltwerk.hpp"
#include "Theme.hpp"
#include "Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {
ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
const ImU32 ink = IM_COL32(30, 32, 36, 255);          // the panel's black print
const ImU32 ledOn = IM_COL32(255, 40, 40, 255), ledOff = IM_COL32(90, 30, 30, 255);
}  // namespace

bool SchaltwerkView::blink(double hz) const
{
    return std::fmod(ImGui::GetTime() * hz, 1.0) < 0.5;
}

void SchaltwerkView::label(ImVec2 c, const char* text, float size, ImU32 colour, bool left)
{
    ImFont* font = ImGui::GetFont();
    const float fs = Theme::px(size);
    const ImVec2 t = font->CalcTextSizeA(fs, 1e9f, 0.0f, text);
    dl->AddText(font, fs, ImVec2(left ? c.x : c.x - t.x * 0.5f, c.y - t.y * 0.5f), colour ? colour : ink, text);
}

void SchaltwerkView::screw(ImVec2 c, float r)
{
    dl->AddCircleFilled(c, r, rgb(150, 152, 156), 14);
    dl->AddCircleFilled(ImVec2(c.x - r * 0.15f, c.y - r * 0.15f), r * 0.7f, rgb(205, 207, 210), 14);
    dl->AddLine(ImVec2(c.x - r * 0.6f, c.y), ImVec2(c.x + r * 0.6f, c.y), rgb(90, 92, 96), std::max(1.0f, r * 0.2f));
    dl->AddLine(ImVec2(c.x, c.y - r * 0.6f), ImVec2(c.x, c.y + r * 0.6f), rgb(90, 92, 96), std::max(1.0f, r * 0.2f));
}

void SchaltwerkView::section(ImVec2 a, ImVec2 b, const char* title, bool titleBelow)
{
    // a thin printed outline with rounded corners, its name broken into the line
    dl->AddRect(a, b, rgb(70, 72, 78, 200), Theme::px(5), std::max(1.0f, Theme::px(0.9f)));
    if (!title || !*title) return;
    ImFont* font = ImGui::GetFont();
    const float fs = Theme::px(9.0f);
    const ImVec2 t = font->CalcTextSizeA(fs, 1e9f, 0.0f, title);
    const float y = titleBelow ? b.y : a.y;
    const float x = (a.x + b.x - t.x) * 0.5f;
    dl->AddRectFilled(ImVec2(x - Theme::px(3), y - t.y * 0.5f), ImVec2(x + t.x + Theme::px(3), y + t.y * 0.5f), rgb(200, 203, 207));
    dl->AddText(font, fs, ImVec2(x, y - t.y * 0.5f), ink, title);
}

bool SchaltwerkView::button(const char* id, ImVec2 c, ImVec2 s, int led, bool ledAbove)
{
    ImGui::SetCursorScreenPos(ImVec2(c.x - s.x * 0.5f, c.y - s.y * 0.5f - (ledAbove ? s.y * 0.35f : 0.0f)));
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(s.x, s.y * (ledAbove ? 1.35f : 1.0f)));
    const bool down = ImGui::IsItemActive();
    // the cap: black, square, a little light on its top edge, pushed in while held
    const ImVec2 a(c.x - s.x * 0.5f, c.y - s.y * 0.5f), b(c.x + s.x * 0.5f, c.y + s.y * 0.5f);
    dl->AddRectFilled(ImVec2(a.x + Theme::px(1), a.y + Theme::px(1.5f)), ImVec2(b.x + Theme::px(1), b.y + Theme::px(1.5f)), rgb(0, 0, 0, 70), Theme::px(1.5f));
    dl->AddRectFilled(a, b, down ? rgb(8, 8, 9) : rgb(22, 22, 24), Theme::px(1.5f));
    if (!down) dl->AddLine(ImVec2(a.x + Theme::px(1.5f), a.y + Theme::px(1)), ImVec2(b.x - Theme::px(1.5f), a.y + Theme::px(1)), rgb(90, 90, 96), std::max(1.0f, Theme::px(0.8f)));
    if (led >= 0 && ledAbove) {   // its LED: a little red rectangle above it
        const float lw = s.x * 0.42f, lh = std::max(Theme::px(2.5f), s.y * 0.17f);
        const ImVec2 l0(c.x - lw * 0.5f, a.y - s.y * 0.28f - lh), l1(c.x + lw * 0.5f, a.y - s.y * 0.28f);
        if (led == 1) dl->AddRectFilled(ImVec2(l0.x - Theme::px(2), l0.y - Theme::px(2)), ImVec2(l1.x + Theme::px(2), l1.y + Theme::px(2)), rgb(255, 60, 60, 60), Theme::px(2));
        dl->AddRectFilled(l0, l1, led == 1 ? ledOn : led == 2 ? rgb(170, 40, 40) : ledOff, Theme::px(1));
    }
    return pressed;
}

void SchaltwerkView::drawEncoder(ImVec2 c, float r)
{
    // DATA: a big black knob - turned by dragging up and down (or the wheel)
    ImGui::SetCursorScreenPos(ImVec2(c.x - r, c.y - r));
    ImGui::InvisibleButton("data", ImVec2(r * 2, r * 2));
    float dy = 0.0f;
    if (ImGui::IsItemActive()) dy = ImGui::GetIO().MouseDelta.y;
    else if (const widgets::touch::Finger* f = widgets::touch::drag()) dy = f->delta.y;
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) sw.turn(ImGui::GetIO().MouseWheel > 0 ? 1 : -1);
    encoderAccum -= dy;
    const float notch = Theme::px(7.0f);
    while (encoderAccum >= notch) { sw.turn(1); encoderAccum -= notch; }
    while (encoderAccum <= -notch) { sw.turn(-1); encoderAccum += notch; }
    dl->AddCircleFilled(ImVec2(c.x + Theme::px(2), c.y + Theme::px(3)), r, rgb(0, 0, 0, 80), 40);
    dl->AddCircleFilled(c, r, rgb(16, 16, 18), 40);
    dl->AddCircleFilled(ImVec2(c.x - r * 0.06f, c.y - r * 0.08f), r * 0.86f, rgb(30, 30, 33), 40);
    dl->PathArcTo(c, r * 0.8f, 3.5f, 4.9f, 16);
    dl->PathStroke(rgb(80, 80, 88), std::max(1.0f, Theme::px(1.5f)));
    // a finger dimple, turned with the knob (it shows the encoder moving)
    static float angle = 0.0f;
    angle -= dy * 0.03f;
    dl->AddCircleFilled(ImVec2(c.x + std::cos(angle) * r * 0.55f, c.y + std::sin(angle) * r * 0.55f), r * 0.14f, rgb(10, 10, 11), 16);
    label(ImVec2(c.x, c.y + r + Theme::px(7)), "Data", 8.5f);
}

void SchaltwerkView::drawDisplay(ImVec2 a, ImVec2 b)
{
    const float w = b.x - a.x, h = b.y - a.y;
    // the green 2 x 16 display, as the panel has it
    const float lcdH = std::min(h * 0.28f, Theme::px(26));
    const ImVec2 la(a.x, a.y), lb(b.x, a.y + lcdH);
    dl->AddRectFilled(ImVec2(la.x - Theme::px(2), la.y - Theme::px(2)), ImVec2(lb.x + Theme::px(2), lb.y + Theme::px(2)), rgb(20, 22, 20), Theme::px(2));
    dl->AddRectFilled(la, lb, rgb(150, 200, 40), Theme::px(1));
    ImFont* font = ImGui::GetFont();
    const float cw = (w - Theme::px(8)) / 16.0f, fs = std::min(lcdH * 0.44f, cw * 1.6f);
    for (int line = 0; line < 2; ++line) {
        const std::string text = sw.lcdLine(line);
        for (int k = 0; k < 16 && k < static_cast<int>(text.size()); ++k) {
            const char ch[2] = {text[static_cast<std::size_t>(k)], 0};
            const ImVec2 cs = font->CalcTextSizeA(fs, 1e9f, 0.0f, ch);
            const float x = la.x + Theme::px(4) + cw * (static_cast<float>(k) + 0.5f) - cs.x * 0.5f;
            const float y = la.y + lcdH * (line == 0 ? 0.27f : 0.73f) - cs.y * 0.5f;
            dl->AddText(font, fs, ImVec2(x, y), rgb(20, 40, 10), ch);
        }
    }
    // and the menu set out clearly beneath it
    const Schaltwerk::Detail d = sw.detail();
    const float top = lb.y + Theme::px(4);
    dl->AddRectFilled(ImVec2(a.x, top), b, rgb(32, 34, 38), Theme::px(3));
    label(ImVec2(a.x + Theme::px(5), top + Theme::px(6)), d.title.c_str(), 8.5f, rgb(230, 200, 120), true);
    float y = top + Theme::px(13);
    const int n = static_cast<int>(d.items.size());
    if (n > 0) {
        const int perRow = n <= 3 ? n : (n <= 4 ? 4 : 3);
        const float gap = Theme::px(3);
        const float cardW = (w - Theme::px(6) - gap * static_cast<float>(perRow - 1)) / static_cast<float>(perRow);
        const float cardH = Theme::px(d.steps ? 15 : 19);
        for (int i = 0; i < n; ++i) {
            const auto& it = d.items[static_cast<std::size_t>(i)];
            const int row = i / perRow, col = i % perRow;
            const ImVec2 c0(a.x + Theme::px(3) + static_cast<float>(col) * (cardW + gap), y + static_cast<float>(row) * (cardH + gap));
            const ImVec2 c1(c0.x + cardW, c0.y + cardH);
            dl->AddRectFilled(c0, c1, it.current ? rgb(230, 190, 90) : rgb(58, 60, 66), Theme::px(3));
            const ImU32 text = it.current ? rgb(20, 20, 22) : rgb(225, 225, 230);
            if (it.value.empty()) label(ImVec2((c0.x + c1.x) * 0.5f, (c0.y + c1.y) * 0.5f), it.label.c_str(), 8.0f, text);
            else {
                label(ImVec2(c0.x + Theme::px(3), c0.y + cardH * 0.3f), it.label.c_str(), 6.5f, it.current ? rgb(60, 50, 20) : rgb(160, 162, 170), true);
                label(ImVec2(c0.x + Theme::px(3), c0.y + cardH * 0.72f), it.value.c_str(), 8.5f, text, true);
            }
            // a tap picks it; a drag across it changes it (the DATA knob, here)
            ImGui::SetCursorScreenPos(c0);
            ImGui::PushID(1000 + i);
            ImGui::InvisibleButton("card", ImVec2(cardW, cardH));
            if (ImGui::IsItemActivated()) { sw.chooseItem(i); cardAccum = 0.0f; }
            if (ImGui::IsItemActive() && !it.action) {
                cardAccum += ImGui::GetIO().MouseDelta.x;
                const float notch = Theme::px(9.0f);
                while (cardAccum >= notch) { sw.turn(1); cardAccum -= notch; }
                while (cardAccum <= -notch) { sw.turn(-1); cardAccum += notch; }
            }
            ImGui::PopID();
        }
        y += static_cast<float>((n + perRow - 1) / perRow) * (cardH + gap);
    }
    if (d.steps || d.track >= 0) {   // the sixteen steps: bars of their values, or the run's span
        const float gh = b.y - y - Theme::px(14);
        if (gh > Theme::px(8)) {
            const float bw = (w - Theme::px(6)) / 16.0f;
            const float zero = d.stepMin < 0 ? y + gh * 0.5f : y + gh;
            for (int s = 0; s < 16; ++s) {
                const float x0 = a.x + Theme::px(3) + bw * static_cast<float>(s), x1 = x0 + bw - Theme::px(1.5f);
                dl->AddRectFilled(ImVec2(x0, y), ImVec2(x1, y + gh), rgb(44, 46, 52), Theme::px(1));
                if (d.steps) {
                    const float v = static_cast<float>(d.stepValue[static_cast<std::size_t>(s)]);
                    const float span = static_cast<float>(d.stepMax - std::min(0, d.stepMin));
                    const float bar = std::clamp(v, static_cast<float>(d.stepMin), static_cast<float>(d.stepMax)) / std::max(1.0f, span) * gh * (d.stepMin < 0 ? 1.0f : 1.0f);
                    const ImU32 col = s == d.editStep ? rgb(255, 210, 90) : d.stepOn[static_cast<std::size_t>(s)] ? rgb(220, 70, 60) : rgb(110, 60, 60);
                    dl->AddRectFilled(ImVec2(x0, std::min(zero, zero - bar)), ImVec2(x1, std::max(zero, zero - bar)), col, Theme::px(1));
                } else if (d.stepOn[static_cast<std::size_t>(s)]) {
                    dl->AddRectFilled(ImVec2(x0, y + gh * 0.3f), ImVec2(x1, y + gh * 0.7f), rgb(120, 170, 220), Theme::px(1));
                }
                if (s == d.playing) dl->AddRect(ImVec2(x0, y), ImVec2(x1, y + gh), rgb(255, 255, 255, 200), Theme::px(1));
                if (d.steps) {   // a tap picks the step, a drag up or down sets it
                    ImGui::SetCursorScreenPos(ImVec2(x0, y));
                    ImGui::PushID(2000 + s);
                    ImGui::InvisibleButton("bar", ImVec2(bw, gh));
                    if (ImGui::IsItemActivated() && d.track >= 0) {
                        if (sw.detail().editStep < 0) sw.chooseItem(1);
                        sw.pressStep(d.track, s);
                        barAccum = 0.0f;
                    }
                    if (ImGui::IsItemActive()) {
                        barAccum -= ImGui::GetIO().MouseDelta.y;
                        const float notch = Theme::px(3.0f);
                        while (barAccum >= notch) { sw.turn(1); barAccum -= notch; }
                        while (barAccum <= -notch) { sw.turn(-1); barAccum += notch; }
                    }
                    ImGui::PopID();
                }
            }
            if (d.stepMin < 0) dl->AddLine(ImVec2(a.x + Theme::px(3), zero), ImVec2(b.x - Theme::px(3), zero), rgb(150, 150, 160, 120), 1.0f);
            y += gh + Theme::px(2);
        }
    }
    if (!d.hint.empty()) label(ImVec2(a.x + Theme::px(5), b.y - Theme::px(6)), d.hint.c_str(), 7.0f, rgb(150, 155, 165), true);
}

void SchaltwerkView::draw(ImVec2 pos, ImVec2 size)
{
    dl = ImGui::GetWindowDrawList();
    ImGui::PushID("schaltwerk");
    // the panel: brushed aluminium, its screws
    const ImVec2 p0 = pos, p1(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilledMultiColor(p0, p1, rgb(212, 215, 219), rgb(204, 207, 211), rgb(188, 191, 195), rgb(196, 199, 203));
    for (int i = 0; i < 60; ++i) {   // its brushing
        const float yy = p0.y + size.y * static_cast<float>((i * 37) % 60) / 60.0f;
        dl->AddLine(ImVec2(p0.x, yy), ImVec2(p1.x, yy), rgb(255, 255, 255, 14), 1.0f);
    }
    const float m = Theme::px(6);
    const float W = size.x - 2 * m, H = size.y - 2 * m;
    const float bottomH = std::max(Theme::px(104), H * 0.35f);   // room for the display's step bars
    const float rows = 9.0f;                      // eight tracks and the bank row
    const float R = (H - bottomH - Theme::px(8)) / rows;
    const float C = W / 23.4f;                     // pattern block 4, track 2, steps 16, the number
    const ImVec2 bs(C * 0.62f, R * 0.5f);           // a button
    const float gridTop = p0.y + m + Theme::px(6);
    const float patX = p0.x + m + Theme::px(3), trkX = patX + 4.0f * C + Theme::px(6), stepX = trkX + 2.0f * C + Theme::px(4);
    const auto rowY = [&](int r) { return gridTop + R * (static_cast<float>(r) + 0.62f); };

    // --- PATTERN: four to a row beside the tracks ---------------------------------------------
    section(ImVec2(patX - Theme::px(3), gridTop - Theme::px(4)), ImVec2(patX + 4.0f * C, gridTop + R * 8.0f), "Pattern");
    for (int k = 0; k < Schaltwerk::perBank; ++k) {
        const int n = sw.currentBank() * Schaltwerk::perBank + k;
        const ImVec2 c(patX + C * (static_cast<float>(k % 4) + 0.5f), rowY(k / 4));
        const int led = n == sw.currentPattern() ? 1 : (n == sw.pendingPattern() && blink(3.0)) ? 1 : 0;
        ImGui::PushID(300 + k);
        if (button("pat", c, bs, led)) sw.pressPattern(k);
        ImGui::PopID();
        char num[4];
        std::snprintf(num, sizeof num, "%d", k + 1);
        label(ImVec2(c.x - bs.x * 0.5f - Theme::px(1), c.y + bs.y * 0.3f), num, 6.0f, 0, false);
    }
    // --- TRACK: eight rows, ON and SELECT, sixteen steps ----------------------------------------
    section(ImVec2(trkX - Theme::px(3), gridTop - Theme::px(4)), ImVec2(stepX + 16.0f * C + Theme::px(4), gridTop + R * 8.0f), "Track");
    for (int t = 0; t < Schaltwerk::trackCount; ++t) {
        const float y = rowY(t);
        if (t > 0) dl->AddLine(ImVec2(trkX - Theme::px(2), gridTop + R * static_cast<float>(t)), ImVec2(stepX + 16.0f * C + Theme::px(3), gridTop + R * static_cast<float>(t)),
                               rgb(70, 72, 78, 70), 1.0f);
        ImGui::PushID(400 + t);
        if (button("on", ImVec2(trkX + C * 0.5f, y), bs, sw.trackOn(t) ? 1 : 0)) sw.pressOn(t);
        if (button("sel", ImVec2(trkX + C * 1.5f, y), bs, sw.trackSelected(t) ? 1 : 0)) sw.pressSelect(t);
        for (int s = 0; s < Schaltwerk::stepCount; ++s) {
            const float x = stepX + C * (static_cast<float>(s) + 0.5f) + (static_cast<float>(s / 4) - 1.5f) * Theme::px(1.5f);
            int led = sw.stepOn(t, s) ? 1 : 0;
            if (sw.playingStep(t) == s) led = led ? 2 : 1;                      // the running light
            if (sw.stepEditing(t, s)) led = blink(6.0) ? 1 : 0;                 // the step being edited: fast
            else if (sw.recordPosition(t, s)) led = blink(2.0) ? 1 : led;       // record step's place: slow
            ImGui::PushID(s);
            if (button("step", ImVec2(x, y), bs, led)) sw.pressStep(t, s);
            ImGui::PopID();
        }
        ImGui::PopID();
        char num[4];
        std::snprintf(num, sizeof num, "%d", t + 1);
        label(ImVec2(stepX + 16.0f * C + Theme::px(9), y - bs.y * 0.2f), num, 9.0f);
    }
    label(ImVec2(trkX + C * 0.5f, gridTop - Theme::px(1)), "On", 6.5f);
    label(ImVec2(trkX + C * 1.5f, gridTop - Theme::px(1)), "Select", 6.5f);

    // --- the bank row: PATTERN BANK, PATTERN LINK, SONG BANK, SONG NUMBER ------------------------
    {
        const float y = rowY(8) - R * 0.1f;
        const auto at = [&](int s) { return stepX + C * (static_cast<float>(s) + 0.5f) + (static_cast<float>(s / 4) - 1.5f) * Theme::px(1.5f); };
        const float sy0 = gridTop + R * 8.0f + Theme::px(3), sy1 = sy0 + R * 0.95f;
        section(ImVec2(at(0) - C * 0.5f, sy0), ImVec2(at(3) + C * 0.5f, sy1), "Pattern Bank", true);
        section(ImVec2(at(4) - C * 0.5f, sy0), ImVec2(at(5) + C * 0.5f, sy1), "Link", true);
        section(ImVec2(at(6) - C * 0.5f, sy0), ImVec2(at(7) + C * 0.5f, sy1), "Song Bank", true);
        section(ImVec2(at(8) - C * 0.5f, sy0), ImVec2(at(15) + C * 0.5f, sy1), "Song Number", true);
        static constexpr const char* bankNames[4] = {"A", "B", "C", "D"};
        for (int k = 0; k < 4; ++k) {
            ImGui::PushID(500 + k);
            if (button("bank", ImVec2(at(k), y), bs, sw.currentBank() == k ? 1 : 0)) sw.pressBank(k);
            ImGui::PopID();
            label(ImVec2(at(k) + bs.x * 0.75f, y + bs.y * 0.2f), bankNames[k], 6.5f);
        }
        static constexpr const char* linkNames[2] = {"1-2", "1-2-3-4"};
        for (int k = 0; k < 2; ++k) {
            ImGui::PushID(510 + k);
            if (button("link", ImVec2(at(4 + k), y), bs, sw.linkLit(k) ? 1 : 0)) sw.pressLink(k);
            ImGui::PopID();
            label(ImVec2(at(4 + k), y + bs.y * 0.95f), linkNames[k], 5.5f);
        }
        for (int k = 0; k < 2; ++k) {
            ImGui::PushID(520 + k);
            if (button("songbank", ImVec2(at(6 + k), y), bs, sw.songMode() && sw.songBankShown() == k ? 1 : 0)) sw.pressSongBank(k);
            ImGui::PopID();
            label(ImVec2(at(6 + k) + bs.x * 0.75f, y + bs.y * 0.2f), bankNames[k], 6.5f);
        }
        for (int k = 0; k < 8; ++k) {
            ImGui::PushID(530 + k);
            const bool lit = sw.songMode() && sw.currentSong() == sw.songBankShown() * 8 + k;
            if (button("song", ImVec2(at(8 + k), y), bs, lit ? 1 : 0)) sw.pressSong(k);
            ImGui::PopID();
            char num[4];
            std::snprintf(num, sizeof num, "%d", k + 1);
            label(ImVec2(at(8 + k) + bs.x * 0.7f, y + bs.y * 0.2f), num, 6.5f);
        }
    }

    // --- the lower strip: the name and the transport; the display, DATA and the menus ------------
    const float by0 = p1.y - m - bottomH, by1 = p1.y - m;
    {
        const float x0 = patX - Theme::px(3), x1 = trkX + 2.0f * C + Theme::px(30);
        ImFont* font = ImGui::GetFont();
        dl->AddText(font, Theme::px(15), ImVec2(x0 + Theme::px(4), by0 + Theme::px(2)), ink, "DOEPFER");
        dl->AddText(font, Theme::px(20), ImVec2(x0 + Theme::px(4), by0 + Theme::px(17)), ink, "SCHALTWERK");
        dl->AddText(font, Theme::px(20), ImVec2(x0 + Theme::px(4.8f), by0 + Theme::px(17)), ink, "SCHALTWERK");
        label(ImVec2(x0 + Theme::px(4), by0 + Theme::px(43)), "MIDI TRIGGER SEQUENCER", 7.0f, 0, true);
        // the transport: START STOP CONT. TEMPO (two unused) CLIPBOARD OK
        const float ty = by1 - Theme::px(16), tw = (x1 - x0) / 8.0f;
        section(ImVec2(x0, ty - bs.y * 1.6f), ImVec2(x1, by1), "");
        static constexpr const char* names[8] = {"Start", "Stop", "Cont.", "Tempo", "", "", "Clip", "OK"};
        for (int k = 0; k < 8; ++k) {
            const ImVec2 c(x0 + tw * (static_cast<float>(k) + 0.5f), ty - Theme::px(2));
            int led = 0;
            switch (k) {
                case 0: led = sw.running() ? 1 : 0; break;
                case 1: led = sw.stopArmed() ? (blink(3.0) ? 1 : 0) : (!sw.running() ? 1 : 0); break;
                case 3: led = sw.masterTempo() ? 1 : 0; break;
                case 6: led = sw.clipboardFull() && blink(2.0) ? 1 : 0; break;
                case 7: led = sw.okWaiting() && blink(3.0) ? 1 : 0; break;
                default: break;
            }
            ImGui::PushID(600 + k);
            const bool pressed = button("tr", c, ImVec2(std::min(bs.x, tw * 0.62f), bs.y), led);
            ImGui::PopID();
            if (pressed) {
                switch (k) {
                    case 0: sw.pressStart(); break;
                    case 1: sw.pressStop(); break;
                    case 2: sw.pressContinue(); break;
                    case 3: sw.pressTempo(); break;
                    case 6: sw.pressClipboard(); break;
                    case 7: sw.pressOk(); break;
                    default: break;
                }
            }
            label(ImVec2(c.x, c.y + bs.y * 0.95f), names[k], 6.5f);
        }
        // the display, DATA, the sixteen menu buttons
        const float menuW = 8.0f * C * 1.12f;
        const float rx1 = p1.x - m - Theme::px(3), mx0 = rx1 - menuW;
        const float encR = std::min(bottomH * 0.3f, Theme::px(26));
        const float encX = mx0 - encR - Theme::px(8);
        const float dx0 = x1 + Theme::px(8), dx1 = encX - encR - Theme::px(8);
        section(ImVec2(dx0 - Theme::px(4), by0 - Theme::px(1)), ImVec2(rx1 + Theme::px(2), by1), "");
        drawDisplay(ImVec2(dx0, by0 + Theme::px(4)), ImVec2(dx1, by1 - Theme::px(4)));
        drawEncoder(ImVec2(encX, by0 + bottomH * 0.42f), encR);
        const float mw = menuW / 8.0f;
        for (int k = 0; k < 16; ++k) {
            const int row = k / 8, col = k % 8;
            const ImVec2 c(mx0 + mw * (static_cast<float>(col) + 0.5f), by0 + bottomH * (row == 0 ? 0.37f : 0.66f));
            const ImVec2 s(std::min(bs.x * 1.1f, mw * 0.7f), bs.y * 1.05f);
            ImGui::PushID(700 + k);
            const bool lit = sw.menu() == k + 1;
            if (button("menu", c, s, -1, false)) sw.pressMenu(k + 1);
            ImGui::PopID();
            if (lit) dl->AddRect(ImVec2(c.x - s.x * 0.5f - Theme::px(1.5f), c.y - s.y * 0.5f - Theme::px(1.5f)), ImVec2(c.x + s.x * 0.5f + Theme::px(1.5f), c.y + s.y * 0.5f + Theme::px(1.5f)),
                             rgb(230, 170, 60), Theme::px(2), Theme::px(1.5f));   // which menu is open: not on the panel, but the display tells too
            const char* name = Schaltwerk::menuLabel(k + 1);
            if (*name) label(ImVec2(c.x, row == 0 ? c.y - s.y * 0.95f : c.y + s.y * 0.95f), name, 6.0f);
        }
    }
    // the rack screws at the corners
    for (const ImVec2 sc : {ImVec2(p0.x + m * 0.5f, p0.y + m * 0.5f), ImVec2(p1.x - m * 0.5f, p0.y + m * 0.5f), ImVec2(p0.x + m * 0.5f, p1.y - m * 0.5f), ImVec2(p1.x - m * 0.5f, p1.y - m * 0.5f)})
        screw(sc, Theme::px(2.5f));
    ImGui::PopID();
}
