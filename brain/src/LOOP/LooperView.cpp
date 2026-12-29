#include "LooperView.hpp"

#include "NOTES/SEQ1601/Seq1601.hpp"

#include "MIXER/ChannelMixer.hpp"
#include "CHIP/Chip.hpp"
#include "MIXER/Effects.hpp"
#include "DRONE/Drone.hpp"
#include "AUDIO/Engine.hpp"
#include "LoopCell.hpp"
#include "LoopFiles.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <string>
#include <thread>

/// @file LooperView.cpp
/// @brief The LOOP page's drawing and touch: see LooperView.hpp.

namespace {

constexpr ImU32 wave = IM_COL32(64, 170, 150, 255);
constexpr ImU32 pendingWave = IM_COL32(236, 150, 60, 255);
constexpr const char* unitNames[] = {"STEPS", "BEATS", "BARS"};

/// @brief The effects a region can be run through: the inserts' cells (each in a process of its own,
///        LoopCell), less the Stardust (its units are live, one slot each).
bool regionEffect(int type) { return type != fx::none && LoopCell::supports(type); }

/// @brief Let go of an insert off this thread: a cell's waits for its process to leave.
void retire(std::shared_ptr<LoopInsert> insert)
{
    if (insert)
        std::thread([p = std::move(insert)]() mutable { p.reset(); }).detach();
}

/// @brief A cassette drawn at @p p0 .. @p p1: its shell, label and window, the two tape packs
///        (the left one emptying into the right one as @p progress goes 0 .. 1) and the hubs
///        turned to @p a1 / @p a2. @p lit outlines it, while it plays.
void drawCassette(ImDrawList* d, ImVec2 p0, ImVec2 p1, float progress, float a1, float a2, bool lit)
{
    const float w = p1.x - p0.x, h = p1.y - p0.y;
    const auto at = [&](float x, float y) { return ImVec2(p0.x + w * x, p0.y + h * y); };
    d->AddRectFilled(p0, p1, IM_COL32(44, 44, 50, 255), h * 0.08f);                       // the shell
    d->AddRect(p0, p1, lit ? IM_COL32(236, 150, 60, 255) : IM_COL32(90, 90, 98, 255), h * 0.08f, std::max(1.0f, h * 0.025f));   // rounding, thickness (1.92 order)
    d->AddRectFilled(at(0.06f, 0.08f), at(0.94f, 0.64f), IM_COL32(234, 224, 198, 255), h * 0.04f);   // the label
    d->AddRectFilled(at(0.06f, 0.10f), at(0.94f, 0.19f), IM_COL32(230, 118, 40, 255));               // its stripe
    if (h > 40.0f) {   // its lines, where there is room to write
        for (float y : {0.24f, 0.60f})
            d->AddLine(at(0.10f, y), at(0.90f, y), IM_COL32(120, 110, 100, 160), 1.0f);
    }
    const ImVec2 w0 = at(0.22f, 0.29f), w1 = at(0.78f, 0.55f);                           // the window
    d->AddRectFilled(w0, w1, IM_COL32(28, 26, 30, 255), h * 0.05f);
    const float cy = p0.y + h * 0.42f, rMin = h * 0.075f, rMax = h * 0.205f;
    const float pr = std::clamp(progress, 0.0f, 1.0f);
    const ImVec2 c1(p0.x + w * 0.32f, cy), c2(p0.x + w * 0.68f, cy);
    // the packs, as wide as the tape they hold (by area), seen through the window
    d->PushClipRect(w0, w1, true);
    d->AddCircleFilled(c1, rMin + (rMax - rMin) * std::sqrt(1.0f - pr), IM_COL32(92, 58, 36, 255));
    d->AddCircleFilled(c2, rMin + (rMax - rMin) * std::sqrt(pr), IM_COL32(92, 58, 36, 255));
    d->PopClipRect();
    // the hubs: white, six teeth, turning
    for (int k = 0; k < 2; ++k) {
        const ImVec2 c = k == 0 ? c1 : c2;
        const float ang = k == 0 ? a1 : a2, rh = h * 0.062f;
        d->AddCircleFilled(c, rh, IM_COL32(236, 236, 232, 255));
        for (int t = 0; t < 6; ++t) {
            const float th = ang + static_cast<float>(t) * 1.0471976f;
            d->AddLine(ImVec2(c.x + std::cos(th) * rh * 0.35f, c.y + std::sin(th) * rh * 0.35f),
                       ImVec2(c.x + std::cos(th) * rh * 0.95f, c.y + std::sin(th) * rh * 0.95f), IM_COL32(60, 60, 66, 255), std::max(1.0f, h * 0.022f));
        }
        d->AddCircleFilled(c, rh * 0.28f, IM_COL32(44, 44, 50, 255));
    }
    // the head end: the trapezoid, its holes, and the tape running across it
    const ImVec2 trap[4] = {at(0.18f, 1.0f), at(0.26f, 0.74f), at(0.74f, 0.74f), at(0.82f, 1.0f)};
    d->AddConvexPolyFilled(trap, 4, IM_COL32(58, 58, 66, 255));
    d->AddLine(at(0.24f, 0.84f), at(0.76f, 0.84f), IM_COL32(92, 58, 36, 255), std::max(1.0f, h * 0.02f));
    for (float x : {0.34f, 0.66f})
        d->AddCircleFilled(at(x, 0.90f), h * 0.035f, IM_COL32(20, 20, 24, 255));
    if (h > 30.0f)
        for (const ImVec2 sc : {at(0.04f, 0.06f), at(0.96f, 0.06f), at(0.04f, 0.94f), at(0.96f, 0.94f)})
            d->AddCircleFilled(sc, h * 0.022f, IM_COL32(120, 120, 128, 255));
}

}  // namespace

void LooperView::cassette(const Looper::Loop& l, ImVec2 p0, ImVec2 p1)
{
    if (!l.tape) return;
    Looper& looper = engine.looper();
    // the tape runs left to right; a hub turns the faster the less tape is wound on it
    const float speed = l.tape->shownSpeed.load(std::memory_order_relaxed);
    const float progress = l.beats > 0.0 && looper.running() ? static_cast<float>(std::fmod(std::max(0.0, looper.beatNow()), l.beats) / l.beats) : 0.0f;
    if (reels.size() > 64) reels.clear();
    std::array<float, 2>& a = reels[l.tape.get()];
    const float dt = ImGui::GetIO().DeltaTime, h = p1.y - p0.y;
    const float r1 = 0.075f + 0.13f * std::sqrt(1.0f - progress), r2 = 0.075f + 0.13f * std::sqrt(progress);
    a[0] += dt * speed * 1.2f / r1;
    a[1] += dt * speed * 1.2f / r2;
    for (float& v : a) v = std::fmod(v, 6.2831853f);
    drawCassette(ImGui::GetWindowDrawList(), p0, p1, progress, a[0], a[1], l.playing && speed > 0.01f);
    (void)h;
}

void LooperView::drawPlayback(const Looper::LoopPtr& cur, ImVec2 pos, float width, float height)
{
    Looper::TapeSettings& t = *cur->tape;
    const bool tape = cur->cassette();
    const float ctlH = Theme::px(36.0f), gap = Theme::px(6.0f), kh = ctlH + Theme::px(40.0f), kw = Theme::px(66.0f);
    float x = pos.x;
    if (tape) {   // the cassette itself
        const float ch = height - Theme::px(4.0f), cw = ch * 1.58f;
        cassette(*cur, ImVec2(x, pos.y), ImVec2(x + cw, pos.y + ch));
        x += cw + gap * 2.0f;
    }
    widgets::textLeft(ImVec2(x, pos.y), ImVec2(x + Theme::px(200.0f), pos.y + Theme::px(14.0f)), "PLAYBACK", Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y + Theme::px(16.0f)));
    if (widgets::button("digital", "DIGITAL", ImVec2(Theme::px(110.0f), ctlH), !tape))
        t.mode.store(static_cast<int>(Looper::Playback::digital));
    ImGui::SetCursorScreenPos(ImVec2(x + Theme::px(116.0f), pos.y + Theme::px(16.0f)));
    if (widgets::button("cassette", "     CASSETTE", ImVec2(Theme::px(140.0f), ctlH), tape))
        t.mode.store(static_cast<int>(Looper::Playback::cassette));
    {   // its icon on the key
        const ImVec2 i0(x + Theme::px(124.0f), pos.y + Theme::px(16.0f) + ctlH * 0.24f);
        drawCassette(ImGui::GetWindowDrawList(), i0, ImVec2(i0.x + ctlH * 0.52f * 1.58f, i0.y + ctlH * 0.52f), 0.5f, 0.0f, 0.4f, false);
    }
    x += Theme::px(262.0f) + gap;
    // PITCH, as the MT4X's: the speed 10 % either way, a detent in the middle
    {
        const float vs = t.varispeed.load(std::memory_order_relaxed);
        float k = (vs + 0.1f) / 0.2f;
        char text[16];
        std::snprintf(text, sizeof text, "%+.1f%%", static_cast<double>(vs) * 100.0);
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y - Theme::px(2.0f)));
        if (widgets::knob("pitch", ImVec2(kw, kh), &k, "PITCH", text, widgets::KnobStyle::silver, true)) {
            float v = std::round((k * 0.2f - 0.1f) * 1000.0f) / 1000.0f;   // in steps of 0.1 %
            if (std::fabs(v) < 0.004f) v = 0.0f;                             // the centre detent
            t.varispeed.store(std::clamp(v, -0.1f, 0.1f), std::memory_order_relaxed);
        }
        x += kw + gap;
    }
    if (!tape) {
        widgets::textLeft(ImVec2(x, pos.y + Theme::px(16.0f)), ImVec2(pos.x + width, pos.y + Theme::px(16.0f) + ctlH),
                          "as recorded, sample for sample  -  CASSETTE plays it off a tape: wow, flutter, saturation, hiss, dropouts",
                          Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y + Theme::px(16.0f)));
    int preset = tapePresetShown;
    if (widgets::choice("tapepreset", "CASSETTE  ->  TAPE", preset, Looper::tapePresetCount,
                        [](int i) { return std::string(Looper::tapePreset(i).name); }, ImVec2(Theme::px(170.0f), ctlH))) {
        tapePresetShown = preset;
        Looper::applyPreset(t, preset);
    }
    x += Theme::px(170.0f) + gap;
    struct Knob { const char* label; std::atomic<float>* value; widgets::KnobStyle style; };
    const Knob knobs[] = {{"WOW", &t.wow, widgets::KnobStyle::dark},          {"FLUTTER", &t.flutter, widgets::KnobStyle::dark},
                          {"AGE", &t.age, widgets::KnobStyle::brown},         {"SATURATE", &t.saturation, widgets::KnobStyle::red},
                          {"HISS", &t.hiss, widgets::KnobStyle::dark},        {"DROPOUTS", &t.dropouts, widgets::KnobStyle::dark}};
    // the six as wide as there is room for, before any is left out (the SEND controls share the row)
    const float tkw = std::clamp((pos.x + width - x) / 6.0f, Theme::px(44.0f), kw);
    for (int i = 0; i < 6 && x + tkw <= pos.x + width + 0.5f; ++i) {
        float v = knobs[i].value->load(std::memory_order_relaxed);
        char text[16];
        std::snprintf(text, sizeof text, "%.0f%%", static_cast<double>(v) * 100.0);
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y - Theme::px(2.0f)));
        ImGui::PushID(700 + i);
        if (widgets::knob("tape", ImVec2(tkw, kh), &v, knobs[i].label, text, knobs[i].style, true))
            knobs[i].value->store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed);
        ImGui::PopID();
        x += tkw;
    }
}

std::string LooperView::loopsFolder() const
{
    if (!loopsDir.empty())
        return loopsDir;
    const std::string& data = chip::dataFolder();
    return (std::filesystem::path(data.empty() ? std::string("./") : data) / "loops").string();
}

std::vector<std::size_t> LooperView::markers(const Looper::Loop& loop)
{
    if (snapMode == 2) return loopfiles::grid(loop, 1.0);
    if (snapMode == 3) return loopfiles::grid(loop, 0.25);
    // the hits: found again when the loop or the sensitivity changed (an edit makes a new loop)
    if (hitsFor != &loop || hitsFrames != loop.frames() || hitsSensitivity != detectSensitivity) {
        hits = loopfiles::onsets(loop.left, loop.right, engine.looper().rate() > 0 ? engine.looper().rate() : 48000, detectSensitivity);
        hitsFor = &loop, hitsFrames = loop.frames(), hitsSensitivity = detectSensitivity;
    }
    return hits;
}

void LooperView::drawMarkers(const Looper::LoopPtr& cur, ImVec2 pos, float width)
{
    Looper& looper = engine.looper();
    const float ctlH = Theme::px(36.0f), gap = Theme::px(6.0f);
    float x = pos.x;
    widgets::textLeft(ImVec2(x, pos.y), ImVec2(x + Theme::px(46.0f), pos.y + ctlH), "SNAP", Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
    x += Theme::px(46.0f);
    static const char* const modes[] = {"OFF", "HITS", "BEATS", "16THS"};
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    int mode = snapMode;
    if (widgets::choice("snap", "EDITOR  ->  SNAP TO", mode, 4, [](int i) { return std::string(modes[i]); }, ImVec2(Theme::px(150.0f), ctlH)))
        snapMode = mode;
    x += Theme::px(150.0f) + gap * 2.0f;
    // DETECT: how soft a hit still counts
    widgets::textLeft(ImVec2(x, pos.y), ImVec2(x + Theme::px(60.0f), pos.y + ctlH), "DETECT", Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
    x += Theme::px(60.0f);
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    int sens = static_cast<int>(std::lround(detectSensitivity * 10.0f));
    if (widgets::choiceRange("detect", "EDITOR  ->  DETECT", sens, 0, 10, "%d", ImVec2(Theme::px(130.0f), ctlH)))
        detectSensitivity = static_cast<float>(sens) / 10.0f;
    x += Theme::px(130.0f) + gap * 2.0f;
    // SLICE AT MARKERS: a slice for every stretch between them, each in its place in the loop
    const std::vector<std::size_t> marks = markers(*cur);
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    if (widgets::button("slicemarks", "SLICE AT MARKERS", ImVec2(Theme::px(190.0f), ctlH), false, marks.empty()) && !marks.empty()) {
        const Looper::LoopPtr original = cur;
        const Looper::Loop& l = *original;
        const std::size_t frames = l.frames();
        const double period = l.period > 0.0 ? l.period : l.beats;
        std::vector<std::size_t> cuts = {0};
        for (std::size_t m : marks)
            if (m > cuts.back() + 64 && m + 64 < frames) cuts.push_back(m);
        cuts.push_back(frames);
        for (std::size_t k = 0; k + 1 < cuts.size(); ++k) {
            auto piece = std::make_shared<Looper::Loop>();
            piece->left.assign(l.left.begin() + static_cast<long>(cuts[k]), l.left.begin() + static_cast<long>(cuts[k + 1]));
            piece->right.assign(l.right.begin() + static_cast<long>(cuts[k]), l.right.begin() + static_cast<long>(cuts[k + 1]));
            piece->beats = l.beats * static_cast<double>(cuts[k + 1] - cuts[k]) / static_cast<double>(frames);
            piece->period = period;
            piece->start = l.start + l.beats * static_cast<double>(cuts[k]) / static_cast<double>(frames);
            piece->playing = l.playing;
            piece->name = l.name + "." + std::to_string(k + 1);
            piece->tape->copyFrom(*l.tape);
            piece->computePeaks();
            if (k == 0) looper.replaceLoop(rack, loop, piece);
            else looper.replaceLoop(rack, loop + static_cast<int>(k) - 1, piece, true);
        }
        undoLoop = original, undoRack = rack, undoIndex = loop, undoRemoves = static_cast<int>(cuts.size()) - 2;
        selA = selB = 0;
        return;
    }
    x += Theme::px(190.0f) + gap * 2.0f;
    // at the right: its length halved or doubled (a file's beats are a guess from the tempo; a
    // slice's are its place in the loop, so not for those), and the rack's playback muted
    const float halfW = Theme::px(56.0f), muteW = Theme::px(130.0f);
    float rx = pos.x + width - muteW - 2.0f * (halfW + gap);
    const float textEnd = rx - gap;
    const bool whole = cur->period <= 0.0;
    ImGui::SetCursorScreenPos(ImVec2(rx, pos.y));
    if (widgets::button("halfbeats", "/2", ImVec2(halfW, ctlH), false, !whole) && whole && cur->beats > 0.25)
        edit([](Looper::Loop& l, Looper::LoopPtr&) { l.beats *= 0.5; return true; });
    rx += halfW + gap;
    ImGui::SetCursorScreenPos(ImVec2(rx, pos.y));
    if (widgets::button("doublebeats", "x2", ImVec2(halfW, ctlH), false, !whole) && whole && cur->beats < 256.0)
        edit([](Looper::Loop& l, Looper::LoopPtr&) { l.beats *= 2.0; return true; });
    rx += halfW + gap;
    if (Parameter* mute = params.find("loop." + std::to_string(rack + 1) + ".mute")) {   // the mixer's M on the rack's strip
        ImGui::SetCursorScreenPos(ImVec2(rx, pos.y));
        if (widgets::button("muterack", "MUTE RACK", ImVec2(muteW, ctlH), mute->boolValue()))
            mute->set(mute->boolValue() ? 0.0f : 1.0f);
    }
    char text[128];
    if (snapMode <= 1)
        std::snprintf(text, sizeof text, "%zu hits found  -  the slices stay in their place: together they play the loop, pause any to drop it", marks.size());
    else
        std::snprintf(text, sizeof text, "%zu %s on the transport's grid", marks.size(), snapMode == 2 ? "beats" : "sixteenths");
    widgets::textLeft(ImVec2(x, pos.y), ImVec2(textEnd, pos.y + ctlH), text, Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
}

void LooperView::updatePreview(const Looper::LoopPtr& cur)
{
    Looper& looper = engine.looper();
    const bool wanted = cur && regionEffect(fxType) && looper.rate() > 0;
    if (!wanted) {
        if (preview || previewLoop) looper.setInsert(nullptr, nullptr);
        retire(std::move(preview));
        preview.reset(), previewLoop.reset(), previewType = -1;
        return;
    }
    if (!preview || previewType != fxType) {   // a new effect: made ready here, then handed over
        std::shared_ptr<LoopInsert> old = std::move(preview);
        preview = std::make_shared<LoopCell>(fxType, looper.rate());
        previewType = fxType;
        previewLoop.reset();
        looper.setInsert(nullptr, nullptr);   // the old one off every loop before it goes
        retire(std::move(old));
    }
    if (previewLoop != cur) {   // on this loop only (an edit makes a new one: it moves with it)
        looper.setInsert(cur, preview);
        previewLoop = cur;
    }
}

View::LiveTarget LooperView::liveTarget() const
{
    LiveTarget t;
    if (page == 1) {
        t.kind = LiveTarget::instrument;
        t.target = Seq1601::slicer;
    }
    return t;
}

void LooperView::sendToSlicer(const Looper::LoopPtr& cur)
{
    Looper& looper = engine.looper();
    const unsigned int rate = looper.rate() > 0 ? looper.rate() : 48000u;
    Looper::LoopPtr from = cur;
    if (sendTape) from = Looper::renderTape(*cur, rate);
    Looper::Loop part;
    part.name = cur->name;
    const std::size_t n = from->frames();
    std::size_t a = 0, b = n;
    if (selA != selB) a = std::min(selA, selB), b = std::min(n, std::max(selA, selB));   // the region
    if (b <= a) return;
    part.left.assign(from->left.begin() + static_cast<std::ptrdiff_t>(a), from->left.begin() + static_cast<std::ptrdiff_t>(b));
    part.right.assign(from->right.begin() + static_cast<std::ptrdiff_t>(a), from->right.begin() + static_cast<std::ptrdiff_t>(b));
    part.beats = n > 0 ? from->beats * static_cast<double>(b - a) / static_cast<double>(n) : 0.0;
    if (part.beats > 0.0 && std::fabs(part.beats - std::round(part.beats)) < 0.02) part.beats = std::round(part.beats);
    engine.slicer().load(part, rate);
    slicerView.select(-1);
    sendMessage = cur->name + (selA != selB ? " (REGION)" : "") + "  ->  SLICER";
    page = 1;
}

void LooperView::sendToDrone(const Looper::LoopPtr& cur)
{
    Looper& looper = engine.looper();
    if (sendDrone >= Engine::droneCount) {   // the SLICER
        if (cur) sendToSlicer(cur);
        return;
    }
    if (!cur || !looper.rackActive(rack)) return;
    int index = loop;
    std::string what = cur->name;
    if (sendTape) {   // its tape, rendered into a loop of its own beside it (paused), which the drone plays
        Looper::LoopPtr taped = Looper::renderTape(*cur, looper.rate() > 0 ? looper.rate() : 48000u);
        taped->playing = false;
        index = looper.add(rack, taped);
        if (index < 0) {
            sendMessage = "the rack is full: no room for the tape's loop";
            return;
        }
        what = taped->name;
    }
    if (index >= 16) {
        sendMessage = "a drone reaches a rack's first 16 loops";
        return;
    }
    const std::string q = "drone." + std::to_string(sendDrone + 1);
    if (Parameter* src = params.find(q + ".src")) src->set(static_cast<float>(Drone::builtinCount + 1 + rack * 16 + index));
    if (Parameter* on = params.find(q + ".on")) on->set(1.0f);
    sendMessage = what + "  ->  DRONE " + std::to_string(sendDrone + 1);
}

Looper::LoopPtr LooperView::selected() const
{
    Looper& looper = engine.looper();
    const auto list = looper.loops(rack);
    return loop >= 0 && loop < static_cast<int>(list.size()) ? list[static_cast<std::size_t>(loop)] : nullptr;
}

template <typename Edit>
void LooperView::edit(Edit change)
{
    const Looper::LoopPtr original = selected();
    if (!original)
        return;
    auto copy = std::make_shared<Looper::Loop>(*original);
    Looper::LoopPtr second;   // a slice's second half
    if (!change(*copy, second))
        return;
    copy->computePeaks();
    engine.looper().replaceLoop(rack, loop, copy);
    undoLoop = original;
    undoRack = rack;
    undoIndex = loop;
    undoRemoves = 0;
    if (second) {
        second->computePeaks();
        engine.looper().replaceLoop(rack, loop, second, true);
        undoRemoves = 1;
    }
    selA = selB = 0;
}

void LooperView::waveform(const Looper::Loop& l, ImVec2 p0, ImVec2 p1, ImU32 colour)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p0, p1, Theme::ink(Theme::idleAlpha), Theme::px(4.0f));
    const float mid = (p0.y + p1.y) * 0.5f, half = (p1.y - p0.y) * 0.46f;
    const int width = std::max(1, static_cast<int>(p1.x - p0.x));
    for (int x = 0; x < width; ++x) {
        const std::size_t a = l.peaks.size() * static_cast<std::size_t>(x) / static_cast<std::size_t>(width);
        const std::size_t b = std::max(a + 1, l.peaks.size() * static_cast<std::size_t>(x + 1) / static_cast<std::size_t>(width));
        float m = 0.0f;
        for (std::size_t k = a; k < b && k < l.peaks.size(); ++k) m = std::max(m, l.peaks[k]);
        const float h = std::min(1.0f, m) * half;
        d->AddLine(ImVec2(p0.x + static_cast<float>(x), mid - h), ImVec2(p0.x + static_cast<float>(x), mid + h + 1.0f), colour);
    }
    for (int b = 1; b < static_cast<int>(std::ceil(l.beats)); ++b) {   // the beats it spans
        const float x = p0.x + (p1.x - p0.x) * static_cast<float>(b / l.beats);
        d->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), Theme::ink(b % 4 == 0 ? Theme::outlineAlpha : Theme::idleAlpha * 2.0f), 1.0f);
    }
}

void LooperView::draw(ImVec2 pos, ImVec2 size)
{
    // the tabs: the LOOPER and the SLICER
    const float pad = Theme::px(8.0f), tabH = Theme::px(36.0f), tabW = Theme::px(170.0f);
    static const char* tabs[] = {"LOOPER", "SLICER"};
    for (int t = 0; t < 2; ++t) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + t * (tabW + Theme::px(6.0f)), pos.y + pad));
        if (widgets::button(t == 0 ? "tab0" : "tab1", tabs[t], ImVec2(tabW, tabH), page == t)) page = t;
    }
    const ImVec2 below(pos.x, pos.y + tabH + pad);
    const ImVec2 room(size.x, size.y - tabH - pad);
    if (page == 1) {
        ImGui::PushID("slicer");
        slicerView.draw(ImVec2(below.x + pad, below.y + pad), ImVec2(room.x - 2.0f * pad, room.y - 2.0f * pad));
        ImGui::PopID();
        return;
    }
    drawLooper(below, room);
}

void LooperView::drawLooper(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(8.0f), gap = Theme::px(8.0f);
    const float topH = (size.y - 2.0f * pad - gap) * 0.46f;
    const float racksW = std::min(Theme::px(520.0f), size.x * 0.32f);
    const ImVec2 origin(pos.x + pad, pos.y + pad);
    drawLive(origin, ImVec2(size.x - 2.0f * pad - racksW - gap, topH));
    drawRacks(ImVec2(pos.x + size.x - pad - racksW, origin.y), ImVec2(racksW, size.y - 2.0f * pad));
    drawEditor(ImVec2(origin.x, origin.y + topH + gap), ImVec2(size.x - 2.0f * pad - racksW - gap, size.y - 2.0f * pad - topH - gap));
}

void LooperView::drawLive(ImVec2 pos, ImVec2 size)
{
    Looper& looper = engine.looper();
    const ImVec4 in = widgets::groupBox(pos, size, "LIVE INPUT");
    const float ctlH = Theme::px(36.0f), gap = Theme::px(6.0f);
    float x = in.x;
    const auto label = [&](const char* text, float w) {
        widgets::textLeft(ImVec2(x, in.y), ImVec2(x + w, in.y + ctlH), text, Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
        x += w;
    };
    label("SOURCE", Theme::px(60.0f));
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    // the sources: the input (both, left, right) and the output, then any strip on the mixer -
    // the interface's inputs and everything the core plays - and the send buses, each taken
    // after its effects and before its fader
    std::vector<int> codes;
    std::vector<std::string> names;
    for (int k = 0; k < static_cast<int>(Looper::Source::count); ++k) {
        codes.push_back(k);
        names.emplace_back(Looper::sourceName(k));
    }
    for (int t = 0; t < ChannelMixer::trackCount; ++t)
        if (stripShown && stripShown(t)) {
            codes.push_back(Looper::stripBase + t);
            names.push_back("MIX  " + ChannelMixer::trackName(t));
        }
    for (int b = 0; b < ChannelMixer::busCount; ++b) {
        codes.push_back(Looper::stripBase + ChannelMixer::trackCount + b);
        names.push_back(std::string("MIX  BUS ") + static_cast<char>('A' + b));
    }
    int src = 0;
    for (std::size_t k = 0; k < codes.size(); ++k)
        if (codes[k] == looper.sourceCode()) src = static_cast<int>(k);
    if (widgets::choice("source", "LOOPER  ->  SOURCE", src, static_cast<int>(codes.size()),
                        [&names](int i) { return names[static_cast<std::size_t>(i)]; }, ImVec2(Theme::px(170.0f), ctlH)))
        looper.setSourceCode(codes[static_cast<std::size_t>(src)]);
    x += Theme::px(170.0f) + gap * 2.0f;
    label("LAST", Theme::px(40.0f));
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    int len = length - 1;
    if (widgets::choice("length", "LOOPER  ->  LENGTH", len, 32, [](int i) { return std::to_string(i + 1); }, ImVec2(Theme::px(110.0f), ctlH)))
        length = len + 1;
    x += Theme::px(110.0f) + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    if (widgets::choice("unit", "LOOPER  ->  UNIT", unit, 3, [](int i) { return std::string(unitNames[i]); }, ImVec2(Theme::px(130.0f), ctlH)))
        unit = std::clamp(unit, 0, 2);
    x += Theme::px(130.0f) + gap * 2.0f;
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    // TWONK_LOOP_SELFTEST: GRAB a few seconds in (to chase a crash)
    static const bool selftest = std::getenv("TWONK_LOOP_SELFTEST") != nullptr;
    static int frames = 0;
    ++frames;
    const bool autoGrab = selftest && frames == 300;
    if (autoGrab) std::fprintf(stderr, "looper selftest: grab\n");
    // GRAB: the input's last N units, straight into the selected rack and the editor
    // in time with the transport: while it runs, a GRAB waits for the next unit's start and takes
    // the units that end there; a second tap lets it go. Stopped, it takes up to now.
    const auto press = [&](int which) {
        if (grabArmed == which) { grabArmed = 0; return; }
        if (looper.running()) {
            grabArmed = which;
            grabAt = std::ceil(looper.beatNow() / unitBeats() - 1e-6) * unitBeats();
        } else if (looper.grab(static_cast<double>(length) * unitBeats(), unitBeats(), which == 2, which == 3)) {
            landPending();
        }
    };
    if (grabArmed && !looper.running()) grabArmed = 0;
    if (grabArmed && looper.beatNow() >= grabAt) {
        const bool out = grabArmed == 2, dry = grabArmed == 3;
        grabArmed = 0;
        if (looper.grab(static_cast<double>(length) * unitBeats(), unitBeats(), out, dry)) landPending();
    }
    if (widgets::button("grab", grabArmed == 1 ? "GRAB ..." : "GRAB", ImVec2(Theme::px(90.0f), ctlH), grabArmed == 1) || autoGrab) press(1);
    x += Theme::px(90.0f) + gap;
    // the source as it was before its effects (the input's inserts, or the strip's)
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    if (widgets::button("grabdry", grabArmed == 3 ? "GRAB DRY ..." : "GRAB DRY", ImVec2(Theme::px(116.0f), ctlH), grabArmed == 3,
                        looper.currentSource() == Looper::Source::output))
        press(3);
    x += Theme::px(116.0f) + gap;
    // the output as it is playing, whatever the source shows
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    if (widgets::button("grabout", grabArmed == 2 ? "GRAB OUT ..." : "GRAB OUT", ImVec2(Theme::px(116.0f), ctlH), grabArmed == 2)) press(2);
    x += Theme::px(116.0f) + gap * 2.0f;
    // LAND AS: how a grab plays once it is in the rack - as recorded, or off a cassette
    label("LAND AS", Theme::px(64.0f));
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    if (widgets::button("landdigital", "DIGITAL", ImVec2(Theme::px(104.0f), ctlH), !landCassette)) landCassette = false;
    x += Theme::px(104.0f) + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    if (widgets::button("landcassette", "       CASSETTE", ImVec2(Theme::px(136.0f), ctlH), landCassette)) landCassette = true;
    {
        const float ih = ctlH * 0.46f, ix = x + Theme::px(10.0f), iy = in.y + (ctlH - ih) * 0.5f;
        drawCassette(ImGui::GetWindowDrawList(), ImVec2(ix, iy), ImVec2(ix + ih * 1.58f, iy + ih), 0.5f, 0.0f, 0.4f, false);
    }
    x += Theme::px(136.0f) + gap * 2.0f;
    // MUTE INPUT: every input strip out of the mix (their M on the mixer); the looper still hears them
    {
        std::vector<Parameter*> mutes;
        for (int c = 0; c < ChannelMixer::inputStrips; ++c) {
            bool stereo = false;
            if (engine.inputStrip(c, stereo))
                if (Parameter* m = params.find(mixerTrackOwner(ChannelMixer::inputTrack(c)) + ".mute")) mutes.push_back(m);
        }
        const bool all = !mutes.empty() && std::all_of(mutes.begin(), mutes.end(), [](const Parameter* m) { return m->boolValue(); });
        ImGui::SetCursorScreenPos(ImVec2(x, in.y));
        if (widgets::button("muteinput", "MUTE INPUT", ImVec2(Theme::px(130.0f), ctlH), all, mutes.empty()))
            for (Parameter* m : mutes) m->set(all ? 0.0f : 1.0f);
    }

    // the live trace, the last N units on the transport's grid
    const float waveTop = in.y + ctlH + gap;
    const ImVec2 w0(in.x, waveTop), w1(in.z, in.w);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(w0, w1, Theme::ink(Theme::idleAlpha), Theme::px(4.0f));
    const double beats = static_cast<double>(length) * unitBeats();
    double offset = 0.0;
    const int points = std::max(16, static_cast<int>(w1.x - w0.x));
    looper.trace(beats, points, trace, offset);
    const float mid = (w0.y + w1.y) * 0.5f, half = (w1.y - w0.y) * 0.46f;
    for (int p = 0; p < points && p < static_cast<int>(trace.size()); ++p) {
        const float h = std::min(1.0f, trace[static_cast<std::size_t>(p)]) * half;
        const float px = w0.x + (w1.x - w0.x) * static_cast<float>(p) / static_cast<float>(points);
        d->AddLine(ImVec2(px, mid - h), ImVec2(px, mid + h + 1.0f), wave);
    }
    // the grid: the beats as they fell, the units heavier, the right edge now
    const double step = std::max(unitBeats(), 0.25);
    for (double b = -offset; b > -beats - 1e-9; b -= std::min(1.0, step)) {
        const float px = w1.x + (w1.x - w0.x) * static_cast<float>(b / beats);
        if (px < w0.x) break;
        const bool whole = std::fmod(std::fabs(b + offset), unitBeats()) < 1e-6 || unit == 0;
        d->AddLine(ImVec2(px, w0.y), ImVec2(px, w1.y), Theme::ink(whole ? Theme::outlineAlpha : Theme::idleAlpha * 2.0f), whole ? 1.5f : 1.0f);
    }
    char text[160];
    std::snprintf(text, sizeof text, "%s  last %d %s%s", names[static_cast<std::size_t>(src)].c_str(), length, unitNames[unit],
                  looper.running() ? "" : "  (transport stopped: grabs up to now)");
    widgets::textLeft(ImVec2(w0.x + Theme::px(8.0f), w0.y + Theme::px(4.0f)), ImVec2(w1.x, w0.y + Theme::px(20.0f)), text, Theme::px(11.0f),
                      Theme::ink(Theme::labelAlpha));
}

void LooperView::landPending()
{
    Looper& looper = engine.looper();
    if (!looper.pending())
        return;
    if (!looper.rackActive(rack))
        rack = looper.addRack(), loop = -1;   // nowhere to put it: a rack of its own
    if (looper.pending()->tape)   // as LAND AS says: on the tape or as recorded
        looper.pending()->tape->mode.store(static_cast<int>(landCassette ? Looper::Playback::cassette : Looper::Playback::digital));
    const int at = looper.commit(rack);
    if (at >= 0)
        loop = at, selA = selB = 0;
    looper.discard();   // a full rack: dropped rather than left hanging
}

void LooperView::drawRacks(ImVec2 pos, ImVec2 size)
{
    Looper& looper = engine.looper();
    const ImVec4 in = widgets::groupBox(pos, size, "RACKS");
    const float rowH = Theme::px(40.0f), gap = Theme::px(6.0f);
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    if (widgets::button("addrack", "+ RACK", ImVec2(Theme::px(120.0f), rowH)))
        rack = looper.addRack(), loop = -1;
    // SYNC: what PLAY waits for, so a loop comes in on the transport's division
    {
        static const char* const names[] = {"SYNC OFF", "SYNC BEAT", "SYNC BAR", "SYNC 2 BARS", "SYNC 4 BARS"};
        ImGui::SetCursorScreenPos(ImVec2(in.x + Theme::px(130.0f), in.y));
        int q = syncChoice;
        if (widgets::choice("sync", "PLAY  ->  WAITS FOR", q, 5, [](int i) { return std::string(names[i]); }, ImVec2(Theme::px(200.0f), rowH)))
            syncChoice = std::clamp(q, 0, 4);
    }
    float y = in.y + rowH + gap;
    // the folders, looked at again every few seconds: WAVs to load, racks saved
    const double now = ImGui::GetTime();
    if (now - filesListedAt > 3.0) {
        files = loopfiles::audioFiles(loopsFolder());
        savedRacks = loopfiles::savedRacks((std::filesystem::path(loopsFolder()) / "racks").string());
        filesListedAt = now;
    }
    const float pickW = in.z - in.x - Theme::px(130.0f) - gap;
    const auto leaf = [](const std::string& p) { return std::filesystem::path(p).filename().string(); };
    // LOAD FILE: a WAV from <data>/loops, landed in the selected rack like a grab
    filePick = std::clamp(filePick, 0, std::max(0, static_cast<int>(files.size()) - 1));
    ImGui::SetCursorScreenPos(ImVec2(in.x, y));
    if (files.empty()) {
        widgets::textLeft(ImVec2(in.x, y), ImVec2(in.x + pickW, y + rowH), ("no WAVs in " + loopsFolder()).c_str(), Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
    } else {
        widgets::choice("filepick", "LOOPER  ->  LOAD FILE", filePick, static_cast<int>(files.size()),
                        [this, leaf](int i) { return leaf(files[static_cast<std::size_t>(i)]); }, ImVec2(pickW, rowH));
    }
    ImGui::SetCursorScreenPos(ImVec2(in.z - Theme::px(130.0f), y));
    if (widgets::button("loadfile", "LOAD FILE", ImVec2(Theme::px(130.0f), rowH), false, files.empty()) && !files.empty()) {
        std::string error;
        const std::string path = files[static_cast<std::size_t>(filePick)];
        if (Looper::LoopPtr l = loopfiles::loadLoop(path, looper.rate() > 0 ? looper.rate() : 48000, looper.tempo(), error)) {
            const int beats = static_cast<int>(l->beats);
            looper.setPending(l);
            landPending();
            fileMessage = leaf(path) + ": " + std::to_string(beats) + " beats at the tempo, in RACK " + std::to_string(rack + 1) + " - /2 or x2 in the editor if that is off";
        } else {
            fileMessage = leaf(path) + ": " + error;
        }
    }
    y += rowH + gap;
    // LOAD RACK: a saved rack, as a new rack
    rackPick = std::clamp(rackPick, 0, std::max(0, static_cast<int>(savedRacks.size()) - 1));
    if (savedRacks.empty()) {
        widgets::textLeft(ImVec2(in.x, y), ImVec2(in.x + pickW, y + rowH), "no racks saved yet (SAVE on a rack)", Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
    } else {
        ImGui::SetCursorScreenPos(ImVec2(in.x, y));
        widgets::choice("rackpick", "LOOPER  ->  LOAD RACK", rackPick, static_cast<int>(savedRacks.size()),
                        [this, leaf](int i) { return leaf(savedRacks[static_cast<std::size_t>(i)]); }, ImVec2(pickW, rowH));
    }
    ImGui::SetCursorScreenPos(ImVec2(in.z - Theme::px(130.0f), y));
    if (widgets::button("loadrack", "LOAD RACK", ImVec2(Theme::px(130.0f), rowH), false, savedRacks.empty()) && !savedRacks.empty()) {
        std::string error;
        const std::string dir = savedRacks[static_cast<std::size_t>(rackPick)];
        const auto loaded = loopfiles::loadRack(dir, looper.rate() > 0 ? looper.rate() : 48000, error);
        const int r = loaded.empty() ? -1 : looper.addRack();
        if (r >= 0) {
            for (const Looper::LoopPtr& l : loaded) looper.add(r, l);
            rack = r, loop = 0;
            fileMessage = leaf(dir) + ": " + std::to_string(loaded.size()) + " loops in RACK " + std::to_string(r + 1) + (error.empty() ? "" : " (" + error + ")");
        } else {
            fileMessage = leaf(dir) + ": " + (loaded.empty() ? (error.empty() ? std::string("empty") : error) : std::string("no rack free"));
        }
    }
    y += rowH + gap;
    if (!fileMessage.empty()) {
        widgets::textLeft(ImVec2(in.x, y), ImVec2(in.z, y + Theme::px(16.0f)), fileMessage.c_str(), Theme::px(10.5f), Theme::ink(Theme::textAlpha));
        y += Theme::px(16.0f) + gap;
    }
    ImGui::SetCursorScreenPos(ImVec2(in.x, y));
    ImGui::BeginChild("racklist", ImVec2(in.z - in.x, in.w - y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float w = in.z - in.x - Theme::px(14.0f);
    y = o.y;
    ImDrawList* d = ImGui::GetWindowDrawList();
    char text[64];
    for (int r = 0; r < Looper::maxRacks; ++r) {
        if (!looper.rackActive(r))
            continue;
        const auto list = looper.loops(r);
        const float boxH = rowH + gap + static_cast<float>(list.size()) * (rowH + gap) + gap;
        const bool chosenRack = r == rack;
        d->AddRectFilled(ImVec2(o.x, y), ImVec2(o.x + w, y + boxH), Theme::ink(chosenRack ? Theme::idleAlpha * 2.0f : Theme::idleAlpha), Theme::px(6.0f));
        ImGui::PushID(r);
        ImGui::SetCursorScreenPos(ImVec2(o.x + gap, y + gap));
        std::snprintf(text, sizeof text, "RACK %d", r + 1);
        if (widgets::button("rack", text, ImVec2(w - Theme::px(206.0f), rowH - gap), chosenRack))
            rack = r, loop = list.empty() ? -1 : 0;
        // SAVE: the rack's loops, audio and settings, to <data>/loops/racks/rackN-<date time>
        ImGui::SetCursorScreenPos(ImVec2(o.x + w - Theme::px(192.0f), y + gap));
        if (widgets::button("saverack", "SAVE", ImVec2(Theme::px(90.0f), rowH - gap), false, list.empty()) && !list.empty()) {
            const std::time_t t = std::time(nullptr);
            char stamp[32];
            std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&t));
            const std::string dir = (std::filesystem::path(loopsFolder()) / "racks" / ("rack" + std::to_string(r + 1) + "-" + stamp)).string();
            std::string error;
            fileMessage = loopfiles::saveRack(list, dir, looper.rate() > 0 ? looper.rate() : 48000, error)
                              ? "saved RACK " + std::to_string(r + 1) + " as " + std::filesystem::path(dir).filename().string()
                              : "save failed: " + error;
            filesListedAt = -10.0;
        }
        ImGui::SetCursorScreenPos(ImVec2(o.x + w - Theme::px(96.0f), y + gap));
        if (widgets::button("removerack", "REMOVE", ImVec2(Theme::px(90.0f), rowH - gap))) {
            looper.removeRack(r);
            if (rack == r) rack = -1, loop = -1;
            ImGui::PopID();
            break;
        }
        float ly = y + rowH + gap;
        for (int l = 0; l < static_cast<int>(list.size()); ++l) {
            const Looper::Loop& lp = *list[static_cast<std::size_t>(l)];
            ImGui::PushID(l);
            ImGui::SetCursorScreenPos(ImVec2(o.x + gap, ly));
            const bool wait = lp.playing && looper.waiting(r, l);
            if (widgets::button("play", wait ? "WAIT" : lp.playing ? "PAUSE" : "PLAY", ImVec2(Theme::px(80.0f), rowH), lp.playing && !wait))
                looper.setPlaying(r, l, !lp.playing, syncBeats());
            const ImVec2 n0(o.x + gap + Theme::px(86.0f), ly), n1(o.x + w - gap, ly + rowH);
            ImGui::SetCursorScreenPos(n0);
            ImGui::InvisibleButton("pick", ImVec2(n1.x - n0.x, n1.y - n0.y));
            if (ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && widgets::isTap())
                rack = r, loop = l, selA = selB = 0;
            const bool chosen = r == rack && l == loop;
            waveform(lp, n0, n1, chosen ? pendingWave : wave);
            const float vs = lp.tape ? lp.tape->varispeed.load(std::memory_order_relaxed) : 0.0f;
            if (vs != 0.0f) std::snprintf(text, sizeof text, "%s  %.2f b  %+.1f%%", lp.name.c_str(), lp.beats, static_cast<double>(vs) * 100.0);
            else std::snprintf(text, sizeof text, "%s  %.2f b", lp.name.c_str(), lp.beats);
            widgets::textLeft(ImVec2(n0.x + Theme::px(6.0f), n0.y), ImVec2(n1.x, n0.y + Theme::px(16.0f)), text, Theme::px(10.5f),
                              Theme::ink(Theme::textAlpha));
            if (lp.cassette()) {   // on a cassette: its picture at the row's end, the reels turning while it plays
                const float ih = rowH - Theme::px(8.0f), iw = ih * 1.58f;
                cassette(lp, ImVec2(n1.x - iw - Theme::px(4.0f), n0.y + Theme::px(4.0f)), ImVec2(n1.x - Theme::px(4.0f), n1.y - Theme::px(4.0f)));
            }
            ImGui::PopID();
            ly += rowH + gap;
        }
        ImGui::PopID();
        y += boxH + gap;
    }
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(w, std::max(1.0f, y - o.y)));
    ImGui::EndChild();
}

void LooperView::drawEditor(ImVec2 pos, ImVec2 size)
{
    Looper& looper = engine.looper();
    const Looper::LoopPtr cur = selected();
    char title[64];
    if (cur) std::snprintf(title, sizeof title, "EDITOR  -  RACK %d  %s", rack + 1, cur->name.c_str());
    else std::snprintf(title, sizeof title, "EDITOR");
    const ImVec4 in = widgets::groupBox(pos, size, title);
    if (!cur) {
        updatePreview(nullptr);
        widgets::textLeft(ImVec2(in.x, in.y), ImVec2(in.z, in.y + Theme::px(30.0f)), "GRAB a loop (it lands in the selected rack, here), or pick one in a rack to edit it.",
                          Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    const float ctlH = Theme::px(36.0f), gap = Theme::px(6.0f);
    const std::size_t frames = cur->frames();
    const bool region = selB > selA && selB <= frames;

    // the tools
    float x = in.x;
    const auto tool = [&](const char* id, const char* text, float w, bool on = false) {
        ImGui::SetCursorScreenPos(ImVec2(x, in.y));
        const bool hit = widgets::button(id, text, ImVec2(w, ctlH), on);
        x += w + gap;
        return hit;
    };
    if (tool("cut", "CUT", Theme::px(80.0f)) && region)
        edit([&](Looper::Loop& l, Looper::LoopPtr&) {
            std::fill(l.left.begin() + static_cast<long>(selA), l.left.begin() + static_cast<long>(selB), 0.0f);
            std::fill(l.right.begin() + static_cast<long>(selA), l.right.begin() + static_cast<long>(selB), 0.0f);
            return true;
        });
    if (tool("slice", "SLICE", Theme::px(90.0f)) && selA > 0 && selA < frames)
        edit([&](Looper::Loop& l, Looper::LoopPtr& second) {   // split at the region's start
            second = std::make_shared<Looper::Loop>();
            second->left.assign(l.left.begin() + static_cast<long>(selA), l.left.end());
            second->right.assign(l.right.begin() + static_cast<long>(selA), l.right.end());
            // in place: both halves keep their place in the loop's period, so together they
            // play it as it was, and either can be paused on its own
            const double period = l.period > 0.0 ? l.period : l.beats;
            second->beats = l.beats * static_cast<double>(second->frames()) / static_cast<double>(frames);
            second->period = period;
            second->start = l.start + l.beats * static_cast<double>(selA) / static_cast<double>(frames);
            second->playing = l.playing;
            second->name = l.name + "b";
            second->tape->copyFrom(*l.tape);   // on the same tape, at the same speed
            l.left.resize(selA);
            l.right.resize(selA);
            l.period = period;
            l.beats = l.beats * static_cast<double>(selA) / static_cast<double>(frames);
            l.name += "a";
            return true;
        });
    if (tool("trim", "TRIM", Theme::px(80.0f)) && region)
        edit([&](Looper::Loop& l, Looper::LoopPtr&) {
            if (l.period > 0.0) l.start += l.beats * static_cast<double>(selA) / static_cast<double>(frames);   // a slice keeps its place
            l.beats = l.beats * static_cast<double>(selB - selA) / static_cast<double>(frames);
            l.left = std::vector<float>(l.left.begin() + static_cast<long>(selA), l.left.begin() + static_cast<long>(selB));
            l.right = std::vector<float>(l.right.begin() + static_cast<long>(selA), l.right.begin() + static_cast<long>(selB));
            return true;
        });
    if (tool("undo", "UNDO", Theme::px(80.0f)) && undoLoop && looper.rackActive(undoRack)) {
        for (int k = 0; k < undoRemoves; ++k)   // the slices it made after it
            looper.removeLoop(undoRack, undoIndex + 1);
        looper.replaceLoop(undoRack, undoIndex, undoLoop);
        undoLoop.reset();
    }
    if (tool("delete", "DELETE", Theme::px(90.0f))) {
        looper.removeLoop(rack, loop);
        loop = -1;
        return;
    }
    // GAIN over the region (or the whole loop)
    {
        float t = (gainDb + 24.0f) / 36.0f;
        char text[16];
        std::snprintf(text, sizeof text, "%+.1fdB", static_cast<double>(gainDb));
        ImGui::SetCursorScreenPos(ImVec2(x, in.y - Theme::px(4.0f)));
        if (widgets::knob("gain", ImVec2(Theme::px(70.0f), ctlH + Theme::px(40.0f)), &t, "GAIN", text, widgets::KnobStyle::red, true))
            gainDb = std::round((t * 36.0f - 24.0f) * 2.0f) * 0.5f;
        x += Theme::px(74.0f);
        if (tool("applygain", "APPLY", Theme::px(80.0f)))
            edit([&](Looper::Loop& l, Looper::LoopPtr&) {
                const float g = std::pow(10.0f, gainDb / 20.0f);
                const std::size_t a = region ? selA : 0, b = region ? selB : frames;
                for (std::size_t i = a; i < b; ++i) l.left[i] *= g, l.right[i] *= g;
                return true;
            });
    }
    // the effect, on a row of its own: heard live on the loop, APPLY FX puts it in (the region, or the whole loop)
    const float fxY = in.y + ctlH + Theme::px(46.0f);
    {
        x = in.x;
        ImGui::SetCursorScreenPos(ImVec2(x, fxY));
        int t = fxType;
        if (widgets::choice("fxtype", "LOOP  ->  EFFECT (HEARD LIVE)", t, fx::typeCount, [](int i) { return std::string(fx::typeInfo(i).name); },
                            ImVec2(Theme::px(170.0f), ctlH)) && (t == fx::none || regionEffect(t)))
            fxType = t;
        x += Theme::px(170.0f) + gap;
        updatePreview(cur);   // heard on the loop as it plays, before it is applied
        // its knobs share what is left of the row, APPLY FX after them - never past the editor
        const float applyW = Theme::px(110.0f);
        const float room = in.z - x - applyW - gap;
        LoopCell* lc = dynamic_cast<LoopCell*>(preview.get());
        const bool cellReady = lc && lc->ready();
        if (lc) {   // a cell: its own values, as many as it has
            const int n = cellReady ? lc->count() : 0;
            const float kw = n > 0 ? std::clamp(room / static_cast<float>(n), Theme::px(38.0f), Theme::px(86.0f)) : 0.0f;
            if (!cellReady)
                widgets::textLeft(ImVec2(x, fxY), ImVec2(x + room, fxY + ctlH), "starting the cell...", Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
            for (int v = 0; v < n; ++v) {
                float value = lc->value(v);
                const std::string text = lc->text(v);
                ImGui::SetCursorScreenPos(ImVec2(x, fxY - Theme::px(4.0f)));
                ImGui::PushID(600 + v);
                if (widgets::knob("cellv", ImVec2(kw, ctlH + Theme::px(40.0f)), &value, lc->info(v).label, text.c_str(), widgets::KnobStyle::dark, false))
                    lc->setValue(v, value);
                ImGui::PopID();
                x += kw;
            }
            if (n == 0) x += room;
        }
        ImGui::SetCursorScreenPos(ImVec2(x, fxY));
        if (!fxMessage.empty())
            widgets::textLeft(ImVec2(x, fxY + ctlH + Theme::px(2.0f)), ImVec2(in.z, fxY + ctlH + Theme::px(18.0f)), fxMessage.c_str(),
                              Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
        const bool apply = widgets::button("applyfx", "APPLY FX", ImVec2(Theme::px(110.0f), ctlH));
        if (apply && lc && cellReady && looper.rate() > 0) {
            const std::vector<float> values = lc->allValues();   // a fresh cell runs over it, waited for
            const int type = fxType;
            fxMessage.clear();
            bool applied = false;
            edit([&](Looper::Loop& l, Looper::LoopPtr&) {
                const std::size_t a = region ? selA : 0, b = region ? selB : frames;
                applied = LoopCell::render(type, looper.rate(), values, l.left.data() + a, l.right.data() + a, b - a, fxMessage);
                return applied;
            });
            if (applied) fxType = fx::none, updatePreview(selected());   // in the loop now: no longer heard on top of it
        }
    }

    // how it plays: DIGITAL or CASSETTE, PITCH, and the cassette's tape
    const float playTop = fxY + ctlH + Theme::px(46.0f);
    const float playH = cur->cassette() ? Theme::px(104.0f) : Theme::px(78.0f);
    // SEND: the loop to a drone, as it is or as its tape plays it - at the playback row's right end,
    // so the playback controls get the width left of it
    const float sendBlock = Theme::px(126.0f) + Theme::px(118.0f) + Theme::px(130.0f) + 2.0f * gap;
    if (cur->tape)
        drawPlayback(cur, ImVec2(in.x, playTop), std::max(Theme::px(200.0f), in.z - in.x - sendBlock - 2.0f * gap), playH);
    {
        const float sw = Theme::px(126.0f), bw = Theme::px(118.0f), tw = Theme::px(130.0f);
        float sx = in.z - sw - bw - tw - 2.0f * gap;
        const float sy = playTop + Theme::px(16.0f);
        ImGui::SetCursorScreenPos(ImVec2(sx, sy));
        int which = sendDrone;
        if (widgets::choice("senddrone", "SEND  ->  TO DRONE OR SLICER", which, Engine::droneCount + 1,
                            [](int i) { return i == Engine::droneCount ? std::string("SLICER") : "DRONE " + std::to_string(i + 1); },
                            ImVec2(sw, ctlH)))
            sendDrone = which;
        sx += sw + gap;
        ImGui::SetCursorScreenPos(ImVec2(sx, sy));
        if (widgets::button("sendtape", "WITH TAPE", ImVec2(tw, ctlH), sendTape)) sendTape = !sendTape;
        sx += tw + gap;
        ImGui::SetCursorScreenPos(ImVec2(sx, sy));
        if (widgets::button("send", "SEND", ImVec2(bw, ctlH))) sendToDrone(cur);
        if (!sendMessage.empty())
            widgets::textLeft(ImVec2(in.z - sw - bw - tw - 2.0f * gap, sy + ctlH + Theme::px(2.0f)), ImVec2(in.z, sy + ctlH + Theme::px(18.0f)),
                              sendMessage.c_str(), Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
    }
    // the markers: hits or grid, to snap to and slice at
    const float markTop = playTop + playH + gap;
    drawMarkers(cur, ImVec2(in.x, markTop), in.z - in.x);
    // the loop: drag across it to select a region; the playhead where the transport is in it
    const float waveTop = markTop + ctlH + gap;
    const ImVec2 w0(in.x, waveTop), w1(in.z, in.w);
    waveform(*cur, w0, w1, wave);
    ImGui::SetCursorScreenPos(w0);
    ImGui::InvisibleButton("region", ImVec2(w1.x - w0.x, w1.y - w0.y));
    const auto frameAt = [&](float mx) {
        return static_cast<std::size_t>(std::clamp((mx - w0.x) / (w1.x - w0.x), 0.0f, 1.0f) * static_cast<float>(frames));
    };
    // with SNAP on, both ends land on the nearest marker within reach (a sixtieth of the view)
    const std::vector<std::size_t> marks = markers(*cur);
    const std::size_t reach = frames / 60 + 1;
    const auto snapped = [&](std::size_t f) {
        if (snapMode == 0) return f;
        std::vector<std::size_t> ends = marks;
        ends.push_back(0);
        ends.push_back(frames);
        return loopfiles::snap(ends, f, reach);
    };
    if (ImGui::IsItemActivated()) {
        selA = selB = snapped(frameAt(ImGui::GetIO().MousePos.x));
        dragging = true;
    }
    if (ImGui::IsItemActivated()) anchor = selA;
    if (dragging && ImGui::IsItemActive()) {
        const std::size_t f = snapped(frameAt(ImGui::GetIO().MousePos.x));
        selA = std::min(anchor, f);
        selB = std::max(anchor, f);
    }
    if (!ImGui::IsItemActive()) dragging = false;
    ImDrawList* d = ImGui::GetWindowDrawList();
    // the markers: the hits orange, with a flag at the top; the grid lighter
    for (std::size_t m : marks) {
        const float mx = w0.x + (w1.x - w0.x) * static_cast<float>(m) / static_cast<float>(frames);
        const ImU32 c = snapMode <= 1 ? IM_COL32(236, 120, 40, 200) : Theme::ink(Theme::outlineAlpha);
        d->AddLine(ImVec2(mx, w0.y), ImVec2(mx, w1.y), c, snapMode <= 1 ? 1.5f : 1.0f);
        if (snapMode <= 1)
            d->AddTriangleFilled(ImVec2(mx, w0.y), ImVec2(mx + Theme::px(7.0f), w0.y), ImVec2(mx, w0.y + Theme::px(9.0f)), c);
    }
    if (selB > selA) {
        const float a = w0.x + (w1.x - w0.x) * static_cast<float>(selA) / static_cast<float>(frames);
        const float b = w0.x + (w1.x - w0.x) * static_cast<float>(selB) / static_cast<float>(frames);
        d->AddRectFilled(ImVec2(a, w0.y), ImVec2(b, w1.y), IM_COL32(236, 150, 60, 70));
        d->AddLine(ImVec2(a, w0.y), ImVec2(a, w1.y), pendingWave, 2.0f);
        d->AddLine(ImVec2(b, w0.y), ImVec2(b, w1.y), pendingWave, 2.0f);
    }
    const double curPeriod = cur->period > 0.0 ? cur->period : cur->beats;
    const double curLocal = std::fmod(std::fmod(looper.beatNow(), curPeriod) - cur->start + curPeriod, curPeriod);
    if (cur->playing && looper.running() && cur->beats > 0.0 && curLocal < cur->beats) {
        const float ph = static_cast<float>(curLocal / cur->beats);
        const float px = w0.x + (w1.x - w0.x) * ph;
        d->AddLine(ImVec2(px, w0.y), ImVec2(px, w1.y), Theme::ink(Theme::textAlpha), 2.0f);
    }
    char text[160];
    std::snprintf(text, sizeof text, "%.2f beats, %.2f s%s", cur->beats, static_cast<double>(frames) / (looper.rate() > 0 ? looper.rate() : 48000u),
                  selB > selA ? "  -  region selected: CUT / TRIM / GAIN / FX act on it, SLICE splits at its start" : "  -  drag to select a region");
    widgets::textLeft(ImVec2(w0.x + Theme::px(8.0f), w0.y + Theme::px(4.0f)), ImVec2(w1.x, w0.y + Theme::px(20.0f)), text, Theme::px(11.0f),
                      Theme::ink(Theme::labelAlpha));
}

void LooperView::demo()
{
    Looper& looper = engine.looper();
    const unsigned int rate = looper.rate() > 0 ? looper.rate() : 48000;
    auto l = std::make_shared<Looper::Loop>();
    const std::size_t n = static_cast<std::size_t>(rate) * 2;   // four beats at 120
    l->left.resize(n);
    l->right.resize(n);
    for (std::size_t i = 0; i < n; ++i) {   // a decaying blip on every eighth, louder on the beat
        const std::size_t within = i % (rate / 4);
        const float env = std::exp(-static_cast<float>(within) / (0.03f * static_cast<float>(rate))) * (i % (rate / 2) < rate / 4 ? 0.9f : 0.5f);
        l->left[i] = l->right[i] = env * std::sin(static_cast<float>(i) * 0.06f);
    }
    l->beats = 4.0;
    l->computePeaks();
    looper.setPending(l);
    rack = looper.addRack();
    loop = looper.commit(rack);
    looper.setPlaying(rack, loop, true);
    selA = n / 4;
    selB = n / 2;
    // TWONK_LOOP_CASSETTE: the demo loop on a cassette, grabs landing as one
    if (std::getenv("TWONK_LOOP_CASSETTE")) {
        l->tape->mode.store(static_cast<int>(Looper::Playback::cassette));
        l->tape->varispeed.store(-0.03f);
        landCassette = true;
        selA = selB = 0;
    }
    // TWONK_SLICER_DEMO: the demo loop sent to the SLICER, cut at its hits, its tab shown
    if (std::getenv("TWONK_SLICER_DEMO")) {
        engine.slicer().load(*l, rate);
        engine.slicer().chopTransients(0.5f);
        engine.slicer().set(2, cell::sfPitch, 7.0f);   // a slice with a lock of its own
        slicerView.select(2);
        page = 1;
    }
}
