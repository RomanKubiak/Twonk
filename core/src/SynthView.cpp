#include "SynthView.hpp"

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

constexpr int stepsPerPage = 16;      ///< Steps the roll shows at once, as elsewhere in the app.
constexpr int pitchRowsMax = 48;      ///< Never draw more rows than this, however tall the screen.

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
constexpr Column lfoCols[] = {
    {"RATE",  Param::lfoRate, false, Param::lfoWave,  "WAVE", widgets::CapColour::salmon},
    {nullptr, none,           false, Param::lfoSync,  "SYNC", widgets::CapColour::salmon},
    {nullptr, none,           false, Param::lfoDiv,   "DIV", widgets::CapColour::salmon},
    {"RATE MOD", fmDepth(6),  true,  fmSrc(6),        "SRC", widgets::CapColour::salmon},
};
constexpr Column shCols[] = {
    {"OUTPUT LAG", Param::shLag, false, none, nullptr, widgets::CapColour::yellow},
    {nullptr, none, false, Param::shSrc, "SOURCE", widgets::CapColour::yellow},
    {nullptr, none, false, Param::shClk, "CLOCK", widgets::CapColour::yellow},
    {nullptr, none, false, Param::shDiv, "DIV", widgets::CapColour::yellow},
};
constexpr Column retrigCols[] = {
    {nullptr, none, false, Param::retrigMode, "MODE", widgets::CapColour::yellow},
    {nullptr, none, false, Param::retrigDiv,  "DIV", widgets::CapColour::yellow},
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
                     SynthPatches& patchesIn, Seq1601& seqIn, Section sectionIn)
    : section(sectionIn)
    , transport(transportIn)
    , link(linkIn)
    , player(playerIn)
    , patches(patchesIn)
    , seq(seqIn)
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
        const ParamInfo* info = odyssey::paramInfo(col.slider);
        char text[24];
        valueText(col.slider, text, sizeof text);

        const float sliderH = size.y - capH - swH - gap;
        if (sliderH > Theme::px(20.0f) && info != nullptr) {
            float v = static_cast<float>(patches.raw(voice, col.slider)) / 65535.0f;
            ImGui::PushID(static_cast<int>(col.slider));
            ImGui::SetCursorScreenPos(ImVec2(pos.x, y));
            if (widgets::panelSlider("s", ImVec2(size.x, sliderH), &v, col.cap, col.bipolar, text)) {
                const auto next = static_cast<std::uint16_t>(std::clamp(v, 0.0f, 1.0f) * 65535.0f);
                patches.set(voice, col.slider, next);
                link.setParam(voice, col.slider, next);
            }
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

void SynthView::drawSeqRow(int rowIndex, ImVec2 pos, ImVec2 size)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float titleH = Theme::px(19.0f);
    const float gateH = Theme::px(21.0f);
    // A clear gap under the slider. Without it a press aimed at the top gate landed on
    // the slider's bottom edge instead, which is its zero, and the cap shot to the floor.
    const float gateGap = Theme::px(8.0f);
    const float gutter = Theme::px(13.0f);

    char title[32];
    std::snprintf(title, sizeof title, "ROW %c", rowIndex == 0 ? 'A' : 'B');
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                        Theme::ink(Theme::idleAlpha * 0.5f), Theme::px(4.0f));
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + titleH),
                        Theme::accent(Theme::enabledAlpha), Theme::px(4.0f));
    widgets::textCentered(ImVec2(pos.x, pos.y), ImVec2(pos.x + size.x, pos.y + titleH), title,
                          Theme::baseFontSize * 0.66f, Theme::onEnabled());

    const float colW = (size.x - gutter) / static_cast<float>(Seq1601::stages);
    const float innerY = pos.y + titleH + Theme::px(3.0f);
    const float sliderH = size.y - titleH - Theme::px(6.0f) - gateGap -
                          gateH * Seq1601::gateBuses;
    Seq1601::Row& row = seq.row(rowIndex);
    const bool single = seq.mode() == Seq1601::Mode::single;

    for (int s = 0; s < Seq1601::rowStages; ++s) {
        const float x = pos.x + gutter + static_cast<float>(s) * colW;
        // In 16/1 the run is A then B, so row B's stages are the upper eight.
        const int flat = rowIndex * Seq1601::rowStages + s;
        const bool past = single ? flat >= seq.length() : s >= seq.length();
        const bool playing = seq.stagePlaying(rowIndex, s);
        float y = innerY;

        // the stage the clock is on, behind its whole column
        if (playing)
            draw->AddRectFilled(ImVec2(x, y), ImVec2(x + colW, pos.y + size.y - Theme::px(2.0f)),
                                Theme::accent(0.13f), Theme::px(3.0f));
        else if (past)
            draw->AddRectFilled(ImVec2(x, y), ImVec2(x + colW, pos.y + size.y - Theme::px(2.0f)),
                                Theme::ink(Theme::idleAlpha * 0.7f), Theme::px(3.0f));

        char text[16];
        if (row.dest == Seq1601::Dest::pitch) {
            static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            const int note = seq.noteFor(rowIndex, s);
            std::snprintf(text, sizeof text, "%s%d", names[note % 12], note / 12 - 1);
        } else {
            std::snprintf(text, sizeof text, "%.2f", row.cv[static_cast<std::size_t>(s)]);
        }
        ImGui::PushID(rowIndex * 64 + s);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        float v = row.cv[static_cast<std::size_t>(s)];
        if (widgets::panelSlider("cv", ImVec2(colW, sliderH), &v,
                                 rowIndex == 0 ? widgets::CapColour::blue : widgets::CapColour::teal,
                                 false, text))
            row.cv[static_cast<std::size_t>(s)] = v;
        ImGui::PopID();
        y += sliderH + gateGap;

        // The three gate buses belong to the stage, not the row, so they show under
        // both - the same gates, next to whichever row you are working on.
        for (int b = 0; b < Seq1601::gateBuses; ++b) {
            const ImVec2 ga(x + Theme::px(3.0f), y + Theme::px(1.5f));
            const ImVec2 gc(x + colW - Theme::px(3.0f), y + gateH - Theme::px(1.5f));
            ImGui::PushID(rowIndex * 256 + 64 + s * 4 + b);
            ImGui::SetCursorScreenPos(ga);
            const widgets::detail::Touch touch =
                widgets::detail::touchItem("g", ImVec2(gc.x - ga.x, gc.y - ga.y));
            if (touch.tapped) seq.setGate(b, flat, !seq.gate(b, flat));
            ImGui::PopID();
            const bool on = seq.gate(b, flat);
            const bool gating = b == seq.noteGateBus() && seq.playsNotes();
            draw->AddRectFilled(ga, gc,
                                on ? Theme::accent(gating ? Theme::enabledAlpha : Theme::enabledAlpha * 0.5f)
                                   : Theme::ink(touch.held ? Theme::touchedAlpha : Theme::groupAlpha),
                                Theme::px(2.0f));
            if (s == 0) {
                const char* busName = b == 0 ? "1" : (b == 1 ? "2" : "3");
                widgets::textCentered(ImVec2(pos.x, ga.y), ImVec2(pos.x + gutter, gc.y), busName,
                                      Theme::baseFontSize * 0.58f, Theme::ink(Theme::textAlpha));
            }
            y += gateH;
        }
    }
}

void SynthView::drawSeq(ImVec2 pos, ImVec2 size)
{
    // The two rows sit side by side so every slider is as long as one on the panel,
    // rather than stacked and half the height each.
    const float gap = Theme::px(5.0f);
    const float w = (size.x - gap) * 0.5f;
    drawSeqRow(0, pos, ImVec2(w, size.y));
    drawSeqRow(1, ImVec2(pos.x + w + gap, pos.y), ImVec2(w, size.y));
}

void SynthView::drawSeqRoute(ImVec2 pos, ImVec2 size)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float gap = Theme::px(5.0f);
    const float titleH = Theme::px(19.0f);
    const float pad = Theme::px(7.0f);
    const float ctlH = Theme::px(28.0f);
    const float rowGap = Theme::px(5.0f);
    const float nameW = Theme::px(58.0f);
    const float arrowW = Theme::px(15.0f);
    const float font = Theme::baseFontSize * 0.66f;

    // Three sections rather than two: the panel groups what a voltage is patched to,
    // how the run behaves and who is playing, and nine controls in one column ran off
    // the bottom of the screen.
    const int moduleCount = 3;
    const float w = (size.x - gap * static_cast<float>(moduleCount - 1)) /
                    static_cast<float>(moduleCount);
    const float ctlW = w - pad * 2.0f - nameW - arrowW - Theme::px(4.0f);

    auto module = [&](int index, const char* name) {
        const float x = pos.x + static_cast<float>(index) * (w + gap);
        draw->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + w, pos.y + size.y),
                            Theme::ink(Theme::idleAlpha * 0.5f), Theme::px(4.0f));
        draw->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + w, pos.y + titleH),
                            Theme::accent(Theme::enabledAlpha), Theme::px(4.0f));
        widgets::textCentered(ImVec2(x, pos.y), ImVec2(x + w, pos.y + titleH), name,
                              Theme::baseFontSize * 0.64f, Theme::onEnabled());
        return x;
    };

    // Every row reads left to right as the signal does: what it comes from, an arrow,
    // then the control that says where it goes.
    auto rowLabel = [&](float x, float y, const char* name, bool strong) {
        widgets::textLeft(ImVec2(x + pad, y), ImVec2(x + pad + nameW, y + ctlH), name, font,
                          Theme::ink(strong ? Theme::textAlpha : Theme::labelAlpha));
        const float ax = x + pad + nameW;
        const float cy = y + ctlH * 0.5f;
        draw->AddLine(ImVec2(ax, cy), ImVec2(ax + arrowW - Theme::px(5.0f), cy),
                      Theme::ink(Theme::outlineAlpha), Theme::px(1.5f));
        const ImVec2 tip(ax + arrowW - Theme::px(1.0f), cy);
        const ImVec2 tri[3] = {tip,
                               ImVec2(tip.x - Theme::px(5.0f), cy - Theme::px(3.5f)),
                               ImVec2(tip.x - Theme::px(5.0f), cy + Theme::px(3.5f))};
        draw->AddConvexPolyFilled(tri, 3, Theme::ink(Theme::outlineAlpha));
        return x + pad + nameW + arrowW + Theme::px(4.0f);
    };

    char buf[48];

    // --- what the two rows are patched to -----------------------------------
    const float mx0 = module(0, "OUTPUTS");
    float cy = pos.y + titleH + pad;
    for (int r = 0; r < Seq1601::rows; ++r) {
        Seq1601::Row& row = seq.row(r);
        const char rowName = r == 0 ? 'A' : 'B';

        std::snprintf(buf, sizeof buf, "ROW %c", rowName);
        const float cx = rowLabel(mx0, cy, buf, row.dest != Seq1601::Dest::off);
        ImGui::PushID(900 + r);
        ImGui::SetCursorScreenPos(ImVec2(cx, cy));
        char title[40];
        std::snprintf(title, sizeof title, "ROW %c  ->  DESTINATION", rowName);
        int dest = Seq1601::destinationOf(row);
        if (widgets::choice("dest", title, dest, Seq1601::destinationCount(),
                            [](int i) { return Seq1601::destinationName(i); }, ImVec2(ctlW, ctlH)))
            Seq1601::setDestination(row, dest);
        ImGui::PopID();
        cy += ctlH + rowGap;

        // depth in twentieths, the step the buttons always moved it by
        const float dx = rowLabel(mx0, cy, "DEPTH", row.dest == Seq1601::Dest::param);
        ImGui::PushID(920 + r);
        ImGui::SetCursorScreenPos(ImVec2(dx, cy));
        std::snprintf(title, sizeof title, "ROW %c  ->  DEPTH", rowName);
        int depth = static_cast<int>(std::lround(row.amount * 20.0f));
        if (widgets::choice("amt", title, depth, 21, [](int i) {
                char text[16];
                std::snprintf(text, sizeof text, "%.2f", static_cast<double>(i) / 20.0);
                return std::string(text);
            }, ImVec2(ctlW, ctlH)))
            row.amount = static_cast<float>(depth) / 20.0f;
        ImGui::PopID();
        cy += ctlH + rowGap * 2.0f;
    }

    // --- how the run behaves -------------------------------------------------
    const float mx1 = module(1, "SEQUENCE");
    cy = pos.y + titleH + pad;

    const bool single = seq.mode() == Seq1601::Mode::single;
    float cx = rowLabel(mx1, cy, "LAYOUT", true);
    ImGui::SetCursorScreenPos(ImVec2(cx, cy));
    if (widgets::button("mode", single ? "16 / 1" : "8 / 2", ImVec2(ctlW, ctlH), single))
        seq.setMode(single ? Seq1601::Mode::split : Seq1601::Mode::single);
    cy += ctlH + rowGap;

    const bool rnd = seq.order() == Seq1601::Order::random;
    cx = rowLabel(mx1, cy, "ORDER", true);
    ImGui::SetCursorScreenPos(ImVec2(cx, cy));
    if (widgets::button("order", rnd ? "RANDOM" : "SEQUENTIAL", ImVec2(ctlW, ctlH), rnd))
        seq.setOrder(rnd ? Seq1601::Order::sequential : Seq1601::Order::random);
    cy += ctlH + rowGap;

    // What the third bus does besides gating: pass a stage over, or send the run back
    // to the first - which is how the sequence changes its own length.
    const char* b3 = seq.bus3() == Seq1601::Bus3::skip ? "SKIP"
                   : (seq.bus3() == Seq1601::Bus3::reset ? "RESET" : "OFF");
    cx = rowLabel(mx1, cy, "BUS 3", seq.bus3() != Seq1601::Bus3::off);
    ImGui::SetCursorScreenPos(ImVec2(cx, cy));
    if (widgets::button("bus3", b3, ImVec2(ctlW, ctlH), seq.bus3() != Seq1601::Bus3::off))
        seq.setBus3(seq.bus3() == Seq1601::Bus3::off  ? Seq1601::Bus3::skip
                  : seq.bus3() == Seq1601::Bus3::skip ? Seq1601::Bus3::reset
                                                      : Seq1601::Bus3::off);
    cy += ctlH + rowGap;

    cx = rowLabel(mx1, cy, "STAGES", true);
    ImGui::SetCursorScreenPos(ImVec2(cx, cy));
    int length = seq.length() - 1;
    const int most = seq.maxLength();
    if (widgets::choice("len", "STAGES", length, most, [most](int i) {
            char text[32];
            std::snprintf(text, sizeof text, "%d of %d", i + 1, most);
            return std::string(text);
        }, ImVec2(ctlW, ctlH)))
        seq.setLength(length + 1);
    cy += ctlH + rowGap;

    cx = rowLabel(mx1, cy, "CLOCK", true);
    ImGui::SetCursorScreenPos(ImVec2(cx, cy));
    int division = seq.division();
    if (widgets::choice("div", "CLOCK", division, static_cast<int>(SynthPattern::divisions.size()),
                        [](int i) { return std::string(SynthPattern::divisions[static_cast<std::size_t>(i)].label); },
                        ImVec2(ctlW, ctlH)))
        seq.setDivision(division);

    // --- who is playing -------------------------------------------------------
    const float mx2 = module(2, "NOTES");
    cy = pos.y + titleH + pad;

    cx = rowLabel(mx2, cy, "PLAYED BY", true);
    ImGui::SetCursorScreenPos(ImVec2(cx, cy));
    if (widgets::button("notes", seq.playsNotes() ? "SEQUENCER" : "PIANO ROLL",
                        ImVec2(ctlW, ctlH), seq.playsNotes()))
        seq.setPlaysNotes(!seq.playsNotes());
    cy += ctlH + rowGap;

    std::snprintf(buf, sizeof buf, "BUS %c", static_cast<char>('1' + seq.noteGateBus()));
    cx = rowLabel(mx2, cy, "GATED BY", seq.playsNotes());
    ImGui::SetCursorScreenPos(ImVec2(cx, cy));
    if (widgets::button("gatebus", buf, ImVec2(ctlW, ctlH)))
        seq.setNoteGateBus((seq.noteGateBus() + 1) % Seq1601::gateBuses);
    cy += ctlH + rowGap;

    cx = rowLabel(mx2, cy, "VOICE", true);
    ImGui::SetCursorScreenPos(ImVec2(cx, cy));
    int seqVoice = seq.voice();
    if (widgets::choice("seqvoice", "SEQUENCER  ->  VOICE", seqVoice, SynthPatches::voiceCount,
                        [](int i) { return "V" + std::to_string(i + 1); }, ImVec2(ctlW, ctlH)))
        seq.setVoice(seqVoice);
    cy += ctlH + rowGap;

    std::snprintf(buf, sizeof buf, "%+d", seq.transposeSemitones());
    cx = rowLabel(mx2, cy, "TRANSPOSE", seq.playsNotes());
    widgets::textLeft(ImVec2(cx + Theme::px(6.0f), cy), ImVec2(mx2 + w - pad, cy + ctlH), buf,
                      Theme::baseFontSize * 0.74f,
                      seq.playsNotes() ? Theme::ink(Theme::textAlpha) : Theme::ink(Theme::labelAlpha));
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
        for (int c = 0; c < mod.count; ++c)
            drawColumn(&mod.columns[c], ImVec2(x + static_cast<float>(c) * colW, innerY),
                       ImVec2(colW, innerH), swH);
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
            for (int c = 0; c < mod.count; ++c)
                drawColumn(&mod.columns[c], ImVec2(x + static_cast<float>(c) * colW, y + titleH + Theme::px(6.0f)),
                           ImVec2(colW, rowH - titleH - Theme::px(6.0f)), swH);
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
        if (widgets::button("page", pageNames[p], ImVec2(tabW, size.y), static_cast<int>(page) == p))
            page = static_cast<Page>(p);
        ImGui::PopID();
    }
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

            ImGui::PushID(4);
            if (widgets::button("f", spanAll ? "ALL" : "PAGE", cell(Theme::px(74.0f)), spanAll))
                spanAll = !spanAll;
            ImGui::PopID();

            std::snprintf(label, sizeof label, "VEL %d", newVelocity);
            ImGui::PushID(5);
            if (widgets::button("f", label, cell(Theme::px(76.0f))))
                newVelocity = newVelocity >= 127 ? 40 : std::min(127, newVelocity + 29);
            ImGui::PopID();
        } else {
            const int pages = (roll.length() + stepsPerPage - 1) / stepsPerPage;
            std::snprintf(label, sizeof label, "PAGE %d/%d", stepPage + 1,
                          std::min(99, std::max(1, pages)));
            ImGui::PushID(6);
            if (widgets::button("f", label, cell(Theme::px(88.0f))))
                stepPage = (stepPage + 1) % std::max(1, pages);
            ImGui::PopID();

            std::snprintf(label, sizeof label, "LEN %d", roll.length());
            ImGui::PushID(7);
            if (widgets::button("f", label, cell(Theme::px(72.0f)))) {
                static constexpr int steps[] = {4, 8, 16, 32, 64};
                int next = steps[0];
                for (int s : steps) if (s > roll.length()) { next = s; break; }
                roll.setLength(next);
                stepPage = std::min(stepPage, (roll.length() - 1) / stepsPerPage);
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
        if (widgets::button("f", player.muted(voice) ? "MUTED" : "PLAY",
                            cell(Theme::px(72.0f)), player.muted(voice)))
            player.setMuted(voice, !player.muted(voice));
        ImGui::PopID();

        ImGui::PushID(12);
        if (widgets::button("f", "OCT -", cell(Theme::px(60.0f))))
            topPitch = std::max(SynthPattern::lowestPitch + 12, topPitch - 12);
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
    const float rowH = Theme::px(18.0f);
    const int rows = std::min(pitchRowsMax, std::max(1, static_cast<int>(size.y / rowH)));
    const float gridX = pos.x + keyW;
    const float gridW = pos.x + size.x - gridX;
    // Either one page, or the whole roll at once: a line meant to run across all four
    // patterns has to be drawable in a single gesture, and that cannot be done a page
    // at a time.
    const int visibleSteps = spanAll ? roll.length() : stepsPerPage;
    const int firstStep = spanAll ? 0 : stepPage * stepsPerPage;
    const float colW = gridW / static_cast<float>(std::max(1, visibleSteps));
    const int playing = player.currentStep(voice);

    // --- rows ---------------------------------------------------------------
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
        draw->AddRectFilled(ImVec2(pos.x, y + 1.0f), ImVec2(pos.x + keyW - 2.0f, y + rowH - 1.0f),
                            Theme::ink(black ? Theme::enabledAlpha : Theme::idleAlpha),
                            Theme::px(2.0f));
        widgets::textCentered(ImVec2(pos.x, y), ImVec2(pos.x + keyW - 2.0f, y + rowH), name,
                              Theme::baseFontSize * 0.58f,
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
            if (roll.audibleAt(static_cast<int>(i), n.start))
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
    const float footerH = hasFooter ? Theme::px(28.0f) : 0.0f;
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
        else if (page == Page::seq)
            drawSeq(bodyPos, bodySize);
        else if (page == Page::route)
            drawSeqRoute(bodyPos, bodySize);
        else if (fullPanel)
            drawFullPanel(bodyPos, bodySize);
        else
            drawPanel(bodyPos, bodySize);
    }

    if (hasFooter)
        drawFooter(ImVec2(at.x, at.y + inner.y - footerH), ImVec2(inner.x, footerH));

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
