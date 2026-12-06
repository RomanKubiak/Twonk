#include "ChipView.hpp"

#include "Seq1601.hpp"

#include "Engine.hpp"
#include "Parameters.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"
#include "Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

constexpr ImU32 chipColour = IM_COL32(120, 92, 170, 255);

std::string knobId(int slot, int k) { return "chip." + std::to_string(slot + 1) + ".p" + std::to_string(k); }

/// @brief A box's knobs, in the colours of a console: the operators each their own.
widgets::KnobStyle styleOf(const char* group)
{
    const std::string g(group);
    if (g == "OP 1" || g == "CARRIER" || g == "CUSTOM CAR") return widgets::KnobStyle::red;
    if (g == "OP 2" || g == "MODULATOR" || g == "CUSTOM MOD") return widgets::KnobStyle::blue;
    if (g == "OP 3" || g == "FILTER") return widgets::KnobStyle::green;
    if (g == "OP 4") return widgets::KnobStyle::white;
    if (g == "ENVELOPE") return widgets::KnobStyle::brown;
    return widgets::KnobStyle::dark;
}

}  // namespace

void ChipView::load(int s, chip::Type type, int p)
{
    if (Parameter* t = params.find("chip." + std::to_string(s + 1) + ".type"))
        t->set(static_cast<float>(type));
    const std::vector<int> values = chip::presetValues(type, p);
    for (int k = 0; k < static_cast<int>(values.size()); ++k)
        if (Parameter* knob = params.find(knobId(s, k)))
            knob->set(static_cast<float>(values[static_cast<std::size_t>(k)]));
    preset[static_cast<std::size_t>(s)] = p;
}

void ChipView::demo()
{
    demoPending = true;
}

void ChipView::fillDemo()
{
    demoPending = false;
    load(0, chip::Type::opz, 0);
    load(1, chip::Type::sid6581, 1);
    load(2, chip::Type::ay, 1);
    load(3, chip::Type::opl3, 0);
    load(4, chip::Type::gameboy, 0);
    load(5, chip::Type::cz, 0);
    load(6, chip::Type::esq1, 0);
    // GROOVECAN_CHIP_SLOT picks the slot shown, for screenshots of the others
    const char* shown = std::getenv("GROOVECAN_CHIP_SLOT");
    slot = shown ? std::clamp(std::atoi(shown) - 1, 0, ChipRack::slots - 1) : 0;
    if (const char* view = std::getenv("GROOVECAN_ESQ_VIEW")) esqView = std::clamp(std::atoi(view), 0, 2);   // and the ESQ-1's view
}

void ChipView::draw(ImVec2 pos, ImVec2 size)
{
    if (demoPending) fillDemo();
    const float pad = Theme::px(8.0f), gap = Theme::px(8.0f);
    const float slotsW = std::min(Theme::px(250.0f), size.x * 0.2f);
    const float keysH = std::min(Theme::px(150.0f), size.y * 0.2f);
    const ImVec2 origin(pos.x + pad, pos.y + pad);
    drawSlots(origin, ImVec2(slotsW, size.y - 2.0f * pad));
    const float x = origin.x + slotsW + gap, w = size.x - 2.0f * pad - slotsW - gap;
    drawPatch(ImVec2(x, origin.y), ImVec2(w, size.y - 2.0f * pad - keysH - gap));
    drawKeys(ImVec2(x, pos.y + size.y - pad - keysH), ImVec2(w, keysH));
}

void ChipView::drawSlots(ImVec2 pos, ImVec2 size)
{
    const ImVec4 in = widgets::groupBox(pos, size, "SLOTS");
    const float gap = Theme::px(6.0f);
    const float rowH = std::min(Theme::px(76.0f), (in.w - in.y - gap * (ChipRack::slots - 1)) / ChipRack::slots);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ChipRack& rack = engine.chips();
    for (int s = 0; s < ChipRack::slots; ++s) {
        const float y = in.y + s * (rowH + gap);
        const chip::Type type = rack.type(s);
        char label[48];
        std::snprintf(label, sizeof label, "%d  %s", s + 1, type == chip::Type::none ? "-" : chip::typeName(type));
        ImGui::SetCursorScreenPos(ImVec2(in.x, y));
        ImGui::PushID(s);
        if (widgets::button("slot", label, ImVec2(in.z - in.x, rowH), s == slot)) slot = s;
        ImGui::PopID();
        if (rack.sounding(s) > 0)   // a light while it plays
            d->AddCircleFilled(ImVec2(in.z - Theme::px(16.0f), y + rowH * 0.5f), Theme::px(6.0f), chipColour);
    }
}

void ChipView::drawPatch(ImVec2 pos, ImVec2 size)
{
    char title[32];
    std::snprintf(title, sizeof title, "CHIP %d", slot + 1);
    const ImVec4 in = widgets::groupBox(pos, size, title);
    const float ctlH = Theme::px(44.0f), gap = Theme::px(8.0f);
    const chip::Type type = engine.chips().type(slot);

    // which chip, and a preset
    float x = in.x;
    int t = static_cast<int>(type);
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    if (widgets::choice("chiptype", "CHIP", t, static_cast<int>(chip::Type::count),
                        [](int i) { return std::string(chip::typeName(static_cast<chip::Type>(i))); }, ImVec2(Theme::px(300.0f), ctlH)))
        load(slot, static_cast<chip::Type>(t), 0);
    x += Theme::px(300.0f) + gap;
    const std::vector<chip::Preset>& list = chip::presets(type);
    if (!list.empty()) {
        int p = std::clamp(preset[static_cast<std::size_t>(slot)], 0, static_cast<int>(list.size()) - 1);
        ImGui::SetCursorScreenPos(ImVec2(x, in.y));
        if (widgets::choice("chippreset", "PRESET", p, static_cast<int>(list.size()),
                            [&list](int i) { return std::string(list[static_cast<std::size_t>(i)].name); }, ImVec2(Theme::px(300.0f), ctlH), true))
            load(slot, type, p);
        x += Theme::px(300.0f) + gap;
    }
    char where[96];
    std::snprintf(where, sizeof where, "plays MIDI OUT CHIP ch %d, 1601 CHIP %d", slot + 1, slot + 1);
    widgets::textLeft(ImVec2(x + gap, in.y), ImVec2(in.z, in.y + ctlH * 0.5f), chip::typeTitle(type), Theme::px(13.0f), Theme::ink(Theme::textAlpha));
    widgets::textLeft(ImVec2(x + gap, in.y + ctlH * 0.5f), ImVec2(in.z, in.y + ctlH), where, Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    if (type == chip::Type::none) {
        widgets::textCentered(ImVec2(in.x, in.y + ctlH), ImVec2(in.z, in.w), "Pick a chip for this slot", Theme::px(16.0f),
                              Theme::ink(Theme::labelAlpha));
        return;
    }

    // the chips with an editor of their own
    if (type == chip::Type::esq1) {
        chip::Chip* machine = engine.chips().chip(slot);
        chip::Chip::PanelText text;
        if (machine && machine->panelText(text)) {
            drawEsq(*machine, text, ImVec4(in.x, in.y + ctlH + gap, in.z, in.w));
            return;
        }
    }
    if (type == chip::Type::cz) {
        drawCz(ImVec4(in.x, in.y + ctlH + gap, in.z, in.w));
        return;
    }
    if (type == chip::Type::sid6581 || type == chip::Type::sid8580) {
        drawSid(ImVec4(in.x, in.y + ctlH + gap, in.z, in.w));
        return;
    }
    // the knobs, in their boxes, flowed left to right; as large as the room allows
    const std::vector<chip::ParamSpec>& specs = chip::params(type);
    struct Group {
        const char* name;
        std::vector<int> knobs;
    };
    std::vector<Group> groups;
    for (int k = 0; k < static_cast<int>(specs.size()); ++k) {
        const char* g = specs[static_cast<std::size_t>(k)].group;
        auto it = std::find_if(groups.begin(), groups.end(), [g](const Group& x) { return std::string(x.name) == g; });
        if (it == groups.end()) groups.push_back({g, {k}});
        else it->knobs.push_back(k);
    }
    // a whole machine (the ESQ-1) keeps a row of knobs and gives the rest to its own panel
    chip::Chip* machine = engine.chips().chip(slot);
    chip::Chip::PanelText panelText;
    const bool hasPanel = machine && machine->panelText(panelText);
    const float top = in.y + ctlH + gap, width = in.z - in.x;
    const float height = hasPanel ? Theme::px(150.0f) : in.w - top;
    if (hasPanel) drawPanel(*machine, panelText, ImVec2(in.x, top + height + gap), ImVec2(in.z - in.x, in.w - top - height - gap));
    const float boxPad = Theme::px(10.0f), header = Theme::px(22.0f);
    float kw = Theme::px(92.0f);
    const auto rowsFor = [&](float cell) {
        int rows = 1;
        float cx = 0.0f;
        for (const Group& g : groups) {
            const float w = g.knobs.size() * cell + 2.0f * boxPad;
            if (cx > 0.0f && cx + w > width) { ++rows; cx = 0.0f; }
            cx += w + gap;
        }
        return rows;
    };
    while (kw > Theme::px(56.0f) && rowsFor(kw) * (kw * 1.15f + header + boxPad + gap) > height) kw -= Theme::px(4.0f);
    const float kh = std::min(kw * 1.15f, (height - gap * (rowsFor(kw) - 1)) / rowsFor(kw) - header - boxPad);
    float cx = in.x, cy = top;
    for (const Group& g : groups) {
        const float w = g.knobs.size() * kw + 2.0f * boxPad;
        if (cx > in.x && cx + w > in.z) { cx = in.x; cy += kh + header + boxPad + gap; }
        const ImVec4 box = widgets::groupBox(ImVec2(cx, cy), ImVec2(w, kh + header + boxPad), g.name);
        float kx = box.x;
        for (int k : g.knobs) {
            const chip::ParamSpec& spec = specs[static_cast<std::size_t>(k)];
            Parameter* param = params.find(knobId(slot, k));
            if (!param) continue;
            const int value = std::clamp(param->intValue(), spec.min, spec.max);
            float pos01 = spec.max > spec.min ? static_cast<float>(value - spec.min) / static_cast<float>(spec.max - spec.min) : 0.0f;
            char text[24];
            if (spec.names) std::snprintf(text, sizeof text, "%s", spec.names[value - spec.min]);
            else std::snprintf(text, sizeof text, "%d", value);
            ImGui::SetCursorScreenPos(ImVec2(kx, box.y));
            ImGui::PushID(k);
            if (widgets::knob("k", ImVec2(kw, kh), &pos01, spec.label, text, styleOf(g.name))) {
                const int next = spec.min + static_cast<int>(std::lround(pos01 * static_cast<float>(spec.max - spec.min)));
                if (next != value) param->set(static_cast<float>(next));
            }
            ImGui::PopID();
            kx += kw;
        }
        cx += w + gap;
    }
}

void ChipView::drawKeys(ImVec2 pos, ImVec2 size)
{
    const ImVec4 in = widgets::groupBox(pos, size, "KEYS");
    const float ctlW = Theme::px(170.0f), gap = Theme::px(8.0f);
    int oct = octave;
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    if (widgets::choiceRange("octave", "OCTAVE", oct, 1, 7, "OCT %d", ImVec2(ctlW, Theme::px(44.0f)))) octave = oct;

    // two octaves and a C, from the octave chosen
    const ImVec2 k0(in.x + ctlW + gap, in.y), k1(in.z, in.w);
    constexpr int whites = 15;
    const float ww = (k1.x - k0.x) / whites;
    static constexpr int whiteSemis[7] = {0, 2, 4, 5, 7, 9, 11};
    static constexpr int blackAfter[5] = {0, 1, 3, 4, 5};   // the white key a black one follows
    static constexpr int blackSemis[5] = {1, 3, 6, 8, 10};
    const int base = (octave + 1) * 12;
    ImGui::SetCursorScreenPos(k0);
    ImGui::InvisibleButton("keys", ImVec2(k1.x - k0.x, k1.y - k0.y));
    const bool down = ImGui::IsItemActive();
    const ImVec2 m = ImGui::GetIO().MousePos;
    int hit = -1;
    if (down) {
        const float bh = (k1.y - k0.y) * 0.6f;
        for (int o = 0; o < 3 && hit < 0; ++o)
            for (int b = 0; b < 5 && hit < 0 && o * 7 + blackAfter[b] < whites - 1; ++b) {
                const float bx = k0.x + (o * 7 + blackAfter[b] + 1) * ww - ww * 0.3f;
                if (m.x >= bx && m.x < bx + ww * 0.6f && m.y < k0.y + bh) hit = base + o * 12 + blackSemis[b];
            }
        if (hit < 0) {
            const int wi = std::clamp(static_cast<int>((m.x - k0.x) / ww), 0, whites - 1);
            hit = base + (wi / 7) * 12 + whiteSemis[wi % 7];
        }
    }
    ChipRack& rack = engine.chips();
    if (hit != held) {
        if (held >= 0) rack.note(slot, held, 0);
        if (hit >= 0) rack.note(slot, hit, 110);
        held = hit;
    }
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int wi = 0; wi < whites; ++wi) {
        const int note = base + (wi / 7) * 12 + whiteSemis[wi % 7];
        const ImVec2 a(k0.x + wi * ww, k0.y), b(k0.x + (wi + 1) * ww - Theme::px(2.0f), k1.y);
        d->AddRectFilled(a, b, note == held ? chipColour : IM_COL32(236, 234, 228, 255), Theme::px(3.0f));
        if (wi % 7 == 0) {
            char c[8];
            std::snprintf(c, sizeof c, "C%d", octave + wi / 7);
            widgets::textCentered(ImVec2(a.x, b.y - Theme::px(22.0f)), ImVec2(b.x, b.y), c, Theme::px(11.0f), IM_COL32(60, 60, 60, 255));
        }
    }
    for (int o = 0; o < 3; ++o)
        for (int b = 0; b < 5; ++b) {
            if (o * 7 + blackAfter[b] >= whites - 1) continue;
            const int note = base + o * 12 + blackSemis[b];
            const float bx = k0.x + (o * 7 + blackAfter[b] + 1) * ww - ww * 0.3f;
            d->AddRectFilled(ImVec2(bx, k0.y), ImVec2(bx + ww * 0.6f, k0.y + (k1.y - k0.y) * 0.6f), note == held ? chipColour : IM_COL32(30, 30, 34, 255),
                             Theme::px(3.0f));
        }
}

View::LiveTarget ChipView::liveTarget() const
{
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    t.target = Seq1601::chip1 + slot;
    return t;
}
