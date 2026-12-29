#include "SchaltwerkView.hpp"

#include "NOTES/NoteRecorder.hpp"
#include "NOTES/RecordStrip.hpp"
#include "Schaltwerk.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

/// @file SchaltwerkView.cpp
/// @brief The Schaltwerk's front panel drawn.

namespace {
ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
const ImU32 ink = IM_COL32(30, 32, 36, 255);          // the panel's black print
const ImU32 capInk = IM_COL32(235, 235, 238, 255);    // the names printed on the caps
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
    const float fs = Theme::px(10.5f);
    const ImVec2 t = font->CalcTextSizeA(fs, 1e9f, 0.0f, title);
    const float y = titleBelow ? b.y : a.y;
    const float x = (a.x + b.x - t.x) * 0.5f;
    dl->AddRectFilled(ImVec2(x - Theme::px(3), y - t.y * 0.5f), ImVec2(x + t.x + Theme::px(3), y + t.y * 0.5f), rgb(204, 207, 211));
    dl->AddText(font, fs, ImVec2(x, y - t.y * 0.5f), ink, title);
}

bool SchaltwerkView::button(const char* id, ImVec2 c, ImVec2 s, int led, bool playing, const char* capText)
{
    ImGui::SetCursorScreenPos(ImVec2(c.x - s.x * 0.5f, c.y - s.y * 0.5f));
    const bool pressed = ImGui::InvisibleButton(id, s);
    const bool down = ImGui::IsItemActive();
    // the cap lights up itself: red when on, a dim red half way, black when off; pushed in while held
    const ImVec2 a(c.x - s.x * 0.5f, c.y - s.y * 0.5f), b(c.x + s.x * 0.5f, c.y + s.y * 0.5f);
    dl->AddRectFilled(ImVec2(a.x + Theme::px(1), a.y + Theme::px(1.5f)), ImVec2(b.x + Theme::px(1), b.y + Theme::px(1.5f)), rgb(0, 0, 0, 70), Theme::px(2));
    ImU32 face = down ? rgb(8, 8, 9) : rgb(24, 24, 27);
    if (led == 1) face = down ? rgb(170, 20, 20) : rgb(225, 38, 34);
    else if (led == 2) face = down ? rgb(90, 18, 18) : rgb(120, 30, 30);
    if (led == 1) dl->AddRectFilled(ImVec2(a.x - Theme::px(2), a.y - Theme::px(2)), ImVec2(b.x + Theme::px(2), b.y + Theme::px(2)), rgb(255, 60, 50, 55), Theme::px(4));   // its glow
    dl->AddRectFilled(a, b, face, Theme::px(2));
    if (!down) dl->AddLine(ImVec2(a.x + Theme::px(2), a.y + Theme::px(1)), ImVec2(b.x - Theme::px(2), a.y + Theme::px(1)),
                           led == 1 ? rgb(255, 150, 140) : rgb(90, 90, 96), std::max(1.0f, Theme::px(0.8f)));
    if (playing) {   // the step the track is on: framed bright, so the run can be followed
        dl->AddRect(ImVec2(a.x - Theme::px(2), a.y - Theme::px(2)), ImVec2(b.x + Theme::px(2), b.y + Theme::px(2)), rgb(255, 255, 255), Theme::px(3), Theme::px(2.2f));
        dl->AddRectFilled(ImVec2(a.x + Theme::px(2), b.y - Theme::px(3)), ImVec2(b.x - Theme::px(2), b.y - Theme::px(1)), rgb(255, 255, 255, 220), Theme::px(1));
    }
    if (capText && *capText) {   // its name on it, as large as the cap allows
        ImFont* font = ImGui::GetFont();
        float fs = std::min(Theme::px(11.0f), s.y * 0.78f);
        ImVec2 t = font->CalcTextSizeA(fs, 1e9f, 0.0f, capText);
        if (t.x > s.x - Theme::px(3)) {
            fs *= (s.x - Theme::px(3)) / t.x;
            t = font->CalcTextSizeA(fs, 1e9f, 0.0f, capText);
        }
        dl->AddText(font, fs, ImVec2(c.x - t.x * 0.5f, c.y - t.y * 0.5f), led == 1 ? rgb(255, 255, 255) : capInk, capText);
    }
    return pressed;
}

void SchaltwerkView::drawStatus(ImVec2 a, ImVec2 b)
{
    // what is going on, where the panel had only its name: the pattern (and the one waiting),
    // the song and its step, the tempo, running or stopped
    dl->AddRectFilled(a, b, rgb(32, 34, 38), Theme::px(3));
    const float h = b.y - a.y, x = a.x + Theme::px(6);
    const auto patternName = [](int n) {
        char t[8];
        std::snprintf(t, sizeof t, "%c%02d", 'A' + n / Schaltwerk::perBank, n % Schaltwerk::perBank + 1);
        return std::string(t);
    };
    std::string line1 = "PATTERN " + patternName(sw.currentPattern());
    if (sw.pendingPattern() >= 0) line1 += "  >  " + patternName(sw.pendingPattern());
    label(ImVec2(x, a.y + h * 0.22f), line1.c_str(), 12.0f, rgb(255, 210, 110), true);
    char line2[64];
    if (sw.songMode())
        std::snprintf(line2, sizeof line2, "SONG %d   STEP %d / %d   x%d", sw.currentSong() + 1, std::max(1, sw.songStepPlaying()), sw.songLength(), sw.repeatsToGo());
    else
        std::snprintf(line2, sizeof line2, "NO SONG (pattern mode)");
    label(ImVec2(x, a.y + h * 0.5f), line2, 10.5f, rgb(220, 222, 228), true);
    char line3[64];
    std::snprintf(line3, sizeof line3, "%d BPM%s   %s", sw.tempo(), sw.masterTempo() ? " (MASTER)" : "", sw.running() ? "RUNNING" : "STOPPED");
    label(ImVec2(x, a.y + h * 0.78f), line3, 10.5f, sw.running() ? rgb(140, 230, 140) : rgb(200, 150, 150), true);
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
    label(ImVec2(c.x, c.y + r + Theme::px(8)), "Data", 11.0f);
}

void SchaltwerkView::drawDisplay(ImVec2 a, ImVec2 b)
{
    const float w = b.x - a.x;
    ImFont* font = ImGui::GetFont();
    // the green 2 x 16 display, as the panel has it: its characters at a display's pitch
    const float fs = Theme::px(13.0f);
    const float pitch = font->CalcTextSizeA(fs, 1e9f, 0.0f, "M").x * 0.95f;
    const float lcdW = std::min(w, pitch * 16.0f + Theme::px(12)), lcdH = fs * 2.3f + Theme::px(6);
    const ImVec2 la(a.x + (w - lcdW) * 0.5f, a.y), lb(la.x + lcdW, a.y + lcdH);
    dl->AddRectFilled(ImVec2(la.x - Theme::px(3), la.y - Theme::px(3)), ImVec2(lb.x + Theme::px(3), lb.y + Theme::px(3)), rgb(20, 22, 20), Theme::px(2));
    dl->AddRectFilled(la, lb, rgb(150, 200, 40), Theme::px(1));
    const float cw = (lcdW - Theme::px(12)) / 16.0f;
    for (int line = 0; line < 2; ++line) {
        const std::string text = sw.lcdLine(line);
        for (int k = 0; k < 16 && k < static_cast<int>(text.size()); ++k) {
            const char ch[2] = {text[static_cast<std::size_t>(k)], 0};
            const ImVec2 cs = font->CalcTextSizeA(fs, 1e9f, 0.0f, ch);
            const float x = la.x + Theme::px(6) + cw * (static_cast<float>(k) + 0.5f) - cs.x * 0.5f;
            const float y = la.y + Theme::px(3) + fs * 1.15f * (static_cast<float>(line) + 0.5f) - cs.y * 0.5f;
            dl->AddText(font, fs, ImVec2(x, y), rgb(20, 40, 10), ch);
        }
    }
    // and the menu set out clearly beneath it
    const Schaltwerk::Detail d = sw.detail();
    const float top = lb.y + Theme::px(5);
    dl->AddRectFilled(ImVec2(a.x, top), b, rgb(32, 34, 38), Theme::px(3));
    label(ImVec2(a.x + Theme::px(5), top + Theme::px(7)), d.title.c_str(), 10.0f, rgb(230, 200, 120), true);
    float y = top + Theme::px(15);
    const int n = static_cast<int>(d.items.size());
    const float hintH = d.hint.empty() ? 0.0f : Theme::px(12);
    if (n > 0) {
        const int perRow = n <= 3 ? n : (n <= 4 ? 2 : 3);
        const float gap = Theme::px(3);
        const float cardW = (w - Theme::px(6) - gap * static_cast<float>(perRow - 1)) / static_cast<float>(perRow);
        const int cardRows = (n + perRow - 1) / perRow;
        const float room = b.y - y - hintH - (d.steps ? Theme::px(26) : 0.0f);
        const float cardH = std::min(Theme::px(26), (room - gap * static_cast<float>(cardRows - 1)) / static_cast<float>(cardRows));
        for (int i = 0; i < n; ++i) {
            const auto& it = d.items[static_cast<std::size_t>(i)];
            const int row = i / perRow, col = i % perRow;
            const ImVec2 c0(a.x + Theme::px(3) + static_cast<float>(col) * (cardW + gap), y + static_cast<float>(row) * (cardH + gap));
            const ImVec2 c1(c0.x + cardW, c0.y + cardH);
            dl->AddRectFilled(c0, c1, it.current ? rgb(230, 190, 90) : rgb(58, 60, 66), Theme::px(3));
            const ImU32 text = it.current ? rgb(20, 20, 22) : rgb(230, 230, 235);
            if (it.value.empty()) label(ImVec2((c0.x + c1.x) * 0.5f, (c0.y + c1.y) * 0.5f), it.label.c_str(), 10.5f, text);
            else if (cardH < Theme::px(20)) {   // short: the name and the value on one line
                label(ImVec2(c0.x + Theme::px(4), (c0.y + c1.y) * 0.5f), (it.label + "  " + it.value).c_str(), 10.0f, text, true);
            } else {
                label(ImVec2(c0.x + Theme::px(4), c0.y + cardH * 0.28f), it.label.c_str(), 8.5f, it.current ? rgb(70, 55, 20) : rgb(170, 172, 180), true);
                label(ImVec2(c0.x + Theme::px(4), c0.y + cardH * 0.7f), it.value.c_str(), 11.0f, text, true);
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
        y += static_cast<float>(cardRows) * (cardH + gap);
    }
    if (d.steps || d.track >= 0) {   // the sixteen steps: bars of their values, or the run's span
        const float gh = b.y - y - hintH - Theme::px(2);
        if (gh > Theme::px(8)) {
            const float bw = (w - Theme::px(6)) / 16.0f;
            const float zero = d.stepMin < 0 ? y + gh * 0.5f : y + gh;
            for (int s = 0; s < 16; ++s) {
                const float x0 = a.x + Theme::px(3) + bw * static_cast<float>(s), x1 = x0 + bw - Theme::px(1.5f);
                dl->AddRectFilled(ImVec2(x0, y), ImVec2(x1, y + gh), rgb(44, 46, 52), Theme::px(1));
                if (d.steps) {
                    const float v = std::clamp(static_cast<float>(d.stepValue[static_cast<std::size_t>(s)]), static_cast<float>(d.stepMin), static_cast<float>(d.stepMax));
                    const float span = static_cast<float>(d.stepMax - std::min(0, d.stepMin));
                    const float bar = std::max(Theme::px(1.5f), std::fabs(v) / std::max(1.0f, span) * gh) * (v < 0 ? -1.0f : 1.0f);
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
        }
    }
    if (!d.hint.empty()) label(ImVec2(a.x + Theme::px(5), b.y - Theme::px(6)), d.hint.c_str(), 9.0f, rgb(160, 165, 175), true);
}

void SchaltwerkView::draw(ImVec2 pos, ImVec2 size)
{
    dl = ImGui::GetWindowDrawList();
    ImGui::PushID("schaltwerk");
    ImGui::PushClipRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), true);   // nothing over the tabs
    // the panel: brushed aluminium, its screws
    const ImVec2 p0 = pos, p1(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilledMultiColor(p0, p1, rgb(212, 215, 219), rgb(204, 207, 211), rgb(188, 191, 195), rgb(196, 199, 203));
    for (int i = 0; i < 60; ++i) {   // its brushing
        const float yy = p0.y + size.y * static_cast<float>((i * 37) % 60) / 60.0f;
        dl->AddLine(ImVec2(p0.x, yy), ImVec2(p1.x, yy), rgb(255, 255, 255, 14), 1.0f);
    }
    const float m = Theme::px(6);
    const float W = size.x - 2 * m, H = size.y - 2 * m;
    const float bottomH = std::max(Theme::px(124), H * 0.40f);
    const float R = (H - bottomH - Theme::px(10)) / 9.0f;   // eight tracks and the bank row
    const float C = W / 23.4f;                               // pattern block 4, track 2, steps 16, the number
    const ImVec2 bs(C * 0.78f, R * 0.8f);                     // a step button: lit itself, so it can take the row
    const float gridTop = p0.y + m + Theme::px(8);
    const float patX = p0.x + m + Theme::px(3), trkX = patX + 4.0f * C + Theme::px(6), stepX = trkX + 2.0f * C + Theme::px(4);
    const auto rowY = [&](int r) { return gridTop + R * (static_cast<float>(r) + 0.5f); };
    char num[8];

    // --- PATTERN: four to a row beside the tracks, their numbers on the caps ---------------------
    section(ImVec2(patX - Theme::px(3), gridTop - Theme::px(5)), ImVec2(patX + 4.0f * C, gridTop + R * 8.0f), "Pattern");
    for (int k = 0; k < Schaltwerk::perBank; ++k) {
        const int n = sw.currentBank() * Schaltwerk::perBank + k;
        const ImVec2 c(patX + C * (static_cast<float>(k % 4) + 0.5f), rowY(k / 4));
        const int led = n == sw.currentPattern() ? 1 : (n == sw.pendingPattern() && blink(3.0)) ? 1 : 0;
        std::snprintf(num, sizeof num, "%d", k + 1);
        ImGui::PushID(300 + k);
        if (button("pat", c, bs, led, false, num)) sw.pressPattern(k);
        ImGui::PopID();
    }
    // --- TRACK: eight rows, ON and SELECT, sixteen steps ----------------------------------------
    section(ImVec2(trkX - Theme::px(3), gridTop - Theme::px(5)), ImVec2(stepX + 16.0f * C + Theme::px(4), gridTop + R * 8.0f), "Track");
    for (int t = 0; t < Schaltwerk::trackCount; ++t) {
        const float y = rowY(t);
        if (t > 0) dl->AddLine(ImVec2(trkX - Theme::px(2), gridTop + R * static_cast<float>(t)), ImVec2(stepX + 16.0f * C + Theme::px(3), gridTop + R * static_cast<float>(t)),
                               rgb(70, 72, 78, 70), 1.0f);
        ImGui::PushID(400 + t);
        if (button("on", ImVec2(trkX + C * 0.5f, y), bs, sw.trackOn(t) ? 1 : 0, false, "On")) sw.pressOn(t);
        if (button("sel", ImVec2(trkX + C * 1.5f, y), bs, sw.trackSelected(t) ? 1 : 0, false, "Sel")) sw.pressSelect(t);
        // the run: the steps it plays between, shaded behind them, and how far along it is
        const auto& tr = sw.editView().track[static_cast<std::size_t>(t)];
        {
            const auto colX = [&](int s) { return stepX + C * (static_cast<float>(s) + 0.5f) + (static_cast<float>(s / 4) - 1.5f) * Theme::px(1.5f); };
            const float x0 = colX(tr.start - 1) - C * 0.48f, x1 = colX(tr.end - 1) + C * 0.48f;
            dl->AddRectFilled(ImVec2(x0, y - R * 0.48f), ImVec2(x1, y + R * 0.48f), rgb(255, 255, 255, 38), Theme::px(2));
            const int now = sw.playingStep(t);
            if (now >= 0) {   // a bar under the row up to the step it is on
                const float px1 = colX(now) + C * 0.4f;
                dl->AddRectFilled(ImVec2(x0, y + R * 0.43f), ImVec2(px1, y + R * 0.5f), rgb(255, 255, 255, 170), Theme::px(1));
            }
        }
        for (int s = 0; s < Schaltwerk::stepCount; ++s) {
            const float x = stepX + C * (static_cast<float>(s) + 0.5f) + (static_cast<float>(s / 4) - 1.5f) * Theme::px(1.5f);
            int led = sw.stepOn(t, s) ? 1 : 0;
            if (sw.stepEditing(t, s)) led = blink(6.0) ? 1 : 2;                 // the step being edited: fast
            else if (sw.recordPosition(t, s)) led = blink(2.0) ? 2 : led;       // record step's place: slow
            ImGui::PushID(s);
            if (button("step", ImVec2(x, y), bs, led, sw.playingStep(t) == s)) sw.pressStep(t, s);
            const rec::Recorder& r = rec::Recorder::get();
            if (r.cursor("schaltwerk." + std::to_string(number)) == s && (t == r.lane() || (r.duo() && t == r.lane() + 1)))   // recorded: where it goes next
                widgets::recordCursor(ImVec2(x - C * 0.48f, y - R * 0.46f), ImVec2(x + C * 0.48f, y + R * 0.46f));
            ImGui::PopID();
        }
        ImGui::PopID();
        std::snprintf(num, sizeof num, "%d", t + 1);
        label(ImVec2(stepX + 16.0f * C + Theme::px(10), y - bs.y * 0.15f), num, 12.0f);
    }
    for (int s = 0; s < Schaltwerk::stepCount; s += 4) {   // the steps' numbers, once, along the top
        std::snprintf(num, sizeof num, "%d", s + 1);
        label(ImVec2(stepX + C * (static_cast<float>(s) + 0.5f) + (static_cast<float>(s / 4) - 1.5f) * Theme::px(1.5f), gridTop - Theme::px(1)), num, 9.0f);
    }

    // --- the bank row: PATTERN BANK, LINK, SONG BANK, SONG NUMBER ---------------------------------
    {
        const float y = rowY(8) - R * 0.05f;
        const auto at = [&](int s) { return stepX + C * (static_cast<float>(s) + 0.5f) + (static_cast<float>(s / 4) - 1.5f) * Theme::px(1.5f); };
        const float sy0 = gridTop + R * 8.0f + Theme::px(2), sy1 = sy0 + R * 0.98f;
        section(ImVec2(at(0) - C * 0.5f, sy0), ImVec2(at(3) + C * 0.5f, sy1), "");
        section(ImVec2(at(4) - C * 0.5f, sy0), ImVec2(at(5) + C * 0.5f, sy1), "");
        section(ImVec2(at(6) - C * 0.5f, sy0), ImVec2(at(7) + C * 0.5f, sy1), "");
        section(ImVec2(at(8) - C * 0.5f, sy0), ImVec2(at(15) + C * 0.5f, sy1), "");
        // the sections' names to the left of the row, where there is room for them
        label(ImVec2(trkX + C, y - bs.y * 0.1f), "Bank / Link / Song", 9.5f);
        static constexpr const char* bankNames[4] = {"A", "B", "C", "D"};
        for (int k = 0; k < 4; ++k) {
            ImGui::PushID(500 + k);
            if (button("bank", ImVec2(at(k), y), bs, sw.currentBank() == k ? 1 : 0, false, bankNames[k])) sw.pressBank(k);
            ImGui::PopID();
        }
        static constexpr const char* linkNames[2] = {"1-2", "1-4"};
        for (int k = 0; k < 2; ++k) {
            ImGui::PushID(510 + k);
            if (button("link", ImVec2(at(4 + k), y), bs, sw.linkLit(k) ? 1 : 0, false, linkNames[k])) sw.pressLink(k);
            ImGui::PopID();
        }
        static constexpr const char* songBanks[2] = {"SA", "SB"};
        for (int k = 0; k < 2; ++k) {
            ImGui::PushID(520 + k);
            if (button("songbank", ImVec2(at(6 + k), y), bs, sw.songMode() && sw.songBankShown() == k ? 1 : 0, false, songBanks[k])) sw.pressSongBank(k);
            ImGui::PopID();
        }
        for (int k = 0; k < 8; ++k) {
            ImGui::PushID(530 + k);
            const bool lit = sw.songMode() && sw.currentSong() == sw.songBankShown() * 8 + k;
            std::snprintf(num, sizeof num, "S%d", k + 1);
            if (button("song", ImVec2(at(8 + k), y), bs, lit ? 1 : 0, false, num)) sw.pressSong(k);
            ImGui::PopID();
        }
    }

    // --- the lower strip: the name and the transport; the display, DATA and the menus ------------
    const float by0 = p1.y - m - bottomH, by1 = p1.y - m;
    {
        // left: the name, then START STOP CONT. / TEMPO CLIPBOARD OK, their names on the caps
        const float x0 = patX - Theme::px(3), x1 = trkX + 2.0f * C + Theme::px(34);
        drawStatus(ImVec2(x0, by0 + Theme::px(2)), ImVec2(x1, by0 + Theme::px(46)));
        const float ty0 = by0 + Theme::px(50), tby1 = by1 - Theme::px(11);
        const float tw = (x1 - x0) / 3.0f, th = (tby1 - ty0) / 2.0f;
        const ImVec2 ts(tw * 0.9f, th * 0.82f);
        label(ImVec2(x0 + Theme::px(2), by1 - Theme::px(5)), "DOEPFER SCHALTWERK  -  MIDI TRIGGER SEQUENCER", 8.5f, rgb(70, 72, 78), true);
        static constexpr const char* names[6] = {"Start", "Stop", "Cont.", "Tempo", "Clipboard", "OK"};
        for (int k = 0; k < 6; ++k) {
            const ImVec2 c(x0 + tw * (static_cast<float>(k % 3) + 0.5f), ty0 + th * (static_cast<float>(k / 3) + 0.5f));
            int led = 0;
            switch (k) {
                case 0: led = sw.running() ? 1 : 0; break;
                case 1: led = sw.stopArmed() ? (blink(3.0) ? 1 : 0) : (!sw.running() ? 1 : 0); break;
                case 3: led = sw.masterTempo() ? 1 : 0; break;
                case 4: led = sw.clipboardFull() && blink(2.0) ? 1 : 0; break;
                case 5: led = sw.okWaiting() && blink(3.0) ? 1 : 0; break;
                default: led = 0; break;
            }
            ImGui::PushID(600 + k);
            const bool pressed = button("tr", c, ts, k == 2 ? -1 : led, false, names[k]);
            ImGui::PopID();
            if (pressed) {
                switch (k) {
                    case 0: sw.pressStart(); break;
                    case 1: sw.pressStop(); break;
                    case 2: sw.pressContinue(); break;
                    case 3: sw.pressTempo(); break;
                    case 4: sw.pressClipboard(); break;
                    default: sw.pressOk(); break;
                }
            }
        }
        // right: the sixteen menu buttons, four rows of four in the panel's order, named on the caps
        const float menuW = std::min(Theme::px(270), W * 0.34f);
        const float rx1 = p1.x - m - Theme::px(3), mx0 = rx1 - menuW;
        const float mw = menuW / 4.0f, mh = (by1 - by0 - Theme::px(4)) / 4.0f;
        section(ImVec2(mx0 - Theme::px(3), by0), ImVec2(rx1 + Theme::px(2), by1), "");
        static constexpr const char* capNames[16] = {"Dec -1/<", "Inc +1/>", "Chn Event", "Note", "Veloc.", "Timing", "Run Mode", "Effects",
                                                     "Edit Mode", "", "Track Tools", "Patt. Tools", "Song Tools", "Song Sequ.", "Remote", "Sync"};
        for (int k = 0; k < 16; ++k) {
            const ImVec2 c(mx0 + mw * (static_cast<float>(k % 4) + 0.5f), by0 + Theme::px(2) + mh * (static_cast<float>(k / 4) + 0.5f));
            const ImVec2 s(mw * 0.92f, mh * 0.78f);
            ImGui::PushID(700 + k);
            if (button("menu", c, s, -1, false, capNames[k])) sw.pressMenu(k + 1);
            ImGui::PopID();
            if (sw.menu() == k + 1)   // the menu that is open (the display says so too)
                dl->AddRect(ImVec2(c.x - s.x * 0.5f - Theme::px(1.5f), c.y - s.y * 0.5f - Theme::px(1.5f)), ImVec2(c.x + s.x * 0.5f + Theme::px(1.5f), c.y + s.y * 0.5f + Theme::px(1.5f)),
                            rgb(230, 170, 60), Theme::px(2), Theme::px(2));
        }
        // between them: the display, DATA
        const float encR = std::min(bottomH * 0.3f, Theme::px(30));
        const float encX = mx0 - encR - Theme::px(10);
        const float dx0 = x1 + Theme::px(8), dx1 = encX - encR - Theme::px(10);
        drawDisplay(ImVec2(dx0, by0 + Theme::px(4)), ImVec2(dx1, by1 - Theme::px(2)));
        drawEncoder(ImVec2(encX, by0 + bottomH * 0.42f), encR);
    }
    // the rack screws at the corners
    for (const ImVec2 sc : {ImVec2(p0.x + m * 0.5f, p0.y + m * 0.5f), ImVec2(p1.x - m * 0.5f, p0.y + m * 0.5f), ImVec2(p0.x + m * 0.5f, p1.y - m * 0.5f), ImVec2(p1.x - m * 0.5f, p1.y - m * 0.5f)})
        screw(sc, Theme::px(2.5f));
    ImGui::PopClipRect();
    ImGui::PopID();
}
