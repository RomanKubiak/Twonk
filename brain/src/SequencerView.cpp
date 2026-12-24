#include "Widgets/Touch.hpp"
#include "SequencerView.hpp"

#include "Parameters.hpp"
#include "SamplePacks.hpp"
#include "StepGrid.hpp"
#include "Theme.hpp"
#include "TrackParams.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <utility>

using namespace trackparams;

namespace {

constexpr float rowGap = 2.0f;
constexpr float longPressSeconds = 0.45f;  // hold a step this long (without moving) for its menu
constexpr float dragSlop = 14.0f;          // design px a touch may move and still be a tap/hold
constexpr float petalTravel = 220.0f;      // design px of vertical drag across a petal's full range

/// @brief The step menu's six petals, clockwise from the upper left.
enum Petal { petalLevel, petalPitch, petalCutoff, petalReso, petalDecay, petalRatchet, petalCount };
constexpr const char* petalLabels[petalCount] = {"VEL", "PITCH", "CUT", "RESO", "DECAY", "STUTTER"};
/// Petal directions around the middle (degrees, screen y down): pointy-top neighbours.
constexpr float petalAngles[petalCount] = {240.0f, 300.0f, 0.0f, 60.0f, 120.0f, 180.0f};

/// @brief A petal's value range (the dragged quantity).
struct PetalRange { float min, max, def; bool integer; bool bipolar; };
constexpr PetalRange petalRanges[petalCount] = {
    {0.0f, 1.0f, 1.0f, false, false},     // level
    {-12.0f, 12.0f, 0.0f, true, true},    // pitch, semitones
    {-1.0f, 1.0f, 0.0f, false, true},     // cutoff offset
    {-1.0f, 1.0f, 0.0f, false, true},     // resonance offset
    {-1.0f, 1.0f, 0.0f, false, true},     // decay offset
    {1.0f, static_cast<float>(Track::maxRatchet), 1.0f, true, false},  // ratchet sub-hits
};

float petalGet(const Track::Step& s, int petal)
{
    switch (petal) {
    case petalLevel: return s.level;
    case petalPitch: return static_cast<float>(s.pitch);
    case petalCutoff: return s.cutoff;
    case petalReso: return s.reso;
    case petalDecay: return s.decay;
    default: return static_cast<float>(s.ratchet);
    }
}

void petalSet(Track::Step& s, int petal, float value)
{
    const PetalRange& r = petalRanges[petal];
    value = std::clamp(value, r.min, r.max);
    const int whole = static_cast<int>(std::lround(value));
    switch (petal) {
    case petalLevel: s.level = value; break;
    case petalPitch: s.pitch = whole; break;
    case petalCutoff: s.cutoff = value; break;
    case petalReso: s.reso = value; break;
    case petalDecay: s.decay = value; break;
    default: s.ratchet = whole; break;
    }
}

void petalText(const Track::Step& s, int petal, char* out, std::size_t size)
{
    const float v = petalGet(s, petal);
    switch (petal) {
    case petalLevel: std::snprintf(out, size, "%d%%", static_cast<int>(std::lround(v * 100.0f))); break;
    case petalPitch: std::snprintf(out, size, s.pitch == 0 ? "0" : "%+d", s.pitch); break;
    case petalRatchet: std::snprintf(out, size, s.ratchet == 1 ? "1" : "x%d", s.ratchet); break;
    default: {
        const int percent = static_cast<int>(std::lround(v * 100.0f));
        std::snprintf(out, size, percent == 0 ? "0" : "%+d%%", percent);
        break;
    }
    }
}

}

SequencerView::SequencerView(Sequencer& sequencer, Parameters& params, Sequencer::Kind kind)
    : sequencer(sequencer)
    , params(params)
    , kind(kind)
{
}

SequencerView::SequencerView(Sequencer& sequencer, Parameters& params)
    : sequencer(sequencer)
    , params(params)
    , kind(Sequencer::Kind::sampler)
    , allKinds(true)
{
}

void SequencerView::setExpanded(int trackIndex, bool expand, bool /*animate*/)
{
    editingTrack = expand ? trackIndex : -1;
    pickerOpen = false;
}

void SequencerView::openStepMenu(int trackIndex, int step)
{
    menuTrack = trackIndex;
    menuStep = std::clamp(step, 0, Track::maxSteps - 1);
    menuPress = -1;
    menuAnchorPending = true;
}

void SequencerView::draw(ImVec2 pos, ImVec2 size)
{
    std::vector<Track>& tracks = sequencer.tracks();
    const bool editing = ownsTrack(editingTrack);
    cells.clear();
    if (!ownsTrack(menuTrack))
        menuTrack = -1;
    if (!ownsTrack(removeAsk))
        removeAsk = -1;

    if (editing) {
        // Full-screen edit: the edited track pinned to the top, its properties filling the rest.
        // Snapshot the index: drawTrackRow's header can set editingTrack to -1 (tap to close) mid
        // frame, and the rest of this frame must keep using the valid index (the close takes effect
        // next frame) - otherwise drawProperties(-1) indexes the parameter list out of bounds.
        const int idx = editingTrack;
        ImVec2 rowPos(pos.x, pos.y + Theme::px(rowGap));
        const float rowH = drawTrackRow(tracks[static_cast<std::size_t>(idx)], idx, rowPos, size.x, true);
        updateGesture();
        const ImVec2 propPos(pos.x, rowPos.y + rowH);
        const ImVec2 propSize(size.x, pos.y + size.y - propPos.y);
        if (!pickerOpen) groovePicker = false;
        drawProperties(idx, propPos, propSize);
        if (pickerOpen)
            drawPicker(idx, pos, size);
        if (menuTrack >= 0)
            drawStepMenu(pos, size);
        if (removeAsk >= 0)
            drawRemoveAsk(pos, size);
        return;
    }

    // List: every track's row, scrolling if they overflow.
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("tracks", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const float width = size.x;
    ImVec2 rowPos = ImGui::GetCursorScreenPos();
    rowPos.y += Theme::px(rowGap);
    // a copy: a row may remove its track
    const std::vector<int> lane = listedTracks();
    for (int i : lane)
        rowPos.y += drawTrackRow(tracks[static_cast<std::size_t>(i)], i, rowPos, width, false);

    // the empty space under the last track adds one, while there are any left to add
    if (roomToAdd()) {
        const float addH = StepGrid::rowHeight(width);
        ImGui::SetCursorScreenPos(ImVec2(StepGrid::headerX(rowPos.x), rowPos.y));
        if (widgets::button("addtrack", "+   ADD TRACK", ImVec2(width - 2.0f * StepGrid::margin(), addH)))
            addTrackTapped();
        rowPos.y += addH + Theme::px(rowGap);
    }
    ImGui::SetCursorScreenPos(rowPos);
    ImGui::Dummy(ImVec2(width, Theme::px(rowGap)));
    updateGesture();

    // touch: dragging the list scrolls it (taps were suppressed by widgets::isTap) - unless the
    // drag started on a step and went sideways, which paints steps instead
    const bool stepGesture = gesture == Gesture::pending || gesture == Gesture::paint || gesture == Gesture::consumed;
    if (!stepGesture && menuTrack < 0 &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
        ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);

    ImGui::EndChild();
    if (menuTrack >= 0)
        drawStepMenu(pos, size);
    if (removeAsk >= 0)
        drawRemoveAsk(pos, size);
    if (addAsk)
        drawAddAsk(pos, size);
}

std::vector<int> SequencerView::listedTracks() const
{
    return allKinds ? sequencer.order() : sequencer.lane(kind);
}

bool SequencerView::roomToAdd() const
{
    if (!allKinds)
        return static_cast<int>(sequencer.lane(kind).size()) < Sequencer::capacityOf(kind);
    for (int k = 0; k < Sequencer::kindCount; ++k) {
        const Sequencer::Kind each = static_cast<Sequencer::Kind>(k);
        if (static_cast<int>(sequencer.lane(each).size()) < Sequencer::capacityOf(each))
            return true;
    }
    return false;
}

void SequencerView::addTrackTapped()
{
    if (allKinds)
        addAsk = true;   // which kind: asked over the view
    else
        sequencer.addTrack(kind);
}

void SequencerView::drawAddAsk(ImVec2 pos, ImVec2 size)
{
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("addask", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImU32 veil = (Theme::background() & ~IM_COL32_A_MASK) | (static_cast<ImU32>(210) << IM_COL32_A_SHIFT);
    drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), veil);

    const float pad = Theme::px(14.0f);
    const float buttonH = Theme::px(64.0f);
    const ImVec2 panelSize(std::min(size.x - 2.0f * pad, Theme::px(560.0f)), Theme::px(150.0f));
    const ImVec2 p0(pos.x + (size.x - panelSize.x) * 0.5f, pos.y + (size.y - panelSize.y) * 0.5f);
    const ImVec2 p1(p0.x + panelSize.x, p0.y + panelSize.y);

    // a tap outside the panel adds nothing
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();
    if (ImGui::InvisibleButton("addoutside", size) && widgets::isTap()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        if (m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y)
            addAsk = false;
    }
    drawList->AddRectFilled(p0, p1, Theme::background(), Theme::px(9.0f));
    drawList->AddRect(p0, p1, Theme::ink(Theme::outlineAlpha), Theme::px(9.0f), Theme::px(2.0f));
    widgets::textCentered(ImVec2(p0.x, p0.y + pad), ImVec2(p1.x, p0.y + pad + Theme::px(24.0f)), "ADD A TRACK", Theme::px(18.0f),
                          Theme::ink(Theme::textAlpha));

    struct Choice { const char* label; Sequencer::Kind kind; };
    constexpr Choice choices[] = {{"SAMPLER", Sequencer::Kind::sampler}, {"DRUMSYNTH", Sequencer::Kind::drumSynth},
                                  {"MIDI", Sequencer::Kind::midi}};
    const float buttonW = (panelSize.x - 4.0f * pad) / 3.0f;
    const float by = p1.y - pad - buttonH;
    for (int c = 0; c < 3; ++c) {
        const bool full = static_cast<int>(sequencer.lane(choices[c].kind).size()) >= Sequencer::capacityOf(choices[c].kind);
        ImGui::SetCursorScreenPos(ImVec2(p0.x + pad + static_cast<float>(c) * (buttonW + pad), by));
        ImGui::PushID(c);
        ImGui::BeginDisabled(full);
        if (widgets::button("addkind", full ? "FULL" : choices[c].label, ImVec2(buttonW, buttonH))) {
            sequencer.addTrack(choices[c].kind);
            addAsk = false;
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void SequencerView::drawRemoveAsk(ImVec2 pos, ImVec2 size)
{
    const TrackPalette& palette = trackPalette(removeAsk);
    const Theme::AccentScope accent(palette.accent);
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("removeask", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImU32 veil = (Theme::background() & ~IM_COL32_A_MASK) | (static_cast<ImU32>(210) << IM_COL32_A_SHIFT);
    drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), veil);

    const ImVec2 panelSize(Theme::px(420.0f), Theme::px(150.0f));
    const ImVec2 p0(pos.x + (size.x - panelSize.x) * 0.5f, pos.y + (size.y - panelSize.y) * 0.5f);
    const ImVec2 p1(p0.x + panelSize.x, p0.y + panelSize.y);

    // a tap outside the panel keeps the track
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();
    if (ImGui::InvisibleButton("removeoutside", size) && widgets::isTap()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        if (m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y)
            removeAsk = -1;
    }
    drawList->AddRectFilled(p0, p1, Theme::background(), Theme::px(9.0f));
    drawList->AddRect(p0, p1, Theme::ink(Theme::outlineAlpha), Theme::px(9.0f), Theme::px(2.0f));

    const TrackNames names = trackNames(removeAsk >= 0 ? removeAsk : 0);
    const std::string question = "REMOVE " + names.title + (names.subtitle.empty() ? "" : " " + names.subtitle) + "?";
    const float pad = Theme::px(14.0f);
    widgets::textCentered(ImVec2(p0.x, p0.y + pad), ImVec2(p1.x, p0.y + pad + Theme::px(24.0f)), question.c_str(), Theme::px(18.0f),
                          Theme::ink(Theme::textAlpha));
    widgets::textCentered(ImVec2(p0.x, p0.y + pad + Theme::px(26.0f)), ImVec2(p1.x, p0.y + pad + Theme::px(44.0f)),
                          "ITS STEPS, SOUND AND MIXER SETTINGS ARE CLEARED", Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    const float buttonH = Theme::px(44.0f);
    const float buttonW = (panelSize.x - 3.0f * pad) * 0.5f;
    const float by = p1.y - pad - buttonH;
    ImGui::SetCursorScreenPos(ImVec2(p0.x + pad, by));
    if (widgets::button("removecancel", "KEEP", ImVec2(buttonW, buttonH)))
        removeAsk = -1;
    ImGui::SetCursorScreenPos(ImVec2(p0.x + 2.0f * pad + buttonW, by));
    if (widgets::button("removeyes", "REMOVE", ImVec2(buttonW, buttonH), true) && removeAsk >= 0) {
        const int track = removeAsk;
        removeAsk = -1;
        if (editingTrack == track)
            editingTrack = -1;
        if (menuTrack == track)
            menuTrack = -1;
        pickerOpen = false;
        sequencer.removeTrack(track);
    }
    ImGui::EndChild();
}

float SequencerView::drawTrackRow(Track& track, int index, ImVec2 pos, float width, bool editing)
{
    ImGui::PushID(index);

    // The row carries the colours of the device the track's sound comes from.
    const float rowH = StepGrid::rowHeight(width);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(StepGrid::headerX(pos.x), pos.y),
                                              ImVec2(pos.x + width - StepGrid::margin(), pos.y + rowH),
                                              trackPalette(index).backdrop, Theme::px(6.0f));

    drawHeader(track, index, pos, width, editing);
    drawSteps(track, index, pos, width);
    ImGui::PopID();
    return rowH + Theme::px(rowGap);
}

void SequencerView::drawHeader(Track& track, int index, ImVec2 pos, float width, bool editing)
{
    const TrackNames names = trackNames(index);
    const TrackPalette& palette = trackPalette(index);
    widgets::HeaderLook look;
    look.title = names.title.c_str();
    look.subtitle = names.subtitle.c_str();
    look.open = editing;
    look.flagged = track.isMuted();
    look.fill = palette.header;
    look.text = palette.headerText;
    ImGui::SetCursorScreenPos(ImVec2(StepGrid::headerX(pos.x), pos.y));
    const bool tapped = widgets::hexOptions("options", ImVec2(StepGrid::cellWidth(width), StepGrid::rowHeight(width)), look);
    // holding it asks whether to remove the track
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsItemActive() && !headerHeld && widgets::isTap() && io.MouseDownDuration[ImGuiMouseButton_Left] >= longPressSeconds) {
        headerHeld = true;
        removeAsk = index;
    }
    const bool longPressed = headerHeld;
    if (ImGui::IsItemDeactivated())
        headerHeld = false;
    if (tapped && !longPressed) {
        editingTrack = editing ? -1 : index;  // tapping the hexagon enters or leaves edit mode
        pickerOpen = false;
    }
}

void SequencerView::drawSteps(Track& track, int trackIndex, ImVec2 pos, float width)
{
    const float cellWidth = StepGrid::cellWidth(width);
    const ImVec2 cellSize(cellWidth, StepGrid::rowHeight(width));
    const int firstStep = sequencer.page() * Sequencer::stepsPerPage;
    const TrackPalette& palette = trackPalette(trackIndex);
    const widgets::StepColors colors{palette.off, palette.offAlt, palette.on, palette.playhead, palette.mark};

    stepSpacing = StepGrid::stepX(pos.x, width, 1) - StepGrid::stepX(pos.x, width, 0);
    for (int column = 0; column < Sequencer::stepsPerPage; ++column) {
        const int step = firstStep + column;
        // a nudged step is drawn where it sounds: moved by its fraction of a step
        const Track::Step& placed = track.stepAt(std::min(step, Track::maxSteps - 1));
        const bool moving = gesture == Gesture::nudge && pressTrack == trackIndex && pressStep == step;
        const float x = StepGrid::stepX(pos.x, width, column) + (step < track.length() ? placed.nudge * stepSpacing : 0.0f);
        if (step >= track.length()) {
            // beyond the track length: a faint marker, not editable
            widgets::hexMarker(ImVec2(x + cellWidth * 0.5f, pos.y + cellSize.y * 0.5f), cellWidth * 0.18f,
                               palette.offAlt);
            continue;
        }
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
        ImGui::PushID(step);
        const Track::Step& data = track.stepAt(step);
        widgets::StepLook look;
        look.colors = colors;
        look.on = data.on;
        look.playhead = track.position() == step;
        look.grouped = (column / Sequencer::stepsPerBeat) % 2 == 0;
        look.selected = menuTrack == trackIndex && menuStep == step;
        look.tweaked = data.level != 1.0f || data.pitch != 0 || data.cutoff != 0.0f || data.reso != 0.0f ||
                       data.decay != 0.0f || data.inputMod != 0;
        look.level = track.playingNow(step).level;   // as it will play, its GROOVE on it
        look.pieces = data.ratchet;
        widgets::hexStep("step", cellSize, look);  // taps are handled by updateGesture()
        if (moving || data.nudge != 0.0f) {
            // moved in time: a ring round it (bright while it moves), and while it moves how far
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 c(x + cellWidth * 0.5f, pos.y + cellSize.y * 0.5f);
            const float r = widgets::hexRadius(cellSize);
            dl->AddCircle(c, r * (moving ? 1.08f : 0.98f), moving ? Theme::accent(1.0f) : Theme::accent(0.45f), 24,
                          Theme::px(moving ? 4.0f : 2.0f));
            if (moving) {
                dl->AddCircleFilled(c, r * 1.25f, Theme::accent(0.18f), 24);
                char t[16];
                if (data.nudge == 0.0f) std::snprintf(t, sizeof t, "ON GRID");
                else std::snprintf(t, sizeof t, "%+d%%", static_cast<int>(std::lround(data.nudge * 100.0f)));
                widgets::textCentered(ImVec2(c.x - r * 2.0f, pos.y - Theme::px(20.0f)), ImVec2(c.x + r * 2.0f, pos.y), t, Theme::px(14.0f),
                                      Theme::ink(Theme::textAlpha));
            }
        }
        if (ImGui::IsItemActivated() && menuTrack < 0) {
            gesture = Gesture::pending;
            pressTrack = trackIndex;
            pressStep = step;
            pressPos = ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left];
        }
        cells.push_back({trackIndex, step, ImVec2(x + cellWidth * 0.5f, pos.y + cellSize.y * 0.5f),
                         widgets::hexRadius(cellSize)});
        ImGui::PopID();
    }
}

const StepCell* SequencerView::cellAt(ImVec2 point) const
{
    const StepCell* best = nullptr;
    float bestDistance = 0.0f;
    for (const StepCell& cell : cells) {
        const float dx = point.x - cell.center.x;
        const float dy = point.y - cell.center.y;
        const float d = dx * dx + dy * dy;
        if (d <= cell.radius * cell.radius && (!best || d < bestDistance)) {
            best = &cell;
            bestDistance = d;
        }
    }
    return best;
}

void SequencerView::updateGesture()
{
    const ImGuiIO& io = ImGui::GetIO();
    std::vector<Track>& tracks = sequencer.tracks();
    auto validPress = [&] { return pressTrack >= 0 && pressTrack < static_cast<int>(tracks.size()); };

    switch (gesture) {
    case Gesture::none:
        return;
    case Gesture::pending: {
        if (!validPress()) {
            gesture = Gesture::none;
            return;
        }
        Track& track = tracks[static_cast<std::size_t>(pressTrack)];
        if (!io.MouseDown[ImGuiMouseButton_Left]) {  // released without moving: a tap
            track.toggleStep(pressStep);
            gesture = Gesture::none;
            return;
        }
        const float dx = io.MousePos.x - pressPos.x;
        const float dy = io.MousePos.y - pressPos.y;
        const float slop = Theme::px(dragSlop);
        if (dx * dx + dy * dy > slop * slop) {
            if (std::fabs(dx) >= std::fabs(dy)) {
                // sideways: paint the opposite of the first step's state, starting with it
                paintOn = !track.step(pressStep);
                track.setStep(pressStep, paintOn);
                gesture = Gesture::paint;
            } else {
                gesture = Gesture::scroll;
            }
        } else if (io.MouseDownDuration[ImGuiMouseButton_Left] >= longPressSeconds && [&] {
                       // a second finger held on (or right beside) the same step: move it in time
                       for (const StepCell& cell : cells)
                           if (cell.track == pressTrack && cell.step == pressStep)
                               for (const widgets::touch::Finger* f : widgets::touch::down()) {
                                   const float fx = f->pos.x - cell.center.x, fy = f->pos.y - cell.center.y;
                                   if (fx * fx + fy * fy <= cell.radius * cell.radius * 6.0f) return true;
                               }
                       return false;
                   }()) {
            nudgeStart = track.stepAt(pressStep).nudge;
            gesture = Gesture::nudge;
        } else if (io.MouseDownDuration[ImGuiMouseButton_Left] >= longPressSeconds) {
            for (const StepCell& cell : cells)
                if (cell.track == pressTrack && cell.step == pressStep)
                    menuAnchor = cell.center;
            menuTrack = pressTrack;
            menuStep = pressStep;
            menuPress = -1;
            gesture = Gesture::consumed;
        }
        return;
    }
    case Gesture::paint:
        if (!io.MouseDown[ImGuiMouseButton_Left]) {
            gesture = Gesture::none;
            return;
        }
        if (const StepCell* cell = cellAt(io.MousePos))
            tracks[static_cast<std::size_t>(cell->track)].setStep(cell->step, paintOn);
        return;
    case Gesture::nudge: {
        if (!io.MouseDown[ImGuiMouseButton_Left] || !validPress()) {
            gesture = Gesture::none;
            return;
        }
        // sideways, up to half a step either way; close to the step's own place it snaps there
        Track& track = tracks[static_cast<std::size_t>(pressTrack)];
        float n = nudgeStart + (io.MousePos.x - pressPos.x) / std::max(1.0f, stepSpacing);
        n = std::clamp(n, -0.5f, 0.5f);
        if (std::fabs(n) < 0.06f) n = 0.0f;
        track.stepAt(pressStep).nudge = n;
        return;
    }
    case Gesture::scroll:
    case Gesture::consumed:
        if (!io.MouseDown[ImGuiMouseButton_Left])
            gesture = Gesture::none;
        return;
    }
}

void SequencerView::drawStepMenu(ImVec2 pos, ImVec2 size)
{
    std::vector<Track>& tracks = sequencer.tracks();
    if (!ownsTrack(menuTrack) || menuStep < 0 || menuStep >= Track::maxSteps) {
        menuTrack = -1;
        return;
    }
    Track& track = tracks[static_cast<std::size_t>(menuTrack)];
    Track::Step& data = track.stepAt(menuStep);
    if (menuAnchorPending) {  // opened programmatically: centre on the step's cell, else the view
        menuAnchor = ImVec2(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
        for (const StepCell& cell : cells)
            if (cell.track == menuTrack && cell.step == menuStep)
                menuAnchor = cell.center;
        menuAnchorPending = false;
    }
    const TrackPalette& palette = trackPalette(menuTrack);
    const Theme::AccentScope accent(palette.accent);

    // Own child window, submitted last, so it sits over the track list / properties children.
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("stepmenu", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImU32 veil = (Theme::background() & ~IM_COL32_A_MASK) | (static_cast<ImU32>(200) << IM_COL32_A_SHIFT);
    drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), veil);

    // Flower geometry: pointy-top hexagons, the petals touching the middle one. Centred on the step
    // that was pressed, pushed inwards so the whole flower stays on screen.
    const float radius = std::min(Theme::px(54.0f), size.y / 5.4f);
    const float spacing = radius * 1.7320508f;
    const float pad = Theme::px(6.0f);
    const float halfW = spacing * 1.5f;
    const float halfH = spacing * 0.8660254f + radius;
    // the input modulation row runs along the bottom; the flower stays above it
    const bool modRow = Sequencer::kindOf(menuTrack) != Sequencer::Kind::machine;   // a machine's sounds do not go through it
    const float modH = modRow ? Theme::px(32.0f) : 0.0f;
    const float modY = pos.y + size.y - pad - modH;
    const ImVec2 center(std::clamp(menuAnchor.x, pos.x + halfW + pad, pos.x + size.x - halfW - pad),
                        std::max(pos.y + halfH + pad, std::min(menuAnchor.y, modY - pad - halfH)));
    ImVec2 centers[petalCount + 1];
    for (int i = 0; i < petalCount; ++i) {
        const float a = petalAngles[i] * 3.14159265f / 180.0f;
        centers[i] = ImVec2(center.x + spacing * std::cos(a), center.y + spacing * std::sin(a));
    }
    centers[petalCount] = center;

    // One catcher over the whole view: the nearest hexagon centre decides what a touch hits (the
    // hexagons tile, so nearest-centre is exact inside the flower).
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();  // the modulation buttons, submitted later, take their own touches
    ImGui::InvisibleButton("stepmenucatch", size);
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsItemActivated()) {
        menuPress = -2;
        float best = radius * radius;
        for (int i = 0; i <= petalCount; ++i) {
            const float dx = io.MousePos.x - centers[i].x;
            const float dy = io.MousePos.y - centers[i].y;
            if (dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                menuPress = i;
            }
        }
        menuMoved = false;
        if (menuPress >= 0 && menuPress < petalCount)
            menuValue = petalGet(data, menuPress);
    }
    if (ImGui::IsItemActive() && menuPress >= 0 && menuPress < petalCount) {
        const float slop = Theme::px(dragSlop);
        if (io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] > slop * slop)
            menuMoved = true;
        if (menuMoved) {  // value follows the finger's height relative to where it went down
            const PetalRange& r = petalRanges[menuPress];
            const float dy = io.MousePos.y - io.MouseClickedPos[ImGuiMouseButton_Left].y;
            petalSet(data, menuPress, menuValue - dy * (r.max - r.min) / Theme::px(petalTravel));
        }
    }
    if (ImGui::IsItemDeactivated()) {
        if (!menuMoved) {
            if (menuPress == -2) {
                menuTrack = -1;  // tap outside: close
            } else if (menuPress == petalCount) {
                data.on = !data.on;  // tap the middle: toggle the step
            } else if (menuPress >= 0) {
                petalSet(data, menuPress, petalRanges[menuPress].def);  // tap a petal: reset it
            }
        }
        menuPress = -1;
    }
    track.clampStep(menuStep);

    // the step itself, large, in the middle
    widgets::StepLook look;
    look.colors = {palette.off, palette.offAlt, palette.on, palette.playhead, palette.mark};
    look.on = data.on;
    look.selected = true;
    look.level = data.level;
    look.pieces = data.ratchet;
    look.playhead = track.position() == menuStep;
    widgets::drawStep(center, radius * 0.95f, look, menuPress == petalCount);
    char text[32];
    std::snprintf(text, sizeof text, "STEP %d", menuStep + 1);
    widgets::textCentered(ImVec2(center.x - radius, center.y + radius * 0.42f), ImVec2(center.x + radius, center.y + radius * 0.8f),
                          text, Theme::px(11.0f), Theme::contrastOn(data.on && data.ratchet == 1 ? palette.on : palette.off));

    for (int i = 0; i < petalCount; ++i) {
        const PetalRange& r = petalRanges[i];
        const float v = petalGet(data, i);
        char value[16];
        petalText(data, i, value, sizeof value);
        widgets::PetalLook petal;
        petal.label = petalLabels[i];
        petal.valueText = value;
        petal.bipolar = r.bipolar;
        petal.value = r.bipolar ? v / r.max : (v - r.min) / (r.max - r.min);
        petal.active = menuPress == i && menuMoved;
        petal.changed = v != r.def;
        widgets::hexPetal(centers[i], radius, petal);
    }

    // hint over the flower when there is room, else under the modulation row's label
    const char* hint = "DRAG A PETAL UP/DOWN  -  TAP IT TO RESET  -  TAP OUTSIDE TO CLOSE";
    const float hintY = center.y - halfH - Theme::px(18.0f) >= pos.y ? center.y - halfH - Theme::px(18.0f) : pos.y + Theme::px(2.0f);
    widgets::textCentered(ImVec2(pos.x, hintY), ImVec2(pos.x + size.x, hintY + Theme::px(16.0f)), hint,
                          Theme::px(11.0f), Theme::ink(Theme::labelAlpha));

    // input modulation of the step's sound (ring or amplitude, by the input's left or right channel)
    if (modRow) {
        const float gap = Theme::px(5.0f);
        const float labelW = Theme::px(52.0f);
        const float depthW = Theme::px(150.0f);
        const float x0 = pos.x + pad;
        const float buttonsW = size.x - 2.0f * pad - labelW - depthW - gap * 2.0f;
        const float buttonW = (buttonsW - static_cast<float>(Track::inputModCount - 1) * gap) / static_cast<float>(Track::inputModCount);
        widgets::textLeft(ImVec2(x0, modY), ImVec2(x0 + labelW, modY + modH), "INPUT", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        for (int m = 0; m < Track::inputModCount; ++m) {
            ImGui::SetCursorScreenPos(ImVec2(x0 + labelW + static_cast<float>(m) * (buttonW + gap), modY));
            ImGui::PushID(m);
            if (widgets::button("inmod", Track::modNames[m], ImVec2(buttonW, modH), data.inputMod == m))
                data.inputMod = m;
            ImGui::PopID();
        }
        const float dx = x0 + labelW + buttonsW + gap * 2.0f;
        ImGui::SetCursorScreenPos(ImVec2(dx, modY));
        float depth = data.inputModDepth;
        if (widgets::slider("indepth", ImVec2(depthW, modH), &depth))
            data.inputModDepth = depth;
        char depthText[24];
        std::snprintf(depthText, sizeof depthText, "DEPTH %d%%", static_cast<int>(std::lround(data.inputModDepth * 100.0f)));
        widgets::textCentered(ImVec2(dx, modY), ImVec2(dx + depthW, modY + modH), depthText, Theme::px(11.0f), Theme::ink(Theme::textAlpha));
        track.clampStep(menuStep);
    }

    ImGui::EndChild();
}

float SequencerView::drawCommonRows(int index, float tx, float ty, float tw)
{
    const float rowH = Theme::px(34.0f);
    const float gap = Theme::px(8.0f);
    const float labelW = Theme::px(84.0f);
    const float font = ImGui::GetFontSize();
    const ImU32 labelColor = Theme::ink(Theme::labelAlpha);
    auto P = [&](int which) -> Parameter& { return params.at(trackParamIndex(index, which)); };

    // LENGTH + MUTE + OUT on one row.
    Parameter& length = P(pLength);
    Parameter& mute = P(pMute);
    Parameter& output = P(pOutput);
    widgets::textLeft(ImVec2(tx, ty), ImVec2(tx + Theme::px(40.0f), ty + rowH), "LEN", font, labelColor);
    ImGui::SetCursorScreenPos(ImVec2(tx + Theme::px(42.0f), ty));
    int steps = length.intValue();
    if (widgets::choiceRange("length", "LENGTH", steps, static_cast<int>(length.min()),
                             static_cast<int>(length.max()), "%d", ImVec2(Theme::px(104.0f), rowH)))
        length.set(static_cast<float>(steps));
    const float mx = tx + Theme::px(42.0f + 104.0f) + Theme::px(16.0f);
    ImGui::SetCursorScreenPos(ImVec2(mx, ty));
    if (widgets::button("mute", "MUTE", ImVec2(Theme::px(90.0f), rowH), mute.boolValue()))
        mute.set(mute.boolValue() ? 0.0f : 1.0f);
    if (Sequencer::kindOf(index) != Sequencer::Kind::machine) {   // whose strips are its unit's outputs
        const float ox = mx + Theme::px(90.0f) + Theme::px(16.0f);
        widgets::textLeft(ImVec2(ox, ty), ImVec2(ox + Theme::px(38.0f), ty + rowH), "OUT", font, labelColor);
        ImGui::SetCursorScreenPos(ImVec2(ox + Theme::px(40.0f), ty));
        int out = output.intValue();
        if (widgets::choiceRange("output", "OUTPUT", out, static_cast<int>(output.min()),
                                 static_cast<int>(output.max()), "%d", ImVec2(Theme::px(104.0f), rowH)))
            output.set(static_cast<float>(out));
    }
    ty += rowH + gap;

    // DIVISION
    Parameter& division = P(pDivision);
    widgets::textLeft(ImVec2(tx, ty), ImVec2(tx + labelW, ty + rowH), "DIVISION", Theme::px(12.0f), labelColor);
    const float dvW = (tw - labelW - static_cast<float>(Track::divisions.size() - 1) * gap)
                      / static_cast<float>(Track::divisions.size());
    for (std::size_t i = 0; i < Track::divisions.size(); ++i) {
        ImGui::SetCursorScreenPos(ImVec2(tx + labelW + static_cast<float>(i) * (dvW + gap), ty));
        ImGui::PushID(static_cast<int>(i));
        if (widgets::button("division", Track::divisions[i].label, ImVec2(dvW, rowH),
                            division.intValue() == static_cast<int>(i)))
            division.set(static_cast<float>(i));
        ImGui::PopID();
    }
    ty += rowH + gap;

    // MIDI OUT: where the steps also go as notes, on which channel, at which note
    Parameter& dest = P(pMidiDest);
    Parameter& channel = P(pMidiChannel);
    Parameter& note = P(pMidiNote);
    widgets::textLeft(ImVec2(tx, ty), ImVec2(tx + labelW, ty + rowH), "MIDI OUT", Theme::px(12.0f), labelColor);
    const float cw = (tw - labelW - 2.0f * gap) / 3.0f;
    ImGui::SetCursorScreenPos(ImVec2(tx + labelW, ty));
    int d = dest.intValue();
    const std::vector<std::string>& names = dest.options();
    if (widgets::choice("mididest", "MIDI OUT", d, static_cast<int>(names.size()),
                        [&names](int i) { return names[static_cast<std::size_t>(i)]; }, ImVec2(cw, rowH)))
        dest.set(static_cast<float>(d));
    ImGui::BeginDisabled(d == 0);
    ImGui::SetCursorScreenPos(ImVec2(tx + labelW + cw + gap, ty));
    int ch = channel.intValue();
    if (widgets::choiceRange("midich", "MIDI CHANNEL", ch, 1, 16, "CH %d", ImVec2(cw, rowH)))
        channel.set(static_cast<float>(ch));
    ImGui::SetCursorScreenPos(ImVec2(tx + labelW + 2.0f * (cw + gap), ty));
    int key = note.intValue();
    if (widgets::choice("midinote", "MIDI NOTE", key, 128, [](int k) {
            static constexpr const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            return std::string(names[k % 12]) + std::to_string(k / 12 - 1) + "  (" + std::to_string(k) + ")";
        }, ImVec2(cw, rowH)))
        note.set(static_cast<float>(key));
    ImGui::EndDisabled();
    ty += rowH + gap;

    widgets::textLeft(ImVec2(tx, ty), ImVec2(tx + tw, ty + rowH), "HOLD A STEP: ITS SETTINGS  -  TWO FINGERS ON A STEP: MOVE IT IN TIME",
                      Theme::px(11.0f), labelColor);
    return ty + rowH;
}

// ---- GROOVE --------------------------------------------------------------------------------------

Parameter* SequencerView::grooveParam(int index, int field) const
{
    return params.find("track." + std::to_string(index) + ".groove." + groove::info(field).key);
}

bool SequencerView::grooveBeside(float width) { return width >= Theme::px(1300.0f); }
float SequencerView::grooveHeight(float width) { return Theme::px(width >= Theme::px(820.0f) ? 190.0f : 300.0f); }

void SequencerView::drawGroove(int index, ImVec2 pos, ImVec2 size)
{
    Parameter* setting[groove::fieldCount];
    for (int f = 0; f < groove::fieldCount; ++f)
        if (!(setting[f] = grooveParam(index, f))) return;
    Parameter* swing = params.find("track." + std::to_string(index) + ".swing");
    const Track& track = sequencer.tracks()[static_cast<std::size_t>(index)];
    const TrackPalette& palette = trackPalette(index);
    const ImVec4 in = widgets::groupBox(pos, size, "GROOVE");
    ImGui::PushID("groove");
    const float gap = Theme::px(8.0f);
    const float rowH = Theme::px(34.0f);
    const float width = in.z - in.x;
    const int preset = setting[groove::preset]->intValue();
    const bool on = preset > 0;

    // the preset, then HUMANIZE's loop and dice, and the make-up gain
    const float small = std::min(Theme::px(112.0f), (width - 3.0f * gap) * 0.19f);
    const float loopW = small * 1.35f;
    const float presetW = width - 2.0f * small - loopW - 3.0f * gap;
    float x = in.x;
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    const std::string name = on ? std::string(groove::groupName(groove::presetGroup(preset))) + "  -  " + groove::presetName(preset) : std::string("OFF  -  TAP FOR A GROOVE");
    if (widgets::button("preset", name.c_str(), ImVec2(presetW, rowH), on)) {
        pickerOpen = true;
        groovePicker = true;
        pickerGroup = -1;
    }
    x += presetW + gap;
    ImGui::BeginDisabled(!on);
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    int loop = setting[groove::loop]->intValue();
    if (widgets::combo("loop", loop, groove::loopCount, [](int i) { return std::string("LOOP ") + groove::loopNames[i]; }, ImVec2(loopW, rowH)))
        setting[groove::loop]->set(static_cast<float>(loop));
    x += loopW + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    if (widgets::button("dice", "DICE", ImVec2(small, rowH))) {
        // the next of a run through all ten thousand
        const int seed = setting[groove::seed]->intValue();
        setting[groove::seed]->set(static_cast<float>((seed * 4161 + 2377) % 10000));
    }
    x += small + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    const bool makeup = setting[groove::makeup]->boolValue();
    if (widgets::button("makeup", "MAKE-UP", ImVec2(small, rowH), makeup && on)) setting[groove::makeup]->set(makeup ? 0.0f : 1.0f);
    ImGui::EndDisabled();

    // the knobs; the bars beside them, or under them on a narrow screen
    const bool beside = width >= Theme::px(820.0f);
    const float top = in.y + rowH + gap;
    const float knobsW = beside ? std::min(width * 0.58f, Theme::px(680.0f)) : width;
    const float knobsH = beside ? in.w - top : (in.w - top - gap) * 0.55f;
    struct { const char* label; Parameter* param; widgets::KnobStyle style; } knobs[] = {
        {"AMOUNT", setting[groove::amount], widgets::KnobStyle::red},    {"LEVEL", setting[groove::level], widgets::KnobStyle::silver},
        {"DECAY", setting[groove::decay], widgets::KnobStyle::silver},   {"TONE", setting[groove::tone], widgets::KnobStyle::silver},
        {"TIME", setting[groove::timing], widgets::KnobStyle::silver},   {"HUMANIZE", setting[groove::human], widgets::KnobStyle::blue},
        {"SWING", swing, widgets::KnobStyle::green},
    };
    constexpr int knobCount = static_cast<int>(sizeof knobs / sizeof knobs[0]);
    const float cell = knobsW / static_cast<float>(knobCount);
    const float kw = std::min(cell, Theme::px(104.0f));
    const float kh = std::min(knobsH, kw * 1.45f);
    for (int k = 0; k < knobCount; ++k) {
        Parameter* p = knobs[k].param;
        if (!p) continue;
        const bool isSwing = p == swing;   // works with no groove as well
        char text[16];
        const int percent = static_cast<int>(std::lround(isSwing ? p->value() : p->value() * 100.0f));
        std::snprintf(text, sizeof text, p->min() < 0.0f && percent != 0 ? "%+d %%" : "%d %%", percent);
        float t = p->normalized();
        ImGui::BeginDisabled(!on && !isSwing);
        ImGui::PushID(k);
        ImGui::SetCursorScreenPos(ImVec2(in.x + cell * static_cast<float>(k) + (cell - kw) * 0.5f, top + (knobsH - kh) * 0.5f));
        if (widgets::knob("k", ImVec2(kw, kh), &t, knobs[k].label, text, knobs[k].style)) p->setNormalized(t);
        ImGui::PopID();
        ImGui::EndDisabled();
    }

    // the steps as they play: a bar's height is the level, its width the decay, its place the time
    const ImVec2 b0(beside ? in.x + knobsW + gap * 2.0f : in.x, beside ? top : top + knobsH + gap);
    const ImVec2 b1(in.z, in.w);
    if (b1.y - b0.y >= Theme::px(40.0f)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(b0, b1, Theme::ink(Theme::idleAlpha * 0.9f), Theme::px(5.0f));
        const float textH = Theme::px(18.0f);
        const float pad = Theme::px(8.0f);
        const int steps = std::max(1, track.length());
        const float stepW = (b1.x - b0.x - 2.0f * pad) / static_cast<float>(steps);
        const float base = b1.y - textH;
        const float tall = base - b0.y - Theme::px(6.0f);
        for (int s = 0; s < steps; ++s) {
            const Track::Step step = track.playingNow(s);
            const float swung = s % 2 == 1 ? static_cast<float>(track.swing() - 50) / 50.0f : 0.0f;
            const float left = b0.x + pad + stepW * static_cast<float>(s);
            if (s % Sequencer::stepsPerBeat == 0)
                dl->AddLine(ImVec2(left, b0.y + Theme::px(4.0f)), ImVec2(left, base), Theme::ink(Theme::outlineAlpha), 1.0f);
            const float w = stepW * std::clamp(0.45f + 0.4f * step.decay, 0.12f, 0.9f);
            const float bx = left + stepW * std::clamp(step.nudge + swung, -0.5f, 0.5f) + Theme::px(1.0f);
            const ImU32 colour = !step.on ? Theme::ink(Theme::outlineAlpha * 0.6f) : track.position() == s ? palette.playhead : palette.on;
            dl->AddRectFilled(ImVec2(std::max(b0.x, bx), base - std::max(Theme::px(2.0f), tall * step.level)), ImVec2(std::min(b1.x, bx + w), base), colour, Theme::px(2.0f));
        }
        dl->AddLine(ImVec2(b0.x + pad, base), ImVec2(b1.x - pad, base), Theme::ink(Theme::outlineAlpha), 1.0f);
        widgets::textCentered(ImVec2(b0.x, base), b1, "HEIGHT: LEVEL   WIDTH: DECAY   PLACE: TIME", Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    }
    ImGui::PopID();
}

std::string SequencerView::listKey(int index) const { return groovePicker ? "groove" : pickerListKey(index); }
int SequencerView::listCount(int index) const { return groovePicker ? groove::presetCount() : pickerCount(index); }
int SequencerView::listGroupCount(int index) const { return groovePicker ? groove::groupCount() : pickerGroupCount(index); }
std::string SequencerView::listGroupName(int index, int group) const { return groovePicker ? groove::groupName(group) : pickerGroupName(index, group); }
int SequencerView::listGroupOf(int index, int item) const { return groovePicker ? groove::presetGroup(item) : pickerGroupOf(index, item); }
std::string SequencerView::listName(int index, int item) const { return groovePicker ? groove::presetName(item) : pickerName(index, item); }

int SequencerView::listCurrent(int index) const
{
    if (!groovePicker) return pickerCurrent(index);
    const Parameter* p = grooveParam(index, groove::preset);
    return p ? p->intValue() : -1;
}

void SequencerView::listChoose(int index, int item)
{
    if (!groovePicker) {
        pickerChoose(index, item);
        return;
    }
    Parameter* p = grooveParam(index, groove::preset);
    if (!p) return;
    // its SWING comes with it, unless SWING was set by hand
    Parameter* swing = params.find("track." + std::to_string(index) + ".swing");
    if (swing && swing->intValue() == groove::presetSwing(p->intValue())) swing->set(static_cast<float>(groove::presetSwing(item)));
    p->set(static_cast<float>(item));
}

void SequencerView::drawPicker(int index, ImVec2 pos, ImVec2 size)
{
    const Theme::AccentScope accent(trackPalette(index).accent);

    // The picker is its own full-view child window, submitted after the properties child so it
    // composites on top of it (drawing into the parent window's list would sit behind that child).
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("picker", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 farCorner(pos.x + size.x, pos.y + size.y);
    // Opaque cover so the view underneath does not show through, then a faint veil for depth.
    drawList->AddRectFilled(pos, farCorner, Theme::background());
    drawList->AddRectFilled(pos, farCorner, Theme::ink(Theme::idleAlpha));

    const float pad = Theme::px(14.0f);
    const ImVec2 panelMin(pos.x + pad, pos.y + pad);
    const ImVec2 panelMax(pos.x + size.x - pad, pos.y + size.y - pad);

    // Full-area catcher (submitted before the panel contents, so those stay on top): it swallows
    // taps meant for the controls beneath, and a tap outside the panel closes the picker.
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();  // without this it takes the touches of everything on top of it
    if (ImGui::InvisibleButton("pickerbackdrop", size) && widgets::isTap()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        if (m.x < panelMin.x || m.x > panelMax.x || m.y < panelMin.y || m.y > panelMax.y) {
            pickerOpen = false;
            pickerGroup = -1;
        }
    }

    drawList->AddRectFilled(panelMin, panelMax, Theme::background(), Theme::px(9.0f));
    drawList->AddRect(panelMin, panelMax, Theme::ink(Theme::outlineAlpha), Theme::px(9.0f), Theme::px(2.0f));

    const float headH = Theme::px(44.0f);
    widgets::textLeft(ImVec2(panelMin.x + pad, panelMin.y), ImVec2(panelMin.x + Theme::px(200.0f), panelMin.y + headH),
                      (groovePicker ? "GROOVE" : pickerTitle()), Theme::px(17.0f), Theme::ink(Theme::textAlpha));
    const std::string back = groovePicker ? std::string() : pickerBackName(index);
    if (!groovePicker && pickerStaysOpen(index))   // between the heading and SORT, where there is room
        widgets::textLeft(ImVec2(panelMin.x + Theme::px(150.0f), panelMin.y), ImVec2(panelMax.x - pad - Theme::px(back.empty() ? 270.0f : 430.0f), panelMin.y + headH),
                          "A TAP PUTS IT ON THE TRACK AND PLAYS IT", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    const float closeW = Theme::px(80.0f);
    ImGui::SetCursorScreenPos(ImVec2(panelMax.x - pad - closeW, panelMin.y + Theme::px(6.0f)));
    if (widgets::button("pickclose", "CLOSE", ImVec2(closeW, Theme::px(32.0f)))) {
        pickerOpen = false;
        pickerGroup = -1;
    }
    // this list's order, kept for it alone: A to Z, or its own (by category, where it has them)
    const std::string sortKey = std::string(Prefs::pickerSortOf) + listKey(index);
    const std::string kept = pickerPrefs ? pickerPrefs->get(sortKey) : std::string();
    const bool byName = kept.empty() ? pickerByName : kept == "name";
    {
        const float sortW = Theme::px(170.0f);
        const bool filed = listGroupCount(index) > 1;
        ImGui::SetCursorScreenPos(ImVec2(panelMax.x - pad - closeW - Theme::px(10.0f) - sortW, panelMin.y + Theme::px(6.0f)));
        if (widgets::button("picksort", byName ? "SORT: A-Z" : filed ? "SORT: CATEGORY" : "SORT: OWN", ImVec2(sortW, Theme::px(32.0f))) && pickerPrefs)
            pickerPrefs->set(sortKey, byName ? "group" : "name");
        if (!back.empty()) {
            const float backW = Theme::px(150.0f);
            ImGui::SetCursorScreenPos(ImVec2(panelMax.x - pad - closeW - Theme::px(20.0f) - sortW - backW, panelMin.y + Theme::px(6.0f)));
            if (widgets::button("pickback", back.c_str(), ImVec2(backW, Theme::px(32.0f)))) {
                pickerBack(index);
                pickerGroup = -1;
            }
        }
    }

    const int count = listCount(index);
    const int current = listCurrent(index);
    // filed in groups: a column of them on the left, the shown group's choices beside it
    const int groups = byName ? 0 : listGroupCount(index);
    if (groups > 1 && (pickerGroup < 0 || pickerGroup >= groups || pickerGroupTrack != index)) {
        pickerGroup = current >= 0 ? listGroupOf(index, current) : 0;
        pickerGroupTrack = index;
    }

    const float scrollbar = Theme::px(28.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, scrollbar);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, Theme::px(6.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, Theme::ink(Theme::idleAlpha * 0.6f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, Theme::ink(Theme::outlineAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, Theme::ink(Theme::touchedAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, Theme::ink(Theme::enabledAlpha));

    ImVec2 listMin(panelMin.x + pad, panelMin.y + headH);
    ImVec2 listSize(panelMax.x - panelMin.x - 2.0f * pad, panelMax.y - listMin.y - pad);
    if (groups > 1) {
        const float groupW = std::min(Theme::px(320.0f), listSize.x * 0.3f);
        ImGui::SetCursorScreenPos(listMin);
        ImGui::BeginChild("pickergroups", ImVec2(groupW, listSize.y), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        const ImVec2 groupOrigin = ImGui::GetCursorScreenPos();
        const float gap = Theme::px(6.0f);
        const float cellH = Theme::px(44.0f);
        for (int g = 0; g < groups; ++g) {
            ImGui::SetCursorScreenPos(ImVec2(groupOrigin.x, groupOrigin.y + static_cast<float>(g) * (cellH + gap)));
            ImGui::PushID(g);
            if (widgets::button("group", listGroupName(index, g).c_str(), ImVec2(groupW - scrollbar - gap, cellH), g == pickerGroup))
                pickerGroup = g;
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(ImVec2(groupOrigin.x, groupOrigin.y + static_cast<float>(groups) * (cellH + gap)));
        ImGui::Dummy(ImVec2(groupW, gap));
        ImGui::EndChild();
        listMin.x += groupW + pad;
        listSize.x -= groupW + pad;
    }
    // the choices shown: all of them, or the shown group's
    std::vector<int> shown;
    for (int i = 0; i < count; ++i)
        if (groups <= 1 || listGroupOf(index, i) == pickerGroup)
            shown.push_back(i);
    if (byName) {
        // A to Z, ignoring case; the names are looked up once, not in every comparison
        std::vector<std::pair<std::string, int>> keyed;
        keyed.reserve(shown.size());
        for (const int i : shown) {
            std::string key = listName(index, i);
            for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            keyed.emplace_back(std::move(key), i);
        }
        std::stable_sort(keyed.begin(), keyed.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (std::size_t n = 0; n < keyed.size(); ++n) shown[n] = keyed[n].second;
    }
    ImGui::SetCursorScreenPos(listMin);
    ImGui::BeginChild("pickerlist", listSize, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();

    if (shown.empty()) {
        widgets::textLeft(origin, ImVec2(origin.x + listSize.x, origin.y + Theme::px(40.0f)), "no choices",
                          ImGui::GetFontSize(), Theme::ink(Theme::outlineAlpha));
    } else {
        const int cols = 3;
        const float gap = Theme::px(6.0f);
        const float cellW = (listSize.x - scrollbar - static_cast<float>(cols - 1) * gap) / static_cast<float>(cols);
        const float cellH = Theme::px(44.0f);
        for (int n = 0; n < static_cast<int>(shown.size()); ++n) {
            const int i = shown[static_cast<std::size_t>(n)];
            const int col = n % cols;
            const int row = n / cols;
            const ImVec2 cell(origin.x + static_cast<float>(col) * (cellW + gap),
                              origin.y + static_cast<float>(row) * (cellH + gap));
            const std::string name = listName(index, i);
            ImGui::SetCursorScreenPos(cell);
            ImGui::PushID(i);
            if (widgets::button("item", name.c_str(), ImVec2(cellW, cellH), i == current)) {
                const std::string list = listKey(index);
                listChoose(index, i);
                const bool another = listKey(index) != list;
                if (another) pickerGroup = -1;   // it led to another list
                if (groovePicker || !pickerStaysOpen(index)) {
                    pickerOpen = false;
                    pickerGroup = -1;
                }
                if (another || !pickerOpen) {   // the rest of these are not of the list now shown
                    ImGui::PopID();
                    break;
                }
            }
            ImGui::PopID();
        }
        const int rows = (static_cast<int>(shown.size()) + cols - 1) / cols;
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(rows) * (cellH + gap)));
        ImGui::Dummy(ImVec2(listSize.x, gap));
    }

    ImGui::EndChild();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);

    ImGui::EndChild();  // picker
}
