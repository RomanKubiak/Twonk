#include "PartialsPanel.hpp"

#include "Additive.hpp"
#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "CONTROL/QwiicDevices.hpp"
#include "ThermalPicture.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "MIDI/LiveKeys.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "NOTES/KeyArp.hpp"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstdio>

/// @file PartialsPanel.cpp
/// @brief PARTIALS drawn: the spectrum, the shapes, the camera, the keys (PartialsPanel.hpp).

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
    // as the C2 draws them (eyes/shaders/partials.frag): a dot a partial on a log spiral, one turn
    // an octave, its brightness the partial's level in dB; the grabber reads the same spots back
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const Additive& a = engine.partials();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(4, 4, 10, 255), Theme::px(6));
    dl->PushClipRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), true);
    const float h = size.y, aspect = size.x / size.y;
    const float f0 = a.fundamentalShown() > 0.0f ? a.fundamentalShown() : 110.0f;
    auto place = [&](float n) {
        float x, y;
        Additive::videoSpot(static_cast<int>(n), aspect, 0.0f, x, y);
        return ImVec2(pos.x + x * size.x, pos.y + y * h);
    };
    // the spiral, faint
    ImVec2 line[256];
    for (int i = 0; i < 256; ++i) {
        const float o = 5.0f * static_cast<float>(i) / 255.0f;
        const float r = (0.06f + 0.076f * o) * h, ang = 6.2831853f * o;
        line[i] = ImVec2(pos.x + 0.5f * size.x + r * std::sin(ang), pos.y + 0.5f * h - r * std::cos(ang));
    }
    dl->AddPolyline(line, 256, IM_COL32(40, 40, 70, 255), Theme::px(1.0f), 0);
    const int count = std::min(a.partialCount(), Additive::videoPartials);
    for (int n = 1; n <= count; ++n) {
        const float lv = a.partialShown(n - 1);
        if (lv <= 0.001f) continue;
        const float db = std::clamp(1.0f + 20.0f * std::log10(lv) / 60.0f, 0.0f, 1.0f);
        const ImVec2 at = place(static_cast<float>(n));
        const float hue = hueOf(f0 * static_cast<float>(n));
        dl->AddCircleFilled(at, 0.022f * h * 1.6f, hsv(hue, 0.8f, 1.0f, static_cast<int>(70 * db)));
        dl->AddCircleFilled(at, 0.016f * h, IM_COL32(255, 255, 255, static_cast<int>(255 * db)));
    }
    dl->PopClipRect();
    dl->AddText(ImVec2(pos.x + Theme::px(10), pos.y + Theme::px(6)), ink, "SPIRAL  (THE C2'S VIEW)");
}

void PartialsPanel::drawThermal(ImVec2 pos, ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const Additive& a = engine.partials();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(4, 4, 10, 255), Theme::px(6));
    dl->AddText(ImVec2(pos.x + Theme::px(10), pos.y + Theme::px(6)), ink, "THERMAL CAMERA");
    if (!qwiic || !qwiic->picture(picture, pictureSeen)) {
        dl->AddText(ImVec2(pos.x + Theme::px(10), pos.y + Theme::px(30)), dim, "NOT CONNECTED (I2C 0x69): THE PARTIALS PLAY AS SET");
        return;
    }
    float low, high;
    thermal::range(picture, low, high);
    constexpr int n = ThermalPartials::side;
    const float top = pos.y + Theme::px(28);
    const float cell = std::floor(std::min(size.x - Theme::px(20), pos.y + size.y - Theme::px(8) - top) / static_cast<float>(n));
    const ImVec2 at(pos.x + (size.x - cell * static_cast<float>(n)) * 0.5f, top);
    const float f0 = a.fundamentalShown() > 0.0f ? a.fundamentalShown() : 110.0f;
    const int count = a.partialCount();
    const float ts = std::min(Theme::px(13), cell * 0.42f);
    for (int k = 0; k < ThermalPartials::count; ++k) {
        const int px = ThermalPartials::pixelOf(k);
        const ImVec2 c(at.x + cell * static_cast<float>(px % n), at.y + cell * static_cast<float>(px / n));
        const ImVec2 d(c.x + cell - Theme::px(2), c.y + cell - Theme::px(2));
        const float t = picture[static_cast<std::size_t>(px)];
        dl->AddRectFilled(c, d, thermal::colour(t, low, high), Theme::px(3));
        // what sounds: a frame in the partial's pitch class, as bright as it is loud
        const float lv = a.partialShown(k);
        if (lv > 0.001f) {
            const float db = std::clamp(1.0f + 20.0f * std::log10(lv) / 60.0f, 0.0f, 1.0f);
            dl->AddRect(c, d, hsv(hueOf(f0 * static_cast<float>(k + 1)), 0.75f, 1.0f, static_cast<int>(255 * db)), Theme::px(3), Theme::px(3));
        }
        char num[8];
        std::snprintf(num, sizeof num, "%d", k + 1);
        const bool bright = (t - low) / (high - low) > 0.7f;
        const int alpha = k < count ? 255 : 90;   // past PARTIALS' knob: not played
        dl->AddText(ImGui::GetFont(), ts, ImVec2(c.x + Theme::px(5), c.y + Theme::px(4)), bright ? IM_COL32(20, 10, 20, alpha) : IM_COL32(214, 210, 240, alpha), num);
    }
    char text[40];
    std::snprintf(text, sizeof text, "%.1f - %.1f \xc2\xb0" "C", static_cast<double>(low), static_cast<double>(*std::max_element(picture.begin(), picture.end())));
    dl->AddText(ImVec2(pos.x + size.x - Theme::px(10) - ImGui::CalcTextSize(text).x, pos.y + Theme::px(6)), dim, text);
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
    // C0 up, two octaves and a C shown (< > move them); HOLD latches; a MIDI controller playing
    // PARTIALS lights its keys
    Additive& a = engine.partials();
    View::LiveTarget me;
    me.kind = View::LiveTarget::instrument;
    me.target = Seq1601::partials;
    std::bitset<128> lit = live::playing(me) ? live::heldNotes() : std::bitset<128>();
    for (int n = 0; n < 128; ++n)
        if (latched[static_cast<std::size_t>(n)]) lit.set(static_cast<std::size_t>(n));
    KeyArp& arp = KeyArp::of(me.target);
    const widgets::KeyboardResult r = widgets::arpKeyboard("keys", pos, size, keys, lit, arp);
    if (arp.takes()) {   // the arp plays the keys
        if (pressed >= 0) { a.noteOff(pressed); pressed = -1; }
        return;
    }
    if (hold) {
        if (r.down >= 0) {
            bool& l = latched[static_cast<std::size_t>(r.down)];
            l = !l;
            if (l) a.noteOn(r.down, 100); else a.noteOff(r.down);
        }
        return;
    }
    const int hit = keys.pointer;
    if (hit != pressed) {
        if (pressed >= 0) a.noteOff(pressed);
        if (hit >= 0) a.noteOn(hit, 100);
        pressed = hit;
    }
}

void PartialsPanel::draw(ImVec2 pos, ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Additive& a = engine.partials();
    const float pad = Theme::px(10), gap = Theme::px(8), rowH = Theme::px(36);
    float x = pos.x;
    const float y = pos.y;
    ImGui::PushID("partials");
    // a chord held for the screenshots (TWONK_PARTIALS_DEMO)
    if (!demoDone && std::getenv("TWONK_PARTIALS_DEMO")) {
        demoDone = true;
        if (Parameter* on = p("on")) on->set(1.0f);
        a.on.store(true);
        if (std::getenv("TWONK_THERMAL_DEMO")) {
            if (Parameter* s = p("source")) s->set(1.0f);
            if (Parameter* d = p("feedback")) d->set(1.0f);
        }
        hold = true;
        for (int n : {45, 52, 57, 61}) { latched[static_cast<std::size_t>(n)] = true; a.noteOn(n, 100); }
    }
    // on the page: POWER, HOLD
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
    // where the levels come from (FEEDBACK is how far): the C2's picture, or the thermal camera
    Parameter* source = p("source");
    const bool heat = source && source->intValue() == 1;
    if (source) {
        for (int i = 0; i < 2; ++i) {
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            ImGui::PushID(i);
            if (widgets::button("source", i == 0 ? "LEVELS: VIDEO" : "LEVELS: THERMAL", ImVec2(Theme::px(150), rowH), (source->intValue() == 1) == (i == 1))) {
                source->set(static_cast<float>(i));
                Parameter* depth = p("feedback");   // chosen with FEEDBACK down it would do nothing
                if (i == 1 && depth && depth->value() < 0.01f) depth->set(1.0f);
            }
            ImGui::PopID();
            x += Theme::px(150) + gap;
        }
    }
    const char* t = "MIDI: DRONE CH 3";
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
    const ImVec2 rightAt(pos.x + pad + inner * 0.62f + gap, top), rightSize(inner * 0.38f - gap, picH);
    if (heat) drawThermal(rightAt, rightSize);
    else drawShapes(rightAt, rightSize);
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
