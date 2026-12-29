// The CHIP page's editors for the chips that have a look of their own: the SID in the style of
// the SidStation's ASID editor, the CZ as the CZ-101's panel with an envelope to draw, and the
// ESQ-1's own panel, laid out after Cherry Audio's.
#include "ChipView.hpp"

#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

/// @file ChipEditors.cpp
/// @brief The CHIP page's editors for the SID, the CZ and the ESQ-1's panel (ChipView.hpp).

namespace {

ImDrawList* dl() { return ImGui::GetWindowDrawList(); }

/// @brief Text drawn letter by letter, @p spacing apart (the SidStation's chunky lettering).
void spaced(ImVec2 centre, const char* text, float size, ImU32 colour, float spacing = 0.12f, bool left = false)
{
    ImFont* font = ImGui::GetFont();
    float w = 0.0f;
    for (const char* c = text; *c; ++c) {
        const char s[2] = {*c, 0};
        w += font->CalcTextSizeA(size, FLT_MAX, 0.0f, s).x + size * spacing;
    }
    float x = left ? centre.x : centre.x - w * 0.5f;
    for (const char* c = text; *c; ++c) {
        const char s[2] = {*c, 0};
        dl()->AddText(font, size, ImVec2(x, centre.y - size * 0.5f), colour, s);
        x += font->CalcTextSizeA(size, FLT_MAX, 0.0f, s).x + size * spacing;
    }
}

// --- the SidStation's colours ------------------------------------------------------------------
constexpr ImU32 asidFrame = IM_COL32(124, 112, 218, 255), asidBg = IM_COL32(76, 64, 176, 255), asidCell = IM_COL32(58, 48, 146, 255);
constexpr ImU32 asidTeal = IM_COL32(86, 200, 164, 255), asidText = IM_COL32(206, 198, 255, 255), asidDim = IM_COL32(140, 130, 220, 255);
constexpr ImU32 asidOff = IM_COL32(96, 92, 120, 255);

}  // namespace

int ChipView::knob(int k) const
{
    const Parameter* p = params.find("chip." + std::to_string(slot + 1) + ".p" + std::to_string(k));
    return p ? p->intValue() : 0;
}

void ChipView::setKnob(int k, int value)
{
    if (Parameter* p = params.find("chip." + std::to_string(slot + 1) + ".p" + std::to_string(k))) p->set(static_cast<float>(value));
}

// ================================================================================================
// SID: the SidStation ASID editor's look - VOICE, WAVETABLE, MODULATION, GLOBAL
// ================================================================================================
void ChipView::drawSid(ImVec4 area)
{
    const float fs = Theme::px(22.0f), gap = Theme::px(8.0f);
    ImDrawList* d = dl();
    d->AddRectFilled(ImVec2(area.x, area.y), ImVec2(area.z, area.w), asidFrame, Theme::px(22.0f));
    const ImVec2 p0(area.x + Theme::px(14.0f), area.y + Theme::px(14.0f)), p1(area.z - Theme::px(14.0f), area.w - Theme::px(14.0f));
    d->AddRectFilled(p0, p1, asidBg, Theme::px(12.0f));
    const float w = p1.x - p0.x, cellH = std::min(Theme::px(44.0f), (p1.y - p0.y) / 13.0f);
    float y = p0.y + gap;

    // a switch: teal when on
    const auto toggle = [&](const char* id, const char* label, ImVec2 p, ImVec2 s, int k, bool dim = false) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton(id, s);
        const bool on = knob(k) != 0;
        if (ImGui::IsItemClicked()) setKnob(k, on ? 0 : 1);
        d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), on ? asidTeal : (dim ? asidOff : asidCell));
        spaced(ImVec2(p.x + s.x * 0.5f, p.y + s.y * 0.5f), label, fs, on ? asidText : asidDim);
    };
    // a bar: its value as a teal fill, dragged across (from the middle when it goes both ways)
    const auto bar = [&](const char* id, const char* label, ImVec2 p, ImVec2 s, int k, int lo, int hi) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton(id, s);
        if (ImGui::IsItemActive()) {
            const float t = std::clamp((ImGui::GetIO().MousePos.x - p.x) / s.x, 0.0f, 1.0f);
            const int next = lo + static_cast<int>(std::lround(t * (hi - lo)));
            if (next != knob(k)) setKnob(k, next);
        }
        const float t = hi > lo ? static_cast<float>(std::clamp(knob(k), lo, hi) - lo) / static_cast<float>(hi - lo) : 0.0f;
        d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), asidCell);
        if (lo < 0) {   // both ways: from the centre
            const float c = p.x + s.x * (static_cast<float>(-lo) / static_cast<float>(hi - lo));
            const float v = p.x + s.x * t;
            d->AddRectFilled(ImVec2(std::min(c, v), p.y), ImVec2(std::max(c, v) + 2.0f, p.y + s.y), asidTeal);
        } else {
            d->AddRectFilled(p, ImVec2(p.x + s.x * t, p.y + s.y), asidTeal);
        }
        spaced(ImVec2(p.x + s.x * 0.5f, p.y + s.y * 0.5f), ImGui::IsItemActive() ? std::to_string(knob(k)).c_str() : label, fs, asidText);
    };
    // a choice: stepped on a tap
    const auto choice = [&](const char* id, ImVec2 p, ImVec2 s, int k, int count, const char* const* names) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton(id, s);
        if (ImGui::IsItemClicked()) setKnob(k, (knob(k) + 1) % count);
        d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), asidCell);
        spaced(ImVec2(p.x + gap, p.y + s.y * 0.5f), names[std::clamp(knob(k), 0, count - 1)], fs, asidText, 0.12f, true);
        spaced(ImVec2(p.x + s.x - gap * 2.0f, p.y + s.y * 0.5f), "v", fs * 0.7f, asidText);
    };
    const auto heading = [&](const char* text, float at) { spaced(ImVec2(p0.x + gap * 1.5f, at + cellH * 0.5f), text, fs * 1.1f, IM_COL32(250, 248, 255, 255), 0.14f, true); };

    // the title, and which voice is edited
    spaced(ImVec2(p0.x + gap * 1.5f, y + cellH * 0.5f), engine.chips().type(slot) == chip::Type::sid8580 ? "SID 8580 ASID" : "SID 6581 ASID",
           fs * 1.2f, IM_COL32(250, 248, 255, 255), 0.16f, true);
    spaced(ImVec2(p0.x + w * 0.62f, y + cellH * 0.5f), "VOICE", fs * 1.2f, IM_COL32(250, 248, 255, 255));
    for (int i = 0; i < 3; ++i) {
        const ImVec2 p(p0.x + w * 0.7f + i * (cellH + gap * 0.5f), y);
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        ImGui::InvisibleButton("voice", ImVec2(cellH, cellH));
        if (ImGui::IsItemClicked()) sidVoice = i;
        ImGui::PopID();
        d->AddRectFilled(p, ImVec2(p.x + cellH, p.y + cellH), sidVoice == i ? asidTeal : asidCell);
        spaced(ImVec2(p.x + cellH * 0.5f, p.y + cellH * 0.5f), std::to_string(i + 1).c_str(), fs * 1.2f, sidVoice == i ? asidText : asidDim);
    }
    y += cellH + gap * 2.0f;
    // the tabs
    static const char* tabs[4] = {"VOICE", "WAVETABLE", "MODULATION", "GLOBAL"};
    for (int t = 0; t < 4; ++t) {
        const ImVec2 p(p0.x + gap + t * (w - 2.0f * gap) / 4.0f, y);
        const ImVec2 s((w - 2.0f * gap) / 4.0f, cellH);
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(t);
        ImGui::InvisibleButton("tab", s);
        if (ImGui::IsItemClicked()) sidTab = t;
        ImGui::PopID();
        d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), sidTab == t ? asidTeal : asidCell);
        spaced(ImVec2(p.x + s.x * 0.5f, p.y + s.y * 0.5f), tabs[t], fs * 1.1f, sidTab == t ? asidText : asidDim);
    }
    y += cellH + gap * 2.5f;

    const int vb = chip::sidVoiceBase(sidVoice), gb = chip::sidGlobalBase();
    const float col = (w - 2.0f * gap) / 12.0f;   // the grid the cells sit on
    const auto at = [&](int c, int span, float row) { return std::make_pair(ImVec2(p0.x + gap + c * col + 2.0f, row), ImVec2(span * col - 4.0f, cellH)); };
    const auto put = [&](auto&& widget, const char* id, const char* label, int c, int span, float row, int k, auto... rest) {
        const auto [p, s] = at(c, span, row);
        ImGui::PushID(id);
        widget(id, label, p, s, k, rest...);
        ImGui::PopID();
    };
    if (sidTab == 0) {
        heading("OSCILLATOR", y);
        y += cellH + gap;
        put(toggle, "tri", "TRI", 0, 2, y, vb + 0);
        put(toggle, "saw", "SAW", 2, 2, y, vb + 1);
        put(toggle, "sync", "SYNC", 4, 2, y, vb + 4);
        put(toggle, "ring", "RING", 6, 2, y, vb + 5);
        put(toggle, "test", "TEST", 8, 4, y, vb + 6);
        y += cellH + gap;
        put(toggle, "pulse", "PULSE", 0, 2, y, vb + 2);
        put(toggle, "noise", "NOISE", 2, 2, y, vb + 3);
        put(bar, "pw", "PULSE WIDTH", 4, 4, y, vb + 7, 0, 4095);
        y += cellH + gap * 2.0f;
        heading("TUNING", y);
        y += cellH + gap;
        put(bar, "coarse", "COARSE", 0, 4, y, vb + 8, -24, 24);
        put(bar, "fine", "FINE", 4, 4, y, vb + 9, -50, 50);
        put(bar, "glide", "GLIDE", 8, 4, y, vb + 10, 0, 99);
        y += cellH + gap * 2.0f;
        heading("AMP ENVELOPE", y);
        y += cellH + gap;
        put(bar, "a", "ATTACK", 0, 3, y, vb + 11, 0, 15);
        put(bar, "d", "DECAY", 3, 3, y, vb + 12, 0, 15);
        put(bar, "s", "SUSTAIN", 6, 3, y, vb + 13, 0, 15);
        put(bar, "r", "RELEASE", 9, 3, y, vb + 14, 0, 15);
    } else if (sidTab == 1) {
        heading("WAVETABLE", y);
        y += cellH + gap;
        put(toggle, "wt", "ON", 0, 3, y, vb + 15);
        put(bar, "wtrate", "RATE", 3, 3, y, vb + 16, 0, 99);
        put(bar, "wtlen", "LENGTH", 6, 3, y, vb + 17, 1, 8);
        put(bar, "wtloop", "LOOP", 9, 3, y, vb + 18, 1, 8);
        y += cellH + gap * 2.0f;
        heading("STEPS", y);
        static const char* bitNames[7] = {"TRI", "SAW", "PUL", "NOI", "SYN", "RIN", "TST"};
        const float rowH = std::min(cellH * 0.82f, (p1.y - y - cellH - gap) / 9.0f);
        for (int b = 0; b < 7; ++b) spaced(ImVec2(p0.x + gap + (1.0f + b) * col + col * 0.5f, y + cellH * 0.5f), bitNames[b], fs * 0.85f, asidDim);
        spaced(ImVec2(p0.x + gap + 9.0f * col, y + cellH * 0.5f), "PW", fs * 0.85f, asidDim);
        spaced(ImVec2(p0.x + gap + 11.0f * col, y + cellH * 0.5f), "ARP", fs * 0.85f, asidDim);
        y += cellH;
        const int len = knob(vb + 17);
        for (int st = 0; st < 8; ++st) {
            const float ry = y + st * (rowH + gap * 0.5f);
            const bool live = st < len;
            const int sk = vb + 19 + st * 3;
            spaced(ImVec2(p0.x + gap + col * 0.5f, ry + rowH * 0.5f), std::to_string(st + 1).c_str(), fs * 0.9f, live ? asidText : asidOff);
            ImGui::PushID(st);
            for (int b = 0; b < 7; ++b) {   // the step's waveform bits
                const ImVec2 p(p0.x + gap + (1 + b) * col + col * 0.2f, ry), s(col * 0.6f, rowH);
                ImGui::SetCursorScreenPos(p);
                ImGui::PushID(b);
                ImGui::InvisibleButton("bit", s);
                if (ImGui::IsItemClicked()) setKnob(sk, knob(sk) ^ (1 << b));
                ImGui::PopID();
                const bool on = (knob(sk) >> b) & 1;
                d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), on ? (live ? asidTeal : asidOff) : (live ? asidCell : IM_COL32(70, 64, 120, 255)));
            }
            {   // its pulse width, 0 = the voice's own
                const ImVec2 p(p0.x + gap + 8 * col + 2.0f, ry), s(2 * col - 4.0f, rowH);
                ImGui::SetCursorScreenPos(p);
                ImGui::InvisibleButton("pw", s);
                if (ImGui::IsItemActive()) setKnob(sk + 1, static_cast<int>(std::lround(std::clamp((ImGui::GetIO().MousePos.x - p.x) / s.x, 0.0f, 1.0f) * 15.0f)));
                d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), live ? asidCell : asidOff);
                d->AddRectFilled(p, ImVec2(p.x + s.x * knob(sk + 1) / 15.0f, p.y + s.y), asidTeal);
            }
            {   // its arpeggio note: - n +
                const ImVec2 p(p0.x + gap + 10 * col + 2.0f, ry), s(2 * col - 4.0f, rowH);
                d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), live ? asidCell : asidOff);
                ImGui::SetCursorScreenPos(p);
                ImGui::InvisibleButton("dn", ImVec2(s.x * 0.3f, s.y));
                if (ImGui::IsItemClicked()) setKnob(sk + 2, std::max(-24, knob(sk + 2) - 1));
                ImGui::SetCursorScreenPos(ImVec2(p.x + s.x * 0.7f, p.y));
                ImGui::InvisibleButton("up", ImVec2(s.x * 0.3f, s.y));
                if (ImGui::IsItemClicked()) setKnob(sk + 2, std::min(24, knob(sk + 2) + 1));
                spaced(ImVec2(p.x + s.x * 0.12f, p.y + s.y * 0.5f), "-", fs, asidText);
                spaced(ImVec2(p.x + s.x * 0.88f, p.y + s.y * 0.5f), "+", fs, asidText);
                spaced(ImVec2(p.x + s.x * 0.5f, p.y + s.y * 0.5f), std::to_string(knob(sk + 2)).c_str(), fs, live ? IM_COL32(250, 248, 255, 255) : asidDim);
            }
            ImGui::PopID();
        }
    } else if (sidTab == 2) {
        const char* const* lfos = chip::sidLfoNames();
        heading("PITCH MODULATION", y);
        y += cellH + gap;
        { const auto [p, s] = at(0, 4, y); ImGui::PushID("pms"); choice("c", p, s, vb + 43, 5, lfos); ImGui::PopID(); }
        put(bar, "pmrate", "RATE", 4, 4, y, vb + 44, 0, 99);
        put(bar, "pmdepth", "DEPTH", 8, 4, y, vb + 45, 0, 99);
        y += cellH + gap;
        put(bar, "pmdelay", "DELAY", 0, 4, y, vb + 46, 0, 99);
        y += cellH + gap * 2.0f;
        heading("PULSE WIDTH MODULATION", y);
        y += cellH + gap;
        { const auto [p, s] = at(0, 4, y); ImGui::PushID("pws"); choice("c", p, s, vb + 47, 5, lfos); ImGui::PopID(); }
        put(bar, "pwrate", "RATE", 4, 4, y, vb + 48, 0, 99);
        put(bar, "pwdepth", "DEPTH", 8, 4, y, vb + 49, 0, 99);
        y += cellH + gap;
        put(bar, "pwdelay", "DELAY", 0, 4, y, vb + 50, 0, 99);
    } else {
        const char* const* lfos = chip::sidLfoNames();
        heading("FILTER", y);
        y += cellH + gap;
        put(toggle, "fv1", "V1", 0, 1, y, gb + 0);
        put(toggle, "fv2", "V2", 1, 1, y, gb + 1);
        put(toggle, "fv3", "V3", 2, 1, y, gb + 2);
        put(toggle, "fext", "EXT", 3, 1, y, gb + 3);
        put(toggle, "lp", "LP", 4, 1, y, gb + 4);
        put(toggle, "bp", "BP", 5, 1, y, gb + 5);
        put(toggle, "hp", "HP", 6, 1, y, gb + 6);
        put(bar, "cutoff", "CUTOFF", 8, 4, y, gb + 7, 0, 2047);
        y += cellH + gap;
        put(bar, "res", "RESONANCE", 8, 4, y, gb + 8, 0, 15);
        y += cellH + gap * 2.0f;
        heading("CUTOFF MODULATION", y);
        y += cellH + gap;
        { const auto [p, s] = at(0, 4, y); ImGui::PushID("cms"); choice("c", p, s, gb + 9, 5, lfos); ImGui::PopID(); }
        put(bar, "cmrate", "RATE", 4, 4, y, gb + 10, 0, 99);
        put(bar, "cmdepth", "DEPTH", 8, 4, y, gb + 11, 0, 99);
        y += cellH + gap;
        put(bar, "cmdelay", "DELAY", 0, 4, y, gb + 12, 0, 99);
        y += cellH + gap * 2.0f;
        heading("MASTER", y);
        y += cellH + gap;
        put(toggle, "v3off", "V3 OFF", 0, 3, y, gb + 13);
        put(bar, "vol", "VOLUME", 3, 3, y, gb + 14, 0, 15);
        static const char* modes[2] = {"POLY", "UNISON"};
        { const auto [p, s] = at(6, 3, y); ImGui::PushID("mode"); choice("c", p, s, gb + 15, 2, modes); ImGui::PopID(); }
    }
}

// ================================================================================================
// CZ: the CZ-101's panel - lines, modulation, the parameter matrix, waveforms, envelopes
// ================================================================================================
namespace {
constexpr ImU32 czPanel = IM_COL32(58, 58, 62, 255), czDark = IM_COL32(40, 40, 44, 255), czCap = IM_COL32(176, 176, 168, 255);
constexpr ImU32 czBlue = IM_COL32(74, 124, 206, 255), czLed = IM_COL32(236, 46, 40, 255), czLedOff = IM_COL32(80, 30, 28, 255);
constexpr ImU32 czInk = IM_COL32(226, 226, 220, 255), czLcd = IM_COL32(150, 172, 120, 255), czLcdInk = IM_COL32(30, 40, 26, 255);

/// @brief One of the CZ's 8 waveforms, as a little picture in @p p0..@p p1.
void czWave(int w, ImVec2 p0, ImVec2 p1, ImU32 col)
{
    ImVec2 pts[64];
    const int n = 64;
    for (int i = 0; i < n; ++i) {
        const float t = i / float(n - 1);
        float y = 0.0f;
        switch (w) {
        case 0: y = 1.0f - 2.0f * std::fmod(t * 2, 1.0f); break;
        case 1: y = std::fmod(t * 2, 1.0f) < 0.5f ? 1.0f : -1.0f; break;
        case 2: y = std::fmod(t * 2, 1.0f) < 0.15f ? 1.0f : -1.0f; break;
        case 3: y = std::cos(t * 12.566f) * (std::fmod(t * 2, 1.0f) < 0.5f ? 1.0f : 0.6f); break;
        case 4: y = std::fmod(t * 2, 1.0f) < 0.5f ? 1 - 4 * std::fmod(t * 2, 1.0f) : -1.0f; break;
        case 5: y = std::cos(std::fmod(t * 2, 1.0f) * 25.0f) * (1.0f - std::fmod(t * 2, 1.0f)); break;
        case 6: { const float u = std::fmod(t * 2, 1.0f); y = std::cos(u * 25.0f) * (u < 0.5f ? 2 * u : 2 - 2 * u); break; }
        default: { const float u = std::fmod(t * 2, 1.0f); y = std::cos(u * 25.0f) * (u < 0.5f ? 1.0f : 2 - 2 * u); break; }
        }
        pts[i] = ImVec2(p0.x + (p1.x - p0.x) * t, (p0.y + p1.y) * 0.5f - y * (p1.y - p0.y) * 0.42f);
    }
    dl()->AddPolyline(pts, n, col, 2.0f);
}
}  // namespace

void ChipView::drawCz(ImVec4 area)
{
    ImDrawList* d = dl();
    const float gap = Theme::px(8.0f), fs = Theme::px(12.0f);
    d->AddRectFilled(ImVec2(area.x, area.y), ImVec2(area.z, area.w), czPanel, Theme::px(8.0f));
    // a CZ key: a light grey cap with its LED above; @return true when tapped
    const auto key = [&](const char* id, const char* label, ImVec2 p, ImVec2 s, bool led, ImU32 cap = czCap) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton(id, ImVec2(s.x, s.y + Theme::px(12.0f)));
        const bool hit = ImGui::IsItemClicked();
        d->AddRectFilled(ImVec2(p.x + s.x * 0.42f, p.y), ImVec2(p.x + s.x * 0.58f, p.y + Theme::px(5.0f)), led ? czLed : czLedOff, 1.0f);
        const ImVec2 c0(p.x, p.y + Theme::px(9.0f)), c1(p.x + s.x, p.y + Theme::px(9.0f) + s.y);
        d->AddRectFilled(c0, c1, ImGui::IsItemActive() ? IM_COL32(140, 140, 132, 255) : cap, Theme::px(3.0f));
        d->AddRect(c0, c1, IM_COL32(20, 20, 20, 160), Theme::px(3.0f));
        if (label && *label) widgets::textCentered(ImVec2(p.x, c1.y + 2.0f), ImVec2(p.x + s.x, c1.y + fs + 4.0f), label, fs * 0.85f, czInk);
        return hit;
    };
    const auto band = [&](const char* text, ImVec2 a, ImVec2 b) {   // a blue section heading, slanted
        const float sl = (b.y - a.y) * 0.6f;
        const ImVec2 q[4] = {ImVec2(a.x, b.y), ImVec2(a.x + sl, a.y), ImVec2(b.x, a.y), ImVec2(b.x - sl, b.y)};
        d->AddConvexPolyFilled(q, 4, czBlue);
        widgets::textCentered(a, b, text, fs * 1.1f, IM_COL32(250, 250, 255, 255));
    };
    const auto label = [&](const char* text, ImVec2 a, ImVec2 b) { widgets::textCentered(a, b, text, fs, czInk); };
    const auto stepper = [&](const char* id, const char* name, ImVec2 p, float w, int k, int lo, int hi, const char* const* names = nullptr) {
        const float h = Theme::px(34.0f);
        label(name, p, ImVec2(p.x + w, p.y + fs + 2.0f));
        const ImVec2 b(p.x, p.y + fs + 4.0f);
        d->AddRectFilled(b, ImVec2(b.x + w, b.y + h), czDark, Theme::px(3.0f));
        ImGui::PushID(id);
        ImGui::SetCursorScreenPos(b);
        ImGui::InvisibleButton("dn", ImVec2(w * 0.3f, h));
        if (ImGui::IsItemClicked()) setKnob(k, std::max(lo, knob(k) - 1));
        ImGui::SetCursorScreenPos(ImVec2(b.x + w * 0.7f, b.y));
        ImGui::InvisibleButton("up", ImVec2(w * 0.3f, h));
        if (ImGui::IsItemClicked()) setKnob(k, std::min(hi, knob(k) + 1));
        ImGui::PopID();
        widgets::textCentered(b, ImVec2(b.x + w * 0.3f, b.y + h), "<", fs * 1.2f, czInk);
        widgets::textCentered(ImVec2(b.x + w * 0.7f, b.y), ImVec2(b.x + w, b.y + h), ">", fs * 1.2f, czInk);
        const int val = std::clamp(knob(k), lo, hi);
        widgets::textCentered(b, ImVec2(b.x + w, b.y + h), names ? names[val - lo] : std::to_string(val).c_str(), fs * 1.15f, IM_COL32(255, 255, 255, 255));
    };

    const float x0 = area.x + gap * 1.5f, y0 = area.y + gap * 1.5f;
    const float keyW = Theme::px(58.0f), keyH = Theme::px(30.0f);
    // --- left: LINE SELECT, MODULATION, OCTAVE --------------------------------------------------
    float y = y0;
    band("LINE SELECT", ImVec2(x0, y), ImVec2(x0 + 4 * (keyW + gap), y + Theme::px(22.0f)));
    y += Theme::px(30.0f);
    static const char* lineNames[4] = {"1", "2", "1+2'", "1+1'"};
    for (int i = 0; i < 4; ++i) {
        ImGui::PushID(i);
        if (key("line", lineNames[i], ImVec2(x0 + i * (keyW + gap), y), ImVec2(keyW, keyH), knob(0) == i)) setKnob(0, i);
        ImGui::PopID();
    }
    y += keyH + Theme::px(38.0f);
    band("MODULATION", ImVec2(x0, y), ImVec2(x0 + 2 * (keyW + gap), y + Theme::px(22.0f)));
    band("OCTAVE", ImVec2(x0 + 2 * (keyW + gap) + gap, y), ImVec2(x0 + 4 * (keyW + gap), y + Theme::px(22.0f)));
    y += Theme::px(30.0f);
    if (key("ring", "RING", ImVec2(x0, y), ImVec2(keyW, keyH), knob(1) != 0, IM_COL32(60, 60, 64, 255))) setKnob(1, knob(1) ? 0 : 1);
    if (key("noise", "NOISE", ImVec2(x0 + keyW + gap, y), ImVec2(keyW, keyH), knob(2) != 0, IM_COL32(60, 60, 64, 255))) setKnob(2, knob(2) ? 0 : 1);
    static const char* octs[3] = {"-1", "0", "+1"};
    stepper("oct", "", ImVec2(x0 + 2 * (keyW + gap) + gap, y - fs - 4.0f), 2 * keyW, 3, 0, 2, octs);
    y += keyH + Theme::px(38.0f);
    const bool twoLines = knob(0) >= 2;
    widgets::textLeft(ImVec2(x0, y - Theme::px(4.0f)), ImVec2(x0 + 4 * keyW, y + Theme::px(12.0f)),
                      twoLines ? "ring and noise act on line 2" : "ring and noise need two lines (1+2', 1+1')", fs * 0.9f,
                      twoLines ? czInk : IM_COL32(236, 150, 120, 255));
    y += Theme::px(22.0f);
    band("DETUNE", ImVec2(x0, y), ImVec2(x0 + 4 * (keyW + gap), y + Theme::px(22.0f)));
    y += Theme::px(30.0f);
    static const char* signs[2] = {"+", "-"};
    stepper("dts", "+/-", ImVec2(x0, y), keyW, 4, 0, 1, signs);
    stepper("dto", "OCTAVE", ImVec2(x0 + (keyW + gap), y), keyW, 5, 0, 3);
    stepper("dtn", "NOTE", ImVec2(x0 + 2 * (keyW + gap), y), keyW, 6, 0, 11);
    stepper("dtf", "FINE", ImVec2(x0 + 3 * (keyW + gap), y), keyW, 7, 0, 60);
    y += Theme::px(72.0f);
    band("VIBRATO", ImVec2(x0, y), ImVec2(x0 + 4 * (keyW + gap), y + Theme::px(22.0f)));
    y += Theme::px(30.0f);
    static const char* vibs[4] = {"TRI", "SAW UP", "SAW DN", "SQUARE"};
    stepper("vw", "WAVE", ImVec2(x0, y), keyW, 8, 0, 3, vibs);
    stepper("vdl", "DELAY", ImVec2(x0 + (keyW + gap), y), keyW, 9, 0, 99);
    stepper("vr", "RATE", ImVec2(x0 + 2 * (keyW + gap), y), keyW, 10, 0, 99);
    stepper("vdp", "DEPTH", ImVec2(x0 + 3 * (keyW + gap), y), keyW, 11, 0, 99);

    // --- middle: the parameter matrix, DCO / DCW / DCA for each line -----------------------------
    const float mx = x0 + 4 * (keyW + gap) + gap * 3.0f;
    const float colW = 2 * keyW + gap * 2.0f;
    static const char* bands[2][3] = {{"DCO 1", "DCW 1", "DCA 1"}, {"DCO 2", "DCW 2", "DCA 2"}};
    for (int l = 0; l < 2; ++l) {
        const float ry = y0 + l * Theme::px(110.0f);
        for (int e = 0; e < 3; ++e) {
            const float cx = mx + e * (colW + gap);
            band(bands[l][e], ImVec2(cx, ry), ImVec2(cx + colW, ry + Theme::px(22.0f)));
            ImGui::PushID(l * 3 + e);
            const char* first = e == 0 ? "WAVE FORM" : "KEY FOLLOW";
            if (key("a", first, ImVec2(cx, ry + Theme::px(30.0f)), ImVec2(keyW, keyH), czLine == l && czFocus == e)) czLine = l, czFocus = e;
            if (key("b", "ENV", ImVec2(cx + keyW + gap, ry + Theme::px(30.0f)), ImVec2(keyW, keyH), czLine == l && czEnv == e && czFocus == 3))
                czLine = l, czEnv = e, czFocus = 3;
            ImGui::PopID();
        }
    }
    // --- below the matrix: what the focused key edits ----------------------------------------
    const float ey = y0 + Theme::px(228.0f), ex = mx, ew = area.z - gap * 1.5f - mx, eh = area.w - gap * 1.5f - ey;
    d->AddRectFilled(ImVec2(ex, ey), ImVec2(ex + ew, ey + eh), czDark, Theme::px(6.0f));
    const int lb = chip::czLineBase(czLine);
    char head[64];
    if (czFocus == 0) {   // the waveforms of the line: first and second
        std::snprintf(head, sizeof head, "LINE %d  WAVE FORM", czLine + 1);
        widgets::textLeft(ImVec2(ex + gap, ey + gap), ImVec2(ex + ew, ey + gap + fs * 1.4f), head, fs * 1.2f, czInk);
        const char* const* names = chip::czWaveformNames();
        for (int which = 0; which < 2; ++which) {
            const float wy = ey + Theme::px(40.0f) + which * (eh - Theme::px(40.0f)) * 0.5f;
            widgets::textLeft(ImVec2(ex + gap, wy), ImVec2(ex + Theme::px(80.0f), wy + fs * 1.4f), which ? "SECOND" : "FIRST", fs, czInk);
            const int count = which ? 9 : 8;
            const float cw = (ew - Theme::px(90.0f) - gap) / 9.0f, ch = (eh - Theme::px(40.0f)) * 0.5f - gap * 2.0f;
            for (int i = 0; i < count; ++i) {
                const ImVec2 p(ex + Theme::px(90.0f) + i * cw, wy), s(cw - gap, ch);
                ImGui::SetCursorScreenPos(p);
                ImGui::PushID(which * 16 + i);
                ImGui::InvisibleButton("w", s);
                const int value = which ? i : i;
                const bool on = knob(lb + which) == value;
                if (ImGui::IsItemClicked()) setKnob(lb + which, value);
                ImGui::PopID();
                d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), on ? IM_COL32(74, 124, 206, 200) : IM_COL32(52, 52, 56, 255), Theme::px(4.0f));
                const int wave = which ? i - 1 : i;
                if (wave >= 0) czWave(wave, ImVec2(p.x + gap, p.y + gap), ImVec2(p.x + s.x - gap, p.y + s.y - fs * 1.6f), czInk);
                widgets::textCentered(ImVec2(p.x, p.y + s.y - fs * 1.5f), ImVec2(p.x + s.x, p.y + s.y), wave >= 0 ? names[wave] : "OFF", fs * 0.85f, czInk);
            }
        }
    } else if (czFocus == 1 || czFocus == 2) {   // key follow: DCW or DCA
        std::snprintf(head, sizeof head, "%s %d  KEY FOLLOW", czFocus == 1 ? "DCW" : "DCA", czLine + 1);
        widgets::textLeft(ImVec2(ex + gap, ey + gap), ImVec2(ex + ew, ey + gap + fs * 1.4f), head, fs * 1.2f, czInk);
        stepper("kf", czFocus == 1 ? "how much less waveshape the higher notes get" : "how much faster the higher notes' envelope runs",
                ImVec2(ex + gap * 2.0f, ey + Theme::px(60.0f)), Theme::px(420.0f), lb + 1 + czFocus, 0, 9);
    } else {   // an envelope: 8 steps to draw, its sustain and end points
        static const char* envNames[3] = {"DCO", "DCW", "DCA"};
        const int eb = chip::czEnvBase(czLine, czEnv);
        const int sus = knob(eb + 16), end = knob(eb + 17);
        std::snprintf(head, sizeof head, "%s %d  ENVELOPE   SUSTAIN %s  END %d", envNames[czEnv], czLine + 1, sus ? std::to_string(sus).c_str() : "-", end + 1);
        widgets::textLeft(ImVec2(ex + gap, ey + gap), ImVec2(ex + ew, ey + gap + fs * 1.4f), head, fs * 1.2f, czInk);
        const ImVec2 g0(ex + gap * 2.0f, ey + Theme::px(38.0f)), g1(ex + ew - gap * 2.0f, ey + eh - Theme::px(70.0f));
        d->AddRectFilled(g0, g1, czLcd, Theme::px(4.0f));
        // each step's width from its rate (fast = short), its height its level
        float widths[8], total = 0.0f;
        for (int i = 0; i <= end; ++i) total += widths[i] = 12.0f + (99 - knob(eb + i)) * 0.9f;
        const float scale = (g1.x - g0.x - Theme::px(20.0f)) / std::max(total, 1.0f);
        ImVec2 pts[9];
        pts[0] = ImVec2(g0.x + Theme::px(10.0f), g1.y - Theme::px(8.0f));
        float px = pts[0].x;
        for (int i = 0; i <= end; ++i) {
            px += widths[i] * scale;
            pts[i + 1] = ImVec2(px, g1.y - Theme::px(8.0f) - (g1.y - g0.y - Theme::px(16.0f)) * knob(eb + 8 + i) / 99.0f);
        }
        d->AddPolyline(pts, end + 2, czLcdInk, 2.5f);
        for (int i = 0; i <= end; ++i) {   // each point dragged: up/down its level, left/right its rate
            const ImVec2 c = pts[i + 1];
            const float r = Theme::px(9.0f);
            ImGui::SetCursorScreenPos(ImVec2(c.x - r * 1.5f, c.y - r * 1.5f));
            ImGui::PushID(i);
            ImGui::InvisibleButton("pt", ImVec2(r * 3.0f, r * 3.0f));
            if (ImGui::IsItemActive()) {
                const ImVec2 m = ImGui::GetIO().MousePos;
                const int level = std::clamp(static_cast<int>(std::lround((g1.y - Theme::px(8.0f) - m.y) / (g1.y - g0.y - Theme::px(16.0f)) * 99.0f)), 0, 99);
                setKnob(eb + 8 + i, level);
                const float dx = ImGui::GetIO().MouseDelta.x;
                if (dx != 0.0f) setKnob(eb + i, std::clamp(knob(eb + i) - static_cast<int>(std::lround(dx / scale / 0.9f)), 0, 99));
            }
            ImGui::PopID();
            d->AddCircleFilled(c, r * 0.6f, i + 1 == sus ? czLed : czLcdInk);
            if (i + 1 == sus) widgets::textCentered(ImVec2(c.x - r * 2, g0.y + 2.0f), ImVec2(c.x + r * 2, g0.y + fs + 4.0f), "SUS", fs * 0.8f, czLed);
        }
        // the steps: numbers, and SUS / END set by a tap
        const float sw = (g1.x - g0.x) / 8.0f;
        for (int i = 0; i < 8; ++i) {
            const ImVec2 p(g0.x + i * sw, g1.y + gap);
            ImGui::PushID(100 + i);
            char rl[24];
            std::snprintf(rl, sizeof rl, "%d  R%02d L%02d", i + 1, knob(eb + i), knob(eb + 8 + i));
            widgets::textCentered(p, ImVec2(p.x + sw, p.y + fs * 1.3f), rl, fs * 0.9f, i <= end ? czInk : IM_COL32(110, 110, 110, 255));
            if (key("sus", "", ImVec2(p.x + sw * 0.1f, p.y + fs * 1.5f), ImVec2(sw * 0.35f, Theme::px(16.0f)), sus == i + 1)) setKnob(eb + 16, sus == i + 1 ? 0 : i + 1);
            if (key("end", "", ImVec2(p.x + sw * 0.55f, p.y + fs * 1.5f), ImVec2(sw * 0.35f, Theme::px(16.0f)), end == i, IM_COL32(200, 80, 70, 255))) setKnob(eb + 17, i);
            ImGui::PopID();
        }
        widgets::textLeft(ImVec2(g0.x, g1.y + Theme::px(58.0f)), ImVec2(g1.x, g1.y + Theme::px(70.0f)),
                          "drag a point: up/down its level, left/right its rate   |   grey key: SUSTAIN here   red key: END here", fs * 0.85f, czInk);
    }
}

// ================================================================================================
// ESQ-1: its own panel, laid out after Cherry Audio's
// ================================================================================================
void ChipView::drawPanel(chip::Chip& machine, const chip::Chip::PanelText& text, ImVec2 pos, ImVec2 size)
{
    ImDrawList* d = dl();
    const float gap = Theme::px(8.0f), fs = Theme::px(11.0f);
    const ImU32 body = IM_COL32(34, 34, 36, 255), section = IM_COL32(48, 48, 52, 255), red = IM_COL32(196, 36, 30, 255);
    const ImU32 cyan = IM_COL32(64, 214, 220, 255), cap = IM_COL32(236, 236, 236, 255), ink = IM_COL32(232, 232, 232, 255);
    d->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), body, Theme::px(8.0f));
    // a key: a white cap with a light that shows while it is held
    const auto key = [&](const char* label, int code, ImVec2 p, ImVec2 s, ImU32 c = IM_COL32(236, 236, 236, 255), bool dark = false) {
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(code);
        ImGui::InvisibleButton("k", ImVec2(s.x, s.y + fs + 6.0f));
        if (ImGui::IsItemActivated()) machine.panelButton(code, true);
        if (ImGui::IsItemDeactivated()) machine.panelButton(code, false);
        const bool down = ImGui::IsItemActive();
        ImGui::PopID();
        d->AddRectFilled(ImVec2(p.x + s.x * 0.3f, p.y), ImVec2(p.x + s.x * 0.7f, p.y + Theme::px(4.0f)), down ? cyan : IM_COL32(30, 60, 62, 255), 1.0f);
        d->AddRectFilled(ImVec2(p.x, p.y + Theme::px(7.0f)), ImVec2(p.x + s.x, p.y + Theme::px(7.0f) + s.y), down ? IM_COL32(180, 180, 180, 255) : c, Theme::px(2.0f));
        widgets::textCentered(ImVec2(p.x - gap, p.y + Theme::px(9.0f) + s.y), ImVec2(p.x + s.x + gap, p.y + Theme::px(9.0f) + s.y + fs + 2.0f), label, fs,
                              dark ? IM_COL32(250, 250, 250, 255) : ink);
    };
    // a vertical slider or wheel: sends its position as the machine's analog input
    const auto slider = [&](const char* id, const char* label, int which, ImVec2 p, ImVec2 s, float& v, bool wheel) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton(id, s);
        if (ImGui::IsItemActive()) {
            v = std::clamp(1.0f - (ImGui::GetIO().MousePos.y - p.y) / s.y, 0.0f, 1.0f);
            machine.panelAnalog(which, v);
        } else if (wheel && which == 1 && ImGui::IsItemDeactivated()) {   // the pitch wheel springs back
            v = 0.5f;
            machine.panelAnalog(which, v);
        }
        d->AddRectFilled(p, ImVec2(p.x + s.x, p.y + s.y), IM_COL32(20, 20, 22, 255), Theme::px(4.0f));
        const float y = p.y + s.y * (1.0f - v);
        if (wheel) {
            for (int i = 0; i < 9; ++i) {
                const float yy = p.y + s.y * (i + 0.5f) / 9.0f + (v - 0.5f) * Theme::px(18.0f);
                if (yy > p.y && yy < p.y + s.y) d->AddLine(ImVec2(p.x + 3.0f, yy), ImVec2(p.x + s.x - 3.0f, yy), IM_COL32(70, 70, 74, 255), 2.0f);
            }
        } else {
            d->AddRectFilled(ImVec2(p.x - 4.0f, y - Theme::px(9.0f)), ImVec2(p.x + s.x + 4.0f, y + Theme::px(9.0f)), IM_COL32(60, 60, 64, 255), 3.0f);
            d->AddLine(ImVec2(p.x - 4.0f, y), ImVec2(p.x + s.x + 4.0f, y), red, 2.0f);
        }
        widgets::textCentered(ImVec2(p.x - gap * 2, p.y + s.y + 4.0f), ImVec2(p.x + s.x + gap * 2, p.y + s.y + fs + 6.0f), label, fs, ink);
    };

    // --- left: the data entry slider, the pitch and mod wheels ----------------------------------
    const float lw = Theme::px(150.0f);
    d->AddRectFilled(ImVec2(pos.x + gap, pos.y + gap), ImVec2(pos.x + lw, pos.y + size.y - gap), section, Theme::px(6.0f));
    const float sh = size.y - Theme::px(60.0f);
    slider("data", "DATA", 0, ImVec2(pos.x + gap * 3.0f, pos.y + gap * 3.0f), ImVec2(Theme::px(26.0f), sh), esqData, false);
    slider("pitch", "PITCH", 1, ImVec2(pos.x + gap * 4.0f + Theme::px(34.0f), pos.y + gap * 3.0f), ImVec2(Theme::px(30.0f), sh), esqPitch, true);
    slider("mod", "MOD", 2, ImVec2(pos.x + gap * 5.0f + Theme::px(72.0f), pos.y + gap * 3.0f), ImVec2(Theme::px(30.0f), sh), esqMod, true);

    // --- the display, its soft keys above and below ---------------------------------------------
    const float dx = pos.x + lw + gap * 2.0f;
    const float charW = std::min(Theme::px(17.0f), (size.x - lw) * 0.5f / 40.0f);
    const float dispW = charW * 40.0f + 2.0f * gap, rowH = charW * 1.75f, softH = Theme::px(22.0f);
    const ImVec2 d0(dx, pos.y + gap + softH + fs + Theme::px(14.0f)), d1(d0.x + dispW, d0.y + 2.0f * rowH + 2.0f * gap);
    for (int i = 0; i < 5; ++i) {
        const float x = d0.x + gap + i * charW * 8.0f + charW * 2.0f;
        key("", 0x10 + i, ImVec2(x, pos.y + gap), ImVec2(charW * 4.0f, softH));
        key("", 0x15 + i, ImVec2(x, d1.y + gap * 0.5f), ImVec2(charW * 4.0f, softH));
    }
    d->AddRectFilled(ImVec2(d0.x - 3.0f, d0.y - 3.0f), ImVec2(d1.x + 3.0f, d1.y + 3.0f), IM_COL32(70, 70, 74, 255), Theme::px(4.0f));
    d->AddRectFilled(d0, d1, IM_COL32(6, 18, 20, 255), Theme::px(3.0f));
    ImFont* font = ImGui::GetFont();
    const float tfs = charW * 1.5f;
    for (int row = 0; row < 2; ++row)
        for (int c = 0; c < 40; ++c) {
            const char ch[2] = {text.text[row][c] ? text.text[row][c] : ' ', 0};
            const ImVec2 at(d0.x + gap + c * charW, d0.y + gap + row * rowH);
            const ImVec2 sz = font->CalcTextSizeA(tfs, FLT_MAX, 0.0f, ch);
            d->AddText(font, tfs, ImVec2(at.x + (charW - sz.x) * 0.5f, at.y), cyan, ch);
            if (text.underline[row][c]) d->AddLine(ImVec2(at.x, at.y + rowH - 3.0f), ImVec2(at.x + charW - 1.0f, at.y + rowH - 3.0f), cyan, 2.0f);
        }
    // under the display: banks, numbers, compare, write, data up and down
    struct K { const char* label; int code; };
    const float by = d1.y + softH + fs + Theme::px(24.0f), bw = (dispW - 9.0f * gap) / 10.0f, bh = Theme::px(26.0f);
    const K lower[10] = {{"INT", 0x07}, {"CART A", 0x05}, {"CART B", 0x06}, {"SEQ", 0x04}, {"1", 0x08}, {"2", 0x09}, {"3", 0x0a}, {"4", 0x0b}, {"COMPARE", 0x0c}, {"WRITE", 0x0f}};
    for (int i = 0; i < 10; ++i) key(lower[i].label, lower[i].code, ImVec2(d0.x + i * (bw + gap), by), ImVec2(bw, bh), i == 9 ? red : cap, i == 9);
    key("DATA -", 0x0e, ImVec2(d0.x, by + bh + fs + Theme::px(22.0f)), ImVec2(bw * 2.0f, bh));
    key("DATA +", 0x0d, ImVec2(d0.x + 2.0f * (bw + gap), by + bh + fs + Theme::px(22.0f)), ImVec2(bw * 2.0f, bh));

    // --- right: the red block of programming keys, the system and sequencer keys ------------------
    const float rx = d1.x + gap * 3.0f, rw = pos.x + size.x - gap - rx;
    const float kw = (rw - 8.0f * gap) / 7.0f, kh = Theme::px(24.0f), rowStep = kh + fs + Theme::px(18.0f);
    const ImVec2 r0(rx - gap, pos.y + gap), r1(pos.x + size.x - gap, pos.y + gap + 3.0f * rowStep + gap);
    d->AddRectFilled(r0, r1, red, Theme::px(6.0f));
    const K redKeys[3][7] = {
        {{"OSC 1", 0x28}, {"OSC 2", 0x29}, {"OSC 3", 0x2a}, {"FILTER", 0x31}, {"MODES", 0x35}, {"SPLIT", 0x36}, {"MASTER", 0x1c}},
        {{"DCA 1", 0x2c}, {"DCA 2", 0x2d}, {"DCA 3", 0x2e}, {"DCA 4", 0x34}, {"MIDI", 0x24}, {"CONTROL", 0x25}, {"STORAGE", 0x20}},
        {{"LFO 1", 0x1a}, {"LFO 2", 0x2f}, {"LFO 3", 0x30}, {"ENV 1", 0x2b}, {"ENV 2", 0x1b}, {"ENV 3", 0x33}, {"ENV 4", 0x32}},
    };
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 7; ++c) key(redKeys[r][c].label, redKeys[r][c].code, ImVec2(rx + c * (kw + gap), r0.y + gap + r * rowStep), ImVec2(kw, kh), cap, true);
    const float sy = r1.y + gap * 2.0f;
    d->AddRectFilled(ImVec2(rx - gap, sy), ImVec2(pos.x + size.x - gap, sy + rowStep + gap), section, Theme::px(6.0f));
    const K seqKeys[7] = {{"RECORD", 0x1f}, {"PLAY", 0x27}, {"STOP/CONT", 0x23}, {"LOCATE", 0x26}, {"EDIT", 0x21}, {"MIX", 0x22}, {"SELECT", 0x1e}};
    for (int c = 0; c < 7; ++c) key(seqKeys[c].label, seqKeys[c].code, ImVec2(rx + c * (kw + gap), sy + gap), ImVec2(kw, kh), c < 3 ? IM_COL32(200, 70, 60, 255) : cap);
    widgets::textLeft(ImVec2(rx, sy + rowStep + gap * 2.0f), ImVec2(pos.x + size.x, sy + rowStep + gap * 2.0f + fs + 4.0f),
                      "ESQ-1  Digital Wave Synthesizer  -  the machine's own OS; edit with its keys and the DATA slider", fs, IM_COL32(170, 170, 170, 255));
}
