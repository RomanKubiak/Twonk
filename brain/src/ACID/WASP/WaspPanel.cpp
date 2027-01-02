#include "WaspPanel.hpp"

#include "NOTES/NoteRecorder.hpp"
#include "NOTES/RecordStrip.hpp"

#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "Wasp.hpp"
#include "MIDI/LiveKeys.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "NOTES/KeyArp.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

/// @file WaspPanel.cpp
/// @brief The Wasp drawn (WaspPanel.hpp).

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

Parameter* WaspPanel::p(int control) const { return params.find(synths::owner(synths::wasp, index) + "." + Wasp::spec(control).key); }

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
    const widgets::touch::Hold hand = widgets::touch::hold();
    if (hand.began) acc = 0.0f;
    const float dy = knobDelta(px(40.0f));
    acc += dy;
    if (std::fabs(acc) >= px(40.0f)) {   // a drag: a position a notch
        v = std::clamp(v + (acc < 0.0f ? 1 : -1), 0, n - 1);
        acc = 0.0f;
        q->set(static_cast<float>(v));
        *ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("dragged"), 0) = 1;
    }
    if (hand.began) *ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("dragged"), 0) = 0;
    if (hand.ended && *ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("dragged"), 0) == 0 && hand.pos.x >= ImGui::GetItemRectMin().x && hand.pos.x < ImGui::GetItemRectMax().x && hand.pos.y >= ImGui::GetItemRectMin().y && hand.pos.y < ImGui::GetItemRectMax().y) {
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
    const bool pressed = widgets::touch::button(id, ImVec2(px(w), px(h)));
    const bool down = widgets::touch::hold().held;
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
    // C0 up, two octaves and a C shown (< > move them); a touch plays, a MIDI controller playing
    // the Wasp lights its keys
    SynthCell<Wasp>& wasp = engine.wasp(index);
    View::LiveTarget me;
    me.kind = View::LiveTarget::instrument;
    me.target = Seq1601::synthTarget(synths::wasp, index);
    KeyArp& arp = KeyArp::of(me.target);
    widgets::arpKeyboard("keys", at(x, y), ImVec2(px(w), px(h)), keys, live::playing(me) ? live::heldNotes() : std::bitset<128>(), arp);
    const int pressed = arp.takes() ? -1 : keys.pointer;   // with ARP or LATCH on, the arp plays them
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
    ImGui::PushID("wasp");
    dl->AddRectFilled(at(0, 0), at(width, height), leather, px(18));
    top();
    panel();
    keyboard(200, 690, 1600, 290);
    ImGui::PopID();
}

void WaspPanel::drawWithSequencer(ImVec2 pos, ImVec2 size)
{
    // the panel (its top left off: the power is on the sequencer then), the sequencer under it
    const float panelTop = 190.0f, panelBottom = 672.0f, gap = 10.0f;
    const float h = panelBottom - panelTop + gap + seqHeight;
    scale = std::min(size.x / width, size.y / h);
    const float y0 = pos.y + std::max(0.0f, (size.y - h * scale) * 0.5f);
    origin = ImVec2(pos.x + (size.x - width * scale) * 0.5f, y0 - panelTop * scale);
    dl = ImGui::GetWindowDrawList();
    ImGui::PushID("wasp");
    dl->AddRectFilled(at(0, panelTop), at(width, panelBottom), leather, px(18));
    panel();
    ImGui::PopID();
    drawSequencer(ImVec2(pos.x, y0 + (panelBottom - panelTop + gap) * scale), ImVec2(size.x, seqHeight * scale));
}

void WaspPanel::top()
{
    SynthCell<Wasp>& wasp = engine.wasp(index);
    // --- the top: the grille, the plate and its sockets, power ----------------------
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
    Parameter* power = params.find(synths::owner(synths::wasp, index) + ".on");
    const bool on = power && power->boolValue();
    if (button("power", on ? "POWER ON" : "POWER OFF", 640, 60, 170, 60, on)) if (power) power->set(on ? 0.0f : 1.0f);
    {
        const float l = wasp.lfoShown();   // the control oscillator, as a light
        dl->AddCircleFilled(at(1110, 90), px(10), rgb(static_cast<int>(60 + 186 * l), static_cast<int>(50 + 164 * l), 20), 16);
    }

}

void WaspPanel::panel()
{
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
}

bool WaspPanel::pad(const char* id, const char* label, float x, float y, float w, float h, bool lit, float size)
{
    ImGui::SetCursorScreenPos(at(x, y));
    const bool pressed = widgets::touch::button(id, ImVec2(px(w), px(h)));
    const bool down = widgets::touch::hold().held;
    // flat, as the Wasp's keys: printed yellow on black, or the black on yellow of one pressed
    dl->AddRectFilled(at(x, y), at(x + w, y + h), lit ? yellow : (down ? rgb(60, 60, 60) : rgb(14, 14, 14)), px(4));
    dl->AddRect(at(x, y), at(x + w, y + h), lit ? yellow : yellowDim, px(4), px(1.5f));
    ImFont* font = ImGui::GetFont();
    const ImVec2 ts = font->CalcTextSizeA(px(size), 1e9f, 0.0f, label);
    const ImVec2 c = at(x + w * 0.5f, y + h * 0.5f);
    dl->AddText(font, px(size), ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), lit ? rgb(20, 20, 20) : yellow, label);
    return pressed;
}

void WaspPanel::padColumn(int control, float x, float y, float w, float h, float gap)
{
    Parameter* q = p(control);
    if (!q) return;
    const int n = std::max(1, Wasp::spec(control).positions), v = q->intValue();
    ImGui::PushID(control + 500);
    for (int k = 0; k < n; ++k) {
        ImGui::PushID(k);
        if (pad("pad", Wasp::positionName(control, k), x, y + static_cast<float>(k) * (h + gap), w, h, v == k)) q->set(static_cast<float>(k));
        ImGui::PopID();
    }
    ImGui::PopID();
}

void WaspPanel::drawSequencer(ImVec2 pos, ImVec2 size)
{
    scale = std::min(size.x / width, size.y / seqHeight);
    origin = ImVec2(pos.x + (size.x - width * scale) * 0.5f, pos.y + (size.y - seqHeight * scale) * 0.5f);
    dl = ImGui::GetWindowDrawList();
    SynthCell<Wasp>& wasp = engine.wasp(index);
    ImGui::PushID("waspseq");
    const auto sw = [&](int c) { Parameter* q = p(c); return q ? q->intValue() : 0; };

    // the case, the black panel and its yellow rule, as the Wasp's own
    dl->AddRectFilled(at(0, 0), at(width, seqHeight), leather, px(18));
    dl->AddRectFilled(at(20, 10), at(1980, seqHeight - 10), black, px(14));
    dl->AddRect(at(32, 20), at(1968, seqHeight - 20), yellow, px(14), px(3.0f));

    const int page = std::clamp(sw(W::sqPage), 0, StepSeq::pages - 1);
    const int length = std::clamp(sw(W::sqLength) + 1, 1, StepSeq::steps);
    const int now = wasp.sqStepShown();
    const bool running = sw(W::sqRun) == 1;

    // the page shown, at the left
    {
        char letter[2] = {static_cast<char>('A' + page), 0};
        text(91, 92, letter, 70);
        text(91, 150, "PAGE", 18);
        text(91, 190, Wasp::positionName(W::sqDest + page, sw(W::sqDest + page)), 12);
        Parameter* amt = p(W::sqAmount + page);
        char a[16];
        std::snprintf(a, sizeof a, "%+.0f%%", static_cast<double>((amt ? amt->value() : 1.0f) * 2.0f - 1.0f) * 100.0);
        text(91, 214, a, 15);
    }
    dl->AddLine(at(150, 20), at(150, 290), yellow, px(2.0f));

    // the steps: a light, a knob, SKIP / OFF / ON and STOP / CONT / JUMP
    const float x0 = 150.0f, stepW = (1968.0f - x0) / static_cast<float>(StepSeq::steps);
    const double t = ImGui::GetTime();
    for (int st = 0; st < StepSeq::steps; ++st) {
        const float cx = x0 + stepW * (static_cast<float>(st) + 0.5f);
        ImGui::PushID(st);
        const bool lit = st == now;
        if (lit) dl->AddCircleFilled(at(cx, 38), px(12), rgb(246, 214, 38, 70), 16);
        dl->AddCircleFilled(at(cx, 38), px(6), lit ? yellow : rgb(70, 62, 14), 16);
        knob(W::sqKnob(page, st), cx, 96, 24, nullptr);
        char n[4];
        std::snprintf(n, sizeof n, "%d", st + 1);
        text(cx, 150, n, 18);
        // the gate's three pads, then the flow's: JUMP springs back, going there
        Parameter* g = p(W::sqGate(st));
        Parameter* f = p(W::sqFlow(st));
        static constexpr const char* gateNames[3] = {"SKIP", "OFF", "ON"};
        static constexpr const char* flowNames[3] = {"STOP", "CONT", "JUMP"};
        const float pw = stepW * 0.5f - 6.0f, ph = 30.0f;
        for (int k = 0; k < 3; ++k) {
            const float y = 172.0f + static_cast<float>(k) * (ph + 4.0f);
            ImGui::PushID(k);
            if (g && pad("g", gateNames[k], cx - pw - 2, y, pw, ph, g->intValue() == k, 13)) g->set(static_cast<float>(k));
            const bool jumping = k == 2 && t < jumpShown[st];
            if (f && pad("f", flowNames[k], cx + 2, y, pw, ph, jumping || (k < 2 && f->intValue() == k) || (k == 2 && f->intValue() == 2), 13)) {
                if (k < 2) f->set(static_cast<float>(k));
                else {
                    wasp.sqJump(st);
                    jumpShown[st] = t + 0.18;
                    if (f->intValue() == 2) f->set(1.0f);
                }
            }
            ImGui::PopID();
        }
        if (st == rec::Recorder::get().cursor("wasp")) widgets::recordCursor(at(cx - stepW * 0.5f + 2, 24), at(cx + stepW * 0.5f - 2, 284));
        if (st >= length)   // past the LENGTH: dimmed, not played
            dl->AddRectFilled(at(cx - stepW * 0.5f + 2, 24), at(cx + stepW * 0.5f - 2, 284), rgb(0, 0, 0, 160), px(6));
        ImGui::PopID();
    }
    dl->AddLine(at(32, 290), at(1968, 290), yellow, px(2.0f));

    // the sections under the steps, titled as the panel's are
    struct Section { float x0, x1; const char* name; };
    static constexpr Section sections[5] = {
        {32, 610, "PAGES"}, {610, 930, "CLOCK"}, {930, 1290, "PITCH"}, {1290, 1620, "PLAY"}, {1620, 1968, "RUN"},
    };
    for (const Section& sc : sections) {
        text((sc.x0 + sc.x1) * 0.5f, 312, sc.name, 22);
        if (sc.x1 < 1968) dl->AddLine(at(sc.x1, 290), at(sc.x1, seqHeight - 20), yellow, px(2.0f));
    }
    dl->AddLine(at(32, 334), at(1968, 334), yellow, px(2.0f));

    // PAGES: each page's pad (shows it), where it goes, how much
    for (int pg = 0; pg < StepSeq::pages; ++pg) {
        const float y = 348.0f + 50.0f * static_cast<float>(pg);
        ImGui::PushID(pg);
        char letter[2] = {static_cast<char>('A' + pg), 0};
        if (pad("page", letter, 46, y, 60, 42, pg == page, 22))
            if (Parameter* q = p(W::sqPage)) q->set(static_cast<float>(pg));
        if (Parameter* q = p(W::sqDest + pg)) {
            int d = q->intValue();
            dl->AddRectFilled(at(118, y), at(400, y + 42), yellow, px(6));
            ImGui::SetCursorScreenPos(at(118, y));
            char title[32];
            std::snprintf(title, sizeof title, "PAGE %c  ->  TO", 'A' + pg);
            if (widgets::choice("dest", title, d, Wasp::sqDestCount(), [pg](int i) { return std::string(Wasp::positionName(Wasp::sqDest + pg, i)); },
                                ImVec2(px(282), px(42))))
                q->set(static_cast<float>(d));
        }
        if (Parameter* q = p(W::sqAmount + pg)) {
            float v = q->value() * 2.0f - 1.0f;
            dl->AddRectFilled(at(412, y), at(598, y + 42), yellowDim, px(6));
            ImGui::SetCursorScreenPos(at(416, y + 4));
            if (widgets::bipolarSlider("amount", ImVec2(px(178), px(34)), &v)) q->set((v + 1.0f) * 0.5f);
        }
        ImGui::PopID();
    }

    // CLOCK: its rate or note value, FREE or on the TEMPO, the gates' width
    {
        Parameter* c = p(W::sqClock);
        const float k = c ? c->value() : 0.5f;
        char label[24];
        if (sw(W::sqSync) == 1) std::snprintf(label, sizeof label, "%s", StepSeq::divisionName(k));
        else std::snprintf(label, sizeof label, "%.1f Hz", static_cast<double>(StepSeq::hz(k)));
        knob(W::sqClock, 680, 404, 30, nullptr);
        text(680, 470, label, 18);
        padColumn(W::sqSync, 736, 360, 84, 34, 6);   // FREE over TEMPO
        knob(W::sqWidth, 868, 404, 30, nullptr);
        text(868, 470, "WIDTH", 18);
    }

    // PITCH: what a page on PITCH plays
    padColumn(W::sqTranspose, 946, 346, 104, 32, 4);
    padColumn(W::sqRange, 1060, 346, 104, 32, 4);
    padColumn(W::sqQuant, 1174, 346, 104, 32, 4);
    text(998, 472, "TRANSPOSE", 15);
    text(1112, 472, "RANGE", 15);
    text(1226, 472, "QUANTIZE", 15);

    // PLAY: the order and how many steps
    if (Parameter* q = p(W::sqDir)) {
        int d = q->intValue();
        dl->AddRectFilled(at(1306, 348), at(1604, 390), yellow, px(6));
        ImGui::SetCursorScreenPos(at(1306, 348));
        if (widgets::choice("dir", "DIRECTION", d, 4, [](int i) { return std::string("DIR  ") + StepSeq::positionName(StepSeq::dir, i); },
                            ImVec2(px(298), px(42))))
            q->set(static_cast<float>(d));
    }
    if (Parameter* q = p(W::sqLength)) {
        int l = q->intValue();
        dl->AddRectFilled(at(1306, 400), at(1604, 442), yellow, px(6));
        ImGui::SetCursorScreenPos(at(1306, 400));
        if (widgets::choice("len", "LENGTH", l, StepSeq::steps, [](int i) { return "LENGTH  " + std::to_string(i + 1); }, ImVec2(px(298), px(42))))
            q->set(static_cast<float>(l));
    }
    {
        char line[48];
        if (wasp.sqHaltedShown() && now >= 0) std::snprintf(line, sizeof line, "STOPPED AT STEP %d", now + 1);
        else if (now >= 0) std::snprintf(line, sizeof line, "STEP %d / %d", now + 1, length);
        else std::snprintf(line, sizeof line, "STEP -- / %d", length);
        text(1455, 472, line, 17);
    }

    // RUN: START, RESET, STEP, and the power (the top is not shown with the sequencer)
    if (button("run", running ? "STOP" : "START", 1636, 346, 100, 56, running))
        if (Parameter* q = p(W::sqRun)) q->set(running ? 0.0f : 1.0f);
    if (button("reset", "RESET", 1746, 346, 100, 56, false)) wasp.sqReset();
    if (button("step", "STEP", 1856, 346, 100, 56, false)) wasp.sqAdvance();
    Parameter* power = params.find(synths::owner(synths::wasp, index) + ".on");
    const bool on = power && power->boolValue();
    if (button("power", on ? "POWER ON" : "POWER OFF", 1636, 418, 150, 56, on)) if (power) power->set(on ? 0.0f : 1.0f);
    {
        bool pitch = false;
        for (int pg = 0; pg < StepSeq::pages; ++pg) pitch = pitch || Wasp::sqDestControl(sw(W::sqDest + pg)) <= -2;
        text(1876, 432, sw(W::sqSync) == 1 ? "ON THE TRANSPORT" : "FREE RUNNING", 13);
        text(1876, 456, pitch ? "PLAYS THE VOICE" : "MODULATION ONLY", 13);
        const bool g = wasp.gateShown();
        dl->AddCircleFilled(at(1952, 444), px(7), g ? yellow : rgb(70, 62, 14), 12);
    }
    ImGui::PopID();
}
