#include "ChipView.hpp"

#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

/// @file ChipEditors.cpp
/// @brief The CHIP page's editors for the SID, the CZ and the ESQ-1's panel (ChipView.hpp).

using N = widgets::Neon;

namespace {
constexpr float W = 2000.0f;
constexpr ImU32 voiceHues[3] = {N::pink, N::cyan, N::yellow};
constexpr ImU32 bed = IM_COL32(8, 6, 24, 255);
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
// SID: three voices side by side and the filter; their wavetables; what moves by itself
// ================================================================================================
void ChipView::drawSid(float top, float tall)
{
    const int gb = chip::sidGlobalBase();
    const float foot = tall - 8.0f;
    static constexpr const char* pages[3] = {"VOICES + FILTER", "WAVETABLE", "MODULATION"};
    for (int t = 0; t < 3; ++t)
        if (ui.button(pages[t], pages[t], 8 + static_cast<float>(t) * 330.0f, top, 322, 40, N::violet, sidTab == t, 3.0f)) sidTab = t;
    // what is for the whole chip stays in sight
    cell(gb + 13, 1010, top - 3, 180, 46, N::red, "V3 SILENT");
    if (ui.button("mode", knob(gb + 15) ? "UNISON" : "POLY", 1200, top, 190, 40, N::green, knob(gb + 15) != 0, 3.0f)) setKnob(gb + 15, knob(gb + 15) ? 0 : 1);
    float loud = static_cast<float>(knob(gb + 14)) / 15.0f;
    if (ui.bar("vol", "VOLUME " + std::to_string(knob(gb + 14)), 1400, top, W - 1408, 40, N::orange, loud)) setKnob(gb + 14, static_cast<int>(std::lround(loud * 15.0f)));
    const float y = top + 50.0f, h = foot - y;

    if (sidTab == 0) {
        const float fw = 460.0f, w = (W - 16.0f - fw) / 3.0f;
        const int on = engine.chips().sounding(slot);
        for (int v = 0; v < 3; ++v) {
            const int vb = chip::sidVoiceBase(v);
            const float x = 8 + static_cast<float>(v) * w;
            const ImU32 c = voiceHues[v];
            ui.group(("VOICE " + std::to_string(v + 1)).c_str(), x, y, w - 8, h, c);
            ui.fill(x + w - 30, y + 5, 12, 10, v < on ? N::white : N::tint(c, 0.4f));
            // the wave bits, together if wanted; then what one voice does to the next
            static constexpr const char* bits[7] = {"TRI", "SAW", "PULSE", "NOISE", "SYNC", "RING", "TEST"};
            const float bh = std::clamp(h * 0.1f, 30.0f, 48.0f), four = (w - 24.0f) / 4.0f, three = (w - 24.0f) / 3.0f;
            for (int b = 0; b < 7; ++b) {
                const bool lit = knob(vb + b) != 0;
                ImGui::PushID(v * 8 + b);
                const float bw = b < 4 ? four : three, bx = x + 8 + static_cast<float>(b < 4 ? b : b - 4) * bw, by = y + 26 + (b < 4 ? 0.0f : bh + 5);
                if (ui.button("bit", bits[b], bx, by, bw - 5, bh, b < 4 ? c : N::violet, lit, 2.5f)) setKnob(vb + b, lit ? 0 : 1);
                ImGui::PopID();
            }
            // one round of what they make
            const float wy = y + 36 + 2.0f * bh, wh = std::clamp(h * 0.17f, 44.0f, 110.0f), pw = static_cast<float>(knob(vb + 7)) / 4095.0f;
            ui.fill(x + 8, wy, w - 28, wh, bed);
            ImVec2 pts[96];
            for (int k = 0; k < 96; ++k) {
                const float u = static_cast<float>(k) / 95.0f, t = std::fmod(u * 2.0f, 1.0f);
                float s = 1.0f;   // the bits are drawn together
                bool any = false;
                if (knob(vb)) s = std::min(s, t < 0.5f ? 2.0f * t : 2.0f - 2.0f * t), any = true;
                if (knob(vb + 1)) s = std::min(s, t), any = true;
                if (knob(vb + 2)) s = std::min(s, t < pw ? 1.0f : 0.0f), any = true;
                if (knob(vb + 3)) s = std::min(s, N::share(k * 7 + static_cast<int>(ImGui::GetTime() * 12.0) * 131)), any = true;
                pts[k] = ui.at(x + 12 + (w - 36) * u, wy + wh - 6 - (any ? s : 0.0f) * (wh - 12));
            }
            ui.path(pts, 96, c, 2.5f, 6.0f);
            const float ky = wy + wh + 4, kh = foot - 4 - ky;
            cells({vb + 7, vb + 8, vb + 9, vb + 10, vb + 11, vb + 12, vb + 13, vb + 14}, x + 4, ky, w - 16, kh, c, (w - 16) / 4.0f - 1.0f);
        }
        const float x = W - fw;
        ui.group("FILTER", x, y, fw - 8, h, N::green);
        static constexpr const char* names[7] = {"V1", "V2", "V3", "EXT", "LOW", "BAND", "HIGH"};
        const float bh = std::clamp(h * 0.1f, 30.0f, 48.0f);
        for (int b = 0; b < 7; ++b) {
            const bool lit = knob(gb + b) != 0;
            const float bw = (fw - 24.0f) / (b < 4 ? 4.0f : 3.0f);
            ImGui::PushID(b);
            if (ui.button("f", names[b], x + 8 + static_cast<float>(b < 4 ? b : b - 4) * bw, y + 26 + (b < 4 ? 0.0f : bh + 5), bw - 5, bh, b < 3 ? voiceHues[b] : N::green, lit, 2.5f)) setKnob(gb + b, lit ? 0 : 1);
            ImGui::PopID();
        }
        // what the three together let through
        const float wy = y + 36 + 2.0f * bh, wh = std::clamp(h * 0.26f, 60.0f, 170.0f), f0 = static_cast<float>(knob(gb + 7)) / 2047.0f, q = 0.7f + static_cast<float>(knob(gb + 8)) / 6.0f;
        ui.fill(x + 8, wy, fw - 24, wh, bed);
        ImVec2 pts[80];
        for (int k = 0; k < 80; ++k) {
            const float u = static_cast<float>(k) / 79.0f, r = std::exp2((u - f0) * 9.0f), re = 1.0f - r * r, im = r / q, d = std::max(1e-4f, re * re + im * im);
            const float num = std::fabs((knob(gb + 4) ? 1.0f : 0.0f) - (knob(gb + 6) ? r * r : 0.0f));
            const float mag = std::sqrt((num * num + (knob(gb + 5) ? im * im : 0.0f)) / d);
            const bool any = knob(gb + 4) || knob(gb + 5) || knob(gb + 6);
            pts[k] = ui.at(x + 12 + (fw - 32) * u, wy + wh - 6 - (wh - 12) * (any ? std::clamp(0.68f + 0.4f * std::log10(std::max(1e-4f, mag)), 0.0f, 1.0f) : 0.68f));
        }
        ui.path(pts, 80, N::green, 2.5f, 6.0f);
        cells({gb + 7, gb + 8}, x + 4, wy + wh + 4, fw - 16, foot - 8 - wy - wh, N::green);
    } else if (sidTab == 1) {
        for (int v = 0; v < 3; ++v) {
            ImGui::PushID(v);
            if (ui.button("voice", "VOICE " + std::to_string(v + 1), 8, y + static_cast<float>(v) * 52.0f, 230, 46, voiceHues[v], sidVoice == v, 3.0f)) sidVoice = v;
            ImGui::PopID();
        }
        const int vb = chip::sidVoiceBase(sidVoice), length = std::clamp(knob(vb + 17), 1, 8), loop = std::clamp(knob(vb + 18), 1, 8);
        const ImU32 c = voiceHues[sidVoice];
        if (ui.button("on", knob(vb + 15) ? "RUNS" : "OFF", 8, y + 164, 230, 46, c, knob(vb + 15) != 0, 3.5f)) setKnob(vb + 15, knob(vb + 15) ? 0 : 1);
        cells({vb + 16, vb + 17, vb + 18}, 8, y + 216, 230, foot - y - 220, c, foot - y > 520 ? 220.0f : 72.0f);
        static constexpr const char* bits[7] = {"TRI", "SAW", "PULSE", "NOISE", "SYNC", "RING", "TEST"};
        const float x0 = 250, w = (W - 8 - x0) / 8.0f, noteH = std::clamp(h * 0.34f, 90.0f, 220.0f);
        for (int st = 0; st < 8; ++st) {
            const float x = x0 + static_cast<float>(st) * w;
            const int sk = vb + 19 + st * 3;
            const bool live = st < length;
            const ImU32 mine = live ? c : N::tint(N::dim, 0.4f);
            ImGui::PushID(st);
            ui.group(("STEP " + std::to_string(st + 1) + (st + 1 == loop && live ? "  LOOP" : "")).c_str(), x, y, w - 6, h, mine);
            const float bh = (h - noteH - 90.0f) / 7.0f;
            for (int b = 0; b < 7; ++b) {
                const bool lit = knob(sk) >> b & 1;
                ImGui::PushID(b);
                if (ui.button("bit", bits[b], x + 6, y + 26 + static_cast<float>(b) * bh, w - 18, bh - 4, b < 4 ? mine : live ? N::violet : mine, lit, 2.5f)) setKnob(sk, knob(sk) ^ (1 << b));
                ImGui::PopID();
            }
            const float py = y + 30 + 7.0f * bh;
            float width = static_cast<float>(knob(sk + 1)) / 15.0f;   // 0: the voice's own
            if (ui.bar("pw", knob(sk + 1) ? "PW " + std::to_string(knob(sk + 1)) : "PW: VOICE", x + 6, py, w - 18, 34, mine, width)) setKnob(sk + 1, static_cast<int>(std::lround(width * 15.0f)));
            // the note it adds: dragged up and down
            const float ny = py + 40, nh = foot - 6 - ny, mid = ny + nh * 0.5f;
            ImGui::SetCursorScreenPos(ui.at(x + 6, ny));
            ImGui::InvisibleButton("arp", ImVec2(ui.across(w - 18), ui.px(nh)));
            if (const auto hand = widgets::touch::hold(); hand.held) setKnob(sk + 2, std::clamp(static_cast<int>(std::lround((mid - ui.under(hand.pos).y) / (nh * 0.46f) * 24.0f)), -24, 24));
            const int note = knob(sk + 2);
            const float to = mid - static_cast<float>(note) / 24.0f * nh * 0.46f;
            ui.fill(x + 6, ny, w - 18, nh, bed);
            for (int o = -1; o <= 1; ++o) ui.line(x + 6, mid - static_cast<float>(o) * nh * 0.23f, x + w - 12, mid - static_cast<float>(o) * nh * 0.23f, N::tint(mine, o ? 0.15f : 0.4f), 1.0f);
            ui.fill(x + 6, std::min(mid, to), w - 18, std::fabs(to - mid), N::tint(mine, 0.25f));
            ui.line(x + 6, to, x + w - 12, to, mine, 4.0f, live ? 7.0f : 0.0f);
            ui.write(note > 0 ? "+" + std::to_string(note) : std::to_string(note), x + 6, ny + 14, w - 18, 3.0f, live ? N::white : N::dim);
            ImGui::PopID();
        }
    } else {
        // the pitch's and the pulse width's LFO of each voice, the filter's in the last column
        const float w = (W - 8.0f) / 4.0f, each = (h - 8.0f) * 0.5f;
        const auto lfo = [&](const char* title, float x, float ly, ImU32 c, int first) {
            ui.group(title, x, ly, w - 8, each, c);
            const float depth = static_cast<float>(knob(first + 2)) / 99.0f, rate = static_cast<float>(knob(first + 1)) / 99.0f;
            const float py = ly + 26, ph = std::clamp(each * 0.28f, 34.0f, 100.0f);
            ui.fill(x + 8, py, w - 24, ph, bed);
            ImVec2 pts[90];
            const float turns = 1.0f + 5.0f * rate, delay = static_cast<float>(knob(first + 3)) / 99.0f * 0.5f;
            for (int k = 0; k < 90; ++k) {
                const float u = static_cast<float>(k) / 89.0f, t = std::fmod(std::max(0.0f, u - delay) * turns, 1.0f);
                const std::string shape = chip::sidLfoNames()[std::clamp(knob(first), 0, 4)];
                float s = std::sin(6.2831853f * t);
                if (shape.find("SQ") != std::string::npos || shape.find("PUL") != std::string::npos) s = t < 0.5f ? 1.0f : -1.0f;
                else if (shape.find("SAW") != std::string::npos) s = shape.find("DN") != std::string::npos || shape.find("DOWN") != std::string::npos ? 1.0f - 2.0f * t : 2.0f * t - 1.0f;
                else if (shape.find("TRI") != std::string::npos) s = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
                else if (shape.find("RAN") != std::string::npos || shape.find("S") == 0) s = 2.0f * N::share(static_cast<int>(std::max(0.0f, u - delay) * turns * 2.0f) + 5) - 1.0f;
                pts[k] = ui.at(x + 12 + (w - 32) * u, py + ph * 0.5f - (u < delay ? 0.0f : s * depth) * ph * 0.42f);
            }
            ui.path(pts, 90, c, 2.5f, 5.0f);
            cells({first, first + 1, first + 2, first + 3}, x + 4, py + ph + 2, w - 16, ly + each - py - ph - 4, c, each > 260 ? 200.0f : 110.0f);
        };
        for (int v = 0; v < 3; ++v) {
            const int vb = chip::sidVoiceBase(v);
            const std::string n = "VOICE " + std::to_string(v + 1);
            lfo((n + "  PITCH").c_str(), 8 + static_cast<float>(v) * w, y, voiceHues[v], vb + 43);
            lfo((n + "  PULSE WIDTH").c_str(), 8 + static_cast<float>(v) * w, y + each + 8, voiceHues[v], vb + 47);
        }
        lfo("FILTER  CUTOFF", 8 + 3.0f * w, y, N::green, gb + 9);
        ui.group("THE FILTER", 8 + 3.0f * w, y + each + 8, w - 8, each, N::green);
        cells({gb + 7, gb + 8}, 12 + 3.0f * w, y + each + 32, w - 16, each - 28, N::green);
    }
}

// ================================================================================================
// CZ: two lines of three envelopes each, what joins them, one of the envelopes to draw
// ================================================================================================
namespace {
/// @brief One of the CZ's 8 waveforms, as a little picture.
void czWave(const N& ui, int w, float x, float y, float wide, float tall, ImU32 col)
{
    ImVec2 pts[64];
    for (int i = 0; i < 64; ++i) {
        const float t = static_cast<float>(i) / 63.0f, u = std::fmod(t * 2.0f, 1.0f);
        float v = 0.0f;
        switch (w) {
        case 0: v = 1.0f - 2.0f * u; break;
        case 1: v = u < 0.5f ? 1.0f : -1.0f; break;
        case 2: v = u < 0.15f ? 1.0f : -1.0f; break;
        case 3: v = std::cos(t * 12.566f) * (u < 0.5f ? 1.0f : 0.6f); break;
        case 4: v = u < 0.5f ? 1.0f - 4.0f * u : -1.0f; break;
        case 5: v = std::cos(u * 25.0f) * (1.0f - u); break;
        case 6: v = std::cos(u * 25.0f) * (u < 0.5f ? 2.0f * u : 2.0f - 2.0f * u); break;
        default: v = std::cos(u * 25.0f) * (u < 0.5f ? 1.0f : 2.0f - 2.0f * u); break;
        }
        pts[i] = ui.at(x + wide * t, y + tall * 0.5f - v * tall * 0.42f);
    }
    ui.path(pts, 64, col, 2.0f, 4.0f);
}
}  // namespace

void ChipView::drawCz(float top, float tall)
{
    const float foot = tall - 8.0f, h = foot - top;
    static constexpr ImU32 lines[2] = {N::pink, N::cyan}, envHues[3] = {N::yellow, N::green, N::orange};
    static constexpr const char* envNames[3] = {"DCO  PITCH", "DCW  BRIGHTNESS", "DCA  VOLUME"};
    // --- the left: which lines sound, how they meet
    const float left = 500.0f, bw = (left - 40.0f) / 4.0f, bh = std::clamp(h * 0.1f, 32.0f, 50.0f);
    ui.group("LINES", 8, top, left - 16, bh * 2.0f + 44.0f, N::white);
    static constexpr const char* lineNames[4] = {"1", "2", "1+2'", "1+1'"};
    for (int i = 0; i < 4; ++i)
        if (ui.button(lineNames[i], lineNames[i], 16 + static_cast<float>(i) * bw, top + 26, bw - 6, bh, N::white, knob(0) == i, 3.5f)) setKnob(0, i);
    const bool two = knob(0) >= 2;
    if (ui.button("ring", "RING", 16, top + 32 + bh, bw - 6, bh, N::violet, knob(1) != 0, 3.0f, two || knob(1))) setKnob(1, knob(1) ? 0 : 1);
    if (ui.button("noise", "NOISE", 16 + bw, top + 32 + bh, bw - 6, bh, N::violet, knob(2) != 0, 3.0f, two || knob(2))) setKnob(2, knob(2) ? 0 : 1);
    static constexpr const char* octaves[3] = {"OCT -1", "OCT 0", "OCT +1"};
    if (const int by = ui.stepper("octave", octaves[std::clamp(knob(3), 0, 2)], 16 + 2.0f * bw, top + 32 + bh, 2.0f * bw - 6, bh, N::white, 3.0f)) setKnob(3, std::clamp(knob(3) + by, 0, 2));
    const float y1 = top + bh * 2.0f + 52.0f, each = (foot - y1 - 8.0f) * 0.5f;
    ui.group(two ? "DETUNE  LINE 2 AGAINST LINE 1" : "DETUNE  (RING, NOISE AND THIS NEED TWO LINES)", 8, y1, left - 16, each, N::cyan);
    cells({4, 5, 6, 7}, 12, y1 + 22, left - 24, each - 24, N::cyan, 100.0f);
    ui.group("VIBRATO", 8, y1 + each + 8, left - 16, each, N::green);
    cells({8, 9, 10, 11}, 12, y1 + each + 30, left - 24, each - 32, N::green, 100.0f);
    // --- the two lines: their waves, their envelopes small; a tap opens one below
    const float w = (W - 8.0f - left) * 0.5f, lineH = std::clamp(h * 0.34f, 120.0f, 230.0f);
    const auto points = [&](int l, int e, float x, float y, float wide, float high, ImVec2* p) {
        const int eb = chip::czEnvBase(l, e), end = std::clamp(knob(eb + 17), 0, 7);
        float widths[8], total = 0.0f;
        for (int i = 0; i <= end; ++i) total += widths[i] = 12.0f + static_cast<float>(99 - knob(eb + i)) * 0.9f;
        const float scale = (wide - 20.0f) / std::max(total, 1.0f);
        float px = x + 10.0f;
        p[0] = ImVec2(px, y + high - 8.0f);
        for (int i = 0; i <= end; ++i) px += widths[i] * scale, p[i + 1] = ImVec2(px, y + high - 8.0f - (high - 16.0f) * static_cast<float>(knob(eb + 8 + i)) / 99.0f);
        return end;
    };
    for (int l = 0; l < 2; ++l) {
        const float x = left + static_cast<float>(l) * w;
        const bool heard = two ? (l == 0 || knob(0) == 2) : knob(0) == l;
        const ImU32 c = heard ? lines[l] : N::tint(N::dim, 0.7f);
        const int lb = chip::czLineBase(l);
        ui.group(l ? (heard ? "LINE 2" : "LINE 2  (NOT HEARD)") : (heard ? "LINE 1" : "LINE 1  (NOT HEARD)"), x, top, w - 8, lineH, c);
        const float waveW = 190.0f, wh = (lineH - 34.0f) * 0.5f;
        for (int k = 0; k < 2; ++k) {   // the two waves it plays in turn: a tap for the next
            const int count = k ? 9 : 8, now = std::clamp(knob(lb + k), 0, count - 1), shape = k ? now - 1 : now;
            const float wy = top + 26 + static_cast<float>(k) * (wh + 4);
            ImGui::PushID(l * 2 + k);
            if (ui.button("wave", "", x + 8, wy, waveW, wh, c, false)) setKnob(lb + k, (now + 1) % count);
            ImGui::PopID();
            if (shape >= 0) czWave(ui, shape, x + 16, wy + 4, waveW - 16, wh - 22, c);
            ui.write(shape >= 0 ? chip::czWaveformNames()[shape] : "NO SECOND", x + 12, wy + wh - 9, waveW - 8, 2.0f, N::white);
        }
        const float ew = (w - 24.0f - waveW) / 3.0f;
        for (int e = 0; e < 3; ++e) {
            const float ex = x + waveW + 14 + static_cast<float>(e) * ew;
            const bool shown = czLine == l && czEnv == e;
            ImGui::PushID(l * 8 + e);
            if (ui.button("env", "", ex, top + 26, ew - 6, lineH - 34, heard ? envHues[e] : c, shown)) czLine = l, czEnv = e;
            ImGui::PopID();
            ImVec2 p[9];
            const int end = points(l, e, ex, top + 48, ew - 6, lineH - 60, p);
            for (ImVec2& q : p) q = ui.at(q.x, q.y);
            ui.path(p, end + 2, shown ? N::white : heard ? envHues[e] : c, 2.5f, shown ? 5.0f : 0.0f);
            ui.write(e == 0 ? "PITCH" : e == 1 ? "BRIGHT" : "VOLUME", ex + 6, top + 38, ew - 16, 2.0f, N::white, -1);
        }
    }
    // --- the envelope chosen, to be drawn
    const ImU32 c = envHues[czEnv];
    const int eb = chip::czEnvBase(czLine, czEnv), sustain = knob(eb + 16);
    const float y = top + lineH + 8.0f, eh = foot - y;
    ui.group(("LINE " + std::to_string(czLine + 1) + "  " + envNames[czEnv] + "   DRAG A POINT: UP ITS LEVEL, SIDEWAYS ITS TIME").c_str(), left, y, W - 8 - left, eh, c);
    const float follow = czEnv > 0 ? 170.0f : 0.0f, stepsH = std::clamp(eh * 0.28f, 58.0f, 96.0f), gx = left + 8, gy = y + 26, gw = W - 24 - left - follow, gh = eh - 38 - stepsH;
    if (czEnv > 0) cell(chip::czLineBase(czLine) + 1 + czEnv, W - 12 - follow, gy, follow - 4, eh - 32, c, czEnv == 1 ? "HIGH=DARK" : "HIGH=SHORT");
    ui.fill(gx, gy, gw, gh, bed);
    for (int k = 1; k < 4; ++k) ui.line(gx, gy + gh * static_cast<float>(k) / 4.0f, gx + gw, gy + gh * static_cast<float>(k) / 4.0f, N::tint(c, 0.12f), 1.0f);
    ImVec2 p[9];
    const int end = points(czLine, czEnv, gx, gy, gw, gh, p);
    float total = 0.0f;
    for (int i = 0; i <= end; ++i) total += 12.0f + static_cast<float>(99 - knob(eb + i)) * 0.9f;
    const float scale = (gw - 20.0f) / std::max(total, 1.0f);
    ImVec2 screen[9];
    for (int i = 0; i <= end + 1; ++i) screen[i] = ui.at(p[i].x, p[i].y);
    ui.path(screen, end + 2, c, 3.0f, 8.0f);
    for (int i = 0; i <= end; ++i) {
        const ImVec2 q = p[i + 1];
        ImGui::PushID(100 + i);
        ImGui::SetCursorScreenPos(ui.at(q.x - 22, q.y - 22));
        ImGui::InvisibleButton("pt", ImVec2(ui.across(44), ui.px(44)));
        const widgets::touch::Hold hand = widgets::touch::hold();
        const bool held = hand.held;
        if (held) {
            const ImVec2 m = ui.under(hand.pos);
            setKnob(eb + 8 + i, std::clamp(static_cast<int>(std::lround((gy + gh - 8.0f - m.y) / (gh - 16.0f) * 99.0f)), 0, 99));
            const float dx = hand.delta.x / std::max(1e-3f, ui.across(1.0f));
            if (dx != 0.0f) setKnob(eb + i, std::clamp(knob(eb + i) - static_cast<int>(std::lround(dx / scale / 0.9f)), 0, 99));
        }
        ImGui::PopID();
        const bool holds = i + 1 == sustain;
        if (holds) ui.line(q.x, gy, q.x, gy + gh, N::tint(N::white, 0.4f), 2.0f);
        ui.dl->AddCircleFilled(ui.at(q.x, q.y), ui.px(held ? 11.0f : 8.0f), holds ? N::white : c);
        if (held) ui.write("R" + std::to_string(knob(eb + i)) + " L" + std::to_string(knob(eb + 8 + i)), q.x - 60, q.y < gy + 40 ? q.y + 26 : q.y - 22, 120, 2.5f, N::white, 0, 4.0f);
    }
    ui.frame(gx, gy, gw, gh, N::tint(c, 0.5f), 1.0f);
    const float sw = gw / 8.0f, sy = gy + gh + 6;
    for (int i = 0; i < 8; ++i) {   // each step's numbers, whether it holds there, whether it ends
        const float x = gx + static_cast<float>(i) * sw;
        const bool in = i <= end;
        char word[24];
        std::snprintf(word, sizeof word, "%d R%02d L%02d", i + 1, knob(eb + i), knob(eb + 8 + i));
        ui.write(word, x, sy + 9, sw - 4, 2.0f, in ? N::white : N::tint(N::dim, 0.5f));
        ImGui::PushID(200 + i);
        if (ui.button("sus", "HOLD", x, sy + 20, sw * 0.5f - 3, stepsH - 22, N::white, sustain == i + 1, 2.0f)) setKnob(eb + 16, sustain == i + 1 ? 0 : i + 1);
        if (ui.button("end", "END", x + sw * 0.5f, sy + 20, sw * 0.5f - 6, stepsH - 22, N::red, end == i, 2.0f)) setKnob(eb + 17, i);
        ImGui::PopID();
    }
}

// ================================================================================================
// ESQ-1: its own panel, the keys where the machine has them
// ================================================================================================
void ChipView::drawPanel(chip::Chip& machine, const chip::Chip::PanelText& text, ImVec2 pos, ImVec2 size)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    N px;   // units that are pixels
    px.dl = d;
    const float gap = Theme::px(8.0f), fs = Theme::px(11.0f);
    constexpr ImU32 red = N::red, cyan = N::cyan, cap = N::violet;
    const float dot = std::max(2.0f, std::floor(Theme::px(2.0f)));
    const auto plate = [&](ImVec2 a, ImVec2 b, ImU32 c) { px.box(a.x, a.y, b.x - a.x, b.y - a.y, c); };
    // a key: its light on while it is held
    const auto key = [&](const char* label, int code, ImVec2 p, ImVec2 s, ImU32 c) {
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(code);
        ImGui::InvisibleButton("k", ImVec2(s.x, s.y + fs + 6.0f));
        const widgets::touch::Hold hand = widgets::touch::hold();
        if (hand.began) machine.panelButton(code, true);
        if (hand.ended) machine.panelButton(code, false);
        const bool down = hand.held;
        ImGui::PopID();
        px.box(p.x, p.y, s.x, s.y + fs + 6.0f, c, down);
        px.write(*label ? label : "-", p.x + 3.0f, p.y + (s.y + fs + 6.0f) * 0.5f, s.x - 6.0f, dot, down ? N::white : N::mix(c, N::white, 0.35f));
    };
    // a vertical slider or wheel: sends its position as the machine's analog input
    const auto slider = [&](const char* id, const char* label, int which, ImVec2 p, ImVec2 s, float& v, bool wheel) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton(id, s);
        const widgets::touch::Hold hand = widgets::touch::hold();
        if (hand.held) {
            v = std::clamp(1.0f - (hand.pos.y - p.y) / s.y, 0.0f, 1.0f);
            machine.panelAnalog(which, v);
        } else if (wheel && which == 1 && hand.ended) {   // the pitch wheel springs back
            v = 0.5f;
            machine.panelAnalog(which, v);
        }
        plate(p, ImVec2(p.x + s.x, p.y + s.y), N::yellow);
        const float y = p.y + s.y * (1.0f - v);
        if (wheel) {
            for (int i = 0; i < 9; ++i) {
                const float yy = p.y + s.y * (i + 0.5f) / 9.0f + (v - 0.5f) * Theme::px(18.0f);
                if (yy > p.y && yy < p.y + s.y) d->AddLine(ImVec2(p.x + 3.0f, yy), ImVec2(p.x + s.x - 3.0f, yy), N::tint(N::yellow, 0.5f), 2.0f);
            }
        } else {
            d->AddRectFilled(ImVec2(p.x - 4.0f, y - Theme::px(9.0f)), ImVec2(p.x + s.x + 4.0f, y + Theme::px(9.0f)), IM_COL32(40, 30, 90, 255));
            d->AddLine(ImVec2(p.x - 4.0f, y), ImVec2(p.x + s.x + 4.0f, y), red, 2.0f);
        }
        px.write(label, p.x - gap, p.y + s.y + 6.0f + fs * 0.5f, s.x + gap * 2.0f, dot, N::yellow);
    };

    // --- left: the data entry slider, the pitch and mod wheels ----------------------------------
    const float lw = Theme::px(150.0f);
    plate(ImVec2(pos.x + gap, pos.y + gap), ImVec2(pos.x + lw, pos.y + size.y - gap), N::yellow);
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
        key("", 0x10 + i, ImVec2(x, pos.y + gap), ImVec2(charW * 4.0f, softH), cyan);
        key("", 0x15 + i, ImVec2(x, d1.y + gap * 0.5f), ImVec2(charW * 4.0f, softH), cyan);
    }
    d->AddRectFilled(d0, d1, bed);
    px.frame(d0.x, d0.y, d1.x - d0.x, d1.y - d0.y, cyan, 2.0f, 8.0f);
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
    for (int i = 0; i < 10; ++i) key(lower[i].label, lower[i].code, ImVec2(d0.x + i * (bw + gap), by), ImVec2(bw, bh), i == 9 ? red : cap);
    key("DATA -", 0x0e, ImVec2(d0.x, by + bh + fs + Theme::px(22.0f)), ImVec2(bw * 2.0f, bh), N::yellow);
    key("DATA +", 0x0d, ImVec2(d0.x + 2.0f * (bw + gap), by + bh + fs + Theme::px(22.0f)), ImVec2(bw * 2.0f, bh), N::yellow);

    // --- right: the red block of programming keys, the system and sequencer keys ------------------
    const float rx = d1.x + gap * 3.0f, rw = pos.x + size.x - gap - rx;
    const float kw = (rw - 8.0f * gap) / 7.0f, kh = Theme::px(24.0f), rowStep = kh + fs + Theme::px(18.0f);
    const ImVec2 r0(rx - gap, pos.y + gap), r1(pos.x + size.x - gap, pos.y + gap + 3.0f * rowStep + gap);
    plate(r0, r1, red);
    const K redKeys[3][7] = {
        {{"OSC 1", 0x28}, {"OSC 2", 0x29}, {"OSC 3", 0x2a}, {"FILTER", 0x31}, {"MODES", 0x35}, {"SPLIT", 0x36}, {"MASTER", 0x1c}},
        {{"DCA 1", 0x2c}, {"DCA 2", 0x2d}, {"DCA 3", 0x2e}, {"DCA 4", 0x34}, {"MIDI", 0x24}, {"CONTROL", 0x25}, {"STORAGE", 0x20}},
        {{"LFO 1", 0x1a}, {"LFO 2", 0x2f}, {"LFO 3", 0x30}, {"ENV 1", 0x2b}, {"ENV 2", 0x1b}, {"ENV 3", 0x33}, {"ENV 4", 0x32}},
    };
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 7; ++c) key(redKeys[r][c].label, redKeys[r][c].code, ImVec2(rx + c * (kw + gap), r0.y + gap + r * rowStep), ImVec2(kw, kh), r == 0 ? N::pink : r == 1 ? N::orange : N::green);
    const float sy = r1.y + gap * 2.0f;
    plate(ImVec2(rx - gap, sy), ImVec2(pos.x + size.x - gap, sy + rowStep + gap), cap);
    const K seqKeys[7] = {{"RECORD", 0x1f}, {"PLAY", 0x27}, {"STOP/CONT", 0x23}, {"LOCATE", 0x26}, {"EDIT", 0x21}, {"MIX", 0x22}, {"SELECT", 0x1e}};
    for (int c = 0; c < 7; ++c) key(seqKeys[c].label, seqKeys[c].code, ImVec2(rx + c * (kw + gap), sy + gap), ImVec2(kw, kh), c < 3 ? red : cap);
    px.write("THE MACHINE'S OWN SYSTEM: EDIT WITH ITS KEYS AND THE DATA SLIDER", rx, sy + rowStep + gap * 2.0f + fs, pos.x + size.x - rx - gap, dot, N::dim, -1);
}
