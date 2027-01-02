#include "Ton4bleView.hpp"

#include "NOTES/HIVE/HiveView.hpp"
#include "NOTES/KeyArp.hpp"
#include "NOTES/NoteRoutes.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

/// @file Ton4bleView.cpp
/// @brief The TON4BLE page drawn: the grid, the clips' editors, the timeline.

using N = widgets::Neon;

namespace {
constexpr float W = 2000.0f, setW = 196.0f;
constexpr int shownColumns = 8;
constexpr ImU32 bed = IM_COL32(8, 6, 24, 255);
constexpr double barTicks = Ton4ble::bar;
std::size_t at(int i) { return static_cast<std::size_t>(i); }
/// @brief On and off with the time, for what waits.
bool blink() { return std::fmod(ImGui::GetTime(), 0.4) < 0.2; }
std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
}  // namespace

Ton4bleView::Ton4bleView(Ton4ble& g)
    : grid(g)
    , hands([this](int cell) {
        const int c = cell % Ton4ble::columns, r = cell / Ton4ble::columns;
        Ton4ble::Clip* k = grid.clip(c, r);
        return PolySeqView::Seat{cell, k ? &k->seq : nullptr, liveTarget(), "clip." + std::to_string(c + 1) + "." + std::to_string(r + 1), true};
    }, [this](int cell, const unsigned char* bytes, int count) {
        const Ton4ble::Clip* k = grid.clip(cell % Ton4ble::columns, cell / Ton4ble::columns);
        if (!k || count < 3 || !world.play) return;
        const int status = bytes[0] & 0xf0;
        if (status == 0x90 || status == 0x80) world.play(k->to, bytes[1], status == 0x90 ? bytes[2] : 0);
    }, false)
{
    board.whites = 29, board.octave = 2;
}

ImU32 Ton4bleView::hue(int kind)
{
    static constexpr ImU32 hues[Ton4ble::kinds] = {N::pink, N::cyan, N::yellow, N::green};
    return hues[std::clamp(kind, 0, Ton4ble::kinds - 1)];
}

View::LiveTarget Ton4bleView::liveTarget() const
{
    LiveTarget t;
    const Ton4ble::Clip* c = songPage ? nullptr : grid.clip(column, row);
    if (!c || (c->kind != Ton4ble::notes && c->kind != Ton4ble::arp)) return t;
    int index = 0;
    if (c->to.where == Ton4ble::Target::midi) {
        t.kind = LiveTarget::device, t.destination = c->to.number, t.channel = c->to.channel;
    } else if (c->to.where == Ton4ble::Target::engine && HiveView::targetKind(c->to.number, index) == HiveView::synth) {
        t.kind = LiveTarget::instrument, t.target = index;
    } else if (c->to.where != Ton4ble::Target::none) {
        t.kind = LiveTarget::drums;
    }
    return t;
}

std::string Ton4bleView::title(const Ton4ble::Clip& c) const
{
    std::string s;
    if (c.kind == Ton4ble::curve) s = c.key.empty() ? "TURNS NOTHING" : world.knobName ? world.knobName(c.key) : c.key;
    else if (c.kind == Ton4ble::source) {
        s = c.from.empty() ? "NO SOURCE" : c.from.substr(c.from.find(':') + 1);
        if (world.sources)
            for (const Source& o : world.sources())
                if (o.key == c.from) s = o.name;
    } else s = c.to.where == Ton4ble::Target::none ? "PLAYS NOTHING" : world.targetName ? world.targetName(c.to) : c.to.save();
    return upper(s);
}

void Ton4bleView::left() { letGo(); }
void Ton4bleView::letGo()
{
    hands.release();
    if (struckCell >= 0)
        if (const Ton4ble::Clip* k = grid.clip(struckCell % Ton4ble::columns, struckCell / Ton4ble::columns))
            for (int n = 0; n < 128; ++n)
                if (struck[at(n)] && world.play) world.play(k->to, n, 0);
    struck.reset(), struckCell = -1;
}

void Ton4bleView::choose(int c, int r)
{
    if (c != column || r != row) letGo();
    column = c, row = r, sure = 0.0;
    if (c >= 0) columnPage = c / shownColumns;
}

void Ton4bleView::icon(int what, float x, float y, float r, ImU32 c)
{
    if (what == 1) { ui.fill(x - r * 0.8f, y - r * 0.8f, r * 1.6f, r * 1.6f, c); return; }
    ui.dl->AddTriangleFilled(ui.at(x - r * 0.7f, y - r), ui.at(x + r, y), ui.at(x - r * 0.7f, y + r), c);
}

// ================================================================================================
void Ton4bleView::draw(ImVec2 pos, ImVec2 size)
{
    const float tall = W * size.y / size.x;
    ImGui::PushID("ton4ble");
    ui.fit(pos, size, W, tall);
    ui.fill(0, 0, W, tall, N::night);
    header(8, 46);
    const float top = 62.0f, foot = tall - 8.0f;
    if (songPage) {
        letGo();
        drawSong(top, foot);
    } else if (column < 0) {
        drawGrid(top, foot);
    } else {
        // the grid's rows as they fit over the editor
        const float editor = full ? top : top + (foot - top) * 0.40f;
        if (!full) drawGrid(top, editor - 8.0f);
        if (column >= 0) {
            if (grid.clip(column, row)) drawEditor(editor, foot);
            else drawNew(editor, foot);
        }
    }
    ui.scanlines(0, 0, W, tall, 0.06f);
    ImGui::PopID();
}

void Ton4bleView::header(float y, float h)
{
    const double now = ImGui::GetTime();
    const float slip = std::fmod(now, 3.7) < 0.12 ? 7.0f : 2.5f;
    ui.torn("TON4BLE", 14, y + h * 0.5f, 260, 6.0f, N::white, slip);
    float x = 290.0f;
    const auto next = [&](float w) { const float a = x; x += w + 8.0f; return a; };
    if (ui.button("grid", "CLIPS", next(130), y, 130, h, N::pink, !songPage, 3.0f)) songPage = false;
    if (ui.button("song", "SONG", next(130), y, 130, h, N::pink, songPage, 3.0f)) songPage = true;
    x += 14.0f;
    // the songs: written from what is played, whichever page is shown
    const double rec = grid.recorded();
    std::string word = "REC";
    if (grid.recording()) word = rec < 0.0 ? "REC READY" : "REC " + std::to_string(static_cast<int>(rec / barTicks) + 1);
    if (ui.button("rec", word, next(170), y, 170, h, N::red, grid.recording() && (rec >= 0.0 || blink()), 3.0f)) grid.record();
    const float sx = next(200);
    if (const int by = ui.stepper("which", "SONG " + std::to_string(grid.song + 1), sx, y, 200, h, N::violet, 3.0f); by && !grid.songPlaying()) grid.song = (grid.song + by + Ton4ble::songs) % Ton4ble::songs, block = -1;
    const bool has = grid.songList[at(grid.song)].length > 0.0;
    if (ui.button("playsong", grid.songPlaying() ? "STOP SONG" : "PLAY SONG", next(180), y, 180, h, N::green, grid.songPlaying(), 2.5f, has)) {
        if (grid.songPlaying()) grid.stopSong();
        else grid.playSong();
    }
    if (ui.button("loops", grid.songLoops ? "ROUND" : "ONCE", next(110), y, 110, h, N::green, grid.songLoops, 2.5f)) grid.songLoops = !grid.songLoops;
    if (songPage) return;
    x += 14.0f;
    if (const int by = ui.stepper("quant", std::string("ON ") + Ton4ble::quantName(grid.quant), next(230), y, 230, h, N::yellow, 3.0f)) grid.quant = std::clamp(grid.quant + by, 0, Ton4ble::quants - 1);
    const float wide = W - 8.0f - x;
    if (ui.button("empty", grid.emptyStops ? "EMPTY STOPS" : "EMPTY PLAYS ON", x, y, wide, h, N::orange, grid.emptyStops, 2.5f)) grid.emptyStops = !grid.emptyStops;
}

// --- the grid ---------------------------------------------------------------------------------------
void Ton4bleView::drawGrid(float top, float foot)
{
    const float headH = 34.0f, w = (W - 16.0f - setW) / shownColumns, y0 = top + headH + 4.0f;
    const int shown = std::max(1, static_cast<int>((foot - y0) / 92.0f));
    const float h = (foot - y0) / static_cast<float>(shown);
    if (row >= 0 && column >= 0) {   // the chosen one stays in sight
        if (row < firstRow) firstRow = row;
        if (row >= firstRow + shown) firstRow = row - shown + 1;
    }
    firstRow = std::clamp(firstRow, 0, Ton4ble::rows - shown);
    // each column's head: what plays, a tap stops it
    for (int k = 0; k < shownColumns; ++k) {
        const int c = columnPage * shownColumns + k;
        const float x = 8.0f + static_cast<float>(k) * w;
        const int playing = grid.playingRow(c);
        const Ton4ble::Clip* on = grid.clip(c, playing);
        ImGui::PushID(c);
        if (ui.button("stop", "", x, top, w - 8, headH, on ? hue(on->kind) : N::dim, on != nullptr)) grid.stop(c);
        ImGui::PopID();
        icon(1, x + 18, top + headH * 0.5f, 7, on ? N::white : N::tint(N::dim, 0.5f));
        ui.write(std::to_string(c + 1) + (on ? "  SET " + std::to_string(playing + 1) : ""), x + 36, top + headH * 0.5f, w - 50, 2.5f, on ? N::white : N::dim, -1);
        if (on) {
            const double p = grid.phase(c, playing);
            ui.fill(x, top + headH - 4, (w - 8) * static_cast<float>(std::max(0.0, p)), 4, N::white);
        }
    }
    const float sx = W - 8.0f - setW + 6.0f;
    if (ui.button("all", "STOP ALL", sx, top, setW - 6, headH, N::red, false, 2.5f)) grid.stopAll();
    for (int k = 0; k < shown; ++k) {
        const int r = firstRow + k;
        const float y = y0 + static_cast<float>(k) * h;
        for (int j = 0; j < shownColumns; ++j) drawCell(columnPage * shownColumns + j, r, 8.0f + static_cast<float>(j) * w, y, w - 8, h - 7);
        // the set's own start; the pages of the grid in the last one's corner
        int waiting = 0, playing = 0, there = 0;
        for (int c = 0; c < Ton4ble::columns; ++c) {
            if (!grid.clip(c, r)) continue;
            ++there;
            const Ton4ble::State s = grid.state(c, r);
            waiting += s == Ton4ble::waiting, playing += s == Ton4ble::playing;
        }
        const bool lit = there > 0 && (playing == there || (waiting > 0 && blink()));
        ImGui::PushID(1000 + r);
        const float tools = k + 1 == shown ? 44.0f : 0.0f;
        if (ui.button("set", "", sx, y, setW - 6, h - 7 - tools, there ? N::white : N::dim, lit, 2.5f, there > 0)) grid.launchSet(r);
        icon(0, sx + 30, y + (h - 7 - tools) * 0.5f, 13, there ? N::white : N::tint(N::dim, 0.4f));
        ui.write("SET " + std::to_string(r + 1), sx + 54, y + (h - 7 - tools) * 0.5f, setW - 66, 2.5f, there ? N::white : N::tint(N::dim, 0.6f), -1);
        ImGui::PopID();
    }
    const float ty = y0 + static_cast<float>(shown) * h - 47.0f, tw = (setW - 6.0f) / 3.0f;
    if (ui.button("cols", columnPage ? "1-8" : "9-16", sx, ty, tw - 4, 40, N::blue, false, 2.0f)) columnPage = 1 - columnPage, choose(-1, -1), full = false;
    const auto scroll = [&](int by) {
        firstRow = std::clamp(firstRow + by, 0, Ton4ble::rows - shown);
        if (column >= 0 && (row < firstRow || row >= firstRow + shown)) choose(-1, -1);
    };
    if (ui.button("up", "UP", sx + tw, ty, tw - 4, 40, N::blue, false, 2.0f, firstRow > 0)) scroll(-std::max(1, shown - 1));
    if (ui.button("down", "DOWN", sx + 2.0f * tw, ty, tw, 40, N::blue, false, 2.0f, firstRow + shown < Ton4ble::rows)) scroll(std::max(1, shown - 1));
}

void Ton4bleView::drawCell(int c, int r, float x, float y, float w, float h)
{
    const Ton4ble::Clip* k = grid.clip(c, r);
    const bool chosen = c == column && r == row;
    ImGui::PushID(r * Ton4ble::columns + c);
    if (!k) {
        ImGui::SetCursorScreenPos(ui.at(x, y));
        if (ImGui::InvisibleButton("empty", ImVec2(ui.across(w), ui.px(h)))) {
            if (chosen) choose(-1, -1);
            else choose(c, r);
        }
        ui.frame(x, y, w, h, N::tint(N::violet, chosen ? 1.0f : 0.22f), 2.0f, chosen ? 8.0f : 0.0f);
        ui.write("+", x, y + h * 0.5f, w, 3.0f, N::tint(chosen ? N::white : N::dim, chosen ? 1.0f : 0.45f));
        ImGui::PopID();
        return;
    }
    const ImU32 colour = hue(k->kind);
    const Ton4ble::State s = grid.state(c, r);
    const bool on = s == Ton4ble::playing || s == Ton4ble::ending;
    const float go = std::min(h, 48.0f);
    ui.fill(x, y, w, h, IM_COL32(12, 10, 34, 225));
    if (on) ui.fill(x, y, w, h, N::tint(colour, 0.20f));
    // start
    ImGui::SetCursorScreenPos(ui.at(x, y));
    if (ImGui::InvisibleButton("go", ImVec2(ui.across(go), ui.px(h)))) grid.press(c, r);
    const bool lit = on ? s == Ton4ble::playing || blink() : s == Ton4ble::waiting && blink();
    ui.fill(x, y, go, h, N::tint(colour, lit ? 0.55f : 0.16f));
    icon(on ? 1 : 0, x + go * 0.5f, y + h * 0.5f, 13, lit ? N::white : colour);
    // the rest chooses it
    ImGui::SetCursorScreenPos(ui.at(x + go, y));
    if (ImGui::InvisibleButton("body", ImVec2(ui.across(w - go), ui.px(h)))) {
        if (chosen) choose(-1, -1), full = false;
        else choose(c, r);
    }
    const float tx = x + go + 8.0f, tw = w - go - 14.0f;
    const std::string name = title(*k);
    if (on) ui.torn(name, tx, y + 14, tw, 2.0f, N::white, 1.5f);
    else ui.write(name, tx, y + 14, tw, 2.0f, N::mix(colour, N::white, 0.45f), -1);
    picture(*k, tx, y + 27, tw, h - 34, colour, grid.phase(c, r));
    ui.frame(x, y, w, h, chosen ? N::white : N::tint(colour, on ? 1.0f : 0.6f), 2.0f, chosen || on ? 8.0f : 0.0f);
    ImGui::PopID();
}

void Ton4bleView::picture(const Ton4ble::Clip& c, float x, float y, float w, float h, ImU32 colour, double phase)
{
    ui.fill(x, y, w, h, bed);
    if (c.kind == Ton4ble::notes) {
        int lo = 127, hi = 0;
        const int length = std::max(1, c.seq.length);
        for (const auto& lane : c.seq.notes())
            for (int s = 0; s < length; ++s)
                if (const int p = lane[at(s)].pitch; p >= 0) lo = std::min(lo, p), hi = std::max(hi, p);
        const float span = static_cast<float>(std::max(11, hi - lo)), one = w / static_cast<float>(length), th = std::max(3.0f, (h - 6.0f) / (span + 1.0f));
        for (const auto& lane : c.seq.notes())
            for (int s = 0; s < length; ++s) {
                const PolySeq::Note& n = lane[at(s)];
                if (n.pitch < 0) continue;
                const float ny = y + h - 3.0f - th - (static_cast<float>(n.pitch - lo) + (span - static_cast<float>(hi - lo)) * 0.5f) / span * (h - 6.0f - th);
                ui.fill(x + one * static_cast<float>(s), ny, std::max(3.0f, one * static_cast<float>(std::min(n.length, length - s)) - 2.0f), th, N::tint(colour, 0.35f + 0.65f * static_cast<float>(n.velocity) / 127.0f));
            }
    } else if (c.kind == Ton4ble::arp) {
        const std::vector<int> line = c.arpeggio();
        if (!line.empty()) {
            const auto [lo, hi] = std::minmax_element(line.begin(), line.end());
            const float span = static_cast<float>(std::max(7, *hi - *lo));
            constexpr int dots = 24;
            for (int i = 0; i < dots; ++i) {
                const int n = c.mode == KeyArp::random || c.mode == KeyArp::walk ? line[at(static_cast<int>(N::share(i * 7) * static_cast<float>(line.size())) % static_cast<int>(line.size()))] : line[at(i % static_cast<int>(line.size()))];
                ui.fill(x + w * static_cast<float>(i) / dots, y + h - 8.0f - static_cast<float>(n - *lo) / span * (h - 12.0f), w / dots * 0.7f, 4, colour);
            }
        }
    } else if (c.kind == Ton4ble::curve) {
        ImVec2 p[49];
        for (int i = 0; i < 49; ++i) p[i] = ui.at(x + w * static_cast<float>(i) / 48.0f, y + h - 3.0f - (h - 6.0f) * c.value(Ton4ble::lengthTicks(c.length) * std::min(0.999, i / 48.0)));
        ui.path(p, 49, colour, 2.5f, phase >= 0.0 ? 6.0f : 0.0f);
    } else {   // something is there; it moves while it is heard
        const int moment = phase >= 0.0 ? static_cast<int>(ImGui::GetTime() * 10.0) : 0;
        constexpr int bars_ = 20;
        for (int i = 0; i < bars_; ++i) {
            const float v = (h - 6.0f) * (0.15f + 0.85f * N::share(i * 13 + moment * 101 + static_cast<int>(c.from.size()) * 7)) * (phase >= 0.0 ? 1.0f : 0.6f);
            ui.fill(x + w * static_cast<float>(i) / bars_, y + h - 3.0f - v, w / bars_ * 0.65f, v, N::tint(colour, phase >= 0.0 ? 0.9f : 0.45f));
        }
    }
    if (phase >= 0.0) ui.line(x + w * static_cast<float>(phase), y, x + w * static_cast<float>(phase), y + h, N::white, 2.0f, 5.0f);
}

// --- a new one ----------------------------------------------------------------------------------------
void Ton4bleView::drawNew(float top, float foot)
{
    ui.group(("A NEW CLIP IN COLUMN " + std::to_string(column + 1) + ", SET " + std::to_string(row + 1)).c_str(), 8, top, W - 16, foot - top, N::violet);
    static constexpr const char* what[Ton4ble::kinds][3] = {
        {"NOTES", "A PATTERN YOU WRITE OR RECORD:", "UP TO 64 STEPS, CHORDS OF FOUR"},
        {"ARP", "A CHORD YOU HOLD ONCE:", "IT GOES UP, DOWN, THROUGH A SCALE"},
        {"CURVE", "A LINE YOU DRAW: IT TURNS A KNOB", "OF ANY PAGE, OR A MIDI CONTROLLER"},
        {"SOURCE", "A SEQUENCER OF ANOTHER PAGE:", "HEARD ONLY WHILE ITS CLIP PLAYS"}};
    const float w = (W - 40.0f) / 4.0f, h = std::min(foot - top - 100.0f, 260.0f), y = top + 34.0f;
    for (int k = 0; k < Ton4ble::kinds; ++k) {
        const float x = 16.0f + static_cast<float>(k) * w;
        ImGui::PushID(k);
        const bool tapped = ui.button("kind", "", x, y, w - 10, h, hue(k), false);
        ImGui::PopID();
        ui.torn(what[k][0], x + 20, y + h * 0.28f, w - 50, 7.0f, N::white, 2.5f);
        ui.write(what[k][1], x + 20, y + h * 0.60f, w - 46, 2.0f, hue(k), -1);
        ui.write(what[k][2], x + 20, y + h * 0.60f + 20, w - 46, 2.0f, hue(k), -1);
        if (!tapped) continue;
        Ton4ble::Clip& c = grid.make(column, row, k);
        if (k == Ton4ble::notes || k == Ton4ble::arp) {
            c.to = last;
            if (c.to.where == Ton4ble::Target::none) pickTarget(c);
        }
        return;
    }
    if (ui.button("paste", "PASTE", 16, foot - 58, 240, 48, N::blue, false, 3.0f, !clipboard.empty())) grid.put(column, row, clipboard);
    if (ui.button("close", "CLOSE", W - 266, foot - 58, 240, 48, N::white, false, 3.0f)) choose(-1, -1), full = false;
}

void Ton4bleView::pickTarget(Ton4ble::Clip& k)
{
    if (!world.targets) return;
    const int c = column, r = row;   // the clip may be another by the time it is picked
    Ton4ble::Target bare = k.to;
    const std::string current = bare.where == Ton4ble::Target::midi ? "midi:" + std::to_string(bare.number) : bare.save();
    widgets::openPaths("WHAT THE CLIP PLAYS", world.targets(), current, [this, c, r](const std::string& key) {
        if (Ton4ble::Clip* clip = grid.clip(c, r)) {
            const int channel = clip->to.channel;
            clip->to = Ton4ble::Target::load(key);
            clip->to.channel = clip->to.where == Ton4ble::Target::midi ? channel : 1;
            last = clip->to;
        }
    });
}

// --- the editor -------------------------------------------------------------------------------------------
void Ton4bleView::drawEditor(float top, float foot)
{
    Ton4ble::Clip& c = *grid.clip(column, row);
    const ImU32 colour = hue(c.kind);
    const float h = 44.0f;
    float x = 8.0f;
    const auto next = [&](float w) { const float a = x; x += w + 7.0f; return a; };
    const Ton4ble::State s = grid.state(column, row);
    const bool on = s == Ton4ble::playing || s == Ton4ble::ending;
    const float gx = next(60);
    if (ui.button("go", "", gx, top, 60, h, colour, on || (s == Ton4ble::waiting && blink()))) grid.press(column, row);
    icon(on ? 1 : 0, gx + 30, top + h * 0.5f, 12, N::white);
    ui.torn(Ton4ble::kindName(c.kind), next(130), top + h * 0.5f, 130, 3.5f, N::white, 2.0f);
    // what it is for
    const bool notes = c.kind == Ton4ble::notes || c.kind == Ton4ble::arp;
    if (notes) {
        if (ui.button("to", "PLAYS " + title(c), next(400), top, 400, h, N::cyan, false, 2.5f)) pickTarget(c);
        if (c.to.where == Ton4ble::Target::midi)
            if (const int by = ui.stepper("channel", "CH " + std::to_string(c.to.channel), next(150), top, 150, h, N::cyan, 2.5f)) c.to.channel = std::clamp(c.to.channel + by, 1, 16), last = c.to;
    } else if (c.kind == Ton4ble::curve) {
        if (ui.button("key", c.key.empty() ? "TURNS: CHOOSE" : "TURNS " + title(c), next(480), top, 480, h, N::cyan, c.key.empty() && blink(), 2.5f) && world.knobs) {
            const int cc = column, cr = row;
            const std::string bare = c.key.rfind("cc:", 0) == 0 ? c.key.substr(0, c.key.find(':', 3)) : c.key;
            widgets::openPaths("WHAT THE CURVE TURNS", world.knobs(), bare, [this, cc, cr](const std::string& key) {
                if (Ton4ble::Clip* clip = grid.clip(cc, cr)) clip->key = key.rfind("cc:", 0) == 0 ? key + ":1:74" : key;
            });
        }
        int d = 0, ch = 1, n = 74;
        if (std::sscanf(c.key.c_str(), "cc:%d:%d:%d", &d, &ch, &n) == 3) {
            const int a = ui.stepper("channel", "CH " + std::to_string(ch), next(130), top, 130, h, N::cyan, 2.5f), b = ui.stepper("number", "CC " + std::to_string(n), next(140), top, 140, h, N::cyan, 2.5f);
            if (a || b) c.key = "cc:" + std::to_string(d) + ":" + std::to_string(std::clamp(ch + a, 1, 16)) + ":" + std::to_string(std::clamp(n + b, 0, 127));
        }
    }
    if (c.kind != Ton4ble::notes)
        if (const int by = ui.stepper("length", Ton4ble::lengthName(c.length), next(190), top, 190, h, N::orange, 2.5f)) c.length = std::clamp(c.length + by, 0, Ton4ble::lengths - 1);
    if (const int by = ui.stepper("then", Ton4ble::thenName(c.then), next(220), top, 220, h, N::violet, 2.5f)) c.then = (c.then + by + Ton4ble::thens) % Ton4ble::thens;
    if (c.then != Ton4ble::loop)
        if (const int by = ui.stepper("times", "AFTER " + std::to_string(c.times), next(180), top, 180, h, N::violet, 2.5f)) c.times = std::clamp(c.times + by, 1, 16);
    // at the right end: the clip as a whole
    float rx = W - 8.0f;
    const auto before_ = [&](float w) { rx -= w + 7.0f; return rx + 7.0f; };
    const float cx = before_(56), fx = before_(90), dx = before_(110), px = before_(90);
    if (ui.button("close", "X", cx, top, 56, h, N::white, false, 3.0f)) { choose(-1, -1), full = false; return; }
    if (ui.button("full", full ? "GRID" : "FULL", fx, top, 90, h, N::white, full, 2.5f)) full = !full;
    if (ui.button("copy", "COPY", px, top, 90, h, N::blue, false, 2.5f)) clipboard = c.save();
    const bool asked = ImGui::GetTime() - sure < 2.5;
    if (ui.button("delete", asked ? "SURE?" : "DELETE", dx, top, 110, h, N::red, asked, 2.5f)) {
        if (asked) { letGo(), grid.erase(column, row), sure = 0.0; return; }
        sure = ImGui::GetTime();
    }
    const float y = top + h + 8.0f;
    if (c.kind == Ton4ble::notes) {
        const ImVec2 a = ui.at(0, y), b = ui.at(W, foot);
        hands.drawSequencer(row * Ton4ble::columns + column, a, ImVec2(b.x - a.x, b.y - a.y), full);
    } else if (c.kind == Ton4ble::arp) drawArp(c, y, foot);
    else if (c.kind == Ton4ble::curve) drawCurve(c, y, foot);
    else drawSource(c, y, foot);
}

void Ton4bleView::drawArp(Ton4ble::Clip& c, float top, float foot)
{
    const float h = 46.0f, keysH = std::clamp((foot - top) * 0.36f, 120.0f, 260.0f);
    float x = 8.0f;
    const auto next = [&](float w) { const float a = x; x += w + 8.0f; return a; };
    if (const int by = ui.stepper("division", KeyArp::divisionName(c.division), next(220), top, 220, h, N::cyan, 3.0f)) c.division = std::clamp(c.division + by, 0, KeyArp::divisionCount - 1);
    if (const int by = ui.stepper("mode", KeyArp::modeName(c.mode), next(260), top, 260, h, N::violet, 3.0f)) c.mode = (c.mode + by + KeyArp::modeCount) % KeyArp::modeCount;
    const KeyArp::Scale& scale = KeyArp::scaleAt(c.scale);
    const std::string scaleName = (*scale.group ? std::string(scale.group) + " " : std::string()) + scale.name;
    if (const int by = ui.stepper("scale", scaleName, next(440), top, 440, h, N::yellow, 2.5f)) c.scale = (c.scale + by + KeyArp::scaleCount()) % KeyArp::scaleCount();
    if (const int by = ui.stepper("octaves", "OCT " + std::to_string(c.octaves), next(180), top, 180, h, N::orange, 2.5f)) c.octaves = std::clamp(c.octaves + by, 1, 4);
    const float bw = (W - 8.0f - x - 150.0f) * 0.5f;
    float v = c.gate;
    if (ui.bar("gate", "GATE " + std::to_string(static_cast<int>(std::lround(c.gate * 100.0f))) + "%", next(bw), top, bw, h, N::pink, v)) c.gate = std::max(0.05f, v);
    v = static_cast<float>(c.velocity) / 127.0f;
    if (ui.bar("vel", "VEL " + std::to_string(c.velocity), next(bw), top, bw, h, N::orange, v)) c.velocity = std::clamp(static_cast<int>(std::lround(v * 127.0f)), 1, 127);
    if (ui.button("none", "CLEAR", x, top, W - 8.0f - x, h, N::red, false, 2.5f, !c.chord.empty())) c.chord.clear();
    // its line, as many steps as two bars have
    const float y = top + h + 8.0f, ph = foot - keysH - 10.0f - y;
    ui.group("THE NOTES OF THE CHORD, ONE AFTER THE OTHER", 8, y, W - 16, ph, N::cyan);
    const std::vector<int> line = c.arpeggio();
    const float ay = y + 26, ah = ph - 34;
    if (!line.empty()) {
        const auto [lo, hi] = std::minmax_element(line.begin(), line.end());
        const float span = static_cast<float>(std::max(7, *hi - *lo));
        const int shown = std::clamp(static_cast<int>(line.size()), 8, 64);
        const float one = (W - 40.0f) / static_cast<float>(shown), th = std::clamp(ah / (span + 1.0f), 6.0f, 22.0f);
        const double phase = grid.phase(column, row);
        const int heard = phase >= 0.0 ? static_cast<int>(phase * c.ticks() / KeyArp::divisionTicks(c.division)) % static_cast<int>(line.size()) : -1;
        for (int i = 0; i < shown; ++i) {
            const int n = line[at(i % static_cast<int>(line.size()))];
            const float ny = ay + ah - th - static_cast<float>(n - *lo) / span * (ah - th);
            const bool again = i >= static_cast<int>(line.size()), now = i == heard && c.mode != KeyArp::random && c.mode != KeyArp::walk;
            ui.fill(20 + one * static_cast<float>(i), ny, std::max(4.0f, one * std::max(0.15f, c.gate) - 2.0f), th, now ? N::white : N::tint(N::cyan, again ? 0.25f : 0.8f));
        }
    } else {
        ui.write("TOUCH KEYS: EACH GOES INTO THE CHORD, TOUCHED AGAIN IT COMES OUT", 8, ay + ah * 0.5f, W - 16, 3.0f, N::tint(N::white, 0.7f));
    }
    // the chord
    std::bitset<128> lit;
    for (const int n : c.chord) lit.set(at(n));
    board.chord = true;
    const widgets::KeyboardResult r = widgets::keyboard("arpkeys", ui.at(8, foot - keysH), ImVec2(ui.across(W - 16), ui.px(keysH)), board, lit);
    for (int n = 0; n < 128; ++n) {
        const bool now = r.held[at(n)], was = struck[at(n)];
        if (now && !was) {
            const auto it = std::find(c.chord.begin(), c.chord.end(), n);
            if (it != c.chord.end()) c.chord.erase(it);
            else if (c.chord.size() < 16) c.chord.push_back(n);
        }
        if (now != was && world.play && grid.state(column, row) != Ton4ble::playing) world.play(c.to, n, now ? c.velocity : 0);
        else if (was && !now && world.play) world.play(c.to, n, 0);
    }
    struck = r.held, struckCell = row * Ton4ble::columns + column;
}

void Ton4bleView::drawCurve(Ton4ble::Clip& c, float top, float foot)
{
    const float h = 46.0f;
    static constexpr const char* shapes[9] = {"UP", "DOWN", "HILL", "SINE", "SQUARE", "CHANCE", "FLAT", "TURN OVER", "X2"};
    const float w = 128.0f;
    for (int k = 0; k < 9; ++k) {
        ImGui::PushID(k);
        const bool tapped = ui.button("shape", shapes[k], 8.0f + static_cast<float>(k) * (w + 7.0f), top, w, h, N::violet, false, 2.5f);
        ImGui::PopID();
        if (!tapped) continue;
        const std::array<float, Ton4ble::points> was = c.at;
        for (int i = 0; i < Ton4ble::points; ++i) {
            const float t = static_cast<float>(i) / (Ton4ble::points - 1);
            float& v = c.at[at(i)];
            if (k == 0) v = t;
            else if (k == 1) v = 1.0f - t;
            else if (k == 2) v = 1.0f - std::fabs(2.0f * static_cast<float>(i) / Ton4ble::points - 1.0f);
            else if (k == 3) v = 0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / Ton4ble::points);
            else if (k == 4) v = i < Ton4ble::points / 2 ? 1.0f : 0.0f;
            else if (k == 5) v = N::share(static_cast<int>(ImGui::GetTime() * 1000.0) + i / 4 * 17);
            else if (k == 6) v = 0.5f;
            else if (k == 7) v = 1.0f - was[at(i)];
            else v = was[at(i * 2 % Ton4ble::points)];
        }
    }
    float x = 8.0f + 9.0f * (w + 7.0f);
    if (ui.button("smooth", c.smooth ? "SMOOTH" : "STEPS", x, top, 140, h, N::green, c.smooth, 2.5f)) c.smooth = !c.smooth;
    x += 147.0f;
    const float bw = (W - 8.0f - x - 7.0f) * 0.5f;
    const auto percent = [](float v) { return std::to_string(static_cast<int>(std::lround(v * 100.0f))) + "%"; };
    ui.bar("low", "FROM " + percent(c.low), x, top, bw, h, N::orange, c.low);
    ui.bar("high", "TO " + percent(c.high), x + bw + 7.0f, top, bw, h, N::orange, c.high);
    // the line: drawn with the finger
    const float y = top + h + 8.0f, gx = 8.0f, gw = W - 16.0f, gh = foot - y, one = gw / Ton4ble::points;
    ImGui::SetCursorScreenPos(ui.at(gx, y));
    ImGui::InvisibleButton("curve", ImVec2(ui.across(gw), ui.px(gh)));
    if (const widgets::touch::Hold hand = widgets::touch::hold(); hand.held) {
        const ImVec2 m = ui.under(hand.pos);
        const int i = std::clamp(static_cast<int>((m.x - gx) / one), 0, Ton4ble::points - 1);
        const float v = std::clamp(1.0f - (m.y - y - 8.0f) / (gh - 16.0f), 0.0f, 1.0f);
        const int from = lastPoint < 0 ? i : lastPoint;   // a quick finger skips some: straight on between
        const float start = c.at[at(from)];
        for (int k = 0, n = std::abs(i - from); k <= n; ++k) c.at[at(from + (i > from ? k : -k))] = n ? start + (v - start) * static_cast<float>(k) / static_cast<float>(n) : v;
        lastPoint = i;
    } else {
        lastPoint = -1;
    }
    ui.fill(gx, y, gw, gh, bed);
    for (int k = 1; k < 16; ++k) ui.line(gx + gw * static_cast<float>(k) / 16.0f, y, gx + gw * static_cast<float>(k) / 16.0f, y + gh, N::tint(N::yellow, k % 4 ? 0.08f : 0.22f), 1.0f);
    for (int k = 1; k < 4; ++k) ui.line(gx, y + gh * static_cast<float>(k) / 4.0f, gx + gw, y + gh * static_cast<float>(k) / 4.0f, N::tint(N::yellow, 0.12f), 1.0f);
    const auto level = [&](int i) { return y + 8.0f + (gh - 16.0f) * (1.0f - c.at[at(i % Ton4ble::points)]); };
    std::vector<ImVec2> p;
    for (int i = 0; i < Ton4ble::points; ++i) {
        const float px = gx + one * static_cast<float>(i);
        ui.fill(px, level(i), one - 1.0f, y + gh - level(i), N::tint(N::yellow, 0.14f));
        p.push_back(ui.at(px, level(i)));
        if (!c.smooth) p.push_back(ui.at(px + one, level(i)));
    }
    if (c.smooth) p.push_back(ui.at(gx + gw, level(Ton4ble::points)));
    ui.path(p.data(), static_cast<int>(p.size()), N::yellow, 3.0f, 8.0f);
    ui.frame(gx, y, gw, gh, N::tint(N::yellow, 0.6f));
    if (const double phase = grid.phase(column, row); phase >= 0.0) ui.line(gx + gw * static_cast<float>(phase), y, gx + gw * static_cast<float>(phase), y + gh, N::white, 3.0f, 8.0f);
}

void Ton4bleView::drawSource(Ton4ble::Clip& c, float top, float foot)
{
    const std::vector<Source> list = world.sources ? world.sources() : std::vector<Source>{};
    const float h = foot - top;
    ui.group("ONE OF THESE IS HEARD ONLY WHILE A CLIP OF IT PLAYS. IT IS WRITTEN ON ITS OWN PAGE", 8, top, W - 16, h, N::green);
    if (list.empty()) {
        ui.write("THERE IS NO SEQUENCER YET: ADD ONE ON THE NOTES PAGE, A SYNTH ON POLY OR CHIP, A KIT ON DRUMS", 8, top + h * 0.5f, W - 16, 2.5f, N::white);
        return;
    }
    constexpr int across = 5;
    const float w = (W - 32.0f) / across, bh = 62.0f;
    const int down = std::max(1, static_cast<int>((h - 100.0f) / (bh + 8.0f))), page = across * down, pages = (static_cast<int>(list.size()) + page - 1) / page;
    sourcePage = std::clamp(sourcePage, 0, pages - 1);
    for (int i = sourcePage * page; i < std::min(static_cast<int>(list.size()), (sourcePage + 1) * page); ++i) {
        const int k = i - sourcePage * page;
        ImGui::PushID(i);
        if (ui.button("source", upper(list[at(i)].name), 16.0f + static_cast<float>(k % across) * w, top + 30.0f + static_cast<float>(k / across) * (bh + 8.0f), w - 8, bh, N::green, list[at(i)].key == c.from, 2.5f)) c.from = list[at(i)].key;
        ImGui::PopID();
    }
    if (pages > 1)
        if (const int by = ui.stepper("sources", "PAGE " + std::to_string(sourcePage + 1), W - 240, foot - 56, 220, 46, N::blue, 2.5f)) sourcePage = (sourcePage + by + pages) % pages;
    const auto mine = std::find_if(list.begin(), list.end(), [&](const Source& s) { return s.key == c.from; });
    const bool can = mine != list.end() && mine->notes;
    if (ui.button("copynotes", "MAKE IT A CLIP OF NOTES", 16, foot - 56, 440, 46, N::pink, false, 2.5f, can) && world.copy)
        if (const std::string text = world.copy(c.from); !text.empty()) grid.put(column, row, text);   // c is gone
}

// --- the song ---------------------------------------------------------------------------------------------------
void Ton4bleView::drawSong(float top, float foot)
{
    Ton4ble::Song& s = grid.songList[at(grid.song)];
    const float h = 44.0f;
    float x = 8.0f;
    const auto next = [&](float w) { const float a = x; x += w + 8.0f; return a; };
    const auto keep = [&](const Ton4ble::Song& was) {
        undo.emplace_back(grid.song, was);
        if (undo.size() > 24) undo.erase(undo.begin());
    };
    if (block >= static_cast<int>(s.blocks.size())) block = -1;
    const int length = static_cast<int>(std::ceil(s.length / barTicks - 1e-6));
    if (const int by = ui.stepper("bars", std::to_string(length) + " BARS", next(230), top, 230, h, N::yellow, 3.0f)) keep(s), s.length = std::clamp(length + by, 0, 9999) * barTicks;
    if (const int by = ui.stepper("see", "SEE " + std::to_string(bars), next(190), top, 190, h, N::blue, 2.5f)) bars = std::clamp(by > 0 ? bars * 2 : bars / 2, 4, 128);
    if (const int by = ui.stepper("from", "FROM BAR " + std::to_string(firstBar + 1), next(290), top, 290, h, N::blue, 2.5f)) firstBar = std::max(0, firstBar + by * bars / 2);
    if (block >= 0) {   // the clip of the one chosen: another of its column
        Ton4ble::Block& b = s.blocks[at(block)];
        if (const int by = ui.stepper("clip", "CLIP OF SET " + std::to_string(b.row + 1), next(320), top, 320, h, N::pink, 2.5f)) {
            int r = b.row;
            do r = (r + by + Ton4ble::rows) % Ton4ble::rows;
            while (r != b.row && !grid.clip(b.column, r));
            if (r != b.row) keep(s), b.row = r, b.offset = 0.0;
        }
    } else {
        ui.write("TAP: PUT A CLIP", next(320), top + h * 0.5f, 320, 3.0f, N::dim);
    }
    if (ui.button("delete", "DELETE", next(130), top, 130, h, N::red, false, 2.5f, block >= 0)) keep(s), s.blocks.erase(s.blocks.begin() + block), block = -1;
    const bool mineToUndo = !undo.empty() && undo.back().first == grid.song;
    if (ui.button("undo", "UNDO", next(110), top, 110, h, N::red, false, 2.5f, mineToUndo)) s = undo.back().second, undo.pop_back(), block = -1;
    const bool asked = ImGui::GetTime() - sure < 2.5;
    if (ui.button("clear", asked ? "SURE?" : "CLEAR SONG", x, top, W - 8.0f - x, h, N::red, asked, 2.5f, s.length > 0.0)) {
        if (asked) keep(s), s = {}, block = -1, sure = 0.0;
        else sure = ImGui::GetTime();
    }

    // the ruler: a tap plays the song from there
    const float nameW = 74.0f, x0 = 8.0f + nameW, wide = W - 8.0f - x0, one = wide / static_cast<float>(bars), y0 = top + h + 8.0f, rulerH = 34.0f;
    const double heard = grid.songAt();
    if (heard >= 0.0 && drag == Drag::none && (heard < firstBar * barTicks || heard >= (firstBar + bars) * barTicks)) firstBar = static_cast<int>(heard / barTicks) / bars * bars;
    ImGui::SetCursorScreenPos(ui.at(x0, y0));
    if (ImGui::InvisibleButton("ruler", ImVec2(ui.across(wide), ui.px(rulerH))))
        grid.playSong((firstBar + std::floor((ui.under(ImGui::GetIO().MousePos).x - x0) / one)) * barTicks);
    ui.fill(x0, y0, wide, rulerH, N::tint(N::violet, 0.18f));
    const int every = bars > 32 ? 8 : bars > 16 ? 4 : 1;
    for (int b = 0; b < bars; ++b) {
        const float bx = x0 + one * static_cast<float>(b);
        if ((firstBar + b) % every == 0) ui.write(std::to_string(firstBar + b + 1), bx + 6, y0 + rulerH * 0.5f, one * static_cast<float>(every) - 8, 2.5f, firstBar + b < length ? N::white : N::tint(N::dim, 0.5f), -1);
    }
    const float y1 = y0 + rulerH + 4.0f, laneH = (foot - y1) / Ton4ble::columns;
    const auto xOf = [&](double t) { return x0 + static_cast<float>(t / barTicks - firstBar) * one; };
    for (int c = 0; c < Ton4ble::columns; ++c) {
        const float y = y1 + static_cast<float>(c) * laneH;
        ui.fill(8, y, W - 16, laneH - 2, c % 2 ? IM_COL32(14, 11, 38, 255) : IM_COL32(10, 8, 28, 255));
        ui.write(std::to_string(c + 1), 8, y + laneH * 0.5f, nameW - 6, 3.0f, grid.playingRow(c) >= 0 ? N::white : N::dim);
    }
    for (int b = 0; b <= bars; ++b) ui.line(x0 + one * static_cast<float>(b), y1, x0 + one * static_cast<float>(b), foot, N::tint(N::violet, (firstBar + b) % 4 ? 0.14f : 0.40f), 1.0f);

    // a finger: on a clip it moves it, at its end it makes it longer; on nothing it puts one there
    ImGui::SetCursorScreenPos(ui.at(x0, y1));
    ImGui::InvisibleButton("lanes", ImVec2(ui.across(wide), ui.px(foot - y1)));
    const ImVec2 m = ui.under(ImGui::GetIO().MousePos);
    const int lane = std::clamp(static_cast<int>((m.y - y1) / laneH), 0, Ton4ble::columns - 1);
    const double t = (firstBar + static_cast<double>((m.x - x0) / one)) * barTicks, snap = bars <= 8 ? barTicks / 4.0 : barTicks;
    if (ImGui::IsItemActivated()) {
        block = -1, drag = Drag::none, before = s;
        for (int i = 0; i < static_cast<int>(s.blocks.size()); ++i) {
            const Ton4ble::Block& b = s.blocks[at(i)];
            if (b.column != lane || t < b.from || t >= b.to) continue;
            block = dragged = i, grabbed = t - b.from;
            drag = xOf(b.to) - m.x < std::min(34.0f, (xOf(b.to) - xOf(b.from)) * 0.4f) ? Drag::longer : Drag::move;
        }
        if (block < 0) {   // the chosen clip when it is this column's, else what plays, else the first there is
            int r = lane == column && grid.clip(lane, row) ? row : grid.playingRow(lane);
            for (int k = 0; k < Ton4ble::rows && !grid.clip(lane, r); ++k) r = k;
            if (const Ton4ble::Clip* k = grid.clip(lane, r)) {
                keep(s);
                const double from = std::floor(t / snap) * snap;
                double to = from + std::max(barTicks, std::ceil(k->ticks() / barTicks) * barTicks);
                for (const Ton4ble::Block& b : s.blocks)   // up to the next one
                    if (b.column == lane && b.from > from) to = std::min(to, b.from);
                grid.placeBlock(s, {lane, r, from, to, 0.0});
                for (int i = 0; i < static_cast<int>(s.blocks.size()); ++i)
                    if (s.blocks[at(i)].column == lane && s.blocks[at(i)].from == from) block = i;
            }
        }
    }
    if (ImGui::IsItemActive() && drag != Drag::none && ImGui::IsMouseDragging(0, 6.0f)) {
        // from as it was, every time: what is passed over comes back
        Ton4ble::Song fresh = before;
        Ton4ble::Block moved = fresh.blocks[at(dragged)];
        const double span = moved.to - moved.from;
        if (drag == Drag::move) moved.from = std::max(0.0, std::round((t - grabbed) / snap) * snap), moved.to = moved.from + span;
        else moved.to = std::max(moved.from + snap, std::round(t / snap) * snap);
        fresh.blocks.erase(fresh.blocks.begin() + dragged);
        grid.placeBlock(fresh, moved);
        s = fresh;
        for (int k = 0; k < static_cast<int>(s.blocks.size()); ++k)
            if (s.blocks[at(k)] == moved) block = k;
    }
    if (ImGui::IsItemDeactivated()) {
        if (drag != Drag::none && !(before.blocks == s.blocks)) keep(before);
        drag = Drag::none;
    }
    ui.dl->PushClipRect(ui.at(x0, y1), ui.at(x0 + wide, foot), true);
    for (int i = 0; i < static_cast<int>(s.blocks.size()); ++i) {
        const Ton4ble::Block& b = s.blocks[at(i)];
        const float bx = xOf(b.from), bw = xOf(b.to) - bx - 3.0f, y = y1 + static_cast<float>(b.column) * laneH + 1.0f, bh = laneH - 5.0f;
        if (bx + bw < x0 || bx > x0 + wide) continue;
        const Ton4ble::Clip* k = grid.clip(b.column, b.row);
        const ImU32 colour = k ? hue(k->kind) : N::dim;
        const bool now = heard >= b.from && heard < b.to;
        ui.box(bx, y, bw, bh, i == block ? N::white : colour, now || i == block);
        const float from = std::max(bx, x0) + 8.0f;
        if (bx + bw - from > 40.0f) ui.write(std::to_string(b.row + 1) + " " + (k ? title(*k) : std::string("GONE")), from, y + bh * 0.5f, bx + bw - from - 26.0f, 2.0f, N::white, -1);
        ui.fill(bx + bw - 8, y + 5, 3, bh - 10, N::tint(N::white, 0.6f));
    }
    ui.dl->PopClipRect();
    if (s.length > 0.0)   // past its end
        if (const float ex = std::max(x0, xOf(s.length)); ex < x0 + wide) ui.fill(ex, y1, x0 + wide - ex, foot - y1, IM_COL32(4, 3, 12, 150)), ui.line(ex, y0, ex, foot, N::red, 3.0f, 6.0f);
    if (heard >= 0.0 && xOf(heard) >= x0) ui.line(xOf(heard), y0, xOf(heard), foot, N::white, 3.0f, 8.0f);
}

// ================================================================================================
void Ton4bleView::demo()
{
    const char* wanted = std::getenv("TWONK_TON4BLE");
    const std::string what = wanted ? wanted : "grid";
    const auto engine = [](int target) { Ton4ble::Target t; t.where = Ton4ble::Target::engine, t.number = target; return t; };
    // a kit and drums, a bass, chords, arpeggios, curves: HiveView's numbers
    const int chip = 2 * noteroutes::hiveTracks + Seq1601::chip1, tb = 2 * noteroutes::hiveTracks + Seq1601::tb1, drum = noteroutes::hiveTracks + 1;
    for (int r = 0; r < 5; ++r) {
        Ton4ble::Clip& kick = grid.make(0, r, Ton4ble::notes);
        kick.to = engine(drum);
        for (int s = 0; s < 16; s += r % 2 ? 4 : 8) kick.seq.put(s, 36, 1, 120);
        if (r > 1) kick.seq.put(14, 36, 1, 90);
        if (r > 0) {
            Ton4ble::Clip& hat = grid.make(1, r, Ton4ble::notes);
            hat.to = engine(drum + 2);
            for (int s = 2; s < 16; s += 6 - r) hat.seq.put(s, 42, 1, 70 + s * 3);
        }
        Ton4ble::Clip& bass = grid.make(2, r, Ton4ble::notes);
        bass.to = engine(tb);
        static constexpr int line[8] = {36, 36, 48, 39, 36, 43, 46, 34};
        for (int s = 0; s < 8; ++s) bass.seq.put(s * 2 + (s * (r + 1)) % 2, line[(s + r * 3) % 8], 1 + s % 2, 100);
        if (r != 1) {
            Ton4ble::Clip& chords = grid.make(3, r, Ton4ble::notes);
            chords.to = engine(chip);
            chords.seq.length = 32;
            for (int s = 0; s < 4; ++s)
                for (const int p : {48, 55, 60, 63}) chords.seq.put(s * 8, p + (s * 5 + r * 2) % 7, 7, 90);
        }
        if (r != 3) {
            Ton4ble::Clip& arp = grid.make(4, r, Ton4ble::arp);
            arp.to = engine(chip + 1), arp.octaves = 1 + r % 3, arp.mode = r * 2, arp.chord = {60, 63, 67, 70 + r};
        }
        if (r != 0) {
            Ton4ble::Clip& curve = grid.make(5, r, Ton4ble::curve);
            curve.key = r == 2 ? "param:master.level" : "param:tb303.1.cutoff", curve.length = 1 + r;
            for (int i = 0; i < Ton4ble::points; ++i) curve.at[at(i)] = 0.5f - 0.5f * std::cos(static_cast<float>(i) * 0.098f * static_cast<float>(r)) * (1.0f - static_cast<float>(i % (8 * r)) / 80.0f);
        }
    }
    if (world.sources)
        if (const std::vector<Source> list = world.sources(); !list.empty()) grid.make(6, 0, Ton4ble::source).from = grid.make(6, 2, Ton4ble::source).from = list.front().key;
    Ton4ble::Song& s = grid.songList[0];
    for (int k = 0; k < 4; ++k)
        for (int c = 0; c < 7; ++c)
            if (grid.clip(c, k) && (c + k) % 5 != 4) grid.placeBlock(s, {c, k, (k * 4 + (c % 3 == 2 ? 1 : 0)) * barTicks, (k * 4 + 4 + (c == 3 ? 2 : 0)) * barTicks, 0.0});
    if (what == "notes" || what == "full") choose(3, 0), full = what == "full";
    else if (what == "arp") choose(4, 2);
    else if (what == "curve") choose(5, 3);
    else if (what == "source") choose(6, 0);
    else if (what == "new") choose(7, 1);
    else if (what == "song") songPage = true, block = 3;
    if (what != "song" && !std::getenv("TWONK_TON4BLE_STILL")) grid.launchSet(0);
    if (what == "song") grid.playSong();
}
