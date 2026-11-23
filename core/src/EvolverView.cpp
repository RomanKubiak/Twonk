#include "EvolverView.hpp"

#include "EvolverLink.hpp"
#include "Parameters.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"
#include "Widgets/Knob.hpp"
#include "imgui_internal.h"

#include "ProgramSpec.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

namespace spec = evolver::spec;

// The panel's colours: the Evolver's deep blue, the lighter blue of its sections, white print.
const ImVec4 panelBlue(0.17f, 0.19f, 0.55f, 1.0f);
constexpr ImU32 boxFill = IM_COL32(52, 60, 172, 255);
constexpr ImU32 boxEdge = IM_COL32(126, 138, 236, 255);
constexpr ImU32 print = IM_COL32(242, 244, 255, 255);
constexpr ImU32 printDim = IM_COL32(150, 158, 220, 255);
constexpr ImU32 flow = IM_COL32(242, 156, 42, 255);   // the orange signal-flow arrows
const ImVec4 inkWhite(0.95f, 0.96f, 1.0f, 1.0f);

/// The misc parameters the SELECT knob steps through: the panel's printed list (Name, which
/// is not a parameter, left out), then the sequencer's and clock's that sit under shift.
struct Misc {
    const char* name;
    int number;
    int placed;   ///< 0 a plain parameter; 1 the pre/post half of a placed one
};
constexpr Misc miscList[] = {
    {"Voice Volume", 31, 0},  {"Trigger Select", 54, 0}, {"Key Mode", 71, 0},    {"Key Off/Xpose", 55, 0},
    {"Pitch Wheel Range", 70, 0}, {"Osc Slop", 69, 0},   {"Input Mode", 62, 0},  {"Env Shape", 88, 0},
    {"Input Hack", 63, 0},    {"HP Pre/Post", 84, 1},    {"Dist Pre/Post", 103, 1}, {"BPM", 66, 0},
    {"Clock Divide", 67, 0},  {"Seq 1 Dest", 56, 0},     {"Seq 2 Dest", 57, 0},  {"Seq 3 Dest", 58, 0},
    {"Seq 4 Dest", 59, 0},
};
constexpr int miscCount = static_cast<int>(sizeof miscList / sizeof miscList[0]);

/// The fixed modulation routes MISC on the modulators shows: amount, then destination.
struct Route {
    const char* name;
    int amount;
};
constexpr Route routes[] = {
    {"Mod Wheel", 120}, {"Pressure", 122}, {"Breath", 124}, {"Velocity", 118},
    {"Foot Controller", 126}, {"In Peak", 114}, {"In Env Follower", 116},
};
constexpr int routeCount = static_cast<int>(sizeof routes / sizeof routes[0]);

/// The four general slots' source, amount and destination.
constexpr int slotBase[4] = {85, 90, 93, 96};

}  // namespace

EvolverView::EvolverView(Parameters& params, EvolverLink& link) : params(params), link(link) {}

Parameter* EvolverView::param(int number)
{
    if (!bindDone) {
        for (int u = 0; u < EvolverLink::unitCount; ++u)
            for (int n = 0; n < spec::paramCount; ++n)
                bound[static_cast<std::size_t>(u)][static_cast<std::size_t>(n)] =
                    params.find("evo." + std::to_string(u + 1) + "." + std::to_string(n));
        for (int u = 0; u < EvolverLink::unitCount; ++u)
            for (int st = 0; st < EvolverLink::steps; ++st)
                boundSteps[static_cast<std::size_t>(u)][static_cast<std::size_t>(st)] =
                    params.find("evo." + std::to_string(u + 1) + ".s" + std::to_string(st));
        bindDone = true;
    }
    if (number < 0 || number >= spec::paramCount)
        return nullptr;
    return bound[static_cast<std::size_t>(unit)][static_cast<std::size_t>(number)];
}

int EvolverView::value(int number)
{
    const Parameter* p = param(number);
    return p ? static_cast<int>(std::lround(p->value())) : 0;
}

void EvolverView::set(int number, int raw)
{
    if (Parameter* p = param(number)) {
        const spec::Param& info = spec::params[number];
        p->set(static_cast<float>(std::clamp(raw, static_cast<int>(info.min), static_cast<int>(info.max))));
    }
    showParam(unit, number);
}

void EvolverView::showParam(int u, int number)
{
    shownUnit = u;
    shownParam = number;
}

void EvolverView::knob(int number, const char* label, ImVec2 pos, ImVec2 size)
{
    Parameter* p = param(number);
    if (!p)
        return;
    const spec::Param& info = spec::params[number];
    char text[32];
    spec::format(number, value(number), text, sizeof text);
    float t = p->normalized();
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(number);
    if (widgets::knob("k", size, &t, label ? label : info.label, text, widgets::KnobStyle::evolver, true)) {
        p->setNormalized(t);
        p->set(std::round(p->value()));   // the Evolver's values are whole numbers
        showParam(unit, number);
    }
    if (ImGui::IsItemActive())
        showParam(unit, number);
    ImGui::PopID();
}

template <typename Get, typename Put>
void EvolverView::knobPart(const char* id, const char* label, const char* text, int lo, int hi, ImVec2 pos, ImVec2 size, Get get, Put put)
{
    float t = hi > lo ? static_cast<float>(get() - lo) / static_cast<float>(hi - lo) : 0.0f;
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(id);
    if (widgets::knob("k", size, &t, label, text, widgets::KnobStyle::evolver, true))
        put(lo + static_cast<int>(std::lround(t * static_cast<float>(hi - lo))));
    ImGui::PopID();
}

bool EvolverView::key(const char* id, ImVec2 c, float s, bool lit, bool blueLed)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 half(15.0f * s, 8.0f * s);
    ImGui::SetCursorScreenPos(ImVec2(c.x - half.x - 4.0f * s, c.y - half.y - 4.0f * s));
    ImGui::InvisibleButton(id, ImVec2(2.0f * half.x + 26.0f * s, 2.0f * half.y + 8.0f * s));   // the LED's side too
    const bool tapped = ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && widgets::isTap();
    const bool held = ImGui::IsItemActive();
    // an oval grey key, lit from above, sunk a little while pressed
    const float sink = held ? 1.0f * s : 0.0f;
    const ImVec2 k0(c.x - half.x, c.y - half.y + sink), k1(c.x + half.x, c.y + half.y + sink);
    d->AddRectFilled(ImVec2(k0.x, k0.y + 2.0f * s), ImVec2(k1.x, k1.y + 2.0f * s), IM_COL32(10, 10, 40, 140), half.y);
    const int v0 = d->VtxBuffer.Size;
    d->AddRectFilled(k0, k1, IM_COL32_WHITE, half.y);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, v0, d->VtxBuffer.Size, k0, ImVec2(k0.x, k1.y),
                                                  held ? IM_COL32(170, 172, 180, 255) : IM_COL32(222, 224, 230, 255),
                                                  IM_COL32(128, 130, 140, 255));
    d->AddRect(k0, k1, IM_COL32(30, 30, 50, 200), half.y, 1.0f);
    // its LED to the right
    const ImVec2 led(k1.x + 10.0f * s, c.y);
    const float r = 4.2f * s;
    if (lit) {
        const ImU32 glow = blueLed ? IM_COL32(90, 150, 255, 90) : IM_COL32(255, 60, 40, 90);
        const ImU32 core = blueLed ? IM_COL32(150, 200, 255, 255) : IM_COL32(255, 70, 50, 255);
        d->AddCircleFilled(led, r * 2.2f, glow, 0);
        d->AddCircleFilled(led, r, core, 0);
    } else {
        d->AddCircleFilled(led, r, IM_COL32(60, 54, 90, 255), 0);
    }
    return tapped;
}

void EvolverView::section(ImVec2 p0, ImVec2 p1, const char* title, float s)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p0, p1, boxFill, 8.0f * s);
    d->AddRect(p0, p1, boxEdge, 8.0f * s, 1.5f * s);
    if (title && *title)
        widgets::textLeft(ImVec2(p0.x + 10.0f * s, p0.y + 4.0f * s), ImVec2(p1.x, p0.y + 22.0f * s), title, 13.0f * s, print);
}

void EvolverView::draw(ImVec2 pos, ImVec2 size)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    // the panel is laid out on a 1900 x 900 design and scaled to the screen
    const float s = std::min(size.x / 1900.0f, size.y / 900.0f);
    const ImVec2 origin(pos.x + (size.x - 1900.0f * s) * 0.5f, pos.y);
    const auto at = [&](float x, float y) { return ImVec2(origin.x + x * s, origin.y + y * s); };
    d->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), ImGui::GetColorU32(panelBlue));
    const Theme::PaletteScope colours(inkWhite, panelBlue);

    const float cw = 76.0f, ch = 100.0f;   // a knob's cell
    const ImVec2 cell(cw * s, ch * s);
    const auto knobAt = [&](int number, float x, float y, const char* label = nullptr) { knob(number, label, at(x, y), cell); };
    char text[64];

    // ================= the top row =================
    const float top = 12.0f, rowH = 238.0f;
    const float k1 = top + 26.0f, k2 = top + 26.0f + ch + 6.0f;   // the two knob rows

    // the logo and TRANSPOSE
    widgets::textLeft(at(22.0f, top + 20.0f), at(170.0f, top + 70.0f), "evolver", 40.0f * s, IM_COL32(110, 130, 255, 255));
    widgets::textCentered(at(14.0f, top + 120.0f), at(164.0f, top + 138.0f), "TRANSPOSE", 12.0f * s, print);
    for (int t = -2; t <= 2; ++t) {
        const ImVec2 c = at(40.0f + static_cast<float>(t + 2) * 25.0f, top + 152.0f);
        d->AddCircleFilled(c, 4.0f * s, transpose[static_cast<std::size_t>(unit)] == t ? IM_COL32(255, 70, 50, 255) : IM_COL32(60, 54, 90, 255), 0);
        std::snprintf(text, sizeof text, "%+d", t);
        widgets::textCentered(ImVec2(c.x - 12.0f * s, c.y + 6.0f * s), ImVec2(c.x + 12.0f * s, c.y + 20.0f * s), t == 0 ? "0" : text, 10.0f * s, print);
    }
    int& tr = transpose[static_cast<std::size_t>(unit)];
    if (key("down", at(52.0f, top + 196.0f), s, false) && tr > -2) {
        --tr;
        link.sendMain(unit, 3, 36 + 12 * tr);   // main parameter 3, master transpose: 36 is none
    }
    if (key("up", at(112.0f, top + 196.0f), s, false) && tr < 2) {
        ++tr;
        link.sendMain(unit, 3, 36 + 12 * tr);
    }
    widgets::textCentered(at(30.0f, top + 208.0f), at(76.0f, top + 224.0f), "Down", 11.0f * s, print);
    widgets::textCentered(at(90.0f, top + 208.0f), at(136.0f, top + 224.0f), "Up", 11.0f * s, print);

    // ENVELOPE 3
    float x = 176.0f;
    section(at(x, top), at(x + 4.0f * cw + 12.0f, top + rowH), "ENVELOPE 3", s);
    knobAt(49, x + 6.0f, k1);
    knobAt(48, x + 6.0f + cw, k1);
    knobAt(113, x + 6.0f + 2.0f * cw, k1);
    knobAt(112, x + 6.0f + 3.0f * cw, k1);
    for (int i = 0; i < 4; ++i)
        knobAt(50 + i, x + 6.0f + static_cast<float>(i) * cw, k2);

    // LFOs: four keys pick one; frequency, amount, shape, destination and key sync are its
    x += 4.0f * cw + 24.0f;
    section(at(x, top), at(x + 60.0f + 3.0f * cw, top + rowH), "LFOs", s);
    for (int i = 0; i < 4; ++i) {
        std::snprintf(text, sizeof text, "%d", i + 1);
        widgets::textLeft(at(x + 8.0f, top + 44.0f + static_cast<float>(i) * 48.0f), at(x + 20.0f, top + 60.0f + static_cast<float>(i) * 48.0f), text, 12.0f * s, print);
        ImGui::PushID(i);
        if (key("lfo", at(x + 34.0f, top + 52.0f + static_cast<float>(i) * 48.0f), s, lfo == i, true))
            lfo = i;
        ImGui::PopID();
    }
    {
        const int base = lfo < 2 ? 40 + 4 * lfo : 104 + 4 * (lfo - 2);
        knobAt(base, x + 60.0f, k1);
        // the amount: 0 - 100, with key sync adding 100 to it
        const int amount = value(base + 2);
        const bool synced = amount > 100;
        std::snprintf(text, sizeof text, "%d", synced ? amount - 100 : amount);
        knobPart("lfoamt", "Amount", text, 0, 100, at(x + 60.0f + 2.0f * cw, k1), cell, [&] { return synced ? amount - 100 : amount; },
                 [&](int v) { set(base + 2, synced ? v + 100 : v); });
        knobAt(base + 1, x + 60.0f, k2);
        knobAt(base + 3, x + 60.0f + 2.0f * cw, k2);
        if (key("keysync", at(x + 60.0f + cw + 26.0f, k2 - 4.0f), s, synced))
            set(base + 2, synced ? amount - 100 : amount + 100);
        widgets::textCentered(at(x + 60.0f + cw, k2 + 6.0f), at(x + 60.0f + 2.0f * cw, k2 + 22.0f), "Key Sync", 11.0f * s, print);
    }

    // the unit keys, GET (ask the unit for its program), SEND (give it this one), INIT
    x += 60.0f + 3.0f * cw + 12.0f;
    const float unitX = x;
    for (int u = 0; u < EvolverLink::unitCount; ++u) {
        std::snprintf(text, sizeof text, "%s%s", EvolverLink::unitName(u), u < 2 ? " Teensy" : " Ext");
        widgets::textLeft(at(unitX + 54.0f, top + 40.0f + static_cast<float>(u) * 34.0f), at(unitX + 150.0f, top + 58.0f + static_cast<float>(u) * 34.0f),
                          text, 12.0f * s, link.isConnected(u) ? print : printDim);
        ImGui::PushID(u);
        if (key("unit", at(unitX + 18.0f, top + 49.0f + static_cast<float>(u) * 34.0f), s, unit == u))
            unit = u;
        ImGui::PopID();
    }
    const auto action = [&](const char* id, const char* label, float y) {
        widgets::textLeft(at(unitX + 54.0f, y - 8.0f), at(unitX + 150.0f, y + 8.0f), label, 12.0f * s, print);
        return key(id, at(unitX + 18.0f, y), s, false);
    };
    if (action("get", "Get", top + 186.0f))
        link.requestProgram(unit);
    if (action("send", "Send", top + 218.0f)) {
        std::uint8_t program[EvolverLink::programBytes] = {};
        for (int n = 0; n < spec::paramCount; ++n)
            program[n] = static_cast<std::uint8_t>(value(n));
        for (int st = 0; st < EvolverLink::steps; ++st)   // and its sequences
            if (Parameter* p = stepParam(st))
                program[spec::paramCount + st] = static_cast<std::uint8_t>(std::lround(p->value()));
        link.sendProgram(unit, program);
    }

    // the display: which unit and where it is, then the parameter last touched
    x = unitX + 150.0f;
    {
        const ImVec2 l0 = at(x, top + 30.0f), l1 = at(x + 300.0f, top + 120.0f);
        d->AddRectFilled(ImVec2(l0.x - 6.0f * s, l0.y - 6.0f * s), ImVec2(l1.x + 6.0f * s, l1.y + 6.0f * s), IM_COL32(16, 16, 30, 255), 4.0f * s);
        d->AddRectFilled(l0, l1, IM_COL32(20, 80, 200, 255), 2.0f * s);
        const ImU32 lcd = IM_COL32(190, 245, 255, 255);
        const std::string port = link.outPort(unit);
        std::snprintf(text, sizeof text, "Evolver %s  %s", EvolverLink::unitName(unit), port.empty() ? "- no port -" : port.c_str());
        widgets::textLeft(ImVec2(l0.x + 10.0f * s, l0.y + 8.0f * s), ImVec2(l1.x - 6.0f * s, l0.y + 38.0f * s), text, 17.0f * s, lcd);
        if (shownParam >= 0 && shownUnit == unit) {
            char v[32];
            spec::format(shownParam, value(shownParam), v, sizeof v);
            std::snprintf(text, sizeof text, "%s: %s", spec::params[shownParam].name, v);
        } else {
            std::snprintf(text, sizeof text, "SysEx program parameters, ch %d", EvolverLink::channelOf(unit));
        }
        widgets::textLeft(ImVec2(l0.x + 10.0f * s, l0.y + 46.0f * s), ImVec2(l1.x - 6.0f * s, l1.y - 6.0f * s), text, 17.0f * s, lcd);
        widgets::textCentered(at(x, top + 136.0f), at(x + 300.0f, top + 152.0f), "Analog / Digital Synth", 11.0f * s, print);
        widgets::textCentered(at(x, top + 152.0f), at(x + 300.0f, top + 168.0f), "Stereo Audio Processor", 11.0f * s, print);
        widgets::textCentered(at(x, top + 168.0f), at(x + 300.0f, top + 184.0f), "16 x 4 Sequencer", 11.0f * s, print);
        const std::string in = link.inPort(unit);
        std::snprintf(text, sizeof text, "in: %s", in.empty() ? "-" : in.c_str());
        widgets::textCentered(at(x, top + 200.0f), at(x + 300.0f, top + 216.0f), text, 10.0f * s, printDim);
    }

    // MISC PARAMS: SELECT steps through the list, VALUE sets the one selected
    x += 316.0f;
    section(at(x, top), at(x + 290.0f, top + rowH), "MISC PARAMS", s);
    {
        knobPart("select", "Select", miscList[misc].name, 0, miscCount - 1, at(x + 50.0f, k1), cell, [&] { return misc; },
                 [&](int v) { misc = std::clamp(v, 0, miscCount - 1); });
        const Misc& m = miscList[misc];
        if (m.placed) {   // the pre/post half of the highpass or the distortion
            const int raw = value(m.number);
            knobPart("value", "Value", raw >= 100 ? "Pre (input)" : "Post (output)", 0, 1, at(x + 50.0f + cw * 1.6f, k1), cell,
                     [&] { return raw >= 100 ? 1 : 0; }, [&](int v) { set(m.number, raw % 100 + (v ? 100 : 0)); });
        } else {
            knobAt(m.number, x + 50.0f + cw * 1.6f, k1, "Value");
        }
        for (int i = 0; i < 12 && i < miscCount; ++i) {   // the printed list, two columns; the rest under shift
            const float lx = x + 12.0f + static_cast<float>(i / 6) * 140.0f, ly = top + 134.0f + static_cast<float>(i % 6) * 16.0f;
            widgets::textLeft(at(lx, ly), at(lx + 138.0f, ly + 16.0f), miscList[i].name, 11.0f * s, i == misc ? IM_COL32(255, 200, 90, 255) : print);
        }
    }

    // MODULATORS: four slots, and MISC for the fixed routes
    x += 302.0f;
    section(at(x, top), at(x + 60.0f + 3.0f * cw + 10.0f, top + rowH), "MODULATORS", s);
    for (int i = 0; i < 4; ++i) {
        std::snprintf(text, sizeof text, "%d", i + 1);
        widgets::textLeft(at(x + 8.0f, top + 44.0f + static_cast<float>(i) * 44.0f), at(x + 20.0f, top + 60.0f + static_cast<float>(i) * 44.0f), text, 12.0f * s, print);
        ImGui::PushID(i);
        if (key("mod", at(x + 34.0f, top + 52.0f + static_cast<float>(i) * 44.0f), s, modSlot == i))
            modSlot = i;
        ImGui::PopID();
    }
    if (key("modmisc", at(x + 60.0f + 20.0f, k2 + 6.0f), s, modSlot == 4)) {
        if (modSlot == 4)
            fixedRoute = (fixedRoute + 1) % routeCount;   // again: the next route, as the hardware steps
        modSlot = 4;
    }
    widgets::textCentered(at(x + 60.0f, k2 + 18.0f), at(x + 60.0f + cw, k2 + 34.0f), "Misc", 11.0f * s, print);
    if (modSlot < 4) {
        knobAt(slotBase[modSlot], x + 60.0f, k1);
        knobAt(slotBase[modSlot] + 2, x + 60.0f + cw, k1);
        knobAt(slotBase[modSlot] + 1, x + 60.0f + 2.0f * cw, k1);
    } else {
        const Route& r = routes[fixedRoute];
        widgets::textCentered(at(x + 60.0f, k1 + 30.0f), at(x + 60.0f + cw, k1 + 60.0f), r.name, 12.0f * s, IM_COL32(255, 200, 90, 255));
        knobAt(r.amount + 1, x + 60.0f + cw, k1);
        knobAt(r.amount, x + 60.0f + 2.0f * cw, k1);
    }
    for (int i = 0; i < routeCount; ++i) {   // the printed list of the fixed routes
        const float lx = x + 60.0f + cw + static_cast<float>(i / 4) * 92.0f, ly = k2 + 10.0f + static_cast<float>(i % 4) * 16.0f;
        widgets::textLeft(at(lx, ly), at(lx + 92.0f, ly + 16.0f), routes[i].name, 10.5f * s,
                          modSlot == 4 && fixedRoute == i ? IM_COL32(255, 200, 90, 255) : print);
    }

    // ================= the bottom row =================
    const float bot = top + rowH + 14.0f;
    const float b1 = bot + 26.0f, b2 = bot + 26.0f + ch + 6.0f;

    // OSCILLATORS: keys 1 - 4 pick one; 3 and 4 have FM, ring and shape modulation
    x = 14.0f;
    section(at(x, bot), at(x + 64.0f + 4.0f * cw + 6.0f, bot + rowH), "OSCILLATORS", s);
    static constexpr const char* oscNames[4] = {"1 L", "2 R", "3 L", "4 R"};
    for (int i = 0; i < 4; ++i) {
        const float ky = bot + 52.0f + static_cast<float>(i) * 46.0f;
        widgets::textLeft(at(x + 6.0f, ky - 8.0f), at(x + 30.0f, ky + 8.0f), oscNames[i], 11.0f * s, print);
        ImGui::PushID(i);
        if (key("osc", at(x + 44.0f, ky), s, osc == i))
            osc = i;
        ImGui::PopID();
    }
    widgets::textLeft(at(x + 6.0f, bot + 222.0f), at(x + 60.0f, bot + 236.0f), osc < 2 ? "Analog" : "Digital", 10.0f * s, printDim);
    knobAt(osc * 4, x + 64.0f, b1);
    knobAt(osc * 4 + 1, x + 64.0f + cw, b1);
    knobAt(osc * 4 + 2, x + 64.0f + 2.0f * cw, b1, osc < 2 ? "Shape/PW" : "Shape");
    knobAt(osc * 4 + 3, x + 64.0f + 3.0f * cw, b1);
    static constexpr int glide[4] = {64, 68, 72, 76};
    if (osc >= 2) {
        const bool three = osc == 2;
        knobAt(three ? 73 : 77, x + 64.0f, b2);
        knobAt(three ? 75 : 79, x + 64.0f + cw, b2);
        knobAt(three ? 74 : 78, x + 64.0f + 2.0f * cw, b2);
    } else {
        widgets::textCentered(at(x + 64.0f, b2 + 40.0f), at(x + 64.0f + 3.0f * cw, b2 + 56.0f), "- Osc 3 / 4 only -", 11.0f * s, printDim);
    }
    knobAt(glide[osc], x + 64.0f + 3.0f * cw, b2);
    {
        const bool sync = value(65) != 0;
        if (key("sync", at(x + 64.0f + 3.0f * cw - 22.0f, b2 - 2.0f), s, sync))
            set(65, sync ? 0 : 1);
        widgets::textCentered(at(x + 64.0f + 2.0f * cw, b2 + 6.0f), at(x + 64.0f + 3.0f * cw - 4.0f, b2 + 20.0f), "Sync 2->1", 10.0f * s, print);
    }

    // NOISE and EXT IN
    x += 64.0f + 4.0f * cw + 14.0f;
    section(at(x, bot), at(x + cw + 8.0f, bot + rowH * 0.5f - 4.0f), "NOISE", s);
    knobAt(60, x + 4.0f, bot + 18.0f);
    section(at(x, bot + rowH * 0.5f + 4.0f), at(x + cw + 8.0f, bot + rowH), "EXT IN", s);
    knobAt(61, x + 4.0f, bot + rowH * 0.5f + 22.0f);
    d->AddTriangleFilled(at(x + cw + 10.0f, bot + 60.0f), at(x + cw + 18.0f, bot + 65.0f), at(x + cw + 10.0f, bot + 70.0f), flow);

    // LOW PASS FILTER
    x += cw + 22.0f;
    section(at(x, bot), at(x + 6.0f * cw + 10.0f, bot + rowH), "LOW PASS FILTER", s);
    {
        const bool four = value(80) != 0;
        if (key("pole", at(x + 160.0f, bot + 14.0f), s, four))
            set(80, four ? 0 : 1);
        widgets::textLeft(at(x + 196.0f, bot + 6.0f), at(x + 260.0f, bot + 22.0f), "4 Pole", 11.0f * s, print);
    }
    knobAt(16, x + 4.0f, b1);
    knobAt(22, x + 4.0f + cw, b1);
    knobAt(17, x + 4.0f + 2.0f * cw, b1);
    knobAt(81, x + 4.0f + 3.0f * cw, b1);
    knobAt(23, x + 4.0f + 4.0f * cw, b1);
    knobAt(18, x + 4.0f, b2);
    knobAt(19, x + 4.0f + cw, b2);
    knobAt(20, x + 4.0f + 2.0f * cw, b2);
    knobAt(21, x + 4.0f + 3.0f * cw, b2);
    knobAt(82, x + 4.0f + 4.0f * cw, b2);
    knobAt(83, x + 4.0f + 5.0f * cw, b2);

    // AMP
    x += 6.0f * cw + 18.0f;
    section(at(x, bot), at(x + 4.0f * cw + 10.0f, bot + rowH), "AMP", s);
    knobAt(24, x + 4.0f, b1);
    knobAt(25, x + 4.0f + cw, b1);
    knobAt(89, x + 4.0f + 2.0f * cw, b1);
    knobAt(30, x + 4.0f + 3.0f * cw, b1);
    for (int i = 0; i < 4; ++i)
        knobAt(26 + i, x + 4.0f + static_cast<float>(i) * cw, b2);

    // HP FILTER, FEEDBACK, DISTORTION: one control each, and Grunge
    const auto placed = [&](const char* id, int number, float px, float py) {
        const int raw = value(number);
        char t[24];
        std::snprintf(t, sizeof t, "%s %d", raw >= 100 ? "In" : "Out", raw % 100);
        knobPart(id, spec::params[number].label, t, 0, 99, at(px, py), cell, [&] { return raw % 100; },
                 [&](int v) { set(number, v + (raw >= 100 ? 100 : 0)); });
        if (ImGui::IsItemActive())
            showParam(unit, number);
    };
    x += 4.0f * cw + 18.0f;
    section(at(x, bot), at(x + cw + 8.0f, bot + rowH), "HP FILTER", s);
    placed("hpf", 84, x + 4.0f, bot + rowH * 0.5f - ch * 0.5f);
    x += cw + 14.0f;
    section(at(x, bot), at(x + cw + 8.0f, bot + rowH), "FEEDBACK", s);
    knobAt(32, x + 4.0f, b1);
    {
        const bool grunge = value(34) != 0;
        if (key("grunge", at(x + 32.0f, b2 - 4.0f), s, grunge))
            set(34, grunge ? 0 : 1);
        widgets::textCentered(at(x, b2 + 6.0f), at(x + cw + 8.0f, b2 + 20.0f), "Grunge", 11.0f * s, print);
    }
    knobAt(33, x + 4.0f, b2 + 20.0f);
    x += cw + 14.0f;
    section(at(x, bot), at(x + cw + 8.0f, bot + rowH), "DISTORTION", s);
    placed("dist", 103, x + 4.0f, bot + rowH * 0.5f - ch * 0.5f);

    // DELAY: keys 1 - 3 pick a tap; its time and amount, and the two feedbacks
    x += cw + 14.0f;
    section(at(x, bot), at(x + 56.0f + 2.0f * cw + 6.0f, bot + rowH), "DELAY", s);
    static constexpr int tapTime[3] = {35, 99, 101};
    for (int i = 0; i < 3; ++i) {
        std::snprintf(text, sizeof text, "%d", i + 1);
        const float ky = bot + 66.0f + static_cast<float>(i) * 56.0f;
        widgets::textLeft(at(x + 6.0f, ky - 8.0f), at(x + 18.0f, ky + 8.0f), text, 12.0f * s, print);
        ImGui::PushID(i);
        if (key("tap", at(x + 32.0f, ky), s, delayTap == i))
            delayTap = i;
        ImGui::PopID();
    }
    knobAt(tapTime[delayTap], x + 56.0f, b1);
    knobAt(37, x + 56.0f + cw, b1);
    knobAt(tapTime[delayTap] + 1, x + 56.0f, b2);
    knobAt(38, x + 56.0f + cw, b2);

    // OUTPUT HACK and MASTER VOL
    x += 56.0f + 2.0f * cw + 14.0f;
    section(at(x, bot), at(x + cw + 8.0f, bot + rowH * 0.5f + 8.0f), "OUTPUT HACK", s);
    knobAt(39, x + 4.0f, bot + 22.0f);
    {
        int& vol = masterVolume[static_cast<std::size_t>(unit)];
        std::snprintf(text, sizeof text, "%d", vol);
        knobPart("master", "MASTER VOL", text, 0, 100, at(x + 4.0f, b2), cell, [&] { return vol; },
                 [&](int v) {
                     vol = v;
                     link.sendMain(unit, 2, v);   // main parameter 2, master volume
                 });
    }

    // ================= the keyboard and the wheels =================
    const float kbTop = bot + rowH + 18.0f;
    const float room = origin.y + size.y - at(0.0f, kbTop).y - 10.0f * s;
    const float kbH = std::clamp(room, 60.0f * s, 300.0f * s);
    // the strip over it: KEYS or SEQUENCER, and the sequencer's START/STOP and RESET
    {
        const float sy = at(0.0f, kbTop).y + room - kbH - 30.0f * s;
        const auto keyAt = [&](const char* id, const char* label, float x, bool on) {
            widgets::textLeft(ImVec2(at(x + 54.0f, 0.0f).x, sy - 8.0f * s), ImVec2(at(x + 220.0f, 0.0f).x, sy + 8.0f * s), label, 12.0f * s, print);
            return key(id, ImVec2(at(x + 18.0f, 0.0f).x, sy), s, on);
        };
        if (keyAt("keysview", "Keys", 14.0f, !showSequencer)) showSequencer = false;
        if (keyAt("seqview", "16 x 4 Sequencer", 120.0f, showSequencer)) showSequencer = true;
        if (showSequencer) {
            if (keyAt("seqstart", "Start / Stop", 330.0f, false)) link.sendStartStop(unit);
            if (keyAt("seqreset", "Reset", 480.0f, false)) link.sendReset(unit);
            const bool synced = link.isSynced(unit);
            if (keyAt("seqsync", synced ? "Sync: Core transport" : "Sync: Internal", 600.0f, synced))
                link.setSynced(unit, !synced);
        }
    }
    if (showSequencer)
        drawSequencer(ImVec2(at(14.0f, 0.0f).x, at(0.0f, kbTop).y + room - kbH), ImVec2(1872.0f * s, kbH), s);
    else
        drawKeyboard(ImVec2(at(14.0f, 0.0f).x, at(0.0f, kbTop).y + room - kbH), ImVec2(1872.0f * s, kbH), s);
}

void EvolverView::drawKeyboard(ImVec2 pos, ImVec2 size, float s)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    // the two wheels: pitch springs back to the middle, modulation stays where it is left
    const float wheelW = 44.0f * s, gap = 14.0f * s;
    const auto wheel = [&](const char* id, float x, float& v, bool spring, const char* label) {
        const ImVec2 w0(x, pos.y), w1(x + wheelW, pos.y + size.y - 18.0f * s);
        d->AddRectFilled(w0, w1, IM_COL32(20, 20, 26, 255), 6.0f * s);
        ImGui::SetCursorScreenPos(w0);
        ImGui::InvisibleButton(id, ImVec2(w1.x - w0.x, w1.y - w0.y));
        bool moved = false;
        if (ImGui::IsItemActive()) {
            const float nv = std::clamp(1.0f - (ImGui::GetIO().MousePos.y - w0.y) / (w1.y - w0.y), 0.0f, 1.0f);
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
        widgets::textCentered(ImVec2(w0.x - 10.0f * s, w1.y + 2.0f * s), ImVec2(w1.x + 10.0f * s, w1.y + 16.0f * s), label, 10.0f * s, IM_COL32(242, 244, 255, 255));
        return moved;
    };
    if (wheel("pitch", pos.x, pitchWheel, true, "Pitch")) {
        const int bend = std::clamp(static_cast<int>(pitchWheel * 16383.0f), 0, 16383);
        link.sendShort(unit, 0xE0, bend & 0x7F, bend >> 7);
    }
    if (wheel("modwheel", pos.x + wheelW + gap, modWheel, false, "Mod"))
        link.sendShort(unit, 0xB0, 1, static_cast<int>(modWheel * 127.0f));

    // three octaves and a top C, from C2
    const float kx = pos.x + 2.0f * (wheelW + gap) + gap;
    const float kw = pos.x + size.x - kx;
    constexpr int firstNote = 36, whites = 22;
    const float whiteW = kw / static_cast<float>(whites);
    const float keyH = size.y;
    static constexpr int whiteSteps[7] = {0, 2, 4, 5, 7, 9, 11};
    static constexpr bool blackAfter[7] = {true, true, false, true, true, true, false};
    int pressed = -1;
    ImGui::SetCursorScreenPos(ImVec2(kx, pos.y));
    ImGui::InvisibleButton("keys", ImVec2(kw, keyH));
    if (ImGui::IsItemActive()) {   // which key the finger is on: a black key first, it sits on top
        const ImVec2 m = ImGui::GetIO().MousePos;
        const int w = std::clamp(static_cast<int>((m.x - kx) / whiteW), 0, whites - 1);
        pressed = firstNote + (w / 7) * 12 + whiteSteps[w % 7];
        if (m.y < pos.y + keyH * 0.62f) {
            const float within = (m.x - kx) / whiteW - static_cast<float>(w);
            if (within > 0.68f && blackAfter[w % 7] && w < whites - 1) pressed += 1;
            else if (within < 0.32f && w > 0 && blackAfter[(w - 1) % 7]) pressed -= 1;
        }
    }
    if (pressed != heldKey) {   // a slide from key to key plays legato, as a mono synth wants
        if (pressed >= 0)
            link.sendShort(unit, 0x90, pressed, 100);
        if (heldKey >= 0)
            link.sendShort(unit, 0x80, heldKey, 0);
        heldKey = pressed;
    }
    for (int w = 0; w < whites; ++w) {
        const int note = firstNote + (w / 7) * 12 + whiteSteps[w % 7];
        const ImVec2 a(kx + static_cast<float>(w) * whiteW + 1.0f, pos.y), b(kx + static_cast<float>(w + 1) * whiteW - 1.0f, pos.y + keyH);
        d->AddRectFilled(a, b, note == heldKey ? IM_COL32(200, 210, 240, 255) : IM_COL32(246, 246, 240, 255), 3.0f * s, ImDrawFlags_RoundCornersBottom);
    }
    for (int w = 0; w < whites - 1; ++w) {
        if (!blackAfter[w % 7])
            continue;
        const int note = firstNote + (w / 7) * 12 + whiteSteps[w % 7] + 1;
        const float cx = kx + static_cast<float>(w + 1) * whiteW;
        const ImVec2 a(cx - whiteW * 0.32f, pos.y), b(cx + whiteW * 0.32f, pos.y + keyH * 0.62f);
        d->AddRectFilled(a, b, note == heldKey ? IM_COL32(70, 80, 120, 255) : IM_COL32(16, 16, 18, 255), 2.0f * s, ImDrawFlags_RoundCornersBottom);
    }
}

Parameter* EvolverView::stepParam(int step)
{
    param(0);   // binds everything the first time
    if (step < 0 || step >= EvolverLink::steps)
        return nullptr;
    return boundSteps[static_cast<std::size_t>(unit)][static_cast<std::size_t>(step)];
}

void EvolverView::drawSequencer(ImVec2 pos, ImVec2 size, float s)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    constexpr int rst = 101, rest = 102;   // past 100: the sequence starts over, or (sequence 1) no trigger
    const float labelW = 210.0f * s, gap = 6.0f * s;
    const float rowH = (size.y - 3.0f * gap) / 4.0f;
    const float cellW = (size.x - labelW - gap) / 16.0f;
    const float tabH = 16.0f * s;
    char text[32];
    for (int row = 0; row < 4; ++row) {
        const float y = pos.y + static_cast<float>(row) * (rowH + gap);
        d->AddRectFilled(ImVec2(pos.x, y), ImVec2(pos.x + size.x, y + rowH), boxFill, 6.0f * s);
        // its name and destination (parameters 56 - 59)
        std::snprintf(text, sizeof text, "SEQ %d", row + 1);
        widgets::textLeft(ImVec2(pos.x + 10.0f * s, y + 4.0f * s), ImVec2(pos.x + labelW, y + 22.0f * s), text, 14.0f * s, print);
        ImGui::PushID(3000 + row);
        if (Parameter* dest = param(56 + row)) {
            int to = static_cast<int>(std::lround(dest->value()));
            ImGui::SetCursorScreenPos(ImVec2(pos.x + 8.0f * s, y + 26.0f * s));
            std::snprintf(text, sizeof text, "SEQ %d  ->  DESTINATION", row + 1);
            if (widgets::choice("dest", text, to, 76, [](int i) { return std::string(spec::destinationName(i)); },
                                ImVec2(labelW - 16.0f * s, std::min(34.0f * s, rowH - 30.0f * s)))) {
                dest->set(static_cast<float>(to));
                showParam(unit, 56 + row);
            }
        }
        ImGui::PopID();
        if (row == 0)
            widgets::textLeft(ImVec2(pos.x + 10.0f * s, y + rowH - 18.0f * s), ImVec2(pos.x + labelW, y + rowH - 2.0f * s), "off = rest (seq 1)", 10.0f * s,
                              printDim);
        for (int c = 0; c < 16; ++c) {
            const int step = row * 16 + c;
            Parameter* p = stepParam(step);
            if (!p)
                continue;
            const int v = static_cast<int>(std::lround(p->value()));
            const float x = pos.x + labelW + gap + static_cast<float>(c) * cellW;
            const ImVec2 c0(x + 2.0f * s, y + 4.0f * s), c1(x + cellW - 2.0f * s, y + rowH - 4.0f * s);
            ImGui::PushID(4000 + step);
            // the tab on top: rst, and off on sequence 1, in turn; back to a value from either
            ImGui::SetCursorScreenPos(c0);
            ImGui::InvisibleButton("tab", ImVec2(c1.x - c0.x, tabH));
            if (ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && widgets::isTap()) {
                const int next = v <= 100 ? rst : (v == rst && row == 0 ? rest : 50);
                p->set(static_cast<float>(next));
            }
            const bool special = v > 100;
            d->AddRectFilled(c0, ImVec2(c1.x, c0.y + tabH - 2.0f * s), special ? IM_COL32(255, 160, 60, 255) : IM_COL32(40, 46, 130, 255), 3.0f * s);
            widgets::textCentered(c0, ImVec2(c1.x, c0.y + tabH - 2.0f * s), v == rst ? "RST" : v == rest ? "OFF" : "", 10.0f * s, IM_COL32(20, 20, 30, 255));
            // the bar: drag it up and down, 0 - 100
            const ImVec2 b0(c0.x, c0.y + tabH), b1 = c1;
            ImGui::SetCursorScreenPos(b0);
            ImGui::InvisibleButton("bar", ImVec2(b1.x - b0.x, b1.y - b0.y));
            if (ImGui::IsItemActive()) {
                const float t = std::clamp(1.0f - (ImGui::GetIO().MousePos.y - b0.y) / (b1.y - b0.y), 0.0f, 1.0f);
                p->set(std::round(t * 100.0f));
            }
            d->AddRectFilled(b0, b1, IM_COL32(24, 28, 90, 255), 3.0f * s);
            if (!special) {
                const float top = b1.y - (b1.y - b0.y) * static_cast<float>(v) / 100.0f;
                d->AddRectFilled(ImVec2(b0.x, top), b1, IM_COL32(120, 150, 255, 255), 3.0f * s);
                std::snprintf(text, sizeof text, "%d", v);
                widgets::textCentered(ImVec2(b0.x, b1.y - 16.0f * s), b1, text, 10.0f * s, print);
            }
            if (c % 4 == 0)   // the beats
                d->AddLine(ImVec2(x, y + 4.0f * s), ImVec2(x, y + rowH - 4.0f * s), IM_COL32(150, 160, 240, 120), 1.0f);
            ImGui::PopID();
        }
    }
}
