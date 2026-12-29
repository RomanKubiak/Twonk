#include "HiveView.hpp"

#include "AUDIO/Engine.hpp"
#include "NOTES/NoteRoutes.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "UI/Theme.hpp"
#include "DRUMS/Track.hpp"
#include "TRANSPORT/Transport.hpp"
#include "NOTES/TargetChoice.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file HiveView.cpp
/// @brief The HIVE page drawn, its parameters and its targets.

namespace {

constexpr int trackTargets = noteroutes::hiveTracks;   ///< SAMPLER 1-16, DRUM 1-16
constexpr float pi = 3.14159265358979f;
const char* metreNames[] = {"ODD ON TOP", "TWOS ON TOP"};

ImU32 colourOf(int o, float alpha)
{
    static const int rgb[hive::maxOctagons][3] = {{232, 162, 58}, {62, 182, 170}, {204, 92, 164}, {152, 192, 72},
                                                  {90, 140, 230}, {230, 96, 80}, {170, 130, 220}, {220, 200, 70}};
    const auto a = static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
    return IM_COL32(rgb[o][0], rgb[o][1], rgb[o][2], a);
}

/// @brief Corner @p k of an octagon at @p c, circumradius @p r (corners at 22.5 + 45 k degrees).
ImVec2 corner(ImVec2 c, float r, float degrees)
{
    const float a = degrees * pi / 180.0f;
    return ImVec2(c.x + r * std::cos(a), c.y + r * std::sin(a));
}

}  // namespace

// ---- parameters -------------------------------------------------------------------------------

int HiveView::targetCount() { return 1 + 2 * trackTargets + (Seq1601::targetCount - 1); }

std::string HiveView::targetName(int t)
{
    int index = 0;
    switch (targetKind(t, index)) {
    case sampler: return "SAMPLER " + std::to_string(index + 1);
    case drum: return "DRUM " + std::to_string(index + 1);
    case synth: return Seq1601::targetName(index);
    default: return "OFF";
    }
}

HiveView::TargetKind HiveView::targetKind(int t, int& index)
{
    if (t <= 0 || t >= targetCount()) return none;
    if (t <= trackTargets) { index = t - 1; return sampler; }
    if (t <= 2 * trackTargets) { index = t - 1 - trackTargets; return drum; }
    index = t - 2 * trackTargets;   // Seq1601::Target, from oddy1
    return synth;
}

HivePlayer::Settings HiveView::registerParameters(Parameters& params, int number)
{
    struct Names {
        std::vector<std::string> divisions, algos, ops, logics, targets, clocks, syncs;
        Names()
        {
            for (int k = 0; k < hive::clockCount; ++k) clocks.emplace_back(hive::clockName(k));
            for (int k = 0; k < hive::syncDivisionCount; ++k) syncs.emplace_back(hive::syncDivision(k).label);
            for (const Track::Division& d : Track::divisions) divisions.emplace_back(d.label);
            for (int k = 0; k < hive::algorithmCount; ++k) algos.emplace_back(hive::algorithmName(k));
            for (int k = 0; k < hive::bitOpCount; ++k) ops.emplace_back(hive::bitOpName(k));
            for (int k = 0; k < hive::logicCount; ++k) logics.emplace_back(hive::logicName(k));
            for (int k = 0; k < targetCount(); ++k) targets.push_back(targetName(k));
        }
    };
    static const Names names;
    HivePlayer::Settings at;
    const std::string group = "NOTES/HIVE " + std::to_string(number);
    const auto common = [&](int which, const char* suffix, const char* label, ParamKind kind, float lo, float hi, float def, const std::vector<std::string>& options = {}) {
        Parameter& q = params.add(prefix(number) + suffix, label, kind, lo, hi, 1, def, ParamRole::none, -1, options);
        q.setGroup(group);
        at.common[static_cast<std::size_t>(which)] = &q;
    };
    common(HivePlayer::cOffset, "offset", "Length", ParamKind::integer, -16, 16, 0);
    common(HivePlayer::cDivision, "division", "Division", ParamKind::option, 0, static_cast<float>(names.divisions.size() - 1), Track::defaultDivision, names.divisions);
    common(HivePlayer::cMetre, "metre", "Metre", ParamKind::option, 0, 1, 0, {metreNames[0], metreNames[1]});
    for (int o = 0; o < hive::maxOctagons; ++o) {
        const auto add = [&](int which, const char* suffix, const char* label, ParamKind kind, float lo, float hi, float step, float def, const std::vector<std::string>& options = {}) {
            Parameter& q = params.add(prefix(number) + std::to_string(o + 1) + "." + suffix, label, kind, lo, hi, step, def, ParamRole::none, o, options);
            q.setGroup(group + "/OCTAGON " + std::to_string(o + 1));
            at.octagon[static_cast<std::size_t>(o)][static_cast<std::size_t>(which)] = &q;
        };
        using H = HivePlayer;
        add(H::oOn, "on", "On", ParamKind::boolean, 0, 1, 1, o == 0 ? 1.0f : 0.0f);
        add(H::oCol, "col", "Column", ParamKind::integer, 0, hive::cols - 1, 1, 1);
        add(H::oRow, "row", "Row", ParamKind::integer, 0, hive::rows - 1, 1, 1);
        add(H::oAlgo, "algo", "Algorithm", ParamKind::option, 0, hive::algorithmCount - 1, 1, 0, names.algos);
        add(H::oFill, "fill", "Fill", ParamKind::integer, 0, hive::maxSteps, 1, static_cast<float>(3 + o));
        add(H::oRotate, "rotate", "Rotate", ParamKind::integer, 0, hive::maxSteps - 1, 1, 0);
        add(H::oA, "a", "A", ParamKind::integer, 0, 63, 1, 1);
        add(H::oB, "b", "B", ParamKind::integer, 1, 63, 1, 1);
        add(H::oOp, "op", "Operation", ParamKind::option, 0, hive::bitOpCount - 1, 1, 0, names.ops);
        add(H::oLogic, "logic", "Logic", ParamKind::option, 0, hive::logicCount - 1, 1, 0, names.logics);
        add(H::oTarget, "target", "Target", ParamKind::option, 0, static_cast<float>(targetCount() - 1), 1, 0, names.targets);
        add(H::oNote, "note", "Note", ParamKind::integer, 0, 127, 1, 60);
        add(H::oVel, "vel", "Velocity", ParamKind::integer, 1, 127, 1, 100);
        add(H::oAccent, "accent", "Accent", ParamKind::real, 0, 1, 0.02f, 0.5f);
        add(H::oGate, "gate", "Gate", ParamKind::real, 0.05f, 1, 0.05f, 0.5f);
        add(H::oMute, "mute", "Mute", ParamKind::boolean, 0, 1, 1, 0);
        add(H::oClock, "clock", "Clock", ParamKind::option, 0, hive::clockCount - 1, 1, 0, names.clocks);
        add(H::oSync, "sync", "Division", ParamKind::option, 0, hive::syncDivisionCount - 1, 1, hive::defaultSyncDivision, names.syncs);
        add(H::oBpm, "bpm", "Tempo", ParamKind::integer, 20, 400, 1, 120);
    }
    return at;
}

HiveSettings HivePlayer::read(const Settings& from)
{
    HiveSettings s;
    const auto value = [](const Parameter* q, float fallback) { return q ? q->value() : fallback; };
    const auto whole = [](const Parameter* q, int fallback) { return q ? q->intValue() : fallback; };
    for (std::size_t k = 0; k < from.octagon.size(); ++k) {
        const auto& p = from.octagon[k];
        s.layout[k] = {value(p[oOn], 0) >= 0.5f, whole(p[oCol], 0), whole(p[oRow], 0)};
        hive::Generator& g = s.gens[k];
        g.algorithm = whole(p[oAlgo], 0);
        g.fill = whole(p[oFill], 3);
        g.rotate = whole(p[oRotate], 0);
        g.a = whole(p[oA], 1);
        g.b = whole(p[oB], 1);
        g.op = whole(p[oOp], 0);
        g.logic = whole(p[oLogic], 0);
        HiveSettings::Voice& v = s.voices[k];
        v.target = whole(p[oTarget], 0);
        v.note = whole(p[oNote], 60);
        v.velocity = whole(p[oVel], 100);
        v.accent = value(p[oAccent], 0.5f);
        v.gate = value(p[oGate], 0.5f);
        v.mute = value(p[oMute], 0) >= 0.5f;
        v.clock = whole(p[oClock], hive::clockHive);
        v.ticksPerStep = hive::syncDivision(whole(p[oSync], hive::defaultSyncDivision)).ticks;
        v.bpm = whole(p[oBpm], 120);
    }
    s.offset = whole(from.common[cOffset], 0);
    s.ticksPerStep = Track::divisions[static_cast<std::size_t>(std::clamp(whole(from.common[cDivision], Track::defaultDivision), 0,
                                                                         static_cast<int>(Track::divisions.size()) - 1))].ticksPerStep;
    s.twosOnTop = whole(from.common[cMetre], 0) == 1;
    return s;
}

// ---- screen -----------------------------------------------------------------------------------

std::string HiveView::prefix(int number) { return "hive." + std::to_string(number) + "."; }

Parameter* HiveView::p(int o, const char* suffix) const { return params.find(prefix(number) + std::to_string(o + 1) + "." + suffix); }

void HiveView::intChoice(const char* cid, Parameter* q, const char* title, const char* format, ImVec2 pos, ImVec2 size)
{
    if (!q) return;
    int v = q->intValue();
    ImGui::SetCursorScreenPos(pos);
    if (widgets::choiceRange(cid, title, v, static_cast<int>(q->min()), static_cast<int>(q->max()), format, size)) q->set(static_cast<float>(v));
}

void HiveView::optionChoice(const char* cid, Parameter* q, const char* title, ImVec2 pos, ImVec2 size, const char* prefix)
{
    if (!q) return;
    int v = q->intValue();
    const auto& names = q->options();
    const std::string before = prefix;
    ImGui::SetCursorScreenPos(pos);
    if (widgets::choice(cid, title, v, static_cast<int>(names.size()), [&](int i) { return before + names[static_cast<std::size_t>(i)]; }, size))
        q->set(static_cast<float>(v));
}

void HiveView::percentChoice(const char* cid, Parameter* q, const char* title, const char* name, ImVec2 pos, ImVec2 size)
{
    if (!q) return;
    const float lo = q->min(), hi = q->max();
    const int first = static_cast<int>(std::ceil(lo * 20.0f - 1e-3f));
    int v = std::clamp(static_cast<int>(std::lround(q->value() * 20.0f)), first, 20) - first;
    const std::string label = name;
    ImGui::SetCursorScreenPos(pos);
    if (widgets::choice(cid, title, v, 21 - first, [&](int i) { return label + " " + std::to_string((i + first) * 5) + "%"; }, size))
        q->set(std::clamp(static_cast<float>(v + first) / 20.0f, lo, hi));
}

void HiveView::draw(ImVec2 pos, ImVec2 size)
{
    const HiveState hv(HivePlayer::read(settings));
    // the step being played: where the transport is at the frame now going out
    int step = -1;
    const TransportLine::Snapshot line = transport.snapshot();
    if (line.running && hv.length > 0) {
        const std::int64_t frame = engine.isRunning() ? static_cast<std::int64_t>(engine.framesRendered()) : transport.now();
        const double tick = line.tickAt(frame);
        if (tick >= 0.0) step = static_cast<int>(static_cast<std::int64_t>(tick / hv.ticksPerStep) % hv.length);
    }
    lastStep = step;
    const bool keyed = player.keys.active();
    for (int o = 0; o < hive::maxOctagons; ++o) playing[static_cast<std::size_t>(o)] = line.running ? player.shownStep(o) : -1;
    if (keyed) step = playing[static_cast<std::size_t>(selected)];   // each octagon where its key put it: the one chosen
    for (int o = 0; o < hive::maxOctagons; ++o) {   // each octagon flashes on a hit of its own clock
        const std::size_t k = static_cast<std::size_t>(o);
        const int s = playing[k];
        if (s != lastPlaying[k] && s >= 0 && s < hive::maxSteps && hv.layout[k].on && hv.patterns[k][static_cast<std::size_t>(s)] && !hv.voices[k].mute)
            flash[k] = 1.0f;
        lastPlaying[k] = s;
    }
    for (float& f : flash) f *= 0.86f;
    if (!hv.layout[static_cast<std::size_t>(selected)].on)
        for (int o = 0; o < hive::maxOctagons; ++o)
            if (hv.layout[static_cast<std::size_t>(o)].on) { selected = o; break; }

    const float pad = Theme::px(6.0f), gap = Theme::px(6.0f), rowH = Theme::px(36.0f);
    float x = pos.x + pad;
    const float y = pos.y + pad;
    // the header: the hive's count, LENGTH, the clock, the metre's strata, where it is
    {
        char t[64];
        std::snprintf(t, sizeof t, "%d SIDES  %d STEPS", hv.sides, hv.length);
        const float bw = Theme::px(150.0f);
        const ImVec4 box = widgets::groupBox(ImVec2(x, y), ImVec2(bw, rowH), "HIVE");
        widgets::textCentered(ImVec2(box.x, box.y), ImVec2(box.z, box.w), t, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
        x += bw + gap;
    }
    intChoice("offset", params.find(prefix(number) + "offset"), "LENGTH  ->  SHORTEN / LENGTHEN", "%+d STEPS", ImVec2(x, y), ImVec2(Theme::px(170.0f), rowH));
    x += Theme::px(170.0f) + gap;
    optionChoice("division", params.find(prefix(number) + "division"), "HIVE  ->  STEP", ImVec2(x, y), ImVec2(Theme::px(120.0f), rowH));
    x += Theme::px(120.0f) + gap;
    if (Parameter* metre = params.find(prefix(number) + "metre")) {   // its two readings, each with the strata it gives this length
        int v = metre->intValue();
        const int n = std::max(1, hv.length);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::choice("metre", "METRE  ->  STRATA (INDISP, METRIC, ACCENT)", v, 2, [n](int i) {
                std::string t = i == 0 ? "ODD " : "TWOS ";
                bool first = true;
                for (int f : hive::strata(n, i == 1)) t += (first ? "" : "x") + std::to_string(f), first = false;
                return t;
            }, ImVec2(Theme::px(160.0f), rowH)))
            metre->set(static_cast<float>(v));
        x += Theme::px(160.0f) + gap;
    }
    {
        char t[48];
        if (step >= 0) std::snprintf(t, sizeof t, "STEP %d / %d", step + 1, hv.length);
        else std::snprintf(t, sizeof t, "STOPPED");
        widgets::textLeft(ImVec2(x + gap, y), ImVec2(pos.x + size.x - pad, y + rowH), t, Theme::px(15.0f),
                          step >= 0 ? Theme::accent(1.0f) : Theme::ink(Theme::labelAlpha));
    }
    const float top = y + rowH + gap;
    const float panelW = std::min(Theme::px(520.0f), size.x * 0.42f);
    const float hiveW = size.x - 2.0f * pad - panelW - gap;
    drawHive(ImVec2(pos.x + pad, top), ImVec2(hiveW, pos.y + size.y - pad - top), hv, step);
    drawPanel(ImVec2(pos.x + pad + hiveW + gap, top), ImVec2(panelW, pos.y + size.y - pad - top), hv);
}

void HiveView::drawHive(ImVec2 pos, ImVec2 size, const HiveState& hv, int step)
{
    const ImVec4 in = widgets::groupBox(pos, size, "THE HIVE  -  tap beside it to add an octagon (up to eight), tap one to edit it");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cell = std::min((in.z - in.x) / hive::cols, (in.w - in.y) / hive::rows);
    const float x0 = in.x + ((in.z - in.x) - cell * hive::cols) * 0.5f, y0 = in.y + ((in.w - in.y) - cell * hive::rows) * 0.5f;
    const float apothem = cell * 0.5f, radius = apothem / std::cos(pi / 8.0f);
    const auto centre = [&](const hive::Cell& c) { return ImVec2(x0 + cell * (static_cast<float>(c.col) + 0.5f), y0 + cell * (static_cast<float>(c.row) + 0.5f)); };
    int placed = 0;
    for (const hive::Cell& c : hv.layout) placed += c.on ? 1 : 0;

    // tapping: an octagon selects it; a free cell beside the hive takes the next one
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    ImGui::InvisibleButton("hive", ImVec2(std::max(1.0f, in.z - in.x), std::max(1.0f, in.w - in.y)));
    if (ImGui::IsItemClicked()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        const int col = static_cast<int>(std::floor((m.x - x0) / cell)), row = static_cast<int>(std::floor((m.y - y0) / cell));
        int hit = -1;
        for (int o = 0; o < hive::maxOctagons; ++o)
            if (hv.layout[static_cast<std::size_t>(o)].on && hv.layout[static_cast<std::size_t>(o)].col == col && hv.layout[static_cast<std::size_t>(o)].row == row) hit = o;
        if (hit >= 0) {
            selected = hit;
        } else if (hive::canPlace(hv.layout, col, row)) {
            for (int o = 0; o < hive::maxOctagons; ++o)
                if (!hv.layout[static_cast<std::size_t>(o)].on) {
                    p(o, "col")->set(static_cast<float>(col));
                    p(o, "row")->set(static_cast<float>(row));
                    p(o, "on")->set(1.0f);
                    selected = o;
                    break;
                }
        }
    }

    // where one could go
    if (placed < hive::maxOctagons)
        for (int r = 0; r < hive::rows; ++r)
            for (int c = 0; c < hive::cols; ++c)
                if (hive::canPlace(hv.layout, c, r)) {
                    const ImVec2 m = centre({true, c, r});
                    ImVec2 pts[8];
                    for (int k = 0; k < 8; ++k) pts[k] = corner(m, radius * 0.96f, 22.5f + 45.0f * static_cast<float>(k));
                    dl->AddPolyline(pts, 8, Theme::ink(Theme::idleAlpha * 2.0f), Theme::px(1.5f), ImDrawFlags_Closed);
                    widgets::textCentered(ImVec2(m.x - apothem, m.y - apothem), ImVec2(m.x + apothem, m.y + apothem), "+", Theme::px(26.0f),
                                          Theme::ink(Theme::idleAlpha * 2.5f));
                }

    // the octagons: a fill that flashes on a hit, the pattern as a ring of dots
    for (int o = 0; o < hive::maxOctagons; ++o) {
        const std::size_t k = static_cast<std::size_t>(o);
        if (!hv.layout[k].on) continue;
        const ImVec2 m = centre(hv.layout[k]);
        ImVec2 pts[8];
        for (int j = 0; j < 8; ++j) pts[j] = corner(m, radius, 22.5f + 45.0f * static_cast<float>(j));
        const bool muted = hv.voices[k].mute;
        dl->AddConvexPolyFilled(pts, 8, colourOf(o, (muted ? 0.05f : 0.12f) + 0.35f * flash[k]));
        dl->AddPolyline(pts, 8, o == selected ? Theme::ink(Theme::textAlpha) : colourOf(o, 0.6f),
                        Theme::px(o == selected ? 3.0f : 1.5f), ImDrawFlags_Closed);
        const int n = hv.length;
        const float ring = apothem * 0.66f;
        const float dot = std::clamp(pi * ring / std::max(1, n) * 0.55f, Theme::px(2.0f), apothem * 0.1f);
        for (int s = 0; s < n; ++s) {
            const float a = -pi / 2.0f + 2.0f * pi * static_cast<float>(s) / static_cast<float>(n);
            const ImVec2 d(m.x + ring * std::cos(a), m.y + ring * std::sin(a));
            const bool on = hv.patterns[k][static_cast<std::size_t>(s)];
            if (on) dl->AddCircleFilled(d, dot, colourOf(o, muted ? 0.35f : 0.95f));
            else dl->AddCircle(d, dot * 0.6f, Theme::ink(Theme::outlineAlpha));
            if (s == playing[k]) dl->AddCircle(d, dot + Theme::px(3.0f), Theme::ink(Theme::textAlpha), 0, Theme::px(2.0f));   // its own step
        }
        char title[24];
        std::snprintf(title, sizeof title, "%d", o + 1);
        widgets::textCentered(ImVec2(m.x - apothem, m.y - apothem * 0.42f), ImVec2(m.x + apothem, m.y - apothem * 0.12f), title, Theme::px(16.0f), colourOf(o, 1.0f));
        std::string what = hive::describe(hv.gens[k], n);
        bool touches = false;
        for (int j = 0; j < 8; j += 2) touches = touches || hive::neighbour(hv.layout, o, j) >= 0;
        if (touches && hv.gens[k].logic != hive::logicNone) what += std::string("  ") + hive::logicName(hv.gens[k].logic);
        widgets::textCentered(ImVec2(m.x - apothem, m.y - apothem * 0.12f), ImVec2(m.x + apothem, m.y + apothem * 0.14f), what.c_str(), Theme::px(13.0f),
                              Theme::ink(Theme::textAlpha));
        std::string where = muted ? std::string("MUTED") : targetName(hv.voices[k].target);
        if (hv.voices[k].clock == hive::clockSync) where += "  " + std::string(hive::syncDivision(p(o, "sync") ? p(o, "sync")->intValue() : 0).label);
        else if (hv.voices[k].clock == hive::clockFree) where += "  " + std::to_string(hv.voices[k].bpm) + " BPM";
        widgets::textCentered(ImVec2(m.x - apothem, m.y + apothem * 0.14f), ImVec2(m.x + apothem, m.y + apothem * 0.38f), where.c_str(), Theme::px(11.0f),
                              Theme::ink(Theme::labelAlpha));
        // a side it shares, where its logic takes the neighbour in
        if (hv.gens[k].logic != hive::logicNone)
            for (int j = 0; j < 8; j += 2)
                if (hive::neighbour(hv.layout, o, j) >= 0) {
                    const ImVec2 a = corner(m, radius, 45.0f * static_cast<float>(j) - 22.5f), b = corner(m, radius, 45.0f * static_cast<float>(j) + 22.5f);
                    // just inside the shared side, in its colour
                    const ImVec2 ai(a.x + (m.x - a.x) * 0.1f, a.y + (m.y - a.y) * 0.1f), bi(b.x + (m.x - b.x) * 0.1f, b.y + (m.y - b.y) * 0.1f);
                    dl->AddLine(ai, bi, colourOf(o, 0.9f), Theme::px(4.0f));
                }
    }

    // the outline: a step a side, numbered, the playing one lit (sides past a shortened
    // length dimmed; a lengthened pattern laps round again)
    const int sides = hv.sides;
    for (int i = 0; i < sides; ++i) {
        const hive::Side& sd = hv.outline[static_cast<std::size_t>(i)];
        const ImVec2 m = centre(hv.layout[static_cast<std::size_t>(sd.octagon)]);
        const ImVec2 a = corner(m, radius, 45.0f * static_cast<float>(sd.side) - 22.5f), b = corner(m, radius, 45.0f * static_cast<float>(sd.side) + 22.5f);
        const bool used = i < hv.length;
        const bool now = step >= 0 && step % sides == i;
        dl->AddLine(a, b, now ? Theme::accent(1.0f) : Theme::ink(used ? Theme::labelAlpha : Theme::idleAlpha), Theme::px(now ? 7.0f : 2.0f));
        if (cell > Theme::px(90.0f)) {
            const float nx = std::cos(pi / 4.0f * static_cast<float>(sd.side)), ny = std::sin(pi / 4.0f * static_cast<float>(sd.side));
            const ImVec2 t((a.x + b.x) * 0.5f + nx * Theme::px(12.0f), (a.y + b.y) * 0.5f + ny * Theme::px(12.0f));
            char num[12];
            std::snprintf(num, sizeof num, "%d", i + 1);
            widgets::textCentered(ImVec2(t.x - Theme::px(12.0f), t.y - Theme::px(8.0f)), ImVec2(t.x + Theme::px(12.0f), t.y + Theme::px(8.0f)), num,
                                  Theme::px(11.0f), now ? Theme::accent(1.0f) : Theme::ink(used ? Theme::labelAlpha : Theme::idleAlpha * 2.0f));
        }
    }
    if (step >= sides && sides > 0) {
        char t[32];
        std::snprintf(t, sizeof t, "LAP %d", step / sides + 1);
        widgets::textLeft(ImVec2(in.x + Theme::px(8.0f), in.w - Theme::px(24.0f)), ImVec2(in.z, in.w), t, Theme::px(14.0f), Theme::accent(1.0f));
    }
    if (placed == 0)
        widgets::textCentered(ImVec2(in.x, in.y), ImVec2(in.z, in.w), "tap anywhere to place the first octagon", Theme::px(16.0f), Theme::ink(Theme::labelAlpha));
}

void HiveView::drawPanel(ImVec2 pos, ImVec2 size, const HiveState& hv)
{
    const int o = selected;
    const std::size_t k = static_cast<std::size_t>(o);
    char title[48];
    std::snprintf(title, sizeof title, "OCTAGON %d", o + 1);
    const ImVec4 in = widgets::groupBox(pos, size, hv.layout[k].on ? title : "NO OCTAGON");
    if (!hv.layout[k].on) return;
    Theme::AccentScope tint(colourOf(o, 1.0f));
    ImGui::PushID(o);
    const float gap = Theme::px(5.0f), w = in.z - in.x, half = (w - gap) * 0.5f;
    // eight rows at most (BITWISE or MODULO on a synth): as tall as the box lets them be
    const float rowH = std::clamp((in.w - in.y - 7.0f * gap) / 8.0f, Theme::px(24.0f), Theme::px(40.0f));
    float y = in.y;
    const auto left = [&](float yy) { return ImVec2(in.x, yy); };
    const auto right = [&](float yy) { return ImVec2(in.x + half + gap, yy); };
    // which one, MUTE, REMOVE
    {
        float x = in.x;
        int count = 0;
        for (const hive::Cell& c : hv.layout) count += c.on ? 1 : 0;
        const float bw = std::min(rowH, (w - 2.0f * Theme::px(80.0f) - gap * static_cast<float>(count + 2)) / static_cast<float>(std::max(1, count)));
        for (int i = 0; i < hive::maxOctagons; ++i) {
            if (!hv.layout[static_cast<std::size_t>(i)].on) continue;
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            ImGui::PushID(200 + i);
            char n[4];
            std::snprintf(n, sizeof n, "%d", i + 1);
            if (widgets::button("pick", n, ImVec2(bw, rowH), i == o)) selected = i;
            ImGui::PopID();
            x += bw + gap;
        }
        const float bw2 = Theme::px(80.0f);
        Parameter* mute = p(o, "mute");
        ImGui::SetCursorScreenPos(ImVec2(in.z - 2.0f * bw2 - gap, y));
        if (mute && widgets::button("mute", "MUTE", ImVec2(bw2, rowH), mute->boolValue())) mute->set(mute->boolValue() ? 0.0f : 1.0f);
        ImGui::SetCursorScreenPos(ImVec2(in.z - bw2, y));
        if (widgets::button("remove", "REMOVE", ImVec2(bw2, rowH))) p(o, "on")->set(0.0f);
        y += rowH + gap;
    }
    // its clock: with the hive, a division of its own (synced), or a tempo of its own (free)
    optionChoice("clock", p(o, "clock"), "OCTAGON  ->  CLOCK", left(y), ImVec2(half, rowH), "CLOCK ");
    if (hv.voices[k].clock == hive::clockSync)
        optionChoice("sync", p(o, "sync"), "SYNC  ->  A STEP EVERY", right(y), ImVec2(half, rowH), "STEP ");
    else if (hv.voices[k].clock == hive::clockFree)
        intChoice("bpm", p(o, "bpm"), "FREE  ->  ITS OWN TEMPO (A STEP A 16TH)", "%d BPM", right(y), ImVec2(half, rowH));
    else
        widgets::textCentered(right(y), ImVec2(in.z, y + rowH), "with the hive's STEP", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    y += rowH + gap;
    // the generator and its rotation
    optionChoice("algo", p(o, "algo"), "OCTAGON  ->  GENERATOR", left(y), ImVec2(half, rowH));
    intChoice("rotate", p(o, "rotate"), "PATTERN  ->  ROTATE (LATER)", "ROT %d", right(y), ImVec2(half, rowH));
    y += rowH + gap;
    const int algo = hv.gens[k].algorithm;
    switch (algo) {
    case hive::euclid: intChoice("fill", p(o, "fill"), "EUCLID  ->  PULSES", "%d PULSES", left(y), ImVec2(half, rowH)); break;
    case hive::metric: intChoice("fill", p(o, "fill"), "METRIC  ->  THE HEAVIEST STEPS", "TOP %d", left(y), ImVec2(half, rowH)); break;
    case hive::indisp: intChoice("fill", p(o, "fill"), "INDISPENSABILITY  ->  THE MOST INDISPENSABLE", "TOP %d", left(y), ImVec2(half, rowH)); break;
    case hive::bitwise: optionChoice("op", p(o, "op"), "BITWISE  ->  r =", left(y), ImVec2(half, rowH), "r = "); break;
    default: intChoice("fill", p(o, "fill"), "MODULO  ->  A HIT WHILE (i x A) MOD B IS BELOW", "< %d", left(y), ImVec2(half, rowH)); break;
    }
    {
        bool touches = false;
        for (int j = 0; j < 8; j += 2) touches = touches || hive::neighbour(hv.layout, o, j) >= 0;
        optionChoice("logic", p(o, "logic"), touches ? "NEIGHBOURS  ->  LOGIC WITH THEIR PATTERNS (OR-ED)" : "NEIGHBOURS  ->  LOGIC (NONE TOUCH IT)", right(y),
                     ImVec2(half, rowH), touches ? "LOGIC " : "ALONE ");
    }
    y += rowH + gap;
    if (algo == hive::bitwise) {
        intChoice("a", p(o, "a"), "BITWISE  ->  A", "A = %d", left(y), ImVec2(half, rowH));
        intChoice("b", p(o, "b"), "BITWISE  ->  A HIT WHEN r AND B", "AND %d", right(y), ImVec2(half, rowH));
        y += rowH + gap;
    } else if (algo == hive::modulo) {
        intChoice("a", p(o, "a"), "MODULO  ->  i x A", "x %d", left(y), ImVec2(half, rowH));
        intChoice("b", p(o, "b"), "MODULO  ->  MOD B", "MOD %d", right(y), ImVec2(half, rowH));
        y += rowH + gap;
    }
    // where it plays, and how
    if (Parameter* target = p(o, "target")) {
        int t = target->intValue();
        ImGui::SetCursorScreenPos(left(y));
        if (widgets::hiveTargetChoice("target", "OCTAGON  ->  PLAYS", t, ImVec2(half, rowH))) target->set(static_cast<float>(t));
    }
    intChoice("vel", p(o, "vel"), "VELOCITY", "VEL %d", right(y), ImVec2(half, rowH));
    y += rowH + gap;
    percentChoice("accent", p(o, "accent"), "ACCENT  ->  VELOCITY BY EACH STEP'S INDISPENSABILITY", "ACC", left(y), ImVec2(half, rowH));
    int index = 0;
    if (targetKind(hv.voices[k].target, index) == synth) {
        if (Parameter* note = p(o, "note")) {
            static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            int v = note->intValue();
            ImGui::SetCursorScreenPos(right(y));
            if (widgets::choice("note", "NOTE", v, 128, [](int i) { return std::string("NOTE ") + names[i % 12] + std::to_string(i / 12 - 1); }, ImVec2(half, rowH)))
                note->set(static_cast<float>(v));
        }
        y += rowH + gap;
        percentChoice("gate", p(o, "gate"), "GATE  ->  OF THE STEP", "GATE", left(y), ImVec2(half, rowH));
    }
    ImGui::PopID();
}
