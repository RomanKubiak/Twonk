#include "SynthView.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using odyssey::Param;
using odyssey::ParamInfo;
using odyssey::ParamKind;

namespace {

constexpr int stepsPerPage = 16;      ///< Steps the roll shows at once, as elsewhere in the app.
constexpr int pitchRowsMax = 48;      ///< Never draw more rows than this, however tall the screen.

constexpr const char* pageNames[] = {"ROLL", "VCO", "LFO", "VCF", "MIX", "ENV", "FX"};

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
    {"CUTOFF", Param::cutoff,   false, none,     nullptr, widgets::CapColour::grey},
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
        case 1: return {vcoModules, static_cast<int>(std::size(vcoModules))};
        case 2: return {lfoModules, static_cast<int>(std::size(lfoModules))};
        case 3: return {vcfModules, static_cast<int>(std::size(vcfModules))};
        case 4: return {mixModules, static_cast<int>(std::size(mixModules))};
        case 5: return {envModules, static_cast<int>(std::size(envModules))};
        case 6: return {fxModules, static_cast<int>(std::size(fxModules))};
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
                     SynthPatches& patchesIn)
    : transport(transportIn)
    , link(linkIn)
    , player(playerIn)
    , patches(patchesIn)
{
}

void SynthView::setPage(int index)
{
    page = static_cast<Page>(std::clamp(index, 0, pageCount - 1));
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
        widgets::textCentered(ImVec2(pos.x, y), ImVec2(pos.x + size.x, y + capH), text,
                              Theme::baseFontSize * 0.56f, Theme::ink(Theme::labelAlpha));
        y += capH;

        const float sliderH = size.y - capH - capH - swH - gap * 2.0f;
        if (sliderH > Theme::px(20.0f) && info != nullptr) {
            float v = static_cast<float>(patches.raw(voice, col.slider)) / 65535.0f;
            ImGui::PushID(static_cast<int>(col.slider));
            ImGui::SetCursorScreenPos(ImVec2(pos.x, y));
            if (widgets::panelSlider("s", ImVec2(size.x, sliderH), &v, col.cap, col.bipolar)) {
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
    const float swH = anySwitch ? Theme::px(56.0f) : 0.0f;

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

    // page tabs fill what is left
    const float tabsX = pos.x + SynthPlayer::voiceCount * (voiceW + gap) + gap;
    const float tabsW = pos.x + size.x - tabsX;
    const float tabW = (tabsW - static_cast<float>(pageCount - 1) * gap) / static_cast<float>(pageCount);
    for (int p = 0; p < pageCount; ++p) {
        ImGui::SetCursorScreenPos(ImVec2(tabsX + static_cast<float>(p) * (tabW + gap), pos.y));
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
        const int pages = (roll.length() + stepsPerPage - 1) / stepsPerPage;
        char label[24];

        std::snprintf(label, sizeof label, "PAGE %d/%d", stepPage + 1, std::min(99, std::max(1, pages)));
        ImGui::PushID(1);
        if (widgets::button("f", label, cell(Theme::px(92.0f)))) stepPage = (stepPage + 1) % std::max(1, pages);
        ImGui::PopID();

        std::snprintf(label, sizeof label, "LEN %d", roll.length());
        ImGui::PushID(2);
        if (widgets::button("f", label, cell(Theme::px(76.0f)))) {
            static constexpr int steps[] = {4, 8, 16, 32, 64};
            int next = steps[0];
            for (int s : steps) if (s > roll.length()) { next = s; break; }
            roll.setLength(next);
            stepPage = std::min(stepPage, (roll.length() - 1) / stepsPerPage);
        }
        ImGui::PopID();

        std::snprintf(label, sizeof label, "DIV %s", roll.divisionLabel());
        ImGui::PushID(3);
        if (widgets::button("f", label, cell(Theme::px(84.0f))))
            roll.setDivision((roll.division() + 1) % static_cast<int>(SynthPattern::divisions.size()));
        ImGui::PopID();

        std::snprintf(label, sizeof label, "NOTE %d", newLength);
        ImGui::PushID(4);
        if (widgets::button("f", label, cell(Theme::px(84.0f)))) {
            static constexpr int lengths[] = {1, 2, 3, 4, 8, 16};
            const int count = static_cast<int>(std::size(lengths));
            int at = 0;
            for (int i = 0; i < count; ++i) if (lengths[i] == newLength) at = i;
            newLength = lengths[(at + 1) % count];
        }
        ImGui::PopID();

        std::snprintf(label, sizeof label, "VEL %d", newVelocity);
        ImGui::PushID(5);
        if (widgets::button("f", label, cell(Theme::px(76.0f))))
            newVelocity = newVelocity >= 127 ? 40 : std::min(127, newVelocity + 29);
        ImGui::PopID();

        ImGui::PushID(6);
        if (widgets::button("f", player.muted(voice) ? "MUTED" : "PLAY",
                            cell(Theme::px(74.0f)), player.muted(voice)))
            player.setMuted(voice, !player.muted(voice));
        ImGui::PopID();

        // Octave scroll belongs here rather than over the keyboard, where it
        // would cover the very rows it is meant to reach.
        char oct[16];
        noteName(topPitch, oct, sizeof oct);
        ImGui::PushID(7);
        if (widgets::button("f", "OCT -", cell(Theme::px(62.0f))))
            topPitch = std::max(SynthPattern::lowestPitch + 12, topPitch - 12);
        ImGui::PopID();
        ImGui::PushID(8);
        if (widgets::button("f", "OCT +", cell(Theme::px(62.0f))))
            topPitch = std::min(SynthPattern::highestPitch, topPitch + 12);
        ImGui::PopID();
    }

}

void SynthView::drawRoll(ImVec2 pos, ImVec2 size)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    SynthPattern& roll = player.pattern(voice);

    const float keyW = Theme::px(34.0f);
    const float rowH = Theme::px(13.0f);
    const int rows = std::min(pitchRowsMax, std::max(1, static_cast<int>(size.y / rowH)));
    const float gridX = pos.x + keyW;
    const float gridW = pos.x + size.x - gridX;
    const float colW = gridW / static_cast<float>(stepsPerPage);

    const int firstStep = stepPage * stepsPerPage;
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
    for (int s = 0; s <= stepsPerPage; ++s) {
        const float x = gridX + static_cast<float>(s) * colW;
        const bool beat = (firstStep + s) % 4 == 0;
        draw->AddLine(ImVec2(x, pos.y), ImVec2(x, pos.y + static_cast<float>(rows) * rowH),
                      Theme::ink(beat ? Theme::outlineAlpha : Theme::idleAlpha), 1.0f);
    }
    if (playing >= firstStep && playing < firstStep + stepsPerPage) {
        const float x = gridX + static_cast<float>(playing - firstStep) * colW;
        draw->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + colW, pos.y + static_cast<float>(rows) * rowH),
                            Theme::accent(0.18f));
    }

    // --- notes --------------------------------------------------------------
    for (std::size_t i = 0; i < roll.notes().size(); ++i) {
        const SynthPattern::Note& n = roll.notes()[i];
        const int row = topPitch - n.pitch;
        if (row < 0 || row >= rows) continue;
        const int from = std::max<int>(n.start, firstStep);
        const int to = std::min<int>(n.end(), firstStep + stepsPerPage);
        if (to <= from) continue;

        const float x0 = gridX + static_cast<float>(from - firstStep) * colW;
        const float x1 = gridX + static_cast<float>(to - firstStep) * colW;
        const float y = pos.y + static_cast<float>(row) * rowH;
        const ImVec2 a(x0 + 1.0f, y + 2.0f);
        const ImVec2 b(x1 - 1.0f, y + rowH - 2.0f);
        const bool audible = roll.audibleAt(static_cast<int>(i), n.start);
        const float alpha = 0.35f + 0.65f * static_cast<float>(n.velocity) / 127.0f;
        if (audible) {
            draw->AddRectFilled(a, b, Theme::accent(alpha), Theme::px(3.0f));
        } else {
            // the duophonic rule leaves this one out, so do not pretend it plays
            draw->AddRect(a, b, Theme::accent(0.5f), Theme::px(3.0f), Theme::px(1.5f));
        }
    }

    // --- taps ---------------------------------------------------------------
    // One hit area for the whole grid, and the cell worked out from where the
    // finger landed: fewer items than a button per cell, and it leaves room for
    // dragging later.
    ImGui::SetCursorScreenPos(ImVec2(gridX, pos.y));
    const widgets::detail::Touch touch =
        widgets::detail::touchItem("roll", ImVec2(gridW, static_cast<float>(rows) * rowH));
    if (touch.tapped) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        const int col = static_cast<int>((m.x - gridX) / colW);
        const int row = static_cast<int>((m.y - pos.y) / rowH);
        const int step = firstStep + col;
        const int pitch = topPitch - row;
        if (col >= 0 && col < stepsPerPage && row >= 0 && row < rows &&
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

    drawHeader(at, ImVec2(inner.x, headerH));

    const ImVec2 bodyPos(at.x, at.y + headerH + pad);
    const ImVec2 bodySize(inner.x, inner.y - headerH - pad - footerH - footerGap);
    if (bodySize.y > 0.0f) {
        if (page == Page::roll)
            drawRoll(bodyPos, bodySize);
        else
            drawPanel(bodyPos, bodySize);
    }

    if (hasFooter)
        drawFooter(ImVec2(at.x, at.y + inner.y - footerH), ImVec2(inner.x, footerH));
}
