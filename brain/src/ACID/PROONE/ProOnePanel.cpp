#include "ProOnePanel.hpp"

#include "NOTES/NoteRecorder.hpp"
#include "NOTES/RecordStrip.hpp"
#include "NOTES/KeyArp.hpp"

#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "MIDI/LiveKeys.hpp"
#include "ProOne.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

/// @file ProOnePanel.cpp
/// @brief The Pro-One drawn (ProOnePanel.hpp).

// Laid out in a 2010 x 452 space: the photograph's panel (Pro-one.jpg, its pixels
// moved 10 right and 62 up), the wheels to its left and the MODS section to its right.
namespace {
ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
const ImU32 ink = IM_COL32(236, 236, 230, 255);    // the panel's white lettering
const ImU32 plate = IM_COL32(20, 20, 22, 255);
constexpr float pi = 3.14159265f;
using P = ProOne;

const char* noteName(int n)
{
    static char buf[16];
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (n < 0) return "--";
    std::snprintf(buf, sizeof buf, "%s%d", names[n % 12], n / 12 - 4);   // the Pro-One's C1 is MIDI 48
    return buf;
}
}  // namespace

Parameter* ProOnePanel::p(int control) const
{
    return params.find("proone." + std::to_string(index + 1) + "." + ProOne::spec(control).key);
}

void ProOnePanel::text(float x, float y, const char* s, float size, bool centred, ImU32 colour)
{
    ImFont* font = ImGui::GetFont();
    const ImVec2 ts = font->CalcTextSizeA(px(size), 1e9f, 0.0f, s);
    const ImVec2 c = at(x, y);
    dl->AddText(font, px(size), ImVec2(centred ? c.x - ts.x * 0.5f : c.x, c.y - ts.y * 0.5f), colour ? colour : ink, s);
}

void ProOnePanel::box(float x0, float y0, float x1, float y1, const char* title)
{
    // a rounded white rule, its title breaking the top edge
    dl->AddRect(at(x0, y0), at(x1, y1), ink, px(10), px(1.6f));
    ImFont* font = ImGui::GetFont();
    const float size = 15.0f;
    const ImVec2 ts = font->CalcTextSizeA(px(size), 1e9f, 0.0f, title);
    const float cx = (x0 + x1) * 0.5f;
    const ImVec2 c = at(cx, y0);
    dl->AddRectFilled(ImVec2(c.x - ts.x * 0.5f - px(6), c.y - px(3)), ImVec2(c.x + ts.x * 0.5f + px(6), c.y + px(3)), plate);
    text(cx, y0, title, size);
}

void ProOnePanel::knob(int control, float x, float y, const char* label)
{
    Parameter* q = p(control);
    if (!q) return;
    float t = std::clamp(q->value(), 0.0f, 1.0f);
    const float r = 23.0f;
    // the printed scale, 0 - 10 round 300 degrees
    for (int k = 0; k <= 10; ++k) {
        const float a = (-240.0f + 30.0f * static_cast<float>(k)) * pi / 180.0f;
        char n[4];
        std::snprintf(n, sizeof n, "%d", k);
        text(x + std::cos(a) * (r + 15.0f), y + std::sin(a) * (r + 15.0f), n, 11.0f);
    }
    // turned by dragging up and down
    ImGui::SetCursorScreenPos(at(x - r - 14, y - r - 14));
    ImGui::PushID(control);
    ImGui::InvisibleButton("knob", ImVec2(px(2 * r + 28), px(2 * r + 28)));
    const float travel = px(220.0f);
    float dy = 0.0f;
    if (ImGui::IsItemActive()) dy = ImGui::GetIO().MouseDelta.y;
    else if (const widgets::touch::Finger* f = widgets::touch::drag()) dy = f->delta.y;
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) dy = -ImGui::GetIO().MouseWheel * travel * 0.02f;
    if (dy != 0.0f) {
        t = std::clamp(t - dy / travel, 0.0f, 1.0f);
        q->set(t);
    }
    const bool live = ImGui::IsItemActive();
    ImGui::PopID();
    // the knob: a black skirted cap, a white line
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(2), c.y + px(3)), px(r), rgb(0, 0, 0, 120), 32);
    dl->AddCircleFilled(c, px(r), rgb(34, 34, 36), 32);
    dl->AddCircle(c, px(r), rgb(70, 70, 74), 32, px(1.5f));
    for (int k = 0; k < 24; ++k) {   // the knurled edge
        const float a = static_cast<float>(k) / 24.0f * 2.0f * pi;
        dl->AddLine(ImVec2(c.x + std::cos(a) * px(r - 4), c.y + std::sin(a) * px(r - 4)),
                    ImVec2(c.x + std::cos(a) * px(r - 1), c.y + std::sin(a) * px(r - 1)), rgb(12, 12, 14), px(1.2f));
    }
    dl->AddCircleFilled(c, px(r - 7), rgb(46, 46, 50), 32);
    const float a = (-240.0f + 300.0f * t) * pi / 180.0f;
    dl->AddLine(ImVec2(c.x + std::cos(a) * px(4), c.y + std::sin(a) * px(4)),
                ImVec2(c.x + std::cos(a) * px(r - 2), c.y + std::sin(a) * px(r - 2)), ink, px(3.0f));
    if (label) text(x, y + r + 26.0f, label, 14.0f);
    if (live) {   // its setting as the panel's scale reads, while it turns
        char v[16];
        std::snprintf(v, sizeof v, "%.1f", static_cast<double>(t * 10.0f));
        const ImVec2 b = at(x, y - r - 30);
        dl->AddRectFilled(ImVec2(b.x - px(22), b.y - px(11)), ImVec2(b.x + px(22), b.y + px(11)), rgb(200, 30, 20), px(4));
        text(x, y - r - 30, v, 15.0f);
    }
}

void ProOnePanel::octave(int control, float x, float y, const char* label)
{
    Parameter* q = p(control);
    if (!q) return;
    int pos = std::clamp(q->intValue(), 0, 3);
    const float r = 21.0f;
    // the four positions printed over the top: 0 left, 1 and 2 above, 3 right
    static constexpr float angles[4] = {-210.0f, -120.0f, -60.0f, 30.0f};
    for (int k = 0; k < 4; ++k) {
        const float a = angles[k] * pi / 180.0f;
        char n[4];
        std::snprintf(n, sizeof n, "%d", k);
        text(x + std::cos(a) * (r + 14.0f), y + std::sin(a) * (r + 14.0f), n, 13.0f);
    }
    ImGui::SetCursorScreenPos(at(x - r - 12, y - r - 12));
    ImGui::PushID(control);
    ImGui::InvisibleButton("oct", ImVec2(px(2 * r + 24), px(2 * r + 24)));
    // a tap on its left half turns it down a step, on its right half up
    if (const widgets::touch::Hold hand = widgets::touch::hold(); hand.began) {
        const float mx = hand.pos.x;
        pos = std::clamp(pos + (mx < at(x, y).x ? -1 : 1), 0, 3);
        q->set(static_cast<float>(pos));
    }
    ImGui::PopID();
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(2), c.y + px(3)), px(r), rgb(0, 0, 0, 120), 32);
    dl->AddCircleFilled(c, px(r), rgb(32, 32, 34), 32);
    dl->AddCircleFilled(c, px(r - 6), rgb(48, 48, 52), 32);
    const float a = angles[pos] * pi / 180.0f;
    dl->AddLine(c, ImVec2(c.x + std::cos(a) * px(r - 1), c.y + std::sin(a) * px(r - 1)), ink, px(3.5f));
    if (label) text(x, y + r + 26.0f, label, 14.0f);
}

void ProOnePanel::paddle(int control, float x, float y, const char* label, int namesSide)
{
    Parameter* q = p(control);
    if (!q) return;
    const int positions = ProOne::spec(control).positions;
    int v = std::clamp(q->intValue(), 0, positions - 1);
    const float w = 15.0f, h = positions == 3 ? 46.0f : 38.0f;
    ImGui::SetCursorScreenPos(at(x - 22, y - h * 0.5f - 6));
    ImGui::PushID(control);
    ImGui::InvisibleButton("sw", ImVec2(px(44), px(h + 12)));
    if (const widgets::touch::Hold hand = widgets::touch::hold(); hand.began) {
        if (positions == 2) v = 1 - v;
        else v = std::clamp(v + (hand.pos.y < at(x, y).y ? -1 : 1), 0, 2);   // toward the half tapped
        q->set(static_cast<float>(v));
    }
    ImGui::PopID();
    // the slot, and the paddle where it sits: two-way up when on, three-way top / middle / bottom
    const ImVec2 a = at(x - w * 0.5f, y - h * 0.5f), b = at(x + w * 0.5f, y + h * 0.5f);
    dl->AddRectFilled(a, b, rgb(4, 4, 5), px(2));
    dl->AddRect(a, b, rgb(70, 70, 74), px(2), px(1.2f));
    const float slot = positions == 3 ? (static_cast<float>(v) - 1.0f) * (h * 0.32f) : (v == 1 ? -h * 0.24f : h * 0.24f);
    const ImVec2 pa = at(x - w * 0.5f + 2, y + slot - 8), pb = at(x + w * 0.5f - 2, y + slot + 8);
    dl->AddRectFilled(pa, pb, rgb(58, 58, 62), px(2));
    dl->AddLine(ImVec2(pa.x, pa.y + px(2)), ImVec2(pb.x, pa.y + px(2)), rgb(130, 130, 136), px(1.5f));
    if (namesSide != 0) {   // the positions' names beside it, as the panel prints them
        const float tx = x + namesSide * 14.0f;
        const auto side = [&](float ty, const char* s) {
            ImFont* font = ImGui::GetFont();
            const ImVec2 ts = font->CalcTextSizeA(px(12), 1e9f, 0.0f, s);
            const ImVec2 c = at(tx, ty);
            dl->AddText(font, px(12), ImVec2(namesSide < 0 ? c.x - ts.x : c.x, c.y - ts.y * 0.5f), ink, s);
        };
        if (positions == 3) {
            for (int k = 0; k < 3; ++k) side(y + (static_cast<float>(k) - 1.0f) * h * 0.32f, ProOne::positionName(control, k));
        } else {
            side(y - h * 0.3f, ProOne::positionName(control, 1));
            side(y + h * 0.3f, ProOne::positionName(control, 0));
        }
    }
    if (label) text(x, y + h * 0.5f + 16.0f, label, 13.0f);
}

void ProOnePanel::wheels()
{
    ProOneCell& synth = engine.proOne(index);
    // the wheel well, then two wheels: pitch (springs back to the middle) and mod
    dl->AddRectFilled(at(26, 30), at(108, 422), rgb(14, 14, 16), px(8));
    for (int w = 0; w < 2; ++w) {
        const float cx = 46.0f + 42.0f * static_cast<float>(w), y0 = 70.0f, y1 = 380.0f;
        ImGui::SetCursorScreenPos(at(cx - 16, y0));
        ImGui::PushID(w == 0 ? "bend" : "mod");
        ImGui::InvisibleButton("wheel", ImVec2(px(32), px(y1 - y0)));
        const widgets::touch::Hold hand = widgets::touch::hold();
        const bool active = hand.held;
        const float dy = active ? hand.delta.y : 0.0f;
        ImGui::PopID();
        float value;
        if (w == 0) {
            // held on the screen it bends; let go it goes back to the detent. Left alone it shows
            // what MIDI (a controller playing this Pro-One) bends it to.
            if (active || dy != 0.0f) {
                bendHeld = std::clamp(bendHeld - dy / px(140.0f), -1.0f, 1.0f);
                synth.bend.store(bendHeld, std::memory_order_relaxed);
                bendTouched = true;
            } else if (bendTouched) {
                bendHeld = 0.0f;
                synth.bend.store(0.0f, std::memory_order_relaxed);
                bendTouched = false;
            }
            value = synth.bend.load(std::memory_order_relaxed);
        } else {
            Parameter* q = p(ProOne::modWheel);
            float t = q ? q->value() : 0.0f;
            if (dy != 0.0f && q) { t = std::clamp(t - dy / px(280.0f), 0.0f, 1.0f); q->set(t); }
            value = t * 2.0f - 1.0f;
        }
        // the wheel's face: a dark drum with ribs, its marker moved with the value
        dl->AddRectFilled(at(cx - 13, y0), at(cx + 13, y1), rgb(30, 30, 32), px(5));
        for (int k = 0; k < 20; ++k) {
            const float yy = y0 + 8.0f + (y1 - y0 - 16.0f) * static_cast<float>(k) / 19.0f;
            dl->AddLine(at(cx - 12, yy), at(cx + 12, yy), rgb(16, 16, 18), px(1.5f));
        }
        const float my = (y0 + y1) * 0.5f - value * (y1 - y0) * 0.42f;
        dl->AddRectFilled(at(cx - 13, my - 9), at(cx + 13, my + 9), rgb(64, 64, 68), px(3));
        dl->AddLine(at(cx - 11, my), at(cx + 11, my), ink, px(2.0f));
        text(cx, 400, w == 0 ? "PITCH" : "MOD", 12.0f);
    }
}

void ProOnePanel::readout(float x, float y)
{
    // what it plays: the note, the step, and the sequencer's two banks
    ProOneCell& synth = engine.proOne(index);
    std::array<int, ProOne::memorySize> notes{};
    int l1 = 0, l2 = 0;
    synth.memory(notes, l1, l2);
    const ImVec2 a = at(x, y), b = at(x + 262, y + 74);
    dl->AddRectFilled(a, b, rgb(40, 8, 6), px(4));
    dl->AddRect(a, b, rgb(90, 30, 24), px(4), px(1.2f));
    const ImU32 led = rgb(255, 70, 40);
    char line[64];
    const int step = synth.stepShown();
    std::snprintf(line, sizeof line, "NOTE %-4s  STEP %s", synth.gateShown() ? noteName(synth.noteShown()) : "--",
                  step >= 0 ? std::to_string(step + 1).c_str() : "--");
    text(x + 10, y + 20, line, 16.0f, false, led);
    std::snprintf(line, sizeof line, "SEQ 1 %2d   SEQ 2 %2d   /40", l1, l2);
    text(x + 10, y + 52, line, 16.0f, false, led);
}

void ProOnePanel::mods()
{
    box(1712, 28, 1984, 431, "MODS");
    // each paddle's position names to its right: three columns of 90, the last ending inside the box
    knob(P::aTriMix, 1768, 98, "A SAW-TRI");
    paddle(P::noiseColour, 1855, 92, "NOISE", 1);
    paddle(P::lfoSource, 1932, 92, "LFO", 1);
    paddle(P::destRes, 1742, 222, "TO RES", 1);
    paddle(P::envInvert, 1830, 222, "FIL ENV", 1);
    paddle(P::clockSync, 1916, 222, "CLOCK", 1);
    // the power, and the name plate
    Parameter* power = params.find("proone." + std::to_string(index + 1) + ".on");
    const bool on = power && power->boolValue();
    ImGui::SetCursorScreenPos(at(1730, 270));
    ImGui::PushID("power");
    if (widgets::touch::button("power", ImVec2(px(70), px(40))) && power) power->set(on ? 0.0f : 1.0f);
    ImGui::PopID();
    dl->AddRectFilled(at(1730, 272), at(1798, 308), on ? rgb(200, 40, 30) : rgb(50, 50, 54), px(5));
    text(1764, 290, on ? "ON" : "OFF", 15.0f);
    // the name plate: brushed metal, the Pro~One script
    dl->AddRectFilledMultiColor(at(1812, 272), at(1972, 308), rgb(200, 200, 204), rgb(168, 168, 172), rgb(196, 196, 200), rgb(220, 220, 224));
    dl->AddRect(at(1812, 272), at(1972, 308), rgb(90, 90, 96), px(4), px(1.5f));
    text(1892, 290, "Pro~One", 22.0f, true, rgb(16, 16, 18));
    readout(1718, 340);
}

void ProOnePanel::drawWithKeys(ImVec2 pos, ImVec2 size)
{
    // the panel as wide as it can be with room for keys under it (at least a quarter of the height)
    const float gap = Theme::px(8.0f);
    const float panelH = std::min(size.x * height / width, (size.y - gap) * 0.75f);
    draw(pos, ImVec2(size.x, panelH));
    const float w = width * scale, x = pos.x + (size.x - w) * 0.5f;
    const float top = pos.y + (panelH + height * scale) * 0.5f + gap, keysH = std::min(pos.y + size.y - top, w * 0.16f + widgets::arpStripHeight());
    if (keysH < Theme::px(40.0f)) return;
    // a walnut-cheeked bed, as the instrument's keys sit
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(ImVec2(x, top), ImVec2(x + w, top + keysH), rgb(10, 10, 11), Theme::px(6.0f));
    const float cheek = 18.0f * scale;
    d->AddRectFilledMultiColor(ImVec2(x, top), ImVec2(x + cheek, top + keysH), rgb(104, 46, 26), rgb(132, 62, 34), rgb(118, 54, 30), rgb(92, 40, 22));
    d->AddRectFilledMultiColor(ImVec2(x + w - cheek, top), ImVec2(x + w, top + keysH), rgb(104, 46, 26), rgb(132, 62, 34), rgb(118, 54, 30), rgb(92, 40, 22));
    View::LiveTarget me;
    me.kind = View::LiveTarget::instrument;
    me.target = Seq1601::synthTarget(synths::proOne, index);
    ImGui::PushID(index + 7800);
    KeyArp& arp = KeyArp::of(me.target);
    widgets::arpKeyboard("keys", ImVec2(x + cheek + Theme::px(4.0f), top), ImVec2(w - 2.0f * cheek - Theme::px(8.0f), keysH), keys,
                         live::playing(me) ? live::heldNotes() : std::bitset<128>(), arp);
    ImGui::PopID();
    // the pointer's key plays it, sliding legato from key to key as the Pro-One's single voice does
    // (with ARP or LATCH on, the arp plays them)
    ProOneCell& synth = engine.proOne(index);
    const int pointer = arp.takes() ? -1 : keys.pointer;
    if (pointer != heldKey) {
        if (pointer >= 0) synth.noteOn(pointer, 100);
        if (heldKey >= 0) synth.noteOff(heldKey);
        heldKey = pointer;
    }
}

bool ProOnePanel::key(const char* id, float x0, float y0, float x1, float y1, const char* label, bool lit)
{
    ImGui::SetCursorScreenPos(at(x0, y0));
    const bool tapped = widgets::touch::button(id, ImVec2(px(x1 - x0), px(y1 - y0)));
    const bool down = widgets::touch::hold().held;
    // a black rubber key, an oval on its face; lit, its face glows red
    const ImVec2 a = at(x0, y0), b = at(x1, y1);
    dl->AddRectFilled(ImVec2(a.x + px(2), a.y + px(3)), ImVec2(b.x + px(2), b.y + px(3)), rgb(0, 0, 0, 120), px(10));
    dl->AddRectFilled(a, b, down ? rgb(18, 18, 20) : rgb(30, 30, 33), px(10));
    dl->AddRect(a, b, lit ? rgb(230, 50, 34) : rgb(76, 76, 82), px(10), px(lit ? 2.5f : 1.4f));
    if (lit) dl->AddRectFilled(ImVec2(a.x + px(4), a.y + px(4)), ImVec2(b.x - px(4), b.y - px(4)), rgb(200, 36, 24, 70), px(8));
    text((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, label, 15.0f);
    return tapped;
}

void ProOnePanel::flowSwitch(int step, float x, float y)
{
    Parameter* q = p(ProOne::sqFlow(step));
    if (!q) return;
    const double now = ImGui::GetTime();
    int v = std::clamp(q->intValue(), 0, 2);
    const bool jumping = now < jumpShown[step];
    const float w = 15.0f, h = 46.0f;
    ImGui::SetCursorScreenPos(at(x - 22, y - h * 0.5f - 6));
    ImGui::PushID(ProOne::sqFlow(step));
    ImGui::InvisibleButton("flow", ImVec2(px(44), px(h + 12)));
    if (const widgets::touch::Hold hand = widgets::touch::hold(); hand.began) {
        const bool up = hand.pos.y < at(x, y).y;
        if (up) q->set(0.0f);                            // to STOP
        else if (v == 0) q->set(1.0f);                   // STOP to CONT
        else {                                           // CONT to JUMP, which springs back
            engine.proOne(index).sqJump(step);
            jumpShown[step] = now + 0.18;
            if (v == 2) q->set(1.0f);
        }
    }
    ImGui::PopID();
    const int shown = jumping ? 2 : v;
    const ImVec2 a = at(x - w * 0.5f, y - h * 0.5f), b = at(x + w * 0.5f, y + h * 0.5f);
    dl->AddRectFilled(a, b, rgb(4, 4, 5), px(2));
    dl->AddRect(a, b, rgb(70, 70, 74), px(2), px(1.2f));
    const float slot = (static_cast<float>(shown) - 1.0f) * (h * 0.32f);
    const ImVec2 pa = at(x - w * 0.5f + 2, y + slot - 8), pb = at(x + w * 0.5f - 2, y + slot + 8);
    dl->AddRectFilled(pa, pb, rgb(58, 58, 62), px(2));
    dl->AddLine(ImVec2(pa.x, pa.y + px(2)), ImVec2(pb.x, pa.y + px(2)), rgb(130, 130, 136), px(1.5f));
}

void ProOnePanel::drawWithSequencer(ImVec2 pos, ImVec2 size)
{
    // the two as wide as they can be, one over the other
    const float gap = Theme::px(8.0f);
    const float s = std::min(size.x / width, (size.y - gap) / (height + seqHeight));
    const float total = (height + seqHeight) * s + gap;
    const float y0 = pos.y + std::max(0.0f, (size.y - total) * 0.5f);
    draw(ImVec2(pos.x, y0), ImVec2(size.x, height * s));
    drawSequencer(ImVec2(pos.x, y0 + height * s + gap), ImVec2(size.x, seqHeight * s));
}

void ProOnePanel::drawSequencer(ImVec2 pos, ImVec2 size)
{
    using P = ProOne;
    scale = std::min(size.x / width, size.y / seqHeight);
    origin = ImVec2(pos.x + (size.x - width * scale) * 0.5f, pos.y + (size.y - seqHeight * scale) * 0.5f);
    dl = ImGui::GetWindowDrawList();
    ImGui::PushID(index + 7900);
    ProOneCell& synth = engine.proOne(index);
    const auto sw = [&](int c) { Parameter* q = p(c); return q ? q->intValue() : 0; };

    // the case: walnut cheeks, the black plate
    const auto wood = [&](float x0, float x1) {
        dl->AddRectFilledMultiColor(at(x0, 0), at(x1, seqHeight), rgb(104, 46, 26), rgb(132, 62, 34), rgb(118, 54, 30), rgb(92, 40, 22));
        for (int k = 0; k < 6; ++k)
            dl->AddLine(at(x0 + 3 + k * 2.4f, 0), at(x0 + 2 + k * 2.6f, seqHeight), rgb(70, 30, 16, 90), px(1.0f));
    };
    wood(0, 18);
    wood(width - 18, width);
    dl->AddRectFilled(at(18, 0), at(width - 18, seqHeight), rgb(10, 10, 11));
    dl->AddRectFilled(at(24, 6), at(width - 24, seqHeight - 6), plate, px(10));

    const int page = std::clamp(sw(P::sqPage), 0, P::sqPages - 1);
    const int length = std::clamp(sw(P::sqLength) + 1, 1, P::sqSteps);
    const int now = synth.sqStepShown();
    const bool running = sw(P::sqRun) == 1;

    // the page shown, big, at the left
    {
        char letter[2] = {static_cast<char>('A' + page), 0};
        text(76, 70, letter, 52.0f, true, rgb(255, 70, 40));
        text(76, 118, "PAGE", 13.0f);
        const int dest = sw(P::sqDest + page);
        text(76, 160, ProOne::positionName(P::sqDest + page, dest), 10.0f);
        Parameter* amt = p(P::sqAmount + page);
        char a[16];
        std::snprintf(a, sizeof a, "%+.0f%%", static_cast<double>((amt ? amt->value() : 1.0f) * 2.0f - 1.0f) * 100.0);
        text(76, 182, a, 12.0f);
    }

    // the steps: LED, knob, SKIP/OFF/ON and STOP/CONT/JUMP
    dl->AddRect(at(130, 12), at(width - 30, 250), ink, px(10), px(1.6f));
    const float x0 = 136.0f, stepW = (width - 36.0f - x0) / static_cast<float>(P::sqSteps);
    for (int st = 0; st < P::sqSteps; ++st) {
        const float cx = x0 + stepW * (static_cast<float>(st) + 0.5f);
        const bool lit = st == now;
        if (lit) dl->AddCircleFilled(at(cx, 26), px(9), rgb(255, 40, 30, 70), 16);
        dl->AddCircleFilled(at(cx, 26), px(5), lit ? rgb(255, 50, 36) : rgb(70, 10, 8), 16);
        char n[4];
        std::snprintf(n, sizeof n, "%d", st + 1);
        knob(P::sqKnob(page, st), cx, 84, n);
        text(cx - 24, 152, "SKIP", 11.0f);
        text(cx + 24, 152, "STOP", 11.0f);
        paddle(P::sqGate(st), cx - 24, 192, nullptr);
        flowSwitch(st, cx + 24, 192);
        text(cx - 24, 232, "ON", 11.0f);
        text(cx + 24, 232, "JUMP", 11.0f);
        text(cx, 186, "OFF", 9.0f);
        text(cx, 200, "CONT", 9.0f);
        if (st == rec::Recorder::get().cursor("proone")) widgets::recordCursor(at(cx - stepW * 0.5f + 2, 16), at(cx + stepW * 0.5f - 2, 246));
        if (st >= length)   // past the LENGTH: dimmed, not played
            dl->AddRectFilled(at(cx - stepW * 0.5f + 2, 16), at(cx + stepW * 0.5f - 2, 246), rgb(0, 0, 0, 150), px(6));
    }

    // the app's own lists and sliders, on light plates as they sit elsewhere in the UI
    const auto plateUnder = [&](float x0, float y0, float x1, float y1) {
        dl->AddRectFilled(at(x0, y0), at(x1, y1), rgb(226, 226, 220), px(6));
    };

    // PAGES: each page's key (shows it), where it goes, how much
    box(30, 266, 600, 458, "PAGES");
    for (int pg = 0; pg < P::sqPages; ++pg) {
        const float y = 296.0f + 54.0f * static_cast<float>(pg);
        ImGui::PushID(pg);
        char letter[2] = {static_cast<char>('A' + pg), 0};
        if (key("page", 44, y, 104, y + 42, letter, pg == page))
            if (Parameter* q = p(P::sqPage)) q->set(static_cast<float>(pg));
        if (Parameter* q = p(P::sqDest + pg)) {
            int d = q->intValue();
            plateUnder(116, y, 406, y + 42);
            ImGui::SetCursorScreenPos(at(116, y));
            char title[32];
            std::snprintf(title, sizeof title, "PAGE %c  ->  TO", 'A' + pg);
            if (widgets::choice("dest", title, d, P::sqDestCount(), [pg](int i) { return std::string(ProOne::positionName(ProOne::sqDest + pg, i)); },
                                ImVec2(px(290), px(42))))
                q->set(static_cast<float>(d));
        }
        if (Parameter* q = p(P::sqAmount + pg)) {
            float v = q->value() * 2.0f - 1.0f;
            plateUnder(416, y, 592, y + 42);
            ImGui::SetCursorScreenPos(at(420, y + 4));
            if (widgets::bipolarSlider("amount", ImVec2(px(168), px(34)), &v)) q->set((v + 1.0f) * 0.5f);
        }
        ImGui::PopID();
    }

    // CLOCK: its rate or note value, FREE or on the TEMPO, the gates' width
    box(615, 266, 935, 458, "CLOCK");
    {
        Parameter* c = p(P::sqClock);
        char label[24];
        const float k = c ? c->value() : 0.5f;
        if (sw(P::sqSync) == 1) std::snprintf(label, sizeof label, "%s", ProOne::sqDivisionName(k));
        else std::snprintf(label, sizeof label, "%.1f Hz", static_cast<double>(ProOne::sqHz(k)));
        knob(P::sqClock, 672, 350, label);
        paddle(P::sqSync, 760, 346, nullptr, 1);
        text(774, 400, "SYNC", 13.0f);
        knob(P::sqWidth, 875, 350, "PULSE WIDTH");
        if (running) dl->AddCircleFilled(at(672, 292), px(5), now >= 0 && synth.gateShown() ? rgb(255, 50, 36) : rgb(70, 10, 8), 12);
    }

    // PITCH: what a page going to PITCH plays
    box(950, 266, 1290, 458, "PITCH");
    paddle(P::sqTranspose, 1002, 350, "TRANSPOSE", 1);
    paddle(P::sqRange, 1107, 350, "RANGE", 1);
    paddle(P::sqQuant, 1212, 350, "QUANTIZE", 1);

    // PLAY: the order and how many steps
    box(1305, 266, 1625, 458, "PLAY");
    if (Parameter* q = p(P::sqDir)) {
        int d = q->intValue();
        plateUnder(1320, 292, 1610, 334);
        ImGui::SetCursorScreenPos(at(1320, 292));
        if (widgets::choice("dir", "DIRECTION", d, 4, [](int i) { return std::string("DIR  ") + ProOne::positionName(ProOne::sqDir, i); },
                            ImVec2(px(290), px(42))))
            q->set(static_cast<float>(d));
    }
    if (Parameter* q = p(P::sqLength)) {
        int l = q->intValue();
        plateUnder(1320, 346, 1610, 388);
        ImGui::SetCursorScreenPos(at(1320, 346));
        if (widgets::choice("len", "LENGTH", l, P::sqSteps, [](int i) { return "LENGTH  " + std::to_string(i + 1); }, ImVec2(px(290), px(42))))
            q->set(static_cast<float>(l));
    }
    {
        char line[48];
        if (synth.sqHaltedShown() && now >= 0) std::snprintf(line, sizeof line, "STOPPED AT STEP %d", now + 1);
        else if (now >= 0) std::snprintf(line, sizeof line, "STEP %d / %d", now + 1, length);
        else std::snprintf(line, sizeof line, "STEP -- / %d", length);
        text(1465, 420, line, 15.0f, true, rgb(255, 70, 40));
    }

    // RUN, RESET, STEP
    box(1640, 266, 1980, 458, "RUN");
    if (key("run", 1656, 300, 1756, 372, running ? "STOP" : "START", running))
        if (Parameter* q = p(P::sqRun)) q->set(running ? 0.0f : 1.0f);
    if (key("reset", 1766, 300, 1866, 372, "RESET", false)) synth.sqReset();
    if (key("step", 1876, 300, 1976, 372, "STEP", false)) synth.sqAdvance();
    {
        const char* how = sw(P::sqSync) == 1 ? "ON THE TRANSPORT" : "FREE RUNNING";
        text(1810, 404, how, 12.0f);
        bool pitch = false;
        for (int pg = 0; pg < P::sqPages; ++pg) pitch = pitch || ProOne::sqDestControl(sw(P::sqDest + pg)) <= -2;
        text(1810, 428, pitch ? "PLAYS THE VOICE - KEYS TRANSPOSE" : "MODULATION ONLY - KEYS PLAY", 11.0f);
    }
    ImGui::PopID();
}

void ProOnePanel::draw(ImVec2 pos, ImVec2 size)
{
    scale = std::min(size.x / width, size.y / height);
    origin = ImVec2(pos.x + (size.x - width * scale) * 0.5f, pos.y + (size.y - height * scale) * 0.5f);
    dl = ImGui::GetWindowDrawList();
    ImGui::PushID(index + 7700);

    // the walnut cheeks and the plate between them
    const auto wood = [&](float x0, float x1) {
        dl->AddRectFilledMultiColor(at(x0, 0), at(x1, height), rgb(104, 46, 26), rgb(132, 62, 34), rgb(118, 54, 30), rgb(92, 40, 22));
        for (int k = 0; k < 6; ++k)
            dl->AddLine(at(x0 + 3 + k * 2.4f, 0), at(x0 + 2 + k * 2.6f, height), rgb(70, 30, 16, 90), px(1.0f));
    };
    wood(0, 18);
    wood(width - 18, width);
    dl->AddRectFilled(at(18, 0), at(width - 18, height), rgb(10, 10, 11));
    dl->AddRectFilled(at(114, 6), at(width - 22, height - 6), plate, px(10));
    wheels();

    // MODULATION: FROM (amount, route) and TO (wheel / off / direct)
    box(125, 13, 360, 443, "MODULATION");
    text(178, 30, "FROM", 12.0f);
    text(320, 30, "TO", 12.0f);
    dl->AddLine(at(286, 34), at(286, 436), ink, px(1.2f));
    const struct { int amt, route; const char* name; float y; } from[3] = {
        {P::modEnvAmount, P::modEnvRoute, "FIL ENV", 88}, {P::modOscBAmount, P::modOscBRoute, "OSC B", 228},
        {P::modLfoAmount, P::modLfoRoute, "LFO", 368}};
    for (const auto& f : from) {
        knob(f.amt, 168, f.y, "AMOUNT");
        paddle(f.route, 248, f.y - 6, nullptr);
        text(206, f.y + 66, f.name, 15.0f);
        text(248, f.y - 34, "WHEEL", 11.0f);
        text(248, f.y + 22, "DIRECT", 11.0f);
        text(248, f.y + 44, "ROUTE", 13.0f);
    }
    const struct { int c; const char* name; float y; } to[5] = {
        {P::destAFreq, "OSC A FREQ", 66}, {P::destAPw, "OSC A PW", 144}, {P::destBFreq, "OSC B FREQ", 222},
        {P::destBPw, "OSC B PW", 300}, {P::destFilter, "FILTER", 382}};
    for (const auto& d : to) {
        paddle(d.c, 335, d.y, nullptr, -1);
        text(322, d.y + 36, d.name, 11.0f);
    }

    // OSCILLATOR A
    box(375, 28, 830, 153, "OSCILLATOR  A");
    knob(P::aFreq, 425, 82, "FREQUENCY");
    octave(P::aOctave, 525, 84, "OCTAVE");
    paddle(P::aSaw, 600, 80, nullptr);
    paddle(P::aPulse, 650, 80, nullptr);
    text(600, 52, "/|", 14.0f);
    text(650, 52, "|_|", 14.0f);
    text(625, 132, "-SHAPE-", 12.0f);
    knob(P::aPw, 730, 82, "PULSE  WIDTH");
    paddle(P::aSync, 802, 80, nullptr);
    text(802, 52, "SYNC", 12.0f);
    text(802, 112, "OFF", 12.0f);

    // OSCILLATOR B
    box(375, 168, 930, 290, "OSCILLATOR  B");
    knob(P::bFreq, 425, 222, "FREQUENCY");
    octave(P::bOctave, 525, 224, "OCTAVE");
    paddle(P::bSaw, 600, 220, nullptr);
    paddle(P::bTri, 650, 220, nullptr);
    paddle(P::bPulse, 700, 220, nullptr);
    text(600, 192, "/|", 14.0f);
    text(650, 192, "/\\", 14.0f);
    text(700, 192, "|_|", 14.0f);
    text(650, 270, "-SHAPE-", 12.0f);
    knob(P::bPw, 780, 222, "PULSE  WIDTH");
    paddle(P::bLoFreq, 855, 220, nullptr);
    text(855, 192, "LO FREQ", 11.0f);
    text(855, 252, "NORMAL", 11.0f);
    paddle(P::bKybd, 905, 220, nullptr);
    text(905, 192, "KYBD", 11.0f);
    text(905, 252, "OFF", 11.0f);

    // LFO/CLOCK, its LED blinking with it
    box(375, 305, 620, 431, "LFO/CLOCK");
    knob(P::lfoFreq, 420, 362, "FREQUENCY");
    paddle(P::lfoSaw, 502, 360, nullptr);
    paddle(P::lfoTri, 550, 360, nullptr);
    paddle(P::lfoPulse, 598, 360, nullptr);
    text(502, 332, "/|", 14.0f);
    text(550, 332, "/\\", 14.0f);
    text(598, 332, "|_|", 14.0f);
    text(550, 410, "-SHAPE-", 12.0f);
    {
        const float l = engine.proOne(index).lfoShown();
        dl->AddCircleFilled(at(468, 318), px(4), rgb(static_cast<int>(60 + 195 * l), 20, 14), 12);
    }

    // SEQUENCER, ARPEGGIATE, MODE (its GATE LED)
    box(662, 305, 792, 431, "SEQUENCER");
    paddle(P::seqBank, 728, 368, nullptr, -1);
    paddle(P::seqRecord, 768, 368, nullptr);
    text(768, 338, "RECORD", 11.0f);
    text(768, 398, "PLAY", 11.0f);
    box(804, 305, 916, 431, "ARPEGGIATE");
    paddle(P::arpMode, 836, 368, nullptr, 1);
    box(931, 305, 1156, 431, "MODE");
    paddle(P::retrig, 967, 368, nullptr);
    text(967, 338, "RETRIG", 11.0f);
    text(967, 398, "NORMAL", 11.0f);
    paddle(P::repeat, 1032, 368, nullptr);
    text(1032, 338, "REPEAT/EXT", 11.0f);
    text(1032, 398, "NORMAL", 11.0f);
    paddle(P::drone, 1100, 368, nullptr);
    text(1100, 338, "DRONE", 11.0f);
    text(1100, 398, "OFF", 11.0f);
    text(1138, 344, "GATE", 10.0f);
    {
        const bool g = engine.proOne(index).gateShown();
        if (g) dl->AddCircleFilled(at(1138, 362), px(9), rgb(255, 40, 30, 70), 16);
        dl->AddCircleFilled(at(1138, 362), px(5), g ? rgb(255, 50, 36) : rgb(70, 10, 8), 16);
    }

    // MIXER, GLIDE
    box(846, 28, 1157, 153, "MIXER");
    knob(P::mixA, 907, 82, "OSC A");
    knob(P::mixB, 1000, 82, "OSC B");
    knob(P::mixNoise, 1102, 82, "NOISE/EXT");
    box(968, 168, 1134, 290, "GLIDE");
    knob(P::glideRate, 1022, 222, "RATE");
    paddle(P::glideAuto, 1100, 220, nullptr);
    text(1100, 192, "AUTO", 11.0f);
    text(1100, 252, "NORMAL", 11.0f);

    // FILTER, AMPLIFIER
    box(1170, 28, 1585, 290, "FILTER");
    knob(P::cutoff, 1225, 82, "CUTOFF");
    knob(P::resonance, 1325, 82, "RESONANCE");
    knob(P::filterEnv, 1428, 82, "ENV AMOUNT");
    knob(P::filterKybd, 1525, 82, "KYBD AMOUNT");
    knob(P::fAttack, 1225, 222, "ATTACK");
    knob(P::fDecay, 1325, 222, "DECAY");
    knob(P::fSustain, 1428, 222, "SUSTAIN");
    knob(P::fRelease, 1525, 222, "RELEASE");
    box(1170, 305, 1585, 431, "AMPLIFIER");
    knob(P::aAttack, 1225, 362, "ATTACK");
    knob(P::aDecay, 1325, 362, "DECAY");
    knob(P::aSustain, 1428, 362, "SUSTAIN");
    knob(P::aRelease, 1525, 362, "RELEASE");
    knob(P::masterTune, 1650, 222, "MASTER TUNE");
    knob(P::volume, 1650, 362, "VOLUME");

    mods();
    ImGui::PopID();
}
