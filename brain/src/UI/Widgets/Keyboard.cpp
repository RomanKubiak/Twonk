#include "Keyboard.hpp"

#include "UI/Theme.hpp"
#include "Common.hpp"
#include "Text.hpp"
#include "Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

/// @file Keyboard.cpp
/// @brief The keyboard on screen.

namespace widgets {

bool keyboardNoteNames = false;

namespace {

constexpr bool blackKey[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

const ImU32 bed = IM_COL32(20, 20, 26, 255);
const ImU32 white = IM_COL32(246, 246, 240, 255), whiteLit = IM_COL32(200, 210, 240, 255);
const ImU32 black = IM_COL32(16, 16, 18, 255), blackLit = IM_COL32(70, 80, 120, 255);

bool isBlack(int n) { return blackKey[((n % 12) + 12) % 12]; }

}  // namespace

KeyboardResult keyboard(const char* id, ImVec2 pos, ImVec2 size, Keyboard& kb, const std::bitset<128>& lit)
{
    KeyboardResult out;
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::PushID(id);
    const float r = Theme::px(6.0f), inset = Theme::px(4.0f);
    d->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), bed, r);

    std::vector<int> whites;
    for (int n = std::clamp(kb.low, 0, 127); n <= std::clamp(kb.high, 0, 127); ++n)
        if (!isBlack(n)) whites.push_back(n);
    if (whites.empty()) {
        ImGui::PopID();
        return out;
    }
    const int total = static_cast<int>(whites.size());
    const float minWhite = std::max(Theme::px(30.0f), 36.0f);   // a finger's width, on a small screen too
    float x0 = pos.x + inset, x1 = pos.x + size.x - inset;
    const int wanted = std::clamp(kb.whites, 3, total);
    int fit = std::min(wanted, std::max(3, static_cast<int>((x1 - x0) / minWhite)));
    // the first white key shown: C<octave>, kept inside the range (the last octave ends at the top)
    const auto startOf = [&](int octave) {
        const int c = (octave + 1) * 12;
        return static_cast<int>(std::lower_bound(whites.begin(), whites.end(), c) - whites.begin());
    };
    int start = 0;
    if (fit < total) {   // < > at the ends
        const float arrowW = std::max(Theme::px(40.0f), 40.0f), gap = Theme::px(4.0f);
        x0 += arrowW + gap;
        x1 -= arrowW + gap;
        fit = std::min(wanted, std::max(3, static_cast<int>((x1 - x0) / minWhite)));
        const int last = total - fit;
        const int lowest = whites.front() / 12 - 1;
        int highest = lowest;
        while (startOf(highest) < last && highest < 10) ++highest;
        kb.octave = std::clamp(kb.octave, lowest, highest);
        const auto arrow = [&](const char* aid, float ax, const char* label, int step) {
            const ImVec2 a(ax, pos.y + inset), b(ax + arrowW, pos.y + size.y - inset);
            ImGui::SetCursorScreenPos(a);
            const bool can = step < 0 ? kb.octave > lowest : kb.octave < highest;
            if (ImGui::InvisibleButton(aid, ImVec2(b.x - a.x, b.y - a.y)) && can) kb.octave += step;
            const bool down = ImGui::IsItemActive() && can;
            d->AddRectFilled(a, b, down ? IM_COL32(70, 80, 120, 255) : IM_COL32(44, 44, 52, 255), Theme::px(4.0f));
            widgets::textCentered(a, b, label, Theme::px(22.0f), can ? IM_COL32(242, 244, 255, 255) : IM_COL32(90, 90, 100, 255));
        };
        if (kb.follow >= 0 && kb.pointer < 0) {   // a controller's: as few octaves along as bring it in
            const auto at = [&](int n) { return static_cast<int>(std::lower_bound(whites.begin(), whites.end(), n) - whites.begin()); };
            const int side = isBlack(kb.follow) ? 1 : 0;   // a black key shows between its two white ones
            const int low = at(kb.follow - side), high = std::min(at(kb.follow + side), total - 1);
            while (kb.octave > lowest && low < std::min(startOf(kb.octave), last)) --kb.octave;
            while (kb.octave < highest && high >= std::min(startOf(kb.octave), last) + fit) ++kb.octave;
        }
        arrow("down", pos.x + inset, "<", -1);
        arrow("up", pos.x + size.x - inset - arrowW, ">", 1);
        kb.octave = std::clamp(kb.octave, lowest, highest);
        start = std::min(startOf(kb.octave), last);
    }
    const float top = pos.y + inset, keyH = size.y - 2.0f * inset;
    const float ww = (x1 - x0) / static_cast<float>(fit), blackH = keyH * 0.62f;
    const auto whiteAt = [&](int i) { return whites[static_cast<std::size_t>(start + i)]; };
    // a black key sits between two white keys shown, both in the range
    const auto blackAfter = [&](int i) { return i < fit - 1 && whiteAt(i + 1) - whiteAt(i) == 2; };

    ImGui::SetCursorScreenPos(ImVec2(x0, top));
    const bool released = ImGui::InvisibleButton("keys", ImVec2(x1 - x0, keyH));
    const auto keyAt = [&](ImVec2 m) {   // a black key first: it sits on top
        const int i = std::clamp(static_cast<int>((m.x - x0) / ww), 0, fit - 1);
        int note = whiteAt(i);
        if (m.y < top + blackH) {
            const float within = (m.x - x0) / ww - static_cast<float>(i);
            if (within > 0.68f && blackAfter(i)) note += 1;
            else if (within < 0.32f && i > 0 && blackAfter(i - 1)) note -= 1;
        }
        return std::clamp(note, 0, 127);
    };
    int pointer = -1;
    if (ImGui::IsItemActive()) pointer = keyAt(ImGui::GetIO().MousePos);
    if (ImGui::IsItemActivated()) kb.fingerLast = false;
    const touch::Finger* const lone = kb.chord ? nullptr : touch::drag();   // before the next line: one just lifted is still told of
    const bool fingerTapped = lone && lone->lifted;
    const int tappedKey = fingerTapped ? keyAt(lone->pos) : -1;
    const std::vector<const touch::Finger*> fingers = touch::dragAll();
    if (kb.chord) {
        for (const touch::Finger* f : fingers) out.held.set(static_cast<std::size_t>(keyAt(f->pos)));
    } else if (!fingers.empty()) {   // one note: the last finger down has it, and let go the one before
        if (fingers.back()->fresh) kb.fingerLast = true;
        if (kb.fingerLast || pointer < 0) pointer = keyAt(fingers.back()->pos);
    }
    if (pointer >= 0) out.held.set(static_cast<std::size_t>(pointer));
    if (pointer >= 0 && pointer != kb.pointer) out.pressed = pointer;
    if (pointer >= 0 && kb.pointer < 0) out.down = pointer;
    if (released && isTap()) out.tapped = keyAt(ImGui::GetIO().MousePos);
    else if (fingerTapped) out.tapped = tappedKey;
    kb.pointer = pointer;
    ImGui::PopID();

    const bool allNames = keyboardNoteNames;
    char label[8];
    for (int i = 0; i < fit; ++i) {
        const int n = whiteAt(i);
        const bool on = lit.test(static_cast<std::size_t>(n)) || out.held.test(static_cast<std::size_t>(n));
        const ImVec2 a(x0 + static_cast<float>(i) * ww + 1.0f, top), b(x0 + static_cast<float>(i + 1) * ww - 1.0f, top + keyH);
        d->AddRectFilled(a, b, on ? whiteLit : white, Theme::px(3.0f), ImDrawFlags_RoundCornersBottom);
        if (allNames || n % 12 == 0) {
            std::snprintf(label, sizeof label, "%s%d", names[n % 12], n / 12 - 1);
            const float fs = std::min(Theme::px(13.0f), ww * 0.42f);
            widgets::textCentered(ImVec2(a.x, b.y - fs * 1.7f), b, label, fs, n % 12 == 0 ? IM_COL32(60, 60, 66, 255) : IM_COL32(110, 110, 118, 255));
        }
    }
    for (int i = 0; i < fit; ++i) {
        if (!blackAfter(i)) continue;
        const int n = whiteAt(i) + 1;
        const bool on = lit.test(static_cast<std::size_t>(n)) || out.held.test(static_cast<std::size_t>(n));
        const float cx = x0 + static_cast<float>(i + 1) * ww;
        const ImVec2 a(cx - ww * 0.32f, top), b(cx + ww * 0.32f, top + blackH);
        d->AddRectFilled(a, b, on ? blackLit : black, Theme::px(2.0f), ImDrawFlags_RoundCornersBottom);
        if (allNames) {
            const float fs = std::min(Theme::px(11.0f), ww * 0.3f);
            widgets::textCentered(ImVec2(a.x, b.y - fs * 1.6f), b, names[n % 12], fs, IM_COL32(170, 170, 184, 255));
        }
    }
    return out;
}

bool wheel(const char* id, ImVec2 pos, ImVec2 size, float& v, bool spring, const char* label, ImU32 labelColour)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float labelH = Theme::px(18.0f), s = Theme::px(1.0f);
    const ImVec2 w0 = pos, w1(pos.x + size.x, pos.y + size.y - labelH);
    d->AddRectFilled(w0, w1, bed, 6.0f * s);
    ImGui::SetCursorScreenPos(w0);
    ImGui::InvisibleButton(id, ImVec2(w1.x - w0.x, w1.y - w0.y));
    bool moved = false;
    const touch::Finger* finger = touch::drag();   // a second finger, as well as the first
    if (ImGui::IsItemActive() || finger) {
        const float y = finger && !ImGui::IsItemActive() ? finger->pos.y : ImGui::GetIO().MousePos.y;
        const float nv = std::clamp(1.0f - (y - w0.y) / (w1.y - w0.y), 0.0f, 1.0f);
        moved = std::fabs(nv - v) > 0.004f;
        v = nv;
    } else if (spring && v != 0.5f) {
        v = 0.5f;
        moved = true;
    }
    const float wy = w1.y - v * (w1.y - w0.y);
    for (int r = -4; r <= 4; ++r) {   // the wheel's ridges, passing under the slot
        const float ry = wy + static_cast<float>(r) * 9.0f * s;
        if (ry > w0.y + 4.0f * s && ry < w1.y - 4.0f * s)
            d->AddLine(ImVec2(w0.x + 6.0f * s, ry), ImVec2(w1.x - 6.0f * s, ry), r == 0 ? IM_COL32(200, 200, 210, 255) : IM_COL32(70, 70, 80, 255),
                       r == 0 ? 3.0f * s : 1.5f * s);
    }
    widgets::textCentered(ImVec2(w0.x - 10.0f * s, w1.y + 2.0f * s), ImVec2(w1.x + 10.0f * s, w1.y + labelH), label, 10.0f * s, labelColour);
    return moved;
}

}  // namespace widgets
