#include "MixerView.hpp"

#include "ChannelMixer.hpp"
#include "DrumPresets.hpp"
#include "Effects.hpp"
#include "Parameters.hpp"
#include "SamplePacks.hpp"
#include "Sequencer.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr float trackTopDb = 6.0f;    ///< Top of a track strip's scale (matches the fader's range).
constexpr float busTopDb = 0.0f;      ///< Top of a bus strip's scale.
constexpr float floorDb = -60.0f;     ///< Bottom of every scale.
constexpr float holdSeconds = 2.0f;   ///< How long a peak is held.
constexpr float clipSeconds = 2.0f;   ///< How long the clip light stays on.
constexpr float textInterval = 0.15f; ///< Seconds between refreshes of the numbers.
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
        return "track." + std::to_string(target);
    if (target < masterTarget)
        return std::string("bus.") + static_cast<char>('a' + target - ChannelMixer::trackCount);
    return target == masterTarget ? "master" : "input";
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

/// @brief One meter column: RMS as a solid bar, peak as a lighter bar above it, the held peak as a line.
void meterBar(ImVec2 min, ImVec2 max, float peak, float rms, float hold, float topDb, ImU32 color)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float height = max.y - min.y;
    drawList->AddRectFilled(min, max, Theme::ink(Theme::idleAlpha));
    const float peakY = max.y - scale(peak, topDb) * height;
    const float rmsY = max.y - scale(rms, topDb) * height;
    drawList->AddRectFilled(ImVec2(min.x, peakY), max, Theme::mix(Theme::background(), color, 0.45f));
    drawList->AddRectFilled(ImVec2(min.x, rmsY), max, color);
    if (hold > 1e-5f) {
        const float y = max.y - scale(hold, topDb) * height;
        drawList->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), Theme::ink(Theme::textAlpha), Theme::px(2.0f));
    }
}

/// @brief A full-width light above a meter; lit after the signal reached full scale.
void clipLight(ImVec2 min, ImVec2 max, bool lit)
{
    ImGui::GetWindowDrawList()->AddRectFilled(min, max, lit ? IM_COL32(226, 40, 30, 255) : Theme::ink(Theme::idleAlpha), Theme::px(2.0f));
}

void dbText(char* out, std::size_t size, float db, float floor)
{
    if (db < floor)
        std::snprintf(out, size, "--");
    else
        std::snprintf(out, size, "%.1f", static_cast<double>(db));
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
    const std::size_t tracks = sequencer.tracks().size();
    if (strips.size() == tracks)
        return;
    strips.assign(tracks, Strip{});
    trackHolds.assign(tracks, Hold{});
    for (std::size_t t = 0; t < tracks; ++t) {
        const std::string p = "track." + std::to_string(t);
        strips[t] = Strip{params.find(p + ".sample.machine"), params.find(p + ".sample.sound"), params.find(p + ".level"),
                          params.find(p + ".pan"), params.find(p + ".mute"), params.find(p + ".solo"),
                          params.find(p + ".synth.preset")};
    }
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
    textAge += dt;

    const float pad = Theme::px(6.0f);
    const float gap = Theme::px(4.0f);
    const float busW = Theme::px(126.0f);
    const float top = pos.y + pad;
    const float height = size.y - 2.0f * pad;

    drawBus("input", "INPUT", engine.inputLevels(), inputHolds, inputText, ImVec2(pos.x + pad, top), ImVec2(busW, height), dt,
            inputTarget, false);
    drawBus("mix", "MIX", engine.outputLevels(), outputHolds, outputText, ImVec2(pos.x + size.x - pad - busW, top),
            ImVec2(busW, height), dt, masterTarget, true);

    // every track in one row, scrolled sideways by the bar underneath
    const ImVec2 stripsPos(pos.x + pad + busW + gap, top);
    const ImVec2 stripsSize(size.x - 2.0f * pad - 2.0f * busW - 2.0f * gap, height);
    const widgets::ScrollStyle scroll;
    ImGui::SetCursorScreenPos(stripsPos);
    ImGui::BeginChild("strips", stripsSize, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysHorizontalScrollbar |
                          ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float stripW = Theme::px(stripWidth);
    const float stripH = stripsSize.y - scroll.width - Theme::px(4.0f);
    // the sampler's tracks, then the drum synth's, each in the order of its screen
    std::vector<int> shown = sequencer.lane(Sequencer::Kind::sampler);
    const std::vector<int>& drums = sequencer.lane(Sequencer::Kind::drumSynth);
    shown.insert(shown.end(), drums.begin(), drums.end());
    if (fxTarget >= 0 && fxTarget < ChannelMixer::trackCount && !sequencer.isActive(fxTarget))
        fxTarget = -1;
    for (std::size_t i = 0; i < shown.size(); ++i)
        drawStrip(shown[i], ImVec2(origin.x + static_cast<float>(i) * (stripW + Theme::px(stripGap)), origin.y), ImVec2(stripW, stripH), dt);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(std::max(1.0f, static_cast<float>(shown.size()) * (stripW + Theme::px(stripGap)) - Theme::px(stripGap)), stripH));
    ImGui::EndChild();

    if (textAge >= textInterval)
        textAge = 0.0f;
    if (fxTarget >= 0)
        drawEffects(pos, size);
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
    const TrackPalette& palette = preset ? preset->palette : sound ? sound->palette : defaults;
    std::string name = std::to_string(track + 1);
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

void MixerView::drawBus(const char* id, const char* title, const Engine::BusLevels& bus, std::array<Hold, 2>& holds,
                        BusText& text, ImVec2 pos, ImVec2 size, float dt, int effectsTarget, bool withBuses)
{
    ImGui::PushID(id);
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::ink(Theme::idleAlpha * 0.6f), Theme::px(6.0f));

    const float inset = Theme::px(6.0f);
    const float titleH = Theme::px(24.0f);
    widgets::textCentered(ImVec2(pos.x, pos.y + Theme::px(2.0f)), ImVec2(pos.x + size.x, pos.y + titleH), title, Theme::px(14.0f), Theme::ink(Theme::textAlpha));
    const float top = pos.y + titleH + Theme::px(2.0f);

    // buttons along the bottom: the send buses (on the mix), then FX and RESET
    const float buttonH = Theme::px(30.0f);
    const float bgap = Theme::px(4.0f);
    const float halfW = (size.x - 2.0f * inset - bgap) * 0.5f;
    const float lastRow = pos.y + size.y - inset - buttonH;
    ImGui::SetCursorScreenPos(ImVec2(pos.x + inset, lastRow));
    if (widgets::button("fx", "FX", ImVec2(halfW, buttonH), fxTarget == effectsTarget || hasEffects(ownerOf(effectsTarget))))
        fxTarget = effectsTarget;
    ImGui::SetCursorScreenPos(ImVec2(pos.x + inset + halfW + bgap, lastRow));
    if (widgets::button("reset", "RESET", ImVec2(halfW, buttonH)))
        engine.resetLoudness();
    float bottom = lastRow - bgap;
    if (withBuses) {
        const int rows = (ChannelMixer::busCount + 1) / 2;
        const float busTop = lastRow - static_cast<float>(rows) * (buttonH + bgap);
        for (int b = 0; b < ChannelMixer::busCount; ++b) {
            const int target = ChannelMixer::trackCount + b;
            char label[8];
            std::snprintf(label, sizeof label, "BUS %c", 'A' + b);
            ImGui::SetCursorScreenPos(ImVec2(pos.x + inset + static_cast<float>(b % 2) * (halfW + bgap),
                                             busTop + static_cast<float>(b / 2) * (buttonH + bgap)));
            ImGui::PushID(b);
            if (widgets::button("bus", label, ImVec2(halfW, buttonH), fxTarget == target || hasEffects(ownerOf(target))))
                fxTarget = target;
            ImGui::PopID();
        }
        bottom = busTop - bgap;
    }

    if (!bus.available) {
        widgets::textCentered(ImVec2(pos.x, top), ImVec2(pos.x + size.x, bottom), "NO DEVICE", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        ImGui::PopID();
        return;
    }

    // stereo bars
    const float barW = Theme::px(14.0f);
    const float barGap = Theme::px(2.0f);
    const float lightH = Theme::px(4.0f);
    for (std::size_t c = 0; c < 2; ++c) {
        const float x = pos.x + inset + static_cast<float>(c) * (barW + barGap);
        const bool clipped = updateHold(holds[c], bus.level.peak[c], bus.level.clips, dt);
        clipLight(ImVec2(x, top), ImVec2(x + barW, top + lightH), clipped);
        meterBar(ImVec2(x, top + lightH + Theme::px(2.0f)), ImVec2(x + barW, bottom), bus.level.peak[c], bus.level.rms[c],
                 holds[c].level, busTopDb, Theme::ink(Theme::enabledAlpha));
    }

    if (textAge >= textInterval) {
        const float peak = std::max(holds[0].level, holds[1].level);
        const float rms = std::max(bus.level.rms[0], bus.level.rms[1]);
        dbText(text.values[0].data(), text.values[0].size(), toDb(peak), floorDb);
        dbText(text.values[1].data(), text.values[1].size(), toDb(rms), floorDb);
        if (bus.level.vu > 1e-4f)
            std::snprintf(text.values[2].data(), text.values[2].size(), "%+.1f", static_cast<double>(toDb(bus.level.vu) + 18.0f));
        else
            std::snprintf(text.values[2].data(), text.values[2].size(), "--");
        dbText(text.values[3].data(), text.values[3].size(), bus.loudness.momentary, -200.0f);
        dbText(text.values[4].data(), text.values[4].size(), bus.loudness.shortTerm, -200.0f);
        dbText(text.values[5].data(), text.values[5].size(), bus.loudness.integrated, -200.0f);
    }

    // the numbers
    static constexpr const char* labels[] = {"PEAK", "RMS", "VU", "LUFS M", "LUFS S", "LUFS I"};
    const float columnX = pos.x + inset + 2.0f * barW + barGap + Theme::px(8.0f);
    const float columnR = pos.x + size.x - inset;
    const float rowH = (bottom - top) / 6.0f;
    for (std::size_t r = 0; r < 6; ++r) {
        const float y = top + static_cast<float>(r) * rowH;
        widgets::text(ImVec2(columnX, y), labels[r], Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
        const float valueSize = Theme::px(15.0f);
        const float width = widgets::textSize(text.values[r].data(), valueSize).x;
        widgets::text(ImVec2(columnR - width, y + Theme::px(11.0f)), text.values[r].data(), valueSize, Theme::ink(Theme::textAlpha));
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
                      : fxTarget == inputTarget ? std::string("INPUT (METERS ONLY: NOT MIXED)")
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
                      (title + "  -  EFFECTS").c_str(), Theme::px(16.0f), Theme::ink(Theme::textAlpha));
    const float closeW = Theme::px(96.0f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - closeW, pos.y + pad));
    if (widgets::button("fxclose", "CLOSE", ImVec2(closeW, headH)))
        fxTarget = -1;

    // buses and the mix have a channel strip as well: EQ and compressor, on pages of their own
    const bool hasStrip = isBus || fxTarget == masterTarget;
    if (!hasStrip)
        fxPage = 0;
    if (hasStrip) {
        constexpr const char* pages[] = {"INSERTS", "EQ", "COMP"};
        const float tabW = Theme::px(92.0f);
        for (int i = 0; i < 3; ++i) {
            ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - closeW - Theme::px(12.0f) - static_cast<float>(3 - i) * (tabW + Theme::px(4.0f)), pos.y + pad));
            ImGui::PushID(i);
            if (widgets::button("fxpage", pages[i], ImVec2(tabW, headH), fxPage == i))
                fxPage = i;
            ImGui::PopID();
        }
    }
    const int stripOwner = isBus ? bus : ChannelMixer::busCount;

    // under the inserts: a track's sends, or a bus's level
    const bool barRow = isTrack || isBus;
    const float barH = barRow ? Theme::px(34.0f) : 0.0f;
    const float top = pos.y + pad + headH + gap;
    const float rowsH = pos.y + size.y - pad - top - (barRow ? barH + gap : 0.0f);
    const float rowH = (rowsH - gap) * 0.5f;
    if (hasStrip && fxPage > 0)
        drawStripStage(owner, stripOwner, fxPage - 1, ImVec2(pos.x + pad, top), ImVec2(size.x - 2.0f * pad, rowsH));
    else
        drawInsertList(owner, ImVec2(pos.x + pad, top - Theme::px(6.0f)), ImVec2(size.x - 2.0f * pad, rowsH + Theme::px(6.0f)), rowH, gap);

    const float y = pos.y + size.y - pad - barH;
    const float labelW = Theme::px(isTrack ? 30.0f : 64.0f);
    const float valueW = Theme::px(isTrack ? 40.0f : 48.0f);
    auto bar = [&](const char* id, const char* label, Parameter* param, const char* valueText, float x, float w) {
        widgets::textLeft(ImVec2(x, y), ImVec2(x + labelW, y + barH), label, Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        ImGui::SetCursorScreenPos(ImVec2(x + labelW, y));
        float v = param->normalized();
        if (widgets::slider(id, ImVec2(w - labelW - valueW, barH), &v))
            param->setNormalized(v);
        widgets::textLeft(ImVec2(x + w - valueW + Theme::px(6.0f), y), ImVec2(x + w, y + barH), valueText, Theme::px(13.0f),
                          Theme::ink(Theme::textAlpha));
    };
    if (isTrack) {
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

    // the effect types, as a grid of buttons
    const int typeColumns = 2;
    const int typeRows = (fx::typeCount + typeColumns - 1) / typeColumns;
    const float typeW = Theme::px(150.0f);
    const float typeCellW = (typeW - gap) / static_cast<float>(typeColumns);
    const float typeH = (in.w - in.y - static_cast<float>(typeRows - 1) * gap) / static_cast<float>(typeRows);
    for (int t = 0; t < fx::typeCount; ++t) {
        ImGui::SetCursorScreenPos(ImVec2(in.x + static_cast<float>(t % typeColumns) * (typeCellW + gap),
                                         in.y + static_cast<float>(t / typeColumns) * (typeH + gap)));
        ImGui::PushID(t);
        if (widgets::button("type", fx::typeInfo(t).name, ImVec2(typeCellW, typeH), type->intValue() == t) && type->intValue() != t) {
            type->set(static_cast<float>(t));
            // a new effect starts from its own defaults
            for (int v = 0; v < fx::paramsPerSlot; ++v)
                if (Parameter* value = params.find(p + ".p" + std::to_string(v + 1)))
                    value->set(fx::typeInfo(t).params[static_cast<std::size_t>(v)].def);
        }
        ImGui::PopID();
    }

    const fx::TypeInfo& info = fx::typeInfo(type->intValue());
    float x = in.x + typeW + gap * 2.0f;
    if (info.paramCount == 0) {
        widgets::textCentered(ImVec2(x, in.y), ImVec2(in.z, in.w), "EMPTY", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        ImGui::PopID();
        return;
    }

    // choices as a grid of buttons, the other values as hexagons sharing the rest of the row
    int hexes = 0;
    float gridW = 0.0f;
    for (int v = 0; v < info.paramCount; ++v) {
        if (info.params[static_cast<std::size_t>(v)].options > 0)
            gridW += Theme::px(150.0f) + gap * 2.0f;
        else
            ++hexes;
    }
    const float hexW = hexes > 0 ? (in.z - x - gridW - static_cast<float>(hexes - 1) * gap) / static_cast<float>(hexes) : 0.0f;
    for (int v = 0; v < info.paramCount; ++v) {
        const fx::ParamInfo& pi = info.params[static_cast<std::size_t>(v)];
        Parameter* value = params.find(p + ".p" + std::to_string(v + 1));
        if (!value)
            continue;
        ImGui::PushID(100 + v);
        if (pi.options > 0) {
            const int columns = 3;
            const int rows = (pi.options + columns - 1) / columns;
            const float w = Theme::px(150.0f);
            const float bw = (w - static_cast<float>(columns - 1) * gap) / static_cast<float>(columns);
            const float bh = (in.w - in.y - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows);
            const int current = fx::optionIndex(value->value(), pi.options);
            for (int o = 0; o < pi.options; ++o) {
                ImGui::SetCursorScreenPos(ImVec2(x + static_cast<float>(o % columns) * (bw + gap), in.y + static_cast<float>(o / columns) * (bh + gap)));
                ImGui::PushID(o);
                if (widgets::button("option", pi.names[o], ImVec2(bw, bh), current == o))
                    value->set(fx::optionValue(o, pi.options));
                ImGui::PopID();
            }
            x += w + gap * 2.0f;
        } else {
            char text[16];
            fx::valueText(type->intValue(), v, value->value(), text, sizeof text);
            ImGui::SetCursorScreenPos(ImVec2(x, in.y));
            float t = value->value();
            if (widgets::hexSlider("value", ImVec2(hexW, in.w - in.y), &t, text, pi.label, widgets::Side::bottom))
                value->set(t);
            x += hexW + gap;
        }
        ImGui::PopID();
    }
    ImGui::PopID();
}

void MixerView::drawStripStage(const std::string& owner, int stripOwner, int stage, ImVec2 pos, ImVec2 size)
{
    const int slot = ChannelMixer::stripSlot(stripOwner, stage);
    const int type = ChannelMixer::stripType(slot);
    const std::string p = owner + (stage == 0 ? ".eq" : ".comp");
    Parameter* on = params.find(p + ".on");
    if (!on)
        return;
    const bool isComp = stage == 1;
    const float gap = Theme::px(6.0f);
    const float meterH = isComp ? Theme::px(30.0f) : 0.0f;
    const ImVec4 in = widgets::groupBox(pos, ImVec2(size.x, size.y - (isComp ? meterH + gap : 0.0f)), isComp ? "COMPRESSOR" : "EQUALIZER");
    ImGui::PushID(p.c_str());

    const float onW = Theme::px(92.0f);
    ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
    if (widgets::button("on", on->boolValue() ? "ON" : "OFF", ImVec2(onW, in.w - in.y), on->boolValue()))
        on->set(on->boolValue() ? 0.0f : 1.0f);

    const fx::TypeInfo& info = fx::typeInfo(type);
    const float x0 = in.x + onW + gap * 2.0f;
    const float hexW = (in.z - x0 - static_cast<float>(info.paramCount - 1) * gap) / static_cast<float>(info.paramCount);
    for (int v = 0; v < info.paramCount; ++v) {
        Parameter* value = params.find(p + ".p" + std::to_string(v + 1));
        if (!value)
            continue;
        char text[16];
        fx::valueText(type, v, value->value(), text, sizeof text);
        ImGui::SetCursorScreenPos(ImVec2(x0 + static_cast<float>(v) * (hexW + gap), in.y));
        ImGui::PushID(v);
        float t = value->value();
        if (widgets::hexSlider("value", ImVec2(hexW, in.w - in.y), &t, text, info.params[static_cast<std::size_t>(v)].label, widgets::Side::bottom))
            value->set(t);
        ImGui::PopID();
    }

    if (isComp) {
        // gain reduction, growing from the right like a console's meter, with a hold
        const float y = pos.y + size.y - meterH;
        const float labelW = Theme::px(84.0f);
        widgets::textLeft(ImVec2(pos.x, y), ImVec2(pos.x + labelW, y + meterH), "REDUCTION", Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
        const ImVec2 m0(pos.x + labelW, y + Theme::px(4.0f));
        const ImVec2 m1(pos.x + size.x - Theme::px(70.0f), y + meterH - Theme::px(4.0f));
        const float reduction = on->boolValue() ? engine.insertReduction(slot) : 0.0f;
        const float dt = ImGui::GetIO().DeltaTime;
        reductionShown = std::max(reduction, reductionShown - dt * 20.0f);  // falls 20 dB a second
        constexpr float fullScale = 40.0f;
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->AddRectFilled(m0, m1, Theme::ink(Theme::idleAlpha), Theme::px(3.0f));
        const float w = std::min(1.0f, reductionShown / fullScale) * (m1.x - m0.x);
        if (w > 0.5f)
            drawList->AddRectFilled(ImVec2(m1.x - w, m0.y), m1, Theme::accent(Theme::enabledAlpha), Theme::px(3.0f));
        for (int db = 10; db < static_cast<int>(fullScale); db += 10) {
            const float x = m1.x - static_cast<float>(db) / fullScale * (m1.x - m0.x);
            drawList->AddLine(ImVec2(x, m0.y), ImVec2(x, m1.y), Theme::ink(Theme::outlineAlpha), 1.0f);
        }
        char text[16];
        std::snprintf(text, sizeof text, "-%.1fdB", static_cast<double>(reductionShown));
        widgets::textLeft(ImVec2(m1.x + Theme::px(8.0f), y), ImVec2(pos.x + size.x, y + meterH), text, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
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
    for (int i = 0; i < shown; ++i)
        drawInsert(owner, i, ImVec2(origin.x, origin.y + static_cast<float>(i) * (rowH + gap)), ImVec2(width, rowH));
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, static_cast<float>(shown) * (rowH + gap) - gap));
    ImGui::EndChild();
}
