#include "PartialsPanel.hpp"

#include "Additive.hpp"
#include "Engine.hpp"
#include "Parameters.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstdio>

namespace {
constexpr float pi = 3.14159265f;
using A = Additive;
const ImU32 face = IM_COL32(26, 24, 40, 255);
const ImU32 well = IM_COL32(12, 11, 22, 255);
const ImU32 ink = IM_COL32(214, 210, 240, 255);
const ImU32 dim = IM_COL32(120, 114, 160, 255);

ImU32 hsv(float h, float s, float v, int a = 255)
{
    float r, g, b;
    ImGui::ColorConvertHSVtoRGB(h, s, v, r, g, b);
    return IM_COL32(static_cast<int>(r * 255), static_cast<int>(g * 255), static_cast<int>(b * 255), a);
}

/// @brief What a knob's value means, for under it.
std::string valueText(int k, float v, const Additive& a)
{
    char t[32];
    switch (k) {
    case A::partials: std::snprintf(t, sizeof t, "%d", a.partialCount()); break;
    case A::tilt: std::snprintf(t, sizeof t, "1/n^%.2f", static_cast<double>(v * 2.0f)); break;
    case A::oddEven: std::snprintf(t, sizeof t, v < 0.45f ? "ODD %.0f%%" : v > 0.55f ? "EVEN %.0f%%" : "BOTH", static_cast<double>(std::fabs(v - 0.5f) * 200.0f)); break;
    case A::stretch: std::snprintf(t, sizeof t, "%+.0f c", static_cast<double>(Additive::stretchCents(v))); break;
    case A::combFreq: std::snprintf(t, sizeof t, "1/%.1f", static_cast<double>(1.0f / (0.02f + v * 0.48f))); break;
    case A::formant: std::snprintf(t, sizeof t, "%.0f Hz", static_cast<double>(Additive::formantHz(v))); break;
    case A::attack: std::snprintf(t, sizeof t, "%.2f s", static_cast<double>(Additive::attackSeconds(v))); break;
    case A::decay: std::snprintf(t, sizeof t, "%.2f s", static_cast<double>(Additive::decaySeconds(v))); break;
    case A::release: std::snprintf(t, sizeof t, "%.2f s", static_cast<double>(Additive::releaseSeconds(v))); break;
    case A::shimmerRate: std::snprintf(t, sizeof t, "%.2f Hz", static_cast<double>(Additive::shimmerHz(v))); break;
    case A::vibratoRate: std::snprintf(t, sizeof t, "%.1f Hz", static_cast<double>(Additive::vibratoHz(v))); break;
    default: std::snprintf(t, sizeof t, "%.0f%%", static_cast<double>(v * 100.0f)); break;
    }
    return t;
}
}  // namespace

float PartialsPanel::hueOf(float hz)
{
    if (hz <= 0.0f) return 0.0f;
    float pc = std::fmod(12.0f * std::log2(hz / 440.0f) + 9.0f, 12.0f);   // 0 = C
    if (pc < 0.0f) pc += 12.0f;
    return pc / 12.0f;
}

Parameter* PartialsPanel::p(const std::string& key) const { return params.find("partials.1." + key); }

void PartialsPanel::drawSpectrum(ImVec2 pos, ImVec2 size)
{
    // a bar a partial, its height its level (in dB, 60 down to the floor), its colour its pitch class
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const Additive& a = engine.partials();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), well, Theme::px(6));
    const float pad = Theme::px(10), base = pos.y + size.y - Theme::px(22);
    const int count = a.partialCount();
    const float f0 = a.fundamentalShown();
    const float bw = (size.x - 2 * pad) / static_cast<float>(count);
    for (int db = 0; db <= 60; db += 20) {   // the grid
        const float y = base - (size.y - Theme::px(40)) * (1.0f - static_cast<float>(db) / 60.0f);
        dl->AddLine(ImVec2(pos.x + pad, y), ImVec2(pos.x + size.x - pad, y), IM_COL32(40, 38, 64, 255), 1.0f);
        char t[8];
        std::snprintf(t, sizeof t, "-%d", db);
        if (db > 0) dl->AddText(ImVec2(pos.x + pad + Theme::px(2), y - Theme::px(14)), dim, t);
    }
    for (int n = 0; n < count; ++n) {
        const float lv = a.partialShown(n);
        if (lv <= 0.001f) continue;
        const float db = std::clamp(1.0f + 20.0f * std::log10(lv) / 60.0f, 0.0f, 1.0f);
        const float h = (size.y - Theme::px(40)) * db;
        const float x0 = pos.x + pad + bw * static_cast<float>(n);
        const ImU32 col = hsv(hueOf(f0 * static_cast<float>(n + 1)), 0.7f, 0.5f + 0.5f * db);
        dl->AddRectFilled(ImVec2(x0 + bw * 0.12f, base - h), ImVec2(x0 + bw * 0.88f, base), col, std::min(Theme::px(3), bw * 0.3f));
    }
    // the partial numbers along the bottom, and what sounds
    for (int n = 1; n <= count; n *= 2) {
        char t[8];
        std::snprintf(t, sizeof t, "%d", n);
        dl->AddText(ImVec2(pos.x + pad + bw * (static_cast<float>(n) - 0.5f) - Theme::px(4), base + Theme::px(4)), dim, t);
    }
    char line[64];
    if (f0 > 0.0f) std::snprintf(line, sizeof line, "%.1f Hz   %d VOICE%s   %d PARTIALS", static_cast<double>(f0), a.voicesSounding(), a.voicesSounding() == 1 ? "" : "S", count);
    else std::snprintf(line, sizeof line, "%d PARTIALS - PLAY THE KEYS", count);
    ImFont* mono = Theme::mono ? Theme::mono : ImGui::GetFont();
    dl->AddText(mono, Theme::px(16), ImVec2(pos.x + size.x - pad - mono->CalcTextSizeA(Theme::px(16), 1e9f, 0, line).x, pos.y + Theme::px(8)), ink, line);
    dl->AddText(ImVec2(pos.x + pad, pos.y + Theme::px(6)), ink, "SPECTRUM");
}

void PartialsPanel::drawShapes(ImVec2 pos, ImVec2 size)
{
    // as the Zero will draw them: a polygon a partial on a sunflower spiral
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const Additive& a = engine.partials();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(4, 4, 10, 255), Theme::px(6));
    dl->PushClipRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), true);
    const ImVec2 c(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
    const int count = a.partialCount();
    const float f0 = a.fundamentalShown();
    const float reach = std::min(size.x, size.y) * 0.46f;
    const float t = static_cast<float>(clock);
    for (int n = count - 1; n >= 0; --n) {   // the fundamental last, on top in the middle
        const float lv = a.partialShown(n);
        if (lv <= 0.002f) continue;
        const float r = reach * std::sqrt((static_cast<float>(n) + 0.5f) / static_cast<float>(count));
        const float ang = static_cast<float>(n) * 2.39996f + t * 0.05f;   // the golden angle
        const ImVec2 at(c.x + std::cos(ang) * r, c.y + std::sin(ang) * r);
        const int sides = 3 + n % 6;
        const float rad = reach * 0.22f * std::sqrt(lv) / (1.0f + static_cast<float>(n) * 0.04f);
        const float spin = t * (0.2f + 0.6f * std::log2(static_cast<float>(n) + 1.0f)) * (n & 1 ? -1.0f : 1.0f);
        ImVec2 pts[8];
        for (int s = 0; s < sides; ++s) {
            const float q = spin + 2.0f * pi * static_cast<float>(s) / static_cast<float>(sides);
            pts[s] = ImVec2(at.x + std::cos(q) * rad, at.y + std::sin(q) * rad);
        }
        const float hue = hueOf((f0 > 0.0f ? f0 : 110.0f) * static_cast<float>(n + 1));
        dl->AddConvexPolyFilled(pts, sides, hsv(hue, 0.75f, 0.9f, static_cast<int>(60 + 150 * std::sqrt(lv))));
        dl->AddPolyline(pts, sides, hsv(hue, 0.4f, 1.0f, 220), Theme::px(1.5f), ImDrawFlags_Closed);
    }
    dl->PopClipRect();
    dl->AddText(ImVec2(pos.x + Theme::px(10), pos.y + Theme::px(6)), ink, "SHAPES  (THE ZERO'S VIEW)");
}

void PartialsPanel::knobRow(const char* title, const int* knobs, int count, ImVec2 pos, ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const Additive& a = engine.partials();
    dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(70, 64, 110, 255), Theme::px(6), Theme::px(1.5f));
    const ImVec2 ts = ImGui::CalcTextSize(title);
    dl->AddRectFilled(ImVec2(pos.x + Theme::px(12), pos.y - ts.y * 0.5f), ImVec2(pos.x + Theme::px(20) + ts.x, pos.y + ts.y * 0.5f), face);
    dl->AddText(ImVec2(pos.x + Theme::px(16), pos.y - ts.y * 0.5f), ink, title);
    const float cw = size.x / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        const int k = knobs[i];
        Parameter* q = p(Additive::spec(k).key);
        if (!q) continue;
        float v = q->value();
        ImGui::SetCursorScreenPos(ImVec2(pos.x + cw * static_cast<float>(i), pos.y + Theme::px(8)));
        ImGui::PushID(k);
        const std::string text = valueText(k, v, a);
        if (widgets::knob("k", ImVec2(cw, size.y - Theme::px(12)), &v, Additive::spec(k).name, text.c_str(),
                          k == A::feedback ? widgets::KnobStyle::red : widgets::KnobStyle::dark))
            q->set(v);
        ImGui::PopID();
    }
}

void PartialsPanel::drawKeys(ImVec2 pos, ImVec2 size)
{
    // two octaves from C<octave>; HOLD latches
    Additive& a = engine.partials();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    static constexpr bool black[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
    static constexpr int whiteOf[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
    const int base = 12 * (octave + 1), keys = 25;
    const float ww = size.x / 15.0f;
    const auto keyRect = [&](int k, ImVec2& p0, ImVec2& p1) {
        const int n = k % 12, o = k / 12;
        const float wx = pos.x + ww * static_cast<float>(o * 7 + whiteOf[n]);
        if (black[n]) { p0 = ImVec2(wx + ww * 0.68f, pos.y); p1 = ImVec2(wx + ww * 1.32f, pos.y + size.y * 0.6f); }
        else { p0 = ImVec2(wx + 1, pos.y); p1 = ImVec2(wx + ww - 1, pos.y + size.y); }
    };
    for (int pass = 0; pass < 2; ++pass)
        for (int k = 0; k < keys; ++k) {
            if (black[k % 12] != (pass == 1)) continue;
            ImVec2 p0, p1;
            keyRect(k, p0, p1);
            const int note = base + k;
            const bool lit = latched[static_cast<std::size_t>(note)] || pressed == note;
            const ImU32 col = black[k % 12] ? (lit ? IM_COL32(150, 120, 255, 255) : IM_COL32(20, 18, 30, 255))
                                            : (lit ? IM_COL32(190, 170, 255, 255) : IM_COL32(232, 230, 244, 255));
            dl->AddRectFilled(p0, p1, col, Theme::px(4));
            dl->AddRect(p0, p1, IM_COL32(40, 36, 60, 255), Theme::px(4));
            if (k % 12 == 0) {
                char t[8];
                std::snprintf(t, sizeof t, "C%d", octave + k / 12);
                dl->AddText(ImVec2(p0.x + Theme::px(4), p1.y - Theme::px(20)), IM_COL32(80, 76, 110, 255), t);
            }
        }
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("keys", size);
    int hit = -1;
    if (ImGui::IsItemActive()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        for (int pass = 1; pass >= 0 && hit < 0; --pass)   // the black keys over the white
            for (int k = 0; k < keys; ++k) {
                if (black[k % 12] != (pass == 1)) continue;
                ImVec2 p0, p1;
                keyRect(k, p0, p1);
                if (m.x >= p0.x && m.x < p1.x && m.y >= p0.y && m.y < p1.y) { hit = base + k; break; }
            }
    }
    if (hold) {
        if (ImGui::IsItemActivated() && hit >= 0) {
            bool& l = latched[static_cast<std::size_t>(hit)];
            l = !l;
            if (l) a.noteOn(hit, 100); else a.noteOff(hit);
        }
        return;
    }
    if (hit != pressed) {
        if (pressed >= 0) a.noteOff(pressed);
        if (hit >= 0) a.noteOn(hit, 100);
        pressed = hit;
    }
}

void PartialsPanel::draw(ImVec2 pos, ImVec2 size)
{
    clock += static_cast<double>(ImGui::GetIO().DeltaTime);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Additive& a = engine.partials();
    const float pad = Theme::px(10), gap = Theme::px(8), rowH = Theme::px(36);
    float x = pos.x;
    const float y = pos.y;
    ImGui::PushID("partials");
    // a chord held for the screenshots (GROOVECAN_PARTIALS_DEMO)
    if (!demoDone && std::getenv("GROOVECAN_PARTIALS_DEMO")) {
        demoDone = true;
        if (Parameter* on = p("on")) on->set(1.0f);
        a.on.store(true);
        hold = true;
        for (int n : {45, 52, 57, 61}) { latched[static_cast<std::size_t>(n)] = true; a.noteOn(n, 100); }
    }
    // on the page: POWER, HOLD, the octave
    if (Parameter* on = p("on")) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::button("on", on->boolValue() ? "ON" : "OFF", ImVec2(Theme::px(90), rowH), on->boolValue())) on->set(on->boolValue() ? 0.0f : 1.0f);
        x += Theme::px(90) + gap;
    }
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::button("hold", "HOLD", ImVec2(Theme::px(90), rowH), hold)) {
        hold = !hold;
        if (!hold) {   // let go of what was latched
            for (int n = 0; n < 128; ++n)
                if (latched[static_cast<std::size_t>(n)]) { a.noteOff(n); latched[static_cast<std::size_t>(n)] = false; }
        }
        if (pressed >= 0) { a.noteOff(pressed); pressed = -1; }
    }
    x += Theme::px(90) + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::button("octdown", "OCT -", ImVec2(Theme::px(80), rowH), false)) octave = std::max(0, octave - 1);
    x += Theme::px(80) + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::button("octup", "OCT +", ImVec2(Theme::px(80), rowH), false)) octave = std::min(7, octave + 1);
    x += Theme::px(80) + gap;
    char t[48];
    std::snprintf(t, sizeof t, "KEYS FROM C%d   MIDI: DRONE CH 3", octave);
    dl->AddText(ImVec2(x + gap, y + rowH * 0.5f - ImGui::GetTextLineHeight() * 0.5f), Theme::ink(Theme::labelAlpha), t);

    // the panel: dark, its widgets in light ink
    const ImVec2 fp(pos.x, y + rowH + gap), fs(size.x, pos.y + size.y - (y + rowH + gap));
    dl->AddRectFilled(fp, ImVec2(fp.x + fs.x, fp.y + fs.y), face, Theme::px(10));
    Theme::PaletteScope palette(ImGui::ColorConvertU32ToFloat4(ink), ImGui::ColorConvertU32ToFloat4(face));
    pos = fp;
    size = fs;
    const float y0 = pos.y + pad - rowH - gap;   // so the rows below start at the panel's top
    // the pictures, the knobs, the keys
    const float inner = size.x - 2 * pad;
    const float keysH = std::min(Theme::px(130), size.y * 0.16f);
    const float knobH = std::min(Theme::px(150), size.y * 0.18f);
    const float top = y0 + rowH + gap;
    const float picH = pos.y + size.y - pad - keysH - 2 * (knobH + gap * 2) - gap - top;
    drawSpectrum(ImVec2(pos.x + pad, top), ImVec2(inner * 0.62f, picH));
    drawShapes(ImVec2(pos.x + pad + inner * 0.62f + gap, top), ImVec2(inner * 0.38f - gap, picH));
    static constexpr int spectrumKnobs[] = {A::partials, A::tilt, A::oddEven, A::stretch, A::combFreq, A::comb, A::formant, A::formantDepth, A::bright, A::volume};
    static constexpr int motionKnobs[] = {A::damp, A::shimmer, A::shimmerRate, A::vibrato, A::vibratoRate, A::spread, A::feedback};
    static constexpr int envKnobs[] = {A::attack, A::decay, A::sustain, A::release};
    const float k1 = top + picH + gap * 2;
    knobRow("SPECTRUM", spectrumKnobs, 10, ImVec2(pos.x + pad, k1), ImVec2(inner, knobH));
    const float k2 = k1 + knobH + gap * 2;
    const float mw = inner * 7.0f / 11.0f;
    knobRow("MOTION", motionKnobs, 7, ImVec2(pos.x + pad, k2), ImVec2(mw - gap, knobH));
    knobRow("ENVELOPE", envKnobs, 4, ImVec2(pos.x + pad + mw, k2), ImVec2(inner - mw, knobH));
    drawKeys(ImVec2(pos.x + pad, pos.y + size.y - pad - keysH), ImVec2(inner, keysH));
    ImGui::PopID();
}
