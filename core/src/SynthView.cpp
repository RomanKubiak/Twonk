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

constexpr const char* pageNames[] = {"ROLL", "VCO", "MIX", "FILT", "ENV", "MOD", "OUT"};

/// @brief One control on a page.
///
/// The label can be overridden because a parameter's own name is not always
/// enough in context: VCO1 and VCO2 share every name they have, so a page that
/// shows both has to say which is which.
struct PageItem {
    Param id;
    const char* label;      ///< nullptr to use the parameter's own
};

/// @brief A page: its controls and how many columns to lay them out in.
struct PageDef {
    const PageItem* items;
    int count;
    int columns;
};

constexpr PageItem vcoPage[] = {
    {Param::vco1Wave, "1 WAVE"}, {Param::vco1Mix, "1 SAW/PLS"}, {Param::vco1Pw, "1 PW"},
    {Param::vco1Tune, "1 TUNE"}, {Param::vco1Oct, "1 OCT"},
    {Param::vco2Wave, "2 WAVE"}, {Param::vco2Mix, "2 SAW/PLS"}, {Param::vco2Pw, "2 PW"},
    {Param::vco2Tune, "2 TUNE"}, {Param::vco2Oct, "2 OCT"},
    {Param::vco2Sync, "2 SYNC"}, {Param::vco2Lfo, "2 LFO RNG"},
};
constexpr PageItem mixPage[] = {
    {Param::mixVco1, nullptr}, {Param::mixVco2, nullptr},
    {Param::subLevel, nullptr}, {Param::subOct, nullptr},
    {Param::noise, nullptr}, {Param::noisePink, nullptr}, {Param::ring, nullptr},
};
constexpr PageItem filterPage[] = {
    {Param::cutoff, nullptr}, {Param::reso, nullptr}, {Param::kbdTrack, nullptr}, {Param::hpf, nullptr},
    {Param::driveModel, "DRIVE"}, {Param::driveAmt, "AMOUNT"},
    {Param::driveTone, "DRV TONE"}, {Param::driveLevel, "DRV LVL"},
};
constexpr PageItem envPage[] = {
    {Param::duoMode, nullptr}, {Param::vcaAdsr, nullptr},
    {Param::adsrA, nullptr}, {Param::adsrD, nullptr}, {Param::adsrS, nullptr}, {Param::adsrR, nullptr},
    {Param::arA, nullptr}, {Param::arR, nullptr},
};
constexpr PageItem modPage[] = {
    {Param::lfoWave, nullptr}, {Param::lfoRate, nullptr}, {Param::lfoSync, nullptr}, {Param::lfoDiv, nullptr},
    {Param::shSrc, nullptr}, {Param::shClk, nullptr}, {Param::shDiv, nullptr},
    {Param::retrigMode, nullptr}, {Param::retrigDiv, nullptr},
};
constexpr PageItem outPage[] = {
    {Param::outLevel, nullptr}, {Param::outPan, nullptr}, {Param::outRoute, nullptr},
    {Param::sendChorus, nullptr}, {Param::sendDelay, nullptr},
    {Param::chorusRate, nullptr}, {Param::chorusDepth, nullptr}, {Param::chorusMix, nullptr},
    {Param::delayTime, nullptr}, {Param::delayFb, nullptr}, {Param::delayMix, nullptr},
    {Param::delayStereo, nullptr}, {Param::delayPingpong, nullptr}, {Param::master, nullptr},
};

PageDef paramsFor(int page)
{
    switch (page) {
        case 1: return {vcoPage, static_cast<int>(std::size(vcoPage)), 5};
        case 2: return {mixPage, static_cast<int>(std::size(mixPage)), 4};
        case 3: return {filterPage, static_cast<int>(std::size(filterPage)), 4};
        case 4: return {envPage, static_cast<int>(std::size(envPage)), 4};
        case 5: return {modPage, static_cast<int>(std::size(modPage)), 5};
        case 6: return {outPage, static_cast<int>(std::size(outPage)), 5};
        default: return {nullptr, 0, 1};
    }
}

/// @brief Whether @p id is one of the global parameters, shared by every voice.
bool isGlobal(Param id)
{
    return static_cast<std::uint16_t>(id) >= static_cast<std::uint16_t>(Param::chorusRate);
}

/// @brief Position of @p id in the shared table, or -1.
int tableIndex(Param id)
{
    for (std::size_t i = 0; i < odyssey::paramInfoCount; ++i)
        if (odyssey::paramInfoTable[i].id == id) return static_cast<int>(i);
    return -1;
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

SynthView::SynthView(Transport& transportIn, OdysseyLink& linkIn, SynthPlayer& playerIn)
    : transport(transportIn)
    , link(linkIn)
    , player(playerIn)
{
    // Start from what a freshly booted board holds, so the editor agrees with it.
    for (std::size_t i = 0; i < odyssey::paramInfoCount; ++i) {
        const ParamInfo& info = odyssey::paramInfoTable[i];
        const std::uint16_t raw = odyssey::paramFromValue(info, info.def);
        globalRaw[i] = raw;
        for (auto& v : voiceRaw) v[i] = raw;
    }
}

void SynthView::setPage(int index)
{
    page = static_cast<Page>(std::clamp(index, 0, pageCount - 1));
}

std::uint16_t& SynthView::slot(Param id)
{
    const int at = tableIndex(id);
    static std::uint16_t discard = 0;
    if (at < 0) return discard;
    if (isGlobal(id)) return globalRaw[static_cast<std::size_t>(at)];
    return voiceRaw[static_cast<std::size_t>(voice)][static_cast<std::size_t>(at)];
}

void SynthView::pushEverything()
{
    for (int v = 0; v < SynthPlayer::voiceCount; ++v)
        link.sendPatch(v, voiceRaw[static_cast<std::size_t>(v)].data(), odyssey::paramInfoCount);
    link.sendPatch(odyssey::globalVoice, globalRaw.data(), odyssey::paramInfoCount);
}

void SynthView::valueText(Param id, char* out, std::size_t n) const
{
    const ParamInfo* info = odyssey::paramInfo(id);
    if (info == nullptr) { std::snprintf(out, n, "-"); return; }

    const int at = tableIndex(id);
    const std::uint16_t raw = isGlobal(id)
        ? globalRaw[static_cast<std::size_t>(at)]
        : voiceRaw[static_cast<std::size_t>(voice)][static_cast<std::size_t>(at)];
    const float value = odyssey::paramToValue(*info, raw);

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

void SynthView::paramCell(Param id, const char* labelOverride, ImVec2 pos, ImVec2 size)
{
    const ParamInfo* info = odyssey::paramInfo(id);
    if (info == nullptr) return;
    const char* label = labelOverride != nullptr ? labelOverride : info->label;

    char text[24];
    valueText(id, text, sizeof text);
    std::uint16_t& raw = slot(id);

    ImGui::PushID(static_cast<int>(id));
    ImGui::SetCursorScreenPos(pos);

    if (info->kind == ParamKind::continuous) {
        float t = static_cast<float>(raw) / 65535.0f;
        if (widgets::hexSlider("p", size, &t, text, label, widgets::Side::bottom)) {
            raw = static_cast<std::uint16_t>(std::clamp(t, 0.0f, 1.0f) * 65535.0f);
            link.setParam(voice, id, raw);
        }
    } else {
        // Tapping steps to the next option: compact, and the label says where you are.
        const int count = static_cast<int>(info->max) + 1;
        const int current = odyssey::choiceOf(raw, count);
        char caption[40];
        std::snprintf(caption, sizeof caption, "%s\n%s", label, text);
        if (widgets::button("p", caption, size, false)) {
            const int next = (current + 1) % count;
            raw = odyssey::paramFromValue(*info, static_cast<float>(next));
            link.setParam(voice, id, raw);
        }
    }
    ImGui::PopID();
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

        std::snprintf(label, sizeof label, "PAGE %d/%d", stepPage + 1, std::max(1, pages));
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

    // the board's state, on every page: it is the first thing you want to know
    char status[96];
    const OdysseyLink::Telemetry& t = link.telemetry();
    if (!link.isOpen())
        std::snprintf(status, sizeof status, "board not found");
    else if (!t.everSeen)
        std::snprintf(status, sizeof status, "%s - waiting", link.portName().c_str());
    else
        std::snprintf(status, sizeof status, "load %d%%  %d voice%s  %d MB  %d blk",
                      t.loadPercent, t.voicesActive, t.voicesActive == 1 ? "" : "s",
                      t.psramMb, t.blocksPer100ms);
    const ImVec2 statusMin(x, pos.y);
    const ImVec2 statusMax(pos.x + size.x, pos.y + h);
    if (statusMax.x > statusMin.x)
        widgets::textLeft(statusMin, statusMax, status, Theme::baseFontSize * 0.72f,
                          Theme::ink(link.isOpen() ? Theme::labelAlpha : Theme::labelAlpha * 0.6f));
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

void SynthView::drawParamPage(ImVec2 pos, ImVec2 size)
{
    const PageDef list = paramsFor(static_cast<int>(page));
    if (list.count == 0) return;

    const float gap = Theme::px(6.0f);
    const int columns = std::max(1, list.columns);
    const int rows = (list.count + columns - 1) / columns;
    const float cellW = (size.x - static_cast<float>(columns - 1) * gap) / static_cast<float>(columns);
    const float cellH = (size.y - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows);

    for (int i = 0; i < list.count; ++i) {
        const float x = pos.x + static_cast<float>(i % columns) * (cellW + gap);
        const float y = pos.y + static_cast<float>(i / columns) * (cellH + gap);
        paramCell(list.items[i].id, list.items[i].label, ImVec2(x, y), ImVec2(cellW, cellH));
    }
}

void SynthView::draw(ImVec2 pos, ImVec2 size)
{
    // Send the patches once the board turns up: the Core holds them, and a board
    // that has just been plugged in is sitting on its own defaults.
    if (link.isOpen() && !pushed) {
        pushEverything();
        pushed = true;
    } else if (!link.isOpen() && pushed) {
        pushed = false;      // so a replugged board gets them again
    }

    const float pad = Theme::px(6.0f);
    const float headerH = Theme::px(30.0f);
    const float footerH = Theme::px(28.0f);

    const ImVec2 inner(size.x - pad * 2.0f, size.y - pad * 2.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);

    drawHeader(at, ImVec2(inner.x, headerH));

    const ImVec2 bodyPos(at.x, at.y + headerH + pad);
    const ImVec2 bodySize(inner.x, inner.y - headerH - footerH - pad * 2.0f);
    if (bodySize.y > 0.0f) {
        if (page == Page::roll)
            drawRoll(bodyPos, bodySize);
        else
            drawParamPage(bodyPos, bodySize);
    }

    drawFooter(ImVec2(at.x, at.y + inner.y - footerH), ImVec2(inner.x, footerH));
}
