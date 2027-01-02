#include "ArrangeView.hpp"

#include "NOTES/HIVE/HiveView.hpp"
#include "NOTES/NoteRoutes.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

/// @file ArrangeView.cpp
/// @brief The ARRANGE page drawn: its tools, the overview, the ruler, the tracks and what a finger does on them.

using N = widgets::Neon;

namespace {
constexpr float W = 2000.0f;
constexpr double bar = Arrange::bar, beat = Arrange::beat;
constexpr double grids[] = {bar, bar / 2, beat, beat / 2, beat / 4, beat / 8, 0.0};
constexpr const char* gridNames[] = {"BAR", "1/2", "BEAT", "1/8", "1/16", "1/32", "OFF"};
constexpr int gridCount = 7;
std::size_t at(int i) { return static_cast<std::size_t>(i); }
std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string placeName(double t)
{
    char text[24];
    const int n = static_cast<int>(t / (beat / 4.0) + 1e-6);
    std::snprintf(text, sizeof text, "%d.%d.%d", n / 16 + 1, n / 4 % 4 + 1, n % 4 + 1);
    return text;
}
}  // namespace

ImU32 ArrangeView::hueOf(const Track& t)
{
    static constexpr ImU32 hues[8] = {N::pink, N::cyan, N::yellow, N::green, N::orange, N::violet, N::blue, N::red};
    return hues[t.hue & 7];
}

const std::vector<Ton4bleView::Source>& ArrangeView::sources()
{
    if (const double now = ImGui::GetTime(); now - sourcesAt > 1.0) sourceList = world.clips->sources(), sourcesAt = now;
    return sourceList;
}
std::string ArrangeView::sourceName(const std::string& key)
{
    for (const Ton4bleView::Source& s : sources())
        if (s.key == key) return upper(s.name);
    return key.empty() ? "NO SEQUENCER" : upper(key.substr(key.find(':') + 1)) + " (GONE)";
}
std::string ArrangeView::nameOf(const Track& t)
{
    if (const double now = ImGui::GetTime(); now - namesAt > 1.0) names.clear(), namesAt = now;   // they are long to work out
    const std::string key = std::to_string(t.kind) + "/" + t.key + "/" + t.to.save() + "/" + t.draws + "/" + std::to_string(t.strip);
    const auto it = names.find(key);
    if (it != names.end()) return it->second;
    std::string s;
    if (t.kind == Track::audio) s = "AUDIO " + std::to_string(t.strip + 1);
    else if (t.kind == Track::curve) s = t.key.empty() ? "TURNS NOTHING" : world.clips->knobName(t.key);
    else if (t.to.where != Ton4ble::Target::none) s = world.clips->targetName(t.to);
    else s = t.draws.empty() ? "PLAYS NOTHING" : sourceName(t.draws);
    return names[key] = upper(s);
}
std::string ArrangeView::clipName(const Clip& c)
{
    if (c.kind == Clip::pattern) return sourceName(c.key);
    if (c.kind == Clip::audio) {
        const std::size_t slash = c.key.find_last_of('/');
        std::string s = slash == std::string::npos ? c.key : c.key.substr(slash + 1);
        if (s.size() > 4) s.resize(s.size() - 4);
        return upper(s);
    }
    return std::to_string(c.list.size()) + (c.list.size() == 1 ? " NOTE" : " NOTES");
}

View::LiveTarget ArrangeView::liveTarget() const
{
    LiveTarget live;
    const Track* t = arrange.track(trackId);
    if (!t || t->kind != Track::instrument) return live;
    int index = 0;
    if (t->to.where == Ton4ble::Target::midi) live.kind = LiveTarget::device, live.destination = t->to.number, live.channel = t->to.channel;
    else if (t->to.where == Ton4ble::Target::engine && HiveView::targetKind(t->to.number, index) == HiveView::synth) live.kind = LiveTarget::instrument, live.target = index;
    else if (t->to.where != Ton4ble::Target::none) live.kind = LiveTarget::drums;
    return live;
}

double ArrangeView::grid() const { return grids[std::clamp(snap, 0, gridCount - 1)]; }
double ArrangeView::down(double t) const { return std::max(0.0, grid() > 0.0 ? std::floor(t / grid() + 1e-6) * grid() : t); }
double ArrangeView::near(double t) const { return std::max(0.0, grid() > 0.0 ? std::round(t / grid()) * grid() : t); }
double ArrangeView::place() const { return arrange.heard() >= 0.0 ? arrange.heard() : arrange.cursor; }
void ArrangeView::fitSong() { first = 0.0, span = std::max(4.0 * bar, arrange.length() + bar), follow = false; }

// --- what is written ------------------------------------------------------------------------------------------
void ArrangeView::remember(const std::string& what)
{
    const double now = ImGui::GetTime();
    const bool same = !what.empty() && what == lastEdit && now - lastEditAt < 1.5;
    lastEdit = what, lastEditAt = now;
    if (same) return;
    undo.push_back(arrange.song), redo.clear();
    if (undo.size() > 40) undo.erase(undo.begin());
}
void ArrangeView::back(std::vector<Arrange::Song>& from, std::vector<Arrange::Song>& to)
{
    if (from.empty()) return;
    to.push_back(arrange.song);
    arrange.song = from.back(), from.pop_back();
    lastEdit.clear(), part = -1;
    if (chosen != What::clip || !arrange.clip(clipId)) choose(What::nothing, trackId);
}
void ArrangeView::choose(What what, unsigned track, unsigned clip, int index)
{
    if (clip != clipId || what != chosen) letGo(), note = -1;
    chosen = what, trackId = track, clipId = clip, part = index, page = 0;
    if (what != What::clip) full = false;
}
void ArrangeView::copy()
{
    clipBoard.clear(), eventBoard.clear();
    if (const Clip* c = chosen == What::clip ? arrange.clip(clipId) : nullptr) clipBoard.push_back(*c);
    if (const Track* t = arrange.track(trackId); t && chosen == What::event && part >= 0 && part < static_cast<int>(t->events.size())) eventBoard.push_back(t->events[at(part)]);
}
void ArrangeView::paste(double when)
{
    Track* t = arrange.track(trackId);
    if (!t) return;
    if (!clipBoard.empty() && t->kind == (clipBoard[0].kind == Clip::audio ? Track::audio : Track::instrument)) {
        remember();
        Clip c = clipBoard[0];
        c.id = 0, c.from = when;
        const Clip& put = arrange.place(*t, c);
        choose(What::clip, trackId, put.id);
    } else if (!eventBoard.empty() && t->kind != Track::curve) {
        remember();
        Event e = eventBoard[0];
        e.at = when, t->events.push_back(e), Arrange::sort(*t);
    }
}
void ArrangeView::erase()
{
    Track* t = arrange.track(trackId);
    if (chosen == What::marker) {
        if (part < 0 || part >= static_cast<int>(arrange.song.markers.size())) return;
        remember(), arrange.song.markers.erase(arrange.song.markers.begin() + part);
    } else if (!t) {
        return;
    } else if (chosen == What::clip) {
        remember(), t->clips.erase(std::remove_if(t->clips.begin(), t->clips.end(), [&](const Clip& c) { return c.id == clipId; }), t->clips.end());
    } else if (chosen == What::event && part >= 0 && part < static_cast<int>(t->events.size())) {
        remember(), t->events.erase(t->events.begin() + part);
    } else if (chosen == What::point && part >= 0 && part < static_cast<int>(t->points.size())) {
        remember(), t->points.erase(t->points.begin() + part);
    } else {
        return;
    }
    choose(What::nothing, trackId);
}
bool ArrangeView::sure(const char* id, const char* word, float x, float y, float w, float h)
{
    const double now = ImGui::GetTime();
    const bool asked = sureOf == id && now - sureAt < 2.5;
    if (!ui.button(id, asked ? "SURE?" : word, x, y, w, h, N::red, asked, 2.5f)) return false;
    if (asked) { sureOf.clear(); return true; }
    sureOf = id, sureAt = now;
    return false;
}

// ================================================================================================
void ArrangeView::draw(ImVec2 pos, ImVec2 size)
{
    if (!world.clips) return;
    const float high = W * size.y / size.x;
    ImGui::PushID("arrange");
    ui.fit(pos, size, W, high);
    ui.fill(0, 0, W, high, N::night);
    // what was chosen may be gone: a session loaded, a track taken out
    if (chosen != What::fresh && chosen != What::marker && trackId && !arrange.track(trackId)) choose(What::nothing);
    if (chosen == What::clip && !arrange.clip(clipId)) choose(What::nothing, trackId);
    laneX = 248.0f, laneW = W - 8.0f - laneX;
    if (follow && arrange.heard() >= 0.0 && doing == Doing::idle && (arrange.heard() < first || arrange.heard() >= first + span)) first = std::floor(arrange.heard() / bar) * bar;
    tools(8.0f);
    const float foot = high - 8.0f;
    const bool open = chosen != What::nothing;
    float top = 112.0f;
    if (!(full && open)) {
        overview(top, 26.0f), ruler(top + 30.0f, 38.0f);
        top += 72.0f;
        const float end = open ? top + (foot - top) * 0.50f - 8.0f : foot;
        lanes(top, end);
        top = end + 8.0f;
    }
    if (open) editor(top, foot);
    ui.scanlines(0, 0, W, high, 0.06f);
    ImGui::PopID();
}

void ArrangeView::tools(float y)
{
    const float h = 46.0f;
    const double now = ImGui::GetTime();
    ui.torn("ARRANGE", 14, y + h * 0.5f, 226, 5.2f, N::white, std::fmod(now, 4.1) < 0.12 ? 7.0f : 2.5f);
    float x = laneX;
    const auto next = [&](float w) { const float a = x; x += w + 7.0f; return a; };
    const bool on = arrange.on();
    if (ui.button("loop", "LOOP", next(96), y, 96, h, N::green, !on, 3.0f) && on) world.toggle();
    if (ui.button("songmode", "SONG", next(96), y, 96, h, N::pink, on, 3.0f) && !on) world.toggle();
    if (ui.button("start", "TO START", next(140), y, 140, h, N::white, false, 2.5f)) world.locate(0.0), first = 0.0;
    if (ui.button("cycle", "CYCLE", next(110), y, 110, h, N::yellow, arrange.cycle, 2.5f)) arrange.cycle = !arrange.cycle;
    if (ui.button("others", arrange.othersRest ? "OTHERS REST" : "OTHERS PLAY", next(190), y, 190, h, N::orange, arrange.othersRest, 2.5f)) arrange.othersRest = !arrange.othersRest;
    if (ui.button("mark", "+ MARK", next(120), y, 120, h, N::yellow, false, 2.5f)) {
        const double when = near(place());
        auto& list = arrange.song.markers;
        auto it = std::find_if(list.begin(), list.end(), [&](const Arrange::Marker& m) { return std::fabs(m.at - when) < 1.0; });
        if (it == list.end()) {
            remember();
            it = list.insert(std::upper_bound(list.begin(), list.end(), when, [](double t, const Arrange::Marker& m) { return t < m.at; }), {when, std::string(1, static_cast<char>('A' + static_cast<int>(list.size()) % 26))});
        }
        choose(What::marker, trackId, 0, static_cast<int>(it - list.begin()));
    }
    if (ui.button("undo", "UNDO", next(96), y, 96, h, N::red, false, 2.5f, !undo.empty())) back(undo, redo);
    if (ui.button("redo", "REDO", next(96), y, 96, h, N::red, false, 2.5f, !redo.empty())) back(redo, undo);
    if (ui.button("fit", "FIT", next(74), y, 74, h, N::blue, false, 2.5f)) fitSong();
    if (const int by = ui.stepper("zoom", "ZOOM", next(160), y, 160, h, N::blue, 2.5f)) {
        const double middle = first + span * 0.5;
        span = std::clamp(by > 0 ? span / 1.5 : span * 1.5, beat, 2000.0 * bar), first = std::max(0.0, middle - span * 0.5);
    }
    if (const int by = ui.stepper("tall", "TRACKS", next(170), y, 170, h, N::blue, 2.5f)) tall = std::clamp(by > 0 ? tall * 1.3f : tall / 1.3f, 34.0f, 260.0f);
    if (ui.button("follow", "FOLLOW", x, y, W - 8.0f - x, h, N::green, follow, 2.5f)) follow = !follow;

    y += h + 6.0f, x = 8.0f;
    if (ui.button("new", "+ TRACK", next(233), y, 233, h, N::pink, chosen == What::fresh, 3.0f)) choose(chosen == What::fresh ? What::nothing : What::fresh, trackId);
    static constexpr const char* words[] = {"HAND", "DRAW", "EVENT", "CUT", "ERASE"};
    static constexpr ImU32 hues[] = {N::white, N::pink, N::orange, N::cyan, N::red};
    for (int k = 0; k < static_cast<int>(Tool::count); ++k) {
        ImGui::PushID(k);
        if (ui.button("tool", words[k], next(112), y, 112, h, hues[k], tool == static_cast<Tool>(k), 2.5f)) tool = static_cast<Tool>(k);
        ImGui::PopID();
    }
    x += 8.0f;
    if (const int by = ui.stepper("snap", std::string("SNAP ") + gridNames[snap], next(220), y, 220, h, N::yellow, 2.5f)) snap = std::clamp(snap + by, 0, gridCount - 1);
    x += 8.0f;
    const Clip* c = chosen == What::clip ? arrange.clip(clipId) : nullptr;
    const bool thing = c || chosen == What::event || chosen == What::point || chosen == What::marker;
    if (ui.button("copy", "COPY", next(100), y, 100, h, N::blue, false, 2.5f, c || chosen == What::event)) copy();
    if (ui.button("paste", "PASTE", next(110), y, 110, h, N::blue, false, 2.5f, trackId && (!clipBoard.empty() || !eventBoard.empty()))) paste(near(place()));
    if (ui.button("double", "DOUBLE", next(120), y, 120, h, N::blue, false, 2.5f, c != nullptr)) {
        const std::vector<Clip> kept = clipBoard;
        copy(), paste(c->to()), clipBoard = kept;
    }
    if (ui.button("mute", "MUTE", next(100), y, 100, h, N::orange, c && c->mute, 2.5f, c != nullptr)) remember(), arrange.clip(clipId)->mute = !c->mute;
    if (ui.button("delete", "DELETE", next(120), y, 120, h, N::red, false, 2.5f, thing)) erase();
    ui.write(placeName(place()), x, y + h * 0.5f, W - 10.0f - x, 4.5f, arrange.heard() >= 0.0 ? N::white : N::dim, 1);
}

void ArrangeView::overview(float y, float h)
{
    const double all = std::max({arrange.length() + bar, first + span, 8.0 * bar});
    const auto ox = [&](double t) { return laneX + static_cast<float>(t / all) * laneW; };
    ImGui::SetCursorScreenPos(ui.at(laneX, y));
    ImGui::InvisibleButton("overview", ImVec2(ui.across(laneW), ui.px(h)));
    if (ImGui::IsItemActive()) {
        const double t = static_cast<double>((ui.under(ImGui::GetIO().MousePos).x - laneX) / laneW) * all;
        first = std::max(0.0, t - span * 0.5), follow = false;
    }
    ui.write("THE SONG", 8, y + h * 0.5f, laneX - 20, 2.0f, N::dim, -1);
    ui.fill(laneX, y, laneW, h, IM_COL32(14, 11, 38, 255));
    const float one = std::min(7.0f, (h - 4.0f) / static_cast<float>(std::max<std::size_t>(1, arrange.song.tracks.size())));
    for (std::size_t i = 0; i < arrange.song.tracks.size(); ++i) {
        const Track& t = arrange.song.tracks[i];
        const ImU32 c = N::tint(hueOf(t), arrange.audible(t) ? 0.85f : 0.25f);
        const float ty = y + 2.0f + one * static_cast<float>(i);
        for (const Clip& k : t.clips) ui.fill(ox(k.from), ty, std::max(1.5f, ox(k.to()) - ox(k.from) - 1.0f), std::max(1.0f, one - 1.0f), c);
        for (std::size_t p = 1; p < t.points.size(); ++p) ui.fill(ox(t.points[p - 1].at), ty + one * 0.3f, ox(t.points[p].at) - ox(t.points[p - 1].at), std::max(1.0f, one * 0.4f), c);
        for (const Event& e : t.events) ui.fill(ox(e.at), ty, 2, one, N::white);
    }
    ui.frame(ox(first), y, std::max(6.0f, ox(first + span) - ox(first)), h, N::white, 2.0f, 5.0f);
    ui.fill(ox(place()) - 1, y, 3, h, N::red);
}

void ArrangeView::ruler(float y, float h)
{
    auto& marks = arrange.song.markers;
    ImGui::SetCursorScreenPos(ui.at(laneX, y));
    ImGui::InvisibleButton("ruler", ImVec2(ui.across(laneW), ui.px(h)));
    const float mx = ui.under(ImGui::GetIO().MousePos).x;
    const double t = std::max(0.0, tOf(mx));
    if (ImGui::IsItemActivated()) rangeFrom = t, pressedAt.x = mx;
    if (ImGui::IsItemActive() && std::fabs(mx - pressedAt.x) > 14.0f) {   // drawn along: the cycle
        const double step = std::max(grid(), beat / 2.0);
        const double a = std::floor(std::min(rangeFrom, t) / step + 1e-6) * step, b = std::ceil(std::max(rangeFrom, t) / step - 1e-6) * step;
        arrange.cycleFrom = a, arrange.cycleTo = std::max(a + step, b), pressedAt.x = -1e6f;
    }
    if (ImGui::IsItemDeactivated()) {
        if (pressedAt.x > -1e5f) {   // tapped
            int mark = -1;
            for (int i = 0; i < static_cast<int>(marks.size()); ++i)
                if (const float d = mx - xOf(marks[at(i)].at); d > -12.0f && d < 60.0f && ui.under(ImGui::GetIO().MousePos).y < y + h * 0.5f) mark = i;
            if (mark >= 0) world.locate(marks[at(mark)].at), choose(What::marker, trackId, 0, mark);
            else world.locate(near(t));
        }
        pressedAt.x = 0.0f;
    }
    ui.fill(laneX, y, laneW, h, N::tint(N::violet, 0.18f));
    ui.dl->PushClipRect(ui.at(laneX, y), ui.at(laneX + laneW, y + h), true);
    const float ca = xOf(arrange.cycleFrom), cb = xOf(arrange.cycleTo);
    ui.fill(ca, y + h - 9, cb - ca, 9, N::tint(N::yellow, arrange.cycle ? 0.9f : 0.28f));
    // numbers as close as they can be read
    const float one = static_cast<float>(bar / span) * laneW;
    int every = 1;
    while (one * static_cast<float>(every) < 52.0f) every *= every == 1 ? 2 : 2;
    for (int b = static_cast<int>(first / bar) / every * every; b * bar < first + span; b += every) {
        const float x = xOf(b * bar);
        ui.fill(x, y + h * 0.45f, 2, h * 0.55f, N::tint(N::white, 0.5f));
        ui.write(std::to_string(b + 1), x + 6, y + h * 0.58f, one * static_cast<float>(every) - 8, 2.3f, N::white, -1);
        if (every == 1 && one > 190.0f)
            for (int q = 1; q < 4; ++q) ui.fill(x + one * static_cast<float>(q) / 4.0f, y + h * 0.66f, 1.5f, h * 0.34f, N::tint(N::white, 0.35f));
    }
    for (std::size_t i = 0; i < marks.size(); ++i) {
        const float x = xOf(marks[i].at), w = 14.0f + 12.0f * static_cast<float>(marks[i].name.size());
        const bool lit = chosen == What::marker && part == static_cast<int>(i);
        ui.fill(x, y, w, h * 0.40f, lit ? N::white : N::tint(N::yellow, 0.9f));
        ui.write(marks[i].name, x + 5, y + h * 0.20f, w - 8, 2.0f, N::night, -1);
        ui.fill(x, y, 2, h, N::yellow);
    }
    ui.dl->PopClipRect();
}

// --- the tracks --------------------------------------------------------------------------------------------------
void ArrangeView::lanes(float top, float foot)
{
    shownH = foot - top;
    const auto& tracks = arrange.song.tracks;
    scroll = std::clamp(scroll, 0.0f, std::max(0.0f, tall * static_cast<float>(tracks.size()) - shownH));
    if (tracks.empty()) {
        ui.group("AN EMPTY SONG", 8, top, W - 16, shownH, N::violet);
        ui.write("+ TRACK PUTS AN INSTRUMENT, SOUND FILES OR A CURVE HERE", 8, top + shownH * 0.42f, W - 16, 3.0f, N::white);
        ui.write("ALL GENERATORS MAKES A TRACK OF EACH SEQUENCER THERE IS", 8, top + shownH * 0.42f + 30, W - 16, 2.5f, N::dim);
        return;
    }
    hand(top, foot);
    ui.dl->PushClipRect(ui.at(0, top), ui.at(W, foot), true);
    for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
        const float y = top - scroll + tall * static_cast<float>(i);
        if (y + tall < top || y > foot) continue;
        ui.fill(laneX, y, laneW, tall - 2, tracks[at(i)].id == trackId ? IM_COL32(24, 18, 58, 255) : i % 2 ? IM_COL32(14, 11, 38, 255) : IM_COL32(10, 8, 28, 255));
    }
    const float one = static_cast<float>(bar / span) * laneW;
    int every = 1;
    while (one * static_cast<float>(every) < 14.0f) every *= 2;
    for (int b = static_cast<int>(first / bar) / every * every; b * bar < first + span; b += every) {
        if (b * bar >= first) ui.fill(xOf(b * bar), top, 1.5f, shownH, N::tint(N::violet, b % (4 * every) ? 0.20f : 0.48f));
        if (one > 120.0f)
            for (int q = 1; q < 4; ++q)
                if (const float x = xOf(b * bar + q * beat); x > laneX) ui.fill(x, top, 1.0f, shownH, N::tint(N::violet, 0.13f));
    }
    ui.dl->PushClipRect(ui.at(laneX, top), ui.at(laneX + laneW, foot), true);
    if (arrange.cycle) ui.fill(xOf(arrange.cycleFrom), top, xOf(arrange.cycleTo) - xOf(arrange.cycleFrom), shownH, N::tint(N::yellow, 0.06f));
    for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
        const Track& t = tracks[at(i)];
        const float y = top - scroll + tall * static_cast<float>(i), h = tall - 3.0f;
        if (y + tall < top || y > foot) continue;
        const ImU32 c = N::tint(hueOf(t), arrange.audible(t) ? 1.0f : 0.35f);
        for (const Clip& k : t.clips) {
            const float x = xOf(k.from), w = std::max(3.0f, xOf(k.to()) - x - 2.0f);
            if (x + w < laneX || x > laneX + laneW) continue;
            const bool lit = chosen == What::clip && k.id == clipId, now = arrange.heard() >= k.from && arrange.heard() < k.to();
            const ImU32 kc = k.mute ? N::tint(N::dim, 0.5f) : c;
            ui.fill(x, y, w, h, N::tint(kc, now && !k.mute ? 0.26f : 0.13f));
            const float nameH = h > 52.0f ? 18.0f : 0.0f;
            clipPicture(k, x, y + nameH, w, h - nameH, kc);
            if (nameH > 0.0f) {
                const float from = std::max(x, laneX) + 7.0f;
                ui.fill(x, y, w, nameH, N::tint(kc, 0.35f));
                if (x + w - from > 30.0f) ui.write(clipName(k), from, y + nameH * 0.5f, x + w - from - 6, 1.8f, N::white, -1);
            }
            ui.frame(x, y, w, h, lit ? N::white : kc, 2.0f, lit ? 8.0f : 0.0f);
            if (w > 40.0f) ui.fill(x + w - 7, y + h * 0.3f, 3, h * 0.4f, N::tint(N::white, 0.55f));
        }
        if (t.kind == Track::curve && !t.points.empty()) {
            std::vector<ImVec2> line;
            const auto level = [&](float v) { return y + 6.0f + (h - 12.0f) * (1.0f - v); };
            for (float x = laneX; x <= laneX + laneW; x += 5.0f) line.push_back(ui.at(x, level(Arrange::curveAt(t.points, std::max(0.0, tOf(x))))));
            for (std::size_t k = 0; k + 1 < line.size(); ++k) ui.dl->AddRectFilled(ImVec2(std::floor(line[k].x), line[k].y), ImVec2(std::floor(line[k + 1].x), ui.at(0, y + h).y), N::tint(c, 0.12f));
            ui.path(line.data(), static_cast<int>(line.size()), c, 2.5f, 5.0f);
            for (int k = 0; k < static_cast<int>(t.points.size()); ++k) {
                const float x = xOf(t.points[at(k)].at);
                if (x < laneX - 10 || x > laneX + laneW + 10) continue;
                const bool lit = chosen == What::point && t.id == trackId && part == k;
                const float r = lit ? 9.0f : 6.0f;
                ui.fill(x - r, level(t.points[at(k)].v) - r, 2 * r, 2 * r, lit ? N::white : c);
                ui.frame(x - r, level(t.points[at(k)].v) - r, 2 * r, 2 * r, N::night, 1.5f);
            }
        }
        for (int k = 0; k < static_cast<int>(t.events.size()); ++k)
            if (const float x = xOf(t.events[at(k)].at); x > laneX - 90 && x < laneX + laneW) eventPicture(t, t.events[at(k)], x, y, h, chosen == What::event && t.id == trackId && part == k);
    }
    const double end = arrange.length();
    if (const float x = std::max(laneX, xOf(end)); end > 0.0 && x < laneX + laneW) ui.fill(x, top, laneX + laneW - x, shownH, IM_COL32(3, 2, 10, 110)), ui.fill(x, top, 2, shownH, N::tint(N::red, 0.8f));
    if (const double p = place(); p >= first) ui.line(xOf(p), top, xOf(p), foot, arrange.heard() >= 0.0 ? N::white : N::red, 3.0f, 8.0f);
    ui.dl->PopClipRect();
    heads(top, foot);
    ui.dl->PopClipRect();
}

void ArrangeView::heads(float top, float foot)
{
    auto& tracks = arrange.song.tracks;
    for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
        Track& t = tracks[at(i)];
        const float y = top - scroll + tall * static_cast<float>(i), h = tall - 3.0f, w = laneX - 14.0f;
        // only what is wholly in sight is touched: a button half under the ruler would be both
        if (y + tall < top || y > foot) continue;
        const bool can = y + h * 0.5f > top && y + h * 0.5f < foot, lit = t.id == trackId;
        const ImU32 c = hueOf(t);
        ImGui::PushID(static_cast<int>(t.id));
        ui.fill(8, y, w, h, IM_COL32(12, 10, 34, 255));
        ui.fill(8, y, 8, h, c);
        const float bw = 40.0f, bh = std::min(h - 4.0f, 40.0f), by = h > 76.0f ? y + h - bh - 3.0f : y + (h - bh) * 0.5f;
        if (can) {
            ImGui::SetCursorScreenPos(ui.at(8, y));
            ImGui::SetNextItemAllowOverlap();
            if (ImGui::InvisibleButton("head", ImVec2(ui.across(w), ui.px(h)))) choose(chosen == What::track && lit ? What::nothing : What::track, t.id);
            if (ui.button("m", "M", 8 + w - 2 * bw - 6, by, bw, bh, N::orange, t.mute, 2.5f)) remember(), t.mute = !t.mute;
            if (t.kind != Track::curve && ui.button("s", "S", 8 + w - bw - 2, by, bw, bh, N::yellow, t.solo, 2.5f)) remember(), t.solo = !t.solo;
        }
        static constexpr const char* kinds[] = {"PLAYS", "SOUND", "TURNS"};
        const std::string name = nameOf(t);
        if (h > 76.0f) {
            ui.write(name, 24, y + 20, w - 22, 2.5f, lit ? N::white : N::mix(c, N::white, 0.5f), -1);
            ui.write(kinds[t.kind], 24, by + bh * 0.5f, w - 2 * bw - 34, 2.0f, N::dim, -1);
        } else {
            ui.write(name, 24, y + h * 0.5f, w - 2 * bw - 32, 2.2f, lit ? N::white : N::mix(c, N::white, 0.5f), -1);
        }
        ui.frame(8, y, w, h, N::tint(lit ? N::white : c, lit ? 1.0f : 0.5f), 2.0f);
        ImGui::PopID();
    }
}

void ArrangeView::wave(const Clip& c, float x, float y, float w, float h, ImU32 colour, double from, double length)
{
    // from, length: ticks of the clip that x .. x + w shows
    const auto sound = world.sound(c.key);
    if (!sound) {
        const std::string why = world.soundError(c.key);
        ui.write(why.empty() ? "LOADING" : upper(why), x + 6, y + h * 0.5f, w - 12, 2.0f, why.empty() ? N::dim : N::red, -1);
        return;
    }
    const double bpm = std::max(1.0, world.tempo()), once = std::max(0.001, sound->seconds);
    const double perTick = c.beats > 0.0 ? once / (c.beats * beat) : 60.0 / bpm / beat;   // seconds of it a tick
    const double start = c.beats > 0.0 ? c.offset * perTick : c.into;
    const double count = static_cast<double>(sound->peaks.size());
    const float step = 3.0f, scale = std::pow(10.0f, c.gain / 20.0f);
    for (float px = std::max(x, laneX - 4.0f); px < std::min(x + w, W); px += step) {
        double s = start + (from + static_cast<double>((px - x) / w) * length) * perTick;
        if (s < 0.0) continue;
        if (c.around) s = std::fmod(s, once);
        if (s >= once) break;
        const int a = static_cast<int>(s / once * count), b = std::min(static_cast<int>(count), a + std::max(1, static_cast<int>(static_cast<double>(step / w) * length * perTick / once * count)));
        float most = 0.0f;
        for (int k = a; k < b; k += std::max(1, (b - a) / 24)) most = std::max(most, sound->peaks[at(k)]);
        const float v = std::clamp(most * scale, 0.02f, 1.0f) * h * 0.92f;
        ui.fill(px, y + (h - v) * 0.5f, step - 1.0f, v, colour);
    }
}

void ArrangeView::clipPicture(const Clip& c, float x, float y, float w, float h, ImU32 colour)
{
    if (c.kind == Clip::audio) {
        wave(c, x, y, w, h, N::tint(colour, 0.85f), 0.0, c.length);
        const float perSecond = w / static_cast<float>(c.length / beat * 60.0 / std::max(1.0, world.tempo()));
        if (c.fadeIn > 0.0f) ui.line(x, y + h, x + std::min(w, c.fadeIn * perSecond), y, N::white, 1.5f);
        if (c.fadeOut > 0.0f) ui.line(x + w - std::min(w, c.fadeOut * perSecond), y, x + w, y + h, N::white, 1.5f);
    } else if (c.kind == Clip::pattern) {   // it is written elsewhere: bars that stand for it
        const float step = std::max(5.0f, static_cast<float>(beat / 4.0 / span) * laneW);
        const int from = std::max(0, static_cast<int>((laneX - x) / step));
        for (int i = from; static_cast<float>(i) * step < w - 3 && x + static_cast<float>(i) * step < W; ++i) {
            const int cell = static_cast<int>(static_cast<double>(static_cast<float>(i) * step / w) * c.length / (beat / 4.0)) % 16;
            const float v = (h - 6.0f) * (0.15f + 0.75f * N::share(cell * 13 + static_cast<int>(c.key.size()) * 7 + (c.key.empty() ? 0 : c.key.back())));
            ui.fill(x + static_cast<float>(i) * step + 1, y + h - 3 - v, step * 0.55f, v, N::tint(colour, 0.5f));
        }
    } else if (!c.list.empty()) {
        int low = 127, high = 0;
        for (const Arrange::Note& n : c.list) low = std::min(low, n.pitch), high = std::max(high, n.pitch);
        const float range = static_cast<float>(std::max(11, high - low)), th = std::clamp((h - 6.0f) / (range + 1.0f), 2.0f, 12.0f), perTick = w / static_cast<float>(c.length);
        const double once = std::max(1.0, c.content);
        const double seen = static_cast<double>((laneX - x) / perTick), until = std::min(c.length, static_cast<double>((W - x) / perTick));
        for (double turn = -c.offset; turn < until; turn += once) {
            if (turn + once < seen) continue;
            if (turn > 0.5) ui.fill(x + static_cast<float>(turn) * perTick, y, 1, h, N::tint(N::white, 0.35f));
            if (static_cast<float>(once) * perTick < 6.0f) continue;
            for (const Arrange::Note& n : c.list) {
                const double from = std::max(0.0, turn + n.at), to = std::min({turn + n.at + n.length, c.length, turn + once});
                if (n.at >= once || to <= from) continue;
                const float ny = y + h - 3 - th - (static_cast<float>(n.pitch - low) + (range - static_cast<float>(high - low)) * 0.5f) / range * (h - 6 - th);
                ui.fill(x + static_cast<float>(from) * perTick, ny, std::max(2.0f, static_cast<float>(to - from) * perTick - 1.0f), th, N::tint(colour, 0.4f + 0.6f * static_cast<float>(n.velocity) / 127.0f));
            }
        }
    }
}

void ArrangeView::eventPicture(const Track& t, const Event& e, float x, float y, float h, bool lit)
{
    std::string word;
    switch (e.what) {
    case Event::controller: word = "CC" + std::to_string(e.a) + " " + std::to_string(e.b); break;
    case Event::program: word = "PRG " + std::to_string(e.b + 1); break;
    case Event::bend: word = "BEND"; break;
    case Event::pressure: word = "PRES"; break;
    case Event::message: word = e.key.substr(0, 8); break;
    case Event::value: word = e.key.empty() ? "SET" : "=" + world.valueText(e.key, e.v); break;
    case Event::set: word = "SET " + std::to_string(e.a + 1); break;
    case Event::launch: word = "CLIP " + std::to_string(e.a + 1) + "/" + std::to_string(e.b + 1); break;
    default: word = "STOP"; break;
    }
    const bool midi = e.what < Event::value, lost = midi && (t.kind != Track::instrument || t.to.where == Ton4ble::Target::none);
    const ImU32 c = lost ? N::red : e.what >= Event::set ? N::green : N::orange;
    const float w = 10.0f + 12.0f * static_cast<float>(word.size()), fh = std::min(h * 0.5f, 22.0f), fy = y + h - fh;
    ui.fill(x - 1, y, 2.5f, h, lit ? N::white : c);
    ui.fill(x, fy, w, fh, lit ? N::white : N::mix(c, N::night, 0.35f));
    ui.write(upper(word), x + 5, fy + fh * 0.5f, w - 6, 2.0f, lit ? N::night : N::white, -1);
}

// --- a finger on them -------------------------------------------------------------------------------------------
ArrangeView::Hit ArrangeView::hit(ImVec2 m, float top) const
{
    Hit h;
    const int i = static_cast<int>(std::floor((m.y - top + scroll) / tall));
    if (i < 0 || i >= static_cast<int>(arrange.song.tracks.size())) return h;
    h.track = i;
    const Track& t = arrange.song.tracks[at(i)];
    const float y = top - scroll + tall * static_cast<float>(i);
    float nearest = 20.0f;
    for (int k = 0; k < static_cast<int>(t.points.size()); ++k)
        if (const float d = std::hypot(m.x - xOf(t.points[at(k)].at), m.y - (y + 6.0f + (tall - 15.0f) * (1.0f - t.points[at(k)].v))); d < nearest) nearest = d, h.what = What::point, h.index = k;
    if (h.what == What::point) return h;
    // the flags at the lane's foot, over the clips
    for (int k = static_cast<int>(t.events.size()); k-- > 0;)
        if (const float d = m.x - xOf(t.events[at(k)].at); d > -8.0f && d < 70.0f && m.y > y + tall - std::min(tall * 0.5f, 26.0f)) { h.what = What::event, h.index = k; return h; }
    for (int k = 0; k < static_cast<int>(t.clips.size()); ++k) {
        const float a = xOf(t.clips[at(k)].from), b = xOf(t.clips[at(k)].to()), edge = std::min(30.0f, (b - a) * 0.28f);
        if (m.x < a || m.x >= b) continue;
        h.what = What::clip, h.index = k, h.zone = m.x > b - edge ? 1 : m.x < a + edge * 0.7f ? -1 : 0;
    }
    return h;
}

void ArrangeView::hand(float top, float foot)
{
    ImGui::SetCursorScreenPos(ui.at(laneX, top));
    ImGui::InvisibleButton("lanes", ImVec2(ui.across(laneW), ui.px(foot - top)));
    const ImGuiIO& io = ImGui::GetIO();
    const bool held = ImGui::IsItemActive();
    const ImVec2 m = ui.under(io.MousePos);
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
        if (io.KeyCtrl) {
            const double t = tOf(m.x);
            span = std::clamp(span * std::pow(1.2, -static_cast<double>(io.MouseWheel)), beat, 2000.0 * bar);
            first = std::max(0.0, t - static_cast<double>((m.x - laneX) / laneW) * span);
        } else if (io.KeyShift) first = std::max(0.0, first - static_cast<double>(io.MouseWheel) * span * 0.08), follow = false;
        else scroll -= io.MouseWheel * 40.0f;
    }
    // two fingers: along and up apart
    const ImVec2* other = nullptr;
    ImVec2 second;
    for (const widgets::touch::Finger* f : widgets::touch::down())
        if (const ImVec2 s = ui.under(f->start); f->owner == 0 && s.x >= laneX && s.y >= top && s.y < foot) second = ui.under(f->pos), other = &second;
    if (held && other) {
        const float dx = std::fabs(m.x - other->x), dy = std::fabs(m.y - other->y), cx = (m.x + other->x) * 0.5f, cy = (m.y + other->y) * 0.5f;
        if (doing != Doing::pinch) {
            if (changed) arrange.song = before, changed = false;   // it was no edit after all
            doing = Doing::pinch, follow = false;
            pinched = {dx, dy, tall, span, tOf(cx), (cy - top + scroll) / tall};
        }
        if (pinched.dx > 90.0f) span = std::clamp(pinched.span * static_cast<double>(pinched.dx / std::max(30.0f, dx)), beat, 2000.0 * bar);
        if (pinched.dy > 90.0f) tall = std::clamp(pinched.tall * std::max(30.0f, dy) / pinched.dy, 34.0f, 260.0f);
        first = std::max(0.0, pinched.tick - static_cast<double>((cx - laneX) / laneW) * span);
        scroll = std::max(0.0f, pinched.lane * tall - (cy - top));
        return;
    }
    if (doing == Doing::pinch) doing = Doing::done;
    if (ImGui::IsItemActivated() && doing == Doing::idle) {
        doing = Doing::pressed, before = arrange.song, changed = false;
        pressedAt = last = m, pressedTick = std::max(0.0, tOf(m.x)), firstWas = first, scrollWas = scroll;
        grabbed = hit(m, top);
    }
    if (held && doing == Doing::pressed && std::hypot(m.x - pressedAt.x, m.y - pressedAt.y) > 12.0f) {
        const bool curve = grabbed.track >= 0 && arrange.song.tracks[at(grabbed.track)].kind == Track::curve;
        if (tool == Tool::erase) doing = Doing::wipe;
        else if (tool == Tool::draw && grabbed.track >= 0 && grabbed.what == What::nothing) doing = Doing::sketch;
        else if (tool == Tool::cut || grabbed.what == What::nothing) doing = Doing::pan;
        else if (grabbed.what == What::clip) doing = grabbed.zone > 0 ? Doing::longer : grabbed.zone < 0 ? Doing::sooner : Doing::move;
        else doing = Doing::movePart;
        if (doing == Doing::sketch && !curve) {   // a clip as long as it is drawn
            const Track& t = arrange.song.tracks[at(grabbed.track)];
            if (t.kind == Track::audio) doing = Doing::pan;
            else addAt(grabbed.track, pressedTick);
        }
        if (doing == Doing::movePart) choose(grabbed.what, arrange.song.tracks[at(grabbed.track)].id, 0, grabbed.index);
    }
    if (held && doing != Doing::idle && doing != Doing::pressed && doing != Doing::done) drag(m, top);
    last = m;
    if (!held && doing != Doing::idle) {
        if (doing == Doing::pressed) {
            const float y = top - scroll + tall * static_cast<float>(std::max(0, grabbed.track));
            tap(grabbed, pressedTick, std::clamp(1.0f - (pressedAt.y - y - 6.0f) / (tall - 15.0f), 0.0f, 1.0f));
        }
        if (changed) {
            std::swap(arrange.song, before);   // UNDO is of how it was
            remember();
            std::swap(arrange.song, before);
            changed = false;
        }
        doing = Doing::idle;
    }
}

void ArrangeView::addAt(int track, double t)
{
    Track& k = arrange.song.tracks[at(track)];
    Clip c;
    c.from = grid() > 0.0 ? down(t) : t;
    if (!k.draws.empty()) c.kind = Clip::pattern, c.key = k.draws;
    c.length = c.content = std::max(beat, grid() > 0.0 ? std::max(grid(), bar) : bar);
    for (const Clip& o : k.clips)   // up to the next one
        if (o.from > c.from + 0.5) c.length = std::min(c.length, o.from - c.from);
    changed = true;
    const unsigned id = arrange.place(k, c).id;
    choose(What::clip, k.id, id);
}

void ArrangeView::tap(const Hit& h, double t, float value)
{
    if (h.track < 0) { choose(What::nothing); return; }
    Track& k = arrange.song.tracks[at(h.track)];
    const unsigned id = k.id;
    if (tool == Tool::erase && h.what != What::nothing) {
        choose(h.what, id, h.what == What::clip ? k.clips[at(h.index)].id : 0, h.index), erase();
        return;
    }
    if (tool == Tool::cut && h.what == What::clip) { remember(), arrange.cut(k, near(t)), choose(What::nothing, id); return; }
    if (tool == Tool::event && k.kind != Track::curve && h.what != What::event) {
        Event e;
        e.at = down(t);
        if (k.kind == Track::audio) e.what = Event::set, e.a = 0;
        changed = true;
        k.events.push_back(e), Arrange::sort(k);
        const auto it = std::find_if(k.events.begin(), k.events.end(), [&](const Event& o) { return o.at > e.at; });
        choose(What::event, id, 0, static_cast<int>(it - k.events.begin()) - 1);
        return;
    }
    if (h.what == What::clip) {
        const unsigned clip = k.clips[at(h.index)].id;
        choose(chosen == What::clip && clip == clipId ? What::nothing : What::clip, id, clip);
    } else if (h.what != What::nothing) {
        choose(chosen == h.what && id == trackId && part == h.index ? What::nothing : h.what, id, 0, h.index);
    } else if ((tool == Tool::draw || tool == Tool::event) && k.kind == Track::curve) {
        changed = true;
        k.points.push_back({near(t), value, 0.0f, false}), Arrange::sort(k);
        for (int i = 0; i < static_cast<int>(k.points.size()); ++i)
            if (k.points[at(i)].at == near(t)) choose(What::point, id, 0, i);
    } else if (tool == Tool::draw && k.kind == Track::audio) {
        choose(What::nothing, id), pickFile(id, down(t), 0);
    } else if (tool == Tool::draw) {
        addAt(h.track, t);
    } else {
        choose(What::nothing, id);
    }
}

void ArrangeView::drag(ImVec2 m, float top)
{
    const double t = std::max(0.0, tOf(m.x)), by = tOf(m.x) - tOf(pressedAt.x);
    if (doing == Doing::pan) {
        first = std::max(0.0, firstWas - static_cast<double>((m.x - pressedAt.x) / laneW) * span);
        scroll = std::max(0.0f, scrollWas - (m.y - pressedAt.y)), follow = false;
        return;
    }
    if (doing == Doing::wipe) {
        const Hit h = hit(m, top);
        if (h.track < 0 || h.what == What::nothing) return;
        Track& k = arrange.song.tracks[at(h.track)];
        if (h.what == What::clip) k.clips.erase(k.clips.begin() + h.index);
        else if (h.what == What::event) k.events.erase(k.events.begin() + h.index);
        else k.points.erase(k.points.begin() + h.index);
        changed = true;
        if (chosen != What::nothing) choose(What::nothing, trackId);
        return;
    }
    if (doing == Doing::sketch) {
        Track& k = arrange.song.tracks[at(grabbed.track)];
        if (k.kind != Track::curve) {
            if (Clip* c = arrange.clip(clipId)) {
                double to = std::max(c->from + std::max(grid(), beat / 2), grid() > 0.0 ? std::ceil(t / grid()) * grid() : t);
                for (const Clip& o : k.clips)
                    if (o.from > c->from + 0.5) to = std::min(to, o.from);
                c->length = to - c->from;
                if (c->kind == Clip::notes) c->content = c->length;
            }
            return;
        }
        // a curve under the finger: what it passes over is replaced
        const double step = grid() > 0.0 ? grid() : 3.0;
        const float y = top - scroll + tall * static_cast<float>(grabbed.track);
        const auto v = [&](float py) { return std::clamp(1.0f - (py - y - 6.0f) / (tall - 15.0f), 0.0f, 1.0f); };
        double a = std::max(0.0, tOf(last.x)), b = t;
        float va = v(last.y), vb = v(m.y);
        if (a > b) std::swap(a, b), std::swap(va, vb);
        const double from = std::round(a / step) * step, to = std::round(b / step) * step;
        k.points.erase(std::remove_if(k.points.begin(), k.points.end(), [&](const Arrange::Point& p) { return p.at > from - 0.5 && p.at < to + 0.5; }), k.points.end());
        for (double at_ = from; at_ <= to + 0.01; at_ += step) k.points.push_back({at_, b - a < 0.01 ? vb : va + (vb - va) * static_cast<float>(std::clamp((at_ - a) / (b - a), 0.0, 1.0)), 0.0f, false});
        Arrange::sort(k);
        changed = true;
        if (chosen != What::nothing) choose(What::nothing, k.id);
        trackId = k.id;
        return;
    }
    // from as it was, every time: what is passed over comes back
    arrange.song = before;
    Track& k = arrange.song.tracks[at(grabbed.track)];
    changed = true;
    if (doing == Doing::movePart) {
        if (grabbed.what == What::event) {
            const Event was = k.events[at(grabbed.index)];
            const double to = near(was.at + by);
            k.events[at(grabbed.index)].at = to, Arrange::sort(k);
            for (int i = 0; i < static_cast<int>(k.events.size()); ++i)
                if (k.events[at(i)].at == to && k.events[at(i)].what == was.what && k.events[at(i)].b == was.b) part = i;
        } else {   // a point stays between its neighbours
            Arrange::Point& p = k.points[at(grabbed.index)];
            const double low = grabbed.index > 0 ? k.points[at(grabbed.index - 1)].at : 0.0, high = grabbed.index + 1 < static_cast<int>(k.points.size()) ? k.points[at(grabbed.index + 1)].at : 1e7;
            p.v = std::clamp(p.v - (m.y - pressedAt.y) / (tall - 15.0f), 0.0f, 1.0f);
            if (std::fabs(m.x - pressedAt.x) > 14.0f) p.at = std::clamp(near(p.at + by), low, high);
            part = grabbed.index;
        }
        return;
    }
    Clip c = k.clips[at(grabbed.index)];
    const double least = std::max(grid(), 3.0);
    unsigned to = k.id;
    k.clips.erase(k.clips.begin() + grabbed.index);
    Track* onto = &k;
    if (doing == Doing::longer) {
        c.length = std::max(least, near(c.to() + by) - c.from);
    } else if (doing == Doing::sooner) {
        c = arrange.pulled(c, std::min(near(c.from + by), c.to() - least));
    } else {
        c.from = near(c.from + by);
        const int lane = std::clamp(static_cast<int>(std::floor((m.y - top + scroll) / tall)), 0, static_cast<int>(arrange.song.tracks.size()) - 1);
        if (Track& o = arrange.song.tracks[at(lane)]; o.kind == k.kind) onto = &o, to = o.id;
    }
    arrange.place(*onto, c);
    if (chosen != What::nothing) choose(What::clip, to, c.id);
    else trackId = to;
}
