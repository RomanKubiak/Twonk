#include "DroneView.hpp"

#include "NOTES/SEQ1601/Seq1601.hpp"

#include "Drone.hpp"
#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "CONTROL/QwiicDevices.hpp"
#include "ThermalPicture.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

/// @file DroneView.cpp
/// @brief The DRONE page (DroneView.hpp).

namespace {
std::string valueKey(int k)
{
    std::string key = Drone::valueName(k);
    for (char& ch : key) ch = ch == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return key;
}
}  // namespace

DroneView::DroneView(Engine& engine, Parameters& params)
    : engine(engine), params(params), swarmPanel(engine, params), partialsPanel(engine, params)
{
    if (std::getenv("TWONK_DRONE_SWARM")) shown = Engine::droneCount;   // open on the SWARM (screenshots)
    if (std::getenv("TWONK_DRONE_PARTIALS")) shown = Engine::droneCount + 1;
}

void DroneView::setThermal(QwiicDevices* q, std::function<void(int)> turned)
{
    qwiic = q;
    thermalTurned = std::move(turned);
    partialsPanel.setThermal(q);
}

void DroneView::drawThermal(float from, float right, float top, float side)
{
    if (right - side < from + Theme::px(60.0f) || !qwiic || !qwiic->picture(thermalShown, thermalSeen)) return;
    const ImVec2 at(right - side, top);
    ImGui::SetCursorScreenPos(at);
    if (ImGui::InvisibleButton("thermal", ImVec2(side, side))) {   // turned, then mirrored and turned
        qwiic->setWay(qwiic->way() + 1);
        if (thermalTurned) thermalTurned(qwiic->way());
    }
    thermal::draw(thermalShown, at, side);
    ImGui::GetWindowDrawList()->AddRect(at, ImVec2(at.x + side, at.y + side), Theme::ink(Theme::outlineAlpha), 0.0f, 1.0f);
    char text[16];
    std::snprintf(text, sizeof text, "%.1f\xc2\xb0", static_cast<double>(*std::max_element(thermalShown.begin(), thermalShown.end())));
    const float size = Theme::px(14.0f);
    const ImVec2 ts = widgets::textSize(text, size);
    widgets::text(ImVec2(at.x - ts.x - Theme::px(8.0f), top), text, size, Theme::ink(Theme::textAlpha));
}

Parameter* DroneView::p(const std::string& suffix) const
{
    return params.find("drone." + std::to_string(shown + 1) + "." + suffix);
}

void DroneView::choice(const char* id, const std::string& suffix, const char* title, ImVec2 pos, float width, float height)
{
    Parameter* q = p(suffix);
    if (!q) return;
    int v = q->intValue();
    const auto& names = q->options();
    ImGui::SetCursorScreenPos(pos);
    if (names.empty()) {
        if (widgets::choiceRange(id, title, v, static_cast<int>(q->min()), static_cast<int>(q->max()), "%d VOICES", ImVec2(width, height)))
            q->set(static_cast<float>(v));
        return;
    }
    if (widgets::choice(id, title, v, static_cast<int>(names.size()), [&names](int i) { return names[static_cast<std::size_t>(i)]; }, ImVec2(width, height)))
        q->set(static_cast<float>(v));
}

void DroneView::draw(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(6.0f), gap = Theme::px(6.0f), rowH = Theme::px(40.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);
    const float inner = size.x - 2.0f * pad;
    ImGui::PushID(shown);
    // which drone, on, its mode and source
    float x = at.x;
    for (int i = 0; i <= Engine::droneCount + 1; ++i) {   // the grain drone, the SWARM, PARTIALS
        ImGui::SetCursorScreenPos(ImVec2(x, at.y));
        ImGui::PushID(100 + i);
        const char* name = i < Engine::droneCount ? "DRONE" : i == Engine::droneCount ? "SWARMATRON" : "PARTIALS";
        if (widgets::button("which", name, ImVec2(Theme::px(150.0f), rowH), shown == i)) shown = i;
        ImGui::PopID();
        x += Theme::px(150.0f) + gap;
    }
    x += gap;
    if (shown == Engine::droneCount + 1) {   // PARTIALS: its panel fills the page
        const float top = at.y + rowH + gap;
        partialsPanel.draw(ImVec2(at.x, top), ImVec2(inner, pos.y + size.y - pad - top));
        drawThermal(at.x + Theme::px(680.0f), at.x + inner, at.y, rowH * 2.0f);   // down to its panel's top
        ImGui::PopID();
        return;
    }
    if (shown >= Engine::droneCount) {   // the SWARM: its front panel fills the page (its key is its ON)
        const float top = at.y + rowH + gap;
        swarmPanel.draw(ImVec2(at.x, top), ImVec2(inner, pos.y + size.y - pad - top));
        drawThermal(x, at.x + inner, at.y, rowH);
        ImGui::PopID();
        return;
    }
    if (Parameter* on = p("on")) {
        ImGui::SetCursorScreenPos(ImVec2(x, at.y));
        if (widgets::button("on", on->boolValue() ? "ON" : "OFF", ImVec2(Theme::px(80.0f), rowH), on->boolValue())) on->set(on->boolValue() ? 0.0f : 1.0f);
        x += Theme::px(80.0f) + gap;
    }
    choice("mode", "mode", "DRONE  ->  MODE", ImVec2(x, at.y), Theme::px(170.0f), rowH);
    x += Theme::px(170.0f) + gap;
    // the source: NONE, the tables, and the loops that are there (by their names)
    if (Parameter* src = p("src")) {
        std::vector<std::pair<int, std::string>> options = {{0, "NONE"}};
        for (int k = 0; k < Drone::builtinCount; ++k) options.push_back({k + 1, std::string("TABLE: ") + Drone::builtinName(k)});
        for (int r = 0; r < Looper::maxRacks; ++r) {
            if (!engine.looper().rackActive(r)) continue;
            const auto list = engine.looper().loops(r);
            for (int l = 0; l < static_cast<int>(list.size()) && l < 16; ++l) {
                char t[96];
                const double secs = static_cast<double>(list[static_cast<std::size_t>(l)]->frames()) / std::max(1u, engine.looper().rate());
                std::snprintf(t, sizeof t, "RACK %d: %s (%.1fs)", r + 1, list[static_cast<std::size_t>(l)]->name.c_str(), secs);
                options.push_back({Drone::builtinCount + 1 + r * 16 + l, t});
            }
        }
        const int liveIndex = static_cast<int>(src->options().size()) - 1;
        options.push_back({liveIndex, "LIVE INPUT (the last 8 s)"});
        int pick = 0;
        bool found = false;
        for (std::size_t i = 0; i < options.size(); ++i)
            if (options[i].first == src->intValue()) pick = static_cast<int>(i), found = true;
        if (!found) options.push_back({src->intValue(), "(" + src->options()[static_cast<std::size_t>(src->intValue())] + " - EMPTY)"}), pick = static_cast<int>(options.size()) - 1;
        ImGui::SetCursorScreenPos(ImVec2(x, at.y));
        const float sw = Theme::px(360.0f);
        if (widgets::choice("src", "DRONE  ->  SOURCE", pick, static_cast<int>(options.size()),
                            [&options](int i) { return options[static_cast<std::size_t>(i)].second; }, ImVec2(sw, rowH)))
            src->set(static_cast<float>(options[static_cast<std::size_t>(pick)].first));
        x += sw + gap;
    }
    const bool table = p("mode") && p("mode")->intValue() == Drone::wavetable;
    if (table) {
        choice("frame", "frame", "WAVETABLE  ->  FRAME SIZE", ImVec2(x, at.y), Theme::px(140.0f), rowH);
        x += Theme::px(140.0f) + gap;
    }
    // the second row: the chord, the scan, the grains' shape
    const float y2 = at.y + rowH + gap, firstEnd = x;
    x = at.x;
    choice("chord", "chord", "DRONE  ->  CHORD", ImVec2(x, y2), Theme::px(180.0f), rowH);
    x += Theme::px(180.0f) + gap;
    choice("voices", "voices", "DRONE  ->  VOICES", ImVec2(x, y2), Theme::px(150.0f), rowH);
    x += Theme::px(150.0f) + gap;
    choice("scanmode", "scanmode", "DRONE  ->  SCAN", ImVec2(x, y2), Theme::px(180.0f), rowH);
    x += Theme::px(180.0f) + gap;
    if (Parameter* s = p("sync")) {
        ImGui::SetCursorScreenPos(ImVec2(x, y2));
        if (widgets::button("sync", "SYNC", ImVec2(Theme::px(80.0f), rowH), s->boolValue())) s->set(s->boolValue() ? 0.0f : 1.0f);
        x += Theme::px(80.0f) + gap;
        if (s->boolValue()) {
            choice("div", "div", "SCAN  ->  ACROSS THE SOURCE IN", ImVec2(x, y2), Theme::px(140.0f), rowH);
            x += Theme::px(140.0f) + gap;
        }
    }
    // KEYS: notes (the 1601's DRONE outputs, a track or the ROLL on the DRONE MIDI destination) play it
    if (Parameter* k = p("keys")) {
        ImGui::SetCursorScreenPos(ImVec2(x, y2));
        const int held = engine.drone(shown).heldNote();
        char label[24];
        static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        if (k->boolValue() && held >= 0) std::snprintf(label, sizeof label, "KEYS  %s%d", names[held % 12], held / 12 - 1);
        else std::snprintf(label, sizeof label, "KEYS");
        if (widgets::button("keys", label, ImVec2(Theme::px(120.0f), rowH), k->boolValue())) k->set(k->boolValue() ? 0.0f : 1.0f);
        x += Theme::px(120.0f) + gap;
    }
    if (!table) {
        choice("window", "window", "GRAINS  ->  WINDOW", ImVec2(x, y2), Theme::px(160.0f), rowH);
        x += Theme::px(160.0f) + gap;
        choice("quantize", "quantize", "GRAINS  ->  PITCH QUANTIZE", ImVec2(x, y2), Theme::px(200.0f), rowH);
        x += Theme::px(200.0f) + gap;
    }
    drawThermal(std::max(x, firstEnd), at.x + inner, at.y, y2 + rowH - at.y);
    const float top = y2 + rowH + gap * 2.0f;
    const float knobsH = std::min(Theme::px(300.0f), (pos.y + size.y - pad - top) * 0.45f);
    drawSource(ImVec2(at.x, top), ImVec2(inner, pos.y + size.y - pad - top - knobsH - gap));
    drawKnobs(ImVec2(at.x, pos.y + size.y - pad - knobsH), ImVec2(inner, knobsH));
    ImGui::PopID();
}

void DroneView::gestures(const ImVec4& in)
{
    Parameter* position = p("v.position");
    Parameter* scatter = p("v.scatter");
    Parameter* grainSize = p("v.size");
    if (!position || !scatter || !grainSize) return;
    const ImVec2 size(in.z - in.x, in.w - in.y);
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    ImGui::InvisibleButton("gesture", size);
    const bool active = ImGui::IsItemActive();
    const widgets::touch::Finger* second = widgets::touch::drag();   // a second finger on it: a pinch
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsItemActivated()) {
        dragFrom = position->value();
        sizeFrom = grainSize->value();
        pressAt = io.MousePos;
        moved = pinching = false;
    }
    // the scan is where POSITION and the scan's own travel put it: a tap moves it to the finger
    const float travel = engine.drone(shown).scanShown() - position->value();
    if (active && second) {   // two fingers: SCATTER follows how far apart they are
        const float dx = io.MousePos.x - second->pos.x, dy = io.MousePos.y - second->pos.y;
        const float d = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
        if (!pinching) {
            pinching = true;
            pinchFrom = std::max(Theme::px(20.0f), d);
            scatterFrom = scatter->value();
        }
        // the spread grains cover is SCATTER squared: it scales with the fingers' distance
        const float spread = std::max(scatterFrom * scatterFrom, 0.002f) * (d / pinchFrom);
        scatter->set(std::clamp(std::sqrt(spread), 0.0f, 1.0f));
        moved = true;
    } else if (active) {   // one finger: POSITION follows it across, from where it was
        if (pinching) {   // the second finger lifted: carry on dragging from here
            pinching = false;
            dragFrom = position->value();
            sizeFrom = grainSize->value();
            pressAt = io.MousePos;
        }
        const float dx = io.MousePos.x - pressAt.x, dy = io.MousePos.y - pressAt.y;
        if (std::fabs(dx) > Theme::px(6.0f) || std::fabs(dy) > Theme::px(6.0f)) moved = true;
        if (moved) {
            float v = dragFrom + dx / size.x;   // across: POSITION
            v -= std::floor(v);
            position->set(v);
            grainSize->set(std::clamp(sizeFrom - dy / size.y, 0.0f, 1.0f));   // up: longer grains, down: shorter
        }
    }
    if (ImGui::IsItemDeactivated() && !moved) {   // a tap: the scan to there
        float v = (pressAt.x - in.x) / size.x - travel;
        v -= std::floor(v);
        position->set(v);
    }
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f)   // a mouse: the wheel for SCATTER
        scatter->set(std::clamp(scatter->value() + io.MouseWheel * 0.03f, 0.0f, 1.0f));
    if (active && moved && !pinching) {   // what the drag is doing, while it does it
        const std::string text = "SIZE  " + Drone::valueText(Drone::size, grainSize->value());
        widgets::textCentered(ImVec2(in.x, in.y), ImVec2(in.z, in.y + Theme::px(40.0f)), text.c_str(), Theme::px(18.0f), Theme::accent(1.0f));
    }
    if (pinching) {
        const std::string text = "SCATTER  " + Drone::valueText(Drone::scatter, scatter->value());
        widgets::textCentered(ImVec2(in.x, in.y), ImVec2(in.z, in.y + Theme::px(40.0f)), text.c_str(), Theme::px(18.0f), Theme::accent(1.0f));
    }
}

void DroneView::drawSource(ImVec2 pos, ImVec2 size)
{
    Drone& d = engine.drone(shown);
    const Drone::Source* src = d.currentSource();
    const bool table = p("mode") && p("mode")->intValue() == Drone::wavetable && !d.live.load();
    if (d.live.load()) {   // the live input's ring, oldest at the left, now at the right
        const ImVec4 in = widgets::groupBox(pos, size, "LIVE INPUT  -  the last 8 seconds, now at the right (FREEZE holds it)");
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(in.x, in.y), ImVec2(in.z, in.w), Theme::ink(Theme::idleAlpha * 0.9f), Theme::px(6.0f));
        gestures(in);
        std::size_t n = 0, w = 0;
        const float* ring = d.liveRing(n, w);
        const int cols = std::max(1, static_cast<int>(in.z - in.x));
        const float mid = (in.y + in.w) * 0.5f, half = (in.w - in.y) * 0.45f;
        for (int c = 0; c < cols && n > 0; ++c) {
            const std::size_t a = n * static_cast<std::size_t>(c) / static_cast<std::size_t>(cols), b = n * static_cast<std::size_t>(c + 1) / static_cast<std::size_t>(cols);
            float peak = 0.0f;
            for (std::size_t i = a; i < b; i += std::max<std::size_t>(1, (b - a) / 48)) peak = std::max(peak, std::fabs(ring[(w + i) % n]));
            const float h = std::min(1.0f, peak) * half;
            dl->AddLine(ImVec2(in.x + c, mid - h), ImVec2(in.x + c, mid + h + 1.0f), Theme::ink(Theme::outlineAlpha));
        }
        const float scan = d.scanShown(), sx = in.x + (in.z - in.x) * scan;
        const float scatter = p("v.scatter") ? p("v.scatter")->value() : 0.0f, sw = 0.5f * scatter * scatter * (in.z - in.x);
        dl->AddRectFilled(ImVec2(std::max(in.x, sx - sw), in.y), ImVec2(std::min(in.z, sx + sw), in.w), Theme::accent(0.12f));
        dl->AddLine(ImVec2(sx, in.y), ImVec2(sx, in.w), Theme::accent(1.0f), Theme::px(2.0f));
        std::array<float, 64> where{}, age{};
        const int g = d.grainsShown(where, age);
        for (int i = 0; i < g; ++i) {
            const float gx = in.x + (in.z - in.x) * std::clamp(where[static_cast<std::size_t>(i)], 0.0f, 1.0f);
            const float gy = in.y + (in.w - in.y) * (0.1f + 0.8f * age[static_cast<std::size_t>(i)]);
            const float fade = std::sin(3.14159265f * age[static_cast<std::size_t>(i)]);
            dl->AddCircleFilled(ImVec2(gx, gy), Theme::px(3.0f) + Theme::px(3.0f) * fade, Theme::accent(0.35f + 0.6f * fade));
        }
        return;
    }
    const ImVec4 in = widgets::groupBox(pos, size, src ? (std::string(table ? "WAVETABLE  -  " : "GRAINS  -  ") + src->name).c_str() : "NO SOURCE");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(in.x, in.y), ImVec2(in.z, in.w), Theme::ink(Theme::idleAlpha * 0.9f), Theme::px(6.0f));
    if (!src) {
        widgets::textCentered(ImVec2(in.x, in.y), ImVec2(in.z, in.w), "pick a table, or a loop recorded or loaded on the LOOP page", Theme::px(14.0f),
                              Theme::ink(Theme::labelAlpha));
        return;
    }
    gestures(in);
    const float scan = d.scanShown();
    if (!table) {
        // the recording, its peaks across the width
        const std::size_t len = src->length();
        const float* l = src->l();
        const int cols = std::max(1, static_cast<int>(in.z - in.x));
        const float mid = (in.y + in.w) * 0.5f, half = (in.w - in.y) * 0.45f;
        for (int c = 0; c < cols && len > 0; ++c) {
            const std::size_t a = len * static_cast<std::size_t>(c) / static_cast<std::size_t>(cols), b = std::max(a + 1, len * static_cast<std::size_t>(c + 1) / static_cast<std::size_t>(cols));
            float peak = 0.0f;
            for (std::size_t i = a; i < b && i < len; i += std::max<std::size_t>(1, (b - a) / 64)) peak = std::max(peak, std::fabs(l[i]));
            const float h = std::min(1.0f, peak) * half;
            dl->AddLine(ImVec2(in.x + c, mid - h), ImVec2(in.x + c, mid + h + 1.0f), Theme::ink(Theme::outlineAlpha));
        }
        // the stretch SCATTER spreads the grains over, the scan, and the grains as they sound
        const float scatter = p("v.scatter") ? p("v.scatter")->value() : 0.0f;
        const float w = 0.5f * scatter * scatter;
        const float sx = in.x + (in.z - in.x) * scan;
        for (const float off : {-1.0f, 0.0f, 1.0f}) {   // wrapped round the ends
            const float a = in.x + (in.z - in.x) * (scan - w + off), b = in.x + (in.z - in.x) * (scan + w + off);
            if (b > in.x && a < in.z) dl->AddRectFilled(ImVec2(std::max(a, in.x), in.y), ImVec2(std::min(b, in.z), in.w), Theme::accent(0.12f));
        }
        dl->AddLine(ImVec2(sx, in.y), ImVec2(sx, in.w), Theme::accent(1.0f), Theme::px(2.0f));
        std::array<float, 64> where{}, age{};
        const int n = d.grainsShown(where, age);
        for (int i = 0; i < n; ++i) {
            const float gx = in.x + (in.z - in.x) * std::clamp(where[static_cast<std::size_t>(i)], 0.0f, 1.0f);
            const float gy = in.y + (in.w - in.y) * (0.1f + 0.8f * age[static_cast<std::size_t>(i)]);   // falling as they age
            const float fade = std::sin(3.14159265f * age[static_cast<std::size_t>(i)]);
            dl->AddCircleFilled(ImVec2(gx, gy), Theme::px(3.0f) + Theme::px(3.0f) * fade, Theme::accent(0.35f + 0.6f * fade));
        }
    } else {
        // the frames stacked back to front, the playing one bright and drawn large in front
        const int frames = src->frames, frame = src->frame;
        if (frames <= 0 || src->table.empty()) return;
        const int rows = std::min(frames, 24);
        const float depth = (in.w - in.y) * 0.35f, slant = (in.z - in.x) * 0.12f;
        const auto drawFrame = [&](int f, float y0, float x0, float w, float h, ImU32 col, float thick) {
            const float* s = src->table.data() + static_cast<std::size_t>(f) * Drone::Source::levels * frame;
            ImVec2 pts[129];
            for (int i = 0; i <= 128; ++i) pts[i] = ImVec2(x0 + w * static_cast<float>(i) / 128.0f, y0 - h * s[std::min(frame - 1, i * frame / 128)]);
            dl->AddPolyline(pts, 129, col, thick);
        };
        for (int r = rows - 1; r >= 0; --r) {
            const int f = r * (frames - 1) / std::max(1, rows - 1);
            const float k = static_cast<float>(r) / std::max(1, rows - 1);
            drawFrame(f, in.y + depth * 0.4f + depth * (1.0f - k) * 0.9f, in.x + slant * (1.0f - k) + Theme::px(10.0f), (in.z - in.x) * 0.55f,
                      depth * 0.25f, Theme::ink(Theme::outlineAlpha), 1.0f);
        }
        const int now = std::clamp(static_cast<int>(scan * static_cast<float>(frames - 1) + 0.5f), 0, frames - 1);
        drawFrame(now, in.y + (in.w - in.y) * 0.72f, in.x + Theme::px(10.0f), in.z - in.x - Theme::px(20.0f), (in.w - in.y) * 0.22f, Theme::accent(1.0f), Theme::px(2.5f));
        char t[48];
        std::snprintf(t, sizeof t, "FRAME %d / %d", now + 1, frames);
        widgets::textLeft(ImVec2(in.z - Theme::px(160.0f), in.y + Theme::px(6.0f)), ImVec2(in.z, in.y + Theme::px(24.0f)), t, Theme::px(12.0f),
                          Theme::ink(Theme::labelAlpha));
    }
}

void DroneView::drawKnobs(ImVec2 pos, ImVec2 size)
{
    const bool table = p("mode") && p("mode")->intValue() == Drone::wavetable;
    // the values that mean something in this mode, in two rows
    std::vector<int> list = table ? std::vector<int>{Drone::position, Drone::scan, Drone::scatter, Drone::note, Drone::detune, Drone::stereo, Drone::tone,
                                                      Drone::level, Drone::attack, Drone::release}
                                  : std::vector<int>{Drone::position, Drone::scan, Drone::scatter, Drone::size, Drone::density, Drone::jitter,
                                                     Drone::pitchSpread, Drone::reverse, Drone::skew, Drone::note, Drone::detune, Drone::stereo,
                                                     Drone::tone, Drone::level, Drone::attack, Drone::release};
    const ImVec4 in = widgets::groupBox(pos, size, table ? "WAVETABLE  -  SCATTER spreads the voices across the frames" : "GRAINS");
    const int perRow = static_cast<int>((list.size() + 1) / 2);
    const float kw = std::min(Theme::px(120.0f), (in.z - in.x) / static_cast<float>(perRow));
    const float kh = (in.w - in.y) * 0.5f;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const int k = list[i];
        Parameter* q = p("v." + valueKey(k));
        if (!q) continue;
        const int row = static_cast<int>(i) / perRow, col = static_cast<int>(i) % perRow;
        float t = q->normalized();
        const std::string text = Drone::valueText(k, q->value());
        ImGui::SetCursorScreenPos(ImVec2(in.x + static_cast<float>(col) * kw, in.y + static_cast<float>(row) * kh));
        ImGui::PushID(k);
        if (widgets::knob("v", ImVec2(kw, kh), &t, Drone::valueName(k), text.c_str(), widgets::KnobStyle::dark, false)) q->setNormalized(t);
        ImGui::PopID();
    }
}

View::LiveTarget DroneView::liveTarget() const
{
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    t.target = shown < Engine::droneCount ? Seq1601::drone1 + shown : shown == Engine::droneCount ? Seq1601::drone2 : Seq1601::partials;
    return t;
}
