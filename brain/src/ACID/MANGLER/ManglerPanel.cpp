#include "ManglerPanel.hpp"

#include "AUDIO/Engine.hpp"
#include "CELLS/Synths.hpp"
#include "CORE/Parameters.hpp"
#include "MIDI/LiveKeys.hpp"
#include "NOTES/KeyArp.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/Touch.hpp"
#include "UI/Widgets/Typing.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

/// @file ManglerPanel.cpp
/// @brief The MANGLER drawn, written on and played (ManglerPanel.hpp).

namespace {
using N = widgets::Neon;
constexpr float faceWidth = 2000.0f, faceHeight = 770.0f, keysHeight = 230.0f;
constexpr float left = 18.0f, right = 1982.0f;

float ease(float from, float to, float seconds) { return from + (to - from) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime / seconds)); }
/// A letter's own light: what runs, what is turned, numbers, and what joins them.
ImU32 hueOf(char c)
{
    if (c == 't') return N::cyan;
    if (c == 'p') return N::yellow;
    if (c == 'q') return N::orange;
    if (c == 'c') return N::green;
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || c == 'x') return N::white;
    return c == '(' || c == ')' ? N::violet : N::pink;
}
}  // namespace

/// One thing in a group: a knob, or one or two switches over each other.
struct ManglerItem { int control; const char* label; int under = -1; const char* underLabel = ""; };
struct ManglerGroup { const char* name; ImU32 colour; std::vector<ManglerItem> items; };

Parameter* ManglerPanel::p(int control) const { return params.find(synths::owner(synths::mangler, index) + "." + Mangler::spec(control).key); }
int ManglerPanel::sw(int control) const { const Parameter* q = p(control); return q ? q->intValue() : 0; }
float ManglerPanel::value(int control) const { const Parameter* q = p(control); return q ? q->value() : Mangler::spec(control).def; }

// --- the formula -----------------------------------------------------------------------------------------------------
void ManglerPanel::store(const std::string& formula)
{
    const auto v = Mangler::packed(formula);
    for (int k = 0; k < Mangler::textControls; ++k)
        if (Parameter* q = p(Mangler::text + k); q && q->value() != v[static_cast<std::size_t>(k)]) q->set(v[static_cast<std::size_t>(k)]);
}

void ManglerPanel::open()
{
    if (writing) return;
    writing = true;
    was = now;
    cursor = now.size();
}

void ManglerPanel::close(bool keep)
{
    writing = false;
    if (!keep) store(was);   // kept: what was a formula is stored already, what was none is let go
}

void ManglerPanel::type(const std::string& letters)
{
    for (char c : letters) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (!Mangler::writable(c) || now.size() >= static_cast<std::size_t>(Mangler::longest)) continue;
        now.insert(now.begin() + static_cast<std::ptrdiff_t>(cursor), c);
        ++cursor;
    }
}

void ManglerPanel::typed()
{
    using widgets::typing::Key;
    for (const Key& k : widgets::typing::take()) {
        switch (k.kind) {
        case Key::text: type(k.letters); break;
        case Key::back: if (cursor > 0) now.erase(--cursor, 1); break;
        case Key::del: if (cursor < now.size()) now.erase(cursor, 1); break;
        case Key::left: cursor -= cursor > 0 ? 1 : 0; break;
        case Key::right: cursor += cursor < now.size() ? 1 : 0; break;
        case Key::home: cursor = 0; break;
        case Key::end: cursor = now.size(); break;
        case Key::enter: close(true); return;
        case Key::escape: close(false); return;
        }
    }
}

void ManglerPanel::lights()
{
    auto& synth = engine.mangler(index);
    if (static const char* const first = std::getenv("TWONK_MANGLER_PRESET"); first) {   // a picture for the documentation
        static bool done = false;
        if (!std::exchange(done, true)) choosePreset(std::atoi(first));
    }
    if (writing) {
        const std::string before = now;
        typed();
        if (writing && now != before && Mangler::wrong(now, why) == 0) store(now);   // heard as it is written
    }
    if (!writing) {
        now = Mangler::unpacked([this](int k) { return value(Mangler::text + k); });
        if (static const char* const edit = std::getenv("TWONK_MANGLER_EDIT"); edit) {   // the same: open, with this typed
            static bool done = false;
            if (!std::exchange(done, true)) open(), type(edit);
        }
    }
    wrongAt = Mangler::wrong(now, why);
    const float out = std::min(1.0f, std::max(synth.state(cell::stMemory + Mangler::lLeft), synth.state(cell::stMemory + Mangler::lRight)));
    loud = ease(loud, out, out > loud ? 0.02f : 0.15f);
    hz = synth.state(cell::stMemory + Mangler::lHz);
}

void ManglerPanel::formulaBar(float x, float y, float w, float h)
{
    const ImU32 edge = wrongAt ? N::red : writing ? N::white : N::green;
    ui.fill(x, y, w, h, IM_COL32(2, 10, 10, 255));
    // in one line, or in two when it is long
    const int n = static_cast<int>(now.size()), perLine = n > 78 ? Mangler::longest / 2 + 1 : 79, lines = n > 78 ? 2 : 1;
    const float side = 16.0f, head = 22.0f, cell = std::min((w - 2 * side) / static_cast<float>(perLine), 42.0f), lineH = (h - head - 8) / static_cast<float>(lines);
    const int fit = lines == 2 ? perLine : std::max(perLine, 1);
    const float cellW = lines == 1 ? std::min(42.0f, (w - 2 * side) / static_cast<float>(std::max(n + 1, 30))) : cell;
    const float dot = cellW / 6.0f;
    ImGui::SetCursorScreenPos(ui.at(x, y));
    if (widgets::touch::button("formula", ImVec2(ui.across(w), ui.px(h)))) {
        if (!writing) open();
        const ImVec2 m = ui.under(ImGui::GetIO().MousePos);
        const int line = lines == 2 && m.y > y + head + lineH ? 1 : 0;
        cursor = static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround((m.x - x - side) / cellW)) + line * fit, 0, n));
    }
    const auto place = [&](int k) { return ImVec2(x + side + cellW * static_cast<float>(k % fit), y + head + lineH * (static_cast<float>(k / fit) + 0.5f)); };
    for (int k = 0; k < n; ++k) {
        const ImVec2 c = place(k);
        const bool bad = wrongAt && k >= wrongAt - 1;
        ui.write(std::string(1, now[static_cast<std::size_t>(k)]), c.x, c.y, cellW, dot, bad ? N::red : hueOf(now[static_cast<std::size_t>(k)]), -1, now[static_cast<std::size_t>(k)] == 't' ? 3.0f + 8.0f * loud : 0.0f);
    }
    if (writing && std::fmod(ImGui::GetTime(), 0.9) < 0.6) {
        const ImVec2 c = place(static_cast<int>(cursor));
        ui.fill(c.x - dot, c.y - 4.0f * dot, std::max(2.0f, dot * 0.7f), 8.0f * dot, N::white);
    }
    char say[96];
    if (wrongAt) std::snprintf(say, sizeof say, "NOT YET: %s. THE LAST ONE PLAYS ON", n ? why.c_str() : "NOTHING WRITTEN");
    else if (writing) std::snprintf(say, sizeof say, "HEARD AS YOU WRITE  -  T COUNTS, P AND Q ARE THE KNOBS, C IS 0 LEFT AND 1 RIGHT  -  %d OF %d", n, Mangler::longest);
    else std::snprintf(say, sizeof say, "THE FORMULA  -  TAP TO WRITE");
    ui.write(say, x + side, y + 12, w - 2 * side - 240, 2.0f, N::tint(edge, 0.9f), -1);
    std::snprintf(say, sizeof say, "T = %08X", t);
    ui.write(say, x + w - side - 230, y + 12, 230, 2.0f, N::cyan, 1);
    ui.scanlines(x, y, w, h, 0.12f);
    ui.frame(x, y, w, h, edge, 2.0f, writing ? 10.0f : 4.0f);
}

void ManglerPanel::writeKeys(float x, float y, float w, float h)
{
    struct Cap { const char* word; float span; ImU32 colour; };
    static const std::vector<Cap> rows[3] = {
        {{"1", 1, N::white}, {"2", 1, N::white}, {"3", 1, N::white}, {"4", 1, N::white}, {"5", 1, N::white}, {"6", 1, N::white}, {"7", 1, N::white}, {"8", 1, N::white}, {"9", 1, N::white}, {"0", 1, N::white},
         {"T", 1.4f, N::cyan}, {"P", 1.2f, N::yellow}, {"Q", 1.2f, N::orange}, {"C", 1.2f, N::green}, {"BACK", 2, N::red}},
        {{"+", 1, N::pink}, {"-", 1, N::pink}, {"*", 1, N::pink}, {"/", 1, N::pink}, {"%", 1, N::pink}, {"&", 1, N::pink}, {"|", 1, N::pink}, {"^", 1, N::pink}, {"~", 1, N::pink}, {"<", 1, N::pink}, {">", 1, N::pink},
         {"<<", 1.2f, N::pink}, {">>", 1.2f, N::pink}, {"(", 1.2f, N::violet}, {")", 1.2f, N::violet}, {"SPACE", 1.2f, N::dim}},
        {{"T*(", 1.3f, N::cyan}, {"T>>", 1.3f, N::cyan}, {"&T>>", 1.3f, N::cyan}, {"|T>>", 1.3f, N::cyan}, {"&63", 1.3f, N::white}, {"%256", 1.3f, N::white}, {"<", 1.3f, N::blue}, {">", 1.3f, N::blue}, {"CLEAR", 1.8f, N::red}, {"AS IT WAS", 2.2f, N::orange}, {"DONE", 2.5f, N::green}}};
    const float gap = 6.0f, rowH = (h - 2 * gap) / 3.0f;
    for (int r = 0; r < 3; ++r) {
        float spans = 0.0f;
        for (const Cap& c : rows[r]) spans += c.span;
        const float unit = (w - gap * static_cast<float>(rows[r].size() - 1)) / spans;
        float at = x;
        for (std::size_t k = 0; k < rows[r].size(); ++k) {
            const Cap& c = rows[r][k];
            const float cw = unit * c.span, cy = y + static_cast<float>(r) * (rowH + gap);
            const std::string word = c.word;
            const bool arrow = r == 2 && (word == "<" || word == ">");
            ImGui::PushID(r * 32 + static_cast<int>(k));
            const bool hit = ui.button("cap", arrow ? "" : word, at, cy, cw, rowH, c.colour, word == "DONE", word.size() > 2 ? 3.0f : 4.0f);
            ImGui::PopID();
            if (arrow) ui.write(word == "<" ? "<- " : " ->", at, cy + rowH * 0.5f, cw, 4.0f, c.colour);
            at += cw + gap;
            if (!hit) continue;
            const std::string before = now;
            if (arrow) cursor = word == "<" ? cursor - (cursor > 0 ? 1 : 0) : std::min(cursor + 1, now.size());
            else if (word == "BACK") { if (cursor > 0) now.erase(--cursor, 1); }
            else if (word == "CLEAR") now.clear(), cursor = 0;
            else if (word == "AS IT WAS") now = was, cursor = now.size();
            else if (word == "DONE") { close(true); return; }
            else type(word == "SPACE" ? " " : word);
            if (now != before && Mangler::wrong(now, why) == 0) store(now);
        }
    }
}

// --- the pictures ----------------------------------------------------------------------------------------------------
void ManglerPanel::tube(float x, float y, float w, float h)
{
    ui.fill(x, y, w, h, IM_COL32(3, 5, 16, 255));
    for (int k = 1; k < 8; ++k) ui.line(x + w * static_cast<float>(k) / 8.0f, y, x + w * static_cast<float>(k) / 8.0f, y + h, N::tint(N::blue, 0.16f), 1.0f);
    for (int k = 1; k < 4; ++k) ui.line(x, y + h * static_cast<float>(k) / 4.0f, x + w, y + h * static_cast<float>(k) / 4.0f, N::tint(N::blue, k == 2 ? 0.4f : 0.16f), 1.0f);
    constexpr int shown = 512;
    if (const auto* v = static_cast<const Mangler::View*>(engine.mangler(index).extra())) {
        constexpr std::uint32_t size = Mangler::View::size;
        const std::uint32_t end = v->written.load(std::memory_order_acquire);
        t = v->t.load(std::memory_order_relaxed);
        const auto at = [&](const auto& side, std::uint32_t k) { return static_cast<float>(side[k % size].load(std::memory_order_relaxed)) / 128.0f; };
        if (end > size) {
            // from where it goes up through its middle, so that a steady wave stands
            std::uint32_t from = end - shown;
            for (std::uint32_t k = end - shown; k > end - shown - 900; --k)
                if (at(v->left, k - 1) < 0.0f && at(v->left, k) >= 0.0f) { from = k; break; }
            bool two = false;
            for (std::uint32_t k = 0; k < shown && !two; k += 7) two = std::fabs(at(v->left, from + k) - at(v->right, from + k)) > 0.02f;
            ImVec2 q[shown];
            for (int side = two ? 1 : 0; side >= 0; --side) {
                for (std::uint32_t k = 0; k < shown; ++k)
                    q[k] = ui.at(x + 6 + (w - 12) * static_cast<float>(k) / (shown - 1), y + h * 0.5f - (h * 0.5f - 10) * (side ? at(v->right, from + k) : at(v->left, from + k)));
                ui.path(q, shown, side ? N::tint(N::pink, 0.75f) : N::green, 2.0f, side ? 3.0f : 6.0f);
            }
        }
    }
    char say[40];
    if (hz > 0.0f) {
        static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const int note = static_cast<int>(std::lround(69.0f + 12.0f * std::log2(hz / 440.0f)));
        std::snprintf(say, sizeof say, "%s%d  %.0f HZ", names[(note % 12 + 12) % 12], note / 12 - 1, static_cast<double>(hz));
    } else std::snprintf(say, sizeof say, "NO ONE NOTE");
    ui.write(say, x + w - 262, y + 14, 250, 2.0f, hz > 0.0f ? N::yellow : N::dim, 1);
    ui.write("WHAT COMES OUT", x + 12, y + 14, 300, 2.0f, N::tint(N::green, 0.8f), -1);
    ui.scanlines(x, y, w, h, 0.12f);
    ui.frame(x, y, w, h, N::green, 2.0f, 4.0f);
}

void ManglerPanel::map(float x, float y, float w, float h)
{
    constexpr int columns = 64, rows = 32;   // 256 of t a column, two seconds of it at 8 kHz
    const std::uint32_t page = t >> 14;
    const int pNow = Mangler::byte(value(Mangler::p)), qNow = Mangler::byte(value(Mangler::q));
    const std::string what = now + " " + std::to_string(pNow) + " " + std::to_string(qNow) + " " + std::to_string(page);
    if (what != mappedOf && wrongAt == 0) mappedOf = what, mapped = Mangler::drawn(now, pNow, qNow, 0, page << 14, 8, columns * rows);
    ui.fill(x, y, w, h, IM_COL32(3, 5, 16, 255));
    const float top = y + 24, mapH = h - 30, cw = (w - 12) / columns, rh = mapH / rows;
    const int here = static_cast<int>(t >> 8 & (columns - 1));
    if (mapped.size() == columns * rows)
        for (int c = 0; c < columns; ++c)
            for (int r = 0; r < rows;) {
                const auto shade = [&](int k) { return mapped[static_cast<std::size_t>(c * rows + k)] >> 5; };
                int e = r + 1;
                while (e < rows && shade(e) == shade(r)) ++e;
                if (const int s = shade(r); s > 0) {
                    const float f = static_cast<float>(s) / 7.0f;
                    ui.fill(x + 6 + cw * static_cast<float>(c), top + rh * static_cast<float>(r), cw + 0.4f, rh * static_cast<float>(e - r), N::tint(N::mix(N::violet, c == here ? N::white : N::cyan, f), (c == here ? 0.5f : 0.15f) + 0.6f * f));
                }
                r = e;
            }
    ui.line(x + 6 + cw * (static_cast<float>(here) + 0.5f), top, x + 6 + cw * (static_cast<float>(here) + 0.5f), top + mapH, N::tint(N::yellow, 0.8f), 2.0f, 5.0f);
    ui.write("ITS BYTES: 256 OF T A COLUMN", x + 12, y + 14, w - 24, 2.0f, N::tint(N::cyan, 0.8f), -1);
    ui.frame(x, y, w, h, N::cyan, 2.0f, 4.0f);
}

// --- the knobs -------------------------------------------------------------------------------------------------------
void ManglerPanel::dial(int control, const char* label, float x, float y, float r, ImU32 colour, float room)
{
    Parameter* q = p(control);
    if (!q) return;
    float v = q->value();
    ImGui::PushID(control);
    if (ui.knob("k", label, Mangler::valueText(control, v), x, y, r, colour, v, q->defaultValue(), room)) q->set(v);
    ImGui::PopID();
}

void ManglerPanel::pick(int control, const char* label, float x, float y, float w, float h, ImU32 colour)
{
    Parameter* q = p(control);
    if (!q) return;
    const int n = std::max(2, Mangler::spec(control).positions), v = std::clamp(q->intValue(), 0, n - 1);
    ui.write(label, x - 2, y - 11, w + 4, 2.0f, N::tint(N::white, 0.85f));
    ImGui::PushID(control);
    const std::string word = Mangler::positionName(control, v);
    if (n <= 3) {
        if (ui.button("p", word, x, y, w, h, colour, n == 2 && v == 1, 2.0f)) q->set(static_cast<float>((v + 1) % n));
    } else if (const int by = ui.stepper("p", word, x, y, w, h, colour, 2.0f)) q->set(static_cast<float>(std::clamp(v + by, 0, n - 1)));
    ImGui::PopID();
}

void ManglerPanel::row(float y, const std::vector<ManglerGroup>& groups)
{
    constexpr float h = 152.0f, gap = 8.0f, pad = 8.0f;
    const auto wants = [](const ManglerItem& i) { return Mangler::spec(i.control).positions == 0 ? 92.0f : Mangler::spec(i.control).positions <= 3 && (i.under < 0 || Mangler::spec(i.under).positions <= 3) ? 108.0f : 132.0f; };
    float units = 0.0f;
    for (const ManglerGroup& g : groups)
        for (const ManglerItem& i : g.items) units += wants(i);
    const float scale = (right - left - gap * static_cast<float>(groups.size() - 1) - 2 * pad * static_cast<float>(groups.size())) / units;
    float x = left;
    for (const ManglerGroup& g : groups) {
        float w = 2 * pad;
        for (const ManglerItem& i : g.items) w += wants(i) * scale;
        ui.group(g.name, x, y, w, h, g.colour);
        float at = x + pad;
        for (const ManglerItem& i : g.items) {
            const float iw = wants(i) * scale;
            if (Mangler::spec(i.control).positions == 0) dial(i.control, i.label, at + iw * 0.5f, y + 84, 29, g.colour, iw - 2);
            else {
                pick(i.control, i.label, at + 4, y + (i.under < 0 ? 66.0f : 42.0f), iw - 8, 36, g.colour);
                if (i.under >= 0) pick(i.under, i.underLabel, at + 4, y + 106, iw - 8, 36, g.colour);
            }
            at += iw;
        }
        x += w + gap;
    }
}

void ManglerPanel::knobs()
{
    using M = Mangler;
    static const std::vector<ManglerGroup> upper = {
        {"T RUNS", N::cyan, {{M::rate, "RATE", M::smooth, "SMOOTH"}, {M::clock, "CLOCK", M::restart, "RESTART"}, {M::speed, "SPEED", M::octave, "OCTAVE"}}},
        {"PITCH", N::blue, {{M::shift, "SHIFT", M::snap, "SNAP"}}},
        {"OCTAVES BELOW", N::violet, {{M::sub, "FROM", M::subOct, "OCTAVES"}, {M::subMix, "MIX"}}},
        {"FM OF T", N::pink, {{M::fm, "DEPTH"}, {M::fmHz, "RATE"}, {M::fmTrack, "FOLLOWS"}}},
        {"KEYS", N::green, {{M::keysAs, "THEY ARE", -1, ""}, {M::attack, "ATTACK"}, {M::release, "RELEASE"}, {M::glide, "GLIDE"}}},
        {"SPACE", N::yellow, {{M::width, "WIDTH"}, {M::haas, "R LATER"}, {M::pan, "PAN"}}},
    };
    static const std::vector<ManglerGroup> under = {
        {"SHAPER", N::red, {{M::shape, "CURVE"}, {M::drive, "DRIVE"}}},
        {"FILTER", N::orange, {{M::filter, "KIND", M::track, "FOLLOWS"}, {M::cutoff, "CUTOFF"}, {M::res, "RESO"}, {M::envTo, "ENV"}, {M::envDecay, "DECAY"}}},
        {"RING", N::yellow, {{M::ring, "MIX"}, {M::ringHz, "RATE"}, {M::ringTrack, "FOLLOWS"}}},
        {"COMPRESSOR", N::green, {{M::comp, "POWER", M::ratio, "RATIO"}, {M::threshold, "THRESH"}, {M::attackMs, "ATTACK", M::releaseMs, "RELEASE"}, {M::makeup, "MAKEUP"}}},
        {"CRUSH", N::pink, {{M::decimate, "RATE", M::bits, "DEPTH"}}},
    };
    row(456, upper);
    row(614, under);
}

// --- the sounds ------------------------------------------------------------------------------------------------------
void ManglerPanel::choosePreset(int k)
{
    const auto& list = Mangler::presets();
    preset = (k + static_cast<int>(list.size())) % static_cast<int>(list.size());
    for (int c = 0; c < Mangler::volume; ++c) {
        float v = Mangler::spec(c).def;
        for (const auto& [control, to] : list[static_cast<std::size_t>(preset)].values)
            if (control == c) v = to;
        if (Parameter* q = p(c); q && q->value() != v) q->set(v);
    }
    writing = false;
}

void ManglerPanel::presetBar(float x, float y, float w, float h)
{
    // the one its knobs are at, else the one it started from
    const auto& list = Mangler::presets();
    std::array<float, Mangler::volume> at{};
    for (int c = 0; c < Mangler::volume; ++c) at[static_cast<std::size_t>(c)] = value(c);
    const auto is = [&](const Mangler::Preset& one) {
        for (int c = Mangler::volume - 1; c >= 0; --c) {
            float v = Mangler::spec(c).def;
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

void ManglerPanel::head()
{
    // the name, which will not hold still
    const float time = static_cast<float>(std::fmod(ImGui::GetTime(), 3600.0));
    const int first = ui.dl->VtxBuffer.Size;
    ui.torn("MANGLER", left + 4, 34, 330, 7.0f, N::white, 2.5f + 6.0f * loud * loud, -1);
    const bool shock = N::share(static_cast<int>(time * 9.0f) + 77) > 0.96f || loud > 0.9f;
    if (shock)
        for (int k = first; k < ui.dl->VtxBuffer.Size; ++k) {
            ImVec2& v = ui.dl->VtxBuffer[k].pos;
            const int band = static_cast<int>(ui.under(v).y / 7.0f);
            if (const float s = N::share(band * 3 + static_cast<int>(time * 18.0f)); s > 0.6f) v.x += (s - 0.8f) * ui.px(70.0f);
        }
    ui.write("BYTEBEAT", left + 4, 66, 330, 2.0f, N::orange, -1);
    presetBar(360, 12, 720, 60);

    // the loop: waits for its beat, then goes round
    const float state = engine.mangler(index).state(cell::stMemory + Mangler::lLooping), where = engine.mangler(index).state(cell::stMemory + Mangler::lLoopAt);
    Parameter* q = p(Mangler::loop);
    const bool on = q && q->boolValue(), blink = state > 0.5f && state < 1.5f && std::fmod(time, 0.3f) < 0.15f;
    if (ui.button("loop", state > 1.5f ? "LOOPING" : on ? "WAITS" : "LOOP", 1104, 12, 170, 60, N::green, on && !blink, 3.0f) && q) q->set(on ? 0.0f : 1.0f);
    if (state > 1.5f) ui.fill(1108, 62, 162 * where, 6, N::green);
    pick(Mangler::loopLength, "ITS LENGTH", 1292, 32, 150, 40, N::green);
    pick(Mangler::quant, "ON BEAT", 1458, 32, 130, 40, N::green);
    // the level
    constexpr int lamps = 14;
    for (int k = 0; k < lamps; ++k) ui.fill(1620 + 15.0f * static_cast<float>(k), 30, 11, 30, N::tint(k > 11 ? N::red : k > 8 ? N::yellow : N::green, loud > static_cast<float>(k) / lamps ? 0.95f : 0.13f));
    dial(Mangler::volume, "", 1890, 40, 22, N::orange, 1);
    ui.write("VOL", 1924, 30, 70, 2.0f, N::tint(N::white, 0.85f), -1);
    ui.write(Mangler::valueText(Mangler::volume, value(Mangler::volume)), 1924, 52, 70, 2.0f, N::orange, -1);
}

// --- the face --------------------------------------------------------------------------------------------------------
void ManglerPanel::face(float height, bool keysShown)
{
    lights();
    ui.fill(0, 0, faceWidth, keysShown ? height : faceHeight, N::night);
    ui.frame(4, 4, faceWidth - 8, (keysShown ? height : faceHeight) - 8, N::tint(N::green, 0.6f));
    head();
    formulaBar(left, 84, right - left, 104);
    tube(left, 198, 920, 246);
    map(left + 930, 198, 640, 246);
    // the two it is turned by
    ui.group("IN THE FORMULA", left + 1580, 198, right - left - 1580, 246, N::yellow);
    dial(Mangler::p, "P", left + 1580 + 98, 324, 58, N::yellow, 180);
    dial(Mangler::q, "Q", left + 1580 + 286, 324, 58, N::orange, 180);
    knobs();
    if (!keysShown) return;
    if (writing) writeKeys(left, faceHeight, right - left, keysHeight - 12);
    else keyboard(8, faceHeight + 4, faceWidth - 16, keysHeight - 10);
}

void ManglerPanel::keyboard(float x, float y, float w, float h)
{
    View::LiveTarget me;
    me.kind = View::LiveTarget::instrument;
    me.target = Seq1601::synthTarget(synths::mangler, index);
    KeyArp& arp = KeyArp::of(me.target);
    std::bitset<128> lit = live::playing(me) ? live::heldNotes() : std::bitset<128>();
    widgets::arpKeyboard("keys", ui.at(x, y), ImVec2(ui.across(w), ui.px(h)), keys, lit, arp);
    auto& synth = engine.mangler(index);
    const int down = arp.takes() ? -1 : keys.pointer;   // the arp plays the keys
    if (down == heldKey) return;
    if (down >= 0) synth.noteOn(down, 100);   // the new key first: a slide keeps the gate
    if (heldKey >= 0) synth.noteOff(heldKey);
    heldKey = down;
}

void ManglerPanel::draw(ImVec2 pos, ImVec2 size, bool seq)
{
    ImGui::PushID("mangler");
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), N::night);
    if ((!seq || writing) && heldKey >= 0 && (seq || writing)) engine.mangler(index).noteOff(std::exchange(heldKey, -1));
    if (!seq || writing) {   // the letters lie where the keys or the steps were
        ui.fit(pos, size, faceWidth, faceHeight + keysHeight);
        face(faceHeight + keysHeight, true);
    } else {
        if (heldKey >= 0) engine.mangler(index).noteOff(std::exchange(heldKey, -1));
        constexpr float seqWidth = NeonSteps<Mangler>::width, seqHeight = NeonSteps<Mangler>::height;
        const float gap = 6.0f, under = std::min(size.x * seqHeight / seqWidth, size.y * 0.42f), above = size.y - under - gap;
        const float whole = std::max(faceWidth, size.x / (above / faceHeight));
        ui.fit(pos, ImVec2(size.x, above), whole, faceHeight);
        ui.stretch(0, whole / faceWidth);
        face(faceHeight, false);
        lower.draw(engine.mangler(index), params, synths::owner(synths::mangler, index), ImVec2(pos.x, pos.y + size.y - under), ImVec2(size.x, under), N::green);
    }
    ImGui::PopID();
}
