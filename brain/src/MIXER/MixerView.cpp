#include "MixerView.hpp"
#include "ExternalInserts.hpp"

#include "Tascam.hpp"

#include "MOD/ModEngine.hpp"
#include "ROLL/NoteSampler.hpp"
#include <unordered_map>
#include "UI/Widgets/Touch.hpp"
#include "UI/Widgets/Typing.hpp"

#include "ChannelMixer.hpp"
#include "DRUMS/DrumPresets.hpp"
#include "Effects.hpp"
#include "CELLS/CellPanelView.hpp"
#include "CELLS/CellRack.hpp"
#include "StripPresets.hpp"
#include "InsertPresets.hpp"
#include "UI/Widgets/Hardware.hpp"
#include "CORE/Parameters.hpp"
#include "SAMPLER/SamplePacks.hpp"
#include "DRUMS/Sequencer.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets/Glitch.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"
#include "imgui_internal.h"

#include <algorithm>
#include <optional>
#include <cctype>
#include <cstdlib>
#include <vector>
#include <initializer_list>
#include <cmath>
#include <cstring>
#include <cstdio>

/// @file MixerView.cpp
/// @brief The MIX screen's drawing and touch: see MixerView.hpp.

namespace {

constexpr float trackTopDb = 6.0f;    ///< Top of a track strip's scale (matches the fader's range).
constexpr float floorDb = -60.0f;     ///< Bottom of every scale.
constexpr float holdSeconds = 2.0f;   ///< How long a peak is held.
constexpr float clipSeconds = 2.0f;   ///< How long the clip light stays on.
constexpr float zeroDetentDb = 0.4f;  ///< The fader snaps to 0 dB this close to it.
/// @brief The strip screen's look is being drawn (MixerView::setGlitch): the console's colours follow it.
bool glitchNow = false;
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

/// @brief A channel of the twonk mixer: its green, apart from the interface's.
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

/// @brief The GAME's strip: hot pink, which nothing else on the mixer has.
TrackPalette gamePalette()
{
    TrackPalette p;
    p.header = p.on = widgets::caps::game;
    p.headerText = IM_COL32(250, 250, 250, 255);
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
    glitchNow = glitchLook;
    struct Off { ~Off() { glitchNow = false; } } off;
    if (glitchNow) ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), widgets::glitch::plate);
    std::optional<Theme::PaletteScope> look;
    if (glitchNow) look.emplace(widgets::glitch::inkColour(), widgets::glitch::plateColour());
    drawBody(pos, size);
    if (glitchNow) {   // over it all: the tube's lines, and now and then a band that slips
        widgets::glitch::scanlines(ImGui::GetWindowDrawList(), pos, ImVec2(pos.x + size.x, pos.y + size.y), 0.55f);
        widgets::glitch::tears(ImGui::GetWindowDrawList(), pos, ImVec2(pos.x + size.x, pos.y + size.y), 0.06f, widgets::glitch::cyan, 3);
    }
}

void MixerView::drawBody(ImVec2 pos, ImVec2 size)
{
    bind();
    const float dt = ImGui::GetIO().DeltaTime;

    const float pad = Theme::px(6.0f);
    const float top = pos.y + pad;
    const float height = size.y - 2.0f * pad;
    const float stripHeight = height - widgets::ScrollStyle().width - Theme::px(4.0f);
    // the sampler's tracks, then the drum synth's, each in the order of its screen
    // the audio inputs first, then the twonk mixer's channels: a strip per channel, or per linked pair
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
        if (engine.looper().rackActive(r) || (engine.stripsInUse() >> r & 1u) != 0)   // or used by the roll's notes, or the song's files
            shown.push_back(ChannelMixer::loopTrack(r));
    for (int c = 0; c < ChipRack::slots; ++c)             // and the CHIP slots with a chip in
        if (engine.chips().type(c) != chip::Type::none)
            shown.push_back(ChannelMixer::chipTrack(c));
    for (int d = 0; d < ChannelMixer::droneTracks; ++d)   // and the drones while they are on
        if (const Parameter* on = params.find("drone." + std::to_string(d + 1) + ".on"); on && on->boolValue())
            shown.push_back(ChannelMixer::droneTrack(d));
    if (synths::now().mc202)   // and the MC-202 while it is there
        shown.push_back(ChannelMixer::mc202Track());
    if (const Parameter* on = params.find("partials.1.on"); on && on->boolValue())   // and PARTIALS while it is on
        shown.push_back(ChannelMixer::partialsTrack());
    for (int k = 0; k < synths::kinds; ++k)   // and the synths that come and go, while they are there
        for (int i = 0; i < synths::each; ++i)
            if (synths::here(k, i)) shown.push_back(ChannelMixer::synthTrack(k, i));
    for (int m = 0; m < drm::machines; ++m)   // and the drum machines' outputs
        for (int o = 0; drm::here(m) && o < drm::outsOf(m); ++o) shown.push_back(ChannelMixer::machineTrack(m, o));
    for (int o = 0; o < e99::outs; ++o)   // and the 99€ page's outputs in use
        if (e99::now().here && e99::now().out[static_cast<std::size_t>(o)]) shown.push_back(ChannelMixer::rackTrack(o));
    if (!engine.slicer().empty())   // the SLICER while it has a sample
        shown.push_back(ChannelMixer::slicerTrack());
    shown.push_back(ChannelMixer::gameTrack());   // and the GAME, always: it plays on the strip screen and the C2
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
    wideStrips = !glitchNow && (share >= Theme::px(84.0f) || (Theme::px(84.0f) * 16.0f < avail && stripHeight > Theme::px(560.0f)));
    const float narrowW = Theme::px(glitchNow ? 84.0f : stripWidth);   // the strip screen's: wider, for fingers
    const float stripW = wideStrips ? std::clamp(share * 0.8f, Theme::px(84.0f), Theme::px(136.0f)) : narrowW;
    const float busW = wideStrips ? std::max(stripW, Theme::px(96.0f)) : narrowW;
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
    if (presetTrack >= 0)
        drawPresets(pos, size);
    if (groupPage >= 0)
        drawGroupPage(pos, size);
    if (fxTarget < 0 || (!devicePage.empty() && (!externals || !externals->find(devicePage))))
        devicePage.clear();
    if (!devicePage.empty())
        drawDevices(pos, size);
    if (fxTarget < 0 || !insertPresets) pickSlot.clear();
    if (!pickSlot.empty())
        drawEffectList(pos, size);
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
    widgets::typing::append(name, 16, widgets::typing::capitals);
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
    const TrackPalette& palette = isGroup ? groupPalette(groupColourOf(group)) : ChannelMixer::isGameTrack(track) ? gamePalette() : isDrone || ChannelMixer::synthOf(track).kind >= 0 || ChannelMixer::machineOf(track) >= 0 || ChannelMixer::rackOutOf(track) >= 0 || ChannelMixer::isMc202Track(track) || ChannelMixer::isPartialsTrack(track) || ChannelMixer::isSlicerTrack(track) ? dronePalette() : ChannelMixer::isMxrTrack(track) ? mxrPalette() : isInput ? inputPalette() : isChip ? chipPalette() : isLoop ? loopPalette() : ChannelMixer::isTb303Track(track) ? tb303Palette() : preset ? preset->palette : sound ? sound->palette : defaults;
    const bool isTb303 = ChannelMixer::isTb303Track(track);
    std::string name = isGroup ? groupName(group)
                     : isChip ? std::string(chip::typeName(engine.chips().type(track - ChannelMixer::chipTrack(0))))
                     : isInput ? inputName(track, engine)
                     : isDrone ? std::string(track == ChannelMixer::droneTrack(0) ? "DRONE" : "SWARM")
                     : ChannelMixer::synthOf(track).kind >= 0 || ChannelMixer::machineOf(track) >= 0 || ChannelMixer::rackOutOf(track) >= 0 ? ChannelMixer::trackName(track)
                     : ChannelMixer::isMc202Track(track) ? std::string("MC-202")
                     : ChannelMixer::isPartialsTrack(track) ? std::string("PARTIALS")
                     : ChannelMixer::isSlicerTrack(track) ? std::string("SLICER")
                     : ChannelMixer::isGameTrack(track) ? std::string("GAME")
                     : isLoop ? "LOOP " + std::to_string(track - ChannelMixer::loopTrack(0) + 1)
                     : isTb303 ? "303-" + std::to_string(track - Sequencer::poolSize + 1) : std::to_string(track + 1);
    if (preset)
        name += " " + preset->shortName + " SYN";
    else if (sound)
        name += " " + sound->shortName + " " + machine->shortName;
    const Theme::AccentScope accent(palette.accent);

    ImGui::PushID(track);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    if (glitchNow) {
        drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), widgets::glitch::panel);
        widgets::glitch::frame(drawList, pos, ImVec2(pos.x + size.x, pos.y + size.y), palette.on);
    } else {
        drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), palette.backdrop, Theme::px(4.0f));
    }

    const float inset = Theme::px(3.0f);
    const float innerX = pos.x + inset;
    const float innerW = size.x - 2.0f * inset;
    float y = pos.y + inset;

    const float panH = Theme::px(glitchNow ? 30.0f : 20.0f);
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
    const float sideW = Theme::px(glitchNow ? 34.0f : sideWidth);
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
    look.cap = isGroup ? widgets::caps::group : ChannelMixer::isGameTrack(track) ? widgets::caps::game : isInput ? widgets::caps::input : widgets::caps::channel;
    ImGui::SetCursorScreenPos(ImVec2(innerX + Theme::px(2.0f), y));
    float value = strip.level->normalized();
    if (widgets::fader("fader", ImVec2(faderW - Theme::px(2.0f), bottom - y), &value, look)) {
        strip.level->setNormalized(value);
        if (std::fabs(strip.level->value()) < zeroDetentDb)
            strip.level->set(0.0f);
    }

    // mute, solo and effects down the side, then the name along the rest of it
    const float sideX = innerX + innerW - sideW;
    const float buttonH = Theme::px(glitchNow ? 36.0f : 26.0f);
    ImGui::SetCursorScreenPos(ImVec2(sideX, y));
    if (widgets::button("mute", "M", ImVec2(sideW, buttonH), strip.mute->boolValue()))
        strip.mute->set(strip.mute->boolValue() ? 0.0f : 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(sideX, y + buttonH + inset));
    if (widgets::button("solo", "S", ImVec2(sideW, buttonH), strip.solo->boolValue()))
        strip.solo->set(strip.solo->boolValue() ? 0.0f : 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(sideX, y + 2.0f * (buttonH + inset)));
    if (widgets::button("fx", "FX", ImVec2(sideW, buttonH), fxTarget == track || hasEffects(ownerOf(track))))
        fxTarget = track;
    float nameTop = y + 3.0f * (buttonH + inset);
    if (isGroup)   // a group: open its tracks' strips beside it (<>), or fold them away (><)
        if (Parameter* fold = params.find(ownerOf(track) + ".fold")) {
            ImGui::SetCursorScreenPos(ImVec2(sideX, nameTop));
            if (widgets::button("fold", fold->boolValue() ? "<>" : "><", ImVec2(sideW, buttonH), !fold->boolValue()))
                fold->set(fold->boolValue() ? 0.0f : 1.0f);
            nameTop += buttonH + inset;
        }
    if (bottom - nameTop > Theme::px(20.0f)) {
        drawList->AddRectFilled(ImVec2(sideX, nameTop), ImVec2(sideX + sideW, bottom), glitchNow ? widgets::glitch::alpha(palette.on, 0.22f) : palette.header,
                                Theme::px(glitchNow ? 0.0f : 4.0f));
        if (glitchNow)   // the colours split, as on a tube that slips
            for (const auto& [dx, c] : {std::pair<float, ImU32>{-Theme::px(1.2f), widgets::glitch::alpha(IM_COL32(255, 30, 90, 255), 0.6f)},
                                        std::pair<float, ImU32>{Theme::px(1.2f), widgets::glitch::alpha(widgets::glitch::cyan, 0.6f)}})
                widgets::textVertical(ImVec2(sideX + dx, nameTop + Theme::px(4.0f)), ImVec2(sideX + sideW + dx, bottom - Theme::px(4.0f)), name.c_str(),
                                      Theme::px(15.0f), c);
        widgets::textVertical(ImVec2(sideX, nameTop + Theme::px(4.0f)), ImVec2(sideX + sideW, bottom - Theme::px(4.0f)), name.c_str(),
                              Theme::px(glitchNow ? 15.0f : 13.0f), glitchNow ? IM_COL32(250, 250, 255, 255) : palette.headerText);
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
    if (glitchNow) return ImGui::ColorConvertU32ToFloat4(widgets::glitch::panel);
    return Theme::isDark() ? ImVec4(0.235f, 0.240f, 0.250f, 1.0f) : ImVec4(0.835f, 0.832f, 0.818f, 1.0f);
}
ImVec4 consoleAddon()
{
    if (glitchNow) return ImGui::ColorConvertU32ToFloat4(widgets::glitch::plate);
    return Theme::isDark() ? ImVec4(0.205f, 0.208f, 0.215f, 1.0f) : ImVec4(0.775f, 0.772f, 0.758f, 1.0f);
}
ImVec4 consoleInk()
{
    if (glitchNow) return widgets::glitch::inkColour();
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
    const TrackPalette& palette = isGroup ? groupPalette(groupColourOf(group)) : ChannelMixer::isGameTrack(track) ? gamePalette() : isDrone || ChannelMixer::synthOf(track).kind >= 0 || ChannelMixer::machineOf(track) >= 0 || ChannelMixer::rackOutOf(track) >= 0 || ChannelMixer::isMc202Track(track) || ChannelMixer::isPartialsTrack(track) || ChannelMixer::isSlicerTrack(track) ? dronePalette() : ChannelMixer::isMxrTrack(track) ? mxrPalette() : isInput ? inputPalette() : isChip ? chipPalette() : isLoop ? loopPalette() : ChannelMixer::isTb303Track(track) ? tb303Palette() : preset ? preset->palette : sound ? sound->palette : defaults;
    const bool isTb303 = ChannelMixer::isTb303Track(track);
    std::string name = isGroup ? groupName(group)
                     : isChip ? std::string(chip::typeName(engine.chips().type(track - ChannelMixer::chipTrack(0))))
                     : isInput ? inputName(track, engine)
                     : isDrone ? std::string(track == ChannelMixer::droneTrack(0) ? "DRONE" : "SWARM")
                     : ChannelMixer::synthOf(track).kind >= 0 || ChannelMixer::machineOf(track) >= 0 || ChannelMixer::rackOutOf(track) >= 0 ? ChannelMixer::trackName(track)
                     : ChannelMixer::isMc202Track(track) ? std::string("MC-202")
                     : ChannelMixer::isPartialsTrack(track) ? std::string("PARTIALS")
                     : ChannelMixer::isSlicerTrack(track) ? std::string("SLICER")
                     : ChannelMixer::isGameTrack(track) ? std::string("GAME")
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
    consoleFader(strip.level, engine.trackLevels(track), true, trackHolds[static_cast<std::size_t>(track)], x, y, w, end.y - pad, dt, false,
                 isGroup ? widgets::caps::group : ChannelMixer::isGameTrack(track) ? widgets::caps::game : ChannelMixer::isInputTrack(track) ? widgets::caps::input : widgets::caps::channel);
    ImGui::PopID();
}

void MixerView::consoleFader(Parameter* level, const LevelMeter::Reading& reading, bool metered, Hold& hold, float x, float y, float w,
                             float bottom, float dt, bool monitor, ImU32 cap)
{
    // the LEDs' colours: the console's orange and red, or the monitor's teal (used nowhere else)
    const ImU32 litUnder = monitor ? IM_COL32(60, 196, 204, 255) : IM_COL32(236, 112, 70, 255);
    const ImU32 litOver = monitor ? IM_COL32(170, 245, 255, 255) : IM_COL32(255, 70, 50, 255);
    const ImU32 darkUnder = monitor ? IM_COL32(20, 50, 54, 255) : IM_COL32(64, 34, 26, 255);
    const ImU32 darkOver = monitor ? IM_COL32(26, 62, 66, 255) : IM_COL32(70, 24, 20, 255);
    if (!level)
        return;
    const float meterW = w * 0.28f;
    const float capW = std::clamp((w - meterW) * 0.5f, Theme::px(20.0f), Theme::px(30.0f));
    const float capH = capW * 1.7f;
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
    widgets::faderCap(d, ImVec2(slotX - capW * 0.5f, capY - capH * 0.5f), ImVec2(slotX + capW * 0.5f, capY + capH * 0.5f), cap, held);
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
    consoleFader(level, reading, engine.isRunning(), outputStripHolds[static_cast<std::size_t>(pair)], x, y, w, end.y - pad, dt, false, widgets::caps::output);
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
        consoleFader(level, reading, present, monitorHolds[static_cast<std::size_t>(c)], x, y, w, end.y - pad, dt, true, widgets::caps::input);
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
    consoleFader(level, bus.level, bus.available, holds[0], x, y, w, end.y - pad, dt, false,
                 effectsTarget == inputTarget ? widgets::caps::input : widgets::caps::master);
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
    const bool entered = widgets::typing::append(presetName, 24, widgets::typing::capitals) == widgets::typing::Key::enter && !presetName.empty();
    widgets::textLeft(ImVec2(f0.x + Theme::px(12.0f), f0.y), f1, (presetName + "_").c_str(), Theme::px(19.0f), Theme::ink(Theme::textAlpha));
    ImGui::SetCursorScreenPos(ImVec2(kx + kw - saveW, top));
    if ((widgets::button("psave", "SAVE", ImVec2(saveW, fieldH), true, presetName.empty()) || entered) && presets) {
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
    const bool isInput = effectsTarget == inputTarget;
    drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::ink(Theme::idleAlpha * 0.6f), Theme::px(4.0f));
    if (glitchNow) widgets::glitch::frame(drawList, pos, ImVec2(pos.x + size.x, pos.y + size.y), isInput ? widgets::glitch::cyan : widgets::glitch::pink);
    Parameter* level = params.find(isInput ? "input.level" : "master.level");
    Parameter* pan = isInput ? params.find("input.pan") : nullptr;
    Parameter* mute = isInput ? params.find("input.mute") : nullptr;

    const float inset = Theme::px(3.0f);
    const float innerX = pos.x + inset;
    const float innerW = size.x - 2.0f * inset;
    float y = pos.y + inset;

    const float panH = Theme::px(glitchNow ? 30.0f : 20.0f);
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

    const float sideW = Theme::px(glitchNow ? 34.0f : sideWidth);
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
    look.cap = isInput ? widgets::caps::input : widgets::caps::master;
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
    const float buttonH = Theme::px(glitchNow ? 36.0f : 26.0f);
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
    const ExternalDevices::Device* device = externals && type->intValue() == fx::external ? externals->deviceIn(p) : nullptr;
    if (type->intValue() == fx::none && insertPresets) {   // an empty slot: one button, to the effect list
        ImGui::SetCursorScreenPos(pos);
        if (widgets::button((p + ".add").c_str(), (std::string("+  ADD EFFECT  -  ") + name).c_str(), size)) openEffectList(p);
        return;
    }
    const bool rack = CellRack::hasRack(type->intValue());
    const float earW = Theme::px(212.0f);
    std::optional<Theme::PaletteScope> dark;   // a rack's ear is black in either theme
    ImVec4 in;
    if (rack) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 end(pos.x + size.x, pos.y + size.y);
        dl->AddRectFilled(pos, end, IM_COL32(11, 10, 15, 255), Theme::px(3.0f));
        dl->AddRectFilled(pos, ImVec2(pos.x + earW - Theme::px(3.0f), end.y), IM_COL32(24, 22, 29, 255), Theme::px(3.0f));
        for (const float y : {pos.y + Theme::px(16.0f), end.y - Theme::px(16.0f)}) {   // its slots, a screw in each
            dl->AddRectFilled(ImVec2(pos.x + Theme::px(7.0f), y - Theme::px(7.0f)), ImVec2(pos.x + Theme::px(29.0f), y + Theme::px(7.0f)), IM_COL32(0, 0, 0, 255), Theme::px(7.0f));
            dl->AddCircleFilled(ImVec2(pos.x + Theme::px(18.0f), y), Theme::px(6.0f), IM_COL32(119, 116, 127, 255));
        }
        widgets::textLeft(ImVec2(pos.x + Theme::px(38.0f), pos.y + Theme::px(7.0f)), ImVec2(pos.x + earW, pos.y + Theme::px(25.0f)), name, Theme::px(11.0f), IM_COL32(255, 61, 154, 255));
        dark.emplace(ImVec4(0.94f, 0.94f, 0.92f, 1.0f), ImVec4(0.095f, 0.087f, 0.115f, 1.0f));
        in = ImVec4(pos.x + Theme::px(16.0f), pos.y + Theme::px(30.0f), end.x, end.y);
    } else {
        in = widgets::groupBox(pos, size, device ? (std::string(name) + "  -  " + device->name).c_str() : name);
    }
    const float gap = Theme::px(6.0f);
    ImGui::PushID(insert);

    // The left column: the effect type as a list, the same "- name +" control as everywhere
    // else (the list of effects will grow), a button's height, since the
    // list's - and + are as wide as it is tall. What feeds a sidechain is patched on the ROUTING page.
    const float leftW = Theme::px(176.0f);
    const float choiceH = Theme::px(44.0f);
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    // the types, then the effects on the desk by name (not for the input, which cannot have one)
    static const std::vector<ExternalDevices::Device> nothing;
    const std::vector<ExternalDevices::Device>& devices = externals && owner != "input" ? externals->devices().list() : nothing;
    const auto shownAs = [&] { return device ? fx::typeCount + static_cast<int>(device - devices.data()) : type->intValue(); };
    // - and + step through them; the name opens the effect list, by category, with each one's presets
    const int total = fx::typeCount + static_cast<int>(devices.size());
    const int shown = shownAs();
    const auto nameOf = [&devices](int t) { return t < fx::typeCount ? std::string(fx::typeInfo(t).name) : devices[static_cast<std::size_t>(t - fx::typeCount)].name; };
    {
        const float stepW = std::min(choiceH, leftW * 0.25f);
        ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
        if (widgets::button("prev", "-", ImVec2(stepW, choiceH))) putEffect(p, (shown - 1 + total) % total);
        ImGui::SetCursorScreenPos(ImVec2(in.x + leftW - stepW, in.y));
        if (widgets::button("next", "+", ImVec2(stepW, choiceH))) putEffect(p, (shown + 1) % total);
        const ImVec2 a(in.x + stepW, in.y), b(in.x + leftW - stepW, in.y + choiceH);
        ImGui::SetCursorScreenPos(a);
        if (widgets::button("list", "", ImVec2(b.x - a.x, choiceH)) && insertPresets) {
            pickSlot = p;
            pickType = device ? -1 : type->intValue();
            pickCategory = InsertPresets::categoryOf(device ? fx::external : type->intValue());
            pickSaving = false;
            pickSaid.clear();
        }
        const std::string label = device ? device->name : nameOf(type->intValue());
        widgets::textCentered(a, b, label.c_str(), Theme::px(14.0f), Theme::ink(Theme::textAlpha));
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
    // the ear's foot: the strip or the full view, and the slot emptied
    const bool full = fullView.count(p) > 0;
    if (filled) {
        const float y = pos.y + size.y - Theme::px(rack ? 30.0f : 10.0f) - moveH, emptyW = Theme::px(64.0f);
        if (rack) {
            ImGui::SetCursorScreenPos(ImVec2(in.x, y));
            if (widgets::button("view", full ? "RACK" : "FULL", ImVec2(leftW - emptyW - gap, moveH), full)) {
                if (full) fullView.erase(p);
                else fullView.insert(p);
                scrollTo = p;
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(in.x + leftW - emptyW, y));
        if (widgets::button("empty", "EMPTY", ImVec2(emptyW, moveH))) {
            fullView.erase(p);
            putEffect(p, fx::none);
            ImGui::PopID();
            return;   // what is drawn below is gone
        }
    }

    const float x0 = in.x + leftW + gap * 3.0f;
    if (type->intValue() == fx::external) {
        if (in.z - x0 > Theme::px(240.0f)) drawExternal(p, ImVec2(x0, in.y), ImVec2(in.z - x0, in.w - in.y));
        ImGui::PopID();
        return;
    }
    const bool cell = cells && CellRack::isCell(type->intValue());
    if (!cell) {
        widgets::textLeft(ImVec2(x0, in.y), ImVec2(in.z, in.w), "EMPTY - choose an effect", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        ImGui::PopID();
        return;
    }

    // the cell's panel, right of the ear
    const float knobBottom = in.w;
    const float x = x0;
    CellRack::Panel panel = cells->panel(p);
    if (Parameter* sc = panel.sidechain; sc && !sc->retired() && sc->intValue() > 0) {   // what the ROUTING page feeds it
        const float y = pos.y + Theme::px(rack ? 7.0f : 10.0f);   // beside the slot's name
        widgets::textLeft(ImVec2(pos.x + Theme::px(104.0f), y), ImVec2(pos.x + earW - Theme::px(6.0f), y + Theme::px(18.0f)), ("SC " + sc->options()[static_cast<std::size_t>(sc->intValue())]).c_str(),
                          Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
    }
    if (insertPresets) {   // its presets, between the order and the foot
        const float y = in.y + choiceH + gap + moveH + Theme::px(8.0f), foot = pos.y + size.y - Theme::px(rack ? 30.0f : 10.0f) - moveH;
        if (foot - y > Theme::px(60.0f)) drawPresetSelector(p, type->intValue(), ImVec2(in.x, y), leftW, foot - Theme::px(7.0f) - y);
    }
    if (rack) {   // its strip, or its full view
        if (size.x - earW > Theme::px(240.0f))
            cellpanel::draw(panel, ImVec2(pos.x + earW, pos.y + Theme::px(1.0f)), ImVec2(size.x - earW, size.y - Theme::px(2.0f)), !full);
    } else if (in.z - x > Theme::px(240.0f))   // the cell's panel, all the room right of the type
        cellpanel::draw(panel, ImVec2(x, in.y), ImVec2(in.z - x, knobBottom - in.y));
    ImGui::PopID();
}

void MixerView::drawExternal(const std::string& prefix, ImVec2 pos, ImVec2 size)
{
    const ExternalInserts::Item* item = externals ? externals->find(prefix) : nullptr;
    if (!item) {
        const bool input = prefix.rfind("input.", 0) == 0;
        widgets::textLeft(pos, ImVec2(pos.x + size.x, pos.y + size.y), input ? "NOT HERE: THE INPUT'S EFFECTS RUN BEFORE THE OUTPUTS" : "...", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    const auto V = [&](int f) -> Parameter& { return *item->values[static_cast<std::size_t>(f)]; };
    const float gap = Theme::px(10.0f);
    const float rowH = Theme::px(44.0f);
    const float noteH = Theme::px(24.0f);
    const float bottom = pos.y + size.y - noteH - gap;
    const ImU32 label = Theme::ink(Theme::labelAlpha), ink = Theme::ink(Theme::textAlpha);
    const ImU32 warn = IM_COL32(232, 150, 40, 255);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // the way: out of here, the box on the desk, back in - each end with its level
    const float wayW = std::clamp(size.x * 0.44f, Theme::px(300.0f), Theme::px(680.0f));
    const float boxW = std::min(Theme::px(120.0f), wayW * 0.2f);
    const float endW = (wayW - boxW - 4.0f * gap) * 0.5f;
    const float lineY = pos.y + Theme::px(18.0f) + rowH * 0.5f;
    external::Loop* loop = engine.externalLoop(V(external::on).index() / external::fieldCount);
    std::array<float, 2>& shown = externalMeters[prefix];
    const auto end = [&](int which, const char* title, int field, float x) {
        widgets::textLeft(ImVec2(x, pos.y), ImVec2(x + endW, pos.y + Theme::px(16.0f)), title, Theme::px(12.0f), label);
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y + Theme::px(18.0f)));
        const int code = V(field).intValue();   // patched on the ROUTING page: a tap goes there
        const std::string where = code == 0 ? "ROUTING..." : V(field).options()[static_cast<std::size_t>(code)];
        if (widgets::button(which == 0 ? "sendto" : "backfrom", where.c_str(), ImVec2(endW, rowH), code != 0) && openRouting) openRouting();
        const float peak = loop ? loop->takePeak(which == 1) : 0.0f;
        shown[static_cast<std::size_t>(which)] = std::max(peak, shown[static_cast<std::size_t>(which)] * std::exp(-ImGui::GetIO().DeltaTime * 4.0f));
        const float db = shown[static_cast<std::size_t>(which)] > 1e-4f ? 20.0f * std::log10(shown[static_cast<std::size_t>(which)]) : -80.0f;
        const ImVec2 m0(x, pos.y + Theme::px(18.0f) + rowH + Theme::px(8.0f)), m1(x + endW, m0.y + Theme::px(10.0f));
        dl->AddRectFilled(m0, m1, Theme::ink(Theme::idleAlpha), Theme::px(3.0f));
        const float part = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
        if (part > 0.0f) dl->AddRectFilled(m0, ImVec2(m0.x + part * (m1.x - m0.x), m1.y), db > -0.5f ? IM_COL32(220, 50, 40, 255) : Theme::accent(Theme::enabledAlpha), Theme::px(3.0f));
    };
    const auto arrow = [&](float x0, float x1) {
        dl->AddLine(ImVec2(x0, lineY), ImVec2(x1, lineY), ink, Theme::px(2.0f));
        dl->AddTriangleFilled(ImVec2(x1, lineY), ImVec2(x1 - Theme::px(9.0f), lineY - Theme::px(6.0f)), ImVec2(x1 - Theme::px(9.0f), lineY + Theme::px(6.0f)), ink);
    };
    const float boxX = pos.x + endW + 2.0f * gap;
    end(0, "SEND TO", external::sendTo, pos.x);
    end(1, "RETURN FROM", external::backFrom, boxX + boxW + 2.0f * gap);
    arrow(pos.x + endW + Theme::px(3.0f), boxX - Theme::px(3.0f));
    arrow(boxX + boxW + Theme::px(3.0f), boxX + boxW + 2.0f * gap - Theme::px(3.0f));
    const bool on = V(external::on).boolValue();
    ImGui::SetCursorScreenPos(ImVec2(boxX, pos.y + Theme::px(18.0f)));
    if (widgets::button("exton", on ? "ON" : "OFF", ImVec2(boxW, rowH), on)) V(external::on).set(on ? 0.0f : 1.0f);

    // the round trip, under the way
    const float tripY = pos.y + Theme::px(18.0f) + rowH + Theme::px(30.0f);
    const float tripH = std::min(rowH, bottom - tripY);
    const float buttonW = std::min(Theme::px(220.0f), (wayW - 2.0f * gap) / 3.0f);
    const bool brief = buttonW < Theme::px(150.0f);   // no room for the long names
    const bool drums = prefix.rfind("track.", 0) == 0 && Sequencer::kindOf(std::atoi(prefix.c_str() + 6)) != Sequencer::Kind::midi;
    if (tripH > Theme::px(20.0f)) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x, tripY));
        if (widgets::button("measure", item->measuring ? "..." : "MEASURE", ImVec2(buttonW, tripH), item->measuring)) externals->measure(prefix);
        if (drums) {
            const bool early = V(external::early).boolValue();
            ImGui::SetCursorScreenPos(ImVec2(pos.x + buttonW + gap, tripY));
            if (widgets::button("early", brief ? "EARLY" : "PLAY STEPS EARLY", ImVec2(buttonW, tripH), early)) V(external::early).set(early ? 0.0f : 1.0f);
        }
        const ExternalDevices::Device* device = externals->deviceIn(prefix);
        const bool changed = device && !ExternalDevices::same(*device, ExternalInserts::valuesOf(*item));
        ImGui::SetCursorScreenPos(ImVec2(pos.x + (drums ? 2.0f : 1.0f) * (buttonW + gap), tripY));
        if (widgets::button("devices", !device ? (brief ? "SAVE AS" : "NAME AND SAVE") : changed ? (brief ? "CHANGED" : "DEVICE: CHANGED") : "DEVICE", ImVec2(buttonW, tripH), changed)) {
            devicePage = prefix;
            deviceName = device ? device->name : "";
            deviceSaid.clear();
            deviceShift = deviceName.empty();
        }
    }

    // the knobs
    const float kx = pos.x + wayW + 2.0f * gap;
    const float kw = std::min(Theme::px(150.0f), (pos.x + size.x - kx) / 4.0f);
    const float kh = std::min(bottom - pos.y, kw * 1.45f);
    struct { int field; const char* name; widgets::KnobStyle style; } knobs[] = {{external::sendGain, "SEND", widgets::KnobStyle::red},
                                                                               {external::backGain, "RETURN", widgets::KnobStyle::red},
                                                                               {external::mix, "MIX", widgets::KnobStyle::white},
                                                                               {external::latency, "ROUND TRIP", widgets::KnobStyle::blue}};
    for (int k = 0; k < 4; ++k) {
        Parameter& p = V(knobs[k].field);
        char text[24];
        const double v = static_cast<double>(p.value());
        if (knobs[k].field == external::mix) std::snprintf(text, sizeof text, "%.0f %%", v * 100.0);
        else if (knobs[k].field == external::latency) std::snprintf(text, sizeof text, "%.1f ms", v);
        else if (p.value() <= p.min() + 0.01f) std::snprintf(text, sizeof text, "OFF");
        else std::snprintf(text, sizeof text, "%+.1f dB", v);
        // the round trip's knob over its first 60 ms, where interfaces are; MEASURE and a longer one still show
        const float top = knobs[k].field == external::latency ? 60.0f : p.max();
        float t = std::clamp((p.value() - p.min()) / (top - p.min()), 0.0f, 1.0f);
        ImGui::SetCursorScreenPos(ImVec2(kx + kw * static_cast<float>(k), pos.y));
        ImGui::PushID(k);
        if (widgets::knob("k", ImVec2(kw, kh), &t, knobs[k].name, text, knobs[k].style)) p.set(p.min() + t * (top - p.min()));
        ImGui::PopID();
    }

    // what to know: first what keeps it from working
    const int send = V(external::sendTo).intValue();
    const external::Channels back = external::backChannels(V(external::backFrom).intValue());
    const int outputs = static_cast<int>(engine.outputChannels());
    const bool sendMixer = send >= ChannelMixer::mxrCode, backMixer = back.left >= external::deviceInputs;
    const int lastOut = send <= ChannelMixer::maxOutputs ? send : (send - ChannelMixer::maxOutputs) * 2;
    const Parameter* main = params.find("out.main");
    const Parameter* onPhones = params.find("out.phonesmaster");
    const auto masterOn = [&](int pair) { return send == ChannelMixer::maxOutputs + 1 + pair || (send > 0 && send <= ChannelMixer::maxOutputs && (send - 1) / 2 == pair); };
    const std::string clash = externals->clash(*item);
    std::string note;
    bool bad = true;
    if (!item->running) note = "THERE ARE " + std::to_string(ChannelMixer::externalLoops) + " AT ONE TIME: TAKE ANOTHER OUT FIRST";
    else if (send == 0 || back.left < 0) note = "PATCH ITS SEND AND RETURN ON THE ROUTING PAGE. UNTIL THEN THE SIGNAL PASSES.", bad = false;
    else if ((sendMixer || backMixer) && !engine.mixerLinked()) note = "THE TWONK MIXER IS NOT LINKED";
    else if (!sendMixer && lastOut > outputs) note = "THE INTERFACE HAS " + std::to_string(outputs) + " OUTPUTS: NOTHING IS SENT";
    else if (!backMixer && back.right >= engine.inputChannels()) note = "THE INTERFACE HAS " + std::to_string(engine.inputChannels()) + " INPUTS: NOTHING COMES BACK";
    else if ((main && masterOn(main->intValue())) || (onPhones && onPhones->boolValue() && masterOn(0)))
        note = std::string(ChannelMixer::outName(send)) + " ALSO CARRIES THE MASTER: CHOOSE ANOTHER, OR MOVE THE MASTER ON THE ROUTING PAGE";
    else if (!clash.empty()) {
        const ExternalDevices::Device* other = externals->deviceIn(clash);
        note = "SHARES AN OUTPUT OR INPUT WITH " + (other ? other->name + " (" + clash + ")" : clash);
    }
    else if (item->measuring || !item->said.empty()) note = item->said, bad = item->said.find("ROUND TRIP") == std::string::npos && !item->measuring;
    else if (V(external::latency).value() <= 0.0f) note = "PRESS MEASURE WITH THE EFFECT CONNECTED: A CLICK GOES OUT AND IS TIMED", bad = false;
    else note = "KEEP THE RETURN'S OWN STRIP DOWN IN THE MIXER, OR IT IS HEARD TWICE", bad = false;
    widgets::textLeft(ImVec2(pos.x, pos.y + size.y - noteH), ImVec2(pos.x + size.x, pos.y + size.y), note.c_str(), Theme::px(13.0f), bad ? warn : label);
}

void MixerView::drawDevices(ImVec2 pos, ImVec2 size)
{
    const ExternalInserts::Item* item = externals->find(devicePage);
    ExternalDevices& library = externals->devices();
    const ExternalDevices::Device* mine = externals->deviceIn(devicePage);
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("devices", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::background());
    const float pad = Theme::px(10.0f), gap = Theme::px(6.0f), headH = Theme::px(40.0f);
    widgets::textLeft(ImVec2(pos.x + pad, pos.y + pad), ImVec2(pos.x + size.x * 0.4f, pos.y + pad + headH), "EFFECTS ON THE DESK", Theme::px(16.0f), Theme::ink(Theme::textAlpha));
    const float closeW = Theme::px(110.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - closeW, pos.y + pad));
    if (widgets::button("dclose", "CLOSE", ImVec2(closeW, headH))) devicePage.clear();
    const float top = pos.y + pad + headH + gap;
    const float bottom = pos.y + size.y - pad;
    const bool low = bottom - top < Theme::px(480.0f);   // a short screen: the buttons beside the name, the keys get the height
    const auto slotText = [&](const ExternalDevices::Values& v) {
        const int send = static_cast<int>(std::lround(v[external::sendTo])), back = static_cast<int>(std::lround(v[external::backFrom]));
        return std::string(send == 0 ? "OFF" : ChannelMixer::outName(send)) + "  >  " + external::backName(back);
    };

    // the library: a tap puts one in the slot
    const float listW = size.x * 0.4f, rowH = Theme::px(44.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + pad, top));
    {
        const widgets::ScrollStyle scroll;
        const ImVec2 listSize(listW, bottom - top - rowH - gap);
        ImGui::BeginChild("dlist", listSize, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float w = listW - scroll.width - gap;
        if (library.list().empty())
            widgets::textLeft(origin, ImVec2(origin.x + w, origin.y + rowH), "NONE YET: TYPE A NAME FOR THIS SLOT'S SETTINGS AND SAVE", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        float y = origin.y;
        int picked = 0;
        for (const ExternalDevices::Device& d : library.list()) {
            ImGui::PushID(d.id);
            ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
            if (widgets::button("pick", d.name.c_str(), ImVec2(w * 0.62f, rowH), mine && mine->id == d.id)) picked = d.id;
            widgets::textLeft(ImVec2(origin.x + w * 0.62f + pad, y), ImVec2(origin.x + w, y + rowH), slotText(d.values).c_str(), Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
            ImGui::PopID();
            y += rowH + gap;
        }
        ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
        ImGui::Dummy(ImVec2(w, 1.0f));
        ImGui::EndChild();
        if (picked != 0) {
            externals->insert(devicePage, picked);
            deviceName = library.find(picked)->name;
            deviceShift = false;
            deviceSaid = deviceName + " IS IN THE SLOT";
        }
    }
    mine = externals->deviceIn(devicePage);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + pad, bottom - rowH));
    if (widgets::button("ddelete", mine ? ("DELETE " + mine->name).c_str() : "DELETE", ImVec2(listW, rowH), false, !mine) && mine) {
        deviceSaid = mine->name + " IS DELETED; THE SLOT KEEPS ITS SETTINGS";
        library.remove(mine->id);
        mine = nullptr;
    }

    // the name, and what to do with it
    const float kx = pos.x + pad + listW + Theme::px(20.0f);
    const float kw = pos.x + size.x - pad - kx;
    const float fieldH = Theme::px(48.0f);
    const float nameW = low ? kw * 0.54f : kw;
    draw->AddRectFilled(ImVec2(kx, top), ImVec2(kx + nameW, top + fieldH), Theme::ink(Theme::idleAlpha), Theme::px(7.0f));
    draw->AddRect(ImVec2(kx, top), ImVec2(kx + nameW, top + fieldH), Theme::ink(Theme::outlineAlpha), Theme::px(7.0f), Theme::px(2.0f));
    widgets::textLeft(ImVec2(kx + Theme::px(12.0f), top), ImVec2(kx + nameW, top + fieldH), (deviceName + "_").c_str(), Theme::px(low ? 16.0f : 20.0f), Theme::ink(Theme::textAlpha));
    if (const std::string was = deviceName; widgets::typing::append(deviceName, ExternalDevices::longestName, widgets::typing::letters), deviceName != was) deviceSaid.clear();
    const std::string typed = ExternalDevices::tidy(deviceName);
    const ExternalDevices::Device* named = library.find(typed);
    const float bx = low ? kx + nameW + gap : kx, half = (kx + kw - bx - gap) * 0.5f, buttonH = low ? fieldH : rowH;
    float y = low ? top : top + fieldH + gap;
    ImGui::SetCursorScreenPos(ImVec2(bx, y));
    if (widgets::button("dsave", named ? "SAVE OVER" : low ? "SAVE" : "SAVE AS NEW", ImVec2(half, buttonH), !typed.empty(), typed.empty())) {
        const int id = library.save(typed, ExternalInserts::valuesOf(*item));
        if (id != 0) item->values[external::device]->set(static_cast<float>(id));
        deviceSaid = id != 0 ? typed + " IS SAVED: IT IS IN EVERY INSERT'S LIST OF EFFECTS" : "THE LIBRARY IS FULL";
    }
    mine = externals->deviceIn(devicePage);
    named = library.find(typed);
    const bool canRename = mine && !typed.empty() && typed != mine->name && (!named || named->id == mine->id);
    ImGui::SetCursorScreenPos(ImVec2(bx + half + gap, y));
    if (widgets::button("drename", "RENAME", ImVec2(half, buttonH), false, !canRename) && canRename)
        deviceSaid = library.rename(mine->id, typed) ? "RENAMED TO " + typed : "THAT NAME IS TAKEN";
    y += buttonH + gap;
    const std::string line = deviceSaid.empty() ? "THIS SLOT:  " + slotText(ExternalInserts::valuesOf(*item)) : deviceSaid;
    const float lineY = low ? pos.y + pad + headH * 0.5f - Theme::px(12.0f) : y;   // beside CLOSE when low
    widgets::textLeft(ImVec2(kx, lineY), ImVec2(low ? pos.x + size.x - pad - closeW - gap : kx + kw, lineY + Theme::px(24.0f)), line.c_str(), Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    if (!low) y += Theme::px(24.0f) + gap;

    // the keys; a word starts with a capital unless SHIFT says otherwise
    static constexpr const char* rows[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm./+"};
    const float keyW = (kw - 9.0f * gap) / 10.0f;
    const float keyH = std::min(Theme::px(64.0f), (bottom - y - 4.0f * gap) / 5.0f);
    const auto put = [&](char c) {
        if (deviceName.size() >= ExternalDevices::longestName) return;
        deviceName += c;
        deviceShift = c == ' ';
        deviceSaid.clear();
    };
    for (int r = 0; r < 4; ++r)
        for (int c = 0; rows[r][c]; ++c) {
            const char key = deviceShift ? static_cast<char>(std::toupper(static_cast<unsigned char>(rows[r][c]))) : rows[r][c];
            const char label[2] = {key, '\0'};
            ImGui::SetCursorScreenPos(ImVec2(kx + static_cast<float>(c) * (keyW + gap), y + static_cast<float>(r) * (keyH + gap)));
            ImGui::PushID(r * 16 + c);
            if (widgets::button("dk", label, ImVec2(keyW, keyH))) put(key);
            ImGui::PopID();
        }
    const float ly = y + 4.0f * (keyH + gap);
    const auto wide = [&](const char* id, const char* label, float from, float keys, bool lit) {
        ImGui::SetCursorScreenPos(ImVec2(kx + from * (keyW + gap), ly));
        return widgets::button(id, label, ImVec2(keys * (keyW + gap) - gap, keyH), lit);
    };
    if (wide("dshift", "SHIFT", 0, 2, deviceShift)) deviceShift = !deviceShift;
    if (wide("dspace", "SPACE", 2, 4, false) && !deviceName.empty()) put(' ');
    if (wide("ddel", "DEL", 6, 2, false) && !deviceName.empty()) {
        deviceName.pop_back();
        deviceShift = deviceName.empty() || deviceName.back() == ' ';
        deviceSaid.clear();
    }
    if (wide("dclear", "CLEAR", 8, 2, false)) deviceName.clear(), deviceShift = true, deviceSaid.clear();
    ImGui::EndChild();
}

void MixerView::putEffect(const std::string& p, int chosen)
{
    Parameter* type = params.find(p + ".type");
    if (!type) return;
    const ExternalDevices::Device* device = externals && type->intValue() == fx::external ? externals->deviceIn(p) : nullptr;
    const int shown = device && externals ? fx::typeCount + static_cast<int>(device - externals->devices().list().data()) : type->intValue();
    if (chosen == shown) return;
    slotPreset.erase(p);
    if (chosen >= fx::typeCount) {
        if (!externals) return;
        const auto& list = externals->devices().list();
        if (static_cast<std::size_t>(chosen - fx::typeCount) < list.size())
            externals->insert(p, list[static_cast<std::size_t>(chosen - fx::typeCount)].id);
    } else if (device && chosen == fx::external) {   // the same settings, as no device's
        if (Parameter* d = params.find(p + ".ext.device")) d->set(0.0f);
    } else {
        if (const char* key = CellRack::key(chosen)) params.unstash(p + "." + key + ".");   // its cell starts from its own defaults
        type->set(static_cast<float>(chosen));
    }
}

void MixerView::putPreset(const std::string& slot, int t, const std::vector<std::pair<std::string, float>>& values)
{
    Parameter* type = params.find(slot + ".type");
    const char* key = CellRack::key(t);
    if (!type || !key) return;
    const std::string prefix = slot + "." + key + ".";
    const auto valueOf = [&](const std::string& id, float fallback) {
        for (const auto& [name, v] : values)
            if (name == id) return v;
        return fallback;
    };
    bool running = false;   // the cell is in and has its values: they change now
    if (type->intValue() == t)
        for (int i = 0; i < params.count(); ++i) {
            Parameter& q = params.at(i);
            if (q.retired() || q.id().rfind(prefix, 0) != 0 || CellRack::isRouting(q.id())) continue;
            running = true;
            q.set(valueOf(q.id().substr(prefix.size()), q.defaultValue()));
        }
    if (!running) {   // they wait for the cell; what is not named comes as its default
        params.unstash(prefix);
        for (const auto& [id, v] : values) params.stash(prefix + id, v);
        type->set(static_cast<float>(t));
    }
}

std::vector<std::pair<std::string, int>> MixerView::presetNames(int type) const
{
    std::vector<std::pair<std::string, int>> out;
    if (!insertPresets) return out;
    const std::vector<InsertPresets::Preset>& all = insertPresets->of(type);
    for (std::size_t i = 0; i < all.size(); ++i) {
        std::string n = all[i].name;
        for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (all[i].mine || (n != "default" && n != "init")) out.emplace_back(all[i].name, static_cast<int>(i));
    }
    return out;
}

void MixerView::choosePreset(const std::string& slot, int type, int which)
{
    static const std::vector<std::pair<std::string, float>> defaults;
    const std::vector<std::pair<std::string, int>> names = presetNames(type);
    if (which < 0 || which >= static_cast<int>(names.size())) {
        putPreset(slot, type, defaults);
        slotPreset.erase(slot);
    } else {
        const auto& [name, at] = names[static_cast<std::size_t>(which)];
        putPreset(slot, type, insertPresets->of(type)[static_cast<std::size_t>(at)].values);
        slotPreset[slot] = {type, name};
    }
    presetSeen.erase(slot);
}

const MixerView::PresetSeen& MixerView::seePreset(const std::string& slot, int type)
{
    PresetSeen& seen = presetSeen[slot];
    const double now = ImGui::GetTime();
    if (seen.type == type && seen.layout == params.layoutVersion() && (seen.changes == Parameter::changes() || now - seen.when < 0.3)) return seen;
    const char* key = CellRack::key(type);
    if (seen.type != type || seen.layout != params.layoutVersion()) {
        seen.values.clear();
        const std::string prefix = slot + "." + (key ? key : "") + ".";
        for (int i = 0; key && i < params.count(); ++i) {
            Parameter& q = params.at(i);
            if (!q.retired() && q.id().rfind(prefix, 0) == 0 && !CellRack::isRouting(q.id())) seen.values.push_back(&q);
        }
    }
    seen.type = type, seen.layout = params.layoutVersion(), seen.changes = Parameter::changes(), seen.when = now;
    const std::size_t cut = slot.size() + (key ? std::strlen(key) : 0) + 2;
    const auto isIt = [&](const std::vector<std::pair<std::string, float>>& preset) {
        for (const Parameter* q : seen.values) {
            float want = q->defaultValue();
            for (const auto& [id, v] : preset)
                if (q->id().compare(cut, std::string::npos, id) == 0) {
                    want = std::clamp(v, q->min(), q->max());
                    break;
                }
            if (std::fabs(q->value() - want) > 1e-4f + 1e-4f * (q->max() - q->min()) * (q->max() > 1000.0f ? 0.0f : 1.0f)) return false;
        }
        return true;
    };
    seen.changed = false;
    // the one it was given; the defaults; else any that has just these values (a session does not say which it was)
    const auto known = slotPreset.find(slot);
    const bool given = known != slotPreset.end() && known->second.first == type;
    const std::vector<InsertPresets::Preset>& all = insertPresets->of(type);
    if (given)
        for (const InsertPresets::Preset& p : all)
            if (p.name == known->second.second && isIt(p.values)) return seen.name = p.name, seen;
    if (isIt({})) return seen.name.clear(), seen;
    for (const InsertPresets::Preset& p : all)
        if (isIt(p.values)) {
            slotPreset[slot] = {type, p.name};
            return seen.name = p.name, seen;
        }
    seen.name = given ? known->second.second : std::string();
    seen.changed = true;
    return seen;
}

void MixerView::drawPresetSelector(const std::string& slot, int type, ImVec2 pos, float width, float height)
{
    const PresetSeen& seen = seePreset(slot, type);
    const std::vector<std::pair<std::string, int>> names = presetNames(type);
    const int count = static_cast<int>(names.size());
    int now = -1;   // DEFAULT
    for (int i = 0; i < count && !seen.name.empty(); ++i)
        if (names[static_cast<std::size_t>(i)].first == seen.name) now = i;
    const std::string shown = !seen.name.empty() ? seen.name + (seen.changed ? " *" : "") : seen.changed ? "YOUR OWN" : "DEFAULT";
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 pink = IM_COL32(255, 61, 154, 255), dark = IM_COL32(20, 6, 13, 255);
    const float gap = Theme::px(5.0f), nameH = Theme::px(28.0f), stepH = std::min(Theme::px(34.0f), height - nameH - gap), stepW = Theme::px(56.0f);
    ImGui::PushID("presets");

    // the window with the name, as on the units' own fronts: a tap opens the effect list at the presets
    const ImVec2 end(pos.x + width, pos.y + nameH);
    ImGui::SetCursorScreenPos(pos);
    if (ImGui::InvisibleButton("name", ImVec2(width, nameH))) {
        pickSlot = slot;
        pickType = type;
        pickCategory = InsertPresets::categoryOf(type);
        pickSaving = false;
        pickSaid.clear();
    }
    dl->AddRectFilled(pos, end, dark, Theme::px(3.0f));
    for (float y = pos.y + 2.0f; y < end.y - 1.0f; y += Theme::px(4.0f)) dl->AddLine(ImVec2(pos.x + 1.0f, y), ImVec2(end.x - 1.0f, y), IM_COL32(255, 61, 154, 18));
    dl->AddRect(pos, end, ImGui::IsItemActive() ? pink : IM_COL32(120, 40, 80, 255), Theme::px(3.0f), Theme::px(1.5f));
    float letters = Theme::px(14.0f);
    const auto wide = [&] { return ImGui::GetFont()->CalcTextSizeA(letters, 10000.0f, 0.0f, shown.c_str()).x; };
    while (wide() > width - Theme::px(10.0f) && letters > Theme::px(9.0f)) letters -= Theme::px(0.5f);
    dl->PushClipRect(pos, end, true);
    widgets::textCentered(pos, end, shown.c_str(), letters, pink);
    dl->PopClipRect();

    // one back, one on, round over DEFAULT
    const float stepY = end.y + gap;
    const auto go = [&](int by) { choosePreset(slot, type, (now + 1 + by + count + 1) % (count + 1) - 1); };
    int step = 0, picked = -2;
    ImGui::SetCursorScreenPos(ImVec2(pos.x, stepY));
    if (widgets::button("back", "<", ImVec2(stepW, stepH), false, count == 0)) step = -1;
    ImGui::SetCursorScreenPos(ImVec2(pos.x + width - stepW, stepY));
    if (widgets::button("on", ">", ImVec2(stepW, stepH), false, count == 0)) step = 1;
    char where[24];
    std::snprintf(where, sizeof where, "%d / %d", now + 1, count);
    widgets::textCentered(ImVec2(pos.x + stepW, stepY), ImVec2(pos.x + width - stepW, stepY + stepH * 0.5f), "PRESET", Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
    widgets::textCentered(ImVec2(pos.x + stepW, stepY + stepH * 0.42f), ImVec2(pos.x + width - stepW, stepY + stepH), where, Theme::px(12.0f), Theme::ink(Theme::textAlpha));

    // the full view's ear has room for all of them
    const float listY = stepY + stepH + gap * 2.0f, listH = pos.y + height - listY;
    if (listH > Theme::px(120.0f)) {
        const widgets::ScrollStyle scroll;
        const float rowH = Theme::px(34.0f);
        ImGui::SetCursorScreenPos(ImVec2(pos.x, listY));
        ImGui::BeginChild("list", ImVec2(width, listH), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float w = width - scroll.width - gap;
        for (int i = -1; i < count; ++i) {
            const ImVec2 at(origin.x, origin.y + static_cast<float>(i + 1) * (rowH + Theme::px(3.0f)));
            if (!ImGui::IsRectVisible(at, ImVec2(at.x + w, at.y + rowH))) continue;
            ImGui::PushID(i);
            ImGui::SetCursorScreenPos(at);
            const std::string& name = i < 0 ? std::string("DEFAULT") : names[static_cast<std::size_t>(i)].first;
            const bool lit = i == now && (i >= 0 || !seen.changed);
            if (widgets::button("p", "", ImVec2(w, rowH), lit)) picked = i;
            const ImU32 ink = lit ? IM_COL32(24, 22, 29, 255) : Theme::ink(Theme::textAlpha);
            float size = Theme::px(13.0f);
            while (ImGui::GetFont()->CalcTextSizeA(size, 10000.0f, 0.0f, name.c_str()).x > w - Theme::px(8.0f) && size > Theme::px(9.0f)) size -= Theme::px(0.5f);
            widgets::textCentered(at, ImVec2(at.x + w, at.y + rowH), name.c_str(), size, ink);
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(count + 1) * (rowH + Theme::px(3.0f))));
        ImGui::Dummy(ImVec2(w, 1.0f));
        ImGui::EndChild();
    }
    ImGui::PopID();
    if (step != 0) go(step);
    else if (picked >= -1) choosePreset(slot, type, picked);
}

std::vector<std::pair<std::string, float>> MixerView::cellValues(const std::string& slot) const
{
    std::vector<std::pair<std::string, float>> out;
    const Parameter* type = params.find(slot + ".type");
    const char* key = type ? CellRack::key(type->intValue()) : nullptr;
    if (!key) return out;
    const std::string prefix = slot + "." + key + ".";
    for (int i = 0; i < params.count(); ++i) {
        const Parameter& q = params.at(i);
        if (q.retired() || q.id().rfind(prefix, 0) != 0 || CellRack::isRouting(q.id())) continue;
        if (std::fabs(q.value() - q.defaultValue()) > 1e-6f) out.emplace_back(q.id().substr(prefix.size()), q.value());
    }
    return out;
}

void MixerView::drawEffectList(ImVec2 pos, ImVec2 size)
{
    Parameter* type = params.find(pickSlot + ".type");
    if (!type) {
        pickSlot.clear();
        return;
    }
    const std::string slot = pickSlot;
    if (pickType == -2) {   // opened at launch: at the effect in the slot
        pickType = type->intValue() == fx::none ? -1 : type->intValue();
        pickCategory = InsertPresets::categoryOf(type->intValue());
    }
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("effectlist", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::background());
    const float pad = Theme::px(10.0f), gap = Theme::px(6.0f), headH = Theme::px(40.0f);
    const float right = pos.x + size.x - pad, bottom = pos.y + size.y - pad;
    const ExternalDevices::Device* device = externals && type->intValue() == fx::external ? externals->deviceIn(slot) : nullptr;
    const auto known = slotPreset.find(slot);
    const bool withPreset = known != slotPreset.end() && known->second.first == type->intValue() && !device;

    // the head: which slot, what is in it, EMPTY and CLOSE
    const std::size_t number = slot.rfind(".fx");
    std::string title = "INSERT " + (number == std::string::npos ? std::string("?") : slot.substr(number + 3));
    std::string inNow = type->intValue() == fx::none ? std::string("EMPTY") : device ? device->name : std::string(fx::typeInfo(type->intValue()).name);
    if (withPreset) inNow += "  -  " + known->second.second;
    title += "  -  NOW " + inNow;
    const float closeW = Theme::px(110.0f), emptyW = Theme::px(110.0f);
    widgets::textLeft(ImVec2(pos.x + pad, pos.y + pad), ImVec2(right - closeW - emptyW - 2.0f * gap, pos.y + pad + headH), title.c_str(), Theme::px(16.0f), Theme::ink(Theme::textAlpha));
    ImGui::SetCursorScreenPos(ImVec2(right - closeW - gap - emptyW, pos.y + pad));
    if (widgets::button("lempty", "EMPTY", ImVec2(emptyW, headH), false, type->intValue() == fx::none)) {
        putEffect(slot, fx::none);
        pickSlot.clear();
    }
    ImGui::SetCursorScreenPos(ImVec2(right - closeW, pos.y + pad));
    if (widgets::button("lclose", "CLOSE", ImVec2(closeW, headH))) pickSlot.clear();
    const float top = pos.y + pad + headH + gap * 2.0f;
    const float lineH = Theme::px(24.0f);
    const float listBottom = bottom - lineH - gap;

    // the categories
    const int categories = InsertPresets::categoryCount();
    // one column of them, or two on a short screen, so that each stays a finger high
    const auto rowsOf = [&](int columns) { return (categories + columns - 1) / columns; };
    const auto heightIn = [&](int columns) { return (listBottom - top - gap * static_cast<float>(rowsOf(columns) - 1)) / static_cast<float>(rowsOf(columns)); };
    const int catColumns = heightIn(1) < Theme::px(40.0f) ? 2 : 1;
    const float catColumnW = std::max(Theme::px(catColumns == 1 ? 150.0f : 128.0f), size.x * 0.15f);
    const float catW = catColumnW * static_cast<float>(catColumns) + gap * static_cast<float>(catColumns - 1);
    const float catH = std::min(Theme::px(48.0f), heightIn(catColumns));
    for (int c = 0; c < categories; ++c) {
        ImGui::PushID(c);
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + static_cast<float>(c % catColumns) * (catColumnW + gap), top + static_cast<float>(c / catColumns) * (catH + gap)));
        if (widgets::button("cat", InsertPresets::categoryName(c), ImVec2(catColumnW, catH), c == pickCategory)) {
            pickCategory = c;
            pickSaving = false;
        }
        ImGui::PopID();
    }

    // the category's effects, and in UTILITY the effects on the desk; a device or a plain EXTERNAL goes straight in
    static const std::vector<ExternalDevices::Device> nothing;
    const bool inputSlot = slot.rfind("input.", 0) == 0;
    const std::vector<ExternalDevices::Device>& devices = externals && !inputSlot ? externals->devices().list() : nothing;
    std::vector<int> shownTypes;
    for (int t = 0; t < fx::typeCount; ++t)
        if (t != fx::none && InsertPresets::categoryOf(t) == pickCategory) shownTypes.push_back(t);
    if (pickCategory == InsertPresets::categoryOf(fx::external))
        for (std::size_t d = 0; d < devices.size(); ++d) shownTypes.push_back(fx::typeCount + static_cast<int>(d));
    const float fxX = pos.x + pad + catW + Theme::px(16.0f);
    const float fxW = std::max(Theme::px(170.0f), size.x * (catColumns == 1 ? 0.22f : 0.2f));
    const float fxH = std::min(Theme::px(48.0f), std::max(Theme::px(40.0f), catH));
    {
        const widgets::ScrollStyle scroll;
        ImGui::SetCursorScreenPos(ImVec2(fxX, top));
        ImGui::BeginChild("lfx", ImVec2(fxW, listBottom - top), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float w = fxW - (static_cast<float>(shownTypes.size()) * (fxH + gap) > listBottom - top ? scroll.width + gap : 0.0f);
        float y = origin.y;
        int tapped = -1;
        for (int t : shownTypes) {
            ImGui::PushID(t);
            ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
            const bool isIn = t < fx::typeCount ? (!device && type->intValue() == t) : (device && devices[static_cast<std::size_t>(t - fx::typeCount)].id == device->id);
            const std::string label = t < fx::typeCount ? std::string(fx::typeInfo(t).name) : devices[static_cast<std::size_t>(t - fx::typeCount)].name;
            if (widgets::button("fx", label.c_str(), ImVec2(w, fxH), t == pickType || (pickType < 0 && isIn))) tapped = t;
            if (isIn)   // a mark for the one in the slot
                draw->AddRectFilled(ImVec2(origin.x + Theme::px(5.0f), y + fxH * 0.3f), ImVec2(origin.x + Theme::px(9.0f), y + fxH * 0.7f), Theme::ink(Theme::textAlpha));
            ImGui::PopID();
            y += fxH + gap;
        }
        ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
        ImGui::Dummy(ImVec2(w, 1.0f));
        ImGui::EndChild();
        if (tapped >= 0) {
            pickSaving = false;
            pickSaid.clear();
            if (tapped >= fx::typeCount || !CellRack::isCell(tapped)) {
                putEffect(slot, tapped);
                pickSlot.clear();
            } else {
                pickType = tapped;
            }
        }
    }

    // the effect's presets: DEFAULT, its cell's, the user's; a tap puts it in the slot and closes the list
    const float px = fxX + fxW + Theme::px(16.0f);
    const float pw = right - px;
    const float rowH = Theme::px(44.0f);
    const bool cellChosen = pickType >= 0 && CellRack::isCell(pickType);
    const bool slotHasIt = cellChosen && type->intValue() == pickType;
    if (!cellChosen) {
        widgets::textLeft(ImVec2(px, top), ImVec2(right, top + rowH), "CHOOSE AN EFFECT FOR ITS PRESETS", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    } else if (!pickSaving) {
        std::vector<const InsertPresets::Preset*> list;   // a cell's own "Default" or "Init" is DEFAULT
        for (const InsertPresets::Preset& p : insertPresets->of(pickType)) {
            std::string n = p.name;
            for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (p.mine || (n != "default" && n != "init")) list.push_back(&p);
        }
        const widgets::ScrollStyle scroll;
        ImGui::SetCursorScreenPos(ImVec2(px, top));
        const float listH = listBottom - top - rowH - gap;
        ImGui::BeginChild("lpresets", ImVec2(pw, listH), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float w = pw - scroll.width - gap;
        const float delW = Theme::px(70.0f);
        const int columns = w > Theme::px(560.0f) ? 2 : 1;   // a wide screen: two to a row
        const float cellW = (w - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
        int picked = -2, deleted = -1;
        const std::string current = withPreset && slotHasIt ? known->second.second : std::string();
        for (int i = -1; i < static_cast<int>(list.size()); ++i) {
            const int at = i + 1;
            const float x = origin.x + static_cast<float>(at % columns) * (cellW + gap);
            const float y = origin.y + static_cast<float>(at / columns) * (rowH + gap);
            ImGui::PushID(i);
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            const bool mine = i >= 0 && list[static_cast<std::size_t>(i)]->mine;
            const std::string label = i < 0 ? std::string("DEFAULT") : list[static_cast<std::size_t>(i)]->name;
            const bool lit = i >= 0 ? label == current : slotHasIt && current.empty() && cellValues(slot).empty();
            if (widgets::button("p", mine ? (label + "  *").c_str() : label.c_str(), ImVec2(mine ? cellW - delW - gap : cellW, rowH), lit)) picked = i;
            if (mine) {
                ImGui::SetCursorScreenPos(ImVec2(x + cellW - delW, y));
                if (widgets::button("pdel", "DEL", ImVec2(delW, rowH))) deleted = i;
            }
            ImGui::PopID();
        }
        const int rows = (static_cast<int>(list.size()) + 1 + columns - 1) / columns;
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(rows) * (rowH + gap)));
        ImGui::Dummy(ImVec2(w, 1.0f));
        ImGui::EndChild();
        if (deleted >= 0) {
            const std::string gone = list[static_cast<std::size_t>(deleted)]->name;
            insertPresets->remove(pickType, gone);
            pickSaid = gone + " IS DELETED";
        } else if (picked >= -1) {
            static const std::vector<std::pair<std::string, float>> defaults;
            const InsertPresets::Preset* p = picked >= 0 ? list[static_cast<std::size_t>(picked)] : nullptr;
            const int t = pickType;
            if (device || type->intValue() != t) slotPreset.erase(slot);
            putPreset(slot, t, p ? p->values : defaults);
            if (p) slotPreset[slot] = {t, p->name};
            else slotPreset.erase(slot);
            pickSlot.clear();
        }
        ImGui::SetCursorScreenPos(ImVec2(px, listBottom - rowH));
        if (widgets::button("lsave", slotHasIt ? "SAVE THIS SLOT'S SETTINGS AS A PRESET" : "PUT IT IN TO SAVE ITS SETTINGS", ImVec2(pw, rowH), false, !slotHasIt) && slotHasIt) {
            pickSaving = true;
            pickName = withPreset ? known->second.second : std::string();
            pickShift = pickName.empty();
            pickSaid.clear();
        }
    } else {
        // the name on the keys, SAVE and CANCEL beside it
        constexpr std::size_t longest = 32;
        const float fieldH = Theme::px(48.0f), buttonW = Theme::px(120.0f);
        const float nameW = pw - 2.0f * (buttonW + gap);
        draw->AddRectFilled(ImVec2(px, top), ImVec2(px + nameW, top + fieldH), Theme::ink(Theme::idleAlpha), Theme::px(7.0f));
        draw->AddRect(ImVec2(px, top), ImVec2(px + nameW, top + fieldH), Theme::ink(Theme::outlineAlpha), Theme::px(7.0f), Theme::px(2.0f));
        widgets::textLeft(ImVec2(px + Theme::px(12.0f), top), ImVec2(px + nameW, top + fieldH), (pickName + "_").c_str(), Theme::px(18.0f), Theme::ink(Theme::textAlpha));
        const auto key = widgets::typing::append(pickName, longest, widgets::typing::letters);
        std::string typed = pickName;
        while (!typed.empty() && typed.back() == ' ') typed.pop_back();
        bool taken = false;
        for (const InsertPresets::Preset& p : insertPresets->of(pickType)) taken = taken || (p.mine && p.name == typed);
        ImGui::SetCursorScreenPos(ImVec2(px + nameW + gap, top));
        if ((widgets::button("lsaveit", taken ? "SAVE OVER" : "SAVE", ImVec2(buttonW, fieldH), !typed.empty(), typed.empty() || !slotHasIt) || key == widgets::typing::Key::enter) && !typed.empty() && slotHasIt) {
            if (insertPresets->save(pickType, typed, cellValues(slot))) {
                slotPreset[slot] = {pickType, typed};
                pickSaid = typed + " IS SAVED IN " + fx::typeInfo(pickType).name + "'S PRESETS";
            }
            pickSaving = false;
        }
        ImGui::SetCursorScreenPos(ImVec2(px + nameW + gap + buttonW + gap, top));
        if (widgets::button("lcancel", "CANCEL", ImVec2(buttonW, fieldH)) || key == widgets::typing::Key::escape) pickSaving = false;
        static constexpr const char* rows[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm./+"};
        const float ky = top + fieldH + gap * 2.0f;
        const float keyW = (pw - 9.0f * gap) / 10.0f;
        const float keyH = std::min(Theme::px(64.0f), (listBottom - ky - 4.0f * gap) / 5.0f);
        const auto put = [&](char c) {
            if (pickName.size() >= longest) return;
            pickName += c;
            pickShift = c == ' ';
        };
        for (int r = 0; r < 4; ++r)
            for (int c = 0; rows[r][c]; ++c) {
                const char key = pickShift ? static_cast<char>(std::toupper(static_cast<unsigned char>(rows[r][c]))) : rows[r][c];
                const char label[2] = {key, '\0'};
                ImGui::SetCursorScreenPos(ImVec2(px + static_cast<float>(c) * (keyW + gap), ky + static_cast<float>(r) * (keyH + gap)));
                ImGui::PushID(r * 16 + c);
                if (widgets::button("lk", label, ImVec2(keyW, keyH))) put(key);
                ImGui::PopID();
            }
        const float ly = ky + 4.0f * (keyH + gap);
        const auto wide = [&](const char* id, const char* label, float from, float keys, bool lit) {
            ImGui::SetCursorScreenPos(ImVec2(px + from * (keyW + gap), ly));
            return widgets::button(id, label, ImVec2(keys * (keyW + gap) - gap, keyH), lit);
        };
        if (wide("lshift", "SHIFT", 0, 2, pickShift)) pickShift = !pickShift;
        if (wide("lspace", "SPACE", 2, 4, false) && !pickName.empty()) put(' ');
        if (wide("ldel", "DEL", 6, 2, false) && !pickName.empty()) {
            pickName.pop_back();
            pickShift = pickName.empty() || pickName.back() == ' ';
        }
        if (wide("lclear", "CLEAR", 8, 2, false)) pickName.clear(), pickShift = true;
    }
    const std::string line = !pickSaid.empty() ? pickSaid
                           : cellChosen ? std::string(fx::typeInfo(pickType).name) + ": A TAP ON A PRESET PUTS IT IN THE SLOT  (* YOURS)"
                                        : std::string("A CATEGORY, AN EFFECT, A PRESET");
    widgets::textLeft(ImVec2(pos.x + pad, bottom - lineH), ImVec2(right, bottom), line.c_str(), Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    ImGui::EndChild();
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
    // the cells' values go with them: <slot>.<key>.<id> under the other slot's name. The same
    // effect both sides keeps its cells, so they trade values; otherwise each new cell finds
    // them in the stash as it binds (CellRack::bind), as a session's are found
    std::vector<std::pair<std::string, float>> fromA, fromB;
    for (int i = 0; i < params.count(); ++i) {
        const Parameter& q = params.at(i);
        if (q.retired()) continue;
        const std::string& id = q.id();
        if (id.rfind(pa + ".", 0) == 0 && id != pa + ".type") fromA.emplace_back(pb + id.substr(pa.size()), q.value());
        else if (id.rfind(pb + ".", 0) == 0 && id != pb + ".type") fromB.emplace_back(pa + id.substr(pb.size()), q.value());
    }
    const bool same = ta->intValue() == tb->intValue();
    for (const auto* list : {&fromA, &fromB})
        for (const auto& [id, value] : *list) {
            if (!same) params.stash(id, value);
            else if (Parameter* q = params.find(id)) q->set(value);
        }
    const float t = ta->value();
    ta->set(tb->value());
    tb->set(t);
    // and the names of the presets they were given
    const auto ka = slotPreset.find(pa);
    std::optional<std::pair<int, std::string>> fromSlotA, fromSlotB;
    if (ka != slotPreset.end()) fromSlotA = ka->second, slotPreset.erase(ka);
    if (const auto again = slotPreset.find(pb); again != slotPreset.end()) fromSlotB = again->second, slotPreset.erase(again);
    if (fromSlotA) slotPreset[pb] = *fromSlotA;
    if (fromSlotB) slotPreset[pa] = *fromSlotB;
    const bool fullA = fullView.erase(pa) > 0, fullB = fullView.erase(pb) > 0;   // and which view each shows
    if (fullA) fullView.insert(pb);
    if (fullB) fullView.insert(pa);
    // the core's LFO and envelope routes stay on the effect they were set on
    for (int r = 1; r <= ModEngine::routeCount; ++r)
        if (Parameter* slot = params.find("mod.route." + std::to_string(r) + ".slot")) {
            if (slot->intValue() == slotA) slot->set(static_cast<float>(slotB));
            else if (slot->intValue() == slotB) slot->set(static_cast<float>(slotA));
        }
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
    const auto heightOf = [&](int i) {
        const Parameter* type = params.find(owner + ".fx" + std::to_string(i + 1) + ".type");
        if (type && type->intValue() == fx::none && insertPresets) return Theme::px(38.0f);   // an empty slot: a line to tap
        // a cell with a rack strip: every strip the same height, three to the page; its full view all the page
        if (type && CellRack::hasRack(type->intValue()))
            return fullView.count(owner + ".fx" + std::to_string(i + 1)) ? std::clamp(size.y - Theme::px(52.0f), Theme::px(360.0f), Theme::px(764.0f)) : Theme::px(246.0f);
        if (type && type->intValue() == fx::external) return std::max(rowH, Theme::px(250.0f));
        return rowH;
    };
    float all = Theme::px(6.0f) - gap;
    for (int i = 0; i < shown; ++i) all += heightOf(i) + gap;
    const bool scrolls = all > size.y + 0.5f;
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("insertlist", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse |
                          (scrolls ? ImGuiWindowFlags_AlwaysVerticalScrollbar : ImGuiWindowFlags_NoScrollbar));
    // a little room above the first box, whose title sits on its top edge
    const ImVec2 origin(ImGui::GetCursorScreenPos().x, ImGui::GetCursorScreenPos().y + Theme::px(6.0f));
    const float width = size.x - (scrolls ? scroll.width + Theme::px(6.0f) : 0.0f);
    float y = origin.y;
    for (int i = 0; i < shown; ++i) {
        const float h = heightOf(i);
        if (!scrollTo.empty() && scrollTo == owner + ".fx" + std::to_string(i + 1)) {
            ImGui::SetScrollY(y - origin.y);
            scrollTo.clear();
        }
        drawInsert(owner, i, ImVec2(origin.x, y), ImVec2(width, h));
        y += h + gap;
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, y - origin.y - gap));
    ImGui::EndChild();
}

int MixerView::mixEffects()
{
    return masterTarget;
}
