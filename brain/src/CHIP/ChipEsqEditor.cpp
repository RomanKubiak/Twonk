// The ESQ-1 slot's other two views: an editor with a fader for each of the program's parameters,
// and the banks of the patch collection, loaded into its internal memory.
//
// The program layout - 102 bytes, the same in the ESQ-1's battery memory as in its SysEx
// dumps - is as stuartkeith's esq1.py (MIT) decodes it: the name, four envelopes, three LFOs,
// three oscillators, then the filter, modes, splits and pan. An edit is written into the
// program in the machine's memory and the program selected again, so the ESQ-1 loads it into
// its edit buffer and plays it - as editing and WRITE would.
#include "ChipView.hpp"

#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

/// @file ChipEsqEditor.cpp
/// @brief The ESQ-1 slot's program editor and its banks (ChipView.hpp).

namespace {

ImDrawList* dl() { return ImGui::GetWindowDrawList(); }

/// @brief Where a parameter sits in the 102 bytes: a byte, a bit field, signed (-63..63 as the
///        ESQ-1 stores them: 0..63, then 65..127 for -63..-1) or not.
struct Field {
    int byte, shift, width;
    bool sign = false;
    int get(const unsigned char* p) const
    {
        const int raw = (p[byte] >> shift) & ((1 << width) - 1);
        return sign ? (raw < 64 ? raw : raw - 128) : raw;
    }
    void set(unsigned char* p, int v) const
    {
        const int mask = ((1 << width) - 1) << shift;
        const int raw = sign ? (v < 0 ? 128 + v : v) : v;
        p[byte] = static_cast<unsigned char>((p[byte] & ~mask) | ((raw << shift) & mask));
    }
};

const char* const waves[] = {"SAW", "BELL", "SINE", "SQUARE", "PULSE", "NOISE 1", "NOISE 2", "NOISE 3", "BASS", "PIANO", "EL PNO",
                             "VOICE 1", "VOICE 2", "VOICE 3", "KICK", "REED", "ORGAN", "SYNTH 1", "SYNTH 2", "SYNTH 3", "FORMT 1",
                             "FORMT 2", "FORMT 3", "FORMT 4", "FORMT 5", "PULSE 2", "SQR 2", "4 OCTS", "PRIME", "BASS 2", "E PNO 2",
                             "OCTAVE", "OCT+5"};
const char* const sources[] = {"LFO 1", "LFO 2", "LFO 3", "ENV 1", "ENV 2", "ENV 3", "ENV 4", "VEL", "VEL 2",
                               "KYBD", "KYBD 2", "WHEEL", "PEDAL", "XCTRL", "PRESS", "OFF"};
const char* const lfoWaves[] = {"TRI", "SAW", "SQR", "NOISE"};

using N = widgets::Neon;
constexpr ImU32 body = N::night, red = N::red, cyan = N::cyan, bed = IM_COL32(8, 6, 24, 255);

}  // namespace

void ChipView::loadEsqBanks()
{
    esqFolders.clear();
    const std::filesystem::path root = std::filesystem::path(chip::romFolder()) / "esq1" / "banks";
    std::error_code ec;
    for (const auto& dir : std::filesystem::directory_iterator(root, ec)) {
        if (!dir.is_directory()) continue;
        EsqFolder f{dir.path().filename().string(), {}};
        for (const auto& file : std::filesystem::directory_iterator(dir.path(), ec))
            if (file.path().extension() == ".syx") f.banks.push_back(file.path().string());
        std::sort(f.banks.begin(), f.banks.end());
        if (!f.banks.empty()) esqFolders.push_back(std::move(f));
    }
    std::sort(esqFolders.begin(), esqFolders.end(), [](const EsqFolder& a, const EsqFolder& b) { return a.name < b.name; });
    esqBanksLoaded = true;
}

void ChipView::drawEsq(chip::Chip& machine, const chip::Chip::PanelText& text, ImVec4 area)
{
    ImDrawList* d = dl();
    N px;   // units that are pixels
    px.dl = d;
    const N& neon = px;   // where px is a place
    const float dot = std::max(2.0f, std::floor(Theme::px(2.0f)));
    const float gap = Theme::px(8.0f), fs = Theme::px(12.0f);
    // the three views
    static const char* views[3] = {"PANEL", "EDITOR", "BANKS"};
    for (int v = 0; v < 3; ++v) {
        const ImVec2 p(area.x + v * Theme::px(150.0f), area.y), s(Theme::px(142.0f), Theme::px(36.0f));
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(v);
        if (px.button("esqview", views[v], p.x, p.y, s.x, s.y, N::red, esqView == v, dot * 1.5f)) esqView = v;
        ImGui::PopID();
    }
    std::vector<unsigned char> all;
    machine.programs(all);
    const int current = std::clamp(knob(1) - 1, 0, 39);   // the PROGRAM knob: what is edited
    char where[64];
    if (all.size() >= 40 * 102)
        std::snprintf(where, sizeof where, "INT %d  %.6s", current + 1, reinterpret_cast<const char*>(&all[static_cast<std::size_t>(current) * 102]));
    else
        std::snprintf(where, sizeof where, "no programs");
    px.write(where, area.x + Theme::px(470.0f), area.y + Theme::px(18.0f), Theme::px(500.0f), dot * 1.5f, N::white, -1);
    const ImVec4 in(area.x, area.y + Theme::px(44.0f), area.z, area.w);
    if (esqView == 0) {
        drawPanel(machine, text, ImVec2(in.x, in.y), ImVec2(in.z - in.x, in.w - in.y));
        return;
    }
    if (all.size() < 40 * 102) return;

    if (esqView == 2) {   // the banks: a folder, its banks, and what INT holds now
        if (!esqBanksLoaded) loadEsqBanks();
        const float colW = (in.z - in.x - 4.0f * gap) / 3.0f;
        const auto list = [&](const char* title, float x, int count, auto name, auto chosen, auto pick) {
            px.write(title, x, in.y + gap + fs * 0.8f, colW, dot, cyan, -1);
            const float top = in.y + gap * 2.0f + fs * 1.6f, rowH = Theme::px(30.0f);
            ImGui::SetCursorScreenPos(ImVec2(x, top));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, body);
            ImGui::BeginChild(title, ImVec2(colW, in.w - top - gap), false);
            for (int i = 0; i < count; ++i) {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("row", ImVec2(colW - gap, rowH))) pick(i);
                ImGui::PopID();
                N row = px;
                row.dl = ImGui::GetWindowDrawList();
                row.box(p.x + 1.0f, p.y + 1.0f, colW - gap - 2.0f, rowH - 4.0f, chosen(i) ? red : N::violet, chosen(i));
                std::string word = name(i);
                for (char& l : word) l = static_cast<char>(std::toupper(static_cast<unsigned char>(l)));
                row.write(word, p.x + gap, p.y + rowH * 0.5f - 1.0f, colW - gap * 3.0f, dot, N::white, -1);
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        };
        esqFolder = std::clamp(esqFolder, 0, std::max(0, static_cast<int>(esqFolders.size()) - 1));
        list("FOLDER", in.x + gap, static_cast<int>(esqFolders.size()), [&](int i) { return esqFolders[static_cast<std::size_t>(i)].name; },
             [&](int i) { return i == esqFolder; }, [&](int i) { esqFolder = i; });
        if (!esqFolders.empty()) {
            const auto& banks = esqFolders[static_cast<std::size_t>(esqFolder)].banks;
            list("BANK - TAP TO LOAD INTO INT", in.x + colW + gap * 2.0f, static_cast<int>(banks.size()),
                 [&](int i) { return std::filesystem::path(banks[static_cast<std::size_t>(i)]).stem().string(); },
                 [&](int i) { return banks[static_cast<std::size_t>(i)] == esqLoadedBank; },
                 [&](int i) {   // the bank's 40 programs into the internal memory, the current one played
                     std::ifstream f(banks[static_cast<std::size_t>(i)], std::ios::binary);
                     std::vector<unsigned char> b((std::istreambuf_iterator<char>(f)), {});
                     if (b.size() < 8166) return;
                     std::vector<unsigned char> progs(40 * 102);
                     for (std::size_t k = 0; k < progs.size(); ++k) progs[k] = static_cast<unsigned char>(b[5 + 2 * k] | (b[6 + 2 * k] << 4));
                     machine.writePrograms(0, progs, current);
                     esqLoadedBank = banks[static_cast<std::size_t>(i)];
                 });
        }
        list("INT - TAP TO PLAY", in.x + 2.0f * colW + gap * 3.0f, 40,
             [&](int i) { char n[24]; std::snprintf(n, sizeof n, "%2d  %.6s", i + 1, reinterpret_cast<const char*>(&all[static_cast<std::size_t>(i) * 102])); return std::string(n); },
             [&](int i) { return i == current; }, [&](int i) { setKnob(1, i + 1); });
        return;
    }

    // --- the editor ---------------------------------------------------------------------------
    unsigned char* prog = &all[static_cast<std::size_t>(current) * 102];
    bool changed = false;
    ImU32 hue = cyan;   // of the box being drawn
    float slotW = Theme::px(56.0f);   // what one fader has across, its name included
    // a fader: a dark slot, a cap with a white line
    const auto fader = [&](const char* id, const char* label, ImVec2 p, float h, Field f, int lo, int hi) {
        const float w = slotW - gap;
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(id);
        ImGui::InvisibleButton("f", ImVec2(w, h));
        int v = std::clamp(f.get(prog), lo, hi);
        const widgets::touch::Hold hand = widgets::touch::hold();
        if (hand.held) {
            const float t = std::clamp(1.0f - (hand.pos.y - p.y) / h, 0.0f, 1.0f);
            const int next = lo + static_cast<int>(std::lround(t * (hi - lo)));
            if (next != v) f.set(prog, next), v = next, changed = true;
        }
        ImGui::PopID();
        const float cx = p.x + w * 0.5f, y = p.y + h * (1.0f - static_cast<float>(v - lo) / static_cast<float>(hi - lo));
        const float from = lo < 0 ? p.y + h * 0.5f : p.y + h;
        d->AddRectFilled(ImVec2(cx - 4.0f, p.y), ImVec2(cx + 4.0f, p.y + h), bed);
        px.frame(cx - 4.0f, p.y, 8.0f, h, N::tint(hue, 0.4f), 1.0f);
        d->AddRectFilled(ImVec2(cx - 3.0f, std::min(y, from)), ImVec2(cx + 3.0f, std::max(y, from)), N::tint(hue, 0.7f));
        const float half = std::min(w * 0.5f - 3.0f, Theme::px(17.0f));
        px.box(cx - half, y - Theme::px(8.0f), half * 2.0f, Theme::px(16.0f), hue, hand.held);
        px.line(cx - half + 2.0f, y, cx + half - 2.0f, y, N::white, 2.0f);
        px.write(label, p.x - gap * 0.4f, p.y + h + Theme::px(8.0f) + fs * 0.5f, w + gap * 0.8f, dot, N::mix(hue, N::white, 0.3f));
        px.write(std::to_string(v), p.x - gap * 0.4f, p.y - fs * 0.5f - 3.0f, w + gap * 0.8f, dot, N::white);
        return w + gap;
    };
    // a choice in a little display: tapped forward, its left end back
    const auto display = [&](const char* id, ImVec2 p, float w, Field f, int count, const char* const* names) {
        const float h = Theme::px(30.0f);
        ImGui::PushID(id);
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton("dn", ImVec2(w * 0.3f, h));
        if (ImGui::IsItemClicked()) f.set(prog, (f.get(prog) + count - 1) % count), changed = true;
        ImGui::SetCursorScreenPos(ImVec2(p.x + w * 0.3f, p.y));
        ImGui::InvisibleButton("up", ImVec2(w * 0.7f, h));
        if (ImGui::IsItemClicked()) f.set(prog, (f.get(prog) + 1) % count), changed = true;
        ImGui::PopID();
        px.box(p.x, p.y, w, h, hue);
        px.write("<", p.x, p.y + h * 0.5f, w * 0.2f, dot, hue);
        px.write(names[std::clamp(f.get(prog), 0, count - 1)], p.x + w * 0.2f, p.y + h * 0.5f, w * 0.78f, dot, N::white);
    };
    const auto toggle = [&](const char* id, const char* label, ImVec2 p, Field f) {
        const ImVec2 s(Theme::px(108.0f), Theme::px(24.0f));
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(id);
        ImGui::InvisibleButton("t", ImVec2(s.x, s.y + fs + 4.0f));
        if (ImGui::IsItemClicked()) f.set(prog, f.get(prog) ? 0 : 1), changed = true;
        ImGui::PopID();
        const bool on = f.get(prog) != 0;
        px.box(p.x, p.y, s.x, s.y + fs, hue, on);
        px.write(label, p.x + 2.0f, p.y + (s.y + fs) * 0.5f, s.x - 4.0f, dot, on ? N::white : hue);
    };
    const auto box = [&](const char* title, ImVec2 a, ImVec2 b) {
        const std::string t = title;
        hue = t[0] == 'O' ? N::pink : t[0] == 'F' ? N::green : t[0] == 'D' ? N::orange : t[0] == 'E' ? N::cyan : N::yellow;
        px.box(a.x, a.y, b.x - a.x, b.y - a.y, hue);
        px.write(title, a.x + 4.0f, b.y - fs * 0.9f, b.x - a.x - 8.0f, dot * 1.5f, N::white);
    };

    const float w = in.z - in.x - 2.0f * gap, top = in.y + gap;
    const float rowH = (in.w - in.y - 3.0f * gap) * 0.5f, fh = rowH - Theme::px(110.0f);
    // the top row: the three oscillators, the filter, the amplifier and modes
    const float oscW = w * 0.2f;
    for (int o = 0; o < 3; ++o) {
        const int b = 58 + 10 * o;
        const ImVec2 a(in.x + gap + o * (oscW + gap * 0.5f), top), z(a.x + oscW, top + rowH);
        char title[8];
        std::snprintf(title, sizeof title, "OSC %d", o + 1);
        box(title, a, z);
        ImGui::PushID(o);
        slotW = (oscW - 2.0f * gap) / 6.0f;
        display("wave", ImVec2(a.x + gap, a.y + gap), oscW - 2.0f * gap, Field{b + 5, 0, 6}, 33, waves);
        float x = a.x + gap;
        const float fy = a.y + gap * 2.0f + Theme::px(30.0f) + fs + 4.0f;
        const float fh = rowH - Theme::px(160.0f);   // room under the faders for the sources and the title
        // the semitone as octave and semitone: 36 is octave 0
        {
            const int semi = prog[b];
            unsigned char octave[1] = {static_cast<unsigned char>(semi / 12)}, note[1] = {static_cast<unsigned char>(semi % 12)};
            unsigned char* keep = prog;
            prog = octave;
            x += fader("oct", "OCT", ImVec2(x, fy), fh, Field{0, 0, 7}, 0, 8);
            prog = note;
            x += fader("semi", "SEMI", ImVec2(x, fy), fh, Field{0, 0, 7}, 0, 11);
            prog = keep;
            const int now = std::min(96, octave[0] * 12 + note[0]);
            if (now != semi) prog[b] = static_cast<unsigned char>(now), changed = true;
        }
        x += fader("fine", "FINE", ImVec2(x, fy), fh, Field{b + 1, 3, 5}, 0, 31);
        x += fader("lvl", "LEVEL", ImVec2(x, fy), fh, Field{b + 6, 1, 6}, 0, 63);
        x += fader("fm1", "FM 1", ImVec2(x, fy), fh, Field{b + 3, 1, 7, true}, -63, 63);
        x += fader("am1", "AM 1", ImVec2(x, fy), fh, Field{b + 8, 1, 7, true}, -63, 63);
        toggle("on", "ON", ImVec2(a.x + oscW - Theme::px(114.0f), fy + fh + fs * 2.0f + Theme::px(4.0f)), Field{b + 6, 7, 1});
        display("fms", ImVec2(a.x + gap, fy + fh + fs * 2.0f + Theme::px(4.0f)), Theme::px(104.0f), Field{b + 2, 0, 4}, 16, sources);
        display("ams", ImVec2(a.x + gap + Theme::px(110.0f), fy + fh + fs * 2.0f + Theme::px(4.0f)), Theme::px(104.0f), Field{b + 7, 0, 4}, 16, sources);
        ImGui::PopID();
    }
    {   // the filter
        const ImVec2 a(in.x + gap + 3 * (oscW + gap * 0.5f), top), z(a.x + w * 0.16f, top + rowH);
        box("FILTER", a, z);
        slotW = (z.x - a.x - 2.0f * gap) / 4.0f;
        float x = a.x + gap;
        const float fy = a.y + gap * 2.0f + Theme::px(30.0f) + fs + 4.0f;
        x += fader("freq", "FREQ", ImVec2(x, fy), fh, Field{89, 0, 7}, 0, 127);
        x += fader("res", "RES", ImVec2(x, fy), fh, Field{90, 0, 5}, 0, 31);
        x += fader("kbd", "KYBD", ImVec2(x, fy), fh, Field{94, 1, 6}, 0, 63);
        x += fader("fmod1", "MOD 1", ImVec2(x, fy), fh, Field{92, 0, 7, true}, -63, 63);
        px.write("MOD 1", a.x + gap, a.y + gap + Theme::px(15.0f), slotW * 1.4f, dot, hue, -1);
        display("fsrc", ImVec2(a.x + gap + slotW * 1.4f, a.y + gap), slotW * 2.6f, Field{91, 0, 4}, 16, sources);
    }
    {   // the amplifier, pan and the modes
        const ImVec2 a(in.x + gap + 3 * (oscW + gap * 0.5f) + w * 0.16f + gap * 0.5f, top), z(in.z - gap, top + rowH);
        box("DCA 4  PAN  MODES", a, z);
        float x = a.x + gap;
        const float fy = a.y + gap * 2.0f + Theme::px(30.0f) + fs + 4.0f;
        slotW = Theme::px(64.0f);
        x += fader("dca4", "DCA 4", ImVec2(x, fy), fh, Field{88, 1, 6}, 0, 63);
        x += fader("pan", "PAN", ImVec2(x, fy), fh, Field{100, 4, 4}, 0, 15);
        x += fader("glide", "GLIDE", ImVec2(x, fy), fh, Field{95, 0, 6}, 0, 63);
        const float tx = x + gap;
        const float ty = a.y + gap * 1.5f, down = (rowH - fs * 2.2f - gap) / 4.0f, tw = Theme::px(112.0f);
        const struct { const char *id, *label; Field f; } modes[7] = {{"sync", "SYNC", {89, 7, 1}}, {"am", "AM", {88, 7, 1}}, {"mono", "MONO", {93, 7, 1}}, {"cycle", "CYCLE", {101, 7, 1}},
                                                                      {"rstv", "VC RST", {92, 7, 1}}, {"rste", "ENV RST", {94, 7, 1}}, {"rsto", "OSC RST", {95, 7, 1}}};
        for (int i = 0; i < 7; ++i) toggle(modes[i].id, modes[i].label, ImVec2(tx + static_cast<float>(i % 2) * tw, ty + static_cast<float>(i / 2) * down), modes[i].f);
    }
    // the bottom row: an envelope (chosen) and an LFO (chosen)
    const float by = top + rowH + gap;
    {
        const ImVec2 a(in.x + gap, by), z(in.x + gap + w * 0.62f, by + rowH);
        box("ENVELOPE", a, z);
        for (int e = 0; e < 4; ++e) {
            char n[8];
            std::snprintf(n, sizeof n, "ENV %d", e + 1);
            ImGui::PushID(100 + e);
            if (px.button("env", n, a.x + gap + e * Theme::px(92.0f), a.y + gap, Theme::px(86.0f), Theme::px(30.0f), hue, esqEnv == e, dot)) esqEnv = e;
            ImGui::PopID();
        }
        const int b = 6 + 10 * esqEnv;
        float x = a.x + gap * 2.0f;
        const float fy = a.y + gap * 2.0f + Theme::px(30.0f) + fs + 4.0f;
        ImGui::PushID(200 + esqEnv);
        slotW = Theme::px(44.0f);
        static const char* levels[3] = {"L1", "L2", "L3"};
        static const char* times[4] = {"T1", "T2", "T3", "T4"};
        for (int i = 0; i < 3; ++i) x += fader(levels[i], levels[i], ImVec2(x, fy), fh, Field{b + i, 1, 7, true}, -63, 63);
        for (int i = 0; i < 4; ++i) x += fader(times[i], times[i], ImVec2(x, fy), fh, Field{b + 3 + i, 0, 6}, 0, 63);
        x += gap * 2.0f;
        slotW = Theme::px(104.0f);
        x += fader("vel", "VEL LVL", ImVec2(x, fy), fh, Field{b + 7, 2, 6}, 0, 63);
        x += fader("vatk", "VEL ATK", ImVec2(x, fy), fh, Field{b + 8, 0, 6}, 0, 63);
        x += fader("kbd", "KBD DCY", ImVec2(x, fy), fh, Field{b + 9, 0, 6}, 0, 63);
        ImGui::PopID();
        // the envelope's shape: L1 at T1, L2 at T2, L3 held, released over T4
        const ImVec2 g0(x + gap * 2.0f, fy), g1(z.x - gap, fy + fh);
        if (g1.x - g0.x > Theme::px(80.0f)) {
            d->AddRectFilled(g0, g1, bed);
            const auto lv = [&](int i) { return g1.y - (g1.y - g0.y) * (Field{b + i, 1, 7, true}.get(prog) + 63) / 126.0f; };
            const float span = g1.x - g0.x, unit = span / (63.0f * 4.0f + 40.0f);
            const float zero = g1.y - (g1.y - g0.y) * 0.5f;
            ImVec2 pts[6];
            float px = g0.x;
            pts[0] = ImVec2(px, zero);
            for (int i = 0; i < 3; ++i) px += (Field{b + 3 + i, 0, 6}.get(prog) + 2) * unit, pts[i + 1] = ImVec2(px, lv(i));
            px += 40.0f * unit;
            pts[4] = ImVec2(px, lv(2));
            px += (Field{b + 6, 0, 6}.get(prog) + 2) * unit;
            pts[5] = ImVec2(px, zero);
            d->AddLine(ImVec2(g0.x, zero), ImVec2(g1.x, zero), N::tint(cyan, 0.3f), 1.0f);
            neon.path(pts, 6, cyan, 2.0f, 6.0f);
        }
    }
    {
        const ImVec2 a(in.x + gap + w * 0.62f + gap, by), z(in.z - gap, by + rowH);
        box("LFO", a, z);
        for (int l = 0; l < 3; ++l) {
            char n[8];
            std::snprintf(n, sizeof n, "LFO %d", l + 1);
            ImGui::PushID(300 + l);
            if (px.button("lfo", n, a.x + gap + l * Theme::px(92.0f), a.y + gap, Theme::px(86.0f), Theme::px(30.0f), hue, esqLfo == l, dot)) esqLfo = l;
            ImGui::PopID();
        }
        const int b = 46 + 4 * esqLfo;
        float x = a.x + gap * 2.0f;
        const float fy = a.y + gap * 2.0f + Theme::px(30.0f) + fs + 4.0f;
        ImGui::PushID(400 + esqLfo);
        slotW = Theme::px(68.0f);
        x += fader("freq", "FREQ", ImVec2(x, fy), fh, Field{b, 0, 6}, 0, 63);
        x += fader("l1", "L1", ImVec2(x, fy), fh, Field{b + 1, 0, 6}, 0, 63);
        x += fader("l2", "L2", ImVec2(x, fy), fh, Field{b + 2, 0, 6}, 0, 63);
        x += fader("delay", "DELAY", ImVec2(x, fy), fh, Field{b + 3, 0, 6}, 0, 63);
        display("wave", ImVec2(x + gap, fy), Theme::px(108.0f), Field{b, 6, 2}, 4, lfoWaves);
        toggle("reset", "RESET", ImVec2(x + gap, fy + Theme::px(48.0f)), Field{b + 3, 7, 1});
        toggle("human", "HUMAN", ImVec2(x + gap, fy + Theme::px(104.0f)), Field{b + 3, 6, 1});
        ImGui::PopID();
    }
    if (changed) {   // into the machine's memory, and the program selected again to load it
        std::vector<unsigned char> one(prog, prog + 102);
        machine.writePrograms(current, one, current);
    }
}
