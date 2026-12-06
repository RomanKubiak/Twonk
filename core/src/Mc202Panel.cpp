#include "Mc202Panel.hpp"

#include "Engine.hpp"
#include "Mc202.hpp"
#include "Parameters.hpp"
#include "Theme.hpp"
#include "Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// Laid out in a 2000 x 1000 space: the synth's row, the knobs' row, the notes, the keys.
namespace {
ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
const ImU32 panelGrey = IM_COL32(118, 120, 122, 255);
const ImU32 panelDark = IM_COL32(96, 98, 100, 255);
const ImU32 ink = IM_COL32(236, 238, 240, 255);
const ImU32 blueKey = IM_COL32(52, 128, 196, 255);
constexpr float pi = 3.14159265f;
using M = Mc202;

const char* noteName(int n)
{
    static char buf[8];
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    std::snprintf(buf, sizeof buf, "%d%s", n / 12 - 1, names[n % 12]);   // the unit shows the octave first: 3C
    return buf;
}

// the STEP keys: their step times (48 a quarter), and the GATE keys' share of the step
constexpr int stepTimes[9] = {192, 96, 48, 24, 12, 6, 32, 16, 8};
constexpr const char* stepNames[9] = {"1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T"};
constexpr float gateShares[5] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
constexpr const char* gateNames[5] = {"0 REST", "1 STACC", "2 NON LEG", "3 LEGATO", "4 TIE"};
}  // namespace

Parameter* Mc202Panel::p(int control) const { return params.find(std::string("mc202.1.") + Mc202::spec(control).key); }

void Mc202Panel::text(float x, float y, const char* s, float size, bool centred, ImU32 colour)
{
    ImFont* font = ImGui::GetFont();
    const ImVec2 ts = font->CalcTextSizeA(px(size), 1e9f, 0.0f, s);
    const ImVec2 c = at(x, y);
    dl->AddText(font, px(size), ImVec2(centred ? c.x - ts.x * 0.5f : c.x, c.y - ts.y * 0.5f), colour ? colour : ink, s);
}

void Mc202Panel::section(float x0, float x1, const char* title)
{
    // a section's name along the top, ruled under, a rule down its right edge
    text((x0 + x1) * 0.5f, 34, title, 30);
    dl->AddLine(at(x0 + 8, 58), at(x1 - 8, 58), ink, px(2.0f));
    dl->AddLine(at(x1, 16), at(x1, 360), ink, px(2.0f));
}

void Mc202Panel::slider(int control, float x, float y0, float y1, bool green, const char* label)
{
    Parameter* q = p(control);
    if (!q) return;
    float t = std::clamp(q->value(), 0.0f, 1.0f);
    // the scale's ticks either side, the slot, the cap
    const bool narrow = label && label[0] && !label[1];   // the ENV's A D S R: close together, ticks on the left
    for (int k = 0; k <= 10; ++k) {
        const float ty = y1 - (y1 - y0) * static_cast<float>(k) / 10.0f;
        dl->AddLine(at(x - (narrow ? 32 : 44), ty), at(x - (narrow ? 22 : 26), ty), ink, px(1.5f));
        if (!narrow) dl->AddLine(at(x + 26, ty), at(x + 44, ty), ink, px(1.5f));
    }
    // the narrow ones' frame and cap thinner, so four fit their section with their ticks between
    const float frame = narrow ? 17.0f : 22.0f, cap = narrow ? 19.0f : 24.0f;
    dl->AddRectFilled(at(x - frame, y0 - 26), at(x + frame, y1 + 26), panelDark, px(4));
    dl->AddRectFilled(at(x - 6, y0 - 16), at(x + 6, y1 + 16), rgb(16, 16, 18), px(3));
    ImGui::SetCursorScreenPos(at(x - cap - 4, y0 - 40));
    ImGui::PushID(control);
    ImGui::InvisibleButton("slider", ImVec2(px(2 * cap + 8), px(y1 - y0 + 80)));
    float dy = 0.0f;
    if (ImGui::IsItemActive()) dy = ImGui::GetIO().MouseDelta.y;
    else if (const widgets::touch::Finger* f = widgets::touch::drag()) dy = f->delta.y;
    if (dy != 0.0f) { t = std::clamp(t - dy / px(y1 - y0), 0.0f, 1.0f); q->set(t); }
    ImGui::PopID();
    const float cy = y1 - (y1 - y0) * t;
    dl->AddRectFilled(at(x - cap, cy - 36), at(x + cap, cy + 36), rgb(28, 28, 30), px(4));
    for (int g = 0; g < 4; ++g) dl->AddLine(at(x - cap + 4, cy - 30 + g * 6), at(x + cap - 4, cy - 30 + g * 6), rgb(60, 60, 64), px(1.5f));
    dl->AddRectFilled(at(x - cap + 2, cy - 4), at(x + cap - 2, cy + 4), green ? rgb(80, 210, 90) : rgb(255, 130, 30));
    if (label) text(x, y0 - 50, label, 22);
}

void Mc202Panel::slideSwitch(int control, float x, float y, float h, int side)
{
    // a small black slide switch, its positions top to bottom, their names beside it
    Parameter* q = p(control);
    if (!q) return;
    const int n = Mc202::spec(control).positions;
    int v = std::clamp(q->intValue(), 0, n - 1);
    dl->AddRectFilled(at(x - 18, y), at(x + 18, y + h), rgb(16, 16, 18), px(3));
    ImGui::SetCursorScreenPos(at(x - 30, y - 10));
    ImGui::PushID(control + 100);
    ImGui::InvisibleButton("sw", ImVec2(px(60), px(h + 20)));
    if (ImGui::IsItemClicked()) {   // toward the end tapped
        const float my = ImGui::GetIO().MousePos.y;
        const int want = std::clamp(static_cast<int>((my - at(x, y).y) / px(h) * static_cast<float>(n)), 0, n - 1);
        v = want == v ? (v + 1) % n : want;
        q->set(static_cast<float>(v));
    }
    ImGui::PopID();
    const float cell = h / static_cast<float>(n);
    const float cy = y + cell * (static_cast<float>(v) + 0.5f);
    dl->AddRectFilled(at(x - 14, cy - cell * 0.4f), at(x + 14, cy + cell * 0.4f), rgb(44, 44, 48), px(3));
    for (int g = 0; g < 3; ++g) dl->AddLine(at(x - 10, cy - 6 + g * 6), at(x + 10, cy - 6 + g * 6), rgb(80, 80, 84), px(1.2f));
    if (side != 0)
        for (int k = 0; k < n; ++k) {
            const float ty = y + cell * (static_cast<float>(k) + 0.5f);
            text(x + side * 24.0f, ty, Mc202::positionName(control, k), 17, false, ink);
        }
}

void Mc202Panel::knob(int control, float x, float y, float r, const char* label, const char* low, const char* high)
{
    Parameter* q = p(control);
    if (!q) return;
    float t = std::clamp(q->value(), 0.0f, 1.0f);
    for (int k = 0; k <= 10; ++k) {   // the ticks round it
        const float a = (-225.0f + 27.0f * static_cast<float>(k)) * pi / 180.0f;
        dl->AddLine(at(x + std::cos(a) * (r + 8), y + std::sin(a) * (r + 8)), at(x + std::cos(a) * (r + 22), y + std::sin(a) * (r + 22)), ink, px(2.0f));
    }
    ImGui::SetCursorScreenPos(at(x - r - 20, y - r - 20));
    ImGui::PushID(control + 200);
    ImGui::InvisibleButton("knob", ImVec2(px(2 * r + 40), px(2 * r + 40)));
    float dy = 0.0f;
    if (ImGui::IsItemActive()) dy = ImGui::GetIO().MouseDelta.y;
    else if (const widgets::touch::Finger* f = widgets::touch::drag()) dy = f->delta.y;
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) dy = -ImGui::GetIO().MouseWheel * px(4.0f);
    if (dy != 0.0f) { t = std::clamp(t - dy / px(240.0f), 0.0f, 1.0f); q->set(t); }
    ImGui::PopID();
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(3), c.y + px(4)), px(r), rgb(0, 0, 0, 90), 40);
    dl->AddCircleFilled(c, px(r), rgb(26, 26, 28), 40);
    dl->AddCircle(c, px(r * 0.82f), rgb(44, 44, 48), 40, px(2.0f));
    const float a = (-225.0f + 270.0f * t) * pi / 180.0f;
    dl->AddLine(ImVec2(c.x + std::cos(a) * px(r * 0.35f), c.y + std::sin(a) * px(r * 0.35f)),
                ImVec2(c.x + std::cos(a) * px(r * 0.92f), c.y + std::sin(a) * px(r * 0.92f)), rgb(255, 130, 30), px(5.0f));
    if (label) text(x, y - r - 38, label, 22);
    if (low) text(x - r - 10, y + r + 26, low, 16);
    if (high) text(x + r + 10, y + r + 26, high, 16);
}

bool Mc202Panel::key(const char* id, const char* label, float x, float y, float w, float h, bool lit, bool white)
{
    ImGui::SetCursorScreenPos(at(x, y));
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(px(w), px(h)));
    const bool down = ImGui::IsItemActive();
    const ImU32 face = white ? rgb(236, 236, 230) : blueKey;
    dl->AddRectFilled(at(x + 2, y + 4), at(x + w + 2, y + h + 4), rgb(0, 0, 0, 80), px(5));
    dl->AddRectFilled(at(x, y), at(x + w, y + h), down ? Theme::mix(face, rgb(0, 0, 0), 0.25f) : face, px(5));
    if (lit) dl->AddRect(at(x - 3, y - 3), at(x + w + 3, y + h + 3), rgb(255, 150, 40), px(6), px(4.0f));
    if (label) text(x + w * 0.5f, y + h * 0.5f, label, 18, true, white ? rgb(30, 30, 34) : ink);
    return pressed;
}

void Mc202Panel::lcd(float x, float y, float w, float h)
{
    // the green LCD: the channel, the note number, its pitch, its step and gate, ACC / PORTA
    Mc202& m = engine.mc202();
    dl->AddRectFilled(at(x - 10, y - 10), at(x + w + 10, y + h + 10), rgb(60, 62, 64), px(6));
    dl->AddRectFilled(at(x, y), at(x + w, y + h), rgb(150, 168, 120), px(4));
    const Mc202::Channel& c = m.channel(channel);
    char line[64];
    const ImU32 seg = rgb(26, 34, 20);
    ImFont* mono = Theme::mono ? Theme::mono : ImGui::GetFont();
    const auto put = [&](float ty, const char* s, float size) { dl->AddText(mono, px(size), at(x + 16, ty), seg, s); };
    std::snprintf(line, sizeof line, "CH%d  %s", channel + 1, editMode ? "EDIT" : "PLAY");
    put(y + 8, line, 30);
    if (cursor < c.count) {
        const Mc202::Note& n = c.notes[static_cast<std::size_t>(cursor)];
        std::snprintf(line, sizeof line, "%03d %-4s %3d %3d%s%s", cursor + 1, n.gate ? noteName(n.pitch) : "REST", n.step, n.gate,
                      (n.flags & Mc202::accentFlag) ? " A" : "", (n.flags & Mc202::portaFlag) ? " P" : "");
    } else {
        std::snprintf(line, sizeof line, "%03d ----  END", cursor + 1);
    }
    put(y + 50, line, 30);
    std::snprintf(line, sizeof line, "%d NOTES   %3.0f BPM", c.count,
                  static_cast<double>(m.get(Mc202::sync) >= 0.5f ? m.transportTempo.load() : Mc202::tempoBpm(m.get(Mc202::tempo))));
    put(y + 92, line, 22);
}

void Mc202Panel::timeline(float x, float y, float w, float h)
{
    // the channel's notes along a line: as long as their step times, as high as their pitch
    Mc202& m = engine.mc202();
    const Mc202::Channel& c = m.channel(channel);
    dl->AddRectFilled(at(x, y), at(x + w, y + h), rgb(40, 42, 44), px(6));
    int total = 0, lo = 127, hi = 0;
    for (int i = 0; i < c.count; ++i) {
        const Mc202::Note& n = c.notes[static_cast<std::size_t>(i)];
        total += n.step;
        if (n.gate) { lo = std::min<int>(lo, n.pitch); hi = std::max<int>(hi, n.pitch); }
    }
    if (c.count == 0) {
        text(x + w * 0.5f, y + h * 0.5f, editMode ? "no notes: play the keys to write them" : "no notes on this channel", 22);
        return;
    }
    lo = std::min(lo, hi);
    const float span = static_cast<float>(std::max(12, hi - lo + 2));
    const int shownTotal = std::max(192, (total + 191) / 192 * 192);   // whole measures, one at least
    const float beatW = px(w - 16) / static_cast<float>(shownTotal);   // pixels a 48th
    // the bars: a line every 192 (a 4/4 measure)
    for (int b = 0; b <= shownTotal; b += 192) dl->AddLine(ImVec2(at(x, y).x + beatW * b + px(8), at(x, y).y), ImVec2(at(x, y).x + beatW * b + px(8), at(x, y + h).y), rgb(80, 82, 86), px(1.5f));
    const int playingIdx = m.playingIndex(channel);
    float cx = at(x, y).x + px(8);
    for (int i = 0; i < c.count; ++i) {
        const Mc202::Note& n = c.notes[static_cast<std::size_t>(i)];
        const float nw = beatW * n.step, gw = beatW * n.gate;
        const float ny = at(x, y + h - 12).y - (static_cast<float>(n.pitch - lo + 1) / span) * px(h - 30);
        if (n.gate) {
            const ImU32 col = i == playingIdx ? rgb(255, 170, 60) : (n.flags & Mc202::accentFlag) ? rgb(240, 100, 80) : rgb(120, 200, 230);
            dl->AddRectFilled(ImVec2(cx, ny - px(8)), ImVec2(cx + std::max(px(3), gw - px(1)), ny + px(8)), col, px(3));
            if (n.flags & Mc202::portaFlag) dl->AddLine(ImVec2(cx - px(6), ny + px(6)), ImVec2(cx, ny), rgb(255, 255, 255), px(2.0f));
        }
        if (i == cursor) dl->AddRect(ImVec2(cx - px(2), at(x, y + 4).y), ImVec2(cx + std::max(px(6), nw), at(x, y + h - 4).y), rgb(255, 255, 255), px(3), px(2.0f));
        // a tap on a note puts the cursor there
        ImGui::SetCursorScreenPos(ImVec2(cx, at(x, y).y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("note", ImVec2(std::max(px(4), nw), px(h)))) cursor = i;
        ImGui::PopID();
        cx += nw;
    }
    if (cursor >= c.count) dl->AddRect(ImVec2(cx, at(x, y + 4).y), ImVec2(cx + px(10), at(x, y + h - 4).y), rgb(255, 255, 255), px(3), px(2.0f));
}

void Mc202Panel::writeKey(int note)
{
    // EDIT: the key's pitch at the cursor (a new note at the end: an eighth, its gate half), on
    Mc202& m = engine.mc202();
    const int at = cursor;
    m.edit(channel, [&](Mc202::Channel& c) {
        if (at >= c.count) {
            if (c.count >= Mc202::maxNotes) return;
            Mc202::Note n;
            n.pitch = static_cast<std::uint8_t>(note);
            n.step = 24;
            n.gate = 12;
            c.notes[static_cast<std::size_t>(c.count++)] = n;
        } else {
            Mc202::Note& n = c.notes[static_cast<std::size_t>(at)];
            n.pitch = static_cast<std::uint8_t>(note);
            if (n.gate == 0) n.gate = static_cast<std::uint16_t>(n.step / 2);
        }
    });
    cursor = std::min(cursor + 1, m.channel(channel).count);
}

void Mc202Panel::keyboard(float x, float y, float w, float h)
{
    // 32 keys, F to C (as the unit's): white keys along, black over them; a key held plays the
    // synth, and in EDIT writes its note
    Mc202& m = engine.mc202();
    static constexpr int whiteSemis[7] = {0, 2, 4, 5, 7, 9, 11};
    const int base = 41 + transpose * 12;   // F2 .. C5 (TRANSPOSE moves it an octave)
    std::vector<int> whites;
    for (int n = base; n <= base + 31; ++n)
        if (std::find(std::begin(whiteSemis), std::end(whiteSemis), n % 12) != std::end(whiteSemis)) whites.push_back(n);
    const float ww = w / static_cast<float>(whites.size());
    int pressed = -1;
    const auto blackAt = [&](int n) { return std::find(std::begin(whiteSemis), std::end(whiteSemis), n % 12) == std::end(whiteSemis); };
    // the black keys first in hit-testing order (on top): drawn after
    for (int pass = 0; pass < 2; ++pass)
        for (int n = base; n <= base + 31; ++n) {
            const bool black = blackAt(n);
            if ((pass == 0) == black) continue;   // whites first drawn, blacks second
            float kx, kw, kh;
            if (!black) {
                const int wi = static_cast<int>(std::find(whites.begin(), whites.end(), n) - whites.begin());
                kx = x + ww * static_cast<float>(wi);
                kw = ww - 4;
                kh = h;
            } else {
                const int wi = static_cast<int>(std::find(whites.begin(), whites.end(), n - 1) - whites.begin());
                kx = x + ww * static_cast<float>(wi + 1) - ww * 0.3f;
                kw = ww * 0.6f;
                kh = h * 0.58f;
            }
            const bool lit = heldKey == n;
            dl->AddRectFilled(at(kx, y), at(kx + kw, y + kh), black ? (lit ? rgb(80, 80, 90) : rgb(22, 22, 24)) : (lit ? rgb(200, 220, 240) : rgb(240, 240, 236)), px(4));
            dl->AddRect(at(kx, y), at(kx + kw, y + kh), rgb(40, 40, 44), px(4), px(1.5f));
        }
    // hit-testing: black keys win where they cover
    ImGui::SetCursorScreenPos(at(x, y));
    ImGui::InvisibleButton("keys", ImVec2(px(w), px(h)));
    const bool active = ImGui::IsItemActive();
    if (active) {
        const ImVec2 mp = ImGui::GetIO().MousePos;
        const float lx = (mp.x - at(x, y).x) / scale, ly = (mp.y - at(x, y).y) / scale;
        for (int n = base; n <= base + 31 && pressed < 0; ++n)
            if (blackAt(n) && ly < h * 0.58f) {
                const int wi = static_cast<int>(std::find(whites.begin(), whites.end(), n - 1) - whites.begin());
                const float kx = ww * static_cast<float>(wi + 1) - ww * 0.3f;
                if (lx >= kx && lx < kx + ww * 0.6f) pressed = n;
            }
        if (pressed < 0) {
            const int wi = std::clamp(static_cast<int>(lx / ww), 0, static_cast<int>(whites.size()) - 1);
            pressed = whites[static_cast<std::size_t>(wi)];
        }
    }
    if (pressed != heldKey) {
        if (heldKey >= 0) m.noteOff(heldKey);
        if (pressed >= 0) {
            m.noteOn(pressed, 100);
            if (editMode) writeKey(pressed);
        }
        heldKey = pressed;
    }
}

void Mc202Panel::draw(ImVec2 pos, ImVec2 size)
{
    scale = std::min(size.x / width, size.y / height);
    origin = ImVec2(pos.x + (size.x - width * scale) * 0.5f, pos.y + (size.y - height * scale) * 0.5f);
    dl = ImGui::GetWindowDrawList();
    Mc202& m = engine.mc202();
    ImGui::PushID("mc202");
    dl->AddRectFilled(at(0, 0), at(width, height), panelGrey, px(14));

    // --- the synth row ---------------------------------------------------------------------------
    const float sy0 = 120, sy1 = 300;
    section(0, 300, "LFO");
    {
        const float l = m.lfoShown();
        dl->AddCircleFilled(at(70, 34), px(9), rgb(static_cast<int>(70 + 185 * l), 20, 16), 16);
    }
    slider(M::lfoRate, 90, sy0, sy1, false, "RATE");
    slider(M::lfoDelay, 210, sy0, sy1, false, "DELAY");
    section(300, 720, "VCO");
    slider(M::vcoMod, 370, sy0, sy1, false, "MOD");
    text(470, sy0 - 50, "RANGE", 22);
    slideSwitch(M::vcoRange, 455, sy0 + 20, 160, 1);
    slider(M::pulseWidth, 590, sy0, sy1, false, "PULSE WIDTH");
    slideSwitch(M::pwSource, 660, sy0 + 30, 130, 1);
    section(720, 1180, "SOURCE MIXER");
    slider(M::mixPulse, 790, sy0, sy1, true, "PULSE");
    slider(M::mixSaw, 900, sy0, sy1, true, "SAW");
    slider(M::mixSub, 1010, sy0, sy1, true, "SUB OSC");
    slideSwitch(M::subMode, 1080, sy0 + 20, 150, 1);
    // (each slider's ticks reach 44 either side: the sections' rules stay clear of them)
    section(1180, 1640, "VCF");
    slider(M::vcfFreq, 1228, sy0, sy1, false, "FREQ");
    slider(M::vcfRes, 1318, sy0, sy1, false, "RES");
    slider(M::vcfEnv, 1408, sy0, sy1, false, "ENV");
    slider(M::vcfMod, 1498, sy0, sy1, false, "MOD");
    slider(M::vcfKybd, 1588, sy0, sy1, false, "KYBD");
    section(1640, 1744, "VCA");
    slideSwitch(M::vcaMode, 1666, sy0 + 40, 100, 1);   // in its box, ENV / GATE to its right
    text(1870, 34, "ENV", 30);
    dl->AddLine(at(1752, 58), at(1990, 58), ink, px(2.0f));
    slider(M::envA, 1790, sy0, sy1, false, "A");
    slider(M::envD, 1848, sy0, sy1, false, "D");
    slider(M::envS, 1906, sy0, sy1, false, "S");
    slider(M::envR, 1964, sy0, sy1, false, "R");

    // --- the knobs' row ---------------------------------------------------------------------------
    dl->AddLine(at(10, 370), at(1990, 370), ink, px(2.0f));
    Parameter* power = params.find("mc202.1.on");
    const bool on = power && power->boolValue();
    text(70, 400, "POWER", 22);
    if (key("power", on ? "ON" : "OFF", 30, 420, 80, 70, on)) if (power) power->set(on ? 0.0f : 1.0f);
    knob(M::tune, 240, 470, 40, "TUNE", "b", "#");
    knob(M::portamento, 400, 470, 40, "PORTAMENTO", "SHORT", "LONG");
    knob(M::tempo, 580, 478, 50, "TEMPO", "SLOW", "FAST");
    // the logo and the LCD
    dl->AddRectFilled(at(700, 382), at(1180, 560), panelDark, px(8));
    text(760, 410, "Roland", 26, false);
    text(940, 450, "MC-202", 56);
    text(940, 500, "MicroComposer", 30);
    lcd(1200, 395, 400, 140);
    knob(M::accent, 1720, 470, 50, "ACCENT", "MIN", "MAX");
    knob(M::volume, 1890, 470, 50, "VOLUME", "MIN", "MAX");

    // --- the notes ---------------------------------------------------------------------------------
    timeline(20, 580, 1960, 120);

    // --- the MicroComposer's keys --------------------------------------------------------------------
    const float ky = 715, kh = 50;
    float kx = 20;
    const auto blue = [&](const char* id, const char* label, float w, bool lit) {
        const bool r = key(id, label, kx, ky, w, kh, lit);
        kx += w + 10;
        return r;
    };
    if (blue("down", "DOWN", 90, transpose < 0)) transpose = transpose < 0 ? 0 : -1;
    if (blue("norm", "NORM", 90, transpose == 0)) transpose = 0;
    if (blue("up", "UP", 90, transpose > 0)) transpose = transpose > 0 ? 0 : 1;
    kx += 10;
    if (blue("channel", channel == 0 ? "CH-1" : "CH-2", 100, false)) { channel ^= 1; cursor = 0; }
    if (blue("play", "PLAY", 90, !editMode)) editMode = false;
    if (blue("edit", "EDIT", 90, editMode)) editMode = true;
    kx += 10;
    const bool synced = m.get(Mc202::sync) >= 0.5f;
    if (blue("start", "START", 100, !synced && m.running.load())) { if (!synced) m.running.store(true); }
    if (blue("stop", "CONT/STOP", 130, false)) m.running.store(false);
    if (Parameter* s = p(M::sync); s && blue("sync", synced ? "TRANSPORT" : "OWN", 140, synced)) s->set(synced ? 0.0f : 1.0f);
    if (Parameter* c = p(M::cycle); c && blue("cycle", "CYCLE", 100, c->boolValue())) c->set(c->boolValue() ? 0.0f : 1.0f);
    if (Parameter* a = p(M::accentMode); a && blue("accmode", a->boolValue() ? "ACC VCF+VCA" : "ACC VCA", 160, a->boolValue()))
        a->set(a->boolValue() ? 0.0f : 1.0f);
    if (Parameter* s = p(M::swap); s && blue("swap", s->boolValue() ? "SYNTH: CH-2" : "SYNTH: CH-1", 160, s->boolValue()))
        s->set(s->boolValue() ? 0.0f : 1.0f);
    kx += 10;
    const int count = m.channel(channel).count;
    if (blue("back", "< STEP", 100, false)) cursor = std::max(0, cursor - 1);
    if (blue("fwd", "STEP >", 100, false)) cursor = std::min(count, cursor + 1);

    // the STEP keys, the GATE keys, ACC, PORTA, DEL, INS: what the cursor's note is
    float bx = 20;
    const float by = ky + kh + 12, bh = 46;
    const auto setNote = [&](auto&& f) {
        if (cursor >= count) return;
        const int c = cursor;
        m.edit(channel, [&](Mc202::Channel& ch) { f(ch.notes[static_cast<std::size_t>(c)]); });
    };
    const Mc202::Note* cur = cursor < count ? &m.channel(channel).notes[static_cast<std::size_t>(cursor)] : nullptr;
    for (int s = 0; s < 9; ++s) {
        ImGui::PushID(s);
        if (key("step", stepNames[s], bx, by, 82, bh, cur && cur->step == stepTimes[s], true))
            setNote([&](Mc202::Note& n) {
                const float share = n.step > 0 ? static_cast<float>(n.gate) / static_cast<float>(n.step) : 0.5f;
                n.step = static_cast<std::uint16_t>(stepTimes[s]);
                n.gate = static_cast<std::uint16_t>(std::lround(share * static_cast<float>(n.step)));
            });
        ImGui::PopID();
        bx += 88;
    }
    bx += 12;
    for (int g = 0; g < 5; ++g) {
        ImGui::PushID(g + 20);
        const bool isIt = cur && std::lround(static_cast<float>(cur->step) * gateShares[g]) == cur->gate;
        if (key("gate", gateNames[g], bx, by, 116, bh, isIt))
            setNote([&](Mc202::Note& n) { n.gate = static_cast<std::uint16_t>(std::lround(static_cast<float>(n.step) * gateShares[g])); });
        ImGui::PopID();
        bx += 122;
    }
    bx += 12;
    if (key("acc", "ACC", bx, by, 90, bh, cur && (cur->flags & Mc202::accentFlag)))
        setNote([](Mc202::Note& n) { n.flags ^= Mc202::accentFlag; });
    bx += 98;
    if (key("porta", "PORTA", bx, by, 100, bh, cur && (cur->flags & Mc202::portaFlag)))
        setNote([](Mc202::Note& n) { n.flags ^= Mc202::portaFlag; });
    bx += 108;
    if (key("del", "DEL", bx, by, 80, bh) && cursor < count) {
        const int c = cursor;
        m.edit(channel, [&](Mc202::Channel& ch) {
            for (int i = c; i + 1 < ch.count; ++i) ch.notes[static_cast<std::size_t>(i)] = ch.notes[static_cast<std::size_t>(i + 1)];
            --ch.count;
        });
    }
    bx += 88;
    if (key("ins", "INS", bx, by, 80, bh) && count < Mc202::maxNotes) {
        const int c = std::min(cursor, count);
        m.edit(channel, [&](Mc202::Channel& ch) {
            for (int i = ch.count; i > c; --i) ch.notes[static_cast<std::size_t>(i)] = ch.notes[static_cast<std::size_t>(i - 1)];
            ch.notes[static_cast<std::size_t>(c)] = c > 0 ? ch.notes[static_cast<std::size_t>(c - 1)] : Mc202::Note{};
            ++ch.count;
        });
    }
    bx += 88;
    if (key("clear", "CLEAR CH", bx, by, 120, bh)) { m.edit(channel, [](Mc202::Channel& ch) { ch.count = 0; }); cursor = 0; }

    // the keyboard
    keyboard(20, by + bh + 14, 1960, height - (by + bh + 14) - 16);
    cursor = std::min(cursor, m.channel(channel).count);
    ImGui::PopID();
}
