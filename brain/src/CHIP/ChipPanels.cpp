#include "ChipView.hpp"

#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

/// @file ChipPanels.cpp
/// @brief The CHIP page's panels: the kit they are all drawn with, and the FM chips', the consoles' and the talking ones'
///        (ChipView.hpp).

using N = widgets::Neon;

namespace {
constexpr float W = 2000.0f;
bool isSwitch(const chip::ParamSpec& s) { return s.names && s.min == 0 && s.max == 1 && std::strcmp(s.names[0], "OFF") == 0; }
bool same(const char* a, const char* b) { return std::strcmp(a, b) == 0; }

/// @brief An envelope as a line: attack, first decay to the sustain, second decay, release; each 0 (at once) .. 1 (slow).
void envelope(const N& ui, float x, float y, float w, float h, ImU32 c, float attack, float decay, float sustain, float fall, float release, float height)
{
    ui.fill(x, y, w, h, IM_COL32(8, 6, 24, 255));
    for (int k = 1; k < 4; ++k) ui.line(x, y + h * static_cast<float>(k) / 4.0f, x + w, y + h * static_cast<float>(k) / 4.0f, N::tint(c, 0.12f), 1.0f);
    const float room = w - 12.0f, base = y + h - 5.0f, up = (h - 12.0f) * height;
    const float t1 = 0.02f + 0.22f * attack, t2 = t1 + 0.02f + 0.24f * decay, t3 = 0.74f, t4 = t3 + 0.02f + 0.24f * release;
    const float end = std::max(0.0f, sustain * (1.0f - fall));
    const auto at = [&](float t, float v) { return ui.at(x + 6.0f + room * t, base - up * v); };
    const ImVec2 p[5] = {at(0.0f, 0.0f), at(t1, 1.0f), at(t2, sustain), at(t3, end), at(t4, 0.0f)};
    for (int k = 0; k < 4; ++k) {   // the light under it
        const ImVec2 q[4] = {p[k], p[k + 1], ImVec2(p[k + 1].x, ui.at(0, base).y), ImVec2(p[k].x, ui.at(0, base).y)};
        ui.dl->AddConvexPolyFilled(q, 4, N::tint(c, 0.16f));
    }
    ui.path(p, 5, c, 2.5f, 6.0f);
    ui.line(x + 6.0f + room * t3, y + 3, x + 6.0f + room * t3, y + h - 3, N::tint(N::white, 0.18f), 1.0f);   // let go here
    ui.frame(x, y, w, h, N::tint(c, 0.4f), 1.0f);
}

/// @brief One round and a half of a wave, by the names the chips give them.
void wave(const N& ui, float x, float y, float w, float h, ImU32 c, const char* name, int number)
{
    const auto value = [&](float t) {
        const float s = std::sin(6.2831853f * t), s2 = std::sin(12.566371f * t);
        const std::string n = name;
        if (n == "HALF") return std::max(0.0f, s);
        if (n == "ABS") return std::fabs(s);
        if (n == "PULSE") return t < 0.25f || (t >= 0.5f && t < 0.75f) ? std::fabs(s) : 0.0f;
        if (n == "SINE 2X") return t < 0.5f ? s2 : 0.0f;
        if (n == "ABS 2X") return t < 0.5f ? std::fabs(s2) : 0.0f;
        if (n == "SQUARE") return t < 0.5f ? 1.0f : -1.0f;
        if (n == "D.SAW") return t < 0.5f ? std::exp2(-14.0f * t) : -std::exp2(-14.0f * (1.0f - t));
        if (n == "SINE" || number == 0) return s;
        switch (number) {   // the OPZ's
        case 1: return std::copysign(s * s, s);
        case 2: return t < 0.5f ? s : 0.0f;
        case 3: return t < 0.5f ? s * s : 0.0f;
        case 4: return t < 0.5f ? s2 : 0.0f;
        case 5: return t < 0.5f ? std::copysign(s2 * s2, s2) : 0.0f;
        case 6: return t < 0.5f ? std::fabs(s2) : 0.0f;
        case 7: return t < 0.5f ? s2 * s2 : 0.0f;
        default: return s;
        }
    };
    ui.fill(x, y, w, h, IM_COL32(8, 6, 24, 255));
    ui.line(x, y + h * 0.5f, x + w, y + h * 0.5f, N::tint(c, 0.2f), 1.0f);
    ImVec2 p[64];
    for (int k = 0; k < 64; ++k) {
        const float u = static_cast<float>(k) / 63.0f;
        p[k] = ui.at(x + 4.0f + (w - 8.0f) * u, y + h * 0.5f - value(std::fmod(u * 1.5f, 1.0f)) * h * 0.4f);
    }
    ui.path(p, 64, c, 2.0f, 4.0f);
    ui.frame(x, y, w, h, N::tint(c, 0.4f), 1.0f);
}

/// @brief How a four operator chip's algorithms join them: where each is drawn, and which modulates which.
struct Algorithm {
    float place[4][2];   ///< 0..3 across, 0..2 down
    int lines[4][2];     ///< from, to; 0 none
    int carriers;        ///< a bit each
};
constexpr Algorithm algorithms[8] = {
    {{{0, 1}, {1, 1}, {2, 1}, {3, 1}}, {{1, 2}, {2, 3}, {3, 4}, {0, 0}}, 8},
    {{{0.5f, 0}, {0.5f, 2}, {1.75f, 1}, {3, 1}}, {{1, 3}, {2, 3}, {3, 4}, {0, 0}}, 8},
    {{{1.75f, 0}, {0.5f, 2}, {1.75f, 2}, {3, 1}}, {{2, 3}, {3, 4}, {1, 4}, {0, 0}}, 8},
    {{{0.5f, 0}, {1.75f, 0}, {1.75f, 2}, {3, 1}}, {{1, 2}, {2, 4}, {3, 4}, {0, 0}}, 8},
    {{{0.7f, 0.2f}, {2.3f, 0.2f}, {0.7f, 1.8f}, {2.3f, 1.8f}}, {{1, 2}, {3, 4}, {0, 0}, {0, 0}}, 10},
    {{{0.7f, 1}, {2.3f, 0}, {2.3f, 1}, {2.3f, 2}}, {{1, 2}, {1, 3}, {1, 4}, {0, 0}}, 14},
    {{{0.7f, 0}, {2.3f, 0}, {2.3f, 1}, {2.3f, 2}}, {{1, 2}, {0, 0}, {0, 0}, {0, 0}}, 14},
    {{{0, 1}, {1, 1}, {2, 1}, {3, 1}}, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}, 15}};
}  // namespace

int ChipView::find(const char* key) const
{
    const std::vector<chip::ParamSpec>& specs = chip::params(engine.chips().type(slot));
    for (std::size_t k = 0; k < specs.size(); ++k)
        if (same(specs[k].key, key)) return static_cast<int>(k);
    return -1;
}

void ChipView::cell(int k, float x, float y, float w, float h, ImU32 c, const char* name)
{
    const chip::Type type = engine.chips().type(slot);
    const std::vector<chip::ParamSpec>& specs = chip::params(type);
    if (k < 0 || k >= static_cast<int>(specs.size())) return;
    const chip::ParamSpec& spec = specs[static_cast<std::size_t>(k)];
    if (!name) name = !std::strcmp(spec.label, "PULSE WIDTH") ? "WIDTH" : !std::strcmp(spec.label, "DETUNE +/-") ? "UP/DOWN" : spec.label;   // in the size of the others
    const int value = std::clamp(knob(k), spec.min, spec.max);
    ImGui::PushID(1000 + k);
    if (isSwitch(spec)) {
        const float tall = std::min(h - 10.0f, 46.0f);
        if (ui.button("s", name, x + 4, y + (h - tall) * 0.5f, w - 8, tall, c, value != 0, 2.5f)) setKnob(k, value ? 0 : 1);
    } else if (spec.names) {   // a tap at the ends steps; in the middle too, or shows them all when they are many
        const float tall = std::min(h - 24.0f, 40.0f), top = y + (h - tall) * 0.5f + 7.0f;
        const bool many = spec.max - spec.min >= 5;
        ui.write(name, x + 2, top - 11, w - 4, 2.0f, N::tint(c, 0.95f));
        const int by = ui.stepper("n", spec.names[value - spec.min], x + 4, top, w - 8, tall, c, 2.5f);
        const float mx = ui.under(ImGui::GetIO().MousePos).x;
        if (by && many && mx > x + w * 0.3f && mx < x + w * 0.7f) picking = k;
        else if (by) setKnob(k, spec.min + (value - spec.min + by + spec.max - spec.min + 1) % (spec.max - spec.min + 1));
    } else {
        const float span = static_cast<float>(std::max(1, spec.max - spec.min)), r = std::clamp(std::min((h - 38.0f) / 2.5f, w / 2.9f), 8.0f, 44.0f);
        const std::vector<std::vector<int>>& list = chiplook::presets(type);
        const int start = list.empty() ? spec.def : list[static_cast<std::size_t>(std::clamp(preset[static_cast<std::size_t>(slot)], 0, static_cast<int>(list.size()) - 1))][static_cast<std::size_t>(k)];
        // the dial goes on from where the finger is; the chip gets whole numbers
        float& hand = *ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("hand"), -1.0f);   // -1: none on it
        const float is = static_cast<float>(value - spec.min) / span;
        float v = hand >= 0.0f && std::fabs(hand - is) * span <= 1.01f ? hand : is;
        if (ui.knob("k", name, std::to_string(value), x + w * 0.5f, y + h * 0.5f + 2.0f, r, c, v, static_cast<float>(start - spec.min) / span, w)) {
            hand = v;
            const int next = spec.min + static_cast<int>(std::lround(v * span));
            if (next != value) setKnob(k, next);
        } else if (!widgets::touch::hold().held) {
            hand = -1.0f;
        }
    }
    ImGui::PopID();
}

void ChipView::cells(const std::vector<int>& ks, float x, float y, float w, float h, ImU32 c, float least)
{
    if (ks.empty()) return;
    // as few rows as leave each its width; then the rest of the height is theirs
    const int count = static_cast<int>(ks.size()), most = std::max(1, static_cast<int>(w / least)), rows = (count + most - 1) / most, across = (count + rows - 1) / rows;
    const float cw = w / static_cast<float>(across), ch = std::min(h / static_cast<float>(rows), 170.0f), y0 = y + (h - ch * static_cast<float>(rows)) * 0.5f;
    for (int i = 0; i < count; ++i) cell(ks[static_cast<std::size_t>(i)], x + static_cast<float>(i % across) * cw, y0 + static_cast<float>(i / across) * ch, cw, ch, c);
}

void ChipView::drawNames(float top, float tall)
{
    const std::vector<chip::ParamSpec>& specs = chip::params(engine.chips().type(slot));
    const ImU32 c = chiplook::hue(engine.chips().type(slot));
    if (picking >= static_cast<int>(specs.size()) || !specs[static_cast<std::size_t>(picking)].names) { picking = -1; return; }
    const chip::ParamSpec& spec = specs[static_cast<std::size_t>(picking)];
    if (ui.button("done", std::string("< ") + spec.label, 12, top, 420, 44, c, true, 3.0f)) { picking = -1; return; }
    const int count = spec.max - spec.min + 1, across = count > 48 ? 8 : count > 16 ? 6 : 4, rows = std::max(4, (count + across - 1) / across);
    const float gap = 6.0f, y0 = top + 54.0f, w = (W - 24.0f + gap) / static_cast<float>(across) - gap, h = std::min(80.0f, (tall - y0 - 6.0f) / static_cast<float>(rows) - gap);
    for (int i = 0; i < count; ++i) {
        ImGui::PushID(i);
        if (ui.button("n", spec.names[i], 12 + static_cast<float>(i % across) * (w + gap), y0 + static_cast<float>(i / across) * (h + gap), w, h, c, knob(picking) == spec.min + i, 3.0f)) setKnob(picking, spec.min + i);
        ImGui::PopID();
    }
}

void ChipView::drawDie(float x, float y, float w, float h, ImU32 c)
{
    // legs along both sides: as many as it has voices are lit by them, the rest flicker with its sound
    const chip::Chip* const machine = engine.chips().chip(slot);
    const int voices = machine ? machine->voices() : 1, on = engine.chips().sounding(slot);
    constexpr int legs = 10;
    const float t = static_cast<float>(ImGui::GetTime());
    const float step = w / static_cast<float>(legs), leg = std::min(18.0f, h * 0.14f);
    for (int side = 0; side < 2; ++side)
        for (int k = 0; k < legs; ++k) {
            const int n = side * legs + k;
            const bool lit = n < voices ? n < on : on > 0 && N::share(n * 31 + static_cast<int>(t * 14.0f)) > 0.72f;
            const float lx = x + (static_cast<float>(k) + 0.3f) * step, ly = side ? y + h - leg : y;
            ui.fill(lx, ly, step * 0.4f, leg, lit ? N::mix(c, N::white, 0.4f) : N::tint(N::dim, 0.35f));
            if (lit) ui.frame(lx, ly, step * 0.4f, leg, c, 1.0f, 8.0f);
        }
    ui.fill(x, y + leg, w, h - 2.0f * leg, IM_COL32(16, 14, 40, 255));
    ui.frame(x, y + leg, w, h - 2.0f * leg, c, 2.0f, on ? 10.0f : 4.0f);
    ui.dl->AddCircleFilled(ui.at(x + 12, y + h * 0.5f), ui.px(6.0f), IM_COL32(7, 7, 20, 255));
    std::string name = chip::typeName(engine.chips().type(slot));
    if (const std::size_t more = name.find(" ("); more != std::string::npos) name = name.substr(more + 2, name.size() - more - 3);
    ui.torn(name, x + 26, y + h * 0.5f, w - 40, 4.0f, N::white, on ? 1.0f + 4.0f * N::share(static_cast<int>(t * 15.0f)) : 1.5f, 0);
}

void ChipView::drawFm(float top, float tall)
{
    const chip::Type type = engine.chips().type(slot);
    const std::vector<chip::ParamSpec>& specs = chip::params(type);
    const ImU32 c = chiplook::hue(type);
    const bool four = type == chip::Type::opm || type == chip::Type::opn2 || type == chip::Type::opz || type == chip::Type::opq;
    const auto of = [&](std::initializer_list<const char*> groups) {
        std::vector<int> out;
        for (int k = 0; k < static_cast<int>(specs.size()); ++k)
            for (const char* g : groups)
                if (same(specs[static_cast<std::size_t>(k)].group, g)) out.push_back(k);
        return out;
    };
    const float foot = tall - 8.0f, left = 470.0f;
    // --- the left: how they are joined, and what is for all of them
    const int alg = four ? std::clamp(knob(find("alg")), 0, 7) : 0, feedback = knob(find("fb"));
    const bool ownVoice = type != chip::Type::opll || knob(0) == 0;   // the OPLL's operators are its CUSTOM instrument's
    std::vector<int> voice = of({"VOICE", "CUSTOM"}), lfo = of({"LFO"});
    const float voiceH = lfo.empty() ? foot - top : (foot - top) * 0.58f;
    ui.group("VOICE", 8, top, left - 16, voiceH, c);
    const float pictureH = std::min(170.0f, (voiceH - 24.0f) * 0.52f);
    {
        const float x0 = 20, y0 = top + 26, w = left - 40, h = pictureH - 6, bw = 60, bh = std::min(34.0f, h * 0.26f);
        ui.fill(x0, y0, w, h, IM_COL32(8, 6, 24, 255));
        const Algorithm two = {{{0.6f, 1}, {2.4f, 1}, {0, 0}, {0, 0}}, {{1, 2}, {0, 0}, {0, 0}, {0, 0}}, 2};
        const Algorithm apart = {{{1.5f, 0.2f}, {1.5f, 1.8f}, {0, 0}, {0, 0}}, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}, 3};
        const Algorithm& a = four ? algorithms[alg] : type == chip::Type::opl3 && knob(find("con")) ? apart : two;
        const auto place = [&](int o) { return ImVec2(x0 + 44 + (w - 88 - bw - 26) * a.place[o][0] / 3.0f, y0 + 8 + (h - 16 - bh) * a.place[o][1] / 2.0f); };
        for (const auto& l : a.lines) {
            if (!l[0]) continue;
            const ImVec2 p = place(l[0] - 1), q = place(l[1] - 1);
            const ImVec2 pts[4] = {ui.at(p.x + bw, p.y + bh * 0.5f), ui.at((p.x + bw + q.x) * 0.5f, p.y + bh * 0.5f), ui.at((p.x + bw + q.x) * 0.5f, q.y + bh * 0.5f), ui.at(q.x, q.y + bh * 0.5f)};
            ui.path(pts, 4, N::cyan, 2.5f, 5.0f);
        }
        for (int o = 0; o < (four ? 4 : 2); ++o) {
            const ImVec2 p = place(o);
            const bool carrier = a.carriers >> o & 1;
            const ImU32 mine = carrier ? N::pink : N::cyan;
            if (carrier) ui.line(p.x + bw, p.y + bh * 0.5f, std::min(p.x + bw + 24, x0 + w - 4), p.y + bh * 0.5f, N::pink, 2.5f, 6.0f);   // out, to be heard
            ui.box(p.x, p.y, bw, bh, mine, engine.chips().sounding(slot) > 0);
            ui.write(four ? std::to_string(o + 1) : o ? "CAR" : "MOD", p.x, p.y + bh * 0.5f, bw, four ? 4.0f : 2.5f, N::white);
            if (o == 0 && feedback > 0) {   // round into itself
                const ImVec2 r[4] = {ui.at(p.x + bw * 0.8f, p.y), ui.at(p.x + bw * 0.8f, p.y - 7), ui.at(p.x + bw * 0.2f, p.y - 7), ui.at(p.x + bw * 0.2f, p.y)};
                ui.path(r, 4, N::tint(N::yellow, 0.35f + 0.65f * static_cast<float>(feedback) / 7.0f), 2.0f, static_cast<float>(feedback));
            }
        }
        ui.frame(x0, y0, w, h, N::tint(c, 0.4f), 1.0f);
    }
    cells(voice, 12, top + 24 + pictureH, left - 24, voiceH - 28 - pictureH, c, 130.0f);
    if (!lfo.empty()) {
        ui.group("LFO", 8, top + voiceH + 8, left - 16, foot - top - voiceH - 8, N::green);
        cells(lfo, 12, top + voiceH + 30, left - 24, foot - top - voiceH - 32, N::green, 100.0f);
    }
    // --- the operators
    const int count = four ? 4 : 2;
    const float w = (W - 8 - left) / static_cast<float>(count);
    for (int o = 0; o < count; ++o) {
        const std::string p = four ? "op" + std::to_string(o + 1) + "." : o ? "car." : "mod.";
        const bool carrier = four ? algorithms[alg].carriers >> o & 1 : o == 1 || (type == chip::Type::opl3 && knob(find("con")));
        const ImU32 mine = !ownVoice ? N::tint(N::dim, 0.7f) : carrier ? N::pink : N::cyan;
        const float x = left + static_cast<float>(o) * w;
        const std::string title = four ? "OP " + std::to_string(o + 1) + (carrier ? "  -  HEARD" : "  -  BENDS ANOTHER") : std::string(o ? "CARRIER  -  HEARD" : "MODULATOR  -  BENDS IT") + (ownVoice ? "" : "  (INSTRUMENT: CUSTOM)");
        ui.group(title.c_str(), x, top, w - 8, foot - top, mine);
        const auto at = [&](const char* key, float def) {
            const int k = find((p + key).c_str());
            return k < 0 ? def : static_cast<float>(knob(k)) / static_cast<float>(std::max(1, specs[static_cast<std::size_t>(k)].max));
        };
        const float graph = std::clamp((foot - top) * 0.2f, 56.0f, 130.0f);
        const int shape = find((p + "wave").c_str());
        const float ww = shape >= 0 ? w * 0.3f : 0.0f;
        const float fall = four ? at("d2r", 0.0f) : at("sus", at("eg", 1.0f)) > 0.0f ? 0.0f : 1.0f;
        envelope(ui, x + 8, top + 28, w - 24 - ww, graph, mine, 1.0f - at("ar", 1.0f), 1.0f - at(four ? "d1r" : "dr", 0.5f), 1.0f - at(four ? "d1l" : "sl", 0.3f), std::min(1.0f, fall * 2.0f), 1.0f - at("rr", 0.5f), 0.2f + 0.8f * (1.0f - at("tl", 0.0f)));
        if (shape >= 0) {
            const chip::ParamSpec& s = specs[static_cast<std::size_t>(shape)];
            const int now = std::clamp(knob(shape), s.min, s.max);
            wave(ui, x + w - 12 - ww, top + 28, ww - 4, graph, mine, s.names[now], now);
        }
        std::vector<int> mineAll;
        for (int k = 0; k < static_cast<int>(specs.size()); ++k)
            if (std::strncmp(specs[static_cast<std::size_t>(k)].key, p.c_str(), p.size()) == 0) mineAll.push_back(k);
        cells(mineAll, x + 4, top + 32 + graph, w - 16, foot - top - 36 - graph, mine, four ? 90.0f : 118.0f);
    }
}

void ChipView::drawPlain(float top, float tall)
{
    const chip::Type type = engine.chips().type(slot);
    const std::vector<chip::ParamSpec>& specs = chip::params(type);
    const ImU32 c = chiplook::hue(type);
    struct Group { const char* name; std::vector<int> ks; };
    std::vector<Group> groups;
    for (int k = 0; k < static_cast<int>(specs.size()); ++k) {
        const char* g = specs[static_cast<std::size_t>(k)].group;
        const auto it = std::find_if(groups.begin(), groups.end(), [g](const Group& x) { return same(x.name, g); });
        if (it == groups.end()) groups.push_back({g, {k}});
        else it->ks.push_back(k);
    }
    if (groups.empty()) return;
    const float foot = tall - 8.0f, dieH = std::clamp((foot - top) * 0.34f, 110.0f, 190.0f), gap = 8.0f;
    // the chip on its board, and beside it the shape of the sound
    drawDie(24, top + 6, 760, dieH - 12, c);
    {   // its lanes on the board, out to the right
        const int on = engine.chips().sounding(slot);
        for (int k = 0; k < 4; ++k) {
            const float y = top + 20 + (dieH - 40) * static_cast<float>(k) / 3.0f;
            const ImVec2 p[3] = {ui.at(790, y), ui.at(840 + 14.0f * static_cast<float>(k), y), ui.at(870 + 14.0f * static_cast<float>(k), top + dieH * 0.5f)};
            ui.path(p, 3, N::tint(c, k < on ? 1.0f : 0.3f), 2.0f, k < on ? 6.0f : 0.0f);
        }
    }
    const auto at = [&](const char* key, float def) {
        const int k = find(key);
        return k < 0 ? def : static_cast<float>(knob(k)) / static_cast<float>(std::max(1, specs[static_cast<std::size_t>(k)].max));
    };
    const float ex = 930, ew = W - 8 - ex;
    if (find("a") >= 0) envelope(ui, ex, top, ew, dieH, c, at("a", 0), at("d", 0), at("s", 1), 0.0f, at("r", 0), 0.3f + 0.7f * at("vol", 1));
    else if (find("attack1") >= 0) {
        // the MT-65's: its attack, one decay, or a second slow one
        const float second = knob(find("d2off")) ? 0.0f : 1.0f, slow = knob(find("d2slow")) ? 0.5f : 1.0f;
        envelope(ui, ex, top, ew, dieH, c, at("attack1", 0), 1.0f - at("decay1", 0), knob(find("d2low")) ? 0.25f : 0.5f, std::max(second * slow, 0.1f), 0.5f, 1.0f);
    } else drawDie(ex, top + 6, ew - 16, dieH - 12, N::cyan);
    // its knobs, a box a group, each as wide as it has knobs
    std::size_t total = 0;
    for (const Group& g : groups) total += std::max<std::size_t>(3, g.ks.size());
    float x = 8;
    const float y = top + dieH + gap, h = foot - y, room = W - 16 - gap * static_cast<float>(groups.size() - 1);
    static constexpr ImU32 hues[] = {N::cyan, N::pink, N::yellow, N::green, N::violet, N::orange};
    for (std::size_t g = 0; g < groups.size(); ++g) {
        const float w = room * static_cast<float>(std::max<std::size_t>(3, groups[g].ks.size())) / static_cast<float>(total);
        const ImU32 mine = hues[g % (sizeof hues / sizeof hues[0])];
        ui.group(groups[g].name, x, y, w, h, mine);
        cells(groups[g].ks, x + 4, y + 22, w - 8, h - 24, mine, 118.0f);
        x += w + gap;
    }
}

void ChipView::drawSpeech(float top, float tall)
{
    // its words as pads: a touch says it, and it is the one a note says when NOTES PICK is FIXED
    const std::vector<chip::ParamSpec>& specs = chip::params(engine.chips().type(slot));
    const chip::ParamSpec& words = specs[0];
    const ImU32 c = N::green;
    const float foot = tall - 8.0f, side = 430.0f;
    ui.group("HOW IT SPEAKS", 8, top, side - 16, foot - top, N::yellow);
    std::vector<int> rest;
    for (int k = 1; k < static_cast<int>(specs.size()); ++k) rest.push_back(k);
    const float dieH = std::min(120.0f, (foot - top) * 0.28f);
    drawDie(24, top + 30, side - 48, dieH, N::yellow);
    cells(rest, 12, top + 36 + dieH, side - 24, foot - top - 40 - dieH, N::yellow, 180.0f);
    const int mode = knob(1), count = words.max - words.min + 1, across = count > 60 ? 10 : count > 30 ? 8 : 6, rows = (count + across - 1) / across;
    ui.group(mode == 0 ? "WHAT IT SAYS: EVERY NOTE THE LIT ONE" : mode == 1 ? "WHAT IT SAYS: A KEY EACH, FROM C2 UP" : "WHAT IT SAYS: ONE AFTER THE OTHER", side, top, W - 8 - side, foot - top, c);
    const float gap = 5.0f, x0 = side + 8, y0 = top + 28, w = (W - 16 - x0 + gap) / static_cast<float>(across) - gap, h = std::min(76.0f, (foot - 6 - y0 + gap) / static_cast<float>(rows) - gap);
    static int said = -1, by = -1;   // the note that says it, and its word
    bool still = false;
    for (int i = 0; i < count; ++i) {
        ImGui::PushID(3000 + i);
        const float x = x0 + static_cast<float>(i % across) * (w + gap), y = y0 + static_cast<float>(i / across) * (h + gap);
        ui.button("w", words.names[i], x, y, w, h, c, knob(0) == words.min + i, 2.5f);
        const widgets::touch::Hold hand = widgets::touch::hold();
        still = still || (by == i && hand.held);
        if (hand.began) {
            if (by >= 0) engine.chips().note(slot, said, 0);   // one word at a time
            by = i, still = !hand.ended;
            setKnob(0, words.min + i);
            engine.chips().setParam(slot, 0, words.min + i);   // before the note that says it
            said = mode == 1 && 36 + i < 128 ? 36 + i : 60;
            engine.chips().note(slot, said, 110);
        }
        ImGui::PopID();
    }
    if (by >= 0 && !still) engine.chips().note(slot, said, 0), by = -1;
}
