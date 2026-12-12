#include "MixerView.hpp"

#include "Tascam.hpp"

#include "ModEngine.hpp"
#include <unordered_map>
#include "Alienator.hpp"
#include "Widgets/Touch.hpp"

#include "ChannelMixer.hpp"
#include "DrumPresets.hpp"
#include "Effects.hpp"
#include "ExternalFx.hpp"
#include "Stardust.hpp"
#include "StripPresets.hpp"
#include "Widgets/Hardware.hpp"
#include "Parameters.hpp"
#include "SamplePacks.hpp"
#include "Sequencer.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"
#include "Widgets/Knob.hpp"
#include "imgui_internal.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <vector>
#include <initializer_list>
#include <cmath>
#include <cstdio>

namespace {

constexpr float trackTopDb = 6.0f;    ///< Top of a track strip's scale (matches the fader's range).
constexpr float floorDb = -60.0f;     ///< Bottom of every scale.
constexpr float holdSeconds = 2.0f;   ///< How long a peak is held.
constexpr float clipSeconds = 2.0f;   ///< How long the clip light stays on.
constexpr float zeroDetentDb = 0.4f;  ///< The fader snaps to 0 dB this close to it.
constexpr float stripWidth = 56.0f;   ///< Design px of a track strip.
constexpr float stripGap = 3.0f;      ///< Design px between strips.
constexpr float sideWidth = 24.0f;    ///< Design px of a strip's button column.
constexpr int masterTarget = ChannelMixer::trackCount + ChannelMixer::busCount;  ///< @ref MixerView::openEffects of the mix.
constexpr int inputTarget = masterTarget + 1;                                     ///< ... of the input.

/// @brief The parameter prefix of an effects target: "track.3", "bus.a", "master", "input".
std::string ownerOf(int target)
{
    if (target < ChannelMixer::trackCount)
        return mixerTrackOwner(target);
    if (target < masterTarget)
        return std::string("bus.") + static_cast<char>('a' + target - ChannelMixer::trackCount);
    return target == masterTarget ? "master" : "input";
}

/// @brief A strip's id as people read it: "track.0" -> "TRACK 1", "bus.a" -> "BUS A",
///        "tb303.2" -> "TB303 2", "master" -> "MIX".
std::string stripLabel(const std::string& owner)
{
    if (owner == "master") return "MIX";
    std::string label = owner;
    if (owner.rfind("track.", 0) == 0) label = "track." + std::to_string(std::atoi(owner.c_str() + 6) + 1);
    for (char& c : label) c = c == '.' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return label;
}

/// @brief An audio input's strip: the slate of a patch bay.
TrackPalette inputPalette()
{
    TrackPalette p;
    p.header = IM_COL32(70, 96, 120, 255);
    p.headerText = IM_COL32(250, 250, 250, 255);
    p.on = IM_COL32(70, 96, 120, 255);
    return p;
}

/// @brief The colours a group can take: for its strip and the frame round its tracks.
constexpr int groupColours = 12;
ImU32 groupColour(int index)
{
    static constexpr ImU32 colours[groupColours] = {
        IM_COL32(214, 150, 30, 255), IM_COL32(190, 70, 170, 255), IM_COL32(40, 150, 200, 255), IM_COL32(120, 170, 40, 255),
        IM_COL32(220, 90, 60, 255),  IM_COL32(120, 100, 220, 255), IM_COL32(30, 170, 140, 255), IM_COL32(200, 190, 60, 255),
        IM_COL32(230, 60, 90, 255),  IM_COL32(60, 90, 200, 255),   IM_COL32(150, 110, 70, 255), IM_COL32(150, 154, 160, 255)};
    return colours[static_cast<unsigned>(index) % static_cast<unsigned>(groupColours)];
}

TrackPalette groupPalette(ImU32 colour)
{
    TrackPalette p;
    p.header = colour;
    // dark text on a light colour, white on a dark one
    const ImVec4 c = ImGui::ColorConvertU32ToFloat4(colour);
    p.headerText = 0.299f * c.x + 0.587f * c.y + 0.114f * c.z > 0.55f ? IM_COL32(20, 20, 22, 255) : IM_COL32(250, 250, 250, 255);
    p.on = colour;
    p.accent = colour;
    return p;
}

/// @brief A channel of the groovecan mixer: its green, apart from the interface's.
TrackPalette mxrPalette()
{
    TrackPalette p;
    p.header = IM_COL32(74, 118, 70, 255);
    p.headerText = IM_COL32(250, 250, 250, 255);
    p.on = IM_COL32(74, 118, 70, 255);
    return p;
}

/// @brief "IN 1", or "IN 1-2" for a linked pair: an input strip's name, by its first channel.
std::string inputName(int track, const Engine& engine)
{
    const int c = ChannelMixer::inputOf(track);
    bool stereo = false;
    engine.inputStrip(c, stereo);
    return ChannelMixer::inputStripName(c, stereo);
}

/// @brief A drone's strip: a deep teal.
TrackPalette dronePalette()
{
    TrackPalette p;
    p.header = IM_COL32(40, 128, 120, 255);
    p.headerText = IM_COL32(250, 250, 250, 255);
    p.on = IM_COL32(40, 128, 120, 255);
    return p;
}

/// @brief A CHIP slot's strip: the purple of an old sound card.
TrackPalette chipPalette()
{
    TrackPalette p;
    p.header = IM_COL32(120, 92, 170, 255);
    p.headerText = IM_COL32(250, 250, 250, 255);
    p.on = IM_COL32(120, 92, 170, 255);
    return p;
}

/// @brief A looper rack's strip: its own green.
TrackPalette loopPalette()
{
    TrackPalette p;
    p.header = IM_COL32(64, 170, 150, 255);
    p.headerText = IM_COL32(250, 250, 250, 255);
    p.on = IM_COL32(64, 170, 150, 255);
    return p;
}

/// @brief A 303's strip: its name, and the silver of the original's panel.
TrackPalette tb303Palette()
{
    TrackPalette p;
    p.header = IM_COL32(200, 200, 196, 255);
    p.headerText = IM_COL32(24, 24, 26, 255);
    p.on = IM_COL32(230, 120, 40, 255);
    return p;
}

/// @brief How an effect's value looks as a knob: its cap's colour by what it does, and whether
///        it is the effect's main control, drawn bigger.
struct FxLook {
    widgets::KnobStyle style;
    bool big;
};
FxLook fxLook(const char* label)
{
    const std::string l = label ? label : "";
    const auto any = [&](std::initializer_list<const char*> names) {
        for (const char* n : names)
            if (l == n) return true;
        return false;
    };
    using widgets::KnobStyle;
    if (any({"CUTOFF", "FREQ"})) return {KnobStyle::blue, true};                                    // the filter's frequency
    if (any({"MID FREQ", "LOW CUT", "HIGH CUT", "TONE", "HP", "LP", "BASS", "TREBLE"})) return {KnobStyle::blue, false};
    if (any({"RESO", "Q", "RATIO", "WIDTH"})) return {KnobStyle::green, false};
    if (any({"DRIVE", "AMOUNT"})) return {KnobStyle::red, true};                                    // a drive's drive
    if (any({"THRESH", "MAKEUP", "LEVEL", "LOW", "MID", "HIGH", "RETURN", "GAIN", "OUTPUT", "INPUT"})) return {KnobStyle::red, false};
    if (any({"ATTACK", "RELEASE", "DECAY", "PREDELAY", "TIME", "RATE", "SPEED"})) return {KnobStyle::white, false};
    if (any({"FEEDBACK", "MOD", "SIZE", "DAMP", "DEPTH"})) return {KnobStyle::brown, false};
    return {KnobStyle::dark, false};                                                                // mix, send and the rest
}

float toDb(float linear)
{
    return linear > 1e-6f ? 20.0f * std::log10(linear) : -120.0f;
}

/// @brief 0 at the bottom of the scale, 1 at its top.
float scale(float linear, float topDb)
{
    return std::clamp((toDb(linear) - floorDb) / (topDb - floorDb), 0.0f, 1.0f);
}

}  // namespace

MixerView::MixerView(Engine& engine, Sequencer& sequencer, Parameters& params, SamplePacks& packs)
    : engine(engine)
    , sequencer(sequencer)
    , params(params)
    , packs(packs)
{
}

void MixerView::bind()
{
    const std::size_t tracks = std::min<std::size_t>(sequencer.tracks().size(), Sequencer::poolSize);
    if (strips.size() == static_cast<std::size_t>(ChannelMixer::trackCount))
        return;
    strips.assign(ChannelMixer::trackCount, Strip{});
    trackHolds.assign(ChannelMixer::trackCount, Hold{});
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t) {   // a 303 or a rack: its level, pan, mute and solo
        const std::string p = mixerTrackOwner(t);
        strips[static_cast<std::size_t>(t)] =
            Strip{nullptr, nullptr, params.find(p + ".level"), params.find(p + ".pan"), params.find(p + ".mute"), params.find(p + ".solo"), nullptr};
    }
    for (std::size_t t = 0; t < tracks; ++t) {
        const std::string p = "track." + std::to_string(t);
        strips[t] = Strip{params.find(p + ".sample.machine"), params.find(p + ".sample.sound"), params.find(p + ".level"),
                          params.find(p + ".pan"), params.find(p + ".mute"), params.find(p + ".solo"),
                          params.find(p + ".synth.preset")};
    }
}

int MixerView::groupOf(int track) const
{
    if (ChannelMixer::isGroupTrack(track)) return -1;
    const Parameter* g = params.find(mixerTrackOwner(track) + ".group");
    return g ? g->intValue() - 1 : -1;
}

ImU32 MixerView::groupColourOf(int group) const
{
    const Parameter* c = params.find(mixerTrackOwner(ChannelMixer::groupTrack(group)) + ".colour");
    return groupColour(c ? c->intValue() : group);
}

std::string MixerView::groupName(int group) const
{
    if (groupNames && group >= 0 && group < ChannelMixer::groupTracks && !groupNames[group].empty()) return groupNames[group];
    return "GROUP " + std::to_string(group + 1);
}

bool MixerView::folded(int group) const
{
    const Parameter* f = params.find(mixerTrackOwner(ChannelMixer::groupTrack(group)) + ".fold");
    return f && f->boolValue();
}

bool MixerView::updateHold(Hold& hold, float peak, std::uint32_t clips, float dt)
{
    hold.age += dt;
    if (peak >= hold.level || hold.age > holdSeconds) {
        hold.level = peak;
        hold.age = 0.0f;
    }
    hold.clipAge = clips != hold.clips ? 0.0f : hold.clipAge + dt;
    hold.clips = clips;
    return hold.clipAge < clipSeconds;
}


void MixerView::draw(ImVec2 pos, ImVec2 size)
{
    bind();
    const float dt = ImGui::GetIO().DeltaTime;

    const float pad = Theme::px(6.0f);
    const float top = pos.y + pad;
    const float height = size.y - 2.0f * pad;
    const float stripHeight = height - widgets::ScrollStyle().width - Theme::px(4.0f);
    // the sampler's tracks, then the drum synth's, each in the order of its screen
    // the audio inputs first, then the groovecan mixer's channels: a strip per channel, or per linked pair
    std::vector<int> shown;
    for (int c = 0; c < ChannelMixer::inputStrips; ++c) {
        bool stereo = false;
        if (engine.inputStrip(c, stereo)) shown.push_back(ChannelMixer::inputTrack(c));
    }
    const std::vector<int>& samplers = sequencer.lane(Sequencer::Kind::sampler);
    shown.insert(shown.end(), samplers.begin(), samplers.end());
    const std::vector<int>& drums = sequencer.lane(Sequencer::Kind::drumSynth);
    shown.insert(shown.end(), drums.begin(), drums.end());
    for (int v = 0; v < ChannelMixer::tb303Tracks; ++v)   // and the 303s
        shown.push_back(ChannelMixer::tb303Track(v));
    for (int r = 0; r < Looper::maxRacks; ++r)            // and the looper's racks in use
        if (engine.looper().rackActive(r))
            shown.push_back(ChannelMixer::loopTrack(r));
    for (int c = 0; c < ChipRack::slots; ++c)             // and the CHIP slots with a chip in
        if (engine.chips().type(c) != chip::Type::none)
            shown.push_back(ChannelMixer::chipTrack(c));
    for (int d = 0; d < ChannelMixer::droneTracks; ++d)   // and the drones while they are on
        if (const Parameter* on = params.find("drone." + std::to_string(d + 1) + ".on"); on && on->boolValue())
            shown.push_back(ChannelMixer::droneTrack(d));
    for (int d = 0; d < ChannelMixer::proOneTracks; ++d)   // and the Pro-Ones while they are on
        if (const Parameter* on = params.find("proone." + std::to_string(d + 1) + ".on"); on && on->boolValue())
            shown.push_back(ChannelMixer::proOneTrack(d));
    if (const Parameter* on = params.find("mc202.1.on"); on && on->boolValue())   // and the MC-202 while it is on
        shown.push_back(ChannelMixer::mc202Track());
    if (const Parameter* on = params.find("partials.1.on"); on && on->boolValue())   // and PARTIALS while it is on
        shown.push_back(ChannelMixer::partialsTrack());
    if (const Parameter* on = params.find("wasp.1.on"); on && on->boolValue())   // and the Wasp while it is on
        shown.push_back(ChannelMixer::waspTrack());
    if (const Parameter* on = params.find("pif.1.on"); on && on->boolValue())   // and the PIF and the Laika while they are on
        shown.push_back(ChannelMixer::pifTrack());
    if (const Parameter* on = params.find("laika.1.on"); on && on->boolValue())
        shown.push_back(ChannelMixer::laikaTrack());
    // the four sections: the inputs (at most four in view), every core track, the outputs (four
    // in view), then the master - each section scrolled sideways by its own bar
    std::vector<int> inputs, core;
    for (int t : shown) (ChannelMixer::isInputTrack(t) && groupOf(t) < 0 ? inputs : core).push_back(t);   // a grouped input goes with its group
    {   // each group's strip where its first track was, its tracks after it (unless folded)
        std::vector<int> ordered;
        std::array<bool, ChannelMixer::groupTracks> placed{};
        for (int t : core) {
            const int g = groupOf(t);
            if (g < 0) { ordered.push_back(t); continue; }
            if (placed[static_cast<std::size_t>(g)]) continue;
            placed[static_cast<std::size_t>(g)] = true;
            ordered.push_back(ChannelMixer::groupTrack(g));
            if (!folded(g))
                for (int u : core)
                    if (groupOf(u) == g) ordered.push_back(u);
        }
        core.swap(ordered);
    }
    if (picked.size() != static_cast<std::size_t>(ChannelMixer::trackCount)) picked.assign(ChannelMixer::trackCount, false);
    constexpr int outputPairs = ChannelMixer::maxOutputs / 2;
    const float sectionGap = Theme::px(12.0f);
    const int inVisible = std::min<int>(4, static_cast<int>(inputs.size()));
    const int outVisible = std::min(4, outputPairs);
    // On a wide screen the strips are a console's (an EQ and a compressor beside one opened);
    // otherwise narrow, the strip's stages on its FX page
    // the strips' width as before the sections: the screen shared by all of them, a console's
    // strip when that leaves room enough (else narrow ones)
    const float avail = size.x - 2.0f * pad - 3.0f * sectionGap;
    const int strips = static_cast<int>(inputs.size() + core.size()) + outputPairs + 1;
    const float share = avail / static_cast<float>(std::max(1, strips)) - Theme::px(stripGap);
    wideStrips = share >= Theme::px(84.0f) || (Theme::px(84.0f) * 16.0f < avail && stripHeight > Theme::px(560.0f));
    const float stripW = wideStrips ? std::clamp(share * 0.8f, Theme::px(84.0f), Theme::px(136.0f)) : Theme::px(stripWidth);
    const float busW = wideStrips ? std::max(stripW, Theme::px(96.0f)) : Theme::px(stripWidth);
    const float step = stripW + Theme::px(stripGap);
    const float inW = inVisible > 0 ? static_cast<float>(inVisible) * step - Theme::px(stripGap) : 0.0f;
    const float outW = static_cast<float>(outVisible) * step - Theme::px(stripGap);
    const float coreW = std::max(stripW, size.x - 2.0f * pad - inW - outW - busW - (inVisible > 0 ? 3.0f : 2.0f) * sectionGap);

    float x = pos.x + pad;
    // the master, at the right end
    const ImVec2 mixPos(pos.x + size.x - pad - busW, top);
    if (wideStrips)
        drawConsoleBus("mix", "MIX", engine.outputLevels(), outputHolds, mixPos, ImVec2(busW, stripHeight), dt, masterTarget, true);
    else
        drawBus("mix", "MIX", engine.outputLevels(), outputHolds, mixPos, ImVec2(busW, stripHeight), dt, masterTarget, true);

    if (fxTarget >= 0 && fxTarget < Sequencer::poolSize && !sequencer.isActive(fxTarget))
        fxTarget = -1;
    if (expanded.size() < static_cast<std::size_t>(ChannelMixer::trackCount))
        expanded.assign(ChannelMixer::trackCount, false);
    const widgets::ScrollStyle scroll;
    // a section: its strips in a row of their own, scrolled by the bar under it
    const auto section = [&](const char* id, float sx, float sw, const auto& drawRow) {
        ImGui::SetCursorScreenPos(ImVec2(sx, top));
        ImGui::BeginChild(id, ImVec2(sw, height), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysHorizontalScrollbar |
                              ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float stripH = height - scroll.width - Theme::px(4.0f);
        const float rowW = drawRow(origin, stripH);
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy(ImVec2(std::max(1.0f, rowW), stripH));
        // a drag along the empty part of the bar's row scrolls it too, as a finger expects
        ImGui::EndChild();
    };
    // a row of track strips, the console's with their panels when opened
    const auto trackRow = [&](const std::vector<int>& tracks) {
        return [&, tracks](ImVec2 origin, float stripH) {
            float rx = origin.x;
            // a group's strip and its tracks: framed together in its colour
            int runGroup = -1;
            float runStart = 0.0f, runEnd = 0.0f;
            const auto closeRun = [&] {
                if (runGroup < 0) return;
                const float m = Theme::px(1.5f);
                ImGui::GetWindowDrawList()->AddRect(ImVec2(runStart - m, origin.y - m), ImVec2(runEnd + m, origin.y + stripH + m), groupColourOf(runGroup),
                                                    Theme::px(5.0f), Theme::px(3.0f));
                runGroup = -1;
            };
            const auto track = [&](int t, float x0, float x1) {
                const int g = ChannelMixer::isGroupTrack(t) ? t - ChannelMixer::groupTrack(0) : groupOf(t);
                if (ChannelMixer::isGroupTrack(t) || g != runGroup) {
                    closeRun();
                    if (ChannelMixer::isGroupTrack(t)) { runGroup = g; runStart = x0; }
                }
                if (runGroup >= 0) runEnd = x1;
            };
            if (wideStrips) {
                const float panelW = Theme::px(230.0f);
                for (int t : tracks) {
                    const float x0 = rx;
                    const bool open = expanded[static_cast<std::size_t>(t)];
                    if (open) { drawEqPanel(t, ImVec2(rx, origin.y), ImVec2(panelW, stripH)); rx += panelW; }
                    drawConsoleStrip(t, ImVec2(rx, origin.y), stripW, stripH, dt);
                    rx += stripW;
                    if (open) { drawDynPanel(t, ImVec2(rx, origin.y), ImVec2(panelW, stripH)); rx += panelW; }
                    track(t, x0, rx);
                    rx += Theme::px(stripGap);
                }
            } else {
                for (int t : tracks) {
                    drawStrip(t, ImVec2(rx, origin.y), ImVec2(stripW, stripH), dt);
                    track(t, rx, rx + stripW);
                    rx += step;
                }
            }
            closeRun();
            return tracks.empty() ? 0.0f : rx - origin.x - Theme::px(stripGap);
        };
    };
    const auto divider = [&](float dx) {
        ImGui::GetWindowDrawList()->AddLine(ImVec2(dx, top), ImVec2(dx, top + stripHeight), Theme::ink(Theme::outlineAlpha), Theme::px(2.0f));
    };
    if (inVisible > 0) {
        section("inputs", x, inW, trackRow(inputs));
        x += inW + sectionGap;
        divider(x - sectionGap * 0.5f);
    }
    section("core", x, coreW, trackRow(core));
    x += coreW + sectionGap;
    divider(x - sectionGap * 0.5f);
    section("outputs", x, outW, [&](ImVec2 origin, float stripH) {
        for (int k = 0; k < outputPairs; ++k) drawOutputStrip(k, ImVec2(origin.x + static_cast<float>(k) * step, origin.y), stripW, stripH, dt);
        return static_cast<float>(outputPairs) * step - Theme::px(stripGap);
    });
    divider(x + outW + sectionGap * 0.5f);

    engine.watchEffects(fxTarget);   // the effects page's PRE / POST meters, while it is open
    if (fxTarget >= 0)
        drawEffects(pos, size);
    if (stardustFull)
        drawStardustFull(pos, size);
    if (presetTrack >= 0)
        drawPresets(pos, size);
    if (groupPage >= 0)
        drawGroupPage(pos, size);
}

void MixerView::drawGroupPage(ImVec2 pos, ImVec2 size)
{
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("grouppage", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::background());
    const float pad = Theme::px(10.0f), gap = Theme::px(6.0f), headH = Theme::px(36.0f);
    const int group = groupPage;
    char title[64];
    std::snprintf(title, sizeof title, "GROUP %d  -  NAME AND COLOUR", group + 1);
    widgets::textLeft(ImVec2(pos.x + pad, pos.y + pad), ImVec2(pos.x + size.x * 0.6f, pos.y + pad + headH), title, Theme::px(16.0f), Theme::ink(Theme::textAlpha));
    const float closeW = Theme::px(96.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - closeW, pos.y + pad));
    if (widgets::button("gclose", "DONE", ImVec2(closeW, headH), true))
        groupPage = -1;
    float y = pos.y + pad + headH + gap * 2.0f;
    const float x = pos.x + pad, w = size.x - 2.0f * pad;

    // its colour: a swatch each, the chosen one ringed
    Parameter* colour = params.find(mixerTrackOwner(ChannelMixer::groupTrack(group)) + ".colour");
    const float sw = std::min(Theme::px(90.0f), (w - static_cast<float>(groupColours - 1) * gap) / static_cast<float>(groupColours));
    const float swH = Theme::px(56.0f);
    for (int k = 0; k < groupColours; ++k) {
        const ImVec2 a(x + static_cast<float>(k) * (sw + gap), y), b(a.x + sw, y + swH);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(k + 300);
        if (ImGui::InvisibleButton("swatch", ImVec2(sw, swH)) && colour) colour->set(static_cast<float>(k));
        ImGui::PopID();
        draw->AddRectFilled(a, b, groupColour(k), Theme::px(6.0f));
        if (colour && colour->intValue() == k)
            draw->AddRect(ImVec2(a.x - Theme::px(3.0f), a.y - Theme::px(3.0f)), ImVec2(b.x + Theme::px(3.0f), b.y + Theme::px(3.0f)), Theme::ink(Theme::textAlpha),
                          Theme::px(8.0f), Theme::px(3.0f));
    }
    y += swH + gap * 3.0f;

    // its name, typed on the keys (empty: GROUP N)
    std::string dummy;
    std::string& name = groupNames ? groupNames[group] : dummy;
    const float fieldH = Theme::px(44.0f), clearW = Theme::px(130.0f);
    const ImVec2 f0(x, y), f1(x + w - clearW - gap, y + fieldH);
    draw->AddRectFilled(f0, f1, groupColourOf(group), Theme::px(7.0f));
    draw->AddRect(f0, f1, Theme::ink(Theme::outlineAlpha), Theme::px(7.0f), Theme::px(2.0f));
    const TrackPalette look = groupPalette(groupColourOf(group));
    widgets::textLeft(ImVec2(f0.x + Theme::px(12.0f), f0.y), f1, (name.empty() ? groupName(group) + " (default)" : name + "_").c_str(), Theme::px(19.0f),
                      look.headerText);
    ImGui::SetCursorScreenPos(ImVec2(x + w - clearW, y));
    if (widgets::button("gclear", "CLEAR", ImVec2(clearW, fieldH), false, name.empty()))
        name.clear();
    y += fieldH + gap;
    static constexpr const char* rows[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_ "};
    const float bottom = pos.y + size.y - pad;
    const float keyW = (w - 9.0f * gap) / 10.0f;
    const float keyH = std::min(Theme::px(64.0f), (bottom - y - 3.0f * gap) / 4.0f);
    for (int r = 0; r < 4; ++r) {
        int c = 0;
        for (const char* k = rows[r]; *k; ++k, ++c) {
            const char label[2] = {*k == ' ' ? '_' : *k, '\0'};
            ImGui::SetCursorScreenPos(ImVec2(x + static_cast<float>(c) * (keyW + gap), y + static_cast<float>(r) * (keyH + gap)));
            ImGui::PushID(r * 16 + c);
            if (widgets::button("gk", *k == ' ' ? "SPACE" : label, ImVec2(keyW, keyH)) && name.size() < 16)
                name += *k;
            ImGui::PopID();
        }
        if (r == 3) {
            const float dx = x + static_cast<float>(c) * (keyW + gap);
            ImGui::SetCursorScreenPos(ImVec2(dx, y + 3.0f * (keyH + gap)));
            if (widgets::button("gdel", "DEL", ImVec2(x + w - dx, keyH)) && !name.empty())
                name.pop_back();
        }
    }
    ImGui::EndChild();
}

bool MixerView::hasEffects(const std::string& owner) const
{
    for (int i = 1; i <= ChannelMixer::insertCount; ++i)
        if (const Parameter* type = params.find(owner + ".fx" + std::to_string(i) + ".type"))
            if (type->intValue() != 0)
                return true;
    return false;
}

void MixerView::drawStrip(int track, ImVec2 pos, ImVec2 size, float dt)
{
    const Strip& strip = strips[static_cast<std::size_t>(track)];
    if (!strip.level || !strip.pan || !strip.mute || !strip.solo)
        return;

    // name and colours, as on the sequencer screens
    static const TrackPalette defaults;
    const int m = strip.machine ? packs.clampMachine(strip.machine->intValue()) : -1;
    const int s = m >= 0 && strip.sound ? packs.clampSound(m, strip.sound->intValue()) : -1;
    const Machine* machine = m >= 0 ? &packs.machines()[static_cast<std::size_t>(m)] : nullptr;
    const Sound* sound = s >= 0 ? &machine->sounds[static_cast<std::size_t>(s)] : nullptr;
    const DrumPreset* preset = strip.preset ? &DrumPresets::at(strip.preset->intValue()) : nullptr;
    const bool isLoop = ChannelMixer::isLoopTrack(track);
    const bool isChip = ChannelMixer::isChipTrack(track);
    const bool isInput = ChannelMixer::isInputTrack(track);
    const bool isDrone = ChannelMixer::isDroneTrack(track);
    const bool isGroup = ChannelMixer::isGroupTrack(track);
    const int group = isGroup ? track - ChannelMixer::groupTrack(0) : groupOf(track);
    const TrackPalette& palette = isGroup ? groupPalette(groupColourOf(group)) : isDrone || ChannelMixer::isProOneTrack(track) || ChannelMixer::isMc202Track(track) || ChannelMixer::isPartialsTrack(track) || ChannelMixer::isWaspTrack(track) || ChannelMixer::isPifTrack(track) || ChannelMixer::isLaikaTrack(track) ? dronePalette() : ChannelMixer::isMxrTrack(track) ? mxrPalette() : isInput ? inputPalette() : isChip ? chipPalette() : isLoop ? loopPalette() : ChannelMixer::isTb303Track(track) ? tb303Palette() : preset ? preset->palette : sound ? sound->palette : defaults;
    const bool isTb303 = ChannelMixer::isTb303Track(track);
    std::string name = isGroup ? groupName(group)
                     : isChip ? std::string(chip::typeName(engine.chips().type(track - ChannelMixer::chipTrack(0))))
                     : isInput ? inputName(track, engine)
                     : isDrone ? std::string(track == ChannelMixer::droneTrack(0) ? "DRONE" : "SWARM")
                     : ChannelMixer::isProOneTrack(track) ? "PRO1-" + std::to_string(track - ChannelMixer::proOneTrack(0) + 1)
                     : ChannelMixer::isMc202Track(track) ? std::string("MC-202")
                     : ChannelMixer::isPartialsTrack(track) ? std::string("PARTIALS")
                     : ChannelMixer::isWaspTrack(track) ? std::string("WASP")
                     : ChannelMixer::isPifTrack(track) ? std::string("PIF")
                     : ChannelMixer::isLaikaTrack(track) ? std::string("LAIKA")
                     : isLoop ? "LOOP " + std::to_string(track - ChannelMixer::loopTrack(0) + 1)
                     : isTb303 ? "303-" + std::to_string(track - Sequencer::poolSize + 1) : std::to_string(track + 1);
    if (preset)
        name += " " + preset->shortName + " SYN";
    else if (sound)
        name += " " + sound->shortName + " " + machine->shortName;
    const Theme::AccentScope accent(palette.accent);

    ImGui::PushID(track);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), palette.backdrop, Theme::px(4.0f));

    const float inset = Theme::px(3.0f);
    const float innerX = pos.x + inset;
    const float innerW = size.x - 2.0f * inset;
    float y = pos.y + inset;

    const float panH = Theme::px(20.0f);
    ImGui::SetCursorScreenPos(ImVec2(innerX, y));
    float pan = strip.pan->value();
    if (widgets::bipolarSlider("pan", ImVec2(innerW, panH), &pan))
        strip.pan->set(pan);
    y += panH + inset;

    char text[16];
    if (strip.level->value() <= strip.level->min() + 0.05f)
        std::snprintf(text, sizeof text, "OFF");
    else
        std::snprintf(text, sizeof text, "%+.1f", static_cast<double>(strip.level->value()));
    const float readoutH = Theme::px(14.0f);
    widgets::textCentered(ImVec2(innerX, y), ImVec2(innerX + innerW, y + readoutH), text, Theme::px(11.0f), Theme::ink(Theme::textAlpha));
    y += readoutH + inset;


    // the fader is a thin bar the level fills, its thumb riding in the middle of it
    const float sideW = Theme::px(sideWidth);
    const float faderW = innerW - sideW - inset;
    const float bottom = pos.y + size.y - inset;
    const LevelMeter::Reading level = engine.trackLevels(track);
    const float peak = std::max(level.peak[0], level.peak[1]);
    Hold& hold = trackHolds[static_cast<std::size_t>(track)];
    widgets::FaderMeter meter;
    meter.clipped = updateHold(hold, peak, level.clips, dt);
    meter.peak = scale(peak, trackTopDb);
    meter.rms = scale(std::max(level.rms[0], level.rms[1]), trackTopDb);
    meter.hold = hold.level > 1e-5f ? scale(hold.level, trackTopDb) : 0.0f;
    meter.color = palette.on;
    widgets::FaderLook look;
    look.meter = &meter;
    look.mark = (0.0f - floorDb) / (trackTopDb - floorDb);
    look.thumb = true;
    ImGui::SetCursorScreenPos(ImVec2(innerX + Theme::px(2.0f), y));
    float value = strip.level->normalized();
    if (widgets::fader("fader", ImVec2(faderW - Theme::px(2.0f), bottom - y), &value, look)) {
        strip.level->setNormalized(value);
        if (std::fabs(strip.level->value()) < zeroDetentDb)
            strip.level->set(0.0f);
    }

    // mute, solo and effects down the side, then the name along the rest of it
    const float sideX = innerX + innerW - sideW;
    const float buttonH = Theme::px(26.0f);
    ImGui::SetCursorScreenPos(ImVec2(sideX, y));
    if (widgets::button("mute", "M", ImVec2(sideW, buttonH), strip.mute->boolValue()))
        strip.mute->set(strip.mute->boolValue() ? 0.0f : 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(sideX, y + buttonH + inset));
    if (widgets::button("solo", "S", ImVec2(sideW, buttonH), strip.solo->boolValue()))
        strip.solo->set(strip.solo->boolValue() ? 0.0f : 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(sideX, y + 2.0f * (buttonH + inset)));
    if (widgets::button("fx", "FX", ImVec2(sideW, buttonH), fxTarget == track || hasEffects(ownerOf(track))))
        fxTarget = track;
    const float nameTop = y + 3.0f * (buttonH + inset);
    if (bottom - nameTop > Theme::px(20.0f)) {
        drawList->AddRectFilled(ImVec2(sideX, nameTop), ImVec2(sideX + sideW, bottom), palette.header, Theme::px(4.0f));
        widgets::textVertical(ImVec2(sideX, nameTop + Theme::px(4.0f)), ImVec2(sideX + sideW, bottom - Theme::px(4.0f)), name.c_str(),
                              Theme::px(13.0f), palette.headerText);
    }
    ImGui::PopID();
}

float MixerView::drawStripSection(int track, int stage, ImVec2 pos, float width)
{
    const std::string p = ownerOf(track) + (stage == 0 ? ".eq" : ".comp");
    Parameter* on = params.find(p + ".on");
    if (!on)
        return 0.0f;
    const int slot = ChannelMixer::stripSlot(ChannelMixer::trackStripOwner(track), stage);
    const int type = ChannelMixer::stripType(slot);
    const fx::TypeInfo& info = fx::typeInfo(type);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float gap = Theme::px(3.0f);
    const float headH = Theme::px(22.0f);
    const bool enabled = on->boolValue();
    ImGui::PushID(200 + stage);

    // the section's name and its ON: off, it costs nothing and its knobs fade
    widgets::textLeft(pos, ImVec2(pos.x + width * 0.5f, pos.y + headH), stage == 0 ? "EQ" : "COMP", Theme::px(11.0f),
                      Theme::ink(Theme::labelAlpha));
    const float onW = width * 0.48f;
    ImGui::SetCursorScreenPos(ImVec2(pos.x + width - onW, pos.y));
    if (widgets::button("on", enabled ? "ON" : "OFF", ImVec2(onW, headH), enabled))
        on->set(enabled ? 0.0f : 1.0f);
    float y = pos.y + headH + gap;

    // six knobs, two across, with names short enough for a strip
    static const char* const eqNames[6] = {"LOW", "MID", "FREQ", "HIGH", "LO CUT", "HI CUT"};
    static const char* const compNames[6] = {"THRESH", "RATIO", "ATTACK", "RELEASE", "GAIN", "MIX"};
    const float kw = width / 2.0f;
    const float kh = Theme::px(16.0f) + std::min(kw, Theme::px(54.0f)) * 0.82f + Theme::px(8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, enabled ? 1.0f : 0.45f);
    for (int v = 0; v < info.paramCount; ++v) {
        Parameter* value = params.find(p + ".p" + std::to_string(v + 1));
        if (!value)
            continue;
        char text[16];
        fx::valueText(type, v, value->value(), text, sizeof text);
        float t = value->value();
        ImGui::SetCursorScreenPos(ImVec2(pos.x + static_cast<float>(v % 2) * kw, y + static_cast<float>(v / 2) * kh));
        ImGui::PushID(v);
        if (widgets::knob("k", ImVec2(kw, kh), &t, (stage == 0 ? eqNames : compNames)[v], text, widgets::KnobStyle::silver, true))
            value->set(t);
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    y += 3.0f * kh;

    // the compressor's gain reduction, as a bar filling from the right
    if (stage == 1) {
        if (trackReduction.size() < static_cast<std::size_t>(ChannelMixer::trackCount))
            trackReduction.assign(ChannelMixer::trackCount, 0.0f);
        float& shown = trackReduction[static_cast<std::size_t>(track)];
        const float now = enabled ? engine.insertReduction(slot) : 0.0f;
        shown = now > shown ? now : shown + (now - shown) * 0.08f;   // up at once, back slowly
        const float barH = Theme::px(6.0f);
        const ImVec2 b0(pos.x, y), b1(pos.x + width, y + barH);
        draw->AddRectFilled(b0, b1, Theme::ink(Theme::idleAlpha), Theme::px(2.0f));
        const float f = std::clamp(shown / 24.0f, 0.0f, 1.0f);   // 24 dB across
        if (f > 0.0f)
            draw->AddRectFilled(ImVec2(b1.x - width * f, b0.y), b1, IM_COL32(230, 120, 40, 255), Theme::px(2.0f));
        y += barH;
    }
    ImGui::PopID();
    return y - pos.y;
}

namespace {

/// @brief The console's colours: a dark grey panel and light lettering, whatever the theme.
ImVec4 consolePanel()
{
    return Theme::isDark() ? ImVec4(0.235f, 0.240f, 0.250f, 1.0f) : ImVec4(0.835f, 0.832f, 0.818f, 1.0f);
}
ImVec4 consoleAddon()
{
    return Theme::isDark() ? ImVec4(0.205f, 0.208f, 0.215f, 1.0f) : ImVec4(0.775f, 0.772f, 0.758f, 1.0f);
}
ImVec4 consoleInk()
{
    return Theme::isDark() ? ImVec4(0.88f, 0.88f, 0.86f, 1.0f) : ImVec4(0.13f, 0.13f, 0.14f, 1.0f);
}


}  // namespace

void MixerView::consoleKnob(const char* id, const char* label, int style, ImVec2 pos, ImVec2 size, const char* text, bool scale)
{
    Parameter* p = params.find(id);
    if (!p)
        return;
    char value[24];
    if (!text) {
        std::snprintf(value, sizeof value, "%.1f", static_cast<double>(p->value()));
        text = value;
    }
    float t = p->normalized();
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(id);
    if (widgets::knob("ck", size, &t, label, text, static_cast<widgets::KnobStyle>(style), true, scale))
        p->setNormalized(t);
    ImGui::PopID();
}

void MixerView::drawConsoleStrip(int track, ImVec2 pos, float width, float height, float dt)
{
    const Strip& strip = strips[static_cast<std::size_t>(track)];
    if (!strip.level || !strip.pan || !strip.mute || !strip.solo)
        return;
    static const TrackPalette defaults;
    const int m = strip.machine ? packs.clampMachine(strip.machine->intValue()) : -1;
    const int s = m >= 0 && strip.sound ? packs.clampSound(m, strip.sound->intValue()) : -1;
    const Machine* machine = m >= 0 ? &packs.machines()[static_cast<std::size_t>(m)] : nullptr;
    const Sound* sound = s >= 0 ? &machine->sounds[static_cast<std::size_t>(s)] : nullptr;
    const DrumPreset* preset = strip.preset ? &DrumPresets::at(strip.preset->intValue()) : nullptr;
    const bool isLoop = ChannelMixer::isLoopTrack(track);
    const bool isChip = ChannelMixer::isChipTrack(track);
    const bool isInput = ChannelMixer::isInputTrack(track);
    const bool isDrone = ChannelMixer::isDroneTrack(track);
    const bool isGroup = ChannelMixer::isGroupTrack(track);
    const int group = isGroup ? track - ChannelMixer::groupTrack(0) : groupOf(track);
    const TrackPalette& palette = isGroup ? groupPalette(groupColourOf(group)) : isDrone || ChannelMixer::isProOneTrack(track) || ChannelMixer::isMc202Track(track) || ChannelMixer::isPartialsTrack(track) || ChannelMixer::isWaspTrack(track) || ChannelMixer::isPifTrack(track) || ChannelMixer::isLaikaTrack(track) ? dronePalette() : ChannelMixer::isMxrTrack(track) ? mxrPalette() : isInput ? inputPalette() : isChip ? chipPalette() : isLoop ? loopPalette() : ChannelMixer::isTb303Track(track) ? tb303Palette() : preset ? preset->palette : sound ? sound->palette : defaults;
    const bool isTb303 = ChannelMixer::isTb303Track(track);
    std::string name = isGroup ? groupName(group)
                     : isChip ? std::string(chip::typeName(engine.chips().type(track - ChannelMixer::chipTrack(0))))
                     : isInput ? inputName(track, engine)
                     : isDrone ? std::string(track == ChannelMixer::droneTrack(0) ? "DRONE" : "SWARM")
                     : ChannelMixer::isProOneTrack(track) ? "PRO1-" + std::to_string(track - ChannelMixer::proOneTrack(0) + 1)
                     : ChannelMixer::isMc202Track(track) ? std::string("MC-202")
                     : ChannelMixer::isPartialsTrack(track) ? std::string("PARTIALS")
                     : ChannelMixer::isWaspTrack(track) ? std::string("WASP")
                     : ChannelMixer::isPifTrack(track) ? std::string("PIF")
                     : ChannelMixer::isLaikaTrack(track) ? std::string("LAIKA")
                     : isLoop ? "LOOP " + std::to_string(track - ChannelMixer::loopTrack(0) + 1)
                     : isTb303 ? "303-" + std::to_string(track - Sequencer::poolSize + 1) : std::to_string(track + 1);
    if (preset)
        name += " " + preset->shortName;
    else if (sound)
        name += " " + sound->shortName;
    const std::string owner = ownerOf(track);

    ImGui::PushID(track);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + width, pos.y + height);
    draw->AddRectFilled(pos, end, ImGui::GetColorU32(consolePanel()), Theme::px(4.0f));
    const Theme::PaletteScope colours(consoleInk(), consolePanel());
    const Theme::AccentScope accent(palette.accent);
    draw->AddRect(pos, end, IM_COL32(0, 0, 0, 160), Theme::px(4.0f), Theme::px(1.0f));

    const float pad = Theme::px(5.0f), gap = Theme::px(5.0f);
    const float x = pos.x + pad, w = width - 2.0f * pad;
    float y = pos.y + pad;

    // in a group: its colour along the top
    if (!isGroup && group >= 0)
        draw->AddRectFilled(pos, ImVec2(end.x, pos.y + Theme::px(4.0f)), groupColourOf(group), Theme::px(4.0f), ImDrawFlags_RoundCornersTop);
    // its name on its colour; while GROUP is on, a tap on it picks the strip
    const float nameH = Theme::px(22.0f);
    const bool pick = grouping && !isGroup && static_cast<std::size_t>(track) < picked.size();
    const bool isPicked = pick && picked[static_cast<std::size_t>(track)];
    draw->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + nameH), palette.header, Theme::px(3.0f));
    widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + nameH), name.c_str(), Theme::px(12.0f), palette.headerText);
    if (isGroup && !grouping) {   // a group's name: a tap opens its page (its name, its colour)
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (ImGui::InvisibleButton("groupname", ImVec2(w, nameH))) groupPage = group;
    }
    if (pick) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (ImGui::InvisibleButton("pick", ImVec2(w, nameH))) picked[static_cast<std::size_t>(track)] = !isPicked;
        draw->AddRect(ImVec2(x - Theme::px(2.0f), y - Theme::px(2.0f)), ImVec2(x + w + Theme::px(2.0f), y + nameH + Theme::px(2.0f)),
                      isPicked ? IM_COL32(255, 220, 60, 255) : IM_COL32(255, 255, 255, 90), Theme::px(4.0f), Theme::px(isPicked ? 3.0f : 1.5f));
    }
    y += nameH + gap;

    // IN TRIM, red, with the phase key beside it
    const float knobH = Theme::px(16.0f) + w * 0.55f + Theme::px(6.0f);
    char text[24];
    if (Parameter* trim = params.find(owner + ".trim"))
        std::snprintf(text, sizeof text, "%+.1f dB", static_cast<double>(trim->value()));
    consoleKnob((owner + ".trim").c_str(), "IN TRIM", static_cast<int>(widgets::KnobStyle::red), ImVec2(x, y), ImVec2(w * 0.64f, knobH), text);
    if (Parameter* phase = params.find(owner + ".phase")) {
        const float kw = w * 0.32f;
        ImGui::SetCursorScreenPos(ImVec2(x + w - kw, y + Theme::px(22.0f)));
        if (widgets::squareKey("phase", ImVec2(kw, kw), "\xC3\x98", phase->boolValue()))   // the phase sign
            phase->set(phase->boolValue() ? 0.0f : 1.0f);
    }
    y += knobH;

    // PAN, blue
    const float p = strip.pan->value();
    if (std::fabs(p) < 0.02f) std::snprintf(text, sizeof text, "C");
    else std::snprintf(text, sizeof text, "%s %.0f", p < 0.0f ? "L" : "R", static_cast<double>(std::fabs(p) * 100.0f));
    consoleKnob((owner + ".pan").c_str(), "PAN", static_cast<int>(widgets::KnobStyle::blue), ImVec2(x + w * 0.18f, y), ImVec2(w * 0.64f, knobH), text);
    y += knobH;

    // the four sends, two by two: big knobs (no scale round them), each with PRE / POST under it
    const float sendKnobH = Theme::px(16.0f) + w * 0.5f, preH = Theme::px(15.0f);
    const float sendH = sendKnobH + preH + Theme::px(4.0f);
    for (int b = 0; b < ChannelMixer::busCount; ++b) {
        const std::string id = owner + ".send." + static_cast<char>('a' + b);
        char label[12];
        std::snprintf(label, sizeof label, "SEND %c", 'A' + b);
        if (const Parameter* send = params.find(id))
            std::snprintf(text, sizeof text, "%.0f%%", static_cast<double>(send->value() * 100.0f));
        const ImVec2 cell(x + static_cast<float>(b % 2) * w * 0.5f, y + static_cast<float>(b / 2) * sendH);
        consoleKnob(id.c_str(), label, static_cast<int>(widgets::KnobStyle::dark), cell, ImVec2(w * 0.5f, sendKnobH), text, false);
        if (Parameter* pre = params.find(owner + ".pre." + static_cast<char>('a' + b))) {
            const ImVec2 k0(cell.x + Theme::px(4.0f), cell.y + sendKnobH), k1(cell.x + w * 0.5f - Theme::px(4.0f), cell.y + sendKnobH + preH);
            ImGui::SetCursorScreenPos(k0);
            ImGui::PushID(b + 40);
            if (ImGui::InvisibleButton("pre", ImVec2(k1.x - k0.x, k1.y - k0.y))) pre->set(pre->boolValue() ? 0.0f : 1.0f);
            ImGui::PopID();
            const bool on = pre->boolValue();
            draw->AddRectFilled(k0, k1, on ? IM_COL32(236, 112, 70, 255) : IM_COL32(40, 40, 44, 255), Theme::px(3.0f));
            widgets::textCentered(k0, k1, on ? "PRE" : "POST", Theme::px(9.5f), on ? IM_COL32(20, 20, 22, 255) : IM_COL32(200, 200, 204, 255));
        }
    }
    y += 2.0f * sendH + gap;

    // FX and EXPAND, SOLO and CUT, then its presets
    const float keyH = Theme::px(30.0f);
    const float half = (w - gap) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::squareKey("fx", ImVec2(half, keyH), "FX", fxTarget == track || hasEffects(owner)))
        fxTarget = track;
    const bool open = expanded[static_cast<std::size_t>(track)];
    ImGui::SetCursorScreenPos(ImVec2(x + half + gap, y));
    if (widgets::squareKey("expand", ImVec2(half, keyH), open ? "> <" : "< >", open))
        expanded[static_cast<std::size_t>(track)] = !open;
    y += keyH + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::squareKey("solo", ImVec2(half, keyH), "SOLO", strip.solo->boolValue()))
        strip.solo->set(strip.solo->boolValue() ? 0.0f : 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(x + half + gap, y));
    if (widgets::squareKey("cut", ImVec2(half, keyH), "CUT", strip.mute->boolValue(), IM_COL32(176, 30, 28, 255)))
        strip.mute->set(strip.mute->boolValue() ? 0.0f : 1.0f);
    y += keyH + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (isGroup) {   // a group: FOLD its tracks' strips away, or UNGROUP them (a second tap)
        Parameter* fold = params.find(owner + ".fold");
        if (fold && widgets::squareKey("fold", ImVec2(half, Theme::px(26.0f)), fold->boolValue() ? "OPEN" : "FOLD", fold->boolValue(), 0, 9.0f))
            fold->set(fold->boolValue() ? 0.0f : 1.0f);
        ImGui::SetCursorScreenPos(ImVec2(x + half + gap, y));
        const bool asking = ungroupAsk == group;
        if (widgets::squareKey("ungroup", ImVec2(half, Theme::px(26.0f)), asking ? "SURE?" : "UNGRP", asking, IM_COL32(176, 30, 28, 255), 9.0f)) {
            if (asking) {
                for (int t = 0; t < ChannelMixer::trackCount; ++t)
                    if (groupOf(t) == group)
                        if (Parameter* g = params.find(mixerTrackOwner(t) + ".group")) g->set(0.0f);
                if (fold) fold->set(0.0f);
                ungroupAsk = -1;
            } else {
                ungroupAsk = group;
            }
        }
    } else if (widgets::squareKey("preset", ImVec2(w, Theme::px(26.0f)), "PRESET", presetTrack == track)) {
        presetTrack = track;
        presetName = "TRACK " + std::to_string(track + 1);
        presetChosen.clear();
    }
    y += Theme::px(26.0f) + gap;

    // the fader and its meter, with the scale beside it
    if (strip.level->value() <= strip.level->min() + 0.05f) std::snprintf(text, sizeof text, "OFF");
    else std::snprintf(text, sizeof text, "%+.1f", static_cast<double>(strip.level->value()));
    widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + Theme::px(14.0f)), text, Theme::px(11.0f), Theme::ink(Theme::textAlpha));
    y += Theme::px(16.0f);
    consoleFader(strip.level, engine.trackLevels(track), true, trackHolds[static_cast<std::size_t>(track)], x, y, w, end.y - pad, dt);
    ImGui::PopID();
}

void MixerView::consoleFader(Parameter* level, const LevelMeter::Reading& reading, bool metered, Hold& hold, float x, float y, float w,
                             float bottom, float dt, bool monitor)
{
    // the LEDs' colours: the console's orange and red, or the monitor's teal (used nowhere else)
    const ImU32 litUnder = monitor ? IM_COL32(60, 196, 204, 255) : IM_COL32(236, 112, 70, 255);
    const ImU32 litOver = monitor ? IM_COL32(170, 245, 255, 255) : IM_COL32(255, 70, 50, 255);
    const ImU32 darkUnder = monitor ? IM_COL32(20, 50, 54, 255) : IM_COL32(64, 34, 26, 255);
    const ImU32 darkOver = monitor ? IM_COL32(26, 62, 66, 255) : IM_COL32(70, 24, 20, 255);
    if (!level)
        return;
    const float meterW = w * 0.28f;
    const float capW = std::clamp((w - meterW) * 0.42f, Theme::px(18.0f), Theme::px(26.0f));
    const float capH = capW * 2.4f;
    const float top = y + Theme::px(8.0f);
    const float travel = bottom - capH * 0.5f - top;   // the cap's centre from +6 dB to the bottom, the cap within the strip
    const auto yOf = [&](float f) { return top + (1.0f - std::clamp(f, 0.0f, 1.0f)) * travel; };
    ImDrawList* d = ImGui::GetWindowDrawList();

    // the meter: two columns of LED segments, as the console's, on the fader's own scale
    const float peak = std::max(reading.peak[0], reading.peak[1]);
    const bool clipped = updateHold(hold, peak, reading.clips, dt);
    const float barW = (meterW - Theme::px(3.0f)) * 0.5f;
    const float segH = Theme::px(5.0f), segGap = Theme::px(2.0f);
    d->AddRectFilled(ImVec2(x - Theme::px(1.0f), top - Theme::px(2.0f)), ImVec2(x + meterW + Theme::px(1.0f), bottom), IM_COL32(18, 18, 20, 255),
                     Theme::px(2.0f));
    const float zeroF = (0.0f - floorDb) / (trackTopDb - floorDb);
    // Each column is one unlit bar and one lit bar, red above 0 dB, cut into segments by dark
    // lines laid across both columns at once - a few dozen rectangles where drawing every
    // segment took a few hundred, the mixer's single biggest share of what it drew.
    const float colTop = top - Theme::px(2.0f), colBottom = bottom - Theme::px(2.0f);
    const float zeroY = yOf(zeroF);
    const auto bar = [&](float bx, float y0, float y1, ImU32 under, ImU32 over) {   // split at 0 dB
        if (y1 <= y0) return;
        if (y0 < zeroY) d->AddRectFilled(ImVec2(bx, y0), ImVec2(bx + barW, std::min(y1, zeroY)), over);
        if (y1 > zeroY) d->AddRectFilled(ImVec2(bx, std::max(y0, zeroY)), ImVec2(bx + barW, y1), under);
    };
    const float segStep = segH + segGap;
    const auto snap = [&](float y) {   // up to the top of the segment that level reaches
        const float n = std::ceil((colBottom - y) / segStep);
        return colBottom - n * segStep + segGap;
    };
    for (int c = 0; c < 2; ++c) {
        const float rms = metered ? scale(reading.rms[c], trackTopDb) : 0.0f;
        const float pk = metered ? scale(reading.peak[c], trackTopDb) : 0.0f;
        const float bx = x + static_cast<float>(c) * (barW + Theme::px(3.0f));
        bar(bx, colTop, colBottom, darkUnder, darkOver);
        if (rms > 0.0f)
            bar(bx, std::max(colTop, snap(yOf(rms))), colBottom, litUnder, litOver);
        if (pk > 0.0f) {   // the peak's own segment
            const float py = std::max(colTop, snap(yOf(pk)));
            bar(bx, py, std::min(colBottom, py + segH), litUnder, litOver);
        }
    }
    for (float sy = colBottom - segH; sy - segGap > colTop; sy -= segStep)   // the gaps between segments
        d->AddRectFilled(ImVec2(x, sy - segGap), ImVec2(x + meterW, sy), IM_COL32(18, 18, 20, 255));
    for (int c = 0; c < 2; ++c) {
        const float bx = x + static_cast<float>(c) * (barW + Theme::px(3.0f));
        if (metered && hold.level > 1e-5f) {   // the held peak, a bright line
            const float hy = yOf(scale(hold.level, trackTopDb));
            d->AddLine(ImVec2(bx, hy), ImVec2(bx + barW, hy), IM_COL32(255, 200, 150, 255), Theme::px(1.5f));
        }
    }
    if (metered && clipped)
        d->AddRectFilled(ImVec2(x, top - Theme::px(8.0f)), ImVec2(x + meterW, top - Theme::px(3.0f)), IM_COL32(255, 40, 30, 255), Theme::px(1.0f));

    // the fader: a narrow slot and a tall, narrow cap riding in it, its scale on the right
    const float slotX = x + meterW + Theme::px(6.0f) + capW * 0.5f;
    d->AddRectFilled(ImVec2(slotX - Theme::px(2.5f), top - Theme::px(4.0f)), ImVec2(slotX + Theme::px(2.5f), bottom - Theme::px(4.0f)),
                     IM_COL32(8, 8, 10, 255), Theme::px(2.5f));
    const float dotX = slotX + capW * 0.5f + Theme::px(4.0f);
    static constexpr float marks[] = {6.0f, 0.0f, -5.0f, -10.0f, -20.0f, -30.0f, -40.0f, -50.0f};
    for (float db : marks) {
        const float my = yOf((db - floorDb) / (trackTopDb - floorDb));
        char mark[8];
        std::snprintf(mark, sizeof mark, "%.0f", static_cast<double>(std::fabs(db)));
        d->AddCircleFilled(ImVec2(dotX, my), Theme::px(1.3f), Theme::ink(Theme::labelAlpha), 6);
        widgets::textLeft(ImVec2(dotX + Theme::px(4.0f), my - Theme::px(6.0f)), ImVec2(x + w, my + Theme::px(6.0f)), mark, Theme::px(10.0f),
                          Theme::ink(Theme::labelAlpha));
    }
    widgets::textLeft(ImVec2(dotX + Theme::px(2.0f), bottom - Theme::px(16.0f)), ImVec2(x + w, bottom), "-inf", Theme::px(9.0f),
                      Theme::ink(Theme::labelAlpha));

    // the cap: dragged up and down, relative to where it is, so a touch never makes it jump
    float value = level->normalized();
    const float capY = yOf(value);
    ImGui::SetCursorScreenPos(ImVec2(x + meterW, top - capH * 0.5f));
    ImGui::InvisibleButton("fader", ImVec2(w - meterW, bottom - (top - capH * 0.5f)));   // within the strip
    const widgets::touch::Finger* finger = widgets::touch::drag();   // a fader each, for as many fingers
    const bool held = ImGui::IsItemActive() || finger;
    if (held) {
        const float dy = finger ? finger->delta.y : ImGui::GetIO().MouseDelta.y;
        if (dy != 0.0f) {
            value = std::clamp(value - dy / travel, 0.0f, 1.0f);
            level->setNormalized(value);
            if (std::fabs(level->value()) < zeroDetentDb)
                level->set(0.0f);
        }
    }
    // drawn as rounded shapes shaded afterwards, so the corners stay see-through
    const float r = Theme::px(3.0f);
    const ImVec2 c0(slotX - capW * 0.5f, capY - capH * 0.5f), c1(slotX + capW * 0.5f, capY + capH * 0.5f);
    const float midY = (c0.y + c1.y) * 0.5f;
    d->AddRectFilled(ImVec2(c0.x + Theme::px(1.0f), c0.y + Theme::px(3.0f)), ImVec2(c1.x + Theme::px(2.0f), c1.y + Theme::px(5.0f)), IM_COL32(0, 0, 0, 110), r);
    const auto shaded = [&](ImVec2 p0, ImVec2 p1, ImDrawFlags corners, ImU32 from, ImU32 to) {
        const int v = d->VtxBuffer.Size;
        d->AddRectFilled(p0, p1, IM_COL32_WHITE, r, corners);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, v, d->VtxBuffer.Size, ImVec2(p0.x, p0.y), ImVec2(p0.x, p1.y), from, to);
    };
    const int lift = held ? 18 : 0;   // a touch lightens it a little
    // the top and bottom halves each lit from above, a groove between them, as the console's
    shaded(c0, ImVec2(c1.x, midY), ImDrawFlags_RoundCornersTop, IM_COL32(196 + lift, 198 + lift, 200 + lift, 255), IM_COL32(128 + lift, 130 + lift, 134 + lift, 255));
    shaded(ImVec2(c0.x, midY), c1, ImDrawFlags_RoundCornersBottom, IM_COL32(150 + lift, 152 + lift, 156 + lift, 255), IM_COL32(92 + lift, 94 + lift, 98 + lift, 255));
    // the edge lit along its top, darker at the sides
    d->AddLine(ImVec2(c0.x + r, c0.y + Theme::px(1.0f)), ImVec2(c1.x - r, c0.y + Theme::px(1.0f)), IM_COL32(236, 236, 238, 220), Theme::px(1.0f));
    d->AddRectFilledMultiColor(ImVec2(c0.x, c0.y + r), ImVec2(c0.x + Theme::px(2.0f), c1.y - r), IM_COL32(0, 0, 0, 60), IM_COL32(0, 0, 0, 0),
                               IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 60));
    d->AddRectFilledMultiColor(ImVec2(c1.x - Theme::px(2.0f), c0.y + r), ImVec2(c1.x, c1.y - r), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 60),
                               IM_COL32(0, 0, 0, 60), IM_COL32(0, 0, 0, 0));
    // grip ridges near either end, and the white line to read across the middle
    for (int g = 0; g < 3; ++g) {
        const float gy0 = c0.y + capH * (0.10f + 0.06f * static_cast<float>(g));
        const float gy1 = c1.y - capH * (0.10f + 0.06f * static_cast<float>(g));
        for (float gy : {gy0, gy1}) {
            d->AddLine(ImVec2(c0.x + Theme::px(3.0f), gy), ImVec2(c1.x - Theme::px(3.0f), gy), IM_COL32(70, 70, 74, 200), Theme::px(1.0f));
            d->AddLine(ImVec2(c0.x + Theme::px(3.0f), gy + Theme::px(1.0f)), ImVec2(c1.x - Theme::px(3.0f), gy + Theme::px(1.0f)), IM_COL32(220, 220, 224, 90),
                       Theme::px(1.0f));
        }
    }
    d->AddRectFilled(ImVec2(c0.x, midY - Theme::px(2.5f)), ImVec2(c1.x, midY + Theme::px(2.5f)), IM_COL32(26, 26, 28, 255));
    d->AddLine(ImVec2(c0.x + Theme::px(1.0f), midY), ImVec2(c1.x - Theme::px(1.0f), midY), IM_COL32(245, 245, 245, 255), Theme::px(1.5f));
    d->AddRect(c0, c1, IM_COL32(30, 30, 34, 255), r, Theme::px(1.0f));
}

void MixerView::drawOutputStrip(int pair, ImVec2 pos, float width, float height, float dt)
{
    // an output pair as a console strip: its name and what feeds it, CUT, its fader with the
    // level of both its sides (as the interface gets them, after the fader)
    const std::string q = "out." + std::to_string(pair + 1);
    const ImVec2 end(pos.x + width, pos.y + height);
    ImGui::PushID(pair + 7800);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, end, ImGui::GetColorU32(consolePanel()), Theme::px(4.0f));
    const Theme::PaletteScope colours(consoleInk(), consolePanel());
    draw->AddRect(pos, end, IM_COL32(0, 0, 0, 160), Theme::px(4.0f), Theme::px(1.0f));
    const float pad = Theme::px(5.0f), x = pos.x + pad, w = width - 2.0f * pad;
    float y = pos.y + pad;
    char name[24];
    std::snprintf(name, sizeof name, "OUT %d/%d", 2 * pair + 1, 2 * pair + 2);
    const float nameH = Theme::px(22.0f);
    draw->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + nameH), IM_COL32(52, 56, 64, 255), Theme::px(3.0f));
    widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + nameH), name, Theme::px(12.0f), IM_COL32(240, 240, 244, 255));
    y += nameH + Theme::px(4.0f);
    // what it carries: MAIN (and PHONES on 1/2), the strips sent straight to it, the hardware mix
    std::string feeds;
    const Parameter* mainP = params.find("out.main");
    const Parameter* phonesP = params.find("out.phonesmaster");
    const int mainPair = mainP ? mainP->intValue() : 0;
    if (mainPair == pair) feeds += "MAIN ";
    if (pair == 0 && (mainPair == 0 || (phonesP && phonesP->boolValue()))) feeds += "PHONES ";
    int direct = 0;
    for (int t = 0; t < ChannelMixer::trackCount; ++t)
        if (const Parameter* o = params.find(mixerTrackOwner(t) + ".out")) {
            const int c = o->intValue();
            if ((c >= 1 && c <= ChannelMixer::maxOutputs && (c - 1) / 2 == pair) || c == ChannelMixer::maxOutputs + 1 + pair) ++direct;
        }
    if (direct > 0) feeds += std::to_string(direct) + " DIRECT ";
    for (int s = 0; s < 2; ++s)
        if (const Parameter* r = params.find("tascam.route." + std::to_string(2 * pair + s + 1)); r && r->intValue() <= 1) { feeds += "HW MIX "; break; }
    if (feeds.empty()) feeds = "-";
    widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + Theme::px(30.0f)), feeds.c_str(), Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
    y += Theme::px(34.0f);
    if (Parameter* m = params.find(q + ".mute")) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::squareKey("cut", ImVec2(w, Theme::px(30.0f)), "CUT", m->boolValue(), IM_COL32(176, 30, 28, 255))) m->set(m->boolValue() ? 0.0f : 1.0f);
    }
    y += Theme::px(36.0f);
    Parameter* level = params.find(q + ".level");
    char text[24];
    if (level) {
        if (level->value() <= level->min() + 0.05f) std::snprintf(text, sizeof text, "OFF");
        else std::snprintf(text, sizeof text, "%+.1f", static_cast<double>(level->value()));
        widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + Theme::px(14.0f)), text, Theme::px(11.0f), Theme::ink(Theme::textAlpha));
    }
    y += Theme::px(16.0f);
    LevelMeter::Reading reading;
    reading.peak = {engine.outputPeak(2 * pair), engine.outputPeak(2 * pair + 1)};
    reading.rms = {reading.peak[0] * 0.7f, reading.peak[1] * 0.7f};
    consoleFader(level, reading, engine.isRunning(), outputStripHolds[static_cast<std::size_t>(pair)], x, y, w, end.y - pad, dt);
    ImGui::PopID();
}

void MixerView::drawMonitorMixer(ImVec2 pos, ImVec2 size)
{
    const float dt = ImGui::GetIO().DeltaTime;
    const float gap = Theme::px(4.0f);
    const float stripW = (size.x - 16.0f * gap) / 17.0f;
    const bool present = tascam && tascam->present();
    for (int c = 0; c <= 16; ++c) {   // the sixteen inputs, then the mix
        const bool mix = c == 16;
        bool stereo = false;
        if (!mix && c % 2 == 1 && engine.inputStrip(c - 1, stereo) && stereo) continue;   // in its pair's strip
        const bool pair = !mix && c % 2 == 0 && engine.inputStrip(c, stereo) && stereo;
        const std::string q = mix ? "tascam." : "in." + std::to_string(c + 1) + ".hw.";
        const std::string monId = mix ? "tascam.mon" : "in." + std::to_string(c + 1) + ".mon";
        const ImVec2 at(pos.x + static_cast<float>(c) * (stripW + gap), pos.y);
        const ImVec2 end(at.x + stripW, pos.y + size.y);
        ImGui::PushID(c + 7000);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(at, end, ImGui::GetColorU32(consolePanel()), Theme::px(4.0f));
        const Theme::PaletteScope colours(consoleInk(), consolePanel());
        draw->AddRect(at, end, IM_COL32(0, 0, 0, 160), Theme::px(4.0f), Theme::px(1.0f));
        const float pad = Theme::px(5.0f), x = at.x + pad, w = stripW - 2.0f * pad;
        float y = at.y + pad;
        // its name on the monitor's teal
        const float nameH = Theme::px(22.0f);
        draw->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + nameH), IM_COL32(40, 150, 160, 255), Theme::px(3.0f));
        char name[24];
        if (mix) std::snprintf(name, sizeof name, "HW MIX");
        else if (pair) std::snprintf(name, sizeof name, "IN %d+%d", c + 1, c + 2);
        else std::snprintf(name, sizeof name, "IN %d", c + 1);
        widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + nameH), name, Theme::px(12.0f), IM_COL32(240, 252, 252, 255));
        y += nameH + Theme::px(5.0f);
        char text[24];
        // PAN, blue, as the mixer's
        const float knobH = Theme::px(16.0f) + w * 0.55f + Theme::px(6.0f);
        if (!mix) {
            if (const Parameter* pan = params.find(q + "pan")) {
                const int v = pan->intValue();
                if (v == 127) std::snprintf(text, sizeof text, "C");
                else std::snprintf(text, sizeof text, "%s %d", v < 127 ? "L" : "R", std::abs(v - 127));
            }
            consoleKnob((q + "pan").c_str(), pair ? "BALANCE" : "PAN", static_cast<int>(widgets::KnobStyle::blue), ImVec2(x + w * 0.18f, y),
                        ImVec2(w * 0.64f, knobH), text);
        }
        y += knobH;
        // SOLO and CUT, as the mixer's
        const float half = mix ? w : (w - Theme::px(4.0f)) * 0.5f;
        if (!mix)
            if (Parameter* s = params.find("in." + std::to_string(c + 1) + ".monsolo")) {
                ImGui::SetCursorScreenPos(ImVec2(x, y));
                if (widgets::squareKey("solo", ImVec2(half, Theme::px(30.0f)), "SOLO", s->boolValue())) s->set(s->boolValue() ? 0.0f : 1.0f);
            }
        if (Parameter* m = params.find(q + (mix ? "mastermute" : "mute"))) {
            ImGui::SetCursorScreenPos(ImVec2(mix ? x : x + half + Theme::px(4.0f), y));
            if (widgets::squareKey("cut", ImVec2(half, Theme::px(30.0f)), "CUT", m->boolValue(), IM_COL32(176, 30, 28, 255))) m->set(m->boolValue() ? 0.0f : 1.0f);
        }
        y += Theme::px(36.0f);
        // the fader and the hardware's meter
        Parameter* level = params.find(monId);
        if (level) {
            if (level->value() <= level->min() + 0.05f) std::snprintf(text, sizeof text, "OFF");
            else std::snprintf(text, sizeof text, "%+.1f", static_cast<double>(level->value()));
            widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + Theme::px(14.0f)), text, Theme::px(11.0f), Theme::ink(Theme::textAlpha));
        }
        y += Theme::px(16.0f);
        LevelMeter::Reading reading;
        if (present) {
            const float v = tascam->meter(mix ? 16 : c);
            const float r = mix ? tascam->meter(17) : pair ? tascam->meter(c + 1) : v;
            reading.peak = {v, r};
            reading.rms = {v * 0.7f, r * 0.7f};
        }
        consoleFader(level, reading, present, monitorHolds[static_cast<std::size_t>(c)], x, y, w, end.y - pad, dt, true);
        ImGui::PopID();
    }
}

void MixerView::drawConsoleBus(const char* id, const char* title, const Engine::BusLevels& bus, std::array<Hold, 2>& holds, ImVec2 pos,
                               ImVec2 size, float dt, int effectsTarget, bool withBuses)
{
    ImGui::PushID(id);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    draw->AddRectFilled(pos, end, ImGui::GetColorU32(consolePanel()), Theme::px(4.0f));
    const Theme::PaletteScope colours(consoleInk(), consolePanel());
    draw->AddRect(pos, end, IM_COL32(0, 0, 0, 160), Theme::px(4.0f), Theme::px(1.0f));
    const bool isInput = effectsTarget == inputTarget;
    Parameter* level = params.find(isInput ? "input.level" : "master.level");
    Parameter* pan = isInput ? params.find("input.pan") : nullptr;
    Parameter* mute = isInput ? params.find("input.mute") : nullptr;

    const float pad = Theme::px(5.0f), gap = Theme::px(5.0f);
    const float x = pos.x + pad, w = size.x - 2.0f * pad;
    float y = pos.y + pad;

    // its name, on the console's dark plate, and whether its device is there
    const float nameH = Theme::px(22.0f);
    draw->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + nameH), IM_COL32(22, 22, 24, 255), Theme::px(3.0f));
    widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + nameH), title, Theme::px(12.0f), IM_COL32(240, 240, 236, 255));
    y += nameH + Theme::px(2.0f);
    widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + Theme::px(12.0f)), bus.available ? "" : "NO DEVICE", Theme::px(9.0f),
                          IM_COL32(236, 112, 70, 255));
    y += Theme::px(12.0f) + gap;

    char text[24];
    const float knobH = Theme::px(16.0f) + w * 0.55f + Theme::px(6.0f);
    if (pan) {   // the input's pan, blue as the tracks'
        const float p = pan->value();
        if (std::fabs(p) < 0.02f) std::snprintf(text, sizeof text, "C");
        else std::snprintf(text, sizeof text, "%s %.0f", p < 0.0f ? "L" : "R", static_cast<double>(std::fabs(p) * 100.0f));
        consoleKnob("input.pan", "PAN", static_cast<int>(widgets::KnobStyle::blue), ImVec2(x + w * 0.18f, y), ImVec2(w * 0.64f, knobH), text);
        y += knobH + gap;
    }

    // FX and CUT (the input) or RESET (the mix), then the send buses' effects
    const float keyH = Theme::px(30.0f);
    const float half = (w - gap) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::squareKey("fx", ImVec2(half, keyH), "FX", fxTarget == effectsTarget || hasEffects(ownerOf(effectsTarget))))
        fxTarget = effectsTarget;
    ImGui::SetCursorScreenPos(ImVec2(x + half + gap, y));
    if (mute) {
        if (widgets::squareKey("cut", ImVec2(half, keyH), "CUT", mute->boolValue(), IM_COL32(176, 30, 28, 255)))
            mute->set(mute->boolValue() ? 0.0f : 1.0f);
        y += keyH + gap;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::squareKey("reset", ImVec2(w, Theme::px(26.0f)), "RESET", false))
            engine.resetLoudness();
        y += Theme::px(26.0f) + gap;
    } else {
        if (widgets::squareKey("reset", ImVec2(half, keyH), "RESET", false))
            engine.resetLoudness();
        y += keyH + gap;
    }
    if (withBuses) {
        for (int b = 0; b < ChannelMixer::busCount; ++b) {
            const int target = ChannelMixer::trackCount + b;
            char label[8];
            std::snprintf(label, sizeof label, "FX %c", 'A' + b);
            ImGui::PushID(b);
            ImGui::SetCursorScreenPos(ImVec2(x + static_cast<float>(b % 2) * (half + gap), y + static_cast<float>(b / 2) * (keyH + gap)));
            if (widgets::squareKey("bus", ImVec2(half, keyH), label, fxTarget == target || hasEffects(ownerOf(target))))
                fxTarget = target;
            ImGui::PopID();
        }
        y += 2.0f * (keyH + gap);
        // GROUP: pick strips by their names, then NEW GROUP puts them in a group of their own
        // (the first free one), UNGROUP takes them out of theirs
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::squareKey("grouping", ImVec2(w, keyH), grouping ? "DONE" : "GROUP", grouping)) {
            grouping = !grouping;
            picked.assign(ChannelMixer::trackCount, false);
        }
        y += keyH + gap;
        if (grouping) {
            int count = 0;
            for (bool p : picked) count += p ? 1 : 0;
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::squareKey("newgroup", ImVec2(w, keyH), "NEW GRP", false) && count > 0) {
                int free = -1;
                for (int g = 0; g < ChannelMixer::groupTracks && free < 0; ++g) {
                    bool used = false;
                    for (int t = 0; t < ChannelMixer::trackCount && !used; ++t)
                        used = groupOf(t) == g && !picked[static_cast<std::size_t>(t)];
                    if (!used) free = g;
                }
                if (free >= 0) {
                    for (int t = 0; t < ChannelMixer::trackCount; ++t)
                        if (picked[static_cast<std::size_t>(t)])
                            if (Parameter* g = params.find(mixerTrackOwner(t) + ".group")) g->set(static_cast<float>(free + 1));
                    if (Parameter* f = params.find(mixerTrackOwner(ChannelMixer::groupTrack(free)) + ".fold")) f->set(0.0f);
                    grouping = false;
                }
            }
            y += keyH + gap;
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::squareKey("ungrouppicked", ImVec2(w, keyH), "UNGRP", false) && count > 0) {
                for (int t = 0; t < ChannelMixer::trackCount; ++t)
                    if (picked[static_cast<std::size_t>(t)])
                        if (Parameter* g = params.find(mixerTrackOwner(t) + ".group")) g->set(0.0f);
                grouping = false;
            }
            y += keyH + gap;
        }
    }

    // the level, then the fader and its meter
    if (level && level->value() <= level->min() + 0.05f) std::snprintf(text, sizeof text, "OFF");
    else if (level) std::snprintf(text, sizeof text, "%+.1f", static_cast<double>(level->value()));
    else std::snprintf(text, sizeof text, "--");
    widgets::textCentered(ImVec2(x, y), ImVec2(x + w, y + Theme::px(14.0f)), text, Theme::px(11.0f), Theme::ink(Theme::textAlpha));
    y += Theme::px(16.0f);
    consoleFader(level, bus.level, bus.available, holds[0], x, y, w, end.y - pad, dt);
    ImGui::PopID();
}

void MixerView::drawEqPanel(int track, ImVec2 pos, ImVec2 size)
{
    if (hardwareStrip(ownerOf(track))) {   // the US-16x08's own EQ
        drawHwStage(ownerOf(track), 0, pos, size);
        return;
    }
    const std::string p = ownerOf(track) + ".eq";
    Parameter* on = params.find(p + ".on");
    if (!on)
        return;
    ImGui::PushID(track * 2 + 1000);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    draw->AddRectFilled(pos, end, ImGui::GetColorU32(consoleAddon()), Theme::px(4.0f));
    const Theme::PaletteScope colours(consoleInk(), consoleAddon());
    const float pad = Theme::px(8.0f), w = size.x - 2.0f * pad, x = pos.x + pad;
    float y = pos.y + pad;
    const int type = fx::eq;
    auto knob = [&](int v, const char* label, widgets::KnobStyle style, float kx, float kw) {
        char text[16];
        if (const Parameter* value = params.find(p + ".p" + std::to_string(v + 1)))
            fx::valueText(type, v, value->value(), text, sizeof text);
        consoleKnob((p + ".p" + std::to_string(v + 1)).c_str(), label, static_cast<int>(style), ImVec2(kx, y), ImVec2(kw, Theme::px(16.0f) + kw * 0.62f + Theme::px(8.0f)), text);
    };
    auto section = [&](const char* title) {
        draw->AddLine(ImVec2(x, y), ImVec2(x + w, y), Theme::ink(0.35f), Theme::px(1.0f));
        widgets::textLeft(ImVec2(x, y + Theme::px(2.0f)), ImVec2(x + w, y + Theme::px(20.0f)), title, Theme::px(14.0f), Theme::ink(0.8f));
        y += Theme::px(22.0f);
    };
    const float kw = w * 0.5f, rowH = Theme::px(16.0f) + kw * 0.62f + Theme::px(12.0f);

    // the EQ's power, lit when on: off, it costs nothing
    ImGui::SetCursorScreenPos(ImVec2(x + w - Theme::px(70.0f), y));
    if (widgets::squareKey("on", ImVec2(Theme::px(70.0f), Theme::px(30.0f)), "EQ", on->boolValue()))
        on->set(on->boolValue() ? 0.0f : 1.0f);
    widgets::textLeft(ImVec2(x, y), ImVec2(x + w * 0.6f, y + Theme::px(30.0f)), "EQUALISER", Theme::px(14.0f), Theme::ink(0.85f));
    y += Theme::px(38.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, on->boolValue() ? 1.0f : 0.5f);
    section("FILTERS");
    knob(4, "HP", widgets::KnobStyle::white, x, kw);       // LOW CUT
    knob(5, "LP", widgets::KnobStyle::white, x + kw, kw);  // HIGH CUT
    y += rowH;
    section("HF");
    knob(3, "GAIN", widgets::KnobStyle::red, x, kw);
    y += rowH;
    section("MF");
    knob(1, "GAIN", widgets::KnobStyle::green, x, kw);
    knob(2, "FREQ", widgets::KnobStyle::green, x + kw, kw);
    y += rowH;
    section("LF");
    knob(0, "GAIN", widgets::KnobStyle::brown, x, kw);
    ImGui::PopStyleVar();
    ImGui::PopID();
}

void MixerView::drawDynPanel(int track, ImVec2 pos, ImVec2 size)
{
    if (hardwareStrip(ownerOf(track))) {   // the US-16x08's own compressor
        drawHwStage(ownerOf(track), 1, pos, size);
        return;
    }
    const std::string p = ownerOf(track) + ".comp";
    Parameter* on = params.find(p + ".on");
    if (!on)
        return;
    ImGui::PushID(track * 2 + 1001);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    draw->AddRectFilled(pos, end, ImGui::GetColorU32(consoleAddon()), Theme::px(4.0f));
    const Theme::PaletteScope colours(consoleInk(), consoleAddon());
    const float pad = Theme::px(8.0f), w = size.x - 2.0f * pad, x = pos.x + pad;
    float y = pos.y + pad;
    const int type = fx::comp;
    const float ledW = Theme::px(34.0f);
    const float kw = (w - ledW) * 0.5f, rowH = Theme::px(16.0f) + kw * 0.62f + Theme::px(12.0f);
    auto knob = [&](int v, const char* label, float kx) {
        char text[16];
        if (const Parameter* value = params.find(p + ".p" + std::to_string(v + 1)))
            fx::valueText(type, v, value->value(), text, sizeof text);
        consoleKnob((p + ".p" + std::to_string(v + 1)).c_str(), label, static_cast<int>(widgets::KnobStyle::white), ImVec2(kx, y),
                    ImVec2(kw, Theme::px(16.0f) + kw * 0.62f + Theme::px(8.0f)), text);
    };
    ImGui::SetCursorScreenPos(ImVec2(x + w - Theme::px(70.0f), y));
    if (widgets::squareKey("on", ImVec2(Theme::px(70.0f), Theme::px(30.0f)), "DYN", on->boolValue()))
        on->set(on->boolValue() ? 0.0f : 1.0f);
    widgets::textLeft(ImVec2(x, y), ImVec2(x + w * 0.6f, y + Theme::px(30.0f)), "COMPRESSOR", Theme::px(14.0f), Theme::ink(0.85f));
    y += Theme::px(38.0f);
    const float top = y;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, on->boolValue() ? 1.0f : 0.5f);
    knob(1, "RATIO", x);
    knob(0, "THRESHOLD", x + kw);
    y += rowH;
    knob(2, "ATTACK", x);
    knob(3, "RELEASE", x + kw);
    y += rowH;
    knob(4, "MAKEUP", x);
    knob(5, "MIX", x + kw);
    ImGui::PopStyleVar();

    // gain reduction as the console's LEDs: 3, 6, 10, 14, 20 dB, from the bottom up
    const int slot = ChannelMixer::stripSlot(ChannelMixer::trackStripOwner(track), 1);
    const float reduction = on->boolValue() ? engine.insertReduction(slot) : 0.0f;
    static constexpr float steps[5] = {3.0f, 6.0f, 10.0f, 14.0f, 20.0f};
    const float lx = x + w - ledW * 0.5f;
    for (int i = 0; i < 5; ++i) {
        const float ly = top + Theme::px(24.0f) + static_cast<float>(4 - i) * Theme::px(24.0f);
        const bool lit = reduction >= steps[i];
        draw->AddCircleFilled(ImVec2(lx - Theme::px(8.0f), ly), Theme::px(6.0f), lit ? IM_COL32(255, 170, 70, 255) : IM_COL32(60, 40, 24, 255), 16);
        char t[4];
        std::snprintf(t, sizeof t, "%.0f", static_cast<double>(steps[i]));
        widgets::textLeft(ImVec2(lx, ly - Theme::px(7.0f)), ImVec2(lx + ledW, ly + Theme::px(7.0f)), t, Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
    }
    ImGui::PopID();
}

void MixerView::drawPresets(ImVec2 pos, ImVec2 size)
{
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("presets", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::background());
    const float pad = Theme::px(10.0f), gap = Theme::px(6.0f), headH = Theme::px(36.0f);
    const std::string owner = ownerOf(presetTrack);
    char title[48];
    std::snprintf(title, sizeof title, "TRACK %d  -  STRIP PRESETS", presetTrack + 1);
    widgets::textLeft(ImVec2(pos.x + pad, pos.y + pad), ImVec2(pos.x + size.x * 0.6f, pos.y + pad + headH), title, Theme::px(16.0f), Theme::ink(Theme::textAlpha));
    const float closeW = Theme::px(96.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - closeW, pos.y + pad));
    if (widgets::button("pclose", "CLOSE", ImVec2(closeW, headH)))
        presetTrack = -1;
    const float top = pos.y + pad + headH + gap;
    const float bottom = pos.y + size.y - pad;

    // the library: a tap loads one onto this strip
    const float listW = size.x * 0.38f;
    const std::vector<std::string> names = presets ? presets->names() : std::vector<std::string>{};
    const float rowH = Theme::px(38.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + pad, top));
    ImGui::BeginChild("plist", ImVec2(listW, bottom - top - rowH - gap), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    if (names.empty())
        widgets::textLeft(ImGui::GetCursorScreenPos(), ImVec2(ImGui::GetCursorScreenPos().x + listW, ImGui::GetCursorScreenPos().y + rowH),
                          "No presets yet: name this strip's settings and SAVE.", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    for (std::size_t i = 0; i < names.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (widgets::button("pick", names[i].c_str(), ImVec2(listW - Theme::px(20.0f), rowH), names[i] == presetChosen)) {
            presetChosen = names[i];
            presetName = names[i];
            if (presets)
                presets->apply(names[i], params, owner);
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SetCursorScreenPos(ImVec2(pos.x + pad, bottom - rowH));
    ImGui::BeginDisabled(presetChosen.empty());
    if (widgets::button("pdelete", "DELETE", ImVec2(listW - Theme::px(20.0f), rowH)) && presets) {
        presets->remove(presetChosen);
        presetChosen.clear();
    }
    ImGui::EndDisabled();

    // a name for this strip's settings, typed on the keys, and SAVE
    const float kx = pos.x + pad + listW + Theme::px(14.0f);
    const float kw = pos.x + size.x - pad - kx;
    const float fieldH = Theme::px(44.0f), saveW = Theme::px(130.0f);
    const ImVec2 f0(kx, top), f1(kx + kw - saveW - gap, top + fieldH);
    draw->AddRectFilled(f0, f1, Theme::ink(Theme::idleAlpha), Theme::px(7.0f));
    draw->AddRect(f0, f1, Theme::ink(Theme::outlineAlpha), Theme::px(7.0f), Theme::px(2.0f));
    widgets::textLeft(ImVec2(f0.x + Theme::px(12.0f), f0.y), f1, (presetName + "_").c_str(), Theme::px(19.0f), Theme::ink(Theme::textAlpha));
    ImGui::SetCursorScreenPos(ImVec2(kx + kw - saveW, top));
    if (widgets::button("psave", "SAVE", ImVec2(saveW, fieldH), true, presetName.empty()) && presets) {
        presets->save(presetName, params, owner);
        presetChosen = presetName;
    }
    static constexpr const char* rows[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_ "};
    const float ky = top + fieldH + gap;
    const float keyW = (kw - 9.0f * gap) / 10.0f;
    const float keyH = std::min(Theme::px(64.0f), (bottom - ky - 3.0f * gap) / 4.0f);
    for (int r = 0; r < 4; ++r) {
        int c = 0;
        for (const char* k = rows[r]; *k; ++k, ++c) {
            const char label[2] = {*k == ' ' ? '_' : *k, '\0'};
            ImGui::SetCursorScreenPos(ImVec2(kx + static_cast<float>(c) * (keyW + gap), ky + static_cast<float>(r) * (keyH + gap)));
            ImGui::PushID(r * 16 + c);
            if (widgets::button("pk", *k == ' ' ? "SPACE" : label, ImVec2(keyW, keyH)) && presetName.size() < 24)
                presetName += *k;
            ImGui::PopID();
        }
        if (r == 3) {
            const float dx = kx + static_cast<float>(c) * (keyW + gap);
            ImGui::SetCursorScreenPos(ImVec2(dx, ky + 3.0f * (keyH + gap)));
            if (widgets::button("pdel", "DEL", ImVec2(kx + kw - dx, keyH)) && !presetName.empty())
                presetName.pop_back();
        }
    }
    ImGui::EndChild();
}

void MixerView::drawBus(const char* id, const char* title, const Engine::BusLevels& bus, std::array<Hold, 2>& holds,
                        ImVec2 pos, ImVec2 size, float dt, int effectsTarget, bool withBuses)
{
    // Laid out as a track strip: pan (the input) or the name (the mix) on top, the level
    // readout, the fader with the level inside it, and the buttons down the side.
    ImGui::PushID(id);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::ink(Theme::idleAlpha * 0.6f), Theme::px(4.0f));
    const bool isInput = effectsTarget == inputTarget;
    Parameter* level = params.find(isInput ? "input.level" : "master.level");
    Parameter* pan = isInput ? params.find("input.pan") : nullptr;
    Parameter* mute = isInput ? params.find("input.mute") : nullptr;

    const float inset = Theme::px(3.0f);
    const float innerX = pos.x + inset;
    const float innerW = size.x - 2.0f * inset;
    float y = pos.y + inset;

    const float panH = Theme::px(20.0f);
    if (pan) {
        ImGui::SetCursorScreenPos(ImVec2(innerX, y));
        float p = pan->value();
        if (widgets::bipolarSlider("pan", ImVec2(innerW, panH), &p))
            pan->set(p);
    } else {
        widgets::textCentered(ImVec2(innerX, y), ImVec2(innerX + innerW, y + panH), title, Theme::px(12.0f),
                              Theme::ink(Theme::textAlpha));
    }
    y += panH + inset;

    char readout[16] = "--";
    if (level && level->value() <= level->min() + 0.05f)
        std::snprintf(readout, sizeof readout, "OFF");
    else if (level)
        std::snprintf(readout, sizeof readout, "%+.1f", static_cast<double>(level->value()));
    const float readoutH = Theme::px(14.0f);
    widgets::textCentered(ImVec2(innerX, y), ImVec2(innerX + innerW, y + readoutH), readout, Theme::px(11.0f),
                          Theme::ink(Theme::textAlpha));
    y += readoutH + inset;

    const float sideW = Theme::px(sideWidth);
    const float faderW = innerW - sideW - inset;
    const float bottom = pos.y + size.y - inset;
    const bool clipL = updateHold(holds[0], bus.level.peak[0], bus.level.clips, dt);
    const bool clipR = updateHold(holds[1], bus.level.peak[1], bus.level.clips, dt);
    widgets::FaderMeter meter;
    meter.clipped = clipL || clipR;
    meter.peak = scale(std::max(bus.level.peak[0], bus.level.peak[1]), trackTopDb);
    meter.rms = scale(std::max(bus.level.rms[0], bus.level.rms[1]), trackTopDb);
    const float held = std::max(holds[0].level, holds[1].level);
    meter.hold = held > 1e-5f ? scale(held, trackTopDb) : 0.0f;
    meter.color = Theme::ink(Theme::enabledAlpha);
    widgets::FaderLook look;
    look.meter = bus.available ? &meter : nullptr;   // no device: the fader still sets the level
    look.mark = (0.0f - floorDb) / (trackTopDb - floorDb);
    look.thumb = true;
    if (level) {
        ImGui::SetCursorScreenPos(ImVec2(innerX + Theme::px(2.0f), y));
        float value = level->normalized();
        if (widgets::fader("fader", ImVec2(faderW - Theme::px(2.0f), bottom - y), &value, look)) {
            level->setNormalized(value);
            if (std::fabs(level->value()) < zeroDetentDb)
                level->set(0.0f);
        }
    }

    // down the side: mute (the input), FX, the send buses (the mix), and RESET of the meters
    const float sideX = innerX + innerW - sideW;
    const float buttonH = Theme::px(26.0f);
    float by = y;
    const auto sideButton = [&](const char* bid, const char* label, bool on) {
        ImGui::SetCursorScreenPos(ImVec2(sideX, by));
        const bool tapped = widgets::button(bid, label, ImVec2(sideW, buttonH), on);
        by += buttonH + inset;
        return tapped;
    };
    if (mute && sideButton("mute", "M", mute->boolValue()))
        mute->set(mute->boolValue() ? 0.0f : 1.0f);
    if (sideButton("fx", "FX", fxTarget == effectsTarget || hasEffects(ownerOf(effectsTarget))))
        fxTarget = effectsTarget;
    if (withBuses) {
        for (int b = 0; b < ChannelMixer::busCount; ++b) {
            const int target = ChannelMixer::trackCount + b;
            const char label[2] = {static_cast<char>('A' + b), '\0'};
            ImGui::PushID(b);
            if (sideButton("bus", label, fxTarget == target || hasEffects(ownerOf(target))))
                fxTarget = target;
            ImGui::PopID();
        }
    }
    if (sideButton("reset", "R", false))
        engine.resetLoudness();

    // the name along the rest of the side, as on a track strip
    if (bottom - by > Theme::px(20.0f)) {
        drawList->AddRectFilled(ImVec2(sideX, by), ImVec2(sideX + sideW, bottom), Theme::ink(Theme::groupAlpha), Theme::px(4.0f));
        widgets::textVertical(ImVec2(sideX, by + Theme::px(4.0f)), ImVec2(sideX + sideW, bottom - Theme::px(4.0f)),
                              bus.available ? title : "NO DEVICE", Theme::px(13.0f), Theme::ink(Theme::textAlpha));
    }
    ImGui::PopID();
}

void MixerView::drawEffects(ImVec2 pos, ImVec2 size)
{
    const bool isTrack = fxTarget < ChannelMixer::trackCount;
    const bool isBus = !isTrack && fxTarget < masterTarget;
    const int bus = fxTarget - ChannelMixer::trackCount;
    const std::string owner = ownerOf(fxTarget);

    // what it is called and its colours, as on its strip
    static const TrackPalette defaults;
    const TrackPalette* palette = &defaults;
    std::string title = isBus ? std::string("BUS ") + static_cast<char>('A' + bus)
                      : fxTarget == masterTarget ? std::string("MIX")
                      : fxTarget == inputTarget ? std::string("INPUT")
                      : "TRACK " + std::to_string(fxTarget + 1);
    if (isTrack && fxTarget < static_cast<int>(strips.size())) {
        const Strip& strip = strips[static_cast<std::size_t>(fxTarget)];
        if (strip.preset) {
            const DrumPreset& preset = DrumPresets::at(strip.preset->intValue());
            palette = &preset.palette;
            title = preset.name + "  (DRUMSYNTH TRACK " + std::to_string(fxTarget + 1) + ")";
        } else if (strip.machine && strip.sound) {
            const int m = packs.clampMachine(strip.machine->intValue());
            const int s = m >= 0 ? packs.clampSound(m, strip.sound->intValue()) : -1;
            if (s >= 0) {
                const Machine& machine = packs.machines()[static_cast<std::size_t>(m)];
                palette = &machine.sounds[static_cast<std::size_t>(s)].palette;
                title = machine.displayName + " " + machine.sounds[static_cast<std::size_t>(s)].name;
            }
        }
    }
    const Theme::AccentScope accent(palette->accent);

    // its own child window, submitted last, so it sits over the strips
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("effects", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::background());

    const float pad = Theme::px(8.0f);
    const float gap = Theme::px(8.0f);
    const float headH = Theme::px(36.0f);
    widgets::textLeft(ImVec2(pos.x + pad, pos.y + pad), ImVec2(pos.x + size.x * 0.75f, pos.y + pad + headH),
                      title.c_str(), Theme::px(16.0f), Theme::ink(Theme::textAlpha));
    const float closeW = Theme::px(96.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - closeW, pos.y + pad));
    if (widgets::button("fxclose", "CLOSE", ImVec2(closeW, headH)))
        fxTarget = -1;
    // between the name and CLOSE: the strip's level going into its inserts and coming out
    const float metersX = pos.x + size.x * 0.40f;
    drawEffectsMeters(ImVec2(metersX, pos.y + pad), ImVec2(pos.x + size.x - pad - closeW - Theme::px(16.0f) - metersX, headH));

    // under the inserts: a track's or the input's sends, or a bus's level
    const bool hasSends = isTrack || fxTarget == inputTarget;
    const bool barRow = hasSends || isBus;
    const float barH = barRow ? Theme::px(34.0f) : 0.0f;
    const float top = pos.y + pad + headH + gap;
    const float rowsH = pos.y + size.y - pad - top - (barRow ? barH + gap : 0.0f);
    const float rowH = std::min(Theme::px(186.0f), (rowsH - gap) * 0.5f);   // an insert's row: a knob's height, not half the page
    drawInsertList(owner, ImVec2(pos.x + pad, top - Theme::px(6.0f)), ImVec2(size.x - 2.0f * pad, rowsH + Theme::px(6.0f)), rowH, gap);

    const float y = pos.y + size.y - pad - barH;
    const float labelW = Theme::px(hasSends ? 30.0f : 64.0f);
    const float valueW = Theme::px(hasSends ? 40.0f : 48.0f);
    auto bar = [&](const char* id, const char* label, Parameter* param, const char* valueText, float x, float w) {
        widgets::textLeft(ImVec2(x, y), ImVec2(x + labelW, y + barH), label, Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        ImGui::SetCursorScreenPos(ImVec2(x + labelW, y));
        float v = param->normalized();
        if (widgets::slider(id, ImVec2(w - labelW - valueW, barH), &v))
            param->setNormalized(v);
        widgets::textLeft(ImVec2(x + w - valueW + Theme::px(6.0f), y), ImVec2(x + w, y + barH), valueText, Theme::px(13.0f),
                          Theme::ink(Theme::textAlpha));
    };
    if (hasSends) {   // the input sends to the buses as a track does
        const float sendW = (size.x - 2.0f * pad - gap * static_cast<float>(ChannelMixer::busCount - 1)) / static_cast<float>(ChannelMixer::busCount);
        for (int b = 0; b < ChannelMixer::busCount; ++b) {
            Parameter* send = params.find(owner + ".send." + static_cast<char>('a' + b));
            if (!send)
                continue;
            char label[16], value[16];
            std::snprintf(label, sizeof label, "%c", 'A' + b);
            std::snprintf(value, sizeof value, "%.0f%%", static_cast<double>(send->value()) * 100.0);
            ImGui::PushID(b);
            bar("send", label, send, value, pos.x + pad + static_cast<float>(b) * (sendW + gap), sendW);
            ImGui::PopID();
        }
    } else if (isBus) {
        if (Parameter* level = params.find(owner + ".level")) {
            char value[16];
            if (level->value() <= level->min() + 0.05f)
                std::snprintf(value, sizeof value, "OFF");
            else
                std::snprintf(value, sizeof value, "%+.1f", static_cast<double>(level->value()));
            bar("level", "RETURN", level, value, pos.x + pad, size.x - 2.0f * pad);
        }
    }
    ImGui::EndChild();
}

void MixerView::drawEffectsMeters(ImVec2 pos, ImVec2 size)
{
    // PRE and POST side by side, each a stereo pair of bars from -60 to +6 dB and the louder
    // side's peak; red past 0 dB
    if (size.x < Theme::px(200.0f))
        return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const char* names[2] = {"PRE", "POST"};
    const float labelW = Theme::px(42.0f), valueW = Theme::px(62.0f), between = Theme::px(20.0f);
    const float each = (size.x - between) * 0.5f;
    constexpr float floorDb = -60.0f, ceilDb = 6.0f;
    const float barGap = Theme::px(3.0f), inset = Theme::px(6.0f);
    const float barH = (size.y - 2.0f * inset - barGap) * 0.5f;
    for (int m = 0; m < 2; ++m) {
        const LevelMeter::Reading r = engine.effectsLevel(m == 1);
        const float x = pos.x + static_cast<float>(m) * (each + between);
        widgets::textLeft(ImVec2(x, pos.y), ImVec2(x + labelW, pos.y + size.y), names[m], Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        const float b0 = x + labelW, b1 = x + each - valueW;
        const auto at = [&](float db) { return b0 + (std::clamp(db, floorDb, ceilDb) - floorDb) / (ceilDb - floorDb) * (b1 - b0); };
        float loudest = -200.0f;
        for (int c = 0; c < 2; ++c) {
            const float peak = r.peak[static_cast<std::size_t>(c)];
            const float db = peak > 1e-7f ? 20.0f * std::log10(peak) : -200.0f;
            loudest = std::max(loudest, db);
            const float y0 = pos.y + inset + static_cast<float>(c) * (barH + barGap), y1 = y0 + barH;
            dl->AddRectFilled(ImVec2(b0, y0), ImVec2(b1, y1), Theme::ink(Theme::idleAlpha), Theme::px(2.0f));
            if (db > floorDb) {
                dl->AddRectFilled(ImVec2(b0, y0), ImVec2(std::min(at(db), at(0.0f)), y1), Theme::accent(0.9f), Theme::px(2.0f));
                if (db > 0.0f)
                    dl->AddRectFilled(ImVec2(at(0.0f), y0), ImVec2(at(db), y1), IM_COL32(226, 58, 40, 255), Theme::px(2.0f));
            }
        }
        // 0 dB and -12 dB marks across both bars
        for (float mark : {-12.0f, 0.0f})
            dl->AddLine(ImVec2(at(mark), pos.y + inset - Theme::px(2.0f)), ImVec2(at(mark), pos.y + size.y - inset + Theme::px(2.0f)),
                        Theme::ink(Theme::labelAlpha), Theme::px(1.0f));
        char text[16];
        if (loudest > floorDb) std::snprintf(text, sizeof text, "%+.1f", static_cast<double>(loudest));
        else std::snprintf(text, sizeof text, "-INF");
        widgets::textLeft(ImVec2(b1 + Theme::px(8.0f), pos.y), ImVec2(x + each, pos.y + size.y), text, Theme::px(13.0f),
                          loudest > 0.0f ? IM_COL32(226, 58, 40, 255) : Theme::ink(Theme::textAlpha));
    }
}

float MixerView::fxKnob(const char* id, Parameter* value, const char* label, const char* text, ImVec2 pos, float height, int steps,
                         float width)
{
    const FxLook look = fxLook(label);
    const float w = width > 0.0f ? width : Theme::px(look.big ? 128.0f : 98.0f);
    float t = steps > 1 ? value->value() / static_cast<float>(steps - 1) : value->value();
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(id);
    if (widgets::knob("k", ImVec2(w, height), &t, label, text, look.style, false))
        value->set(steps > 1 ? std::round(t * static_cast<float>(steps - 1)) : t);
    ImGui::PopID();
    return w;
}

void MixerView::drawInsert(const std::string& owner, int insert, ImVec2 pos, ImVec2 size)
{
    const std::string p = owner + ".fx" + std::to_string(insert + 1);
    Parameter* type = params.find(p + ".type");
    if (!type)
        return;
    char name[24];
    std::snprintf(name, sizeof name, "INSERT %d", insert + 1);
    const ImVec4 in = widgets::groupBox(pos, size, name);
    const float gap = Theme::px(6.0f);
    ImGui::PushID(insert);

    // The left column: the effect type as a list, the same "- name +" control as everywhere
    // else (the list of effects will grow), and under it the effect's choices, if it has any
    // (the ladder's MODE, the drive's MODEL), as lists too - each a button's height, since the
    // list's - and + are as wide as it is tall.
    const float leftW = Theme::px(176.0f);
    const float choiceH = Theme::px(44.0f);
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    int chosen = type->intValue();
    char title[48];
    std::snprintf(title, sizeof title, "%s  ->  EFFECT", name);
    if (widgets::choice("type", title, chosen, fx::typeCount, [](int t) { return std::string(fx::typeInfo(t).name); },
                        ImVec2(leftW, choiceH)) && chosen != type->intValue()) {
        // the outboard Stardust takes a unit nobody else holds; with all four taken, a step
        // with - or + goes on past it and a pick from the list is refused with a notice
        int unit = -1;
        if (chosen == fx::stardust && (unit = freeStardustUnit(p)) < 0) {
            const int step = widgets::choiceStep();
            chosen = step != 0 ? std::clamp(chosen + step, 0, fx::typeCount - 1) : type->intValue();
            if (step == 0 || chosen == fx::stardust) {
                chosen = type->intValue();
                stardustFull = true;
            }
        }
        if (chosen != type->intValue()) {
            type->set(static_cast<float>(chosen));
            // a new effect starts from its own defaults
            for (int v = 0; v < fx::paramsPerSlot; ++v)
                if (Parameter* value = params.find(p + ".p" + std::to_string(v + 1)))
                    value->set(fx::typeInfo(chosen).params[static_cast<std::size_t>(v)].def);
            if (chosen == fx::stardust)
                if (Parameter* value = params.find(p + ".p" + std::to_string(fx::stardustUnitParam + 1)))
                    value->set(fx::optionValue(unit, fx::stardustUnits));
        }
    }

    // the order: up runs it earlier in the chain, down later
    const float moveH = Theme::px(30.0f);
    const bool filled = type->intValue() != fx::none;
    if (filled) {
        const float half = (leftW - gap) * 0.5f;
        ImGui::SetCursorScreenPos(ImVec2(in.x, in.y + choiceH + gap));
        if (widgets::button("up", "UP", ImVec2(half, moveH), false, insert == 0))
            swapInserts(owner, insert, insert - 1);
        ImGui::SetCursorScreenPos(ImVec2(in.x + half + gap, in.y + choiceH + gap));
        if (widgets::button("down", "DOWN", ImVec2(half, moveH), false, insert + 1 >= ChannelMixer::insertCount))
            swapInserts(owner, insert, insert + 1);
    }

    const fx::TypeInfo& info = fx::typeInfo(type->intValue());
    const float x0 = in.x + leftW + gap * 3.0f;
    if (info.paramCount == 0) {
        widgets::textLeft(ImVec2(x0, in.y), ImVec2(in.z, in.w), "EMPTY - choose an effect", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        ImGui::PopID();
        return;
    }
    if (type->intValue() == fx::alienator) {   // its own panel, after the pedal
        drawAlienator(p, type->index(), ImVec4(x0, in.y, in.z, in.w));
        ImGui::PopID();
        return;
    }

    // the choices under the type, the values as knobs side by side - above a reduction meter,
    // for an effect that compresses
    const bool compresses = type->intValue() == fx::tube2k2m;
    const float meterH = compresses ? Theme::px(22.0f) : 0.0f;
    const float knobBottom = in.w - meterH;
    float x = x0;
    float choiceY = in.y + choiceH + gap + (filled ? moveH + gap : 0.0f);
    for (int v = 0; v < info.paramCount; ++v) {
        const fx::ParamInfo& pi = info.params[static_cast<std::size_t>(v)];
        Parameter* value = params.find(p + ".p" + std::to_string(v + 1));
        if (!value)
            continue;
        ImGui::PushID(100 + v);
        if (pi.options > 0) {
            // under the type while there is room; past that, in the row with the knobs
            const bool under = choiceY + Theme::px(14.0f) + choiceH <= in.w + Theme::px(2.0f);
            const float cx = under ? in.x : x, cy = under ? choiceY : in.y + (knobBottom - in.y - choiceH) * 0.5f - Theme::px(7.0f);
            widgets::textLeft(ImVec2(cx, cy), ImVec2(cx + leftW, cy + Theme::px(14.0f)), pi.label, Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
            ImGui::SetCursorScreenPos(ImVec2(cx, cy + Theme::px(14.0f)));
            int option = fx::optionIndex(value->value(), pi.options);
            std::snprintf(title, sizeof title, "%s  ->  %s", name, pi.label);
            const char* const* names = pi.names;
            if (widgets::choice("option", title, option, pi.options, [names](int o) { return std::string(names[o]); },
                                ImVec2(leftW, choiceH)))
                value->set(fx::optionValue(option, pi.options));
            if (under) choiceY += choiceH + Theme::px(14.0f) + gap;
            else x += leftW + gap;
        } else {
            char text[16];
            fx::valueText(type->intValue(), v, value->value(), text, sizeof text);
            x += fxKnob("value", value, pi.label, text, ImVec2(x, in.y), knobBottom - in.y) + gap;
        }
        ImGui::PopID();
    }
    if (type->intValue() == fx::stardust) {   // the unit's own values, after SEND and RETURN
        const Parameter* unitParam = params.find(p + ".p" + std::to_string(fx::stardustUnitParam + 1));
        const int unit = unitParam ? fx::optionIndex(unitParam->value(), fx::stardustUnits) : 0;
        if (in.z - x > Theme::px(240.0f))
            drawStardustSections(unit, ImVec2(x + gap, in.y), ImVec2(in.z - x - gap, knobBottom - in.y));
    }
    if (compresses) {
        // gain reduction from the right, held and falling 20 dB a second, as the strip's is
        const float reduction = engine.insertReduction(type->index());
        float& shown = insertReductionShown[static_cast<std::size_t>(std::clamp(type->index(), 0, ChannelMixer::slotCount - 1))];
        shown = std::max(reduction, shown - ImGui::GetIO().DeltaTime * 20.0f);
        const float y0 = knobBottom + Theme::px(4.0f), y1 = in.w;
        const float labelW = Theme::px(84.0f);
        widgets::textLeft(ImVec2(x0, y0), ImVec2(x0 + labelW, y1), "REDUCTION", Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
        const ImVec2 m0(x0 + labelW, y0 + Theme::px(3.0f)), m1(in.z - Theme::px(70.0f), y1 - Theme::px(3.0f));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(m0, m1, Theme::ink(Theme::idleAlpha), Theme::px(3.0f));
        const float w = std::min(1.0f, shown / 30.0f) * (m1.x - m0.x);
        if (w > 0.5f) dl->AddRectFilled(ImVec2(m1.x - w, m0.y), m1, Theme::accent(0.9f), Theme::px(3.0f));
        char text[16];
        std::snprintf(text, sizeof text, "-%.1fdB", static_cast<double>(shown));
        widgets::textLeft(ImVec2(m1.x + Theme::px(8.0f), y0), ImVec2(in.z, y1), text, Theme::px(11.0f), Theme::ink(Theme::textAlpha));
    }
    ImGui::PopID();
}

void MixerView::drawAlienator(const std::string& p, int slot, ImVec4 area)
{
    const auto P = [&](int k) { return params.find(p + ".p" + std::to_string(k + 1)); };
    Parameter* mode = P(alien::mode);
    Parameter* bitsP = P(alien::depth);
    Parameter* rhythm = P(alien::rhythm);
    Parameter* period = P(alien::period);
    Parameter* orient = P(alien::orient);
    if (!mode || !bitsP || !rhythm || !period || !orient)
        return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // the face: 2.45 of its height wide, as big as the box allows; everything in units of its height
    const float aw = area.z - area.x, ah = area.w - area.y;
    const float H = std::max(Theme::px(120.0f), std::min(ah, aw / 2.45f));
    const float W = H * 2.45f;
    const float fx = area.x, fy = area.y + std::max(0.0f, ah - H) * 0.5f;
    const auto at = [&](float u, float v) { return ImVec2(fx + u * H, fy + v * H); };
    const ImU32 blue = IM_COL32(38, 92, 168, 255);
    const ImU32 face = Theme::mix(Theme::background(), blue, 0.07f);
    const ImU32 blob = Theme::mix(Theme::background(), blue, 0.30f);
    dl->AddRectFilled(ImVec2(fx, fy), ImVec2(fx + W, fy + H), face, H * 0.07f);
    dl->AddRect(ImVec2(fx, fy), ImVec2(fx + W, fy + H), Theme::mix(Theme::background(), blue, 0.45f), H * 0.07f, Theme::px(1.5f));

    const ImVec2 c = at(0.98f, 0.52f);
    const float R = 0.46f * H;
    struct K { int param; float u, v; const char* label; };
    const K knobs[] = {{alien::cutoff, 0.25f, 0.27f, "CUTOFF"},     {alien::reso, 0.25f, 0.76f, "RESO"},
                       {alien::drive, 1.66f, 0.27f, "INPUT DRIVE"}, {alien::output, 2.0f, 0.27f, "OUTPUT"},
                       {alien::rate, 1.66f, 0.76f, "SAMPLE RATE"},  {alien::mix, 2.0f, 0.76f, "MIX"}};
    // the blue shapes the pedal's knobs sit on, joined to the selector
    for (const K& k : knobs) {
        const ImVec2 m = at(k.u, k.v + 0.02f);
        dl->AddLine(c, m, blob, H * 0.12f);
        dl->AddCircleFilled(m, H * 0.15f, blob, 32);
    }
    dl->AddCircleFilled(c, R * 1.07f, blob, 64);
    dl->AddCircleFilled(c, R * 0.98f, face, 64);
    const float kw = 0.33f * H, kh = 0.46f * H;
    for (const K& k : knobs) {
        Parameter* value = P(k.param);
        if (!value) continue;
        char text[16];
        fx::valueText(fx::alienator, k.param, value->value(), text, sizeof text);
        ImGui::PushID(k.param);
        Theme::AccentScope tint(blue);
        fxKnob("k", value, k.label, text, ImVec2(at(k.u, k.v).x - kw * 0.5f, at(k.u, k.v).y - kh * 0.5f), kh, 0, kw);
        ImGui::PopID();
    }

    // the selector: eight modes round it, each with its LED; the 12-bit word's ring inside
    const int m = fx::optionIndex(mode->value(), alien::modeCount);
    const bool blink = rhythm->value() >= 0.5f;
    const int bits = alien::depthBits(bitsP->value());
    const std::uint32_t act = engine.insertActivity(slot);
    std::array<float, 12>& leds = alienLeds[slot];
    for (int b = 0; b < 12; ++b) leds[static_cast<std::size_t>(b)] = std::max(leds[static_cast<std::size_t>(b)] * 0.8f, (act >> b) & 1u ? 1.0f : 0.0f);
    const bool gateOn = !blink || (act & alien::gateBit) != 0;
    static const float modeDeg[alien::modeCount] = {135.0f, 45.0f, 180.0f, -150.0f, -120.0f, -90.0f, -60.0f, -30.0f};
    static const char* modeLabel[alien::modeCount] = {"MAG", "BIN", "FOLD I", "FOLD II", "FOLD III", "FOLD IV", "SWAP I", "SWAP II"};
    const auto dir = [](float deg) { const float a = deg * 3.14159265f / 180.0f; return ImVec2(std::cos(a), std::sin(a)); };
    const ImU32 red = IM_COL32(226, 58, 40, 255);
    const auto redA = [](float a) { return IM_COL32(226, 58, 40, static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f)); };
    for (int k = 0; k < alien::modeCount; ++k) {
        const ImVec2 d = dir(modeDeg[k]);
        const ImVec2 led(c.x + d.x * R * 0.66f, c.y + d.y * R * 0.66f);
        const ImVec2 tp(c.x + d.x * R * 0.83f, c.y + d.y * R * 0.83f);
        const bool sel = k == m;
        dl->AddCircleFilled(led, H * 0.022f, sel && gateOn ? red : redA(0.18f), 12);
        const float tw = H * 0.24f, th = H * 0.07f;
        const ImVec4 box(tp.x - tw * 0.5f, tp.y - th * 0.5f, tp.x + tw * 0.5f, tp.y + th * 0.5f);
        widgets::textCentered(ImVec2(box.x, box.y), ImVec2(box.z, box.w), modeLabel[k], H * 0.05f, sel ? blue : Theme::ink(Theme::labelAlpha));
        // a tap: that mode, steady; on the one already chosen, steady <-> blinking
        ImGui::SetCursorScreenPos(ImVec2(box.x, box.y - th * 0.3f));
        ImGui::PushID(300 + k);
        if (ImGui::InvisibleButton("mode", ImVec2(tw, th * 1.6f))) {
            if (sel) rhythm->set(blink ? 0.0f : 1.0f);
            else { mode->set(fx::optionValue(k, alien::modeCount)); rhythm->set(0.0f); }
        }
        ImGui::PopID();
    }
    for (int i = 0; i < 12; ++i) {   // bit 11 at the top, clockwise down to bit 0
        const int b = 11 - i;
        const ImVec2 d = dir(-90.0f + 30.0f * static_cast<float>(i));
        const ImVec2 a0(c.x + d.x * R * 0.34f, c.y + d.y * R * 0.34f), a1(c.x + d.x * R * 0.54f, c.y + d.y * R * 0.54f);
        const bool kept = m == alien::binary ? b != 12 - bits : b >= 12 - bits;
        const float lit = kept ? 0.22f + 0.78f * leds[static_cast<std::size_t>(b)] : 0.06f;
        dl->AddLine(a0, a1, redA(lit), R * 0.08f);
        // a tap: BITS down to this bit (BINARY: this bit out)
        const ImVec2 mid((a0.x + a1.x) * 0.5f, (a0.y + a1.y) * 0.5f);
        ImGui::SetCursorScreenPos(ImVec2(mid.x - R * 0.085f, mid.y - R * 0.085f));
        ImGui::PushID(400 + i);
        if (ImGui::InvisibleButton("bit", ImVec2(R * 0.17f, R * 0.17f)))
            bitsP->set(static_cast<float>(12 - b - 1) / 11.0f);
        ImGui::PopID();
    }
    // the knob in the middle: turned (dragged) or tapped, it steps as the pedal's encoder does -
    // each mode steady, then blinking, then the next
    {
        const float kr = R * 0.27f;
        const ImVec2 pd = dir(modeDeg[m]);
        dl->AddCircleFilled(c, kr, IM_COL32(28, 28, 32, 255), 32);
        dl->AddCircleFilled(c, kr * 0.5f, IM_COL32(240, 240, 236, 255), 24);
        dl->AddLine(ImVec2(c.x + pd.x * kr * 0.5f, c.y + pd.y * kr * 0.5f), ImVec2(c.x + pd.x * kr * 0.95f, c.y + pd.y * kr * 0.95f),
                    IM_COL32(240, 240, 236, 255), Theme::px(2.5f));
        ImGui::SetCursorScreenPos(ImVec2(c.x - kr, c.y - kr));
        ImGui::InvisibleButton("selector", ImVec2(kr * 2.0f, kr * 2.0f));
        int state = m * 2 + (blink ? 1 : 0);
        const int before = state;
        if (ImGui::IsItemActivated()) alienDrag = 0.0f;
        if (ImGui::IsItemActive()) {
            const ImVec2 dlt = ImGui::GetIO().MouseDelta;
            alienDrag += dlt.x - dlt.y;
            const float stepPx = Theme::px(18.0f);
            while (alienDrag > stepPx) { ++state; alienDrag -= stepPx; }
            while (alienDrag < -stepPx) { --state; alienDrag += stepPx; }
        }
        if (ImGui::IsItemDeactivated() && std::fabs(alienDrag) < Theme::px(4.0f) && ImGui::GetMouseDragDelta(0).x == 0.0f &&
            ImGui::GetMouseDragDelta(0).y == 0.0f)
            ++state;   // a tap: one click on
        if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) state += ImGui::GetIO().MouseWheel > 0.0f ? 1 : -1;
        state = std::clamp(state, 0, alien::modeCount * 2 - 1);
        if (state != before) {
            mode->set(fx::optionValue(state / 2, alien::modeCount));
            rhythm->set(static_cast<float>(state % 2));
        }
    }
    // PERIOD: the rhythm's, a small knob at the selector's foot
    {
        const float pw = 0.22f * H, ph = 0.25f * H;
        const ImVec2 pp = at(0.53f, 0.86f);   // in the corner between RESO and the selector
        float t = period->value();
        ImGui::SetCursorScreenPos(ImVec2(pp.x - pw * 0.5f, pp.y - ph * 0.5f));
        Theme::AccentScope tint(blink ? red : blue);
        if (widgets::knob("period", ImVec2(pw, ph), &t, "PERIOD", alien::periodName(fx::optionIndex(t, alien::periodCount)), widgets::KnobStyle::dark, true))
            period->set(fx::optionValue(fx::optionIndex(t, alien::periodCount), alien::periodCount));
    }
    // the readout and ORIENTATION, at the right
    {
        const float x0 = fx + 2.18f * H, x1 = fx + W - H * 0.04f;
        char line[48];
        widgets::textCentered(ImVec2(x0, fy + H * 0.06f), ImVec2(x1, fy + H * 0.16f), alien::modeName(m), H * 0.06f, blue);
        if (m == alien::binary) std::snprintf(line, sizeof line, "BIT %d OUT", 12 - bits);
        else std::snprintf(line, sizeof line, "%d BITS", bits);
        widgets::textCentered(ImVec2(x0, fy + H * 0.16f), ImVec2(x1, fy + H * 0.25f), line, H * 0.055f, Theme::ink(Theme::textAlpha));
        if (blink) std::snprintf(line, sizeof line, "RHYTHM %s", alien::periodName(fx::optionIndex(period->value(), alien::periodCount)));
        else std::snprintf(line, sizeof line, "STEADY");
        widgets::textCentered(ImVec2(x0, fy + H * 0.25f), ImVec2(x1, fy + H * 0.34f), line, H * 0.05f, blink ? red : Theme::ink(Theme::labelAlpha));
        const bool post = orient->value() >= 0.5f;
        widgets::textCentered(ImVec2(x0, fy + H * 0.50f), ImVec2(x1, fy + H * 0.58f), "ORIENTATION", H * 0.05f, Theme::ink(Theme::labelAlpha));
        const float lw = (x1 - x0) * 0.36f, lh = H * 0.045f, ly = fy + H * 0.62f;
        dl->AddRectFilled(ImVec2(x0 + (x1 - x0) * 0.08f, ly), ImVec2(x0 + (x1 - x0) * 0.08f + lw, ly + lh), post ? redA(0.15f) : red, lh * 0.3f);
        dl->AddRectFilled(ImVec2(x1 - (x1 - x0) * 0.08f - lw, ly), ImVec2(x1 - (x1 - x0) * 0.08f, ly + lh), post ? red : redA(0.15f), lh * 0.3f);
        widgets::textCentered(ImVec2(x0, ly + lh), ImVec2(x0 + (x1 - x0) * 0.5f, ly + lh + H * 0.07f), "PRE", H * 0.045f, Theme::ink(Theme::labelAlpha));
        widgets::textCentered(ImVec2(x0 + (x1 - x0) * 0.5f, ly + lh), ImVec2(x1, ly + lh + H * 0.07f), "POST", H * 0.045f, Theme::ink(Theme::labelAlpha));
        const ImVec2 bc((x0 + x1) * 0.5f, fy + H * 0.86f);
        const float br = H * 0.075f;
        dl->AddCircleFilled(bc, br, IM_COL32(236, 228, 196, 255), 24);
        dl->AddCircle(bc, br, Theme::mix(Theme::background(), blue, 0.6f), 24, Theme::px(1.5f));
        ImGui::SetCursorScreenPos(ImVec2(bc.x - br * 1.3f, bc.y - br * 1.3f));
        if (ImGui::InvisibleButton("orient", ImVec2(br * 2.6f, br * 2.6f))) orient->set(post ? 0.0f : 1.0f);
    }
}

void MixerView::swapInserts(const std::string& owner, int a, int b)
{
    if (a < 0 || b < 0 || a >= ChannelMixer::insertCount || b >= ChannelMixer::insertCount || a == b)
        return;
    const std::string pa = owner + ".fx" + std::to_string(a + 1), pb = owner + ".fx" + std::to_string(b + 1);
    Parameter* ta = params.find(pa + ".type");
    Parameter* tb = params.find(pb + ".type");
    if (!ta || !tb)
        return;
    const int slotA = ta->index(), slotB = tb->index();
    // the values first, then the types: a slot given its new effect finds its values already there
    for (int v = 0; v < fx::paramsPerSlot; ++v) {
        Parameter* va = params.find(pa + ".p" + std::to_string(v + 1));
        Parameter* vb = params.find(pb + ".p" + std::to_string(v + 1));
        if (!va || !vb)
            continue;
        const float x = va->value();
        va->set(vb->value());
        vb->set(x);
    }
    const float t = ta->value();
    ta->set(tb->value());
    tb->set(t);
    // the core's LFO and envelope routes stay on the effect they were set on
    for (int r = 1; r <= ModEngine::routeCount; ++r)
        if (Parameter* slot = params.find("mod.route." + std::to_string(r) + ".slot")) {
            if (slot->intValue() == slotA) slot->set(static_cast<float>(slotB));
            else if (slot->intValue() == slotB) slot->set(static_cast<float>(slotA));
        }
}

std::array<std::vector<std::string>, 4> MixerView::stardustHolders() const
{
    std::array<std::vector<std::string>, 4> holders;
    for (int i = 0; i < params.count(); ++i) {
        const Parameter& type = params.at(i);
        const std::string& id = type.id();
        if (type.retired() || type.intValue() != fx::stardust || id.size() < 9 || id.compare(id.size() - 5, 5, ".type") != 0)
            continue;
        const std::size_t fxAt = id.rfind(".fx");
        if (fxAt == std::string::npos)
            continue;
        // a track the pool has not handed out plays nothing, so holds nothing
        if (id.rfind("track.", 0) == 0) {
            const int track = std::atoi(id.c_str() + 6);
            if (track >= 0 && track < Sequencer::poolSize && !sequencer.isActive(track))
                continue;
        }
        const std::string slot = id.substr(0, id.size() - 5);   // "<owner>.fxN"
        const Parameter* unitParam = params.find(slot + ".p" + std::to_string(fx::stardustUnitParam + 1));
        const int u = unitParam ? fx::optionIndex(unitParam->value(), fx::stardustUnits) : 0;
        holders[static_cast<std::size_t>(u)].push_back(slot);
    }
    return holders;
}

int MixerView::freeStardustUnit(const std::string& slot) const
{
    const auto holders = stardustHolders();
    // with the host linked, only the units its channels carry; unlinked, any of the four
    const int units = external && external->audioLinked() ? std::min(external->units(), stardust::unitCount) : stardust::unitCount;
    for (int u = 0; u < units; ++u) {
        const auto& h = holders[static_cast<std::size_t>(u)];
        if (h.empty() || (h.size() == 1 && h[0] == slot))
            return u;
    }
    return -1;
}

namespace {
/// @brief "TRACK 3 FX1" for "track.2.fx1".
std::string slotLabel(const std::string& slot)
{
    const std::size_t fxAt = slot.rfind(".fx");
    return stripLabel(slot.substr(0, fxAt)) + " FX" + slot.substr(fxAt + 3);
}
}  // namespace

void MixerView::drawStardustSections(int unit, ImVec2 pos, ImVec2 size)
{
    // two rows of sections, the enhancers then the two compressors - or, in an insert's
    // short row, all five side by side
    struct Box { int group; int first; int count; };
    const bool oneRow = size.y < Theme::px(240.0f);
    const Box twoRows[2][5] = {{{0, 0, 4}, {1, 4, 2}, {4, 18, 4}, {-1, 0, 0}, {-1, 0, 0}},
                               {{2, 6, 6}, {3, 12, 6}, {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0}}};
    const Box single[1][5] = {{{0, 0, 4}, {1, 4, 2}, {4, 18, 4}, {2, 6, 6}, {3, 12, 6}}};
    const Box (*rows)[5] = oneRow ? single : twoRows;
    const int rowCount = oneRow ? 1 : 2;
    const float gap = Theme::px(oneRow ? 4.0f : 8.0f);
    const float rowH = (size.y - static_cast<float>(rowCount - 1) * gap) / static_cast<float>(rowCount);
    const float hexGap = Theme::px(oneRow ? 2.0f : 4.0f);
    ImGui::PushID(7700 + unit);
    for (int r = 0; r < rowCount; ++r) {
        int hexes = 0, boxes = 0;
        for (const Box& b : rows[r])
            if (b.group >= 0) {
                hexes += b.count;
                ++boxes;
            }
        const float each = (size.x - static_cast<float>(boxes - 1) * gap) / static_cast<float>(hexes);
        float x = pos.x;
        const float y = pos.y + static_cast<float>(r) * (rowH + gap);
        for (const Box& b : rows[r]) {
            if (b.group < 0)
                continue;
            const float w = each * static_cast<float>(b.count);
            const ImVec4 in = widgets::groupBox(ImVec2(x, y), ImVec2(w, rowH), stardust::groupName(b.group));
            const float hexW = (in.z - in.x - static_cast<float>(b.count - 1) * hexGap) / static_cast<float>(b.count);
            for (int k = 0; k < b.count; ++k) {
                const int index = b.first + k;
                const stardust::Param& sp = stardust::param(index);
                Parameter* value = params.find(stardust::paramId(unit, index));
                if (!value)
                    continue;
                char text[16];
                stardust::valueText(index, value->value(), text, sizeof text);
                ImGui::PushID(index);
                fxKnob("sd", value, sp.label, text, ImVec2(in.x + static_cast<float>(k) * (hexW + hexGap), in.y), in.w - in.y,
                       sp.options > 1 ? sp.options : 0, hexW);
                ImGui::PopID();
            }
            x += w + gap;
        }
    }
    ImGui::PopID();
}

void MixerView::drawStardustFull(ImVec2 pos, ImVec2 size)
{
    // a panel in the middle of a dimmed view; OK, or a tap outside it, closes it
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("stardustfull", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(0, 0, 0, 150));
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();
    const ImVec2 panelSize(Theme::px(640.0f), Theme::px(300.0f));
    const ImVec2 p0(pos.x + (size.x - panelSize.x) * 0.5f, pos.y + (size.y - panelSize.y) * 0.5f), p1(p0.x + panelSize.x, p0.y + panelSize.y);
    if (ImGui::InvisibleButton("backdrop", size)) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        if (m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y)
            stardustFull = false;
    }
    dl->AddRectFilled(p0, p1, Theme::background(), Theme::px(9.0f));
    dl->AddRect(p0, p1, Theme::accent(1.0f), Theme::px(9.0f), Theme::px(2.0f));
    const float pad = Theme::px(18.0f);
    float y = p0.y + Theme::px(10.0f);
    widgets::textLeft(ImVec2(p0.x + pad, y), ImVec2(p1.x - pad, y + Theme::px(36.0f)), "ALL STARDUST UNITS ARE IN USE", Theme::px(19.0f), Theme::accent(1.0f));
    y += Theme::px(42.0f);
    widgets::textLeft(ImVec2(p0.x + pad, y), ImVec2(p1.x - pad, y + Theme::px(22.0f)), "Nothing was inserted. The effects host runs these:",
                      Theme::px(13.0f), Theme::ink(Theme::textAlpha));
    y += Theme::px(28.0f);
    const auto holders = stardustHolders();
    const int units = external && external->audioLinked() ? std::min(external->units(), stardust::unitCount) : stardust::unitCount;
    for (int u = 0; u < stardust::unitCount; ++u) {
        std::string who;
        for (const std::string& h : holders[static_cast<std::size_t>(u)]) who += (who.empty() ? "" : ", ") + slotLabel(h);
        if (u >= units) who = "NOT ON THE HOST";
        char line[128];
        std::snprintf(line, sizeof line, "UNIT %d   %s", u + 1, who.c_str());
        widgets::textLeft(ImVec2(p0.x + pad, y), ImVec2(p1.x - pad, y + Theme::px(22.0f)), line, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
        y += Theme::px(24.0f);
    }
    widgets::textLeft(ImVec2(p0.x + pad, y + Theme::px(4.0f)), ImVec2(p1.x - pad, y + Theme::px(26.0f)),
                      "Remove one of them to free its unit.", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    const ImVec2 okSize(Theme::px(120.0f), Theme::px(44.0f));
    ImGui::SetCursorScreenPos(ImVec2(p1.x - pad - okSize.x, p1.y - pad - okSize.y));
    if (widgets::button("ok", "OK", okSize, true))
        stardustFull = false;
    ImGui::EndChild();
}

bool MixerView::hardwareStrip(const std::string& owner) const
{
    return tascam && tascam->present() && owner.rfind("in.", 0) == 0;
}

void MixerView::drawHwStage(const std::string& owner, int stage, ImVec2 pos, ImVec2 size)
{
    // the controls in rows, each knob as wide as the widest row allows
    const std::string q = owner + ".hw.";
    const int channel = std::atoi(owner.c_str() + 3) - 1;
    const bool isComp = stage == 1;
    const float gap = Theme::px(6.0f);
    const ImVec4 in = widgets::groupBox(pos, size, isComp ? "TASCAM COMPRESSOR" : "TASCAM EQ");
    ImGui::PushID((q + (isComp ? "c" : "e")).c_str());
    Parameter* on = params.find(q + (isComp ? "comp" : "eq"));
    const float bw = Theme::px(84.0f), bh = Theme::px(40.0f);
    float y = in.y;
    ImGui::SetCursorScreenPos(ImVec2(in.x, y));
    if (on && widgets::button("on", on->boolValue() ? "ON" : "OFF", ImVec2(bw, bh), on->boolValue())) on->set(on->boolValue() ? 0.0f : 1.0f);
    const auto toggle = [&](const char* key, const char* label, float x) {
        Parameter* t = params.find(q + key);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (t && widgets::button(key, label, ImVec2(bw, bh), t->boolValue())) t->set(t->boolValue() ? 0.0f : 1.0f);
    };
    if (isComp) {
        toggle("mute", "MUTE", in.x + bw + gap);
        toggle("phase", "PHASE", in.x + 2.0f * (bw + gap));
    } else {
        toggle("phase", "PHASE", in.x + bw + gap);
    }
    y += bh + gap * 2.0f;

    struct K { const char* key; const char* label; Tascam::Field field; };
    std::vector<std::vector<K>> rows;
    if (isComp) {
        rows = {{{"thr", "THRESHOLD", Tascam::compThreshold}, {"ratio", "RATIO", Tascam::compRatio}, {"gain", "GAIN", Tascam::compGain}},
                {{"att", "ATTACK", Tascam::compAttack}, {"rel", "RELEASE", Tascam::compRelease}},
                {{"fader", "MON LEVEL", Tascam::fader}, {"pan", "MON PAN", Tascam::pan}}};
    } else {
        rows = {{{"eqhg", "HIGH", Tascam::eqHighGain}, {"eqhf", "FREQ", Tascam::eqHighFreq}},
                {{"eqmhg", "HI MID", Tascam::eqMidHighGain}, {"eqmhf", "FREQ", Tascam::eqMidHighFreq}, {"eqmhq", "Q", Tascam::eqMidHighQ}},
                {{"eqmlg", "LO MID", Tascam::eqMidLowGain}, {"eqmlf", "FREQ", Tascam::eqMidLowFreq}, {"eqmlq", "Q", Tascam::eqMidLowQ}},
                {{"eqlg", "LOW", Tascam::eqLowGain}, {"eqlf", "FREQ", Tascam::eqLowFreq}}};
    }
    const float meterH = isComp ? Theme::px(28.0f) : 0.0f;
    const float roomH = (in.w - y) - meterH - gap;
    const float rowH = std::min(Theme::px(150.0f), roomH / static_cast<float>(rows.size()) - gap);
    const float kw = std::min(Theme::px(130.0f), (in.z - in.x - 2.0f * gap) / 3.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, !on || on->boolValue() ? 1.0f : 0.5f);
    int id = 0;
    for (const std::vector<K>& row : rows) {
        float x = in.x;
        for (const K& k : row) {
            Parameter* v = params.find(q + k.key);
            if (!v) continue;
            const int n = v->intValue();
            char text[24];
            switch (k.field) {
            case Tascam::eqLowGain: case Tascam::eqMidLowGain: case Tascam::eqMidHighGain: case Tascam::eqHighGain:
                std::snprintf(text, sizeof text, "%+.0fdB", static_cast<double>(Tascam::eqGainDb(n))); break;
            case Tascam::eqLowFreq: case Tascam::eqMidLowFreq: case Tascam::eqMidHighFreq: case Tascam::eqHighFreq: {
                const float hz = Tascam::eqFreqHz(k.field, n);
                if (hz >= 1000.0f) std::snprintf(text, sizeof text, "%.1fk", static_cast<double>(hz) / 1000.0);
                else std::snprintf(text, sizeof text, "%.0fHz", static_cast<double>(hz));
                break;
            }
            case Tascam::eqMidLowQ: case Tascam::eqMidHighQ: std::snprintf(text, sizeof text, "Q %.2g", static_cast<double>(Tascam::eqQ(n))); break;
            case Tascam::compThreshold: std::snprintf(text, sizeof text, "%.0fdB", static_cast<double>(Tascam::thresholdDb(n))); break;
            case Tascam::compRatio:
                if (n >= 14) std::snprintf(text, sizeof text, "INF");
                else std::snprintf(text, sizeof text, "%.1f:1", static_cast<double>(Tascam::ratio(n)));
                break;
            case Tascam::compAttack: std::snprintf(text, sizeof text, "%.0fms", static_cast<double>(Tascam::attackMs(n))); break;
            case Tascam::compRelease: std::snprintf(text, sizeof text, "%.0fms", static_cast<double>(Tascam::releaseMs(n))); break;
            case Tascam::compGain: std::snprintf(text, sizeof text, "+%ddB", n); break;
            case Tascam::fader: std::snprintf(text, sizeof text, "%+.0fdB", static_cast<double>(Tascam::faderDb(n))); break;
            case Tascam::pan: std::snprintf(text, sizeof text, n == 127 ? "C" : (n < 127 ? "L%d" : "R%d"), std::abs(n - 127)); break;
            default: std::snprintf(text, sizeof text, "%d", n); break;
            }
            ImGui::PushID(id++);
            x += fxKnob("hw", v, k.label, text, ImVec2(x, y), rowH, static_cast<int>(v->max()) + 1, kw) + gap;
            ImGui::PopID();
        }
        y += rowH + gap;
    }
    ImGui::PopStyleVar();

    if (isComp) {   // the hardware's gain reduction, as the device meters it
        const float my = pos.y + size.y - meterH;
        const float labelW = Theme::px(84.0f);
        widgets::textLeft(ImVec2(pos.x, my), ImVec2(pos.x + labelW, my + meterH), "REDUCTION", Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
        const ImVec2 m0(pos.x + labelW, my + Theme::px(4.0f)), m1(pos.x + size.x - Theme::px(8.0f), my + meterH - Theme::px(4.0f));
        const float r = on && on->boolValue() && tascam ? tascam->reduction(channel) : 0.0f;
        hwReductionShown = std::max(r, hwReductionShown - ImGui::GetIO().DeltaTime * 0.8f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(m0, m1, Theme::ink(Theme::idleAlpha), Theme::px(3.0f));
        const float w = std::min(1.0f, hwReductionShown) * (m1.x - m0.x);
        if (w > 0.5f) dl->AddRectFilled(ImVec2(m1.x - w, m0.y), m1, Theme::accent(Theme::enabledAlpha), Theme::px(3.0f));
    }
    ImGui::PopID();
}

int MixerView::visibleInserts(const std::string& owner) const
{
    // every slot up to the last one holding an effect, then one empty slot for the next
    int last = -1;
    for (int i = 0; i < ChannelMixer::insertCount; ++i)
        if (const Parameter* type = params.find(owner + ".fx" + std::to_string(i + 1) + ".type"))
            if (type->intValue() != 0)
                last = i;
    return std::min(ChannelMixer::insertCount, last + 2);
}

void MixerView::drawInsertList(const std::string& owner, ImVec2 pos, ImVec2 size, float rowH, float gap)
{
    const int shown = visibleInserts(owner);
    const widgets::ScrollStyle scroll;
    const bool scrolls = static_cast<float>(shown) * (rowH + gap) - gap + Theme::px(6.0f) > size.y + 0.5f;
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("insertlist", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse |
                          (scrolls ? ImGuiWindowFlags_AlwaysVerticalScrollbar : ImGuiWindowFlags_NoScrollbar));
    // a little room above the first box, whose title sits on its top edge
    const ImVec2 origin(ImGui::GetCursorScreenPos().x, ImGui::GetCursorScreenPos().y + Theme::px(6.0f));
    const float width = size.x - (scrolls ? scroll.width + Theme::px(6.0f) : 0.0f);
    // an ALIENATOR's row is as tall as the list shows (up to a size its panel reads well at)
    const auto heightOf = [&](int i) {
        const Parameter* type = params.find(owner + ".fx" + std::to_string(i + 1) + ".type");
        return type && type->intValue() == fx::alienator ? std::max(rowH, std::min(size.y - Theme::px(8.0f), Theme::px(400.0f))) : rowH;
    };
    float y = origin.y;
    for (int i = 0; i < shown; ++i) {
        const float h = heightOf(i);
        drawInsert(owner, i, ImVec2(origin.x, y), ImVec2(width, h));
        y += h + gap;
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, y - origin.y - gap));
    ImGui::EndChild();
}
