#include "PolySeqView.hpp"

#include "NOTES/KeyArp.hpp"
#include "NOTES/RecordStrip.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "CELLS/Synths.hpp"
#include "UI/Theme.hpp"
#include "UI/View.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

/// @file PolySeqView.cpp
/// @brief The keyboard and the step sequencer under a POLY synth drawn.

namespace {
using N = widgets::Neon;
constexpr float W = 2000.0f;
constexpr ImU32 laneHues[PolySeq::lanes] = {N::pink, N::cyan, N::yellow, N::green};
struct Chord { const char* name; std::array<int, 4> notes; };   // -1: none
constexpr Chord chords[] = {{"ONE KEY", {0, -1, -1, -1}}, {"MAJOR", {0, 4, 7, -1}}, {"MINOR", {0, 3, 7, -1}}, {"SEVENTH", {0, 4, 7, 10}}, {"MAJ 7", {0, 4, 7, 11}},
                            {"MIN 7", {0, 3, 7, 10}}, {"MIN 9", {0, 3, 10, 14}}, {"SUS 2", {0, 2, 7, -1}}, {"SUS 4", {0, 5, 7, -1}}, {"DIM 7", {0, 3, 6, 9}},
                            {"AUG", {0, 4, 8, -1}}, {"SIXTH", {0, 4, 7, 9}}, {"FIFTH", {0, 7, 12, -1}}, {"OCTAVE", {0, 12, -1, -1}}};
constexpr int chordCount = static_cast<int>(sizeof chords / sizeof chords[0]);
std::string noteName(int n)
{
    static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(names[(n % 12 + 12) % 12]) + std::to_string(n / 12 - 1);
}
}  // namespace

PolySeqView::Seat PolySeqView::device(int index)
{
    Seat s;
    s.id = index, s.seq = &PolySeq::of(index), s.owner = PolySeq::owner(index);
    s.plays.kind = View::LiveTarget::instrument;
    s.plays.target = PolySeq::target(index);
    return s;
}

// --- the keys ---------------------------------------------------------------------------------------------
void PolySeqView::play(int index, const std::bitset<128>& now)
{
    if (on != index) release();
    on = index;
    for (int n = 0; n < 128; ++n) {
        const std::size_t k = static_cast<std::size_t>(n);
        if (now[k] == down[k]) continue;
        const unsigned char bytes[3] = {static_cast<unsigned char>(now[k] ? 0x90 : 0x80), static_cast<unsigned char>(n), static_cast<unsigned char>(now[k] ? velocity : 0)};
        send(index, bytes, 3);
    }
    down = now;
}
void PolySeqView::release()
{
    if (on >= 0 && down.any()) play(on, {});
    down.reset();
    heldBefore.reset();
}

void PolySeqView::drawKeys(int index, ImVec2 pos, ImVec2 size)
{
    if (on != index) release(), on = index;
    seat = find(index);
    ImGui::PushID("polykeys");
    widgets::Keyboard& kb = boards[index];
    kb.whites = 22, kb.chord = true;
    const View::LiveTarget& me = seat.plays;
    KeyArp& arp = KeyArp::of(me.target);
    float &p = turned[index].pitch, &m = turned[index].mod;
    const bool bent = live::follow(follow, me, &p, &m);
    const float gap = Theme::px(6.0f), w = Theme::px(46.0f);
    if (wheels && widgets::wheel("pitch", pos, ImVec2(w, size.y), p, !bent, "PITCH", Theme::ink(Theme::textAlpha))) {
        const int v = std::clamp(static_cast<int>(std::lround(p * 16383.0f)), 0, 16383);
        const unsigned char bytes[3] = {0xE0, static_cast<unsigned char>(v & 0x7F), static_cast<unsigned char>(v >> 7)};
        send(index, bytes, 3);
    }
    if (wheels && widgets::wheel("mod", ImVec2(pos.x + w + gap, pos.y), ImVec2(w, size.y), m, false, "MOD", Theme::ink(Theme::textAlpha))) {
        const unsigned char bytes[3] = {0xB0, 1, static_cast<unsigned char>(std::clamp(static_cast<int>(std::lround(m * 127.0f)), 0, 127))};
        send(index, bytes, 3);
    }
    const float x = wheels ? 2.0f * (w + gap) + gap : 0.0f;
    const widgets::KeyboardResult r = widgets::arpKeyboard("keys", ImVec2(pos.x + x, pos.y + Theme::px(3.0f)), ImVec2(size.x - x - Theme::px(3.0f), size.y - Theme::px(3.0f)), kb,
                                                           live::playing(me) ? live::heldNotes() : std::bitset<128>(), arp);
    play(index, arp.takes() ? std::bitset<128>() : r.held);   // the arp plays the keys
    ImGui::PopID();
}

// --- the sequencer ------------------------------------------------------------------------------------------
void PolySeqView::keep(const PolySeq& seq)
{
    auto& u = hand().undo;
    if (!u.empty() && u.back() == seq.notes()) return;
    if (u.size() >= 32) u.erase(u.begin());
    u.push_back(seq.notes());
}

void PolySeqView::select(const PolySeq& seq, int step)
{
    Hand& h = hand();
    h.from = h.to = std::clamp(step, 0, seq.length - 1);
    for (const auto& lane : seq.notes())
        if (const PolySeq::Note& n = lane[static_cast<std::size_t>(h.from)]; n.pitch >= 0) h.to = std::max(h.to, std::min(seq.length - 1, h.from + n.length - 1));
    if (h.from < h.first || h.from >= h.first + h.view) h.first = h.from / h.view * h.view;
    if (const auto p = seq.pitchesAt(h.from); !p.empty()) {   // its chord in sight on the keys
        widgets::Keyboard& kb = boards[on];
        const int low = 12 * (kb.octave + 1), high = low + 12 * (kb.whites / 7);
        if (p.front() < low || p.back() > high) kb.follow = p.front() < low ? p.front() : p.back();
    }
}

std::vector<int> PolySeqView::chord(int root) const
{
    std::vector<int> out;
    for (const int n : chords[static_cast<std::size_t>(chordKind)].notes)
        if (n >= 0) out.push_back(root + n);
    for (int k = 0; k < inversion && out.size() > 1; ++k) out.push_back(out.front() + 12), out.erase(out.begin());
    out.erase(std::remove_if(out.begin(), out.end(), [](int n) { return n > 127; }), out.end());
    return out;
}

void PolySeqView::toolbar(PolySeq& seq, bool& full)
{
    Hand& h = hand();
    float x = 8.0f;
    constexpr float y = 6.0f, height = 46.0f, gap = 6.0f;
    const auto next = [&](float w) { const float at = x; x += w + gap; return at; };
    if (!seat.clip && ui.button("play", seq.run ? "PLAYING" : "PLAY", next(170), y, 170, height, N::green, seq.run, 3.5f)) seq.run = !seq.run;
    if (!seat.clip && ui.button("always", seq.always ? "ALWAYS" : "TRANSPORT", next(160), y, 160, height, N::orange, seq.always, 2.5f)) seq.always = !seq.always;
    if (const int by = ui.stepper("division", KeyArp::divisionName(seq.division), next(200), y, 200, height, N::cyan, 3.0f))
        seq.division = std::clamp(seq.division + by, 0, KeyArp::divisionCount - 1);
    // the length: a step less, 16 32 48 64, a step more
    if (ui.button("shorter", "-", next(46), y, 46, height, N::yellow, false, 4.0f)) seq.length = std::max(1, seq.length - 1);
    if (ui.button("length", std::to_string(seq.length) + " STEPS", next(168), y, 168, height, N::yellow, false, 3.0f)) seq.length = seq.length >= 64 ? 16 : (seq.length / 16 + 1) * 16;
    if (ui.button("longer", "+", next(46), y, 46, height, N::yellow, false, 4.0f)) seq.length = std::min(PolySeq::maxSteps, seq.length + 1);
    h.from = std::min(h.from, seq.length - 1), h.to = std::clamp(h.to, h.from, seq.length - 1);
    // what is shown
    if (ui.button("view", "SEE " + std::to_string(h.view), next(116), y, 116, height, N::blue, false, 2.5f)) h.view = h.view >= 64 ? 16 : h.view * 2;
    h.first = std::clamp(h.first / h.view * h.view, 0, (seq.length - 1) / h.view * h.view);
    const int pages = (seq.length + h.view - 1) / h.view, page = h.first / h.view;
    if (const int by = ui.stepper("page", std::to_string(page + 1) + " OF " + std::to_string(pages), next(190), y, 190, height, N::blue, 2.5f)) {
        h.first = std::clamp(page + by, 0, pages - 1) * h.view;
        following = false;
    }
    if (ui.button("follow", "FOLLOW", next(106), y, 106, height, N::blue, following, 2.5f)) following = !following;
    if (following && seq.heard() >= 0.0 && drag == Drag::none) h.first = static_cast<int>(seq.heard()) / h.view * h.view;
    if (const int by = ui.stepper("way", PolySeq::directionName(seq.direction), next(210), y, 210, height, N::violet, 2.5f))
        seq.direction = (seq.direction + by + PolySeq::directions) % PolySeq::directions;
    {
        char word[24];
        std::snprintf(word, sizeof word, seq.gate >= 0.995f ? "GATE FULL" : "GATE %.0f%%", static_cast<double>(seq.gate * 100.0f));
        float v = seq.gate;
        if (ui.bar("gate", word, next(166), y, 166, height, N::pink, v)) seq.gate = std::max(0.05f, v);
    }
    if (ui.button("undo", "UNDO", next(96), y, 96, height, N::red, false, 2.5f, !h.undo.empty())) {
        seq.setNotes(h.undo.back());
        h.undo.pop_back();
    }
    if (!seat.clip && ui.button("full", full ? "PANEL" : "FULL", x, y, W - 8.0f - x, height, N::white, full, 2.5f)) full = !full;
}

void PolySeqView::editRow(PolySeq& seq)
{
    Hand& h = hand();
    float x = 8.0f;
    constexpr float y = 58.0f, height = 46.0f, gap = 6.0f;
    const auto next = [&](float w) { const float at = x; x += w + gap; return at; };
    const int range = h.to - h.from + 1;
    const std::vector<int> here = seq.pitchesAt(h.from);
    if (ui.button("write", write ? "WRITE" : "LISTEN", next(110), y, 110, height, N::red, write, 2.5f)) write = !write;
    if (ui.button("back", "<", next(46), y, 46, height, N::white, false, 4.0f)) select(seq, (h.from + seq.length - 1) % seq.length);
    {   // which step, and the notes on it
        const float at = next(178);
        ui.box(at, y, 178, height, N::white);
        ui.write("STEP " + std::to_string(h.from + 1), at + 6, y + 15, 166, 3.0f, N::white);
        std::string names;
        for (const int n : here) names += (names.empty() ? "" : " ") + noteName(n);
        ui.write(names.empty() ? "EMPTY" : names, at + 6, y + 35, 166, 2.0f, names.empty() ? N::dim : N::green);
    }
    if (ui.button("on", ">", next(46), y, 46, height, N::white, false, 4.0f)) select(seq, (h.from + 1) % seq.length);
    // how long what is written lasts: the chosen steps, and the notes on them
    const auto lasts = [&](int to) {
        h.to = std::clamp(to, h.from, seq.length - 1);
        if (here.empty()) return;
        keep(seq);
        for (const int p : here)
            if (const int l = seq.find(h.from, p); l >= 0) seq.setLength(l, h.from, h.to - h.from + 1);
    };
    if (ui.button("less", "-", next(46), y, 46, height, N::yellow, false, 4.0f)) lasts(h.to - 1);
    {
        const float at = next(150);
        ui.box(at, y, 150, height, N::yellow);
        ui.write("LASTS", at + 6, y + 13, 138, 2.0f, N::yellow);
        ui.write(std::to_string(range) + (range == 1 ? " STEP" : " STEPS"), at + 6, y + 32, 138, 2.5f, N::white);
    }
    if (ui.button("more", "+", next(46), y, 46, height, N::yellow, false, 4.0f)) lasts(h.to + 1);
    if (const int by = ui.stepper("chord", chords[static_cast<std::size_t>(chordKind)].name, next(200), y, 200, height, N::cyan, 2.5f)) chordKind = (chordKind + by + chordCount) % chordCount;
    if (ui.button("inversion", "INV " + std::to_string(inversion), next(84), y, 84, height, N::cyan, inversion > 0, 2.5f, chordKind > 0)) inversion = (inversion + 1) % 4;
    {
        float v = static_cast<float>(velocity) / 127.0f;
        if (!here.empty() && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
            if (const int l = seq.find(h.from, here.front()); l >= 0) velocity = seq.notes()[static_cast<std::size_t>(l)][static_cast<std::size_t>(h.from)].velocity;
        const bool struck = ui.bar("velocity", "VEL " + std::to_string(velocity), next(150), y, 150, height, N::orange, v);
        if (ImGui::IsItemActivated() && !here.empty()) keep(seq);
        if (struck) {
            velocity = std::clamp(static_cast<int>(std::lround(v * 127.0f)), 1, 127);
            PolySeq::Grid g = seq.notes();
            for (auto& lane : g)
                if (PolySeq::Note& n = lane[static_cast<std::size_t>(h.from)]; n.pitch >= 0) n.velocity = velocity;
            seq.setNotes(g);
        }
    }
    static constexpr struct { const char* name; int by; } shifts[4] = {{"-12", -12}, {"-1", -1}, {"+1", 1}, {"+12", 12}};
    for (const auto& s : shifts)
        if (ui.button(s.name, s.name, next(58), y, 58, height, N::violet, false, 2.0f)) keep(seq), seq.shiftPitch(h.from, h.to, s.by);
    if (ui.button("delete", "DELETE", next(96), y, 96, height, N::red, false, 2.0f)) {
        keep(seq);
        for (int s = h.from; s <= h.to; ++s) seq.clearStep(s);
    }
    if (ui.button("copy", "COPY", next(78), y, 78, height, N::blue, false, 2.0f)) clip = seq.copy(h.from, h.to), clipSteps = range;
    if (ui.button("paste", "PASTE", next(82), y, 82, height, N::blue, false, 2.0f, clipSteps > 0)) {
        keep(seq);
        seq.paste(clip, clipSteps, h.from);
        const int past = h.from + clipSteps;   // and on, to paste again
        select(seq, past < seq.length ? past : h.from);
    }
    if (ui.button("double", "X2", next(58), y, 58, height, N::blue, false, 2.5f, seq.length * 2 <= PolySeq::maxSteps)) keep(seq), seq.twice();
    const double now = ImGui::GetTime();
    if (ui.button("clear", now < sure ? "SURE?" : "CLEAR", next(82), y, 82, height, N::red, now < sure, 2.0f, !seq.empty())) {
        if (now < sure) keep(seq), seq.setNotes({}), sure = 0.0;
        else sure = now + 2.0;
    }
    if (ui.button("link", "LINK", next(76), y, 76, height, N::green, link, 2.0f)) link = !link;
    if (ui.button("next", "NEXT", x, y, W - 8.0f - x, height, N::green, this->next, 2.0f)) this->next = !this->next;
}

void PolySeqView::grid(PolySeq& seq, float top, float height, bool full)
{
    Hand& h = hand();
    const float x0 = 8.0f, width = W - 16.0f, cell = width / static_cast<float>(h.view), ruler = full ? 40.0f : 30.0f, laneH = (height - ruler - 4.0f) / PolySeq::lanes, y0 = top + ruler + 4.0f;
    const auto stepAt = [&](float x) { return std::clamp(h.first + static_cast<int>(std::floor((x - x0) / cell)), 0, seq.length - 1); };
    const auto xOf = [&](int s) { return x0 + static_cast<float>(s - h.first) * cell; };
    const ImVec2 mouse = ui.under(ImGui::GetIO().MousePos);

    // the ruler: a tap chooses a step, a drag how many
    ImGui::SetCursorScreenPos(ui.at(x0, top));
    ImGui::InvisibleButton("ruler", ImVec2(ui.across(width), ui.px(ruler)));
    const bool rulerDown = ImGui::IsItemActivated(), rulerHeld = ImGui::IsItemActive();
    ImGui::SetCursorScreenPos(ui.at(x0, y0));
    ImGui::InvisibleButton("grid", ImVec2(ui.across(width), ui.px(laneH * PolySeq::lanes)));
    const bool gridDown = ImGui::IsItemActivated(), held = rulerHeld || ImGui::IsItemActive();
    if (rulerDown || gridDown) {
        const int s = stepAt(mouse.x), lane = std::clamp(static_cast<int>((mouse.y - y0) / laneH), 0, PolySeq::lanes - 1);
        before = seq.notes();
        dragAt = s, drag = Drag::range;
        if (gridDown)
            if (const int start = seq.covering(lane, s); start >= 0) {
                const int len = std::min(seq.length - start, seq.notes()[static_cast<std::size_t>(lane)][static_cast<std::size_t>(start)].length);
                const float end = xOf(start + len), grip = std::max(24.0f, std::min(cell * 0.45f, 60.0f));
                drag = mouse.x > end - grip ? Drag::longer : Drag::body;
                dragLane = lane, dragStep = start;
                select(seq, start);
            }
        if (drag == Drag::range) {
            if (h.from != s || h.to != s) select(seq, s);
            following = false;
        }
    } else if (held && drag != Drag::none) {
        const int s = stepAt(mouse.x);
        const auto chordOf = [&](int step) {   // the notes the hand is on: one, or all that start with it
            std::vector<std::pair<int, PolySeq::Note>> out;
            for (int l = 0; l < PolySeq::lanes; ++l)
                if (const PolySeq::Note& n = before[static_cast<std::size_t>(l)][static_cast<std::size_t>(step)]; n.pitch >= 0 && (link || l == dragLane)) out.emplace_back(l, n);
            return out;
        };
        if (drag == Drag::range) {
            if (s != dragAt || h.to != h.from) h.from = std::min(s, dragAt), h.to = std::max(s, dragAt);
        } else if (drag == Drag::longer) {
            const int len = std::max(1, s - dragStep + 1);
            seq.setNotes(before);   // from how it was: a neighbour it was dragged over comes back
            for (const auto& [l, n] : chordOf(dragStep)) seq.setLength(l, dragStep, len);
            h.from = dragStep, h.to = std::min(seq.length - 1, dragStep + len - 1);
        } else if (const int by = std::clamp(s - dragAt, -dragStep, seq.length - 1 - dragStep); by != 0 || seq.notes() != before) {
            seq.setNotes(before);
            const auto notes = chordOf(dragStep);
            for (const auto& [l, n] : notes) seq.erase(l, dragStep);
            for (const auto& [l, n] : notes) seq.put(dragStep + by, n.pitch, n.length, n.velocity);
            h.from = dragStep + by;
            h.to = h.from;
            for (const auto& [l, n] : notes) h.to = std::max(h.to, std::min(seq.length - 1, h.from + n.length - 1));
        }
    } else if (!held && drag != Drag::none) {
        if (seq.notes() != before) {   // the drag is one step back
            auto& u = h.undo;
            if (u.size() >= 32) u.erase(u.begin());
            u.push_back(before);
        }
        drag = Drag::none;
    }

    // --- drawn
    const double heard = seq.heard();
    const int now = heard >= 0.0 ? static_cast<int>(heard) : -1, last = std::min(h.first + h.view, seq.length);
    for (int s = h.first; s < h.first + h.view; ++s) {
        const float x = xOf(s);
        const bool in = s < seq.length, chosen = s >= h.from && s <= h.to;
        const ImU32 bed = !in ? IM_COL32(5, 5, 12, 255) : s % 16 == 0 ? IM_COL32(48, 24, 92, 255) : s % 4 == 0 ? IM_COL32(32, 20, 70, 255) : IM_COL32(16, 13, 42, 255);
        ui.fill(x + 1, top, cell - 2, ruler, chosen ? N::tint(N::white, 0.85f) : bed);
        if (h.view < 64 || s % 4 == 0) ui.write(std::to_string(s + 1), x + 1, top + ruler * 0.5f, h.view < 64 ? cell - 2 : cell * 4 - 8, h.view == 16 ? 3.0f : 2.0f, chosen ? N::night : s % 4 ? N::dim : in ? N::cyan : N::tint(N::dim, 0.3f), h.view < 64 ? 0 : -1);
        ui.fill(x + 1, y0, cell - 2, laneH * PolySeq::lanes, chosen ? N::mix(bed, N::white, 0.14f) : bed);
    }
    for (int l = 1; l < PolySeq::lanes; ++l) ui.line(x0, y0 + laneH * static_cast<float>(l), x0 + width, y0 + laneH * static_cast<float>(l), N::tint(N::dim, 0.25f), 1.0f);
    const std::bitset<128> sounding = seq.sounding();
    ui.dl->PushClipRect(ui.at(x0, y0), ui.at(x0 + width, y0 + laneH * PolySeq::lanes), true);
    for (int l = 0; l < PolySeq::lanes; ++l)
        for (int s = 0; s < last; ++s) {
            const PolySeq::Note& n = seq.notes()[static_cast<std::size_t>(l)][static_cast<std::size_t>(s)];
            if (n.pitch < 0 || std::min(seq.length, s + n.length) <= h.first) continue;
            const float x = xOf(s) + 3, end = xOf(std::min(seq.length, s + n.length)) - 3, y = y0 + laneH * static_cast<float>(l) + 3, tall = laneH - 6;
            const bool lit = now >= s && now < s + n.length && sounding[static_cast<std::size_t>(std::clamp(n.pitch + seq.transpose, 0, 127))], mine = h.from == s;
            const float loud = 0.35f + 0.5f * static_cast<float>(n.velocity) / 127.0f;
            ui.fill(x, y, end - x, tall, N::tint(laneHues[l], lit ? 1.0f : loud));
            ui.frame(x, y, end - x, tall, mine ? N::white : laneHues[l], mine ? 3.0f : 2.0f, lit ? 8.0f : 0.0f);
            for (int k = 0; k < 2; ++k) ui.fill(end - 12 - 7 * static_cast<float>(k), y + tall * 0.25f, 3, tall * 0.5f, N::tint(N::white, 0.8f));   // its end: here to drag
            const float seen = std::max(x, x0);
            ui.write(noteName(n.pitch), seen + 7, y + tall * 0.5f, std::max(8.0f, std::min(end - seen - 32, 220.0f)), full ? 4.0f : 3.0f, lit ? N::night : N::white, -1);
        }
    if (now >= h.first && now < last) {
        const float x = x0 + (static_cast<float>(heard) - static_cast<float>(h.first)) * cell;
        ui.line(x, y0, x, y0 + laneH * PolySeq::lanes, N::white, 3.0f, 8.0f);
    }
    ui.dl->PopClipRect();
    if (const int c = rec::Recorder::get().cursor(seat.owner); c >= h.first && c < last) widgets::recordCursor(ui.at(xOf(c), top), ui.at(xOf(c) + cell, y0 + laneH * PolySeq::lanes));
    if (seq.empty()) ui.write(write ? "TAP A STEP ABOVE, OR DRAG OVER AS MANY AS THE NOTES SHALL LAST, THEN TOUCH THE KEYS" : "WRITE IS OFF: THE KEYS ONLY PLAY", x0, y0 + laneH * 2, width, 3.0f, N::tint(N::white, 0.7f));
}

void PolySeqView::keys(int index, PolySeq& seq, float top, float height)
{
    Hand& h = hand();
    widgets::Keyboard& kb = boards[index];
    kb.whites = 29, kb.chord = true;
    std::bitset<128> lit;
    for (int l = 0; l < PolySeq::lanes; ++l)   // what sounds in the chosen step, also what is held into it
        if (const int s = seq.covering(l, h.from); s >= 0) lit.set(static_cast<std::size_t>(seq.notes()[static_cast<std::size_t>(l)][static_cast<std::size_t>(s)].pitch));
    if (live::playing(seat.plays)) lit |= live::heldNotes();
    const widgets::KeyboardResult r = widgets::keyboard("keys", ui.at(8, top), ImVec2(ui.across(W - 16), ui.px(height)), kb, lit);
    std::bitset<128> sound;
    for (int n = 0; n < 128; ++n) {
        if (!r.held[static_cast<std::size_t>(n)]) continue;
        for (const int c : chord(n)) sound.set(static_cast<std::size_t>(c));
    }
    const std::bitset<128> pressed = r.held & ~heldBefore;
    heldBefore = r.held;
    if (write && pressed.any()) {
        keep(seq);
        for (int n = 0; n < 128; ++n) {
            if (!pressed[static_cast<std::size_t>(n)]) continue;
            const std::vector<int> notes = chord(n);
            if (chordKind > 0) {   // a chord takes the step; the same one again leaves it
                std::vector<int> sorted = notes;
                std::sort(sorted.begin(), sorted.end());
                const bool same = seq.pitchesAt(h.from) == sorted;
                seq.clearStep(h.from);
                if (!same) for (const int c : notes) seq.put(h.from, c, h.to - h.from + 1, velocity);
                wrote = !same;
            } else if (const int l = seq.find(h.from, n); l >= 0) seq.erase(l, h.from);
            else wrote = seq.put(h.from, n, h.to - h.from + 1, velocity) >= 0 || wrote;
        }
    }
    if (r.held.none() && std::exchange(wrote, false) && next) {   // the chord is let go: on by as much as it lasts
        const int range = h.to - h.from, to = h.to + 1;
        h.from = to < seq.length ? to : 0;
        h.to = std::min(seq.length - 1, h.from + range);
        if (h.from < h.first || h.from >= h.first + h.view) h.first = h.from / h.view * h.view;
    }
    play(index, sound);
}

void PolySeqView::drawSequencer(int index, ImVec2 pos, ImVec2 size, bool& full)
{
    if (on != index) release(), on = index;
    seat = find(index);
    PolySeq& seq = *seat.seq;
    if (shownFor != index) shownFor = index, select(seq, hand().from);   // its range as its notes
    ImGui::PushID("polyseq");
    if (full) {   // a controller's notes, step by step or as they are played
        const float strip = widgets::recordStripHeight();
        PolySeqTarget target(seq);
        if (seat.clip) ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(pos.x, pos.y + size.y - strip - Theme::px(2.0f)), ImVec2(pos.x + size.x, pos.y + size.y), ImGui::GetColorU32(ImGuiCol_WindowBg));   // the page is dark there
        widgets::recordStrip(seat.owner, target, ImVec2(pos.x, pos.y + size.y - strip), ImVec2(size.x, strip));
        size.y -= strip + Theme::px(4.0f);
    }
    const float tall = W * size.y / size.x;
    ui.fit(pos, size, W, tall);
    ui.fill(0, 0, W, tall, N::night);
    ui.frame(2, 2, W - 4, tall - 4, N::tint(N::violet, 0.7f));
    toolbar(seq, full);
    editRow(seq);
    const float top = 112.0f, keysH = std::clamp(tall * (full ? 0.27f : 0.32f), 110.0f, 240.0f);
    grid(seq, top, tall - top - keysH - 14.0f, full);
    keys(index, seq, tall - keysH - 8.0f, keysH);
    ImGui::PopID();
}
