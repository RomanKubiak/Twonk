#include "ArrangeView.hpp"

#include "LOOP/LoopFiles.hpp"
#include "NOTES/HIVE/HiveView.hpp"
#include "NOTES/NoteRoutes.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

/// @file ArrangeEdit.cpp
/// @brief The lower half of the ARRANGE page: a track, a clip of notes, a sound, a sequencer's clip, an event, a curve's point, a marker.

using N = widgets::Neon;

namespace {
constexpr float W = 2000.0f, rowH = 44.0f;
constexpr double bar = Arrange::bar, beat = Arrange::beat;
constexpr ImU32 bed = IM_COL32(8, 6, 24, 255);
constexpr double steps[] = {bar, bar / 2, beat, beat / 2, beat / 4, beat / 8, beat / 3, beat / 6};
constexpr const char* stepNames[] = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T"};
constexpr int stepCount = 8;
std::size_t at(int i) { return static_cast<std::size_t>(i); }
std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string noteName(int n)
{
    static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[n % 12] + std::to_string(n / 12 - 1);
}
std::string beatsName(double ticks)
{
    const double b = ticks / beat;
    char text[24];
    if (std::fabs(std::remainder(b, 4.0)) < 0.01 && b >= 4.0) std::snprintf(text, sizeof text, "%d BAR%s", static_cast<int>(std::lround(b / 4.0)), b > 4.01 ? "S" : "");
    else std::snprintf(text, sizeof text, std::fabs(b - std::round(b)) < 0.01 ? "%.0f BEATS" : "%.2f BEATS", b);
    return text;
}
std::string decibels(float v)
{
    char text[16];
    std::snprintf(text, sizeof text, "%+.1f DB", static_cast<double>(v));
    return text;
}
}  // namespace

void ArrangeView::hear(const Ton4ble::Target& to, int pitch, int velocity)
{
    letGo();
    if (to.where == Ton4ble::Target::none || arrange.heard() >= 0.0) return;   // while the song plays it says it itself
    world.clips->play(to, pitch, velocity);
    heardTo = to, heardNote = pitch;
}
void ArrangeView::letGo()
{
    if (heardNote >= 0 && world.clips) world.clips->play(heardTo, heardNote, 0);
    heardNote = -1;
}

// --- picking ------------------------------------------------------------------------------------------------------
void ArrangeView::pickTarget(unsigned id)
{
    const Track* t = arrange.track(id);
    if (!t) return;
    const std::string current = t->to.where == Ton4ble::Target::midi ? "midi:" + std::to_string(t->to.number) : t->to.save();
    widgets::openPaths("WHAT THE TRACK PLAYS", world.clips->targets(), current, [this, id](const std::string& key) {
        Track* k = arrange.track(id);
        if (!k) return;
        remember();
        const int channel = k->to.channel;
        k->to = Ton4ble::Target::load(key);
        k->to.channel = k->to.where == Ton4ble::Target::midi ? channel : 1;
        k->draws.clear();
    });
}
void ArrangeView::pickKnob(unsigned id)
{
    const Track* t = arrange.track(id);
    if (!t) return;
    const std::string bare = t->key.rfind("cc:", 0) == 0 ? t->key.substr(0, t->key.find(':', 3)) : t->key;
    widgets::openPaths("WHAT THE CURVE TURNS", world.clips->knobs(), bare, [this, id](const std::string& key) {
        Track* k = arrange.track(id);
        if (!k) return;
        remember();
        k->key = key.rfind("cc:", 0) == 0 ? key + ":1:74" : key;
        if (k->points.empty()) k->points.push_back({0.0, world.turned(k->key), 0.0f, false});   // it starts as it stands
    });
}
void ArrangeView::pickFile(unsigned id, double when, unsigned clip)
{
    const Clip* was = clip ? arrange.clip(clip) : nullptr;
    widgets::openPaths("A SOUND", world.files(), was ? was->key : "", [this, id, when, clip](const std::string& picked) {
        double beats = 0.0;
        const std::string key = world.takeFile(picked, beats);
        Track* t = arrange.track(id);
        if (key.empty() || !t) return;
        remember();
        if (Clip* c = clip ? arrange.clip(clip) : nullptr) { c->key = key, c->into = c->offset = 0.0, c->beats = beats; return; }
        Clip c;
        c.kind = Clip::audio, c.key = key, c.beats = beats, c.from = when, c.length = beats > 0.0 ? beats * beat : 0.0;
        // a file's length is known once it is read: until then a bar, then its own (see editAudio)
        if (c.length <= 0.0) {
            const auto s = world.sound(key);
            c.length = s ? std::max(3.0, s->seconds * world.tempo() / 60.0 * beat) : 4.0 * bar;
        }
        const unsigned made = arrange.place(*t, c).id;
        choose(What::clip, id, made);
    });
}

void ArrangeView::generators()
{
    remember();
    for (const Ton4bleView::Source& s : sources()) {
        if (arrange.owns(s.key)) continue;
        Track& t = arrange.add(Track::instrument);
        t.draws = s.key;
        Clip c, notes;
        Ton4ble::Target to;
        if (world.patternNotes(s.key, notes, to)) t.to = to;
        c.kind = Clip::pattern, c.key = s.key, c.length = 4.0 * bar;
        arrange.place(t, c);
    }
}

// ================================================================================================
void ArrangeView::editor(float top, float foot)
{
    Track* t = arrange.track(trackId);
    Clip* c = chosen == What::clip ? arrange.clip(clipId, &t) : nullptr;
    if (ui.button("close", "X", W - 8 - 56, top, 56, rowH, N::white, false, 3.0f)) { choose(What::nothing, trackId); return; }
    if (chosen == What::fresh) editFresh(top, foot);
    else if (chosen == What::marker) editMarker(top, foot);
    else if (!t) choose(What::nothing);
    else if (chosen == What::track) editTrack(*t, top, foot);
    else if (c && c->kind == Clip::notes) editNotes(*t, *c, top, foot);
    else if (c && c->kind == Clip::audio) editAudio(*t, *c, top, foot);
    else if (c) editPattern(*t, *c, top, foot);
    else if (chosen == What::event && part >= 0 && part < static_cast<int>(t->events.size())) editEvent(*t, t->events[at(part)], top, foot);
    else if (chosen == What::point && part >= 0 && part < static_cast<int>(t->points.size())) editPoint(*t, top, foot);
    else choose(What::nothing, trackId);
}

void ArrangeView::editFresh(float top, float foot)
{
    ui.torn("A NEW TRACK", 14, top + rowH * 0.5f, 500, 4.0f, N::white, 2.0f);
    static constexpr const char* what[4][3] = {
        {"PLAYS", "A SYNTH, A KIT OR A MIDI OUTPUT:", "NOTES, PATTERNS, MIDI EVENTS"},
        {"SOUND", "WAV FILES AND LOOPS FROM THE RACKS,", "THROUGH A STRIP OF THE MIXER"},
        {"TURNS", "A CURVE OVER THE WHOLE SONG: A KNOB", "OF ANY PAGE, OR A MIDI CONTROLLER"},
        {"ALL GENERATORS", "A TRACK FOR EACH SEQUENCER THERE IS,", "WITH A CLIP OF FOUR BARS"}};
    static constexpr ImU32 hues[4] = {N::pink, N::cyan, N::yellow, N::green};
    const float w = (W - 8.0f) / 4.0f, y = top + rowH + 10.0f, h = std::min(foot - y, 240.0f);
    for (int k = 0; k < 4; ++k) {
        const float x = 8.0f + static_cast<float>(k) * w;
        ImGui::PushID(k);
        const bool tapped = ui.button("kind", "", x, y, w - 8, h, hues[k], false);
        ImGui::PopID();
        ui.torn(what[k][0], x + 20, y + h * 0.28f, w - 50, 6.0f, N::white, 2.5f);
        ui.write(what[k][1], x + 20, y + h * 0.60f, w - 46, 1.9f, hues[k], -1);
        ui.write(what[k][2], x + 20, y + h * 0.60f + 22, w - 46, 1.9f, hues[k], -1);
        if (!tapped) continue;
        if (k == 3) { generators(), choose(What::nothing); return; }
        remember();
        int after = -1;
        for (int i = 0; i < static_cast<int>(arrange.song.tracks.size()); ++i)
            if (arrange.song.tracks[at(i)].id == trackId) after = i;
        const int hue = static_cast<int>(arrange.song.tracks.size()) % 8;
        Track& t = arrange.add(k, after);
        t.hue = hue;
        const unsigned id = t.id;
        if (k == Track::audio) {
            int used = 0;
            for (const Track& o : arrange.song.tracks) used += o.kind == Track::audio && o.id != id;
            t.strip = used % Arrange::strips;
        }
        choose(What::track, id);
        if (k == Track::instrument) pickTarget(id);
        else if (k == Track::curve) pickKnob(id);
        else pickFile(id, near(place()), 0);
        return;
    }
}

bool ArrangeView::sourceButtons(const std::string& current, float top, float foot, std::string& picked)
{
    const auto& list = sources();
    if (list.empty()) { ui.write("THERE IS NO SEQUENCER YET: ADD ONE ON NOTES, A SYNTH ON POLY, ACID OR CHIP, A KIT ON DRUMS", 8, (top + foot) * 0.5f, W - 16, 2.5f, N::white); return false; }
    constexpr int across = 6;
    const float w = (W - 16.0f) / across, bh = 46.0f;
    const int downs = std::max(1, static_cast<int>((foot - top) / (bh + 6.0f))), all = (static_cast<int>(list.size()) + across - 1) / across, pages = (all + downs - 1) / downs;
    page = std::clamp(page, 0, pages - 1);
    bool tapped = false;
    for (int i = page * downs * across; i < std::min(static_cast<int>(list.size()), (page + 1) * downs * across); ++i) {
        const int k = i - page * downs * across;
        std::string word = upper(list[at(i)].name);
        if (const std::size_t cut = word.rfind(" SEQUENCER"); cut != std::string::npos) word.resize(cut);
        ImGui::PushID(i);
        if (ui.button("source", word, 8.0f + static_cast<float>(k % across) * w, top + static_cast<float>(k / across) * (bh + 6.0f), w - 7, bh, N::green, list[at(i)].key == current, 2.2f)) picked = list[at(i)].key, tapped = true;
        ImGui::PopID();
    }
    return tapped;
}

void ArrangeView::editTrack(Track& t, float top, float foot)
{
    auto& tracks = arrange.song.tracks;
    const ImU32 colour = hueOf(t);
    const unsigned id = t.id;
    int index = 0;
    while (index + 1 < static_cast<int>(tracks.size()) && tracks[at(index)].id != id) ++index;
    float x = 8.0f;
    const auto next = [&](float w) { const float a = x; x += w + 7.0f; return a; };
    static constexpr const char* kinds[] = {"PLAYS ", "SOUND", "TURNS "};
    if (t.kind == Track::audio) {
        if (const int by = ui.stepper("strip", "STRIP LOOP " + std::to_string(t.strip + 1), next(300), top, 300, rowH, N::cyan, 2.5f)) remember(), t.strip = std::clamp(t.strip + by, 0, Arrange::strips - 1);
        if (ui.button("file", "+ SOUND AT THE CURSOR", next(360), top, 360, rowH, N::cyan, false, 2.5f)) pickFile(id, near(place()), 0);
    } else {
        if (ui.button("to", kinds[t.kind] + nameOf(t), next(470), top, 470, rowH, N::cyan, false, 2.5f)) {
            if (t.kind == Track::instrument) pickTarget(id);
            else pickKnob(id);
        }
        if (t.kind == Track::instrument && t.to.where == Ton4ble::Target::midi)
            if (const int by = ui.stepper("channel", "CH " + std::to_string(t.to.channel), next(150), top, 150, rowH, N::cyan, 2.5f)) remember(), t.to.channel = std::clamp(t.to.channel + by, 1, 16);
        int d = 0, ch = 1, n = 74;
        if (t.kind == Track::curve && std::sscanf(t.key.c_str(), "cc:%d:%d:%d", &d, &ch, &n) == 3) {
            const int a = ui.stepper("channel", "CH " + std::to_string(ch), next(130), top, 130, rowH, N::cyan, 2.5f), b = ui.stepper("number", "CC " + std::to_string(n), next(150), top, 150, rowH, N::cyan, 2.5f);
            if (a || b) remember("cc"), t.key = "cc:" + std::to_string(d) + ":" + std::to_string(std::clamp(ch + a, 1, 16)) + ":" + std::to_string(std::clamp(n + b, 0, 127));
        }
    }
    if (ui.button("hue", "COLOUR", next(120), top, 120, rowH, colour, true, 2.5f)) remember("hue"), t.hue = (t.hue + 1) % 8;
    if (ui.button("up", "UP", next(70), top, 70, rowH, N::blue, false, 2.5f, index > 0)) { remember(), std::swap(tracks[at(index)], tracks[at(index - 1)]); return; }
    if (ui.button("down", "DOWN", next(90), top, 90, rowH, N::blue, false, 2.5f, index + 1 < static_cast<int>(tracks.size()))) { remember(), std::swap(tracks[at(index)], tracks[at(index + 1)]); return; }
    if (ui.button("again", "DUPLICATE", next(150), top, 150, rowH, N::blue, false, 2.5f)) {
        remember();
        Track copyOf = t;
        copyOf.id = arrange.fresh(), copyOf.hue = (t.hue + 1) % 8;
        for (Clip& c : copyOf.clips) c.id = arrange.fresh();
        tracks.insert(tracks.begin() + index + 1, copyOf);
        choose(What::track, copyOf.id);
        return;
    }
    if (sure("deltrack", "DELETE TRACK", next(200), top, 200, rowH)) { remember(), tracks.erase(tracks.begin() + index), choose(What::nothing); return; }

    float y = top + rowH + 8.0f;
    if (t.kind == Track::curve) {   // shapes over the cycle's stretch
        ui.group("DRAW WITH THE DRAW TOOL, OR A SHAPE OVER THE STRETCH MARKED ON THE RULER", 8, y, W - 16, foot - y, N::yellow);
        static constexpr const char* shapes[7] = {"UP", "DOWN", "HILL", "SINE", "SQUARE", "CHANCE", "CLEAR"};
        const float w = (W - 32.0f) / 7.0f;
        for (int k = 0; k < 7; ++k) {
            ImGui::PushID(k);
            const bool tapped = ui.button("shape", shapes[k], 16.0f + static_cast<float>(k) * w, y + 30, w - 8, 60, k == 6 ? N::red : N::violet, false, 3.0f);
            ImGui::PopID();
            if (!tapped) continue;
            remember();
            const double a = arrange.cycleFrom, b = arrange.cycleTo, l = b - a;
            t.points.erase(std::remove_if(t.points.begin(), t.points.end(), [&](const Arrange::Point& p) { return p.at >= a - 0.01 && p.at <= b + 0.01; }), t.points.end());
            if (k == 0) t.points.push_back({a, 0.0f, 0.0f, false}), t.points.push_back({b, 1.0f, 0.0f, false});
            if (k == 1) t.points.push_back({a, 1.0f, 0.0f, false}), t.points.push_back({b, 0.0f, 0.0f, false});
            if (k == 2) t.points.push_back({a, 0.0f, 0.0f, false}), t.points.push_back({a + l / 2, 1.0f, 0.0f, false}), t.points.push_back({b, 0.0f, 0.0f, false});
            if (k == 3)
                for (int i = 0; i <= 16; ++i) t.points.push_back({a + l * i / 16.0, 0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / 16.0f), 0.0f, false});
            if (k == 4)
                for (int i = 0; i * beat < l; ++i) t.points.push_back({a + i * beat, i % 2 ? 0.0f : 1.0f, 0.0f, true});
            if (k == 5)
                for (int i = 0; i * beat / 2 < l; ++i) t.points.push_back({a + i * beat / 2, N::share(static_cast<int>(ImGui::GetTime() * 1000.0) + i * 17), 0.0f, true});
            Arrange::sort(t);
        }
        ui.write(std::to_string(t.points.size()) + " POINTS. A POINT TAPPED CAN BE BENT OR HELD", 16, y + 116, W - 32, 2.2f, N::dim, -1);
        return;
    }
    // a stretch of the whole song, whatever track is chosen
    const float gy = foot - 52.0f;
    const double a = arrange.cycleFrom, b = arrange.cycleTo;
    char range[64];
    std::snprintf(range, sizeof range, "ALL TRACKS, BARS %.4g TO %.4g:", a / bar + 1.0, b / bar + 1.0);
    ui.write(range, 8, gy + 22, 440, 2.2f, N::yellow, -1);
    x = 460.0f;
    if (ui.button("repeat", "REPEAT", next(150), gy, 150, rowH, N::yellow, false, 2.5f)) { remember(), arrange.repeat(a, b); return; }
    if (ui.button("insert", "INSERT SPACE", next(210), gy, 210, rowH, N::yellow, false, 2.5f)) { remember(), arrange.insertTime(a, b - a); return; }
    if (sure("remove", "TAKE OUT", next(160), gy, 160, rowH)) { remember(), arrange.removeTime(a, b); return; }
    if (t.kind == Track::audio) {
        ui.write("THE DRAW TOOL PUTS A SOUND WHERE YOU TAP. LEVEL, PAN AND EFFECTS: THE MIXER'S STRIP LOOP " + std::to_string(t.strip + 1), 8, y + 30, W - 16, 2.2f, N::dim, -1);
        return;
    }
    x += 14.0f;
    if (ui.button("automate", "+ A CURVE UNDER IT", next(290), gy, 290, rowH, N::pink, false, 2.5f)) {
        remember();
        Track& c = arrange.add(Track::curve, index);
        c.hue = t.hue;
        const unsigned made = c.id;
        choose(What::track, made), pickKnob(made);
        return;
    }
    if (ui.button("drawnotes", "DRAW MAKES NOTES", 8, y, 330, rowH, N::pink, t.draws.empty(), 2.5f)) remember(), t.draws.clear();
    ui.write("OR CLIPS IN WHICH ONE OF THESE SEQUENCERS IS HEARD:", 352, y + rowH * 0.5f, W - 620, 2.2f, N::green, -1);
    const int count = static_cast<int>(sources().size());
    if (count > 6)
        if (const int by = ui.stepper("sources", "PAGE " + std::to_string(page + 1), W - 248, y, 240, rowH, N::blue, 2.5f)) page = std::max(0, page + by);
    std::string picked;
    if (sourceButtons(t.draws, y + rowH + 8, gy - 8, picked)) {
        remember();
        t.draws = picked;
        Clip notes;
        Ton4ble::Target to;
        if (t.to.where == Ton4ble::Target::none && world.patternNotes(picked, notes, to)) t.to = to;
    }
}

void ArrangeView::editMarker(float top, float foot)
{
    auto& list = arrange.song.markers;
    if (part < 0 || part >= static_cast<int>(list.size())) { choose(What::nothing, trackId); return; }
    ui.torn("MARKER " + list[at(part)].name, 14, top + rowH * 0.5f, 600, 4.0f, N::yellow, 2.0f);
    static constexpr const char* words[] = {"INTRO", "VERSE", "BUILD", "CHORUS", "DROP", "BREAK", "BRIDGE", "SOLO", "FILL", "OUTRO", "A", "B", "C", "D", "E", "F", "G", "H"};
    const float w = (W - 16.0f) / 9.0f, y = top + rowH + 10.0f, h = std::min(70.0f, (foot - y) * 0.5f - 6.0f);
    for (int k = 0; k < 18; ++k) {
        ImGui::PushID(k);
        if (ui.button("word", words[k], 8.0f + static_cast<float>(k % 9) * w, y + static_cast<float>(k / 9) * (h + 8.0f), w - 7, h, N::yellow, list[at(part)].name == words[k], 3.0f)) remember("word"), list[at(part)].name = words[k];
        ImGui::PopID();
    }
}

void ArrangeView::editPattern(Track& t, Clip& c, float top, float foot)
{
    const unsigned id = c.id;
    ui.torn(clipName(c), 14, top + rowH * 0.5f, 560, 3.5f, N::white, 2.0f);
    if (ui.button("notes", "MAKE IT NOTES", 600, top, 250, rowH, N::pink, false, 2.5f, !c.key.empty())) {
        Clip made = c;
        Ton4ble::Target to;
        if (world.patternNotes(c.key, made, to)) {
            remember();
            // what sounds stays where it sounded: a pattern is counted from the song's start
            made.key.clear(), made.offset = std::fmod(c.from, std::max(1.0, made.content));
            *arrange.clip(id) = made;
            if (t.to.where == Ton4ble::Target::none || arrange.song.tracks.size() == 1) t.to = to;
            return;
        }
    }
    ui.write("THIS SEQUENCER IS HEARD IN ITS CLIPS. IT IS WRITTEN ON ITS OWN PAGE", 870, top + rowH * 0.5f, 900, 2.1f, N::green, -1);
    std::string picked;
    if (sources().size() > 12)
        if (const int by = ui.stepper("sources", "PAGE " + std::to_string(page + 1), W - 248, foot - rowH, 240, rowH, N::blue, 2.5f)) page = std::max(0, page + by);
    if (sourceButtons(c.key, top + rowH + 10, foot - (sources().size() > 12 ? rowH + 6 : 0), picked)) remember(), c.key = picked;
}

void ArrangeView::editAudio(Track& t, Clip& c, float top, float foot)
{
    float x = 8.0f;
    const auto next = [&](float w) { const float a = x; x += w + 7.0f; return a; };
    const auto sound = world.sound(c.key);
    const double bpm = std::max(1.0, world.tempo()), own = sound ? sound->seconds * bpm / 60.0 : 0.0;   // in beats, as it was recorded
    if (ui.button("file", clipName(c), next(430), top, 430, rowH, N::cyan, false, 2.5f)) pickFile(t.id, c.from, c.id);
    if (ui.button("asis", "AS RECORDED", next(200), top, 200, rowH, N::green, c.beats <= 0.0, 2.5f)) remember(), c.into = c.beats > 0.0 && own > 0.0 ? c.offset / (c.beats * beat) * sound->seconds : c.into, c.offset = 0.0, c.beats = 0.0;
    const std::string fits = c.beats > 0.0 ? "FITS " + beatsName(c.beats * beat) : "FIT TO BEATS";
    if (const int by = ui.stepper("fit", fits, next(290), top, 290, rowH, N::green, 2.5f); by && own > 0.0) {
        remember("fit");
        if (c.beats <= 0.0) c.beats = std::max(1.0, std::round(own)), c.offset = c.into / sound->seconds * c.beats * beat, c.into = 0.0;
        else c.beats = std::clamp(c.beats >= 8.0 ? c.beats + 4.0 * by : c.beats + by, 1.0, 4096.0);
    }
    if (ui.button("around", c.around ? "ROUND" : "ONCE", next(110), top, 110, rowH, N::green, c.around, 2.5f)) remember(), c.around = !c.around;
    if (ui.button("whole", "WHOLE LENGTH", next(210), top, 210, rowH, N::orange, false, 2.5f, own > 0.0)) {
        remember();
        Clip k = c;
        k.into = k.offset = 0.0, k.length = std::max(3.0, (k.beats > 0.0 ? k.beats : own) * beat);
        arrange.place(t, k);
        return;
    }
    const float y = top + rowH + 8.0f, bw = (W - 16.0f - 21.0f) / 4.0f;
    float v = (c.gain + 48.0f) / 60.0f;
    if (ui.bar("gain", "GAIN " + decibels(c.gain), 8, y, bw, rowH, N::pink, v)) remember("gain"), c.gain = std::round((v * 60.0f - 48.0f) * 2.0f) * 0.5f;
    const auto fade = [&](const char* id, const char* word, float& f, float bx) {
        char text[32];
        std::snprintf(text, sizeof text, "%s %.2f S", word, static_cast<double>(f));
        float u = std::cbrt(f / 16.0f);
        if (ui.bar(id, text, bx, y, bw, rowH, N::orange, u)) remember(id), f = u < 0.02f ? 0.0f : 16.0f * u * u * u;
    };
    fade("fadein", "FADE IN", c.fadeIn, 8 + bw + 7), fade("fadeout", "FADE OUT", c.fadeOut, 8 + 2 * (bw + 7));
    if (own > 0.0) {   // where in the file it begins
        const double all = c.beats > 0.0 ? c.beats * beat : sound->seconds;
        double& from = c.beats > 0.0 ? c.offset : c.into;
        char text[32];
        std::snprintf(text, sizeof text, "FROM %.2f S", from / all * sound->seconds);
        float u = static_cast<float>(from / all);
        if (ui.bar("from", text, 8 + 3 * (bw + 7), y, bw, rowH, N::violet, u)) remember("from"), from = std::min(static_cast<double>(u), 0.999) * all;
    }
    const float wy = y + rowH + 8.0f, wh = foot - wy;
    ui.fill(8, wy, W - 16, wh, bed);
    const float keepX = laneX;
    laneX = 8.0f, wave(c, 8, wy, W - 16, wh, hueOf(t), 0.0, c.length), laneX = keepX;
    for (double g = std::ceil(c.from / beat) * beat; g < c.to(); g += beat) ui.fill(8 + (W - 16) * static_cast<float>((g - c.from) / c.length), wy, 1.5f, wh, N::tint(N::violet, std::fmod(g, bar) < 0.5 ? 0.6f : 0.25f));
    ui.frame(8, wy, W - 16, wh, N::tint(hueOf(t), 0.6f));
    if (const double p = arrange.heard(); p >= c.from && p < c.to()) { const float px = 8 + (W - 16) * static_cast<float>((p - c.from) / c.length); ui.line(px, wy, px, foot, N::white, 3.0f, 8.0f); }
}

void ArrangeView::editPoint(Track& t, float top, float foot)
{
    Arrange::Point& p = t.points[at(part)];
    ui.torn("POINT " + std::to_string(part + 1), 14, top + rowH * 0.5f, 240, 3.5f, N::yellow, 2.0f);
    const int count = static_cast<int>(t.points.size());
    if (const int by = ui.stepper("which", std::to_string(part + 1) + " OF " + std::to_string(count), 270, top, 260, rowH, N::blue, 2.5f)) { part = (part + by + count) % count; return; }
    const double low = part > 0 ? t.points[at(part - 1)].at : 0.0, high = part + 1 < count ? t.points[at(part + 1)].at : 1e7;
    char text[48];
    std::snprintf(text, sizeof text, "AT %.3f", p.at / bar + 1.0);
    if (const int by = ui.stepper("at", text, 537, top, 260, rowH, N::orange, 2.5f)) remember("at"), p.at = std::clamp(p.at + by * (grid() > 0.0 ? grid() : 1.0), low, high);
    if (ui.button("hold", p.hold ? "HELD TO THE NEXT" : "ON TO THE NEXT", 804, top, 300, rowH, N::green, p.hold, 2.5f)) remember(), p.hold = !p.hold;
    const float y = top + rowH + 8.0f, h = std::min(70.0f, (foot - y - 8.0f) * 0.5f);
    float v = p.v;
    if (ui.bar("value", nameOf(t) + "  " + world.valueText(t.key, p.v), 8, y, W - 16, h, N::pink, v)) remember("value"), p.v = v;
    v = p.bent * 0.5f + 0.5f;
    const std::string word = p.hold ? "BEND (HELD)" : std::fabs(p.bent) < 0.03f ? "STRAIGHT" : p.bent < 0.0f ? "QUICKLY THERE" : "LATE";
    if (ui.bar("bend", word, 8, y + h + 8, W - 16, h, N::violet, v)) remember("bend"), p.bent = std::fabs(v - 0.5f) < 0.03f ? 0.0f : std::clamp(v * 2.0f - 1.0f, -1.0f, 1.0f);
}

void ArrangeView::editEvent(Track& t, Event& e, float top, float foot)
{
    float x = 8.0f;
    const auto next = [&](float w) { const float a = x; x += w + 7.0f; return a; };
    if (const int by = ui.stepper("what", Arrange::whatName(e.what), next(330), top, 330, rowH, N::orange, 2.5f)) {
        remember("what");
        e.what = (e.what + by + Event::whats) % Event::whats;
        e.key.clear(), e.v = 0.5f;
        static constexpr int as[] = {1, 0, 0, 0, 0, 0, 0, 0, 0}, bs[] = {64, 0, 8192, 64, 0, 0, 0, 0, 0};
        e.a = as[e.what], e.b = bs[e.what];
    }
    char text[64];
    std::snprintf(text, sizeof text, "AT %.3f", e.at / bar + 1.0);
    if (const int by = ui.stepper("at", text, next(240), top, 240, rowH, N::blue, 2.5f)) remember("at"), e.at = std::max(0.0, e.at + by * (grid() > 0.0 ? grid() : 1.0));
    const bool midi = e.what < Event::value, able = !midi || (t.kind == Track::instrument && t.to.where != Ton4ble::Target::none);
    // the board, the 303s and the chips have no ear for anything but notes
    int synth = 0;
    const bool deaf = midi && (t.to.where == Ton4ble::Target::kit || (t.to.where == Ton4ble::Target::engine && (HiveView::targetKind(t.to.number, synth) != HiveView::synth || (synth >= Seq1601::chip1 && synth <= Seq1601::chip8) || (synth >= Seq1601::tb1 && synth <= Seq1601::tb4) || (synth >= Seq1601::oddy1 && synth <= Seq1601::oddy3))));
    const bool whole = !midi || !Arrange::bytesOf(e).empty();
    if (ui.button("send", "SEND NOW", next(160), top, 160, rowH, N::green, false, 2.5f, able && whole)) world.send(t.to, e);
    ui.write(!able ? "THIS TRACK PLAYS NOTHING THAT TAKES MIDI" : deaf ? nameOf(t) + " TAKES NOTES ONLY: USE VALUE OR A CURVE" : midi ? "GOES TO " + nameOf(t) : e.what == Event::value ? "A KNOB, SET ONCE" : "CLIPS OF THE TON4BLE PAGE", x + 6, top + rowH * 0.5f, W - 90 - x, 2.2f, able && !deaf ? N::dim : N::red, -1);

    const float y = top + rowH + 8.0f, h = std::min(66.0f, (foot - y - 8.0f) * 0.5f);
    float v = 0.0f;
    const auto row = [&](const char* id, const std::string& word, int& n, int most, int k, ImU32 c) {   // a bar for the finger, a stepper for one more
        const float by = y + static_cast<float>(k) * (h + 8.0f);
        v = static_cast<float>(n) / static_cast<float>(most);
        if (ui.bar(id, word, 8, by, W - 16 - 190, h, c, v)) remember(id), n = std::clamp(static_cast<int>(std::lround(v * static_cast<float>(most))), 0, most);
        ImGui::PushID(id);
        if (const int s = ui.stepper("one", "1", W - 8 - 183, by, 183, h, c, 2.5f)) remember(id), n = std::clamp(n + s, 0, most);
        ImGui::PopID();
    };
    switch (e.what) {
    case Event::controller: row("number", "CONTROLLER " + std::to_string(e.a), e.a, 127, 0, N::cyan), row("value", "VALUE " + std::to_string(e.b), e.b, 127, 1, N::pink); break;
    case Event::program: row("value", "PROGRAM " + std::to_string(e.b + 1), e.b, 127, 0, N::pink); break;
    case Event::pressure: row("value", "PRESSURE " + std::to_string(e.b), e.b, 127, 0, N::pink); break;
    case Event::bend: row("value", "BEND " + std::to_string(e.b - 8192), e.b, 16383, 0, N::pink);
        if (ui.button("middle", "MIDDLE", 8, y + h + 8, 200, h, N::cyan, e.b == 8192, 3.0f)) remember(), e.b = 8192;
        break;
    case Event::set: row("value", "SET " + std::to_string(e.a + 1), e.a, Ton4ble::rows - 1, 0, N::green); break;
    case Event::launch: row("number", "COLUMN " + std::to_string(e.a + 1), e.a, Ton4ble::columns - 1, 0, N::green), row("value", "SET " + std::to_string(e.b + 1), e.b, Ton4ble::rows - 1, 1, N::green); break;
    case Event::stopClips: ui.write("EVERY CLIP STOPS", 8, y + h * 0.5f, W - 16, 3.0f, N::white); break;
    case Event::value: {
        if (ui.button("key", e.key.empty() ? "WHICH KNOB" : upper(world.clips->knobName(e.key)), 8, y, 700, h, N::cyan, false, 3.0f)) {
            const unsigned id = t.id;
            const int which = part;
            widgets::openPaths("WHAT IT SETS", world.clips->knobs(), e.key, [this, id, which](const std::string& key) {
                Track* k = arrange.track(id);
                if (!k || which >= static_cast<int>(k->events.size())) return;
                remember();
                Event& o = k->events[at(which)];
                o.key = key.rfind("cc:", 0) == 0 ? key + ":1:74" : key, o.v = world.turned(o.key);
            });
        }
        v = e.v;
        if (ui.bar("value", e.key.empty() ? "VALUE" : world.valueText(e.key, e.v), 715, y, W - 723, h, N::pink, v)) remember("value"), e.v = v;
        break;
    }
    default: {   // any message, by its bytes
        std::string bare;
        for (const char c : e.key)
            if (std::isxdigit(static_cast<unsigned char>(c))) bare += c;
        const auto write = [&](const std::string& digits) {
            remember("hex");
            e.key.clear();
            for (std::size_t i = 0; i < digits.size() && i < 512; ++i) e.key += (i && i % 2 == 0 ? " " : "") + std::string(1, digits[i]);
        };
        ui.fill(8, y, W - 16, 46, bed), ui.frame(8, y, W - 16, 46, whole ? N::green : N::red);
        const std::string seen = e.key.size() > 90 ? ".." + e.key.substr(e.key.size() - 88) : e.key;
        ui.write(seen.empty() ? "TYPE THE BYTES, E.G. B0 07 64 OR F0 ... F7" : seen, 20, y + 23, W - 240, 3.0f, seen.empty() ? N::dim : N::white, -1);
        ui.write(bare.empty() ? "" : whole ? "A MESSAGE" : "NOT WHOLE", W - 210, y + 23, 190, 2.5f, whole ? N::green : N::red, 1);
        const float ky = y + 54.0f, kh = std::min(64.0f, (foot - ky - 8.0f) * 0.5f), kw = (W - 16.0f) / 11.0f;
        for (int k = 0; k < 16; ++k) {
            ImGui::PushID(k);
            const char digit[2] = {"0123456789ABCDEF"[k], 0};
            if (ui.button("hex", digit, 8 + static_cast<float>(k % 8) * kw, ky + static_cast<float>(k / 8) * (kh + 8), kw - 7, kh, N::cyan, false, 4.0f)) write(bare + digit);
            ImGui::PopID();
        }
        const float ax = 8 + 8 * kw;
        if (ui.button("del", "DEL", ax, ky, kw - 7, kh, N::red, false, 3.0f, !bare.empty())) write(bare.substr(0, bare.size() - 1));
        if (ui.button("clr", "CLEAR", ax, ky + kh + 8, kw - 7, kh, N::red, false, 2.5f, !bare.empty())) write("");
        static constexpr const char* ready[4][2] = {{"NOTES OFF", "B07B00"}, {"RESET CC", "B07900"}, {"START", "FA"}, {"STOP", "FC"}};
        for (int k = 0; k < 4; ++k) {
            ImGui::PushID(k);
            if (ui.button("ready", ready[k][0], ax + kw * static_cast<float>(1 + k % 2), ky + static_cast<float>(k / 2) * (kh + 8), kw - 7, kh, N::violet, false, 2.2f)) write(ready[k][1]);
            ImGui::PopID();
        }
    }
    }
}

// --- notes ------------------------------------------------------------------------------------------------------------
void ArrangeView::editNotes(Track& t, Clip& c, float top, float foot)
{
    if (noteClip != c.id) {   // another one: all of it in sight
        noteClip = c.id, note = -1, noteDoing = Doing::idle;
        noteFirst = 0.0, noteSpan = std::max(beat, c.content);
        int low = 127, high = 0;
        for (const Arrange::Note& n : c.list) low = std::min(low, n.pitch), high = std::max(high, n.pitch);
        if (low > high) low = 48, high = 71;
        noteRows = std::clamp(static_cast<float>(high - low + 5), 14.0f, 48.0f), noteTop = std::min(127.0f, static_cast<float>(high + low) * 0.5f + noteRows * 0.5f);
    }
    if (note >= static_cast<int>(c.list.size())) note = -1;
    float x = 8.0f;
    const auto next = [&](float w) { const float a = x; x += w + 7.0f; return a; };
    if (const int by = ui.stepper("content", "HOLDS " + beatsName(c.content), next(290), top, 290, rowH, N::orange, 2.5f)) {
        remember("content");
        const double was = c.content;
        c.content = was >= 2 * bar || (was == bar && by > 0) ? std::clamp(was + by * bar, bar, 256.0 * bar) : std::clamp(by > 0 ? was * 2.0 : was / 2.0, beat, bar);
        noteSpan = c.content, noteFirst = 0.0;
    }
    if (ui.button("twice", "X2", next(64), top, 64, rowH, N::orange, false, 2.5f, c.content * 2.0 <= 256.0 * bar)) {
        remember();
        const std::vector<Arrange::Note> was = c.list;
        for (Arrange::Note n : was)
            if (n.at < c.content) n.at += c.content, c.list.push_back(n);
        c.content *= 2.0, noteSpan = c.content, noteFirst = 0.0;
    }
    if (const int by = ui.stepper("step", std::string("SNAP ") + stepNames[noteSnap], next(210), top, 210, rowH, N::yellow, 2.5f)) noteSnap = std::clamp(noteSnap + by, 0, stepCount - 1);
    Arrange::Note* const one = note >= 0 ? &c.list[at(note)] : nullptr;
    const double step = steps[noteSnap];
    if (const int by = ui.stepper("length", "LEN " + beatsName(one ? one->length : noteLength), next(290), top, 290, rowH, N::cyan, 2.5f)) {
        double& l = one ? one->length : noteLength;
        if (one) remember("length");
        l = std::clamp(l + by * step, std::min(step, 3.0), c.content), noteLength = l;
    }
    float v = static_cast<float>(one ? one->velocity : noteVelocity) / 127.0f;
    if (ui.bar("velocity", "VEL " + std::to_string(one ? one->velocity : noteVelocity), next(220), top, 220, rowH, N::pink, v)) {
        noteVelocity = std::clamp(static_cast<int>(std::lround(v * 127.0f)), 1, 127);
        if (one) remember("velocity"), one->velocity = noteVelocity;
    }
    if (const int by = ui.stepper("transpose", "PITCH", next(150), top, 150, rowH, N::violet, 2.5f)) {   // the chosen one, or all
        remember("transpose");
        for (Arrange::Note& n : c.list)
            if (!one || &n == one) n.pitch = std::clamp(n.pitch + by, 0, 127);
    }
    if (ui.button("grid", "TO GRID", next(120), top, 120, rowH, N::yellow, false, 2.5f, !c.list.empty())) {
        remember();
        for (Arrange::Note& n : c.list) n.at = std::min(std::round(n.at / step) * step, c.content - step);
    }
    if (ui.button("out", one ? "TAKE OUT" : "CLEAR", next(140), top, 140, rowH, N::red, false, 2.3f, !c.list.empty())) {
        remember();
        if (one) c.list.erase(c.list.begin() + note), note = -1;
        else c.list.clear();
    }
    if (ui.button("full", "FULL", x, top, W - 8 - 56 - 7 - x, rowH, N::white, full, 2.5f)) full = !full;

    // the keys at the left, the notes, their velocities under them
    const float keysW = 74.0f, gx = 8.0f + keysW, gy = top + rowH + 8.0f, gw = W - 8.0f - gx, velH = std::clamp((foot - gy) * 0.16f, 34.0f, 80.0f), gh = foot - gy - velH - 6.0f;
    const auto clampView = [&] {
        noteSpan = std::clamp(noteSpan, beat / 2.0, std::max(beat, c.content)), noteFirst = std::clamp(noteFirst, 0.0, std::max(0.0, c.content - noteSpan));
        noteRows = std::clamp(noteRows, 6.0f, 96.0f), noteTop = std::clamp(noteTop, noteRows - 1.0f, 127.0f);
    };
    clampView();
    const float cell = gh / noteRows;
    const auto nx = [&](double tick) { return gx + static_cast<float>((tick - noteFirst) / noteSpan) * gw; };
    const auto ny = [&](int pitch) { return gy + (noteTop - static_cast<float>(pitch)) * cell; };
    const auto tickAt = [&](float px) { return noteFirst + static_cast<double>((px - gx) / gw) * noteSpan; };
    const auto pitchAt = [&](float py) { return std::clamp(static_cast<int>(std::ceil(noteTop - (py - gy) / cell)), 0, 127); };

    ImGui::SetCursorScreenPos(ui.at(gx, gy));
    ImGui::InvisibleButton("notes", ImVec2(ui.across(gw), ui.px(gh)));
    const ImGuiIO& io = ImGui::GetIO();
    const bool held = ImGui::IsItemActive();
    const ImVec2 m = ui.under(io.MousePos);
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
        if (io.KeyCtrl) noteSpan *= std::pow(1.2, -static_cast<double>(io.MouseWheel));
        else if (io.KeyShift) noteFirst -= static_cast<double>(io.MouseWheel) * noteSpan * 0.08;
        else noteTop += io.MouseWheel * 2.0f;
    }
    bool two = false;
    ImVec2 o;
    for (const widgets::touch::Finger* f : widgets::touch::down())
        if (const ImVec2 s = ui.under(f->start); f->owner == 0 && s.x >= gx && s.y >= gy && s.y < gy + gh) o = ui.under(f->pos), two = true;
    if (held && two) {
        const float dx = std::fabs(m.x - o.x), dy = std::fabs(m.y - o.y), cx = (m.x + o.x) * 0.5f, cy = (m.y + o.y) * 0.5f;
        if (noteDoing != Doing::pinch) {
            if (noteDoing != Doing::idle && noteDoing != Doing::done && changed) c = noteBefore, changed = false;
            letGo(), noteDoing = Doing::pinch;
            notePinched = {dx, dy, noteRows, noteSpan, tickAt(cx), noteTop - (cy - gy) / cell};
        }
        if (notePinched.dx > 90.0f) noteSpan = notePinched.span * static_cast<double>(notePinched.dx / std::max(30.0f, dx));
        if (notePinched.dy > 90.0f) noteRows = std::clamp(notePinched.rows * notePinched.dy / std::max(30.0f, dy), 6.0f, 96.0f);
        noteFirst = notePinched.tick - static_cast<double>((cx - gx) / gw) * noteSpan, noteTop = notePinched.pitch + (cy - gy) / (gh / noteRows);
    } else if (noteDoing == Doing::pinch) {
        noteDoing = Doing::done;
    }
    if (ImGui::IsItemActivated() && noteDoing == Doing::idle) {
        noteDoing = Doing::pressed, noteBefore = c, changed = false, notePressed = m, noteFirstWas = noteFirst, noteTopWas = noteTop;
        int hit = -1;
        for (int i = 0; i < static_cast<int>(c.list.size()); ++i) {
            const Arrange::Note& n = c.list[at(i)];
            const float a = nx(n.at), b = std::max(a + 14.0f, nx(n.at + n.length));
            if (n.at >= c.content || m.x < a - 4 || m.x > b + 6 || std::fabs(m.y - ny(n.pitch) - cell * 0.5f) > std::max(cell * 0.5f, 12.0f)) continue;
            hit = i, noteZone = m.x > b - std::min(26.0f, (b - a) * 0.35f) ? 1 : 0;
        }
        if (hit >= 0 && hit == note && io.MouseClickedCount[0] >= 2) {   // tapped twice: out
            remember(), c.list.erase(c.list.begin() + hit), note = -1, noteDoing = Doing::done;
        } else {
            note = hit;
            if (hit >= 0) hear(t.to, c.list[at(hit)].pitch, c.list[at(hit)].velocity), noteVelocity = c.list[at(hit)].velocity;
        }
    }
    if (held && noteDoing == Doing::pressed && std::hypot(m.x - notePressed.x, m.y - notePressed.y) > 10.0f) noteDoing = note < 0 ? Doing::pan : noteZone ? Doing::longer : Doing::move;
    if (held && noteDoing == Doing::pan) noteFirst = noteFirstWas - static_cast<double>((m.x - notePressed.x) / gw) * noteSpan, noteTop = noteTopWas + (m.y - notePressed.y) / cell;
    if (held && note >= 0 && (noteDoing == Doing::move || noteDoing == Doing::longer)) {
        const Arrange::Note was = noteBefore.list[at(note)];
        Arrange::Note& n = c.list[at(note)];
        const double by = static_cast<double>((m.x - notePressed.x) / gw) * noteSpan;
        changed = true;
        if (noteDoing == Doing::longer) {
            n.length = std::max(std::min(step, 3.0), std::round((was.at + was.length + by) / step) * step - was.at), noteLength = n.length;
        } else {
            n.at = std::clamp(was.at + std::round(by / step) * step, 0.0, c.content - 1.0);
            const int pitch = std::clamp(was.pitch - static_cast<int>(std::lround((m.y - notePressed.y) / cell)), 0, 127);
            if (pitch != n.pitch) n.pitch = pitch, hear(t.to, pitch, n.velocity);
        }
    }
    if (!held && noteDoing != Doing::idle) {
        if (noteDoing == Doing::pressed && note < 0) {   // a tap where nothing is
            remember();
            Arrange::Note n;
            n.at = std::max(0.0, std::floor(tickAt(notePressed.x) / step) * step), n.length = noteLength, n.pitch = pitchAt(notePressed.y), n.velocity = noteVelocity;
            if (n.at < c.content) c.list.push_back(n), note = static_cast<int>(c.list.size()) - 1, hear(t.to, n.pitch, n.velocity), heardUntil = ImGui::GetTime() + 0.2;
        } else {
            letGo();
        }
        if (changed) {
            const Clip now = c;
            c = noteBefore, remember(), c = now, changed = false;
        }
        noteDoing = Doing::idle;
    }
    if (heardNote >= 0 && noteDoing == Doing::idle && ImGui::GetTime() > heardUntil) letGo();
    clampView();

    // drawn
    const ImU32 colour = hueOf(t);
    ui.fill(8, gy, W - 16, gh, bed);
    ui.dl->PushClipRect(ui.at(8, gy), ui.at(W - 8, gy + gh), true);
    const float ch = gh / noteRows;
    for (int p = std::max(0, static_cast<int>(noteTop - noteRows) - 1); p <= std::min(127, static_cast<int>(noteTop) + 1); ++p) {
        const float y = gy + (noteTop - static_cast<float>(p)) * ch;
        const int key = p % 12;
        const bool black = key == 1 || key == 3 || key == 6 || key == 8 || key == 10;
        ui.fill(gx, y, gw, ch - 1, black ? IM_COL32(12, 10, 32, 255) : IM_COL32(22, 18, 50, 255));
        ui.fill(8, y, keysW - 4, ch - 1, black ? IM_COL32(40, 34, 80, 255) : IM_COL32(190, 184, 226, 255));
        if (ch > 15.0f || key == 0) ui.write(t.to.where == Ton4ble::Target::kit ? std::to_string(p) : noteName(p), 12, y + ch * 0.5f, keysW - 14, std::min(2.2f, ch / 7.0f), black ? N::white : N::night, -1);
    }
    for (double g = std::floor(noteFirst / step) * step; g < noteFirst + noteSpan && noteSpan / step < 400.0; g += step)
        if (g >= noteFirst) ui.fill(nx(g), gy, std::fmod(g + 0.01, bar) < 0.1 ? 2.5f : 1.0f, gh, N::tint(N::violet, std::fmod(g + 0.01, bar) < 0.1 ? 0.8f : std::fmod(g + 0.01, beat) < 0.1 ? 0.45f : 0.2f));
    ui.dl->PushClipRect(ui.at(gx, gy), ui.at(W - 8, gy + gh), true);
    for (int i = 0; i < static_cast<int>(c.list.size()); ++i) {
        const Arrange::Note& n = c.list[at(i)];
        if (n.at >= c.content) continue;
        const float a = nx(n.at), w = std::max(5.0f, nx(n.at + n.length) - a - 2.0f), y = gy + (noteTop - static_cast<float>(n.pitch)) * ch;
        ui.fill(a, y + 1, w, ch - 3, i == note ? N::white : N::tint(colour, 0.35f + 0.6f * static_cast<float>(n.velocity) / 127.0f));
        ui.frame(a, y + 1, w, ch - 3, i == note ? colour : N::tint(N::white, 0.5f), 1.5f, i == note ? 6.0f : 0.0f);
    }
    if (const double p = arrange.heard(); p >= c.from && p < c.to()) {
        const float px = nx(std::fmod(p - c.from + c.offset, std::max(1.0, c.content)));
        ui.line(px, gy, px, gy + gh, N::white, 3.0f, 8.0f);
    }
    ui.dl->PopClipRect();
    ui.dl->PopClipRect();
    ui.frame(8, gy, W - 16, gh, N::tint(colour, 0.6f));
    // velocities, drawn along
    const float vy = gy + gh + 6.0f;
    ImGui::SetCursorScreenPos(ui.at(gx, vy));
    ImGui::InvisibleButton("velocities", ImVec2(ui.across(gw), ui.px(velH)));
    if (ImGui::IsItemActive()) {
        const int value = std::clamp(static_cast<int>((1.0f - (m.y - vy) / velH) * 127.0f), 1, 127);
        float nearest = 24.0f;
        for (const Arrange::Note& n : c.list) nearest = std::min(nearest, std::fabs(nx(n.at) + 5 - m.x));
        for (Arrange::Note& n : c.list)   // a chord's together
            if (nearest < 24.0f && std::fabs(nx(n.at) + 5 - m.x) < nearest + 0.5f) remember("velocities"), n.velocity = value;
    }
    ui.fill(8, vy, W - 16, velH, bed);
    ui.write("VEL", 12, vy + velH * 0.5f, keysW - 14, 2.2f, N::dim, -1);
    for (int i = 0; i < static_cast<int>(c.list.size()); ++i) {
        const Arrange::Note& n = c.list[at(i)];
        const float a = nx(n.at), h = velH * static_cast<float>(n.velocity) / 127.0f;
        if (a < gx - 1 || a > W - 18 || n.at >= c.content) continue;
        ui.fill(a, vy + velH - h, 9, h, i == note ? N::white : N::tint(colour, 0.8f));
    }
}

// ================================================================================================
void ArrangeView::demo()
{
    const char* wanted = std::getenv("TWONK_ARRANGE");
    const std::string what = wanted ? wanted : "song";
    if (what == "empty") return;
    const auto engine = [](int number) { Ton4ble::Target t; t.where = Ton4ble::Target::engine, t.number = number; return t; };
    constexpr int synths = 2 * noteroutes::hiveTracks;
    using A = Arrange;
    generators();
    A::Song& song = arrange.song;
    if (song.tracks.size() > 2) song.tracks.resize(2);
    for (int k = 0; k < static_cast<int>(song.tracks.size()); ++k) {
        Track& t = song.tracks[at(k)];
        t.hue = k;
        Clip c = t.clips.front();
        t.clips.clear();
        for (const auto& [from, to] : std::vector<std::pair<int, int>>{{k ? 4 : 0, 12}, {16, 28}, {k ? 32 : 30, 44}}) c.id = 0, c.from = from * bar, c.length = (to - from) * bar, arrange.place(t, c);
    }
    const auto track = [&](int kind, int hue) -> Track& { Track& t = arrange.add(kind); t.hue = hue; return t; };
    Track& bass = track(Track::instrument, 2);
    bass.to = engine(synths + Seq1601::tb1);
    static constexpr int line[8] = {36, 36, 48, 39, 36, 43, 46, 34};
    unsigned chordClip = 0;
    for (const int from : {4, 16, 20, 24, 32, 36, 40}) {
        Clip c;
        c.from = from * bar, c.length = 4 * bar, c.content = bar;
        for (int s = 0; s < 8; ++s) c.list.push_back({s * 12.0 + (s * 3 + from) % 2 * 6.0, 6.0 + s % 2 * 6, line[(s + from) % 8], 80 + s * 6});
        arrange.place(bass, c);
    }
    bass.events.push_back({16 * bar, Event::controller, 74, 90, "", 0.5f});
    Track& chords = track(Track::instrument, 5);
    chords.to = engine(synths + Seq1601::chip1);
    for (const int from : {8, 20, 32}) {
        Clip c;
        c.from = from * bar, c.length = (from == 32 ? 12 : 8) * bar, c.content = 4 * bar;
        for (int s = 0; s < 4; ++s)
            for (const int p : {48, 55, 60, 63, 67}) c.list.push_back({s * bar + (p == 67 ? 48.0 : 0.0), p == 67 ? 40.0 : 90.0, p + (s * 5) % 7, 70 + p % 5 * 10});
        const unsigned id = arrange.place(chords, c).id;
        if (from == 20) chordClip = id;
    }
    const std::string riser = (std::filesystem::temp_directory_path() / "RISER.wav").string();
    {   // noise that swells
        std::vector<float> wave(48000 * 6);
        for (std::size_t i = 0; i < wave.size(); ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(wave.size());
            wave[i] = 0.9f * u * u * (0.55f + 0.45f * std::pow(std::cos(u * 75.4f), 2.0f)) * (2.0f * N::share(static_cast<int>(i)) - 1.0f);
        }
        loopfiles::writeWav(riser, 48000, wave, wave);
    }
    Track& takes = track(Track::audio, 1);
    for (const int from : {12, 28, 44}) {
        Clip c;
        c.kind = Clip::audio, c.key = riser, c.from = from * bar, c.length = 4 * bar, c.beats = 16, c.fadeOut = 1.5f, c.gain = -3.0f;
        arrange.place(takes, c);
    }
    Track& out = track(Track::instrument, 4);
    out.to.where = Ton4ble::Target::midi, out.to.number = MidiHub::extA;
    out.events = {{0.0, Event::program, 0, 11, "", 0.5f}, {12 * bar, Event::message, 0, 0, "F0 7E 7F 09 01 F7", 0.5f}, {28 * bar, Event::controller, 1, 100, "", 0.5f}, {44 * bar, Event::set, 2, 0, "", 0.5f}};
    Track& sweep = track(Track::curve, 3);
    sweep.key = "param:tb303.1.cutoff";
    sweep.points = {{0, 0.15f, 0, false}, {16 * bar, 0.75f, 0.5f, false}, {20 * bar, 0.3f, 0, true}, {24 * bar, 0.5f, 0, false}, {28 * bar, 0.95f, -0.4f, false}, {32 * bar, 0.2f, 0, false}, {44 * bar, 0.85f, 0.3f, false}, {48 * bar, 0.0f, 0, false}};
    song.markers = {{0, "INTRO"}, {16 * bar, "VERSE"}, {28 * bar, "BUILD"}, {32 * bar, "DROP"}, {44 * bar, "OUTRO"}};
    arrange.cycleFrom = 16 * bar, arrange.cycleTo = 24 * bar, arrange.cursor = 20 * bar;
    fitSong(), undo.clear(), follow = true, tall = 86.0f;
    const unsigned chordId = song.tracks[song.tracks.size() - 4].id, audioId = song.tracks[song.tracks.size() - 3].id, outId = song.tracks[song.tracks.size() - 2].id, sweepId = song.tracks.back().id;
    if (what == "notes" || what == "full") choose(What::clip, chordId, chordClip), full = what == "full", scroll = 200.0f;
    else if (what == "audio") choose(What::clip, audioId, song.tracks[song.tracks.size() - 3].clips.front().id), scroll = 300.0f;
    else if (what == "event") choose(What::event, outId, 0, 1), scroll = 300.0f;
    else if (what == "curve") choose(What::track, sweepId), scroll = 400.0f;
    else if (what == "point") choose(What::point, sweepId, 0, 1), scroll = 400.0f;
    else if (what == "track") choose(What::track, chordId), scroll = 200.0f;
    else if (what == "pattern" && !song.tracks.front().clips.empty()) choose(What::clip, song.tracks.front().id, song.tracks.front().clips.front().id);
    else if (what == "marker") choose(What::marker, 0, 0, 3);
    else if (what == "new") choose(What::fresh);
}
