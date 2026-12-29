#include "SlicerView.hpp"

#include "AUDIO/Engine.hpp"
#include "LoopFiles.hpp"
#include "Slicer.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Group.hpp"
#include "UI/Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

/// @file SlicerView.cpp
/// @brief The LOOP page's SLICER tab: see SlicerView.hpp.

namespace {

constexpr ImU32 wave = IM_COL32(236, 150, 60, 255);
constexpr ImU32 sliceTint[2] = {IM_COL32(236, 150, 60, 34), IM_COL32(64, 170, 150, 34)};
constexpr int equalChoices[] = {2, 4, 8, 16, 32};
constexpr double gridChoices[] = {4.0, 1.0, 0.5, 0.25};
constexpr const char* gridNames[] = {"BARS", "BEATS", "8THS", "16THS"};

const char* noteName(int n)
{
    static char buf[8];
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    std::snprintf(buf, sizeof buf, "%s%d", names[((n % 12) + 12) % 12], n / 12 - 1);
    return buf;
}

/// @brief A field's value from a knob's 0..1, and back.
float fromKnob(int f, float t)
{
    const cell::SliceFieldSpec& s = cell::sliceField(f);
    return s.log ? s.min * std::pow(s.max / s.min, t) : s.min + (s.max - s.min) * t;
}
float toKnob(int f, float v)
{
    const cell::SliceFieldSpec& s = cell::sliceField(f);
    const float t = s.log ? std::log(v / s.min) / std::log(s.max / s.min) : (v - s.min) / (s.max - s.min);
    return std::clamp(t, 0.0f, 1.0f);
}

std::string fieldText(int f, float v)
{
    char b[24];
    switch (f) {
    case cell::sfPitch: std::snprintf(b, sizeof b, "%+.0f ST", v); break;
    case cell::sfFine: std::snprintf(b, sizeof b, "%+.0f CT", v); break;
    case cell::sfVolume: std::snprintf(b, sizeof b, "%+.1f DB", v); break;
    case cell::sfEnvAmount: std::snprintf(b, sizeof b, "%+.0f ST", v); break;
    case cell::sfPan:
        if (std::fabs(v) < 0.02f) std::snprintf(b, sizeof b, "C");
        else std::snprintf(b, sizeof b, "%s %.0f", v < 0.0f ? "L" : "R", std::fabs(v) * 100.0f);
        break;
    case cell::sfAttack: case cell::sfDecay: case cell::sfRelease: case cell::sfEnvDecay:
        if (v < 1.0f) std::snprintf(b, sizeof b, "%.0f MS", v * 1000.0f);
        else std::snprintf(b, sizeof b, "%.2f S", v);
        break;
    case cell::sfCutoff:
        if (v < 1000.0f) std::snprintf(b, sizeof b, "%.0f HZ", v);
        else std::snprintf(b, sizeof b, "%.1f KHZ", v / 1000.0f);
        break;
    default: std::snprintf(b, sizeof b, "%.0f %%", v * 100.0f); break;
    }
    return b;
}

}  // namespace

void SlicerView::draw(ImVec2 pos, ImVec2 size)
{
    Slicer& sl = engine.slicer();
    if (selected >= sl.count()) selected = sl.count() - 1;
    const float gap = Theme::px(8.0f), ctlH = Theme::px(38.0f);
    const float headH = ctlH * 2.0f + gap * 3.0f + Theme::px(20.0f);
    const float setH = std::min(size.y * 0.42f, Theme::px(330.0f));
    drawHeader(pos, size.x);
    const float midTop = pos.y + headH, midH = size.y - headH - setH - gap;
    const float padsW = std::min(size.x * 0.3f, Theme::px(520.0f));
    drawWave(ImVec2(pos.x, midTop), ImVec2(pos.x + size.x - padsW - gap, midTop + midH));
    drawPads(ImVec2(pos.x + size.x - padsW, midTop), ImVec2(pos.x + size.x, midTop + midH));
    drawSettings(ImVec2(pos.x, midTop + midH + gap), ImVec2(size.x, setH));
}

void SlicerView::drawHeader(ImVec2 pos, float width)
{
    Slicer& sl = engine.slicer();
    const float gap = Theme::px(8.0f), ctlH = Theme::px(38.0f);
    const ImVec4 in = widgets::groupBox(pos, ImVec2(width, ctlH * 2.0f + gap * 3.0f + Theme::px(12.0f)), "SLICER  -  AFTER INTERSECT");
    float x = in.x;
    const float y = in.y;
    const auto place = [&](float w) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        x += w + gap;
    };
    // the sample
    char info[160];
    if (sl.empty()) {
        std::snprintf(info, sizeof info, "NO SAMPLE: SEND A LOOP FROM THE LOOPER'S EDITOR (TO SLICER), OR LOAD A WAV");
    } else {
        const double secs = static_cast<double>(sl.frames()) / std::max(1u, sl.rate());
        const double bpm = sl.beats() > 0.0 ? sl.beats() * 60.0 / secs : 0.0;
        std::snprintf(info, sizeof info, "%s   %.2f S   %d SLICES   %.1f BPM", sl.source()->name.empty() ? "SAMPLE" : sl.source()->name.c_str(), secs,
                      sl.count(), bpm);
    }
    const float infoW = std::max(Theme::px(200.0f), width * 0.30f);
    widgets::textLeft(ImVec2(x, y), ImVec2(x + infoW, y + ctlH), info, Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    x += infoW + gap;
    // its beats (for SYNC and the grid)
    place(Theme::px(150.0f));
    int beats = static_cast<int>(std::lround(sl.beats()));
    if (widgets::choice("beats", "THE SAMPLE LASTS", beats, 65, [](int i) { return i == 0 ? std::string("? BEATS") : std::to_string(i) + " BEATS"; },
                        ImVec2(Theme::px(150.0f), ctlH)))
        sl.setBeats(beats);
    // a WAV
    if (ImGui::GetTime() - filesListedAt > 5.0 && folder) {
        files = loopfiles::audioFiles(folder());
        filesListedAt = ImGui::GetTime();
    }
    place(Theme::px(240.0f));
    if (files.empty()) {
        widgets::button("nofiles", "NO WAVS IN LOOPS/", ImVec2(Theme::px(240.0f), ctlH), false, true);
    } else {
        filePick = std::clamp(filePick, 0, static_cast<int>(files.size()) - 1);
        widgets::choice("wav", "A WAV", filePick, static_cast<int>(files.size()),
                        [this](int i) { return std::filesystem::path(files[static_cast<std::size_t>(i)]).stem().string(); }, ImVec2(Theme::px(240.0f), ctlH));
    }
    place(Theme::px(90.0f));
    if (widgets::button("load", "LOAD", ImVec2(Theme::px(90.0f), ctlH), false, files.empty())) {
        std::string error;
        const unsigned int rate = engine.looper().rate() > 0 ? engine.looper().rate() : 48000u;
        if (sl.loadWav(files[static_cast<std::size_t>(filePick)], rate, engine.looper().tempo(), error)) message.clear(), selected = -1, editSlice = false;
        else message = error;
    }
    // by ear: AUDITION plays it all, CHOP cuts where it is
    const bool playing = sl.auditionFrame() >= 0.0;
    place(Theme::px(120.0f));
    if (widgets::button("aud", playing ? "STOP" : "AUDITION", ImVec2(Theme::px(120.0f), ctlH), playing, sl.empty())) sl.audition(!playing);
    place(Theme::px(110.0f));
    if (widgets::button("chop", "CHOP", ImVec2(Theme::px(110.0f), ctlH), false, !playing)) {
        const double at = sl.auditionFrame();
        if (at >= 0.0) {
            const std::size_t f = static_cast<std::size_t>(at);
            sl.cut(snapZero ? sl.zeroCrossing(f) : f);
        }
    }

    // the second row: chopping
    x = in.x;
    const float y2 = y + ctlH + gap;
    const auto place2 = [&](float w) {
        ImGui::SetCursorScreenPos(ImVec2(x, y2));
        x += w + gap;
    };
    place2(Theme::px(150.0f));
    widgets::choice("sens", "SENSITIVITY", sensitivity, 11, [](int i) { return "SENS " + std::to_string(i); }, ImVec2(Theme::px(150.0f), ctlH));
    place2(Theme::px(110.0f));
    if (widgets::button("hits", "AT HITS", ImVec2(Theme::px(110.0f), ctlH), false, sl.empty())) sl.chopTransients(static_cast<float>(sensitivity) / 10.0f), selected = -1;
    x += gap;
    place2(Theme::px(150.0f));
    widgets::choice("equal", "EQUAL PARTS", equalParts, 5, [](int i) { return std::to_string(equalChoices[i]) + " PARTS"; }, ImVec2(Theme::px(150.0f), ctlH));
    place2(Theme::px(100.0f));
    if (widgets::button("eq", "EQUAL", ImVec2(Theme::px(100.0f), ctlH), false, sl.empty())) sl.chopEqual(equalChoices[equalParts]), selected = -1;
    x += gap;
    place2(Theme::px(150.0f));
    widgets::choice("grid", "ON THE GRID", gridIndex, 4, [](int i) { return std::string(gridNames[i]); }, ImVec2(Theme::px(150.0f), ctlH));
    place2(Theme::px(100.0f));
    if (widgets::button("gr", "ON GRID", ImVec2(Theme::px(100.0f), ctlH), false, sl.empty() || sl.beats() <= 0.0)) sl.chopGrid(gridChoices[gridIndex]), selected = -1;
    x += gap;
    place2(Theme::px(90.0f));
    if (widgets::button("cut", "CUT", ImVec2(Theme::px(90.0f), ctlH), cutTool, sl.empty())) cutTool = !cutTool;
    place2(Theme::px(110.0f));
    if (widgets::button("zero", "SNAP ZERO", ImVec2(Theme::px(110.0f), ctlH), snapZero)) snapZero = !snapZero;
    place2(Theme::px(90.0f));
    if (widgets::button("join", "JOIN", ImVec2(Theme::px(90.0f), ctlH), false, selected < 0 || selected + 1 >= sl.count())) sl.join(selected);
    place2(Theme::px(90.0f));
    if (widgets::button("clear", "CLEAR", ImVec2(Theme::px(90.0f), ctlH), false, sl.empty() || sl.count() < 2)) sl.clear(), selected = -1;
    if (!message.empty())
        widgets::textLeft(ImVec2(x, y2), ImVec2(in.z, y2 + ctlH), message.c_str(), Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
}

void SlicerView::drawWave(ImVec2 p0, ImVec2 p1)
{
    Slicer& sl = engine.slicer();
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p0, p1, Theme::ink(Theme::idleAlpha), Theme::px(4.0f));
    if (sl.empty()) return;
    const Looper::Loop& l = *sl.source();
    const float w = p1.x - p0.x;
    const double frames = static_cast<double>(sl.frames());
    const auto xOf = [&](double f) { return p0.x + static_cast<float>(f / frames) * w; };
    const auto frameAt = [&](float mx) { return static_cast<std::size_t>(std::clamp((mx - p0.x) / w, 0.0f, 1.0f) * static_cast<float>(frames)); };
    // the slices, tinted in turn, the selected one lit, each numbered with its key
    for (int s = 0; s < sl.count(); ++s) {
        const float a = xOf(sl.slice(s).start), b = xOf(sl.slice(s).end);
        d->AddRectFilled(ImVec2(a, p0.y), ImVec2(b, p1.y), s == selected ? Theme::accent(0.28f) : sliceTint[s & 1]);
        char label[24];
        const int note = sl.noteOf(s);
        std::snprintf(label, sizeof label, "%d %s", s + 1, note >= 0 ? noteName(note) : "");
        if (b - a > Theme::px(26.0f)) widgets::textLeft(ImVec2(a + Theme::px(4.0f), p0.y + Theme::px(2.0f)), ImVec2(b, p0.y + Theme::px(18.0f)), label, Theme::px(11.0f), Theme::ink(0.75f));
    }
    // the peaks
    const float mid = (p0.y + p1.y) * 0.5f + Theme::px(6.0f), half = (p1.y - p0.y - Theme::px(24.0f)) * 0.48f;
    const int width = std::max(1, static_cast<int>(w));
    for (int x = 0; x < width; ++x) {
        const std::size_t a = l.peaks.size() * static_cast<std::size_t>(x) / static_cast<std::size_t>(width);
        const std::size_t b = std::max(a + 1, l.peaks.size() * static_cast<std::size_t>(x + 1) / static_cast<std::size_t>(width));
        float m = 0.0f;
        for (std::size_t k = a; k < b && k < l.peaks.size(); ++k) m = std::max(m, l.peaks[k]);
        const float h = std::min(1.0f, m) * half;
        d->AddLine(ImVec2(p0.x + static_cast<float>(x), mid - h), ImVec2(p0.x + static_cast<float>(x), mid + h + 1.0f), wave);
    }
    // the cuts, each with a handle to drag
    for (int s = 1; s < sl.count(); ++s) {
        const float x = xOf(sl.slice(s).start);
        d->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), s == dragging ? Theme::accent(1.0f) : Theme::ink(0.8f), Theme::px(2.0f));
        d->AddTriangleFilled(ImVec2(x - Theme::px(7.0f), p1.y), ImVec2(x + Theme::px(7.0f), p1.y), ImVec2(x, p1.y - Theme::px(12.0f)), Theme::ink(0.8f));
    }
    // where it plays: AUDITION, and each voice
    if (const double at = sl.auditionFrame(); at >= 0.0) d->AddLine(ImVec2(xOf(at), p0.y), ImVec2(xOf(at), p1.y), IM_COL32(255, 255, 255, 230), Theme::px(2.0f));
    std::array<int, cell::slicerVoices> vs{};
    std::array<double, cell::slicerVoices> vf{};
    sl.voices(vs, vf);
    for (int k = 0; k < cell::slicerVoices; ++k)
        if (vs[static_cast<std::size_t>(k)] >= 0) {
            const float x = xOf(vf[static_cast<std::size_t>(k)]);
            d->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), Theme::accent(0.9f), Theme::px(1.5f));
        }

    // touch: near a cut, move it; else, CUT: cut here; else select and play the slice
    ImGui::SetCursorScreenPos(p0);
    ImGui::InvisibleButton("wave", ImVec2(w, p1.y - p0.y));
    const float mx = ImGui::GetIO().MousePos.x;
    if (ImGui::IsItemActivated()) {
        dragging = -1;
        float best = Theme::px(16.0f);
        for (int s = 1; s < sl.count(); ++s) {
            const float dist = std::fabs(xOf(sl.slice(s).start) - mx);
            if (dist < best) best = dist, dragging = s;
        }
        if (dragging < 0) {
            const std::size_t f = frameAt(mx);
            if (cutTool) {
                const int made = sl.cut(snapZero ? sl.zeroCrossing(f) : f);
                if (made >= 0) selected = made;
            } else {
                selected = sl.sliceAt(f);
                heldPad = selected;
                sl.play(selected, true);
            }
        }
    }
    if (ImGui::IsItemActive() && dragging > 0) {
        const std::size_t f = frameAt(mx);
        sl.move(dragging, snapZero ? sl.zeroCrossing(f) : f);
    }
    if (ImGui::IsItemDeactivated()) {
        dragging = -1;
        if (heldPad >= 0) sl.play(heldPad, false), heldPad = -1;
    }
}

void SlicerView::drawPads(ImVec2 p0, ImVec2 p1)
{
    Slicer& sl = engine.slicer();
    const ImVec4 in = widgets::groupBox(p0, ImVec2(p1.x - p0.x, p1.y - p0.y), "PADS");
    const int n = std::max(1, sl.count());
    const int cols = n <= 4 ? 2 : n <= 16 ? 4 : 8;
    const int rows = (n + cols - 1) / cols;
    const float gap = Theme::px(5.0f);
    const float pw = (in.z - in.x - gap * (cols - 1)) / cols, ph = std::min(pw, (in.w - in.y - gap * (rows - 1)) / rows);
    std::array<int, cell::slicerVoices> vs{};
    std::array<double, cell::slicerVoices> vf{};
    sl.voices(vs, vf);
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int s = 0; s < sl.count(); ++s) {
        // from the bottom left up, as on a pad controller
        const int r = rows - 1 - s / cols, c = s % cols;
        const ImVec2 a(in.x + c * (pw + gap), in.y + r * (ph + gap));
        const bool sounding = std::find(vs.begin(), vs.end(), s) != vs.end();
        d->AddRectFilled(a, ImVec2(a.x + pw, a.y + ph), sounding ? Theme::accent(0.75f) : s == selected ? Theme::accent(0.3f) : Theme::ink(Theme::idleAlpha * 2.0f),
                         Theme::px(6.0f));
        char label[24];
        const int note = sl.noteOf(s);
        std::snprintf(label, sizeof label, "%d  %s", s + 1, note >= 0 ? noteName(note) : "");
        widgets::textCentered(a, ImVec2(a.x + pw, a.y + ph), label, Theme::px(12.0f), Theme::ink(0.85f));
        ImGui::PushID(s);
        ImGui::SetCursorScreenPos(a);
        ImGui::InvisibleButton("pad", ImVec2(pw, ph));
        if (ImGui::IsItemActivated()) {
            selected = s;
            if (sl.chromatic()) sl.setChromatic(true, s);
            heldPad = s;
            sl.play(s, true);
        }
        if (ImGui::IsItemDeactivated() && heldPad == s) sl.play(s, false), heldPad = -1;
        ImGui::PopID();
    }
}

void SlicerView::field(int f, ImVec2 size)
{
    Slicer& sl = engine.slicer();
    const int s = editSlice ? selected : -1;
    const cell::SliceFieldSpec& spec = cell::sliceField(f);
    const float v = sl.value(s, f);
    const bool locked = sl.locked(s, f);
    std::string label = spec.label;
    if (locked) label = "* " + label;   // the slice's own
    ImGui::PushID(f);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (spec.options > 0) {
        widgets::textCentered(at, ImVec2(at.x + size.x, at.y + Theme::px(18.0f)), label.c_str(), Theme::px(12.0f),
                              locked ? Theme::accent(1.0f) : Theme::ink(0.7f));
        ImGui::SetCursorScreenPos(ImVec2(at.x + Theme::px(4.0f), at.y + Theme::px(22.0f)));
        const int i = static_cast<int>(std::lround(v));
        if (widgets::button("sw", cell::sliceFieldOption(f, i), ImVec2(size.x - Theme::px(8.0f), std::min(size.y - Theme::px(26.0f), Theme::px(44.0f))), i != 0))
            sl.set(s, f, static_cast<float>((i + 1) % spec.options));
    } else {
        float t = toKnob(f, v);
        const std::string text = fieldText(f, v);
        if (widgets::knob("k", size, &t, label.c_str(), text.c_str(), locked ? widgets::KnobStyle::red : widgets::KnobStyle::silver))
            sl.set(s, f, fromKnob(f, t));
    }
    if (s >= 0 && locked && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) sl.unlock(s, f);   // back to the sample's
    ImGui::PopID();
}

void SlicerView::drawSettings(ImVec2 pos, ImVec2 size)
{
    Slicer& sl = engine.slicer();
    const float gap = Theme::px(8.0f), ctlH = Theme::px(38.0f);
    const float rowH = (size.y - gap) * 0.5f;
    // the first row: whose settings, PLAY, AMP, MODE
    {
        float x = pos.x;
        const float whoW = Theme::px(200.0f);
        const ImVec4 who = widgets::groupBox(ImVec2(x, pos.y), ImVec2(whoW, rowH), "SETTINGS OF");
        ImGui::SetCursorScreenPos(ImVec2(who.x, who.y));
        if (widgets::button("smp", "SAMPLE", ImVec2(who.z - who.x, ctlH), !editSlice)) editSlice = false;
        char name[32];
        std::snprintf(name, sizeof name, selected >= 0 ? "SLICE %d" : "SLICE -", selected + 1);
        ImGui::SetCursorScreenPos(ImVec2(who.x, who.y + ctlH + Theme::px(6.0f)));
        if (widgets::button("slc", name, ImVec2(who.z - who.x, ctlH), editSlice, selected < 0)) editSlice = true;
        ImGui::SetCursorScreenPos(ImVec2(who.x, who.y + 2.0f * (ctlH + Theme::px(6.0f))));
        if (widgets::button("unl", "UNLOCK ALL", ImVec2(who.z - who.x, ctlH), false, !editSlice || selected < 0)) sl.unlockAll(selected);
        if (editSlice && selected < 0) editSlice = false;
        x += whoW + gap;
        const float rest = pos.x + size.x - x;
        const int play[] = {cell::sfPitch, cell::sfFine, cell::sfVolume, cell::sfPan};
        const int amp[] = {cell::sfAttack, cell::sfDecay, cell::sfSustain, cell::sfRelease};
        const int mode[] = {cell::sfReverse, cell::sfLoop, cell::sfOneShot, cell::sfChoke, cell::sfSync};
        const float unit = (rest - 2.0f * gap) / 13.0f;
        const auto box = [&](const char* title, ImU32 colour, const int* fields, int n) {
            const float bw = unit * static_cast<float>(n);
            const ImVec4 in = colour ? widgets::colourBox(ImVec2(x, pos.y), ImVec2(bw, rowH), title, colour) : widgets::groupBox(ImVec2(x, pos.y), ImVec2(bw, rowH), title);
            const float cw = (in.z - in.x) / static_cast<float>(n);
            for (int k = 0; k < n; ++k) {
                ImGui::SetCursorScreenPos(ImVec2(in.x + cw * k, in.y));
                field(fields[k], ImVec2(cw, in.w - in.y));
            }
            x += bw + gap;
        };
        box("PLAY", 0, play, 4);
        box("AMP ENVELOPE", widgets::colours::envelope, amp, 4);
        box("MODE", 0, mode, 5);
    }
    // the second row: FILTER, then the kit's keys
    {
        float x = pos.x;
        const float y = pos.y + rowH + gap;
        const int filter[] = {cell::sfFilter, cell::sfCutoff, cell::sfReso, cell::sfDrive, cell::sfEnvAmount, cell::sfEnvDecay, cell::sfKeyTrack};
        const float keysW = std::max(Theme::px(420.0f), size.x * 0.32f);
        const float fw = size.x - keysW - gap;
        const ImVec4 in = widgets::colourBox(ImVec2(x, y), ImVec2(fw, rowH), "FILTER", widgets::colours::filter);
        const float cw = (in.z - in.x) / 7.0f;
        for (int k = 0; k < 7; ++k) {
            ImGui::SetCursorScreenPos(ImVec2(in.x + cw * k, in.y));
            field(filter[k], ImVec2(cw, in.w - in.y));
        }
        x += fw + gap;
        const ImVec4 keys = widgets::groupBox(ImVec2(x, y), ImVec2(keysW, rowH), "KEYS  -  MIDI DESTINATION: SLICER");
        const float kw = (keys.z - keys.x - gap) * 0.5f;
        ImGui::SetCursorScreenPos(ImVec2(keys.x, keys.y));
        int base = sl.baseNote();
        if (widgets::choice("base", "FIRST KEY", base, 128, [](int i) { return std::string("FROM ") + noteName(i); }, ImVec2(kw, ctlH))) sl.setBaseNote(base);
        ImGui::SetCursorScreenPos(ImVec2(keys.x + kw + gap, keys.y));
        if (widgets::button("chrom", sl.chromatic() ? "ONE SLICE, ALL KEYS" : "A SLICE A KEY", ImVec2(kw, ctlH), sl.chromatic(), sl.empty()))
            sl.setChromatic(!sl.chromatic(), std::max(0, selected));
        const float kh = keys.w - keys.y - ctlH - gap;
        float level = std::clamp(sl.gain() / 2.0f, 0.0f, 1.0f), vel = sl.velocity();
        char lt[16], vt[16];
        std::snprintf(lt, sizeof lt, "%+.1f DB", 20.0f * std::log10(std::max(1e-4f, sl.gain())));
        std::snprintf(vt, sizeof vt, "%.0f %%", vel * 100.0f);
        ImGui::SetCursorScreenPos(ImVec2(keys.x, keys.y + ctlH + gap));
        if (widgets::knob("level", ImVec2(kw, kh), &level, "LEVEL", lt)) sl.setGain(level * 2.0f);
        ImGui::SetCursorScreenPos(ImVec2(keys.x + kw + gap, keys.y + ctlH + gap));
        if (widgets::knob("vel", ImVec2(kw, kh), &vel, "VELOCITY", vt)) sl.setVelocity(vel);
    }
}
