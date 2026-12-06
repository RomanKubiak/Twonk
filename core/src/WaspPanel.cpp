#include "WaspPanel.hpp"

#include "Engine.hpp"
#include "Parameters.hpp"
#include "Wasp.hpp"
#include "Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <string>

// Laid out in a 2000 x 1000 space: the top with the grille and the plate, the panel, the keys.
namespace {
ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
const ImU32 black = IM_COL32(22, 22, 22, 255);
const ImU32 leather = IM_COL32(34, 34, 34, 255);
const ImU32 yellow = IM_COL32(246, 214, 38, 255);
const ImU32 yellowDim = IM_COL32(170, 148, 26, 255);
constexpr float pi = 3.14159265f;
using W = Wasp;
}  // namespace

Parameter* WaspPanel::p(int control) const { return params.find(std::string("wasp.1.") + Wasp::spec(control).key); }

void WaspPanel::text(float x, float y, const char* s, float size, bool centred)
{
    ImFont* font = ImGui::GetFont();
    const ImVec2 ts = font->CalcTextSizeA(px(size), 1e9f, 0.0f, s);
    const ImVec2 c = at(x, y);
    dl->AddText(font, px(size), ImVec2(centred ? c.x - ts.x * 0.5f : c.x, c.y - ts.y * 0.5f), yellow, s);
}

void WaspPanel::dashed(float x0, float y0, float x1, float y1)
{
    const float len = std::hypot(x1 - x0, y1 - y0), dash = 10.0f;
    for (float d = 0.0f; d < len; d += dash * 2.0f) {
        const float a = d / len, b = std::min(1.0f, (d + dash) / len);
        dl->AddLine(at(x0 + (x1 - x0) * a, y0 + (y1 - y0) * a), at(x0 + (x1 - x0) * b, y0 + (y1 - y0) * b), yellow, px(2.0f));
    }
}

namespace {
/// @brief The knob's drag: the mouse or a finger, and the wheel.
float knobDelta(float unit)
{
    float dy = 0.0f;
    if (ImGui::IsItemActive()) dy = ImGui::GetIO().MouseDelta.y;
    else if (const widgets::touch::Finger* f = widgets::touch::drag()) dy = f->delta.y;
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) dy = -ImGui::GetIO().MouseWheel * unit;
    return dy;
}
}  // namespace

void WaspPanel::knob(int control, float x, float y, float r, const char* label, const char* low, const char* high)
{
    Parameter* q = p(control);
    if (!q) return;
    float t = std::clamp(q->value(), 0.0f, 1.0f);
    for (int k = 0; k <= 10; k += 5) {   // three ticks, as the panel prints: the ends and the middle
        const float a = (-225.0f + 27.0f * static_cast<float>(k)) * pi / 180.0f;
        dl->AddLine(at(x + std::cos(a) * (r + 10), y + std::sin(a) * (r + 10)), at(x + std::cos(a) * (r + 24), y + std::sin(a) * (r + 24)), yellow, px(2.5f));
    }
    ImGui::SetCursorScreenPos(at(x - r - 20, y - r - 20));
    ImGui::PushID(control + 300);
    ImGui::InvisibleButton("knob", ImVec2(px(2 * r + 40), px(2 * r + 40)));
    const float dy = knobDelta(px(4.0f));
    if (dy != 0.0f) { t = std::clamp(t - dy / px(240.0f), 0.0f, 1.0f); q->set(t); }
    ImGui::PopID();
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(3), c.y + px(5)), px(r + 4), rgb(0, 0, 0, 140), 40);
    dl->AddCircleFilled(c, px(r + 4), rgb(12, 12, 12), 40);   // the black skirt
    dl->AddCircleFilled(c, px(r), yellow, 40);
    dl->AddCircle(c, px(r * 0.78f), yellowDim, 40, px(1.5f));
    const float a = (-225.0f + 270.0f * t) * pi / 180.0f;
    dl->AddLine(ImVec2(c.x + std::cos(a) * px(r * 0.15f), c.y + std::sin(a) * px(r * 0.15f)),
                ImVec2(c.x + std::cos(a) * px(r * 0.95f), c.y + std::sin(a) * px(r * 0.95f)), rgb(20, 20, 20), px(5.0f));
    if (label) text(x, y + r + 34, label, 24);
    if (low) text(x - r - 36, y + r + 4, low, 15);
    if (high) text(x + r + 36, y + r + 4, high, 15);
}

void WaspPanel::rotary(int control, float x, float y, float r, const char* label)
{
    // a stepped knob: its positions printed round it, a tap moves it on one, a drag steps it
    Parameter* q = p(control);
    if (!q) return;
    const int n = Wasp::spec(control).positions;
    int v = std::clamp(q->intValue(), 0, n - 1);
    const float span = n >= 6 ? 230.0f : n >= 5 ? 200.0f : 110.0f;
    const auto angle = [&](int k) { return (-90.0f - span * 0.5f + span * static_cast<float>(k) / static_cast<float>(n - 1)) * pi / 180.0f; };
    for (int k = 0; k < n; ++k) {
        const float a = angle(k);
        dl->AddLine(at(x + std::cos(a) * (r + 8), y + std::sin(a) * (r + 8)), at(x + std::cos(a) * (r + 18), y + std::sin(a) * (r + 18)), yellow, px(2.5f));
        const float lr = r + (n >= 6 ? 44.0f : n >= 5 ? 40.0f : 34.0f);
        text(x + std::cos(a) * lr, y + std::sin(a) * lr, Wasp::positionName(control, k), n >= 6 ? 14.0f : 16.0f);
    }
    ImGui::SetCursorScreenPos(at(x - r - 16, y - r - 16));
    ImGui::PushID(control + 400);
    ImGui::InvisibleButton("rotary", ImVec2(px(2 * r + 32), px(2 * r + 32)));
    float& acc = *ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("acc"), 0.0f);
    if (ImGui::IsItemActivated()) acc = 0.0f;
    const float dy = knobDelta(px(40.0f));
    acc += dy;
    if (std::fabs(acc) >= px(40.0f)) {   // a drag: a position a notch
        v = std::clamp(v + (acc < 0.0f ? 1 : -1), 0, n - 1);
        acc = 0.0f;
        q->set(static_cast<float>(v));
        *ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("dragged"), 0) = 1;
    }
    if (ImGui::IsItemActivated()) *ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("dragged"), 0) = 0;
    if (ImGui::IsItemDeactivated() && *ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("dragged"), 0) == 0 && ImGui::IsItemHovered()) {
        v = (v + 1) % n;   // a tap: the next position, round again after the last
        q->set(static_cast<float>(v));
    }
    ImGui::PopID();
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(3), c.y + px(5)), px(r + 4), rgb(0, 0, 0, 140), 40);
    dl->AddCircleFilled(c, px(r + 4), rgb(12, 12, 12), 40);
    dl->AddCircleFilled(c, px(r), yellow, 40);
    dl->AddCircle(c, px(r * 0.78f), yellowDim, 40, px(1.5f));
    const float a = angle(v);
    dl->AddLine(ImVec2(c.x + std::cos(a) * px(r * 0.15f), c.y + std::sin(a) * px(r * 0.15f)),
                ImVec2(c.x + std::cos(a) * px(r * 0.95f), c.y + std::sin(a) * px(r * 0.95f)), rgb(20, 20, 20), px(5.0f));
    if (label) text(x, y + r + 34, label, 24);
}

bool WaspPanel::button(const char* id, const char* label, float x, float y, float w, float h, bool lit)
{
    ImGui::SetCursorScreenPos(at(x, y));
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(px(w), px(h)));
    const bool down = ImGui::IsItemActive();
    dl->AddRectFilled(at(x, y), at(x + w, y + h), lit ? yellow : (down ? rgb(60, 60, 60) : rgb(14, 14, 14)), px(6));
    dl->AddRect(at(x, y), at(x + w, y + h), yellow, px(6), px(2.0f));
    ImFont* font = ImGui::GetFont();
    const ImVec2 ts = font->CalcTextSizeA(px(20), 1e9f, 0.0f, label);
    const ImVec2 c = at(x + w * 0.5f, y + h * 0.5f);
    dl->AddText(font, px(20), ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), lit ? rgb(20, 20, 20) : yellow, label);
    return pressed;
}

void WaspPanel::keyboard(float x, float y, float w, float h)
{
    // two octaves and a C, flat: yellow keys with black ones printed over them; a touch plays
    Wasp& wasp = engine.wasp();
    static constexpr bool isBlack[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
    const int base = 36 + octave * 12;
    const int whites = 15;
    const float ww = w / static_cast<float>(whites);
    const auto whiteIndex = [&](int n) {
        int wi = 0;
        for (int m = base; m < n; ++m) if (!isBlack[m % 12]) ++wi;
        return wi;
    };
    dl->AddRectFilled(at(x - 14, y - 14), at(x + w + 14, y + h + 14), rgb(10, 10, 10), px(8));
    for (int pass = 0; pass < 2; ++pass)
        for (int n = base; n <= base + 24; ++n) {
            const bool b = isBlack[n % 12];
            if ((pass == 0) == b) continue;
            const bool lit = heldKey == n;
            if (!b) {
                const float kx = x + ww * static_cast<float>(whiteIndex(n));
                dl->AddRectFilled(at(kx, y), at(kx + ww, y + h), lit ? rgb(255, 240, 150) : yellow);
                dl->AddLine(at(kx, y), at(kx, y + h), rgb(20, 20, 20), px(2.0f));
            } else {
                const float kx = x + ww * static_cast<float>(whiteIndex(n)) - ww * 0.32f;
                dl->AddRectFilled(at(kx, y), at(kx + ww * 0.64f, y + h * 0.6f), lit ? rgb(90, 80, 30) : rgb(16, 16, 16));
            }
        }
    ImGui::SetCursorScreenPos(at(x, y));
    ImGui::InvisibleButton("keys", ImVec2(px(w), px(h)));
    int pressed = -1;
    if (ImGui::IsItemActive()) {
        const ImVec2 mp = ImGui::GetIO().MousePos;
        const float lx = (mp.x - at(x, y).x) / scale, ly = (mp.y - at(x, y).y) / scale;
        for (int n = base; n <= base + 24 && pressed < 0; ++n)
            if (isBlack[n % 12] && ly < h * 0.6f) {
                const float kx = ww * static_cast<float>(whiteIndex(n)) - ww * 0.32f;
                if (lx >= kx && lx < kx + ww * 0.64f) pressed = n;
            }
        if (pressed < 0) {
            const int wi = std::clamp(static_cast<int>(lx / ww), 0, whites - 1);
            for (int n = base; n <= base + 24; ++n)
                if (!isBlack[n % 12] && whiteIndex(n) == wi) { pressed = n; break; }
        }
    }
    if (pressed != heldKey) {
        if (pressed >= 0) wasp.noteOn(pressed, 100);   // the new key first: a slide keeps the gate
        if (heldKey >= 0) wasp.noteOff(heldKey);
        heldKey = pressed;
    }
}

void WaspPanel::draw(ImVec2 pos, ImVec2 size)
{
    scale = std::min(size.x / width, size.y / height);
    origin = ImVec2(pos.x + (size.x - width * scale) * 0.5f, pos.y + (size.y - height * scale) * 0.5f);
    dl = ImGui::GetWindowDrawList();
    Wasp& wasp = engine.wasp();
    ImGui::PushID("wasp");
    dl->AddRectFilled(at(0, 0), at(width, height), leather, px(18));

    // --- the top: the grille, the plate and its sockets, power and the octave ----------------------
    dl->AddRectFilled(at(110, 30), at(560, 170), rgb(8, 8, 8), px(6));
    for (int k = 0; k < 9; ++k) {
        const float gx = 140.0f + 46.0f * static_cast<float>(k);
        dl->AddRectFilled(at(gx, 48), at(gx + 26, 152), rgb(40, 40, 40), px(3));
    }
    for (const float sx : {90.0f, 580.0f})
        for (const float sy : {44.0f, 156.0f}) dl->AddCircleFilled(at(sx, sy), px(9), rgb(150, 150, 150), 12);
    dl->AddRectFilled(at(1160, 26), at(1960, 186), black, px(10));
    dl->AddRect(at(1172, 36), at(1948, 176), yellow, px(10), px(3.0f));
    text(1380, 104, "WASP", 76);
    for (const ImVec2 b : {ImVec2(1250, 74), ImVec2(1500, 66), ImVec2(1270, 140), ImVec2(1505, 138)}) {   // the bees
        dl->AddEllipseFilled(at(b.x, b.y), ImVec2(px(16), px(9)), yellow, 0.4f, 16);
        dl->AddEllipse(at(b.x - 4, b.y - 10), ImVec2(px(10), px(6)), yellowDim, -0.5f, 12, px(1.5f));
        dl->AddEllipse(at(b.x + 4, b.y - 10), ImVec2(px(10), px(6)), yellowDim, 0.5f, 12, px(1.5f));
    }
    dl->AddRect(at(1600, 46), at(1936, 166), yellow, px(8), px(2.0f));
    for (const float jy : {76.0f, 136.0f}) {   // LINE OUT, PHONES
        dl->AddCircleFilled(at(1660, jy), px(18), rgb(6, 6, 6), 20);
        dl->AddCircle(at(1660, jy), px(18), rgb(110, 110, 110), 20, px(2.0f));
    }
    text(1660, 52, "LINE OUT", 13);
    text(1660, 160, "PHONES", 13);
    const bool lit = wasp.gateShown();   // the 9V DC socket: lit while a key is held
    dl->AddCircleFilled(at(1740, 106), px(10), lit ? yellow : rgb(70, 70, 70), 16);
    text(1740, 128, "9V DC", 12);
    for (const float dy : {76.0f, 136.0f}) {   // the LINK sockets
        dl->AddCircleFilled(at(1850, dy), px(24), rgb(150, 150, 150), 24);
        dl->AddCircleFilled(at(1850, dy), px(17), rgb(20, 20, 20), 24);
    }
    text(1912, 106, "LINK", 13);
    Parameter* power = params.find("wasp.1.on");
    const bool on = power && power->boolValue();
    if (button("power", on ? "POWER ON" : "POWER OFF", 640, 60, 170, 60, on)) if (power) power->set(on ? 0.0f : 1.0f);
    if (button("octdown", "OCT -", 850, 60, 100, 60, octave < 0)) octave = std::max(-1, octave - 1);
    if (button("octup", "OCT +", 965, 60, 100, 60, octave > 0)) octave = std::min(1, octave + 1);
    {
        const float l = wasp.lfoShown();   // the control oscillator, as a light
        dl->AddCircleFilled(at(1110, 90), px(10), rgb(static_cast<int>(60 + 186 * l), static_cast<int>(50 + 164 * l), 20), 16);
    }

    // --- the panel ---------------------------------------------------------------------------------
    const float top = 200, bottom = 662, mid = 446;
    dl->AddRectFilled(at(20, top), at(1980, bottom), black, px(14));
    dl->AddRect(at(32, top + 10), at(1968, bottom - 10), yellow, px(14), px(3.0f));
    struct Section { float x0, x1; const char* name; };
    static constexpr Section sections[6] = {
        {32, 220, "KEYBOARD"}, {220, 740, "OSCILLATORS"}, {740, 1050, "CONTROL OSC."},
        {1050, 1340, "FILTER"}, {1340, 1800, "ENVELOPE GENERATORS"}, {1800, 1968, "OUTPUT"},
    };
    for (const Section& s : sections) {
        text((s.x0 + s.x1) * 0.5f, top + 34, s.name, 24);
        if (s.x1 < 1968) dl->AddLine(at(s.x1, top + 10), at(s.x1, bottom - 10), yellow, px(2.0f));
    }
    dl->AddLine(at(32, top + 56), at(1968, top + 56), yellow, px(2.0f));
    const float r1 = 352, r2 = 560, kr = 34;
    // KEYBOARD: BEND, the TUNE preset under it, GLIDE
    knob(W::bend, 126, r1, kr, "BEND", "-", "+");
    knob(W::tune, 126, mid + 30, 14, nullptr);
    text(126, mid + 62, "TUNE", 15);
    knob(W::glide, 126, r2, kr, "GLIDE");
    // OSCILLATORS: osc 1 over osc 2, a rule between
    dl->AddLine(at(220, mid), at(740, mid), yellow, px(2.0f));
    rotary(W::osc1Ft, 320, r1, kr, "FT.");
    knob(W::osc1Width, 480, r1, kr, "WIDTH %", "10", "50");
    rotary(W::osc1Wave, 640, r1, kr, nullptr);
    rotary(W::osc2Ft, 320, r2, kr, "FT.");
    knob(W::osc2Pitch, 480, r2, kr, "PITCH");
    rotary(W::osc2Wave, 640, r2, kr, nullptr);
    // CONTROL OSC.
    knob(W::lfoFreq, 820, r1, kr, "FREQ.");
    knob(W::pitchMod, 970, r1, kr, "PITCH MOD.");
    knob(W::noise, 820, r2, kr, "NOISE SIGNAL");
    rotary(W::lfoWave, 955, r2 + 6, kr, nullptr);
    // FILTER: FREQ, Q, LO / BAND / HI; the dashed CONTROL box under it
    knob(W::filterFreq, 1118, r1, kr, "FREQ.");
    knob(W::filterQ, 1272, r1, kr, "'Q'");
    rotary(W::filterMode, 1195, mid + 26, 24, nullptr);
    dashed(1062, mid + 70, 1328, mid + 70);
    dashed(1062, mid + 70, 1062, bottom - 22);
    dashed(1328, mid + 70, 1328, bottom - 22);
    dashed(1195, mid + 70, 1195, bottom - 22);
    text(1195, mid + 84, "CONTROL", 17);
    knob(W::filterLfo, 1128, r2 + 18, 28, nullptr);
    knob(W::filterEnv, 1262, r2 + 18, 28, nullptr);
    text(1128, r2 + 66, "-  OSC  +", 15);
    text(1262, r2 + 66, "-  ENV  +", 15);
    // ENVELOPE GENERATORS: the VCA ENV over the CONTROL ENV
    dl->AddLine(at(1340, mid + 14), at(1800, mid + 14), yellow, px(2.0f));
    knob(W::vcaAttack, 1420, r1, kr, "ATTACK");
    knob(W::vcaDecay, 1570, r1, kr, "DECAY");
    knob(W::vcaSustain, 1720, r1, kr, "SUSTAIN", "REPEAT");
    text(1360, mid - 4, "VCA ENV.", 18, false);
    text(1360, mid + 34, "CONTROL ENV.", 18, false);
    knob(W::envAttack, 1420, r2 + 10, kr, "ATTACK");
    knob(W::envDecay, 1570, r2 + 10, kr, "DECAY");
    knob(W::envDelay, 1720, r2 + 10, kr, "DELAY", "REPEAT");
    // OUTPUT
    knob(W::volume, 1884, r1, kr, "VOLUME");
    text(1884, r2 - 30, "\"WASP\"", 18);
    text(1884, r2 + 0, "Electronic", 15);
    text(1884, r2 + 22, "Dream Plant", 15);
    text(1884, r2 + 44, "Limited,", 15);
    text(1884, r2 + 66, "England", 15);

    // --- the keyboard --------------------------------------------------------------------------------
    keyboard(200, 690, 1600, 290);
    ImGui::PopID();
}
