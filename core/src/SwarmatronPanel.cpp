#include "SwarmatronPanel.hpp"

#include "Engine.hpp"
#include "Parameters.hpp"
#include "Swarmatron.hpp"
#include "Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

// The plate is laid out in a 1000 x 600 space (its teal face, from photo 1 of the guide's
// panel), the case around it; everything scales to the page.
namespace {
constexpr float caseLeft = -46.0f, caseTop = -42.0f, caseRight = 1046.0f, caseBottom = 652.0f;
constexpr float ribbonPlateTop = 352.0f;

ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

/// @brief A fixed scatter of blobs: the hammered, crackled finish.
struct Blob { float x, y, r; int shade; };
const std::vector<Blob>& crackle()
{
    static std::vector<Blob> blobs = [] {
        std::vector<Blob> b;
        std::uint32_t s = 0x1234567u;
        auto rnd = [&s]() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<float>(s % 100000u) / 100000.0f; };
        for (int i = 0; i < 900; ++i) b.push_back({rnd() * 1000.0f, rnd() * 600.0f, 3.0f + rnd() * 9.0f, static_cast<int>(rnd() * 3.0f)});
        return b;
    }();
    return blobs;
}
}  // namespace

Parameter* SwarmatronPanel::p(const std::string& suffix) const
{
    return params.find("drone." + std::to_string(Engine::droneCount + 1) + "." + suffix);
}

void SwarmatronPanel::draw(ImVec2 pos, ImVec2 size)
{
    // fit the case into the page, kept to its shape
    const float w = caseRight - caseLeft, h = caseBottom - caseTop + 34.0f;   // and a line for the readout
    scale = std::min(size.x / w, size.y / h);
    const float usedW = w * scale, usedH = h * scale;
    origin = ImVec2(pos.x + (size.x - usedW) * 0.5f - caseLeft * scale, pos.y + (size.y - usedH) * 0.5f - caseTop * scale);
    dl = ImGui::GetWindowDrawList();
    ImGui::PushID("swarmatron");

    drawCase();
    drawPlate();

    // the lettering first, stencilled on the plate: the controls stand on top of it
    {
        const Parameter* wave = p("wave");
        label(120, 8, "V");
        label(203, 8, "I");
        label(749, 6, "T");
        label(822, 6, "-");
        label(860, 6, "+");
        label(222, 94, "W");
        label(254, 126, wave && wave->boolValue() ? "SIN" : "SAW", 15.0f);   // beside it, clear of the bat
        label(400, 92, "C");
        label(481, 92, "X");
        label(567, 92, "R");
        label(298, 174, "F");
        label(378, 176, "Q");
        label(484, 158, "F / S W");
        label(589, 174, "N");
        label(665, 171, "D");
        label(362, 254, "A");
        label(444, 256, "D");
        label(525, 251, "S");
        label(606, 251, "R");
        label(135, 256, "F");
        label(836, 244, "R");
    }

    // the controls (out of reach while the trims' panel is open over them)
    ImGui::BeginDisabled(trimsOpen);
    knob("v.volume", 120, 43, 18);
    interruptButton(203, 41);
    for (int v = 0; v < Swarmatron::voiceCount; ++v) voiceButton(v, 273.0f + static_cast<float>(v) * 58.7f, 43);
    toggle("track", 749, 42);
    knob("v.track", 840, 40, 18);
    toggle("wave", 222, 126);
    knob("v.cluster", 400, 128, 18);
    toggle("cross", 481, 124);
    knob("v.swarmrange", 567, 128, 18);
    knob("v.ffloor", 298, 210, 18);
    knob("v.q", 378, 212, 18);
    knob("v.fsw", 484, 205, 30, true);
    knob("v.env", 589, 210, 18);
    knob("v.drive", 665, 207, 18);
    knob("v.attack", 362, 290, 18);
    knob("v.decay", 444, 292, 18);
    knob("v.sustain", 525, 287, 18);
    knob("v.release", 606, 287, 18);
    pilot(133, 214);
    knob("v.pfloor", 135, 292, 18);
    powerKey(840, 208);
    knob("v.prange", 836, 280, 18);
    ribbon(40, 790, 378, 452, true);
    ribbon(120, 700, 476, 556, false);   // shorter: its springs end before A and B
    trims(330, 610, 465);
    roundButton("triga", 873, 520, "A");
    roundButton("trigb", 935, 520, "B");
    ImGui::EndDisabled();
    readout();
    if (trimsOpen) trimsPanel();
    ImGui::PopID();
}

void SwarmatronPanel::drawCase()
{
    // walnut: the case's rim, darker toward the bottom, with its grain
    const ImVec2 a = at(caseLeft, caseTop), b = at(caseRight, caseBottom);
    dl->AddRectFilled(ImVec2(a.x + px(6), a.y + px(10)), ImVec2(b.x + px(6), b.y + px(10)), rgb(0, 0, 0, 90), px(24));   // its shadow
    dl->AddRectFilledMultiColor(a, b, rgb(96, 52, 32), rgb(92, 50, 30), rgb(58, 30, 18), rgb(62, 32, 20));
    for (int i = 0; i < 26; ++i) {   // the grain, gently wavy
        const float y0 = caseTop + 8.0f + static_cast<float>(i) * 26.0f;
        ImVec2 pts[24];
        for (int k = 0; k < 24; ++k) {
            const float x = caseLeft + (caseRight - caseLeft) * static_cast<float>(k) / 23.0f;
            pts[k] = at(x, y0 + 3.0f * std::sin(static_cast<float>(k) * 0.7f + static_cast<float>(i) * 1.3f));
        }
        dl->AddPolyline(pts, 24, rgb(40, 20, 10, 40), px(1.4f));
    }
    // the curved cheeks: lighter edges where the sides sweep in
    dl->AddRect(a, b, rgb(140, 84, 52, 120), px(24), px(3));
    dl->AddRect(at(-12, -10), at(1012, 612), rgb(30, 14, 8, 200), px(6), px(6));   // the lip round the plate
}

void SwarmatronPanel::drawPlate()
{
    // the teal plate, crackle-finished, and the ribbons' plate below it, set a little lower
    dl->AddRectFilledMultiColor(at(0, 0), at(1000, ribbonPlateTop), rgb(112, 176, 165), rgb(104, 170, 160), rgb(88, 152, 144), rgb(94, 158, 150));
    dl->AddRectFilledMultiColor(at(0, ribbonPlateTop), at(1000, 600), rgb(96, 160, 150), rgb(92, 156, 146), rgb(80, 142, 134), rgb(84, 146, 138));
    for (const Blob& c : crackle()) {
        const ImU32 col = c.shade == 0 ? rgb(150, 205, 192, 38) : c.shade == 1 ? rgb(40, 90, 84, 30) : rgb(200, 235, 225, 22);
        dl->AddCircleFilled(at(c.x, c.y), px(c.r), col, 10);
        dl->AddCircle(at(c.x, c.y), px(c.r), rgb(40, 80, 75, 26), 10, px(0.8f));
    }
    dl->AddLine(at(0, ribbonPlateTop), at(1000, ribbonPlateTop), rgb(30, 60, 55, 200), px(3));
    dl->AddLine(at(0, ribbonPlateTop + 2), at(1000, ribbonPlateTop + 2), rgb(170, 220, 205, 90), px(1.5f));
    for (const ImVec2 s : {ImVec2(18, 30), ImVec2(982, 30), ImVec2(18, 200), ImVec2(982, 200), ImVec2(18, 330), ImVec2(982, 330),
                           ImVec2(18, 380), ImVec2(982, 380), ImVec2(18, 585), ImVec2(982, 585)})
        screw(s.x, s.y);
}

void SwarmatronPanel::label(float x, float y, const char* text, float size)
{
    ImFont* font = ImGui::GetFont();
    const float fs = px(size);
    const ImVec2 t = font->CalcTextSizeA(fs, 1e9f, 0.0f, text);
    const ImVec2 c = at(x, y);
    const ImVec2 q(c.x - t.x * 0.5f, c.y - t.y * 0.5f);
    dl->AddText(font, fs, q, rgb(18, 22, 20, 235), text);   // stencilled: a touch of weight
    dl->AddText(font, fs, ImVec2(q.x + px(0.8f), q.y), rgb(18, 22, 20, 200), text);
}

void SwarmatronPanel::screw(float x, float y)
{
    dl->AddCircleFilled(at(x, y), px(6.5f), rgb(150, 156, 152));
    dl->AddCircleFilled(at(x - 1, y - 1), px(4.5f), rgb(205, 210, 206));
    dl->AddLine(at(x - 4, y), at(x + 4, y), rgb(80, 84, 82), px(1.5f));
    dl->AddLine(at(x, y - 4), at(x, y + 4), rgb(80, 84, 82), px(1.5f));
}

void SwarmatronPanel::knob(const char* suffix, float x, float y, float r, bool big)
{
    Parameter* q = p(suffix);
    if (!q) return;
    const float lo = q->min(), hi = q->max();
    float t = (q->value() - lo) / std::max(1e-6f, hi - lo);
    // turned by dragging up and down, by the pointer or a finger of its own
    ImGui::SetCursorScreenPos(at(x - r * 1.3f, y - r * 1.3f));
    ImGui::PushID(suffix);
    ImGui::InvisibleButton("knob", ImVec2(px(r * 2.6f), px(r * 2.6f)));
    const float travel = px(big ? 260.0f : 180.0f);   // pixels for the whole sweep
    float dy = 0.0f;
    if (ImGui::IsItemActive()) dy = ImGui::GetIO().MouseDelta.y;
    else if (const widgets::touch::Finger* f = widgets::touch::drag()) dy = f->delta.y;
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) dy = -ImGui::GetIO().MouseWheel * travel * 0.02f;
    if (dy != 0.0f) {
        t = std::clamp(t - dy / travel, 0.0f, 1.0f);
        q->set(lo + t * (hi - lo));
    }
    if (ImGui::IsItemActive() || ImGui::IsItemHovered()) {   // what it is set to, small, under it
        char v[24];
        if (std::string(suffix).rfind("trim", 0) == 0) std::snprintf(v, sizeof v, "%+.0f c", Swarmatron::trimCents(q->value()));   // a tuning trim: cents
        else std::snprintf(v, sizeof v, "%d", static_cast<int>(std::lround(t * 100.0f)));
        const ImVec2 c = at(x, y + r + 12.0f);
        ImFont* font = ImGui::GetFont();
        const ImVec2 ts = font->CalcTextSizeA(px(15), 1e9f, 0.0f, v);
        dl->AddText(font, px(15), ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), rgb(20, 40, 36, 220), v);
    }
    ImGui::PopID();
    // the knob: a shadow, the black fluted skirt, the brushed cap, the white line
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(3), c.y + px(4)), px(r * 1.12f), rgb(0, 0, 0, 70), 32);
    dl->AddCircleFilled(c, px(r * 1.1f), rgb(14, 14, 16), 32);
    for (int i = 0; i < 28; ++i) {   // the flutes round the skirt
        const float a = 6.2831853f * static_cast<float>(i) / 28.0f;
        dl->AddLine(ImVec2(c.x + std::cos(a) * px(r * 0.82f), c.y + std::sin(a) * px(r * 0.82f)),
                    ImVec2(c.x + std::cos(a) * px(r * 1.08f), c.y + std::sin(a) * px(r * 1.08f)), rgb(46, 46, 50), px(1.0f));
    }
    const float cap = big ? r * 0.82f : r * 0.62f;
    for (int i = 0; i < 6; ++i) {   // brushed aluminium, lighter toward the middle
        const int g = 150 + i * 16;
        dl->AddCircleFilled(ImVec2(c.x - px(i * 0.25f), c.y - px(i * 0.25f)), px(cap * (1.0f - static_cast<float>(i) * 0.12f)), rgb(g, g + 2, g + 4), 28);
    }
    if (big) for (int i = 1; i < 6; ++i) dl->AddCircle(c, px(cap * static_cast<float>(i) / 6.0f), rgb(255, 255, 255, 30), 28, px(0.8f));
    const float ang = (-135.0f + 270.0f * t) * 3.14159265f / 180.0f - 1.5707963f;
    const ImVec2 d(std::cos(ang), std::sin(ang));
    const float from = big ? cap * 1.02f : cap * 1.05f;
    dl->AddLine(ImVec2(c.x + d.x * px(from), c.y + d.y * px(from)), ImVec2(c.x + d.x * px(r * 1.06f), c.y + d.y * px(r * 1.06f)),
                rgb(245, 245, 240), px(big ? 3.0f : 2.4f));
}

void SwarmatronPanel::toggle(const char* suffix, float x, float y)
{
    Parameter* q = p(suffix);
    if (!q) return;
    ImGui::SetCursorScreenPos(at(x - 18, y - 30));
    ImGui::PushID(suffix);
    if (ImGui::InvisibleButton("toggle", ImVec2(px(36), px(60)))) q->set(q->boolValue() ? 0.0f : 1.0f);
    ImGui::PopID();
    const bool up = q->boolValue();
    const ImVec2 c = at(x, y);
    // the hex nut and its threaded bushing
    dl->AddNgonFilled(ImVec2(c.x + px(1.5f), c.y + px(2)), px(12), rgb(0, 0, 0, 70), 6);
    dl->AddNgonFilled(c, px(12), rgb(160, 164, 162), 6);
    dl->AddNgonFilled(c, px(8.5f), rgb(205, 209, 207), 6);
    dl->AddCircleFilled(c, px(5.5f), rgb(120, 124, 122), 16);
    // the bat: short and stout, tapering from the bushing to a rounded end, thrown up or down
    const float dir = up ? -1.0f : 1.0f, len = 15.0f;
    const ImVec2 base0 = at(x - 3.6f, y), base1 = at(x + 3.6f, y);
    const ImVec2 tip0 = at(x - 2.6f, y + dir * len), tip1 = at(x + 2.6f, y + dir * len);
    dl->AddQuadFilled(ImVec2(base0.x + px(2), base0.y + px(2)), ImVec2(base1.x + px(2), base1.y + px(2)),
                      ImVec2(tip1.x + px(2), tip1.y + px(2)), ImVec2(tip0.x + px(2), tip0.y + px(2)), rgb(0, 0, 0, 80));   // its shadow
    dl->AddQuadFilled(base0, base1, tip1, tip0, rgb(178, 182, 180));
    dl->AddLine(at(x - 1.0f, y + dir * 2.0f), at(x - 0.8f, y + dir * (len - 1.0f)), rgb(245, 247, 245), px(1.6f));   // the shine
    dl->AddCircleFilled(at(x, y + dir * len), px(4.2f), rgb(196, 200, 198), 16);
    dl->AddCircleFilled(at(x - 1.0f, y + dir * len - 1.0f), px(1.8f), rgb(250, 250, 250), 10);
}

void SwarmatronPanel::pushButton(ImVec2 c, float r, bool on)
{
    // a black latching push button: in, it is off - sunken and dark; out, it is on - raised, its
    // cap catching the light, and lit round its rim
    dl->AddCircleFilled(ImVec2(c.x + px(2), c.y + px(3)), px(r + 1.0f), rgb(0, 0, 0, 70), 32);
    if (on) {
        dl->AddCircleFilled(c, px(r + 7.0f), rgb(255, 150, 40, 40), 32);   // the glow
        dl->AddCircle(c, px(r + 2.5f), rgb(255, 170, 60, 230), 32, px(3.0f));
    }
    dl->AddCircleFilled(c, px(r), rgb(26, 26, 28), 32);                        // the bezel
    if (on) {
        dl->AddCircleFilled(ImVec2(c.x, c.y - px(1.5f)), px(r - 4.0f), rgb(44, 44, 48), 32);
        dl->PathArcTo(ImVec2(c.x, c.y - px(1.5f)), px(r - 7.0f), 3.5f, 5.6f, 16);
        dl->PathStroke(rgb(255, 255, 255, 120), px(2.5f));
    } else {
        dl->AddCircleFilled(c, px(r - 4.0f), rgb(6, 6, 7), 32);
        dl->AddCircle(c, px(r - 5.0f), rgb(0, 0, 0, 255), 32, px(3.5f));
    }
}

void SwarmatronPanel::voiceButton(int v, float x, float y)
{
    Parameter* q = p("voice" + std::to_string(v + 1));
    if (!q) return;
    ImGui::SetCursorScreenPos(at(x - 22, y - 22));
    ImGui::PushID(v);
    if (ImGui::InvisibleButton("voice", ImVec2(px(44), px(44)))) q->set(q->boolValue() ? 0.0f : 1.0f);
    ImGui::PopID();
    pushButton(at(x, y), 20.0f, q->boolValue());
}

void SwarmatronPanel::roundButton(const char* suffix, float x, float y, const char* letter)
{
    Parameter* q = p(suffix);
    if (!q) return;
    ImGui::SetCursorScreenPos(at(x - 22, y - 22));
    ImGui::PushID(suffix);
    if (ImGui::InvisibleButton("ab", ImVec2(px(44), px(44)))) q->set(q->boolValue() ? 0.0f : 1.0f);
    ImGui::PopID();
    pushButton(at(x, y), 19.0f, q->boolValue());
    label(x, y + 36, letter, 22.0f);
}

void SwarmatronPanel::interruptButton(float x, float y)
{
    // I: the audio cut while it is held
    ImGui::SetCursorScreenPos(at(x - 18, y - 18));
    ImGui::InvisibleButton("interrupt", ImVec2(px(36), px(36)));
    const bool held = ImGui::IsItemActive();
    engine.swarm().interrupt.store(held, std::memory_order_relaxed);
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(2), c.y + px(2)), px(14), rgb(0, 0, 0, 70), 24);
    dl->AddCircleFilled(c, px(13.5f), rgb(150, 154, 152), 24);
    dl->AddCircleFilled(c, px(10.5f), held ? rgb(200, 200, 196) : rgb(236, 236, 230), 24);
    dl->AddCircle(c, px(10.5f), rgb(120, 120, 116), 24, px(1));
}

void SwarmatronPanel::pilot(float x, float y)
{
    const Parameter* on = p("on");
    const bool lit = on && on->boolValue();
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(c, px(11), rgb(160, 164, 162), 24);   // its chrome bezel
    dl->AddCircleFilled(c, px(8), lit ? rgb(70, 110, 255) : rgb(20, 30, 70), 24);
    if (lit) {
        dl->AddCircleFilled(c, px(16), rgb(90, 130, 255, 50), 24);
        dl->AddCircleFilled(ImVec2(c.x - px(2.5f), c.y - px(2.5f)), px(2.5f), rgb(220, 230, 255, 220), 12);
    }
}

void SwarmatronPanel::powerKey(float x, float y)
{
    Parameter* on = p("on");
    if (!on) return;
    ImGui::SetCursorScreenPos(at(x - 24, y - 30));
    if (ImGui::InvisibleButton("key", ImVec2(px(48), px(60)))) on->set(on->boolValue() ? 0.0f : 1.0f);
    const bool turned = on->boolValue();
    const ImVec2 c = at(x, y);
    dl->AddCircleFilled(ImVec2(c.x + px(2), c.y + px(3)), px(15), rgb(0, 0, 0, 80), 28);
    for (int i = 0; i < 5; ++i) {
        const int g = 150 + i * 20;
        dl->AddCircleFilled(c, px(15.0f - static_cast<float>(i) * 2.2f), rgb(g, g + 2, g + 6), 28);
    }
    // the key in its barrel: upright when off, a quarter turn clockwise when on
    const float a = turned ? 0.0f : -1.5707963f;
    const ImVec2 d(std::cos(a), std::sin(a)), n(-d.y, d.x);
    const auto pt = [&](float along, float across) { return ImVec2(c.x + (d.x * along + n.x * across) * scale, c.y + (d.y * along + n.y * across) * scale); };
    dl->AddQuadFilled(pt(-2, -3), pt(30, -9), pt(30, 9), pt(-2, 3), rgb(200, 204, 206));
    dl->AddQuad(pt(-2, -3), pt(30, -9), pt(30, 9), pt(-2, 3), rgb(120, 124, 126), px(1));
    dl->AddCircle(pt(36, 0), px(7), rgb(190, 194, 196), 16, px(2));   // its ring
}

void SwarmatronPanel::ribbon(float x0, float x1, float y0, float y1, bool pitch)
{
    Parameter* q = p(pitch ? "pitch" : "swarm");
    // the wooden base, varnished
    dl->AddRectFilled(at(x0 + 4, y0 + 6), at(x1 + 4, y1 + 6), rgb(0, 0, 0, 80), px(10));
    dl->AddRectFilledMultiColor(at(x0, y0), at(x1, y1), rgb(150, 66, 34), rgb(140, 60, 30), rgb(96, 40, 20), rgb(104, 44, 22));
    dl->AddRect(at(x0, y0), at(x1, y1), rgb(60, 24, 12), px(10), px(2));
    dl->AddLine(at(x0 + 10, y0 + 4), at(x1 - 10, y0 + 4), rgb(230, 150, 110, 90), px(2));
    // the leather strip, a little longer than the base to its springs at the right
    const float ly0 = y0 + (y1 - y0) * 0.2f, ly1 = y0 + (y1 - y0) * 0.62f, lx0 = x0 + 18, lx1 = x1 + 40;
    dl->AddRectFilled(at(lx0, ly0 + 3), at(lx1, ly1 + 3), rgb(0, 0, 0, 90));
    dl->AddRectFilledMultiColor(at(lx0, ly0), at(lx1, ly1), rgb(40, 74, 56), rgb(38, 70, 54), rgb(24, 48, 36), rgb(26, 50, 38));
    for (int i = 0; i < 40; ++i) {   // its grain
        const float gx = lx0 + (lx1 - lx0) * static_cast<float>((i * 37) % 40) / 40.0f;
        dl->AddLine(at(gx, ly0 + 3), at(gx + 9, ly1 - 3), rgb(255, 255, 255, 10), px(1));
    }
    // the clamp at the left, the chrome bar and the two springs at the right
    dl->AddRectFilled(at(x0 + 6, ly0 - 6), at(x0 + 30, ly1 + 6), rgb(180, 184, 182), px(2));
    screw(x0 + 18, (ly0 + ly1) * 0.5f);
    const float sy0 = ly0 + 4, sy1 = ly1 - 4, bx = x1 + 40;
    dl->AddRectFilled(at(bx - 4, ly0 - 4), at(bx + 4, ly1 + 4), rgb(196, 200, 198));
    for (const float sy : {sy0, sy1}) {
        ImVec2 pts[18];
        for (int k = 0; k < 18; ++k) pts[k] = at(bx + 4 + static_cast<float>(k) * 3.0f, sy + ((k % 2) ? 3.0f : -3.0f));
        dl->AddPolyline(pts, 18, rgb(200, 204, 202), px(1.6f));
    }
    dl->AddRectFilled(at(bx + 56, ly0 - 8), at(bx + 76, ly1 + 8), rgb(150, 154, 152), px(3));
    screw(bx + 66, (ly0 + ly1) * 0.5f);
    // the wires: red at the right, black at the left
    dl->AddBezierCubic(at(bx - 6, ly0 - 4), at(bx - 10, ly0 - 26), at(bx - 30, ly0 - 30), at(bx - 40, ly0 - 20), rgb(200, 30, 30), px(1.6f));
    dl->AddBezierCubic(at(x0 + 24, ly0 - 4), at(x0 + 20, ly0 - 24), at(x0 + 40, ly0 - 28), at(x0 + 50, ly0 - 16), rgb(20, 20, 20), px(1.6f));
    if (!q) return;
    // played by pressing along the leather: the pointer, or a finger of its own (the strip and a
    // little round it - the gap between the ribbons belongs to the tuning trims)
    ImGui::SetCursorScreenPos(at(lx0, ly0 - 10));
    ImGui::PushID(pitch ? "pitchribbon" : "swarmribbon");
    ImGui::InvisibleButton("ribbon", ImVec2(px(lx1 - 30 - lx0), px(ly1 - ly0 + 20)));
    float fx = -1.0f;
    if (ImGui::IsItemActive()) fx = ImGui::GetIO().MousePos.x;
    else if (const widgets::touch::Finger* f = widgets::touch::drag(); f && !f->lifted) fx = f->pos.x;
    ImGui::PopID();
    const float playLeft = at(lx0, 0).x, playRight = at(lx1 - 30, 0).x;
    if (fx >= 0.0f) q->set(std::clamp((fx - playLeft) / (playRight - playLeft), 0.0f, 1.0f));
    if (pitch) engine.swarm().pitchDown.store(fx >= 0.0f, std::memory_order_relaxed);
    // where it is pressed (or was last), a mark on the leather
    const float mx = playLeft + (playRight - playLeft) * q->value();
    const float my0 = at(0, ly0).y, my1 = at(0, ly1).y;
    if (fx >= 0.0f) {
        dl->AddCircleFilled(ImVec2(mx, (my0 + my1) * 0.5f), px(14), rgb(255, 255, 255, 50), 24);
        dl->AddLine(ImVec2(mx, my0), ImVec2(mx, my1), rgb(255, 255, 255, 200), px(2));
    } else {
        dl->AddLine(ImVec2(mx, my0 + px(4)), ImVec2(mx, my1 - px(4)), rgb(255, 255, 255, 60), px(1.5f));
    }
}

void SwarmatronPanel::trims(float x0, float x1, float y)
{
    // the eight tuning trims between the ribbons: screw heads in their holes, the slots turned as
    // they are set. Far too small to turn here - a tap on the row opens them as eight knobs.
    ImGui::SetCursorScreenPos(at(x0 - 20, y - 12));
    if (ImGui::InvisibleButton("trims", ImVec2(px(x1 - x0 + 40), px(24)))) trimsOpen = true;
    const bool hot = ImGui::IsItemHovered();
    for (int v = 0; v < Swarmatron::voiceCount; ++v) {
        const Parameter* q = p("trim" + std::to_string(v + 1));
        if (!q) continue;
        const ImVec2 c = at(x0 + (x1 - x0) * static_cast<float>(v) / 7.0f, y);
        dl->AddCircleFilled(c, px(7.5f), rgb(10, 14, 12), 16);           // the hole
        dl->AddCircleFilled(c, px(5.5f), rgb(150, 150, 140), 16);        // the screw head
        const float a = q->value() * 2.4f;                               // its slot
        dl->AddLine(ImVec2(c.x - std::cos(a) * px(4.5f), c.y - std::sin(a) * px(4.5f)),
                    ImVec2(c.x + std::cos(a) * px(4.5f), c.y + std::sin(a) * px(4.5f)), rgb(40, 40, 36), px(1.8f));
    }
    if (hot) dl->AddRect(at(x0 - 18, y - 11), at(x1 + 18, y + 11), rgb(255, 255, 255, 90), px(6), px(1.5f));
    // the ribbon trims at the left, set at the factory
    dl->AddCircleFilled(at(78, 466), px(3.5f), rgb(10, 14, 12), 10);
    dl->AddCircleFilled(at(78, 484), px(3.5f), rgb(10, 14, 12), 10);
}

void SwarmatronPanel::trimsPanel()
{
    // the tuning trims as knobs, over the panel: each voice's offset, +-25 cents
    dl->AddRectFilled(at(caseLeft, caseTop), at(caseRight, caseBottom), rgb(0, 0, 0, 120), px(24));
    const float bx0 = 120, bx1 = 880, by0 = 170, by1 = 420;
    dl->AddRectFilled(at(bx0 + 6, by0 + 8), at(bx1 + 6, by1 + 8), rgb(0, 0, 0, 90), px(14));
    dl->AddRectFilledMultiColor(at(bx0, by0), at(bx1, by1), rgb(112, 176, 165), rgb(104, 170, 160), rgb(88, 152, 144), rgb(94, 158, 150));
    dl->AddRect(at(bx0, by0), at(bx1, by1), rgb(30, 60, 55), px(14), px(3));
    label(500, by0 + 30, "TUNING TRIMS  1 - 8", 26.0f);
    label(500, by1 - 26, "each voice's pitch, +-25 cents  -  tap outside to close", 15.0f);
    for (int v = 0; v < Swarmatron::voiceCount; ++v) {
        const float x = bx0 + 70 + static_cast<float>(v) * 89.0f;
        label(x, 250, std::to_string(v + 1).c_str(), 22.0f);
        knob(("trim" + std::to_string(v + 1)).c_str(), x, 300, 26);
    }
    // a tap outside the box closes it
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const ImVec2 m = ImGui::GetIO().MousePos, a = at(bx0, by0), b = at(bx1, by1);
        if (m.x < a.x || m.x > b.x || m.y < a.y || m.y > b.y) trimsOpen = false;
    }
}

void SwarmatronPanel::readout()
{
    // engraved on the case's lower rim: what it plays
    const Swarmatron& s = engine.swarm();
    char t[128];
    std::snprintf(t, sizeof t, "PITCH %.1f Hz    SPREAD %.1f st    CUTOFF %.0f Hz    MIDI CH 2 (DRONE)", s.pitchShown(), s.spreadShown(), s.cutoffShown());
    ImFont* font = ImGui::GetFont();
    const ImVec2 ts = font->CalcTextSizeA(px(16), 1e9f, 0.0f, t);
    const ImVec2 c = at(500, caseBottom + 18);
    dl->AddText(font, px(16), ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), rgb(200, 190, 170, 200), t);
}
