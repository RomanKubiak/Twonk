#include "CoreModView.hpp"

#include "CELLS/CellRack.hpp"

#include "MIXER/ChannelMixer.hpp"
#include "MIXER/Effects.hpp"
#include "AUDIO/Engine.hpp"
#include "ModEngine.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "TRANSPORT/Transport.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file CoreModView.cpp
/// @brief The MOD page drawn.

namespace {

std::string lfoKey(int i) { return "mod.lfo." + std::to_string(i + 1); }
std::string envKey(int i) { return "mod.env." + std::to_string(i + 1); }
std::string routeKey(int i) { return "mod.route." + std::to_string(i + 1); }
float lfoHz(float v) { return 0.01f * std::pow(200000.0f, v); }        // 0.01 Hz .. 2 kHz
float stageSeconds(float v) { return 0.001f * std::pow(10000.0f, v); } // 1 ms .. 10 s

std::string hzText(float hz)
{
    char t[24];
    if (hz >= 1000.0f) std::snprintf(t, sizeof t, "%.2fkHz", hz / 1000.0f);
    else if (hz >= 10.0f) std::snprintf(t, sizeof t, "%.1fHz", hz);
    else std::snprintf(t, sizeof t, "%.2fHz", hz);
    return t;
}

std::string secondsText(float s)
{
    char t[24];
    if (s < 1.0f) std::snprintf(t, sizeof t, "%.0fms", s * 1000.0f);
    else std::snprintf(t, sizeof t, "%.2fs", s);
    return t;
}

/// @brief A slot's owner as the screens call it: "TRK 4", "303-1", "LOOP 2", "IN 1", "BUS A"...
std::string ownerName(const std::string& owner)
{
    const std::size_t dot = owner.find('.');
    const std::string kind = owner.substr(0, dot), n = dot == std::string::npos ? "" : owner.substr(dot + 1);
    if (kind == "track") return "TRK " + std::to_string(std::atoi(n.c_str()) + 1);
    if (kind == "tb303") return "303-" + n;
    if (kind == "loop") return "LOOP " + n;
    if (kind == "chip") return "CHIP " + n;
    if (kind == "in") return "IN " + n;
    if (kind == "bus") return "BUS " + std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(n[0]))));
    if (kind == "drone") return "DRONE " + n;
    if (kind == "input") return "INPUT";
    if (kind == "master") return "MASTER";
    for (int t = 0; t < ChannelMixer::trackCount; ++t)   // a synth's, a drum machine's output, a group
        if (mixerTrackOwner(t) == owner) return ChannelMixer::trackName(t);
    return owner;
}

/// @brief The shape of an LFO over one cycle, for drawing (the random ones as a fixed pattern).
float shapeAt(int shape, float p, float width)
{
    switch (shape) {
    case ModEngine::sine: return std::sin(6.2831853f * p);
    case ModEngine::triangle: return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
    case ModEngine::sawUp: return 2.0f * p - 1.0f;
    case ModEngine::sawDown: return 1.0f - 2.0f * p;
    case ModEngine::square: return p < 0.5f ? 1.0f : -1.0f;
    case ModEngine::pulse: return p < width ? 1.0f : -1.0f;
    case ModEngine::sampleHold: {
        static const float steps[8] = {0.6f, -0.3f, 0.9f, -0.8f, 0.1f, 0.5f, -0.6f, -0.1f};
        return steps[std::min(7, static_cast<int>(p * 8.0f))];
    }
    default: {   // smooth random: the same points, eased between
        static const float pts[9] = {0.6f, -0.3f, 0.9f, -0.8f, 0.1f, 0.5f, -0.6f, -0.1f, 0.6f};
        const float x = p * 8.0f;
        const int i = std::min(7, static_cast<int>(x));
        const float f = x - static_cast<float>(i);
        return pts[i] + (pts[i + 1] - pts[i]) * (0.5f - 0.5f * std::cos(3.14159265f * f));
    }
    }
}

}  // namespace

Parameter* CoreModView::p(const std::string& id) const { return params.find(id); }

void CoreModView::knob(const char* id, const std::string& param, const char* label, const std::string& text, ImVec2 pos, ImVec2 size)
{
    Parameter* q = p(param);
    if (!q) return;
    float t = q->normalized();
    ImGui::SetCursorScreenPos(pos);
    if (widgets::knob(id, size, &t, label, text.c_str(), widgets::KnobStyle::dark, false)) q->setNormalized(t);
}

void CoreModView::toggle(const char* id, const std::string& param, const char* label, ImVec2 pos, ImVec2 size)
{
    Parameter* q = p(param);
    if (!q) return;
    ImGui::SetCursorScreenPos(pos);
    if (widgets::button(id, label, size, q->boolValue())) q->set(q->boolValue() ? 0.0f : 1.0f);
}

std::vector<CoreModView::Target> CoreModView::targets() const
{
    std::vector<Target> list;
    // an owner's inserts with an effect in, then its channel strip's EQ and compressor while on
    const auto add = [&](const std::string& owner, int firstSlot, int stripOwner) {
        for (int i = 0; i < ChannelMixer::insertCount; ++i) {
            const Parameter* type = p(owner + ".fx" + std::to_string(i + 1) + ".type");
            if (!type || type->intValue() == fx::none) continue;
            list.push_back({firstSlot + i, ownerName(owner) + " FX" + std::to_string(i + 1) + " " + fx::typeInfo(type->intValue()).name, type->intValue()});
        }
        if (stripOwner < 0) return;
        static const char* const stages[2] = {"eq", "comp"};
        for (int stage = 0; stage < 2; ++stage) {
            const Parameter* on = p(owner + "." + stages[stage] + ".on");
            if (!on || !on->boolValue()) continue;
            const int slot = ChannelMixer::stripSlot(stripOwner, stage);
            list.push_back({slot, ownerName(owner) + (stage == 0 ? " STRIP EQ" : " STRIP COMP"), ChannelMixer::stripType(slot)});
        }
    };
    for (int t = 0; t < ChannelMixer::trackCount; ++t) add(mixerTrackOwner(t), ChannelMixer::trackSlot(t, 0), ChannelMixer::trackStripOwner(t));
    for (int b = 0; b < ChannelMixer::busCount; ++b) add(std::string("bus.") + static_cast<char>('a' + b), ChannelMixer::busSlot(b, 0), b);
    add("master", ChannelMixer::masterSlot(0), ChannelMixer::busCount);
    add("input", ChannelMixer::inputSlot(0), -1);
    for (int i = 0; i < Engine::droneCount; ++i)   // the drones, past the effect slots
        list.push_back({ChannelMixer::slotCount + i, "DRONE " + std::to_string(i + 1), -1 - i});
    for (int m = 0; m < drm::machines; ++m)   // and the drum machines
        if (drm::here(m)) list.push_back({CellRack::polySlot(CellRack::polyCount + m), std::string(drm::list[m].name), CellRack::machineType(m)});
    if (e99::now().here) list.push_back({CellRack::polySlot(CellRack::rack99), std::string(e99::name) + " RACK", CellRack::rackType});   // the modular rack
    for (int i = 0; i < CellRack::polyCount; ++i)   // and the POLY page's synths
        if (const Parameter* synth = p(synths::owner(synths::poly, i) + ".synth"); synth && synth->intValue() > 0)
            list.push_back({CellRack::polySlot(i), std::string("POLY ") + synths::name(synths::poly, i), CellRack::polyType(synth->intValue())});
    return list;
}

void CoreModView::draw(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(6.0f), gap = Theme::px(8.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);
    const ImVec2 room(size.x - 2.0f * pad, size.y - 2.0f * pad);
    const float listW = Theme::px(230.0f);
    const float routesH = std::min(room.y * 0.42f, Theme::px(400.0f));
    drawSources(at, ImVec2(listW, room.y - routesH - gap));
    const ImVec2 editPos(at.x + listW + gap, at.y), editSize(room.x - listW - gap, room.y - routesH - gap);
    if (selected < ModEngine::lfoCount) drawLfo(selected, editPos, editSize);
    else drawEnv(selected - ModEngine::lfoCount, editPos, editSize);
    drawRoutes(ImVec2(at.x, at.y + room.y - routesH), ImVec2(room.x, routesH));
}

void CoreModView::drawSources(ImVec2 pos, ImVec2 size)
{
    const ImVec4 in = widgets::groupBox(pos, size, "SOURCES");
    const float gap = Theme::px(5.0f);
    const float h = (in.w - in.y - gap * static_cast<float>(ModEngine::sourceCount - 1)) / static_cast<float>(ModEngine::sourceCount);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ModEngine& mods = engine.mods();
    for (int s = 0; s < ModEngine::sourceCount; ++s) {
        const bool isLfo = s < ModEngine::lfoCount;
        char name[16];
        std::snprintf(name, sizeof name, isLfo ? "LFO %d" : "ENV %d", isLfo ? s + 1 : s - ModEngine::lfoCount + 1);
        const float y = in.y + static_cast<float>(s) * (h + gap);
        ImGui::SetCursorScreenPos(ImVec2(in.x, y));
        ImGui::PushID(s);
        if (widgets::button("src", "", ImVec2(in.z - in.x, h), selected == s)) selected = s;
        ImGui::PopID();
        widgets::textLeft(ImVec2(in.x + Theme::px(10.0f), y), ImVec2(in.x + Theme::px(80.0f), y + h), name, Theme::px(14.0f),
                          selected == s ? Theme::onEnabled() : Theme::ink(Theme::textAlpha));
        // what it does now: a bar from the middle (an LFO) or the bottom (an envelope)
        const float v = mods.value(s);
        const float bx0 = in.x + Theme::px(84.0f), bx1 = in.z - Theme::px(10.0f), by0 = y + h * 0.3f, by1 = y + h * 0.7f;
        d->AddRectFilled(ImVec2(bx0, by0), ImVec2(bx1, by1), Theme::ink(Theme::idleAlpha * 2.0f), Theme::px(3.0f));
        const float unipolar = isLfo && p(lfoKey(s) + ".uni") && p(lfoKey(s) + ".uni")->boolValue();
        const float from = isLfo && !unipolar ? 0.5f : 0.0f;
        const float to = isLfo && !unipolar ? 0.5f + 0.5f * std::clamp(v, -1.0f, 1.0f) : std::clamp(v, 0.0f, 1.0f);
        d->AddRectFilled(ImVec2(bx0 + (bx1 - bx0) * std::min(from, to), by0), ImVec2(bx0 + (bx1 - bx0) * std::max(from, to), by1),
                         Theme::accent(1.0f), Theme::px(3.0f));
    }
}

void CoreModView::drawLfo(int index, ImVec2 pos, ImVec2 size)
{
    const std::string k = lfoKey(index);
    char title[16];
    std::snprintf(title, sizeof title, "LFO %d", index + 1);
    const ImVec4 in = widgets::groupBox(pos, size, title);
    const float gap = Theme::px(8.0f), rowH = Theme::px(40.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::PushID(index);
    // the controls: its shape, synced or free, which way, from where
    float x = in.x;
    {
        int shape = p(k + ".shape") ? p(k + ".shape")->intValue() : 0;
        ImGui::SetCursorScreenPos(ImVec2(x, in.y));
        if (widgets::choice("shape", "LFO  ->  SHAPE", shape, ModEngine::shapeCount, [](int i) { return std::string(ModEngine::shapeName(i)); },
                            ImVec2(Theme::px(220.0f), rowH)) && p(k + ".shape"))
            p(k + ".shape")->set(static_cast<float>(shape));
        x += Theme::px(220.0f) + gap;
    }
    toggle("sync", k + ".sync", "SYNC", ImVec2(x, in.y), ImVec2(Theme::px(100.0f), rowH));
    x += Theme::px(100.0f) + gap;
    toggle("uni", k + ".uni", "UNIPOLAR", ImVec2(x, in.y), ImVec2(Theme::px(130.0f), rowH));
    x += Theme::px(130.0f) + gap;
    toggle("retrig", k + ".retrig", "RETRIG ON PLAY", ImVec2(x, in.y), ImVec2(Theme::px(170.0f), rowH));

    // its cycle, drawn, and where it is in it
    const float graphTop = in.y + rowH + gap;
    const float knobsH = Theme::px(118.0f);
    const ImVec2 g0(in.x, graphTop), g1(in.z, in.w - knobsH - gap);
    d->AddRectFilled(g0, g1, Theme::ink(Theme::idleAlpha * 0.9f), Theme::px(6.0f));
    const int shape = p(k + ".shape") ? p(k + ".shape")->intValue() : 0;
    const float width = p(k + ".width") ? p(k + ".width")->value() : 0.5f;
    const float mid = (g0.y + g1.y) * 0.5f, amp = (g1.y - g0.y) * 0.42f;
    d->AddLine(ImVec2(g0.x, mid), ImVec2(g1.x, mid), Theme::ink(Theme::outlineAlpha), 1.0f);
    constexpr int points = 200;
    ImVec2 line[points + 1];
    for (int i = 0; i <= points; ++i) {
        const float ph = static_cast<float>(i) / points;
        line[i] = ImVec2(g0.x + Theme::px(10.0f) + (g1.x - g0.x - Theme::px(20.0f)) * ph, mid - amp * shapeAt(shape, ph, width));
    }
    d->AddPolyline(line, points + 1, Theme::accent(1.0f), Theme::px(2.0f));
    const float ph = engine.mods().lfoPhase(index);
    const float px = g0.x + Theme::px(10.0f) + (g1.x - g0.x - Theme::px(20.0f)) * ph;
    d->AddLine(ImVec2(px, g0.y + Theme::px(6.0f)), ImVec2(px, g1.y - Theme::px(6.0f)), Theme::ink(Theme::labelAlpha), 1.0f);
    d->AddCircleFilled(ImVec2(px, mid - amp * shapeAt(shape, ph, width)), Theme::px(6.0f), Theme::accent(1.0f));

    // its rate (or note value), phase and width
    const float ky = in.w - knobsH;
    const float kw = Theme::px(110.0f);
    x = in.x;
    const bool sync = p(k + ".sync") && p(k + ".sync")->boolValue();
    if (sync) {
        int div = p(k + ".div") ? p(k + ".div")->intValue() : 9;
        ImGui::SetCursorScreenPos(ImVec2(x, ky + knobsH * 0.3f));
        if (widgets::choice("div", "LFO  ->  CYCLE", div, ModEngine::divisionCount, [](int i) { return std::string(ModEngine::divisionName(i)); },
                            ImVec2(Theme::px(200.0f), rowH)) && p(k + ".div"))
            p(k + ".div")->set(static_cast<float>(div));
        x += Theme::px(200.0f) + gap;
    } else {
        knob("rate", k + ".rate", "RATE", hzText(lfoHz(p(k + ".rate") ? p(k + ".rate")->value() : 0.4f)), ImVec2(x, ky), ImVec2(kw, knobsH));
        x += kw + gap;
    }
    char text[16];
    std::snprintf(text, sizeof text, "%.0f\xc2\xb0", (p(k + ".phase") ? p(k + ".phase")->value() : 0.0f) * 360.0f);
    knob("phase", k + ".phase", "PHASE", text, ImVec2(x, ky), ImVec2(kw, knobsH));
    x += kw + gap;
    std::snprintf(text, sizeof text, "%.0f%%", width * 100.0f);
    knob("width", k + ".width", "WIDTH", text, ImVec2(x, ky), ImVec2(kw, knobsH));
    x += kw + gap * 2.0f;
    widgets::textLeft(ImVec2(x, ky), ImVec2(in.z, in.w), sync ? "SYNC: its cycle is a note value of the transport, locked to the beat."
                                                              : "FREE: from 0.01 Hz up to audio rate (2 kHz).",
                      Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    ImGui::PopID();
}

void CoreModView::drawEnv(int index, ImVec2 pos, ImVec2 size)
{
    const std::string k = envKey(index);
    char title[16];
    std::snprintf(title, sizeof title, "ENV %d", index + 1);
    const ImVec4 in = widgets::groupBox(pos, size, title);
    const float gap = Theme::px(8.0f), rowH = Theme::px(40.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::PushID(100 + index);
    const int stages = p(k + ".stages") ? std::clamp(p(k + ".stages")->intValue(), 1, ModEngine::maxStages) : 4;
    const bool sync = p(k + ".sync") && p(k + ".sync")->boolValue();
    // the controls: stages, what starts it, the loop, synced or free
    float x = in.x;
    {
        int n = stages;
        ImGui::SetCursorScreenPos(ImVec2(x, in.y));
        if (widgets::choiceRange("stages", "ENV  ->  STAGES", n, 1, ModEngine::maxStages, "%d STAGES", ImVec2(Theme::px(170.0f), rowH)) && p(k + ".stages"))
            p(k + ".stages")->set(static_cast<float>(n));
        x += Theme::px(170.0f) + gap;
        int trig = p(k + ".trigger") ? p(k + ".trigger")->intValue() : 0;
        ImGui::SetCursorScreenPos(ImVec2(x, in.y));
        if (widgets::choice("trigger", "ENV  ->  STARTS", trig, ModEngine::triggerCount, [](int i) { return std::string(ModEngine::triggerName(i)); },
                            ImVec2(Theme::px(230.0f), rowH)) && p(k + ".trigger"))
            p(k + ".trigger")->set(static_cast<float>(trig));
        x += Theme::px(230.0f) + gap;
    }
    toggle("loop", k + ".loop", "LOOP", ImVec2(x, in.y), ImVec2(Theme::px(90.0f), rowH));
    x += Theme::px(90.0f) + gap;
    {
        int from = p(k + ".loopfrom") ? std::clamp(p(k + ".loopfrom")->intValue(), 1, stages) : 1;
        ImGui::SetCursorScreenPos(ImVec2(x, in.y));
        if (widgets::choiceRange("from", "LOOP  ->  FROM STAGE", from, 1, stages, "FROM %d", ImVec2(Theme::px(150.0f), rowH)) && p(k + ".loopfrom"))
            p(k + ".loopfrom")->set(static_cast<float>(from));
        x += Theme::px(150.0f) + gap;
    }
    toggle("sync", k + ".sync", "SYNC", ImVec2(x, in.y), ImVec2(Theme::px(90.0f), rowH));
    x += Theme::px(90.0f) + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, in.y));
    if (widgets::button("go", "START", ImVec2(Theme::px(100.0f), rowH))) engine.mods().trigger(index);

    // the envelope over time: each stage as long as it lasts, in its curve
    const float stageH = Theme::px(200.0f);
    const ImVec2 g0(in.x, in.y + rowH + gap), g1(in.z, in.w - stageH - gap);
    d->AddRectFilled(g0, g1, Theme::ink(Theme::idleAlpha * 0.9f), Theme::px(6.0f));
    const double secondsPerBeat = 60.0 / std::max(20.0, transport.tempo());
    std::vector<double> lengths;
    double total = 0.0;
    for (int s = 0; s < stages; ++s) {
        const std::string sk = k + ".s" + std::to_string(s + 1);
        const double len = sync ? ModEngine::divisionBeats(p(sk + ".div") ? p(sk + ".div")->intValue() : 12) * secondsPerBeat
                                : stageSeconds(p(sk + ".time") ? p(sk + ".time")->value() : 0.5f);
        lengths.push_back(len);
        total += len;
    }
    const float inset = Theme::px(12.0f);
    const float gx0 = g0.x + inset, gx1 = g1.x - inset, gy0 = g0.y + inset + Theme::px(14.0f), gy1 = g1.y - inset;
    const auto at = [&](double time, float level) {
        return ImVec2(gx0 + (gx1 - gx0) * static_cast<float>(time / std::max(1e-6, total)), gy1 - (gy1 - gy0) * std::clamp(level, 0.0f, 1.0f));
    };
    std::vector<ImVec2> curve;
    double t0 = 0.0;
    float level = 0.0f;
    for (int s = 0; s < stages; ++s) {
        const std::string sk = k + ".s" + std::to_string(s + 1);
        const float target = p(sk + ".level") ? p(sk + ".level")->value() : 0.0f;
        const int shape = p(sk + ".curve") ? p(sk + ".curve")->intValue() : 0;
        const float bend = p(sk + ".bend") ? p(sk + ".bend")->value() : 0.0f;
        for (int i = 0; i <= 40; ++i) {
            const float xr = static_cast<float>(i) / 40.0f;
            curve.push_back(at(t0 + lengths[static_cast<std::size_t>(s)] * xr, level + (target - level) * ModEngine::travel(shape, bend, xr)));
        }
        // the stage's edge, and its number
        const ImVec2 edge = at(t0, 0.0f);
        d->AddLine(ImVec2(edge.x, gy0), ImVec2(edge.x, gy1), Theme::ink(Theme::idleAlpha * 2.0f), 1.0f);
        char num[8];
        std::snprintf(num, sizeof num, "%d", s + 1);
        widgets::textLeft(ImVec2(edge.x + Theme::px(4.0f), g0.y + Theme::px(4.0f)), ImVec2(edge.x + Theme::px(30.0f), g0.y + Theme::px(20.0f)), num,
                          Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
        t0 += lengths[static_cast<std::size_t>(s)];
        level = target;
    }
    for (std::size_t i = 0; i + 1 < curve.size(); ++i)
        d->AddQuadFilled(curve[i], curve[i + 1], ImVec2(curve[i + 1].x, gy1), ImVec2(curve[i].x, gy1), Theme::accent(0.16f));
    d->AddPolyline(curve.data(), static_cast<int>(curve.size()), Theme::accent(1.0f), Theme::px(2.0f));
    if (p(k + ".loop") && p(k + ".loop")->boolValue()) {   // where the loop goes back to
        double from = 0.0;
        const int lf = std::clamp(p(k + ".loopfrom") ? p(k + ".loopfrom")->intValue() : 1, 1, stages) - 1;
        for (int s = 0; s < lf; ++s) from += lengths[static_cast<std::size_t>(s)];
        const float lx = at(from, 0.0f).x;
        d->AddLine(ImVec2(lx, gy0), ImVec2(lx, gy1), IM_COL32(90, 160, 230, 255), Theme::px(2.0f));
        d->AddLine(ImVec2(gx1, gy0), ImVec2(gx1, gy1), IM_COL32(90, 160, 230, 255), Theme::px(2.0f));
    }
    // where it is now
    const int now = engine.mods().envStage(index);
    if (now >= 0 && now < stages) {
        double tn = 0.0;
        for (int s = 0; s < now; ++s) tn += lengths[static_cast<std::size_t>(s)];
        tn += lengths[static_cast<std::size_t>(now)] * std::clamp(engine.mods().envProgress(index), 0.0f, 1.0f);
        const ImVec2 c = at(tn, engine.mods().value(ModEngine::lfoCount + index));
        d->AddLine(ImVec2(c.x, gy0), ImVec2(c.x, gy1), Theme::ink(Theme::labelAlpha), 1.0f);
        d->AddCircleFilled(c, Theme::px(6.0f), Theme::accent(1.0f));
    }
    char sum[48];
    std::snprintf(sum, sizeof sum, "%s in all", secondsText(static_cast<float>(total)).c_str());
    widgets::textLeft(ImVec2(gx1 - Theme::px(140.0f), g0.y + Theme::px(4.0f)), ImVec2(gx1, g0.y + Theme::px(20.0f)), sum, Theme::px(11.0f),
                      Theme::ink(Theme::labelAlpha));

    // a column for each stage: its level, its time (or note value), its curve
    const float colW = (in.z - in.x - gap * static_cast<float>(ModEngine::maxStages - 1)) / static_cast<float>(ModEngine::maxStages);
    const float sy = in.w - stageH;
    for (int s = 0; s < stages; ++s) {
        const std::string sk = k + ".s" + std::to_string(s + 1);
        const float cx = in.x + static_cast<float>(s) * (colW + gap);
        ImGui::PushID(s);
        const ImVec4 box = widgets::groupBox(ImVec2(cx, sy), ImVec2(colW, stageH), ("STAGE " + std::to_string(s + 1)).c_str());
        const float half = (box.z - box.x) * 0.5f, kh = (box.w - box.y) * 0.5f;
        char lv[16];
        std::snprintf(lv, sizeof lv, "%.0f%%", (p(sk + ".level") ? p(sk + ".level")->value() : 0.0f) * 100.0f);
        knob("level", sk + ".level", "LEVEL", lv, ImVec2(box.x, box.y), ImVec2(half, kh));
        if (sync) {
            int div = p(sk + ".div") ? p(sk + ".div")->intValue() : 12;
            ImGui::SetCursorScreenPos(ImVec2(box.x + half, box.y + kh * 0.35f));
            if (widgets::choice("div", "STAGE  ->  LENGTH", div, ModEngine::divisionCount, [](int i) { return std::string(ModEngine::divisionName(i)); },
                                ImVec2(half, Theme::px(34.0f))) && p(sk + ".div"))
                p(sk + ".div")->set(static_cast<float>(div));
        } else {
            knob("time", sk + ".time", "TIME", secondsText(stageSeconds(p(sk + ".time") ? p(sk + ".time")->value() : 0.5f)),
                 ImVec2(box.x + half, box.y), ImVec2(half, kh));
        }
        char bd[16];
        std::snprintf(bd, sizeof bd, "%+.0f%%", (p(sk + ".bend") ? p(sk + ".bend")->value() : 0.0f) * 100.0f);
        knob("bend", sk + ".bend", "BEND", bd, ImVec2(box.x, box.y + kh), ImVec2(half, kh));
        int shape = p(sk + ".curve") ? p(sk + ".curve")->intValue() : 0;
        ImGui::SetCursorScreenPos(ImVec2(box.x + half, box.y + kh + kh * 0.35f));
        if (widgets::choice("curve", "STAGE  ->  CURVE", shape, ModEngine::curveCount, [](int i) { return std::string(ModEngine::curveName(i)); },
                            ImVec2(half, Theme::px(34.0f))) && p(sk + ".curve"))
            p(sk + ".curve")->set(static_cast<float>(shape));
        ImGui::PopID();
    }
    ImGui::PopID();
}

void CoreModView::drawRoutes(ImVec2 pos, ImVec2 size)
{
    const ImVec4 in = widgets::groupBox(pos, size, "ROUTES  -  a source to any effect's value, sample by sample");
    const float gap = Theme::px(6.0f);
    const int perColumn = ModEngine::routeCount / 2;
    const float rowH = std::min(Theme::px(42.0f), (in.w - in.y - gap * static_cast<float>(perColumn - 1)) / static_cast<float>(perColumn));
    const float colW = (in.z - in.x - gap * 2.0f) * 0.5f;
    const std::vector<Target> list = targets();
    static const char* const sources[] = {"OFF", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "ENV 1", "ENV 2", "ENV 3", "ENV 4"};
    for (int r = 0; r < ModEngine::routeCount; ++r) {
        const std::string k = routeKey(r);
        Parameter* src = p(k + ".src");
        Parameter* slot = p(k + ".slot");
        Parameter* param = p(k + ".param");
        Parameter* depth = p(k + ".depth");
        if (!src || !slot || !param || !depth) continue;
        const float x0 = in.x + static_cast<float>(r / perColumn) * (colW + gap * 2.0f);
        const float y = in.y + static_cast<float>(r % perColumn) * (rowH + gap);
        ImGui::PushID(r);
        float x = x0;
        int s = src->intValue();
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::choice("src", "ROUTE  ->  SOURCE", s, 9, [](int i) { return std::string(sources[i]); }, ImVec2(colW * 0.17f, rowH)))
            src->set(static_cast<float>(s));
        x += colW * 0.17f + gap;
        // the slot: the inserts with an effect in, and the one it is on whatever it holds now
        int pick = 0;
        std::vector<std::pair<int, std::string>> options = {{-1, "NO TARGET"}};
        for (const Target& t : list) options.push_back({t.slot, t.label});
        bool found = false;
        for (std::size_t i = 0; i < options.size(); ++i)
            if (options[i].first == slot->intValue()) pick = static_cast<int>(i), found = true;
        if (!found) options.push_back({slot->intValue(), "SLOT " + std::to_string(slot->intValue()) + " (EMPTY)"}), pick = static_cast<int>(options.size()) - 1;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::choice("slot", "ROUTE  ->  EFFECT", pick, static_cast<int>(options.size()),
                            [&options](int i) { return options[static_cast<std::size_t>(i)].second; }, ImVec2(colW * 0.36f, rowH)))
            slot->set(static_cast<float>(options[static_cast<std::size_t>(pick)].first));
        x += colW * 0.36f + gap;
        // its value: the effect's names for them
        int type = fx::none;
        for (const Target& t : list)
            if (t.slot == slot->intValue()) type = t.type;
        const bool drone = type < 0;   // a drone: its values, not an effect's
        const fx::TypeInfo& info = fx::typeInfo(drone ? fx::none : type);
        // a cell: its own values, as it describes them (by its index)
        const std::vector<std::string> cellNames = !drone && fx::isCell(type) && cells ? cells->modNames(slot->intValue()) : std::vector<std::string>{};
        const bool isCellSlot = !drone && fx::isCell(type);
        const int count = drone ? static_cast<int>(Drone::valueCount) : isCellSlot ? static_cast<int>(cellNames.size()) : info.paramCount;
        int pv = std::clamp(param->intValue(), 0, std::max(0, count - 1));
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::choice("param", "ROUTE  ->  VALUE", pv, std::max(1, count),
                            [&info, &cellNames, drone, isCellSlot, count](int i) {
                                if (drone) return std::string(Drone::valueName(i));
                                if (isCellSlot) return count > 0 ? cellNames[static_cast<std::size_t>(i)] : std::string("-");
                                return count > 0 ? std::string(info.params[static_cast<std::size_t>(i)].label) : std::string("-");
                            },
                            ImVec2(colW * 0.17f, rowH)))
            param->set(static_cast<float>(pv));
        x += colW * 0.17f + gap;
        float dv = depth->value();
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::bipolarSlider("depth", ImVec2(x0 + colW - x - Theme::px(60.0f), rowH), &dv)) depth->set(dv);
        char dt[16];
        std::snprintf(dt, sizeof dt, "%+.0f%%", dv * 100.0f);
        widgets::textLeft(ImVec2(x0 + colW - Theme::px(56.0f), y), ImVec2(x0 + colW, y + rowH), dt, Theme::px(12.0f), Theme::ink(Theme::textAlpha));
        ImGui::PopID();
    }
}
