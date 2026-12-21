#include "SynthView.hpp"

#include "NoteRecorder.hpp"
#include "RecordStrip.hpp"
#include "LiveKeys.hpp"

#include "Prefs.hpp"
#include "SynthPresets.hpp"
#include "VoiceMidiOut.hpp"
#include "Widgets/Overlay.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <cstdio>

using odyssey::Param;
using odyssey::ParamInfo;
using odyssey::ParamKind;

namespace {

constexpr int rowsLeast = 12, rowsMost = 36;   ///< The roll's zoom: one octave to three.
constexpr int stepsLeast = 4;                  ///< ... and the fewest steps across.

constexpr const char* pageNames[] = {"ROLL", "SEQ", "ROUTE", "VCO", "LFO", "VCF", "MIX", "ENV", "FX"};

/// @brief One column of the panel: a slider, a switch under it, or both.
///
/// The hardware puts a modulation depth slider next to the thing it modulates with a
/// source switch beneath it, rather than collecting modulation into a matrix page, so a
/// column can carry both and they belong together.
struct Column {
    const char* caption;    ///< printed under the slider
    Param slider;           ///< Param::count for a switch-only column
    bool bipolar;           ///< the slider travels either side of centre
    Param toggle;           ///< Param::count for no switch
    const char* swCaption;  ///< printed under the switch, or nullptr
    widgets::CapColour cap; ///< what the slider does, as the panel colours it
    /// When the time it sets follows the MIDI clock - while switch @ref syncSwitch is at
    /// @ref syncValue - the slider picks this note value instead (Param::count: never), and
    /// a slider that is only a division is dimmed while it does not apply.
    Param division = Param::count;
    Param syncSwitch = Param::count;
    int syncValue = 1;
};

constexpr Param none = Param::count;

/// @brief One of the panel's labelled modules.
struct Module {
    const char* title;      ///< the orange box across the top
    const char* shortTitle; ///< used when the module is too narrow for the full name
    const Column* columns;
    int count;
};

/// @brief A page of modules.
struct Panel {
    const Module* modules;
    int count;
};

// Mod slots are addressed by what they drive; see SynthPatches::Slot.
constexpr Param fmDepth(int slot) { return odyssey::modDepthParam(slot); }
constexpr Param fmSrc(int slot) { return odyssey::modSrcParam(slot); }

// --- VCO -------------------------------------------------------------------
constexpr Column vco1Cols[] = {
    {"OCT",     Param::vco1Oct,  true,  none,             nullptr, widgets::CapColour::blue},
    {"TUNE",    Param::vco1Tune, true,  none,             nullptr, widgets::CapColour::blue},
    {"SAW/PLS", Param::vco1Mix,  false, Param::vco1Wave,  "WAVE", widgets::CapColour::blue},
    {"PW",      Param::vco1Pw,   false, none,             nullptr, widgets::CapColour::blue},
    {"FM",      fmDepth(0),      true,  fmSrc(0),         "SRC", widgets::CapColour::salmon},
    {"PWM",     fmDepth(1),      true,  fmSrc(1),         "SRC", widgets::CapColour::salmon},
};
constexpr Column vco2Cols[] = {
    {"OCT",     Param::vco2Oct,  true,  none,             nullptr, widgets::CapColour::teal},
    {"TUNE",    Param::vco2Tune, true,  none,             nullptr, widgets::CapColour::teal},
    {"SAW/PLS", Param::vco2Mix,  false, Param::vco2Wave,  "WAVE", widgets::CapColour::teal},
    {"PW",      Param::vco2Pw,   false, none,             nullptr, widgets::CapColour::teal},
    {"FM",      fmDepth(2),      true,  fmSrc(2),         "SRC", widgets::CapColour::salmon},
    {"PWM",     fmDepth(3),      true,  fmSrc(3),         "SRC", widgets::CapColour::salmon},
    {nullptr,   none,            false, Param::vco2Sync,  "SYNC", widgets::CapColour::teal},
    {nullptr,   none,            false, Param::vco2Lfo,   "LF", widgets::CapColour::teal},
};
constexpr Column noiseCols[] = {
    {"NOISE",   Param::noise,    false, Param::noisePink, "COLOUR", widgets::CapColour::grey},
};
constexpr Module vcoModules[] = {
    {"VOLTAGE CONTROLLED OSCILLATOR 1", "VCO 1", vco1Cols, static_cast<int>(std::size(vco1Cols))},
    {"VOLTAGE CONTROLLED OSCILLATOR 2", "VCO 2", vco2Cols, static_cast<int>(std::size(vco2Cols))},
    {"NOISE GENERATOR", "NOISE", noiseCols, static_cast<int>(std::size(noiseCols))},
};

// --- LFO and sample & hold --------------------------------------------------
// A time that can follow the MIDI clock has one slider: its rate, free; a note value, synced.
constexpr Column lfoCols[] = {
    {"RATE",  Param::lfoRate, false, Param::lfoWave,  "WAVE", widgets::CapColour::salmon, Param::lfoDivision, Param::lfoSync, 1},
    {nullptr, none,           false, Param::lfoSync,  "SYNC", widgets::CapColour::salmon},
    {"RATE MOD", fmDepth(6),  true,  fmSrc(6),        "SRC", widgets::CapColour::salmon},
};
// The S&H mixer, as the Odyssey's: VCO1 (saw or square) and the noise generator, plus the
// modulation source the SOURCE switch picks; what they add up to is sampled on the clock.
constexpr Column shCols[] = {
    {"VCO 1",      Param::shVco1,  false, Param::shVco1Sqr, "WAVE",   widgets::CapColour::blue},
    {"NOISE",      Param::shNoise, false, none,             nullptr,  widgets::CapColour::grey},
    {"MOD",        Param::shMod,   false, Param::shSrc,     "SOURCE", widgets::CapColour::salmon},
    {"OUTPUT LAG", Param::shLag,   false, none,             nullptr,  widgets::CapColour::yellow},
    {"RATE",       Param::shDivision, false, Param::shClk,  "CLOCK",  widgets::CapColour::yellow, Param::shDivision, Param::shClk, 2},
};
constexpr Column retrigCols[] = {
    {"RATE", Param::retrigDivision, false, Param::retrigMode, "MODE", widgets::CapColour::yellow, Param::retrigDivision, Param::retrigMode, 1},
};
constexpr Module lfoModules[] = {
    {"LOW FREQUENCY OSCILLATOR", "LFO", lfoCols, static_cast<int>(std::size(lfoCols))},
    {"SAMPLE / HOLD", "S/H", shCols, static_cast<int>(std::size(shCols))},
    {"RETRIGGER", "RETRIG", retrigCols, static_cast<int>(std::size(retrigCols))},
};

// --- filter -----------------------------------------------------------------
constexpr Column vcfCols[] = {
    {"CUTOFF", Param::cutoff,   false, Param::vcfType, "TYPE", widgets::CapColour::grey},
    {"RESO",   Param::reso,     false, none,     nullptr, widgets::CapColour::grey},
    {"KBD",    Param::kbdTrack, false, none,     nullptr, widgets::CapColour::grey},
    {"FM",     fmDepth(4),      true,  fmSrc(4), "SRC", widgets::CapColour::salmon},
};
constexpr Column hpfCols[] = {
    {"HPF", Param::hpf, false, none, nullptr, widgets::CapColour::grey},
};
constexpr Column driveCols[] = {
    {"DRIVE", Param::driveAmt,   false, Param::driveModel, "MODEL", widgets::CapColour::red},
    {"TONE",  Param::driveTone,  false, none,              nullptr, widgets::CapColour::grey},
    {"LEVEL", Param::driveLevel, false, none,              nullptr, widgets::CapColour::red},
};
constexpr Module vcfModules[] = {
    {"VOLTAGE CONTROLLED FILTER", "VCF", vcfCols, static_cast<int>(std::size(vcfCols))},
    {"HIGH PASS FILTER", "HPF", hpfCols, static_cast<int>(std::size(hpfCols))},
    {"DRIVE", "DRIVE", driveCols, static_cast<int>(std::size(driveCols))},
};

// --- mixer ------------------------------------------------------------------
constexpr Column mixCols[] = {
    {"VCO 1", Param::mixVco1,  false, none,           nullptr, widgets::CapColour::blue},
    {"VCO 2", Param::mixVco2,  false, none,           nullptr, widgets::CapColour::teal},
    {"SUB",   Param::subLevel, false, Param::subOct,  "OCT", widgets::CapColour::blue},
    {"NOISE", Param::noise,    false, none,           nullptr, widgets::CapColour::grey},
    {"RING",  Param::ring,     false, none,           nullptr, widgets::CapColour::grey},
};
constexpr Module mixModules[] = {
    {"AUDIO MIXER", "MIXER", mixCols, static_cast<int>(std::size(mixCols))},
};

// --- envelopes --------------------------------------------------------------
constexpr Column adsrCols[] = {
    {"ATTACK",  Param::adsrA, false, none, nullptr, widgets::CapColour::red},
    {"DECAY",   Param::adsrD, false, none, nullptr, widgets::CapColour::red},
    {"SUSTAIN", Param::adsrS, false, none, nullptr, widgets::CapColour::red},
    {"RELEASE", Param::adsrR, false, none, nullptr, widgets::CapColour::red},
};
constexpr Column arCols[] = {
    {"ATTACK",  Param::arA, false, none, nullptr, widgets::CapColour::red},
    {"RELEASE", Param::arR, false, none, nullptr, widgets::CapColour::red},
};
constexpr Column vcaCols[] = {
    {"VCA MOD", fmDepth(5), true,  fmSrc(5),        "SRC", widgets::CapColour::salmon},
    {nullptr,   none,       false, Param::vcaAdsr,  "VCA", widgets::CapColour::red},
    {nullptr,   none,       false, Param::duoMode,  "VOICE", widgets::CapColour::red},
};
constexpr Module envModules[] = {
    {"ADSR ENVELOPE GENERATOR", "ADSR", adsrCols, static_cast<int>(std::size(adsrCols))},
    {"AR ENVELOPE GENERATOR", "AR ENV", arCols, static_cast<int>(std::size(arCols))},
    {"VOLTAGE CONTROLLED AMPLIFIER", "VCA", vcaCols, static_cast<int>(std::size(vcaCols))},
};

// --- effects and output -----------------------------------------------------
constexpr Column chorusCols[] = {
    {"RATE",  Param::chorusRate,  false, none, nullptr, widgets::CapColour::salmon},
    {"DEPTH", Param::chorusDepth, false, none, nullptr, widgets::CapColour::salmon},
    {"MIX",   Param::chorusMix,   false, none, nullptr, widgets::CapColour::salmon},
};
constexpr Column delayCols[] = {
    {"TIME", Param::delayTime, false, none,                   nullptr, widgets::CapColour::yellow},
    {"FB",   Param::delayFb,   false, none,                   nullptr, widgets::CapColour::yellow},
    {"MIX",  Param::delayMix,  false, none,                   nullptr, widgets::CapColour::yellow},
    {nullptr, none,            false, Param::delayStereo,     "ST", widgets::CapColour::yellow},
    {nullptr, none,            false, Param::delayPingpong,   "PP", widgets::CapColour::yellow},
};
constexpr Column outCols[] = {
    {"LEVEL",  Param::outLevel,   false, Param::outRoute, "ROUTE", widgets::CapColour::red},
    {"PAN",    Param::outPan,     true,  none,            nullptr, widgets::CapColour::red},
    {"CHORUS", Param::sendChorus, false, none,            nullptr, widgets::CapColour::salmon},
    {"DELAY",  Param::sendDelay,  false, none,            nullptr, widgets::CapColour::yellow},
    {"MASTER", Param::master,     false, none,            nullptr, widgets::CapColour::red},
};
constexpr Module fxModules[] = {
    {"CHORUS", "CHORUS", chorusCols, static_cast<int>(std::size(chorusCols))},
    {"BBD DELAY", "DELAY", delayCols, static_cast<int>(std::size(delayCols))},
    {"OUTPUT", "OUT", outCols, static_cast<int>(std::size(outCols))},
};

Panel panelFor(int page)
{
    switch (page) {
        case 3: return {vcoModules, static_cast<int>(std::size(vcoModules))};
        case 4: return {lfoModules, static_cast<int>(std::size(lfoModules))};
        case 5: return {vcfModules, static_cast<int>(std::size(vcfModules))};
        case 6: return {mixModules, static_cast<int>(std::size(mixModules))};
        case 7: return {envModules, static_cast<int>(std::size(envModules))};
        case 8: return {fxModules, static_cast<int>(std::size(fxModules))};
        default: return {nullptr, 0};
    }
}

/// @brief Whether a MIDI note is a black key, for shading the roll.
bool isBlackKey(int pitch)
{
    switch (((pitch % 12) + 12) % 12) {
        case 1: case 3: case 6: case 8: case 10: return true;
        default: return false;
    }
}

/// @brief Name a MIDI note, e.g. "C4".
void noteName(int pitch, char* out, std::size_t n)
{
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int octave = pitch / 12 - 1;
    std::snprintf(out, n, "%s%d", names[((pitch % 12) + 12) % 12], octave);
}

}  // namespace

SynthView::SynthView(Transport& transportIn, OdysseyLink& linkIn, SynthPlayer& playerIn,
                     SynthPatches& patchesIn, Section sectionIn)
    : section(sectionIn)
    , transport(transportIn)
    , link(linkIn)
    , player(playerIn)
    , patches(patchesIn)
{
    page = static_cast<Page>(firstPage());
}

int SynthView::firstPage() const
{
    return section == Section::roll ? static_cast<int>(Page::roll) : section == Section::seq ? static_cast<int>(Page::seq)
                                                                                              : static_cast<int>(Page::vco);
}

int SynthView::lastPage() const
{
    return section == Section::roll ? static_cast<int>(Page::roll) : section == Section::seq ? static_cast<int>(Page::route)
                                                                                              : pageCount - 1;
}

void SynthView::setPage(int index)
{
    if (index >= firstPage() && index <= lastPage())
        page = static_cast<Page>(index);
}

void SynthView::valueText(Param id, char* out, std::size_t n) const
{
    const ParamInfo* info = odyssey::paramInfo(id);
    if (info == nullptr) { std::snprintf(out, n, "-"); return; }

    const float value = odyssey::paramToValue(*info, patches.raw(voice, id));

    if (info->kind != ParamKind::continuous) {
        const int option = static_cast<int>(value + 0.5f);
        if (info->options != nullptr && info->options[option] != nullptr)
            std::snprintf(out, n, "%s", info->options[option]);
        else
            std::snprintf(out, n, "%d", option);
        return;
    }
    const float span = std::fabs(info->max - info->min);
    if (span >= 1000.0f)       std::snprintf(out, n, "%.0f%s", value, info->unit);
    else if (span >= 20.0f)    std::snprintf(out, n, "%.1f%s", value, info->unit);
    else                       std::snprintf(out, n, "%.2f%s", value, info->unit);
}

/// @brief Draw one column: a value, a slider, its caption and the switch beneath.
void SynthView::drawColumn(const void* columnPtr, ImVec2 pos, ImVec2 size, float swH)
{
    const auto& col = *static_cast<const Column*>(columnPtr);
    const float capH = Theme::px(13.0f);
    const float gap = Theme::px(2.0f);

    float y = pos.y;
    if (col.slider != none) {
        // synced to the MIDI clock, the slider sets a note value; a division-only slider is
        // dimmed while its time does not follow the clock
        bool synced = false;
        if (col.division != none && col.syncSwitch != none) {
            const ParamInfo* sw = odyssey::paramInfo(col.syncSwitch);
            const int swCount = sw && sw->kind != ParamKind::continuous ? static_cast<int>(sw->max) + 1 : 2;
            synced = odyssey::choiceOf(patches.raw(voice, col.syncSwitch), swCount) == col.syncValue;
        }
        const Param shown = synced ? col.division : col.slider;
        const bool idle = col.division == col.slider && !synced;
        const ParamInfo* info = odyssey::paramInfo(shown);
        char text[24];
        valueText(shown, text, sizeof text);

        const float sliderH = size.y - capH - swH - gap;
        if (sliderH > Theme::px(20.0f) && info != nullptr) {
            float v = static_cast<float>(patches.raw(voice, shown)) / 65535.0f;
            const bool stepped = info->kind != ParamKind::continuous;
            const int steps = stepped ? static_cast<int>(info->max) + 1 : 0;
            if (stepped)   // a note value sits on its step, not between
                v = static_cast<float>(odyssey::choiceOf(patches.raw(voice, shown), steps)) / static_cast<float>(std::max(1, steps - 1));
            ImGui::PushID(static_cast<int>(shown));
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, idle ? 0.35f : 1.0f);
            ImGui::SetCursorScreenPos(ImVec2(pos.x, y));
            if (widgets::panelSlider("s", ImVec2(size.x, sliderH), &v, col.cap, col.bipolar, text)) {
                std::uint16_t next = static_cast<std::uint16_t>(std::clamp(v, 0.0f, 1.0f) * 65535.0f);
                if (stepped)   // to the nearest note value
                    next = odyssey::paramFromValue(*info, std::round(std::clamp(v, 0.0f, 1.0f) * static_cast<float>(steps - 1)));
                patches.set(voice, shown, next);
                link.setParam(voice, shown, next);
            }
            ImGui::PopStyleVar();
            ImGui::PopID();
        }
        y += sliderH + gap;
        if (col.caption != nullptr)
            widgets::textCentered(ImVec2(pos.x, y), ImVec2(pos.x + size.x, y + capH), col.caption,
                                  Theme::baseFontSize * 0.62f, Theme::ink(Theme::textAlpha));
        y += capH + gap;
    } else {
        // a switch on its own sits where the slider's foot would be
        y = pos.y + size.y - swH;
    }

    if (col.toggle == none) return;
    const ParamInfo* info = odyssey::paramInfo(col.toggle);
    if (info == nullptr) return;
    const int count = info->kind == ParamKind::continuous ? 2 : static_cast<int>(info->max) + 1;
    int index = odyssey::choiceOf(patches.raw(voice, col.toggle), count);
    ImGui::PushID(static_cast<int>(col.toggle) + 4096);
    ImGui::SetCursorScreenPos(ImVec2(pos.x, y));
    if (widgets::panelSwitch("w", ImVec2(size.x, swH), col.swCaption, info->options, count, &index)) {
        const auto value = odyssey::paramFromValue(*info, static_cast<float>(index));
        patches.set(voice, col.toggle, value);
        link.setParam(voice, col.toggle, value);
    }
    ImGui::PopID();
}

void SynthView::drawPanel(ImVec2 pos, ImVec2 size)
{
    const Panel panel = panelFor(static_cast<int>(page));
    if (panel.count == 0) return;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float gap = Theme::px(5.0f);
    const float titleH = Theme::px(19.0f);

    // One switch row height for the whole page, whether or not a given column has a
    // switch, so every slider is the same length and the captions share a baseline
    // right across the panel.
    int columnsTotal = 0;
    bool anySwitch = false;
    for (int m = 0; m < panel.count; ++m) {
        columnsTotal += panel.modules[m].count;
        for (int c = 0; c < panel.modules[m].count; ++c)
            if (panel.modules[m].columns[c].toggle != none) anySwitch = true;
    }
    if (columnsTotal == 0) return;
    const float swH = anySwitch ? Theme::px(76.0f) : 0.0f;

    // Modules take the width their columns need, so every slider on the page is the
    // same size. A column is capped, though: a page with only a few of them would
    // otherwise stretch them into something that no longer reads as a panel slider,
    // so a narrow page is centred instead.
    const float spare = size.x - static_cast<float>(panel.count - 1) * gap;
    const float colW = std::min(spare / static_cast<float>(columnsTotal), Theme::px(58.0f));
    const float used = colW * static_cast<float>(columnsTotal) +
                       static_cast<float>(panel.count - 1) * gap;

    float x = pos.x + (size.x - used) * 0.5f;
    for (int m = 0; m < panel.count; ++m) {
        const Module& mod = panel.modules[m];
        const float w = colW * static_cast<float>(mod.count);

        // the module's own panel area, then its orange name box
        draw->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + w, pos.y + size.y),
                            Theme::ink(Theme::idleAlpha * 0.5f), Theme::px(4.0f));
        draw->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + w, pos.y + titleH),
                            Theme::accent(Theme::enabledAlpha), Theme::px(4.0f));
        const float titleFont = Theme::baseFontSize * 0.66f;
        const float room = w - Theme::px(6.0f);
        const char* name = widgets::textSize(mod.title, titleFont).x <= room ? mod.title
                                                                             : mod.shortTitle;
        widgets::textCentered(ImVec2(x + Theme::px(3.0f), pos.y),
                              ImVec2(x + w - Theme::px(3.0f), pos.y + titleH), name,
                              titleFont, Theme::onEnabled());

        const float innerY = pos.y + titleH + Theme::px(3.0f);
        const float innerH = size.y - titleH - Theme::px(5.0f);
        for (int c = 0; c < mod.count; ++c) {
            ImGui::PushID(&mod.columns[c]);   // a parameter shown in two modules (NOISE) is two controls
            drawColumn(&mod.columns[c], ImVec2(x + static_cast<float>(c) * colW, innerY),
                       ImVec2(colW, innerH), swH);
            ImGui::PopID();
        }
        x += w + gap;
    }
}

bool SynthView::darkLook() const
{
    const std::string chosen = prefs ? prefs->get("oddy.look") : std::string();
    return chosen.empty() ? Theme::isDark() : chosen == "dark";
}

void SynthView::drawFullPanel(ImVec2 pos, ImVec2 size)
{
    // The two looks: the white panel with black lettering and outlined names, and the black
    // speckled one with orange lines and orange name boxes.
    const bool dark = darkLook();
    const ImVec4 panel = dark ? ImVec4(0.135f, 0.127f, 0.122f, 1.0f) : ImVec4(0.902f, 0.898f, 0.878f, 1.0f);
    const ImVec4 ink = dark ? ImVec4(0.91f, 0.89f, 0.87f, 1.0f) : ImVec4(0.09f, 0.09f, 0.09f, 1.0f);
    const ImU32 line = dark ? IM_COL32(214, 110, 50, 255) : IM_COL32(24, 24, 24, 255);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    draw->AddRectFilled(pos, end, ImGui::GetColorU32(panel), Theme::px(6.0f));
    if (dark) {
        // the speckle: the same scatter every frame, about one fleck per 30 x 30 px
        std::uint32_t seed = 0x9E3779B9u;
        auto next = [&seed] { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.0f; };
        const int flecks = static_cast<int>(size.x * size.y / (Theme::px(30.0f) * Theme::px(30.0f)));
        const float d = std::max(1.0f, Theme::px(1.2f));
        for (int i = 0; i < flecks; ++i) {
            const ImVec2 p(pos.x + next() * size.x, pos.y + next() * size.y);
            const int shade = 70 + static_cast<int>(next() * 70.0f);
            draw->AddRectFilled(p, ImVec2(p.x + d, p.y + d), IM_COL32(shade, shade - 4, shade - 8, 255));
        }
    }
    draw->AddRect(pos, end, line, Theme::px(6.0f), Theme::px(1.5f));

    const Theme::PaletteScope palette(ink, panel);   // the widgets on it take its colours
    const Module* rows[2][9] = {
        {&vcoModules[2], &vcoModules[0], &vcoModules[1], &lfoModules[0], &lfoModules[1], &lfoModules[2], &mixModules[0]},
        {&vcfModules[0], &vcfModules[1], &vcfModules[2], &envModules[2], &envModules[1], &envModules[0], &fxModules[0],
         &fxModules[1], &fxModules[2]},
    };
    const int counts[2] = {7, 9};

    const float pad = Theme::px(10.0f);
    const float gap = Theme::px(14.0f);      // between modules, with the dividing line in it
    const float rowGap = Theme::px(16.0f);
    const float titleH = Theme::px(22.0f);
    const float swH = Theme::px(76.0f);
    const float rowH = (size.y - 2.0f * pad - rowGap) * 0.5f;
    // one column width for both rows, so the sliders line up down the panel
    float colW = Theme::px(64.0f);
    for (int r = 0; r < 2; ++r) {
        int columns = 0;
        for (int m = 0; m < counts[r]; ++m)
            columns += rows[r][m]->count;
        colW = std::min(colW, (size.x - 2.0f * pad - static_cast<float>(counts[r] - 1) * gap) / static_cast<float>(columns));
    }

    for (int r = 0; r < 2; ++r) {
        float used = static_cast<float>(counts[r] - 1) * gap;
        for (int m = 0; m < counts[r]; ++m)
            used += colW * static_cast<float>(rows[r][m]->count);
        float x = pos.x + (size.x - used) * 0.5f;
        const float y = pos.y + pad + static_cast<float>(r) * (rowH + rowGap);
        for (int m = 0; m < counts[r]; ++m) {
            const Module& mod = *rows[r][m];
            const float w = colW * static_cast<float>(mod.count);
            // the module's name in its box: outlined on the white panel, orange on the black
            const ImVec2 b0(x + Theme::px(4.0f), y), b1(x + w - Theme::px(4.0f), y + titleH);
            if (dark)
                draw->AddRectFilled(b0, b1, line, Theme::px(2.0f));
            else
                draw->AddRect(b0, b1, line, 0.0f, Theme::px(1.2f));
            const float titleFont = Theme::baseFontSize * 0.66f;
            const char* name = widgets::textSize(mod.title, titleFont).x <= b1.x - b0.x - Theme::px(6.0f) ? mod.title : mod.shortTitle;
            widgets::textCentered(b0, b1, name, titleFont, dark ? IM_COL32(250, 245, 238, 255) : ImGui::GetColorU32(ink));
            for (int c = 0; c < mod.count; ++c) {
                ImGui::PushID(&mod.columns[c]);   // a parameter shown in two modules (NOISE) is two controls
                drawColumn(&mod.columns[c], ImVec2(x + static_cast<float>(c) * colW, y + titleH + Theme::px(6.0f)),
                           ImVec2(colW, rowH - titleH - Theme::px(6.0f)), swH);
                ImGui::PopID();
            }
            x += w;
            if (m + 1 < counts[r])   // the line between modules, as the panel prints it
                draw->AddLine(ImVec2(x + gap * 0.5f, y), ImVec2(x + gap * 0.5f, y + rowH), line, Theme::px(1.2f));
            x += gap;
        }
    }
    // and the one between the rows
    const float midY = pos.y + pad + rowH + rowGap * 0.5f;
    draw->AddLine(ImVec2(pos.x + pad, midY), ImVec2(end.x - pad, midY), line, Theme::px(1.2f));
}

void SynthView::drawHeader(ImVec2 pos, ImVec2 size)
{
    const float gap = Theme::px(4.0f);
    const float voiceW = Theme::px(34.0f);

    // voice tabs
    for (int v = 0; v < SynthPlayer::voiceCount; ++v) {
        char label[8];
        std::snprintf(label, sizeof label, "V%d", v + 1);
        ImGui::SetCursorScreenPos(ImVec2(pos.x + static_cast<float>(v) * (voiceW + gap), pos.y));
        ImGui::PushID(v);
        if (widgets::button("voice", label, ImVec2(voiceW, size.y), voice == v)) voice = v;
        ImGui::PopID();
    }

    // PRESET sits at the far right, where it is reachable without crossing the tabs; it is
    // the patches', so only the board's own screen has it
    const float presetW = section == Section::synth ? Theme::px(62.0f) : 0.0f;
    if (section == Section::synth) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - presetW, pos.y));
        if (widgets::button("preset", "PRESET", ImVec2(presetW, size.y), presetPickerOpen))
            presetPickerOpen = !presetPickerOpen;
    }

    // ROLL and 1601: the shown voice's MIDI OUT - the board (ODDY), or MIDI hardware - and channel
    float routeW = 0.0f;
    if (section != Section::synth && params) {
        const float width = Theme::px(150.0f + 104.0f) + gap;   // what drawVoiceMidiOut takes
        if (drawVoiceMidiOut(*params, voice, ImVec2(pos.x + size.x - presetW - width, pos.y), size.y, gap) > 0.0f)
            routeW = width + gap;
    }

    // the full panel: its look instead of page tabs
    if (fullPanel) {
        const float lookW = Theme::px(110.0f);
        ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - presetW - gap - lookW, pos.y));
        if (widgets::button("look", darkLook() ? "LOOK: DARK" : "LOOK: LIGHT", ImVec2(lookW, size.y)) && prefs)
            prefs->set("oddy.look", darkLook() ? "light" : "dark");
        return;
    }

    if (section == Section::roll) {   // the zoom: steps across, octaves up
        const ImVec2 cell(Theme::px(150.0f), size.y);
        const int length = player.pattern(voice).length();
        int fewer = 0;   // 4, 8 .. below the roll's length, then all of it
        while ((stepsLeast << fewer) < length) ++fewer;
        int across = 0;
        while (across < fewer && (stepsLeast << across) < viewSteps) ++across;
        float x = pos.x + SynthPlayer::voiceCount * (voiceW + gap) + gap;
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
        if (widgets::choice("zoomx", "ZOOM  ->  STEPS ACROSS", across, fewer + 1, [&](int i) { return i == fewer ? std::string("ALL STEPS") : std::to_string(stepsLeast << i) + " STEPS"; }, cell))
            setZoom(across == fewer ? SynthPattern::maxSteps : stepsLeast << across, viewRows);
        x += cell.x + gap;
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
        int up = (viewRows - rowsLeast) / 6;
        if (widgets::choice("zoomy", "ZOOM  ->  OCTAVES", up, (rowsMost - rowsLeast) / 6 + 1, [](int i) { return std::to_string(1 + i / 2) + (i % 2 ? ".5 OCT" : " OCT"); }, cell))
            setZoom(viewSteps, rowsLeast + up * 6);
    }

    // this screen's page tabs fill what is left (none when it has one page)
    const int first = firstPage(), count = lastPage() - firstPage() + 1;
    if (count < 2)
        return;
    const float tabsX = pos.x + SynthPlayer::voiceCount * (voiceW + gap) + gap;
    const float tabsW = pos.x + size.x - tabsX - presetW - routeW - gap;
    const float tabW = (tabsW - static_cast<float>(count - 1) * gap) / static_cast<float>(count);
    for (int p = first; p < first + count; ++p) {
        ImGui::SetCursorScreenPos(ImVec2(tabsX + static_cast<float>(p - first) * (tabW + gap), pos.y));
        ImGui::PushID(100 + p);
        if (widgets::button("synthpage", pageNames[p], ImVec2(tabW, size.y), static_cast<int>(page) == p))
            page = static_cast<Page>(p);
        ImGui::PopID();
    }
}

int SynthView::visibleSteps() const { return std::clamp(viewSteps, 1, player.pattern(voice).length()); }

void SynthView::setZoom(int steps, int rows)
{
    viewSteps = std::clamp(steps, stepsLeast, SynthPattern::maxSteps);
    firstShown = firstShown / visibleSteps() * visibleSteps();
    const int before = viewRows;
    viewRows = std::clamp(rows, rowsLeast, rowsMost);
    topPitch = std::clamp(topPitch + (viewRows - before) / 2, SynthPattern::lowestPitch + viewRows - 1, SynthPattern::highestPitch);   // about its middle
}

void SynthView::drawFooter(ImVec2 pos, ImVec2 size)
{
    const float gap = Theme::px(4.0f);
    const float h = size.y;
    float x = pos.x;
    auto cell = [&](float w) {
        const ImVec2 at(x, pos.y);
        x += w + gap;
        ImGui::SetCursorScreenPos(at);
        return ImVec2(w, h);
    };

    SynthPattern& roll = player.pattern(voice);

    if (page == Page::roll) {
        char label[24];

        // Draw mode swaps the footer for its own controls: the ones for tapping notes
        // in do not apply to a drawn line, and there is not room for both.
        ImGui::PushID(1);
        if (widgets::button("f", drawMode ? "DRAW" : "TAP", cell(Theme::px(70.0f)), drawMode))
            drawMode = !drawMode;
        ImGui::PopID();

        if (drawMode) {
            ImGui::PushID(2);
            if (widgets::button("f", drawSnap ? "SNAP" : "FREE", cell(Theme::px(74.0f)), !drawSnap))
                drawSnap = !drawSnap;
            ImGui::PopID();

            ImGui::PushID(3);
            if (widgets::button("f", drawDuo ? "DUO" : "MONO", cell(Theme::px(74.0f)), drawDuo))
                drawDuo = !drawDuo;
            ImGui::PopID();

            std::snprintf(label, sizeof label, "VEL %d", newVelocity);
            ImGui::PushID(5);
            if (widgets::button("f", label, cell(Theme::px(76.0f))))
                newVelocity = newVelocity >= 127 ? 40 : std::min(127, newVelocity + 29);
            ImGui::PopID();
        } else {
            const int across = visibleSteps(), pages = (roll.length() + across - 1) / across;
            std::snprintf(label, sizeof label, "PAGE %d/%d", firstShown / across + 1, pages);
            ImGui::PushID(6);
            if (widgets::button("f", label, cell(Theme::px(88.0f)))) firstShown = (firstShown / across + 1) % pages * across;
            ImGui::PopID();

            std::snprintf(label, sizeof label, "LEN %d", roll.length());
            ImGui::PushID(7);
            if (widgets::button("f", label, cell(Theme::px(72.0f)))) {
                static constexpr int steps[] = {4, 8, 16, 32, 64};
                int next = steps[0];
                for (int s : steps) if (s > roll.length()) { next = s; break; }
                roll.setLength(next);
            }
            ImGui::PopID();

            std::snprintf(label, sizeof label, "DIV %s", roll.divisionLabel());
            ImGui::PushID(8);
            if (widgets::button("f", label, cell(Theme::px(80.0f))))
                roll.setDivision((roll.division() + 1) %
                                 static_cast<int>(SynthPattern::divisions.size()));
            ImGui::PopID();

            std::snprintf(label, sizeof label, "NOTE %d", newLength);
            ImGui::PushID(9);
            if (widgets::button("f", label, cell(Theme::px(80.0f)))) {
                static constexpr int lengths[] = {1, 2, 3, 4, 8, 16};
                const int count = static_cast<int>(std::size(lengths));
                int at = 0;
                for (int i = 0; i < count; ++i) if (lengths[i] == newLength) at = i;
                newLength = lengths[(at + 1) % count];
            }
            ImGui::PopID();

            std::snprintf(label, sizeof label, "VEL %d", newVelocity);
            ImGui::PushID(10);
            if (widgets::button("f", label, cell(Theme::px(72.0f))))
                newVelocity = newVelocity >= 127 ? 40 : std::min(127, newVelocity + 29);
            ImGui::PopID();
        }

        ImGui::PushID(11);
        if (widgets::button("f", player.muted(voice) ? "MUTED" : "MUTE",
                            cell(Theme::px(72.0f)), player.muted(voice)))
            player.setMuted(voice, !player.muted(voice));
        ImGui::PopID();

        ImGui::PushID(12);
        if (widgets::button("f", "OCT -", cell(Theme::px(60.0f))))
            topPitch = std::max(SynthPattern::lowestPitch + viewRows - 1, topPitch - 12);
        ImGui::PopID();
        ImGui::PushID(13);
        if (widgets::button("f", "OCT +", cell(Theme::px(60.0f))))
            topPitch = std::min(SynthPattern::highestPitch, topPitch + 12);
        ImGui::PopID();
    }
}

void SynthView::drawRoll(ImVec2 pos, ImVec2 size)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    SynthPattern& roll = player.pattern(voice);

    const float keyW = Theme::px(34.0f);
    const int rows = viewRows;
    const float rowH = size.y / static_cast<float>(rows);
    const float gridX = pos.x + keyW;
    const float gridW = pos.x + size.x - gridX;
    const int visibleSteps = this->visibleSteps();
    const float colW = gridW / static_cast<float>(visibleSteps);
    const int playing = player.currentStep(voice);
    const rec::Recorder& recorder = rec::Recorder::get();
    const std::string owner = "roll." + std::to_string(voice);
    const int cursor = recorder.cursor(owner);
    // recorded, it shows where: the step the next note goes on, or the one playing
    if (const int c = recorder.mode(owner) == rec::live ? playing : cursor; c >= 0 && (c < firstShown || c >= firstShown + visibleSteps)) firstShown = c / visibleSteps * visibleSteps;
    firstShown = std::clamp(firstShown, 0, roll.length() - visibleSteps);
    const int firstStep = firstShown;
    if (cursor >= firstStep && cursor < firstStep + visibleSteps)
        widgets::recordCursor(ImVec2(gridX + static_cast<float>(cursor - firstStep) * colW, pos.y), ImVec2(gridX + static_cast<float>(cursor - firstStep + 1) * colW, pos.y + size.y));

    // --- rows ---------------------------------------------------------------
    const bool livePlayed = live::playing(liveTarget());   // a MIDI controller's notes light the keys
    const std::bitset<128> down = livePlayed ? live::heldNotes() : std::bitset<128>();
    for (int n = SynthPattern::lowestPitch; n <= SynthPattern::highestPitch; ++n)   // one out of sight brings its row in
        if (down[static_cast<std::size_t>(n)] && !livePitches[static_cast<std::size_t>(n)]) {
            if (n > topPitch) topPitch = std::min(n + 2, SynthPattern::highestPitch);
            else if (n <= topPitch - rows) topPitch = std::max(n - 2, SynthPattern::lowestPitch) + rows - 1;
        }
    livePitches = down;
    topPitch = std::clamp(topPitch, SynthPattern::lowestPitch + rows - 1, SynthPattern::highestPitch);
    for (int r = 0; r < rows; ++r) {
        const int pitch = topPitch - r;
        if (pitch < SynthPattern::lowestPitch || pitch > SynthPattern::highestPitch) continue;
        const float y = pos.y + static_cast<float>(r) * rowH;

        // the keyboard down the left, so you can see where you are
        char name[8];
        noteName(pitch, name, sizeof name);
        const bool black = isBlackKey(pitch);
        // A keyboard reads the right way round only if the black keys are the
        // dark ones: ink is the foreground, so they take the heavier alpha.
        const bool liveHeld = livePlayed && live::held(pitch);
        draw->AddRectFilled(ImVec2(pos.x, y + 1.0f), ImVec2(pos.x + keyW - 2.0f, y + rowH - 1.0f),
                            liveHeld ? Theme::accent(1.0f) : Theme::ink(black ? Theme::enabledAlpha : Theme::idleAlpha),
                            Theme::px(2.0f));
        widgets::textCentered(ImVec2(pos.x, y), ImVec2(pos.x + keyW - 2.0f, y + rowH), name,
                              std::clamp(rowH * 0.5f, Theme::baseFontSize * 0.58f, Theme::baseFontSize * 0.85f),
                              black ? Theme::onEnabled() : Theme::ink(Theme::textAlpha));

        // and the row behind it, so octaves are easy to count across the grid
        draw->AddRectFilled(ImVec2(gridX, y + 1.0f), ImVec2(gridX + gridW, y + rowH - 1.0f),
                            Theme::ink(black ? Theme::idleAlpha : Theme::idleAlpha * 0.35f));
    }

    // --- step lines and the playhead ----------------------------------------
    for (int s = 0; s <= visibleSteps; ++s) {
        const float x = gridX + static_cast<float>(s) * colW;
        const bool beat = (firstStep + s) % 4 == 0;
        if (colW < Theme::px(6.0f) && !beat) continue;      // too dense to draw them all
        draw->AddLine(ImVec2(x, pos.y), ImVec2(x, pos.y + static_cast<float>(rows) * rowH),
                      Theme::ink(beat ? Theme::outlineAlpha : Theme::idleAlpha), 1.0f);
    }
    if (playing >= firstStep && playing < firstStep + visibleSteps) {
        const float x = gridX + static_cast<float>(playing - firstStep) * colW;
        draw->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + colW, pos.y + static_cast<float>(rows) * rowH),
                            Theme::accent(0.18f));
    }

    // --- notes --------------------------------------------------------------
    for (std::size_t i = 0; i < roll.notes().size(); ++i) {
        const SynthPattern::Note& n = roll.notes()[i];
        const int from = std::max<int>(n.start, firstStep);
        const int to = std::min<int>(n.end(), firstStep + visibleSteps);
        if (to <= from) continue;
        const float alpha = 0.35f + 0.65f * static_cast<float>(n.velocity) / 127.0f;

        if (!n.glides()) {
            const int row = topPitch - n.pitch;
            if (row < 0 || row >= rows) continue;
            const float x0 = gridX + static_cast<float>(from - firstStep) * colW;
            const float x1 = gridX + static_cast<float>(to - firstStep) * colW;
            const float y = pos.y + static_cast<float>(row) * rowH;
            const ImVec2 a0(x0 + 1.0f, y + Theme::px(2.0f));
            const ImVec2 b0(x1 - 1.0f, y + rowH - Theme::px(2.0f));
            if (player.poly(voice) || roll.audibleAt(static_cast<int>(i), n.start))
                draw->AddRectFilled(a0, b0, Theme::accent(alpha), Theme::px(3.0f));
            else
                // the duophonic rule leaves this one out, so do not pretend it plays
                draw->AddRect(a0, b0, Theme::accent(0.5f), Theme::px(3.0f), Theme::px(1.5f));
            continue;
        }

        // A drawn note is one note whose pitch moves, so it is drawn as the line it was
        // drawn as: a block per step at that step's pitch.
        for (int s = from; s < to; ++s) {
            const float semitone = n.pitchAt(s);
            const float row = static_cast<float>(topPitch) - semitone;
            if (row < -1.0f || row >= static_cast<float>(rows)) continue;
            const float x0 = gridX + static_cast<float>(s - firstStep) * colW;
            const float y = pos.y + row * rowH;
            draw->AddRectFilled(ImVec2(x0, y + Theme::px(2.0f)),
                                ImVec2(x0 + colW, y + rowH - Theme::px(2.0f)),
                                Theme::accent(alpha), Theme::px(2.0f));
        }
    }

    // the line being drawn right now, so it can be seen as it goes down
    if (drawing)
        for (std::size_t s = 0; s < drawPitch.size(); ++s) {
            const int step = drawFirst + static_cast<int>(s);
            if (step < firstStep || step >= firstStep + visibleSteps) continue;
            const float row = static_cast<float>(topPitch) - drawPitch[s];
            if (row < -1.0f || row >= static_cast<float>(rows)) continue;
            const float x0 = gridX + static_cast<float>(step - firstStep) * colW;
            const float y = pos.y + row * rowH;
            draw->AddRectFilled(ImVec2(x0, y + Theme::px(2.0f)),
                                ImVec2(x0 + colW, y + rowH - Theme::px(2.0f)),
                                Theme::accent(0.55f), Theme::px(2.0f));
        }

    // --- input --------------------------------------------------------------
    // One hit area for the whole grid, and the cell worked out from where the finger
    // landed: fewer items than a button per cell, and it is what lets a drag be
    // followed across the roll.
    ImGui::SetCursorScreenPos(ImVec2(gridX, pos.y));
    const ImVec2 gridSize(gridW, static_cast<float>(rows) * rowH);
    if (drawMode) {
        ImGui::InvisibleButton("rolldraw", gridSize);
        const bool active = ImGui::IsItemActive();
        const ImVec2 m = ImGui::GetIO().MousePos;
        const float semitone = static_cast<float>(topPitch) - (m.y - pos.y) / rowH + 0.5f;
        const int step = firstStep + static_cast<int>((m.x - gridX) / colW);

        if (active && !drawing && step >= 0 && step < roll.length()) {
            drawing = true;
            drawFirst = step;
            drawPitch.clear();
        }
        if (active && drawing) {
            const int at = step - drawFirst;
            if (at >= 0 && at < SynthPattern::maxSteps) {
                const float snapped = drawSnap ? std::round(semitone) : semitone;
                const float clamped = std::clamp(snapped,
                                                 static_cast<float>(SynthPattern::lowestPitch),
                                                 static_cast<float>(SynthPattern::highestPitch));
                // Fill in steps the finger skipped, so a quick gesture leaves a
                // continuous line rather than a dotted one.
                while (static_cast<int>(drawPitch.size()) <= at) drawPitch.push_back(clamped);
                drawPitch[static_cast<std::size_t>(at)] = clamped;
            }
        }
        if (!active && drawing) {
            drawing = false;
            if (!drawPitch.empty())
                roll.addGlide(drawFirst, drawPitch, newVelocity, !drawDuo);
            drawPitch.clear();
        }
    } else {
        const widgets::detail::Touch touch = widgets::detail::touchItem("roll", gridSize);
        if (ImGui::IsItemActive() && !widgets::isTap()) {   // a drag moves the roll under the finger
            const ImVec2 by = ImGui::GetIO().MouseDelta;
            panned.x -= by.x / colW;
            panned.y += by.y / rowH;
            const int steps = static_cast<int>(panned.x), up = static_cast<int>(panned.y);
            panned.x -= static_cast<float>(steps);
            panned.y -= static_cast<float>(up);
            firstShown = std::clamp(firstShown + steps, 0, roll.length() - visibleSteps);
            topPitch = std::clamp(topPitch + up, SynthPattern::lowestPitch + rows - 1, SynthPattern::highestPitch);
        } else if (!ImGui::IsItemActive()) {
            panned = ImVec2(0.0f, 0.0f);
        }
        if (touch.tapped) {
            const ImVec2 m = ImGui::GetIO().MousePos;
            const int col = static_cast<int>((m.x - gridX) / colW);
            const int row = static_cast<int>((m.y - pos.y) / rowH);
            const int step = firstStep + col;
            const int pitch = topPitch - row;
            if (col >= 0 && col < visibleSteps && row >= 0 && row < rows &&
                step < roll.length() && pitch >= SynthPattern::lowestPitch &&
                pitch <= SynthPattern::highestPitch) {
                const int at = roll.findAt(step, pitch);
                if (at >= 0)
                    roll.removeAt(at);
                else
                    roll.add(step, pitch, newLength, newVelocity);
            }
        }
    }

}

void SynthView::draw(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(6.0f);
    const float headerH = Theme::px(30.0f);
    // Only the roll has a footer, for its own controls. A panel page uses the whole
    // height instead: its sliders want every pixel, and what the footer used to say
    // about the board is in the transport bar now, where it shows on every screen.
    const bool hasFooter = page == Page::roll;
    const float recordH = hasFooter ? widgets::recordStripHeight() : 0.0f;
    const float footerH = hasFooter ? Theme::px(28.0f) + pad + recordH : 0.0f;
    const float footerGap = hasFooter ? pad : 0.0f;

    const ImVec2 inner(size.x - pad * 2.0f, size.y - pad * 2.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);
    // the board's pages as one panel, as the hardware has them, when the screen is wide enough
    // for all sixty columns at a slider's width; a smaller screen keeps the tabs
    fullPanel = section == Section::synth && inner.x >= Theme::px(1200.0f);

    drawHeader(at, ImVec2(inner.x, headerH));

    const ImVec2 bodyPos(at.x, at.y + headerH + pad);
    const ImVec2 bodySize(inner.x, inner.y - headerH - pad - footerH - footerGap);
    if (bodySize.y > 0.0f) {
        if (page == Page::roll)
            drawRoll(bodyPos, bodySize);
        else if (page == Page::seq || page == Page::route)
            ;   // the 1601's pages: drawn by Arp1601View, no longer here
        else if (fullPanel)
            drawFullPanel(bodyPos, bodySize);
        else
            drawPanel(bodyPos, bodySize);
    }

    if (hasFooter) {
        drawFooter(ImVec2(at.x, at.y + inner.y - footerH), ImVec2(inner.x, Theme::px(28.0f)));
        const TransportLine::Snapshot line = transport.snapshot();
        rec::RollTarget target(player.pattern(voice), [&] { return line.running ? line.tickAt(transport.now()) : -1.0; },
                               60.0 / std::max(1.0, line.bpm) / TransportLine::ppqn, !player.poly(voice));
        widgets::recordStrip("roll." + std::to_string(voice), target, ImVec2(at.x, at.y + inner.y - recordH), ImVec2(inner.x, recordH));
    }

    if (presetPickerOpen)
        drawPresetPicker(pos, size);
}

void SynthView::drawPresetPicker(ImVec2 pos, ImVec2 size)
{
    char title[48];
    std::snprintf(title, sizeof title, "PRESET  ->  VOICE %d", voice + 1);
    const ImVec4 in = widgets::beginOverlay("synthpreset", pos, size, title, presetPickerOpen);

    // A scrolling list with a wide scrollbar, as the settings device list: the
    // panel is shorter than the presets are tall, and on the touch panel the bar
    // is far easier to drag than flicking rows that are themselves buttons.
    const float scrollbar = Theme::px(28.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, scrollbar);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, Theme::px(6.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, Theme::ink(Theme::idleAlpha * 0.6f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, Theme::ink(Theme::outlineAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, Theme::ink(Theme::touchedAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, Theme::ink(Theme::enabledAlpha));

    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    ImGui::BeginChild("presetlist", ImVec2(in.z - in.x, in.w - in.y), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();   // scroll-adjusted

    const float gap = Theme::px(6.0f);
    const float rowH = Theme::px(44.0f);
    const float nameW = Theme::px(112.0f);
    const float width = in.z - in.x - scrollbar;
    float y = origin.y;
    for (std::size_t i = 0; i < synthPresetCount(); ++i) {
        const SynthPreset& preset = synthPresets()[i];
        ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
        ImGui::PushID(static_cast<int>(i));
        if (widgets::button("preset", preset.name, ImVec2(nameW, rowH))) {
            applySynthPreset(patches, voice, i);
            patches.pushAll(link);
            presetPickerOpen = false;
        }
        ImGui::PopID();
        // the blurb says what the preset is for, which is the point of having them
        widgets::textLeft(ImVec2(origin.x + nameW + gap, y), ImVec2(origin.x + width, y + rowH),
                          preset.blurb, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
        y += rowH + gap;
    }
    // reserve the scrolled height so the list can actually scroll
    ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
    ImGui::Dummy(ImVec2(width, gap));
    ImGui::EndChild();

    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    ImGui::EndChild();  // overlay
}

View::LiveTarget SynthView::liveTarget() const
{
    LiveTarget t;
    t.kind = LiveTarget::instrument;
    t.target = Seq1601::oddy1 + voice;
    return t;
}
