#include "Arp1601View.hpp"

#include "NoteRecorder.hpp"
#include "RecordStrip.hpp"
#include "Seq1601.hpp"
#include "SynthPattern.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"
#include "Widgets/Hardware.hpp"
#include "Widgets/PanelSlider.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

// The 1601's face: dark slate, printed white, its section outlines in thin white lines.
const ImVec4 slate(0.18f, 0.20f, 0.24f, 1.0f);
const ImVec4 printInk(0.90f, 0.91f, 0.94f, 1.0f);
constexpr ImU32 print = IM_COL32(230, 232, 238, 255);
constexpr ImU32 printDim = IM_COL32(150, 156, 168, 255);
constexpr ImU32 line = IM_COL32(200, 204, 214, 200);
constexpr ImU32 lit = IM_COL32(255, 176, 60, 255);   // a lamp: the stage the clock is on, a set gate

const char* noteName(int note)
{
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static char text[16];
    std::snprintf(text, sizeof text, "%s%d", names[((note % 12) + 12) % 12], note / 12 - 1);
    return text;
}

/// @brief Text right-aligned in a box, vertically centred.
void textRight(ImVec2 min, ImVec2 max, const char* text, float font, ImU32 colour)
{
    const ImVec2 size = widgets::textSize(text, font);
    widgets::text(ImVec2(max.x - size.x, min.y + (max.y - min.y - size.y) * 0.5f), text, font, colour);
}

}  // namespace

bool Arp1601View::slideSwitch(const char* id, ImVec2 pos, ImVec2 size, const char* const* names, int count, int& at, bool vertical)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton(id, size);
    bool moved = false;
    if (ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && widgets::isTap()) {   // a touch moves it to the position touched
        const ImVec2 m = ImGui::GetIO().MousePos;
        const float t = vertical ? (m.y - pos.y) / size.y : (m.x - pos.x) / size.x;
        const int next = std::clamp(static_cast<int>(t * static_cast<float>(count)), 0, count - 1);
        moved = next != at;
        at = next;
    }
    // the slot and its knob
    d->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(12, 12, 14, 255), Theme::px(2.0f));
    const float cell = (vertical ? size.y : size.x) / static_cast<float>(count);
    const ImVec2 k0 = vertical ? ImVec2(pos.x + Theme::px(2.0f), pos.y + cell * static_cast<float>(at) + Theme::px(2.0f))
                               : ImVec2(pos.x + cell * static_cast<float>(at) + Theme::px(2.0f), pos.y + Theme::px(2.0f));
    const ImVec2 k1 = vertical ? ImVec2(pos.x + size.x - Theme::px(2.0f), k0.y + cell - Theme::px(4.0f))
                               : ImVec2(k0.x + cell - Theme::px(4.0f), pos.y + size.y - Theme::px(2.0f));
    d->AddRectFilledMultiColor(k0, k1, IM_COL32(200, 200, 204, 255), IM_COL32(200, 200, 204, 255), IM_COL32(120, 120, 126, 255),
                               IM_COL32(120, 120, 126, 255));
    for (int r = 1; r < 4; ++r) {   // its ridges
        if (vertical) {
            const float y = k0.y + (k1.y - k0.y) * static_cast<float>(r) / 4.0f;
            d->AddLine(ImVec2(k0.x + Theme::px(1.0f), y), ImVec2(k1.x - Theme::px(1.0f), y), IM_COL32(80, 80, 86, 255), 1.0f);
        } else {
            const float x = k0.x + (k1.x - k0.x) * static_cast<float>(r) / 4.0f;
            d->AddLine(ImVec2(x, k0.y + Theme::px(1.0f)), ImVec2(x, k1.y - Theme::px(1.0f)), IM_COL32(80, 80, 86, 255), 1.0f);
        }
    }
    // the names: either side of a two-way switch, beside each position of a longer one
    const float font = Theme::px(11.0f);
    if (!vertical && count == 2) {
        textRight(ImVec2(pos.x - Theme::px(120.0f), pos.y), ImVec2(pos.x - Theme::px(6.0f), pos.y + size.y), names[0], font,
                           at == 0 ? print : printDim);
        widgets::textLeft(ImVec2(pos.x + size.x + Theme::px(6.0f), pos.y), ImVec2(pos.x + size.x + Theme::px(120.0f), pos.y + size.y), names[1],
                          font, at == 1 ? print : printDim);
    } else {
        for (int i = 0; i < count; ++i) {
            const float c = (vertical ? pos.y : pos.x) + cell * (static_cast<float>(i) + 0.5f);
            if (vertical)
                widgets::textLeft(ImVec2(pos.x + size.x + Theme::px(6.0f), c - Theme::px(7.0f)), ImVec2(pos.x + size.x + Theme::px(80.0f), c + Theme::px(7.0f)),
                                  names[i], font, at == i ? print : printDim);
        }
    }
    return moved;
}

void Arp1601View::draw(ImVec2 pos, ImVec2 size)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    d->AddRectFilled(pos, end, ImGui::GetColorU32(slate), Theme::px(6.0f));
    const Theme::PaletteScope colours(printInk, slate);
    ImGui::PushID(number);
    char text[64];

    const float pad = Theme::px(10.0f);
    const float ctlH = Theme::px(32.0f);

    // ---- across the top: its name, and the MOD sources its outputs and gates are
    std::snprintf(text, sizeof text, "ARP  Sequencer  %d", number);
    widgets::textLeft(ImVec2(pos.x + pad, pos.y + Theme::px(4.0f)), ImVec2(pos.x + Theme::px(320.0f), pos.y + Theme::px(4.0f) + ctlH), text,
                      Theme::px(22.0f), print);
    std::snprintf(text, sizeof text, "MOD SOURCES:  1601 %d  OUT A / OUT B / GATE 1-3", number);
    textRight(ImVec2(end.x - pad - Theme::px(500.0f), pos.y + Theme::px(4.0f)), ImVec2(end.x - pad, pos.y + Theme::px(4.0f) + ctlH), text,
              Theme::px(12.0f), printDim);

    // ---- the sections, as the panel outlines them
    const float top = pos.y + ctlH + Theme::px(10.0f);
    const float bottom = end.y - pad;
    const float stagesW = size.x * 0.60f;
    const float stepW = size.x * 0.075f;
    const float clockW = size.x * 0.13f;
    const float x0 = pos.x + pad;
    const float xStep = x0 + stagesW;
    const float xClock = xStep + stepW;
    const float xQuant = xClock + clockW + Theme::px(6.0f);
    d->AddRect(ImVec2(x0 - Theme::px(4.0f), top - Theme::px(4.0f)), ImVec2(xStep + stepW - Theme::px(4.0f), bottom), line, Theme::px(6.0f), 1.2f);
    d->AddRect(ImVec2(xClock, top + Theme::px(30.0f)), ImVec2(xClock + clockW, bottom), line, Theme::px(6.0f), 1.2f);
    d->AddRect(ImVec2(xQuant, top - Theme::px(4.0f)), ImVec2(end.x - pad, bottom), line, Theme::px(6.0f), 1.2f);

    // ---- the sixteen stages: gate assign over each slider, A 1 - 8 then B 9 - 16
    const bool single = seq.mode() == Seq1601::Mode::single;
    const float groupGap = Theme::px(26.0f);
    const float colW = (stagesW - groupGap - Theme::px(16.0f)) / 16.0f;
    const float cellH = Theme::px(20.0f);   // tall enough for a finger
    const float gateTop = top + Theme::px(2.0f);
    const float sliderTop = gateTop + 3.0f * cellH + Theme::px(16.0f);
    const float switchRow = bottom - Theme::px(28.0f);
    const float sliderH = switchRow - Theme::px(34.0f) - sliderTop;
    const float numberY = sliderTop + sliderH + Theme::px(2.0f);   // each slider's number under it
    widgets::textCentered(ImVec2(x0, gateTop + 3.0f * cellH + Theme::px(2.0f)), ImVec2(x0 + stagesW - Theme::px(16.0f), gateTop + 3.0f * cellH + Theme::px(14.0f)),
                          "GATE ASSIGN", Theme::px(10.0f), print);
    for (int b = 0; b < Seq1601::gateBuses; ++b) {   // the bus names at the end of the switch row
        std::snprintf(text, sizeof text, "BUS %d", b + 1);
        widgets::textLeft(ImVec2(x0 + stagesW - Theme::px(14.0f), gateTop + static_cast<float>(b) * cellH),
                          ImVec2(xStep + stepW, gateTop + static_cast<float>(b + 1) * cellH), text, Theme::px(9.0f),
                          (seq.row(0).target != Seq1601::off && seq.row(0).gateBus == b) ||
                                  (seq.row(1).target != Seq1601::off && seq.row(1).gateBus == b) ? lit : print);
    }
    for (int c = 0; c < 16; ++c) {
        const int row = c / 8, s = c % 8;
        const float x = x0 + static_cast<float>(c) * colW + (row == 1 ? groupGap : 0.0f);
        const bool playing = seq.stagePlaying(row, s);
        const bool past = single ? c >= seq.length() : s >= seq.length();
        // the gate assign switch: three cells, one per bus
        for (int b = 0; b < Seq1601::gateBuses; ++b) {
            const ImVec2 g0(x + colW * 0.1f, gateTop + static_cast<float>(b) * cellH + Theme::px(1.5f));
            const ImVec2 g1(x + colW * 0.9f, g0.y + cellH - Theme::px(3.0f));
            ImGui::PushID(c * 4 + b);
            ImGui::SetCursorScreenPos(g0);
            ImGui::InvisibleButton("gate", ImVec2(g1.x - g0.x, g1.y - g0.y));
            if (ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && widgets::isTap())
                seq.setGate(b, c, !seq.gate(b, c));
            ImGui::PopID();
            const bool on = seq.gate(b, c);
            d->AddRectFilled(g0, g1, on ? IM_COL32(220, 222, 228, 255) : IM_COL32(16, 16, 18, 255), Theme::px(1.5f));
            if (on && playing)
                d->AddRect(g0, g1, lit, Theme::px(1.5f), 1.5f);
        }
        // its number, lit while the clock is on it
        std::snprintf(text, sizeof text, "%d", c + 1);
        widgets::textCentered(ImVec2(x, numberY), ImVec2(x + colW, numberY + Theme::px(14.0f)), text, Theme::px(11.0f),
                              playing ? lit : past ? printDim : print);
        if (playing)   // its lamp beside the number
            d->AddCircleFilled(ImVec2(x + colW * 0.85f, numberY + Theme::px(7.0f)), Theme::px(3.0f), lit, 0);
        // the slider: its value read as a note when its row plays pitch
        Seq1601::Row& r = seq.row(row);
        float v = r.cv[static_cast<std::size_t>(s)];
        if (r.target != Seq1601::off)
            std::snprintf(text, sizeof text, "%s", noteName(seq.noteFor(row, s)));
        else
            std::snprintf(text, sizeof text, "%.2f", static_cast<double>(v));
        ImGui::PushID(100 + c);
        ImGui::SetCursorScreenPos(ImVec2(x, sliderTop));
        if (widgets::panelSlider("cv", ImVec2(colW, sliderH), &v, widgets::CapColour::yellow, false, past ? nullptr : text))
            r.cv[static_cast<std::size_t>(s)] = v;
        ImGui::PopID();
    }
    if (const int step = rec::Recorder::get().cursor("1601." + std::to_string(number)); step >= 0) {   // recorded step by step: where it goes next
        const int first = single ? step : std::min(rec::Recorder::get().lane(), 1) * 8 + step % 8;
        for (const int c : {first, !single && rec::Recorder::get().duo() ? step % 8 + 8 : first}) {
            const float x = x0 + static_cast<float>(c) * colW + (c >= 8 ? groupGap : 0.0f);
            widgets::recordCursor(ImVec2(x, gateTop - Theme::px(1.0f)), ImVec2(x + colW, numberY + Theme::px(16.0f)));
        }
    }
    // the two outputs' lines, A under the first eight, B under the second
    for (int row = 0; row < 2; ++row) {
        const float ax = x0 + static_cast<float>(row * 8) * colW + (row == 1 ? groupGap : 0.0f);
        const float ay = numberY + Theme::px(22.0f);   // under the numbers
        d->AddLine(ImVec2(ax + colW * 0.3f, ay), ImVec2(ax + 8.0f * colW, ay), line, 1.2f);
        d->AddTriangleFilled(ImVec2(ax + 8.0f * colW + Theme::px(6.0f), ay), ImVec2(ax + 8.0f * colW, ay - Theme::px(3.5f)),
                             ImVec2(ax + 8.0f * colW, ay + Theme::px(3.5f)), line);
        widgets::textLeft(ImVec2(ax + 8.0f * colW + Theme::px(8.0f), ay - Theme::px(7.0f)), ImVec2(ax + 8.0f * colW + Theme::px(24.0f), ay + Theme::px(7.0f)),
                          row == 0 ? "A" : "B", Theme::px(11.0f), print);
    }
    // 16/1 - 8/2 and SEQUENTIAL - RANDOM
    {
        static const char* modes[2] = {"16/1", "8/2"};
        int m = single ? 0 : 1;
        if (slideSwitch("mode", ImVec2(x0 + stagesW * 0.20f, switchRow), ImVec2(Theme::px(44.0f), Theme::px(20.0f)), modes, 2, m, false))
            seq.setMode(m == 0 ? Seq1601::Mode::single : Seq1601::Mode::split);
        static const char* orders[2] = {"SEQUENTIAL", "RANDOM"};
        int o = seq.order() == Seq1601::Order::random ? 1 : 0;
        if (slideSwitch("order", ImVec2(x0 + stagesW * 0.58f, switchRow), ImVec2(Theme::px(44.0f), Theme::px(20.0f)), orders, 2, o, false))
            seq.setOrder(o == 1 ? Seq1601::Order::random : Seq1601::Order::sequential);
    }

    // ---- STEP, the SKIP / OFF / RESET switch, RESET
    {
        const float kw = std::min(stepW - Theme::px(20.0f), Theme::px(56.0f));
        const float kx = xStep + (stepW - kw) * 0.5f - Theme::px(8.0f);
        const float midY = (sliderTop + switchRow) * 0.5f;
        widgets::textCentered(ImVec2(kx, midY - kw * 1.5f - Theme::px(18.0f)), ImVec2(kx + kw, midY - kw * 1.5f - Theme::px(4.0f)), "STEP",
                              Theme::px(11.0f), print);
        ImGui::SetCursorScreenPos(ImVec2(kx, midY - kw * 1.5f));
        if (widgets::squareKey("step", ImVec2(kw, kw), "", false))
            seq.step();
        static const char* bus3[3] = {"SKIP", "OFF", "RESET"};
        int b3 = seq.bus3() == Seq1601::Bus3::skip ? 0 : seq.bus3() == Seq1601::Bus3::off ? 1 : 2;
        if (slideSwitch("bus3", ImVec2(kx + kw * 0.3f, midY - kw * 0.45f), ImVec2(kw * 0.4f, kw * 0.9f), bus3, 3, b3, true))
            seq.setBus3(b3 == 0 ? Seq1601::Bus3::skip : b3 == 1 ? Seq1601::Bus3::off : Seq1601::Bus3::reset);
        ImGui::SetCursorScreenPos(ImVec2(kx, midY + kw * 0.6f));
        if (widgets::squareKey("reset", ImVec2(kw, kw), "", false))
            seq.restart();
        widgets::textCentered(ImVec2(kx, midY + kw * 1.6f + Theme::px(4.0f)), ImVec2(kx + kw, midY + kw * 1.6f + Theme::px(18.0f)), "RESET",
                              Theme::px(11.0f), print);
    }

    // ---- the clock: START / STOP, its rate, how many stages, which bus gates the notes
    {
        const float cx = xClock + Theme::px(10.0f), cw = clockW - Theme::px(20.0f);
        float y = top + Theme::px(40.0f);
        widgets::textCentered(ImVec2(cx, y), ImVec2(cx + cw, y + Theme::px(14.0f)), "START / STOP", Theme::px(11.0f), print);
        y += Theme::px(18.0f);
        const float kw = std::min(cw, Theme::px(64.0f));
        ImGui::SetCursorScreenPos(ImVec2(cx + (cw - kw) * 0.5f, y));
        if (widgets::squareKey("run", ImVec2(kw, kw), seq.enabled() ? "RUN" : "STOP", seq.enabled()))
            seq.setEnabled(!seq.enabled());
        y += kw + Theme::px(12.0f);
        const auto labelled = [&](const char* label) {
            widgets::textLeft(ImVec2(cx, y), ImVec2(cx + cw, y + Theme::px(13.0f)), label, Theme::px(10.0f), print);
            y += Theme::px(14.0f);
        };
        labelled("CLOCK");
        ImGui::SetCursorScreenPos(ImVec2(cx, y));
        int division = seq.division();
        if (widgets::choice("div", "CLOCK", division, static_cast<int>(SynthPattern::divisions.size()),
                            [](int i) { return std::string(SynthPattern::divisions[static_cast<std::size_t>(i)].label); }, ImVec2(cw, ctlH)))
            seq.setDivision(division);
        y += ctlH + Theme::px(8.0f);
        labelled("STAGES");
        ImGui::SetCursorScreenPos(ImVec2(cx, y));
        int length = seq.length() - 1;
        const int most = seq.maxLength();
        if (widgets::choice("len", "STAGES", length, most, [most](int i) { return std::to_string(i + 1) + " / " + std::to_string(most); },
                            ImVec2(cw, ctlH)))
            seq.setLength(length + 1);
    }

    // ---- the quantizers: the engine each output plays notes on, and the bus that gates them
    {
        const float qx = xQuant + Theme::px(12.0f), qw = end.x - pad - xQuant - Theme::px(24.0f);
        const float boxH = (bottom - top - Theme::px(16.0f)) * 0.5f;
        for (int row = 0; row < Seq1601::rows; ++row) {
            Seq1601::Row& r = seq.row(row);
            float y = top + Theme::px(6.0f) + static_cast<float>(row) * (boxH + Theme::px(4.0f));
            std::snprintf(text, sizeof text, "QUANTIZED OUTPUT %c  ->  NOTES", row == 0 ? 'A' : 'B');
            widgets::textLeft(ImVec2(qx, y), ImVec2(qx + qw, y + Theme::px(15.0f)), text, Theme::px(11.0f), r.target != Seq1601::off ? print : printDim);
            y += Theme::px(18.0f);
            ImGui::PushID(200 + row);
            ImGui::SetCursorScreenPos(ImVec2(qx, y));
            // the targets but PRO-ONE 2 (one Pro-One now; an old session's still plays it)
            const auto toTarget = [](int i) { return i >= Seq1601::proOne2 ? i + 1 : i; };
            int target = r.target > Seq1601::proOne2 ? r.target - 1 : r.target == Seq1601::proOne2 ? Seq1601::proOne1 : r.target;
            std::snprintf(text, sizeof text, "1601 %d  OUTPUT %c  ->  PLAYS", number, row == 0 ? 'A' : 'B');
            if (widgets::choice("target", text, target, Seq1601::targetCount - 1, [&](int i) { return Seq1601::targetName(toTarget(i)); }, ImVec2(qw, ctlH)))
                r.target = toTarget(target);
            y += ctlH + Theme::px(6.0f);
            widgets::textLeft(ImVec2(qx, y), ImVec2(qx + qw * 0.4f, y + ctlH), "GATED BY", Theme::px(11.0f), r.target != Seq1601::off ? print : printDim);
            ImGui::SetCursorScreenPos(ImVec2(qx + qw * 0.35f, y));
            std::snprintf(text, sizeof text, "GATE BUS %d", r.gateBus + 1);
            if (widgets::button("bus", text, ImVec2(qw * 0.65f, ctlH), r.target != Seq1601::off))
                r.gateBus = (r.gateBus + 1) % Seq1601::gateBuses;
            y += ctlH + Theme::px(6.0f);
            if (boxH > Theme::px(150.0f)) {   // what a slider's travel is: from which note, how many octaves
                widgets::textLeft(ImVec2(qx, y), ImVec2(qx + qw * 0.4f, y + ctlH), "RANGE", Theme::px(11.0f), r.target != Seq1601::off ? print : printDim);
                ImGui::SetCursorScreenPos(ImVec2(qx + qw * 0.2f, y));
                int low = r.low / 12, octaves = std::clamp(r.span / 12, 1, 10) - 1;
                if (widgets::choice("low", "SLIDERS  ->  LOWEST NOTE", low, 9, [](int i) { return "C" + std::to_string(i - 1); }, ImVec2(qw * 0.36f, ctlH)))
                    seq.setRange(row, low * 12, r.span);
                ImGui::SetCursorScreenPos(ImVec2(qx + qw * 0.58f, y));
                if (widgets::choice("span", "SLIDERS  ->  OCTAVES", octaves, 8, [](int i) { return std::to_string(i + 1) + " OCT"; }, ImVec2(qw * 0.42f, ctlH)))
                    seq.setRange(row, r.low, (octaves + 1) * 12);
            }
            ImGui::PopID();
        }
    }
    ImGui::PopID();
}
