#include "MixerView.hpp"

#include "DrumPresets.hpp"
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
    const int tracks = showDrumSynth ? Sequencer::drumSynthTracks : Sequencer::samplerTracks;
    const int firstTrack = showDrumSynth ? Sequencer::samplerTracks : 0;
    const float stripsX = pos.x + pad + busW + gap;
    const float stripsW = size.x - 2.0f * pad - 2.0f * busW - 2.0f * gap;
    const float stripW = (stripsW - gap * static_cast<float>(tracks - 1)) / static_cast<float>(tracks);
    const float top = pos.y + pad;
    const float height = size.y - 2.0f * pad;

    // the bank switch sits over the strips, so the bus strips keep their full height
    const float bankH = Theme::px(34.0f);
    const float bankW = (stripsW - gap) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(stripsX, top));
    if (widgets::button("banksampler", "SAMPLER", ImVec2(bankW, bankH), !showDrumSynth))
        showDrumSynth = false;
    ImGui::SetCursorScreenPos(ImVec2(stripsX + bankW + gap, top));
    if (widgets::button("bankdrum", "DRUMSYNTH", ImVec2(bankW, bankH), showDrumSynth))
        showDrumSynth = true;
    const float stripTop = top + bankH + gap;
    const float stripH = height - bankH - gap;

    drawBus("input", "INPUT", engine.inputLevels(), inputHolds, inputText, ImVec2(pos.x + pad, top), ImVec2(busW, height), dt);
    for (int t = 0; t < tracks; ++t)
        drawStrip(firstTrack + t, ImVec2(stripsX + static_cast<float>(t) * (stripW + gap), stripTop), ImVec2(stripW, stripH), dt);
    drawBus("mix", "MIX", engine.outputLevels(), outputHolds, outputText, ImVec2(pos.x + size.x - pad - busW, top), ImVec2(busW, height), dt);

    if (textAge >= textInterval)
        textAge = 0.0f;
}

void MixerView::drawStrip(int track, ImVec2 pos, ImVec2 size, float dt)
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
    const TrackPalette& palette = preset ? preset->palette : sound ? sound->palette : defaults;
    const Theme::AccentScope accent(palette.accent);

    ImGui::PushID(track);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), palette.backdrop, Theme::px(6.0f));

    const float inset = Theme::px(3.0f);
    const float innerX = pos.x + inset;
    const float innerW = size.x - 2.0f * inset;
    float y = pos.y + inset;

    // name, as on the sampler screen
    char number[16];
    std::snprintf(number, sizeof number, "%d", track + 1);
    widgets::HeaderLook header;
    header.title = preset ? preset->shortName.c_str() : sound ? sound->shortName.c_str() : number;
    header.subtitle = preset ? "SYN" : machine ? machine->shortName.c_str() : "";
    header.flagged = strip.mute->boolValue();
    header.fill = palette.header;
    header.text = palette.headerText;
    const float headerH = Theme::px(50.0f);
    ImGui::SetCursorScreenPos(ImVec2(innerX, y));
    widgets::hexOptions("name", ImVec2(innerW, headerH), header);
    y += headerH + inset;

    const float panH = Theme::px(24.0f);
    ImGui::SetCursorScreenPos(ImVec2(innerX, y));
    float pan = strip.pan->value();
    if (widgets::bipolarSlider("pan", ImVec2(innerW, panH), &pan))
        strip.pan->set(pan);
    y += panH + inset;

    const float buttonsH = Theme::px(34.0f);
    const float readoutH = Theme::px(16.0f);
    const float bottom = pos.y + size.y - inset;
    const float meterTop = y + Theme::px(6.0f);
    const float meterBottom = bottom - buttonsH - readoutH - inset;

    // fader and its post-fader meter share one dB scale
    const float meterW = Theme::px(13.0f);
    const float faderW = innerW - meterW - inset;
    ImGui::SetCursorScreenPos(ImVec2(innerX, y));
    float value = strip.level->normalized();
    if (widgets::fader("fader", ImVec2(faderW, meterBottom - y), &value)) {
        strip.level->setNormalized(value);
        if (std::fabs(strip.level->value()) < zeroDetentDb)
            strip.level->set(0.0f);
    }

    const LevelMeter::Reading level = preset ? engine.drumLevels(track - Sequencer::samplerTracks) : engine.trackLevels(track);
    const float peak = std::max(level.peak[0], level.peak[1]);
    const float rms = std::max(level.rms[0], level.rms[1]);
    Hold& hold = trackHolds[static_cast<std::size_t>(track)];
    const bool clipped = updateHold(hold, peak, level.clips, dt);
    const float meterX = innerX + faderW + inset;
    clipLight(ImVec2(meterX, y), ImVec2(meterX + meterW, y + Theme::px(4.0f)), clipped);
    meterBar(ImVec2(meterX, meterTop), ImVec2(meterX + meterW, meterBottom), peak, rms, hold.level, trackTopDb, palette.on);

    char text[16];
    if (strip.level->value() <= strip.level->min() + 0.05f)
        std::snprintf(text, sizeof text, "OFF");
    else
        std::snprintf(text, sizeof text, "%+.1f", static_cast<double>(strip.level->value()));
    widgets::textCentered(ImVec2(innerX, meterBottom), ImVec2(innerX + innerW, meterBottom + readoutH), text, Theme::px(12.0f), Theme::ink(Theme::textAlpha));

    const float buttonW = (innerW - inset) * 0.5f;
    const float buttonY = bottom - buttonsH;
    ImGui::SetCursorScreenPos(ImVec2(innerX, buttonY));
    if (widgets::button("mute", "M", ImVec2(buttonW, buttonsH), strip.mute->boolValue()))
        strip.mute->set(strip.mute->boolValue() ? 0.0f : 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(innerX + buttonW + inset, buttonY));
    if (widgets::button("solo", "S", ImVec2(buttonW, buttonsH), strip.solo->boolValue()))
        strip.solo->set(strip.solo->boolValue() ? 0.0f : 1.0f);
    ImGui::PopID();
}

void MixerView::drawBus(const char* id, const char* title, const Engine::BusLevels& bus, std::array<Hold, 2>& holds,
                        BusText& text, ImVec2 pos, ImVec2 size, float dt)
{
    ImGui::PushID(id);
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Theme::ink(Theme::idleAlpha * 0.6f), Theme::px(6.0f));

    const float inset = Theme::px(6.0f);
    const float titleH = Theme::px(24.0f);
    widgets::textCentered(ImVec2(pos.x, pos.y + Theme::px(2.0f)), ImVec2(pos.x + size.x, pos.y + titleH), title, Theme::px(14.0f), Theme::ink(Theme::textAlpha));
    const float top = pos.y + titleH + Theme::px(2.0f);
    const float bottom = pos.y + size.y - inset;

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
    const float resetH = Theme::px(30.0f);
    const float rowH = (bottom - resetH - inset - top) / 6.0f;
    for (std::size_t r = 0; r < 6; ++r) {
        const float y = top + static_cast<float>(r) * rowH;
        widgets::text(ImVec2(columnX, y), labels[r], Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
        const float valueSize = Theme::px(16.0f);
        const float width = widgets::textSize(text.values[r].data(), valueSize).x;
        widgets::text(ImVec2(columnR - width, y + Theme::px(11.0f)), text.values[r].data(), valueSize, Theme::ink(Theme::textAlpha));
    }

    ImGui::SetCursorScreenPos(ImVec2(columnX, bottom - resetH));
    if (widgets::button("reset", "RESET", ImVec2(columnR - columnX, resetH)))
        engine.resetLoudness();
    ImGui::PopID();
}
