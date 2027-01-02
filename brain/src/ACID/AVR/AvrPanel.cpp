#include "AvrPanel.hpp"

#include "AUDIO/Engine.hpp"
#include "CELLS/Synths.hpp"
#include "CORE/Parameters.hpp"
#include "MIDI/LiveKeys.hpp"
#include "NOTES/KeyArp.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

/// @file AvrPanel.cpp
/// @brief The AVR drawn, its legs tapped and its keys played (AvrPanel.hpp).

namespace {
using N = widgets::Neon;
constexpr float faceWidth = 2000.0f, faceHeight = 770.0f, keysHeight = 230.0f;
constexpr float left = 18.0f, right = 1982.0f;

float ease(float from, float to, float seconds) { return from + (to - from) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime / seconds)); }

/// The pins the jack is on, as a bit each.
std::uint32_t pinsOf(int jack)
{
    switch (jack) {
    case Avr::pinD3: return 1u << 3;
    case Avr::pinD5: return 1u << 5;
    case Avr::pinD6: return 1u << 6;
    case Avr::pinD8: return 1u << 8;
    case Avr::pinD9: return 1u << 9;
    case Avr::pinD10: return 1u << 10;
    case Avr::pinD11: return 1u << 11;
    case Avr::fine:
    case Avr::stereo9: return 3u << 9;
    case Avr::stereo3: return 1u << 3 | 1u << 11;
    case Avr::ladder: return 255u;
    case Avr::spi: return 1u << 10 | 1u << 11 | 1u << 13;
    case Avr::wire: return 3u << 18;
    default: return jack >= Avr::jacks ? 1u << (jack - Avr::jacks) : 0u;
    }
}
}  // namespace

/// One thing in a group: a knob, or one or two switches over each other.
struct AvrItem { int control; const char* label; int under = -1; const char* underLabel = ""; };
struct AvrGroup { const char* name; ImU32 colour; std::vector<AvrItem> items; };

AvrPanel::AvrPanel(Engine& e, Parameters& ps, int i) : engine(e), params(ps), index(i) {}
Parameter* AvrPanel::p(int control) const { return params.find(synths::owner(synths::avr, index) + "." + Avr::spec(control).key); }
int AvrPanel::sw(int control) const { const Parameter* q = p(control); return q ? q->intValue() : 0; }
float AvrPanel::value(int control) const { const Parameter* q = p(control); return q ? q->value() : Avr::spec(control).def; }
const Avr::View* AvrPanel::view() const { return static_cast<const Avr::View*>(engine.avr(index).extra()); }

std::string AvrPanel::programName(int at) const
{
    if (at < Avr::ownFrom) return at < static_cast<int>(Avr::firmwares().size()) ? Avr::firmwares()[static_cast<std::size_t>(at)].name : "";
    const Avr::View* v = view();
    if (!v || v->list.load(std::memory_order_acquire) == 0) return "";
    const char* const n = v->names[std::min(at - Avr::ownFrom, Avr::ownCount - 1)];
    return std::string(n, std::find(n, n + Avr::View::nameLength, '\0'));
}

void AvrPanel::lights()
{
    auto& synth = engine.avr(index);
    if (static const char* const first = std::getenv("TWONK_AVR_PRESET"); first) {   // a picture for the documentation
        static bool done = false;
        if (!std::exchange(done, true)) choosePreset(std::atoi(first)), choosing = std::getenv("TWONK_AVR_LIST") != nullptr;
    }
    const float out = std::min(1.0f, std::max(synth.state(cell::stMemory + Avr::lLeft), synth.state(cell::stMemory + Avr::lRight)));
    loud = ease(loud, out, out > loud ? 0.02f : 0.15f);
    if (const Avr::View* v = view()) {
        const float cool = std::exp(-ImGui::GetIO().DeltaTime / 0.25f);
        for (std::size_t i = 0; i < ramWas.size(); ++i) {
            const std::uint8_t b = v->ram[i].load(std::memory_order_relaxed);
            warm[i] = b != ramWas[i] ? 1.0f : warm[i] * cool;
            ramWas[i] = b;
        }
    }
}

// --- the chip ----------------------------------------------------------------------------------------------------------
void AvrPanel::leg(int pin, const char* name, float x, float y, float w, float h, bool top)
{
    const Avr::View* v = view();
    const int jack = static_cast<int>(engine.avr(index).state(cell::stMemory + Avr::lJack));
    const bool real = pin >= 0, digital = real && pin < 14, heard = real && (pinsOf(jack) >> pin & 1);
    const std::size_t i = static_cast<std::size_t>(std::max(pin, 0));
    const float bright = real && v ? static_cast<float>(v->bright[i].load(std::memory_order_relaxed)) / 255.0f : 0.0f;
    const int mode = real && v ? v->mode[i].load(std::memory_order_relaxed) : 0;
    const int held = digital ? sw(Avr::pinHolds + pin) : 0;
    const ImU32 hue = !real ? N::dim : heard ? N::yellow : mode == 2 ? N::pink : mode == 1 ? N::orange : N::cyan;
    bool pressed = false;
    if (digital) {
        ImGui::SetCursorScreenPos(ui.at(x - 2, y));
        if (widgets::touch::button(name, ImVec2(ui.across(w + 4), ui.px(h))))
            if (Parameter* q = p(Avr::pinHolds + pin)) q->set(static_cast<float>((held + 1) % 3));
        pressed = widgets::touch::hold().held;
    }
    const float metal = 40.0f, my = top ? y + h - metal : y, ly = top ? y + 14 : y + h - 14;
    ui.fill(x + 6, my, w - 12, metal, IM_COL32(60, 60, 92, 255));
    ui.fill(x + 6, my, w - 12, metal, N::tint(hue, real ? 0.12f + 0.85f * bright : 0.05f));
    ui.frame(x + 6, my, w - 12, metal, N::tint(hue, real ? 0.9f : 0.35f), 2.0f, heard ? 6.0f + 8.0f * loud : bright > 0.5f ? 3.0f : 0.0f);
    ui.write(name, x - 4, ly, w + 8, 2.0f, pressed ? N::white : N::tint(hue, real ? 1.0f : 0.6f));
    if (held > 0) ui.write(held == 1 ? "LOW" : "HIGH", x, my + metal * 0.5f, w, 2.0f, N::white, 0, 3.0f);
}

void AvrPanel::board(float x, float y, float w, float h)
{
    static constexpr struct { int pin; const char* name; } under[14] = {{-1, "RST"}, {0, "D0 RX"}, {1, "D1 TX"}, {2, "D2"}, {3, "D3~"}, {4, "D4"}, {-1, "5V"}, {-1, "GND"}, {-1, "X1"}, {-1, "X2"}, {5, "D5~"}, {6, "D6~"}, {7, "D7"}, {8, "D8"}};
    static constexpr struct { int pin; const char* name; } over[14] = {{19, "A5"}, {18, "A4"}, {17, "A3"}, {16, "A2"}, {15, "A1"}, {14, "A0"}, {-1, "GND"}, {-1, "REF"}, {-1, "5V"}, {13, "D13"}, {12, "D12"}, {11, "D11~"}, {10, "D10~"}, {9, "D9~"}};
    auto& synth = engine.avr(index);
    ui.fill(x, y, w, h, IM_COL32(5, 14, 18, 255));
    for (float gx = x + 20; gx < x + w; gx += 40) for (float gy = y + 20; gy < y + h; gy += 40) ui.fill(gx, gy, 2, 2, N::tint(N::green, 0.16f));   // the board's holes
    const float legW = (w - 40) / 14.0f, legH = 68.0f;
    for (int k = 0; k < 14; ++k) {
        ImGui::PushID(k);
        leg(over[k].pin, over[k].name, x + 20 + legW * static_cast<float>(k) + 4, y + 8, legW - 8, legH, true);
        ImGui::PushID("under");
        leg(under[k].pin, under[k].name, x + 20 + legW * static_cast<float>(k) + 4, y + h - 8 - legH, legW - 8, legH, false);
        ImGui::PopID();
        ImGui::PopID();
    }
    const float bx = x + 12, by = y + 8 + legH, bw = w - 24, bh = h - 16 - 2 * legH;
    ui.fill(bx, by, bw, bh, IM_COL32(16, 14, 30, 255));
    ui.frame(bx, by, bw, bh, N::tint(N::violet, 0.9f), 2.0f, 4.0f);
    ui.dl->AddCircleFilled(ui.at(bx, by + bh * 0.5f), ui.px(16), IM_COL32(5, 14, 18, 255), 20);
    ui.dl->AddCircle(ui.at(bx, by + bh * 0.5f), ui.px(16), N::tint(N::violet, 0.9f), 20, ui.px(2));
    // its lid: what runs, and where it is
    const int wanted = sw(Avr::program), runs = static_cast<int>(synth.state(cell::stMemory + Avr::lProgram));
    const std::string name = programName(wanted);
    const Avr::View* v = view();
    std::string line = wanted < static_cast<int>(Avr::firmwares().size()) ? Avr::firmwares()[static_cast<std::size_t>(wanted)].what : "YOUR PROGRAM";
    const bool dead = runs < 0 && synth.on.load();
    if (dead && wanted >= Avr::ownFrom) {
        const char* const t = v ? v->troubles[std::min(wanted - Avr::ownFrom, Avr::ownCount - 1)] : "";
        line = name.empty() ? "FILE " + std::to_string(wanted - Avr::ownFrom + 1) + " IS NOT IN THE FOLDER" : std::string(t, std::find(t, t + Avr::View::troubleLength, '\0'));
    }
    ui.torn(name.empty() ? "NO PROGRAM" : name, bx + 30, by + 26, bw * 0.5f, 5.0f, dead ? N::red : N::white, 1.0f + 5.0f * loud * loud, -1);
    ui.write(line, bx + 30, by + 54, bw - 320, 2.0f, dead ? N::red : N::tint(N::cyan, 0.9f), -1);
    char say[64];
    const int jack = static_cast<int>(synth.state(cell::stMemory + Avr::lJack));
    std::snprintf(say, sizeof say, "ATMEGA328P  %.2f MHZ", static_cast<double>(synth.state(cell::stMemory + Avr::lMhz)));
    ui.write(say, bx + bw - 330, by + 16, 314, 2.0f, N::tint(N::violet, 1.0f), 1);
    if (v) {
        std::snprintf(say, sizeof say, "%u BYTES PC %04X SP %04X", static_cast<unsigned>(v->bytes.load(std::memory_order_relaxed)), static_cast<unsigned>(v->pc.load(std::memory_order_relaxed)), static_cast<unsigned>(v->stack.load(std::memory_order_relaxed)));
        ui.write(say, bx + bw - 430, by + 35, 414, 2.0f, N::dim, 1);
    }
    std::string from = sw(Avr::out) == Avr::automatic ? "JACK FOUND AT " : "JACK AT ";
    from += jack >= Avr::jacks ? "PIN " + std::to_string(jack - Avr::jacks) : jack > 0 ? Avr::positionName(Avr::out, jack) : "NOTHING YET";
    if (jack <= 0) from = "NO PIN SOUNDS YET";
    ui.write(from, bx + bw - 330, by + 54, 314, 2.0f, N::yellow, 1);
    // the window over the die: 2048 bytes of RAM, 128 a row
    const float wx = bx + 30, wy = by + 68, ww = bw - 46, wh = bh - 78, cw = ww / 128.0f, ch = wh / 16.0f;
    ui.fill(wx, wy, ww, wh, IM_COL32(3, 3, 12, 255));
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 128; ++c) {
            const std::size_t i = static_cast<std::size_t>(r * 128 + c);
            const float b = static_cast<float>(ramWas[i]) / 255.0f, hot = warm[i];
            if (ramWas[i] == 0 && hot < 0.05f) continue;
            ui.fill(wx + cw * static_cast<float>(c), wy + ch * static_cast<float>(r), cw - 0.8f, ch - 0.8f, N::tint(N::mix(N::mix(N::violet, N::cyan, b), N::white, hot * 0.8f), 0.16f + 0.5f * b + 0.34f * hot));
        }
    ui.frame(wx, wy, ww, wh, N::tint(N::cyan, 0.5f));
    ui.frame(x, y, w, h, N::tint(N::green, 0.8f), 2.0f, 4.0f);
}

// --- what comes out -------------------------------------------------------------------------------------------------------
void AvrPanel::tube(float x, float y, float w, float h)
{
    ui.fill(x, y, w, h, IM_COL32(3, 5, 16, 255));
    for (int k = 1; k < 8; ++k) ui.line(x + w * static_cast<float>(k) / 8.0f, y, x + w * static_cast<float>(k) / 8.0f, y + h, N::tint(N::blue, 0.16f), 1.0f);
    for (int k = 1; k < 4; ++k) ui.line(x, y + h * static_cast<float>(k) / 4.0f, x + w, y + h * static_cast<float>(k) / 4.0f, N::tint(N::blue, k == 2 ? 0.4f : 0.16f), 1.0f);
    constexpr int shown = 800;
    if (const Avr::View* v = view()) {
        constexpr std::uint32_t size = Avr::View::size;
        const std::uint32_t end = v->written.load(std::memory_order_acquire);
        const auto at = [&](const auto& side, std::uint32_t k) { return static_cast<float>(side[k % size].load(std::memory_order_relaxed)) / 128.0f; };
        if (end > size) {
            std::uint32_t from = end - shown;   // from where it goes up through its middle, so that a steady wave stands
            for (std::uint32_t k = end - shown; k > end - shown - 900; --k)
                if (at(v->left, k - 1) < 0.0f && at(v->left, k) >= 0.0f) { from = k; break; }
            bool two = false;
            for (std::uint32_t k = 0; k < shown && !two; k += 7) two = std::fabs(at(v->left, from + k) - at(v->right, from + k)) > 0.02f;
            ImVec2 q[shown];
            ui.dl->PushClipRect(ui.at(x, y), ui.at(x + w, y + h), true);
            for (int side = two ? 1 : 0; side >= 0; --side) {
                for (std::uint32_t k = 0; k < shown; ++k)
                    q[k] = ui.at(x + 6 + (w - 12) * static_cast<float>(k) / (shown - 1), y + h * 0.5f - (h * 0.5f - 10) * (side ? at(v->right, from + k) : at(v->left, from + k)));
                ui.path(q, shown, side ? N::tint(N::pink, 0.75f) : N::green, 2.0f, side ? 3.0f : 6.0f);
            }
            ui.dl->PopClipRect();
        }
    }
    ui.write("WHAT COMES OUT", x + 12, y + 14, 300, 2.0f, N::tint(N::green, 0.8f), -1);
    ui.scanlines(x, y, w, h, 0.12f);
    ui.frame(x, y, w, h, N::green, 2.0f, 4.0f);
}

void AvrPanel::monitor(float x, float y, float w, float h)
{
    ui.fill(x, y, w, h, IM_COL32(2, 10, 10, 255));
    constexpr int columns = 50, rows = 7;
    std::array<std::string, rows> lines;
    std::size_t at = 0;
    const Avr::View* v = view();
    const std::uint32_t end = v ? v->said.load(std::memory_order_acquire) : 0;
    for (std::uint32_t k = end > Avr::View::talk ? end - Avr::View::talk : 0; k < end; ++k) {
        const char c = v->text[k % Avr::View::talk].load(std::memory_order_relaxed);
        if (c == '\r') continue;
        if (c == '\n' || lines[at].size() >= columns) {
            if (at + 1 == rows) std::rotate(lines.begin(), lines.begin() + 1, lines.end()), lines[at].clear();
            else ++at;
            if (c == '\n') continue;
        }
        lines[at] += c >= 32 && c < 127 ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : '.';
    }
    ui.write("ITS SERIAL PORT", x + 12, y + 14, 300, 2.0f, N::tint(N::cyan, 0.8f), -1);
    if (end == 0) ui.write("NOTHING SAID YET", x, y + h * 0.5f + 6, w, 2.0f, N::tint(N::dim, 0.7f));
    const float lineH = (h - 30) / rows;
    for (std::size_t k = 0; k < rows; ++k) ui.write(lines[k], x + 12, y + 32 + lineH * static_cast<float>(k), w - 24, 2.0f, N::green, -1);
    ui.scanlines(x, y, w, h, 0.12f);
    ui.frame(x, y, w, h, N::cyan, 2.0f, 4.0f);
}

// --- the programs ------------------------------------------------------------------------------------------------------------
void AvrPanel::shelf(float x, float y, float w, float h)
{
    ui.fill(x, y, w, h, IM_COL32(6, 6, 18, 255));
    ui.frame(x, y, w, h, N::pink, 2.0f, 6.0f);
    const int now = sw(Avr::program), count = static_cast<int>(Avr::firmwares().size());
    const auto take = [this](int k) { if (Parameter* q = p(Avr::program)) q->set(static_cast<float>(k)); choosing = false; };
    ui.write("THE PROGRAMS IT COMES WITH", x + 20, y + 22, w * 0.5f, 2.5f, N::cyan, -1);
    if (ui.button("close", "CLOSE", x + w - 190, y + 10, 174, 40, N::red, false, 3.0f)) choosing = false;
    constexpr int across = 3;
    const float cw = (w - 32 - 10 * (across - 1)) / across, ch = 68;
    for (int k = 0; k < count; ++k) {
        const float cx = x + 16 + (cw + 10) * static_cast<float>(k % across), cy = y + 58 + (ch + 8) * static_cast<float>(k / across);
        ImGui::PushID(k);
        if (ui.button("fw", "", cx, cy, cw, ch, N::cyan, k == now)) take(k);
        ImGui::PopID();
        ui.write(Avr::firmwares()[static_cast<std::size_t>(k)].name, cx + 14, cy + 24, cw - 28, 3.0f, N::white, -1);
        ui.write(Avr::firmwares()[static_cast<std::size_t>(k)].what, cx + 14, cy + 50, cw - 28, 2.0f, N::tint(N::cyan, 0.85f), -1);
    }
    const float oy = y + 58 + (ch + 8) * static_cast<float>((count + across - 1) / across) + 14;
    ui.write("YOURS: .HEX FILES FOR AN UNO OR A NANO, IN THE FOLDER AVR OF THE BRAIN'S SHARE", x + 20, oy + 8, w - 40, 2.5f, N::yellow, -1);
    const Avr::View* v = view();
    constexpr int wide = 8;
    const float ow = (w - 32 - 8 * (wide - 1)) / wide, oh = std::min(52.0f, (y + h - oy - 34) / 6.0f - 7);
    bool any = false;
    for (int k = 0; k < Avr::ownCount; ++k) {
        const std::string name = programName(Avr::ownFrom + k);
        if (name.empty()) continue;
        any = true;
        const bool broken = v && v->troubles[k][0] != 0;
        const float cx = x + 16 + (ow + 8) * static_cast<float>(k % wide), cy = oy + 26 + (oh + 7) * static_cast<float>(k / wide);
        ImGui::PushID(100 + k);
        if (ui.button("own", name, cx, cy, ow, oh, broken ? N::red : N::yellow, Avr::ownFrom + k == now, 2.0f)) take(Avr::ownFrom + k);
        ImGui::PopID();
    }
    if (!any) ui.write("NONE THERE YET", x, oy + 90, w, 3.0f, N::tint(N::dim, 0.8f));
}

// --- the knobs ---------------------------------------------------------------------------------------------------------------
void AvrPanel::dial(int control, const char* label, float x, float y, float r, ImU32 colour, float room)
{
    Parameter* q = p(control);
    if (!q) return;
    float v = q->value();
    ImGui::PushID(control);
    if (ui.knob("k", label, Avr::valueText(control, v), x, y, r, colour, v, q->defaultValue(), room)) q->set(v);
    ImGui::PopID();
}

void AvrPanel::pick(int control, const char* label, float x, float y, float w, float h, ImU32 colour)
{
    Parameter* q = p(control);
    if (!q) return;
    const int n = std::max(2, Avr::spec(control).positions), v = std::clamp(q->intValue(), 0, n - 1);
    ui.write(label, x - 2, y - 11, w + 4, 2.0f, N::tint(N::white, 0.85f));
    ImGui::PushID(control);
    const std::string word = Avr::positionName(control, v);
    if (n <= 3) {
        if (ui.button("p", word, x, y, w, h, colour, n == 2 && v == 1, 2.0f)) q->set(static_cast<float>((v + 1) % n));
    } else if (const int by = ui.stepper("p", word, x, y, w, h, colour, 2.0f)) q->set(static_cast<float>(std::clamp(v + by, 0, n - 1)));
    ImGui::PopID();
}

void AvrPanel::row(float y, const std::vector<AvrGroup>& groups)
{
    constexpr float h = 152.0f, gap = 8.0f, pad = 8.0f;
    const auto wants = [](const AvrItem& i) { return Avr::spec(i.control).positions == 0 ? 92.0f : Avr::spec(i.control).positions <= 3 && (i.under < 0 || Avr::spec(i.under).positions <= 3) ? 108.0f : 132.0f; };
    float units = 0.0f;
    for (const AvrGroup& g : groups)
        for (const AvrItem& i : g.items) units += wants(i);
    const float scale = (right - left - gap * static_cast<float>(groups.size() - 1) - 2 * pad * static_cast<float>(groups.size())) / units;
    float x = left;
    for (const AvrGroup& g : groups) {
        float w = 2 * pad;
        for (const AvrItem& i : g.items) w += wants(i) * scale;
        ui.group(g.name, x, y, w, h, g.colour);
        float at = x + pad;
        for (const AvrItem& i : g.items) {
            const float iw = wants(i) * scale;
            if (Avr::spec(i.control).positions == 0) dial(i.control, i.label, at + iw * 0.5f, y + 84, 29, g.colour, iw - 2);
            else {
                pick(i.control, i.label, at + 4, y + (i.under < 0 ? 66.0f : 42.0f), iw - 8, 36, g.colour);
                if (i.under >= 0) pick(i.under, i.underLabel, at + 4, y + 106, iw - 8, 36, g.colour);
            }
            at += iw;
        }
        x += w + gap;
    }
}

void AvrPanel::knobs()
{
    using A = Avr;
    const int which = sw(A::program), pitch = sw(A::pitchTo) - 1, touch = sw(A::touchTo) - 1;
    static constexpr const char* plain[8] = {"A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7"};
    AvrGroup pots{"THE KNOBS ON A0 TO A7, AS THE PROGRAM USES THEM", N::yellow, {}};
    for (int k = 0; k < 8; ++k) {
        const std::size_t i = static_cast<std::size_t>(k);
        const char* name = plain[i];
        if (which < static_cast<int>(A::firmwares().size())) name = A::firmwares()[static_cast<std::size_t>(which)].knobs[i] ? A::firmwares()[static_cast<std::size_t>(which)].knobs[i] : "-";
        pots.items.push_back({A::pots + k, k == pitch ? "(PITCH)" : k == touch ? "(VELOCITY)" : name});
    }
    row(456, {pots, {"CRYSTAL", N::violet, {{A::mhz, "MHZ", A::warpKeys, "KEYS WARP"}, {A::warp, "WARP"}}}, {"JACK", N::green, {{A::out, "OUTPUT"}, {A::rc, "RC"}, {A::drive, "DRIVE"}}}});
    static const std::vector<AvrGroup> under = {
        {"WIRES FROM THE KEYS", N::cyan, {{A::serial, "MIDI TO D0", A::octave, "OCTAVE"}, {A::gateTo, "GATE TO", A::gateIs, "WHILE HELD"}, {A::pitchTo, "PITCH TO", A::touchTo, "VELOCITY TO"}, {A::glide, "GLIDE"}}},
        {"CLOCK", N::blue, {{A::clockTo, "TO PIN", A::clockEvery, "EVERY"}}},
        {"FILTER", N::orange, {{A::filter, "KIND"}, {A::cutoff, "CUTOFF"}, {A::res, "RESO"}, {A::envTo, "ENV"}, {A::envDecay, "DECAY"}}},
        {"VCA", N::green, {{A::keysAs, "GATE", A::restart, "RESET ON"}, {A::attack, "ATTACK"}, {A::release, "RELEASE"}}},
        {"BEND", N::red, {{A::flips, "FLIPS"}}},
    };
    row(614, under);
}

// --- the sounds ------------------------------------------------------------------------------------------------------
void AvrPanel::choosePreset(int k)
{
    const auto& list = Avr::presets();
    preset = (k + static_cast<int>(list.size())) % static_cast<int>(list.size());
    for (int c = 0; c < Avr::volume; ++c) {
        float v = Avr::spec(c).def;
        for (const auto& [control, to] : list[static_cast<std::size_t>(preset)].values)
            if (control == c) v = to;
        if (Parameter* q = p(c); q && q->value() != v) q->set(v);
    }
}

void AvrPanel::presetBar(float x, float y, float w, float h)
{
    // the one its knobs are at, else the one it started from
    const auto& list = Avr::presets();
    std::array<float, Avr::volume> at{};
    for (int c = 0; c < Avr::volume; ++c) at[static_cast<std::size_t>(c)] = value(c);
    const auto is = [&](const Avr::Preset& one) {
        for (int c = Avr::volume - 1; c >= 0; --c) {
            float v = Avr::spec(c).def;
            for (const auto& [control, to] : one.values)
                if (control == c) v = to;
            if (std::fabs(at[static_cast<std::size_t>(c)] - v) > 0.004f) return false;
        }
        return true;
    };
    bool own = !is(list[static_cast<std::size_t>(preset)]);
    if (own)
        for (std::size_t k = 0; k < list.size(); ++k)
            if (is(list[k])) preset = static_cast<int>(k), own = false;
    if (ui.button("prev", "<", x, y, h, h, N::cyan, false, 5.0f)) choosePreset(preset - 1);
    if (ui.button("next", ">", x + w - h, y, h, h, N::cyan, false, 5.0f)) choosePreset(preset + 1);
    ImGui::SetCursorScreenPos(ui.at(x + h + 6, y));
    if (widgets::touch::button("name", ImVec2(ui.across(w - 2 * h - 12), ui.px(h)))) choosePreset(preset);   // its name: as it was
    ui.box(x + h + 6, y, w - 2 * h - 12, h, N::pink, widgets::touch::hold().held);
    ui.torn(list[static_cast<std::size_t>(preset)].name, x + h + 16, y + h * 0.38f, w - 2 * h - 32, 3.0f, N::white, 1.5f + 4.0f * loud * loud, 0);
    char under[48];
    std::snprintf(under, sizeof under, own ? "%d / %d  CHANGED: TAP TO PUT IT BACK" : "%d / %d", preset + 1, static_cast<int>(list.size()));
    ui.write(under, x + h + 16, y + h - 11, w - 2 * h - 32, 2.0f, own ? N::yellow : N::dim);
}

void AvrPanel::head()
{
    const float time = static_cast<float>(std::fmod(ImGui::GetTime(), 3600.0));
    ui.torn("AVR", left + 4, 34, 200, 7.0f, N::white, 2.5f + 6.0f * loud * loud, -1);
    ui.write("AN ARDUINO THAT PLAYS", left + 4, 66, 300, 2.0f, N::orange, -1);
    presetBar(330, 12, 640, 60);
    // the program: its name opens the shelf
    const int now = sw(Avr::program), count = static_cast<int>(Avr::firmwares().size());
    const auto there = [&](int k) { return k < count || (k >= Avr::ownFrom && !programName(k).empty()); };
    const auto go = [&](int by) {
        int k = now;
        for (int n = 0; n < Avr::ownFrom + Avr::ownCount; ++n)
            if (k = (k + by + Avr::ownFrom + Avr::ownCount) % (Avr::ownFrom + Avr::ownCount); there(k)) break;
        if (Parameter* q = p(Avr::program)) q->set(static_cast<float>(k));
    };
    if (ui.button("pprev", "<", 990, 12, 56, 60, N::yellow, false, 5.0f)) go(-1);
    if (ui.button("pnext", ">", 1402, 12, 56, 60, N::yellow, false, 5.0f)) go(1);
    const std::string name = programName(now);
    if (ui.button("plist", "", 1052, 12, 344, 60, N::yellow, choosing)) choosing = !choosing;
    ui.write(name.empty() ? "FILE " + std::to_string(now - Avr::ownFrom + 1) : name, 1062, 34, 324, 3.0f, N::white);
    ui.write("PROGRAM: TAP FOR ALL", 1062, 59, 324, 2.0f, N::yellow);
    // the button every board has
    const float bites = engine.avr(index).state(cell::stMemory + Avr::lResets);
    if (ui.button("reset", "RESET", 1476, 12, 130, 60, N::red, false, 3.0f))
        if (Parameter* q = p(Avr::resetButton)) q->set(q->value() > 0.5f ? 0.0f : 1.0f);
    if (bites > 0.5f && std::fmod(time, 1.0f) < 0.5f) ui.write("WATCHDOG", 1476, 64, 130, 2.0f, N::yellow);
    constexpr int lamps = 14;
    for (int k = 0; k < lamps; ++k) ui.fill(1630 + 15.0f * static_cast<float>(k), 30, 11, 30, N::tint(k > 11 ? N::red : k > 8 ? N::yellow : N::green, loud > static_cast<float>(k) / lamps ? 0.95f : 0.13f));
    dial(Avr::volume, "", 1890, 40, 22, N::orange, 1);
    ui.write("VOL", 1924, 30, 70, 2.0f, N::tint(N::white, 0.85f), -1);
    ui.write(Avr::valueText(Avr::volume, value(Avr::volume)), 1924, 52, 70, 2.0f, N::orange, -1);
}

// --- the face --------------------------------------------------------------------------------------------------------
void AvrPanel::face(float height, bool keysShown)
{
    lights();
    ui.fill(0, 0, faceWidth, keysShown ? height : faceHeight, N::night);
    ui.frame(4, 4, faceWidth - 8, (keysShown ? height : faceHeight) - 8, N::tint(N::green, 0.6f));
    head();
    if (choosing) shelf(left, 84, right - left, faceHeight - 96);
    else {
        board(left, 84, 1290, 360);
        tube(left + 1300, 84, right - left - 1300, 184);
        monitor(left + 1300, 278, right - left - 1300, 166);
        knobs();
    }
    if (keysShown) keyboard(8, faceHeight + 4, faceWidth - 16, keysHeight - 10);
}

void AvrPanel::keyboard(float x, float y, float w, float h)
{
    View::LiveTarget me;
    me.kind = View::LiveTarget::instrument;
    me.target = Seq1601::synthTarget(synths::avr, index);
    KeyArp& arp = KeyArp::of(me.target);
    std::bitset<128> lit = live::playing(me) ? live::heldNotes() : std::bitset<128>();
    widgets::arpKeyboard("keys", ui.at(x, y), ImVec2(ui.across(w), ui.px(h)), keys, lit, arp);
    auto& synth = engine.avr(index);
    const int down = arp.takes() ? -1 : keys.pointer;   // the arp plays the keys
    if (down == heldKey) return;
    if (down >= 0) synth.noteOn(down, 100);   // the new key first: a slide keeps the gate
    if (heldKey >= 0) synth.noteOff(heldKey);
    heldKey = down;
}

void AvrPanel::draw(ImVec2 pos, ImVec2 size, bool seq)
{
    ImGui::PushID("avr");
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), N::night);
    if (!seq) {
        ui.fit(pos, size, faceWidth, faceHeight + keysHeight);
        face(faceHeight + keysHeight, true);
    } else {
        if (heldKey >= 0) engine.avr(index).noteOff(std::exchange(heldKey, -1));
        constexpr float seqWidth = NeonSteps<Avr>::width, seqHeight = NeonSteps<Avr>::height;
        const float gap = 6.0f, under = std::min(size.x * seqHeight / seqWidth, size.y * 0.42f), above = size.y - under - gap;
        const float whole = std::max(faceWidth, size.x / (above / faceHeight));
        ui.fit(pos, ImVec2(size.x, above), whole, faceHeight);
        ui.stretch(0, whole / faceWidth);
        face(faceHeight, false);
        lower.draw(engine.avr(index), params, synths::owner(synths::avr, index), ImVec2(pos.x, pos.y + size.y - under), ImVec2(size.x, under), N::green);
    }
    ImGui::PopID();
}
