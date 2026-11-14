#include "TransportBar.hpp"

#include "OdysseyLink.hpp"

#include "Parameters.hpp"
#include "SessionDialog.hpp"
#include "SessionStore.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <cmath>
#include <cstdio>

namespace {

const char* stateName(Transport::State state)
{
    switch (state) {
    case Transport::State::playing:
        return "PLAYING";
    case Transport::State::paused:
        return "PAUSED";
    case Transport::State::stopped:
        break;
    }
    return "STOPPED";
}

}

TransportBar::TransportBar(Transport& transport, Sequencer& sequencer, Parameters& params, SessionDialog& dialog,
                           const SessionStore& store, const OdysseyLink& link)
    : transport(transport)
    , sequencer(sequencer)
    , params(params)
    , dialog(dialog)
    , store(store)
    , link(link)
{
}

float TransportBar::height()
{
    return Theme::px(60.0f);
}

void TransportBar::draw(ImVec2 pos, float width)
{
    const float pad = Theme::px(8.0f);
    const float controlHeight = height() - 2.0f * pad;
    const float gap = Theme::px(8.0f);
    float x = pos.x + pad;
    const float y = pos.y + pad;

    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const bool playing = transport.isPlaying();
    if (widgets::iconButton("play", playing ? widgets::Icon::pause : widgets::Icon::play,
                            ImVec2(Theme::px(56.0f), controlHeight), playing))
        transport.togglePlay();
    x += Theme::px(56.0f) + gap;

    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::iconButton("stop", widgets::Icon::stop, ImVec2(Theme::px(50.0f), controlHeight)))
        transport.stop();
    x += Theme::px(50.0f) + gap;

    // open / save; the save hexagon lights up while the SD card write is pending
    const ImVec2 hexSize(controlHeight * 0.95f, controlHeight);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::hexIconButton("open", widgets::Icon::open, hexSize))
        dialog.show(SessionDialog::Mode::open);
    x += hexSize.x + Theme::px(2.0f);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::hexIconButton("save", widgets::Icon::save, hexSize, store.busy()))
        dialog.show(SessionDialog::Mode::save);
    x += hexSize.x + gap;

    const float labelSize = Theme::px(12.0f);
    // No TEMPO caption: the stepper reads "120 BPM", which says it already, and the
    // room it was taking is better spent on the load readouts further along.
    Parameter* tempo = params.find("transport.tempo");
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (tempo) {
        int bpm = tempo->intValue();
        if (widgets::choiceRange("tempo", "TEMPO", bpm, static_cast<int>(tempo->min()),
                                 static_cast<int>(tempo->max()), "%d BPM",
                                 ImVec2(Theme::px(130.0f), controlHeight)))
            tempo->set(static_cast<float>(bpm));
    }
    x += Theme::px(130.0f) + gap;

    widgets::text(ImVec2(x, y - Theme::px(1.0f)), "SYNC", labelSize, Theme::ink(Theme::labelAlpha));
    x += Theme::px(38.0f);
    const struct {
        const char* label;
        Transport::SyncSource source;
        bool available;
    } syncOptions[] = {
        {"INT", Transport::SyncSource::internal, true},
        {"MIDI", Transport::SyncSource::midi, false},
        {"EXT", Transport::SyncSource::external, false},
    };
    for (const auto& option : syncOptions) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::button(option.label, option.label, ImVec2(Theme::px(44.0f), controlHeight),
                            transport.sync() == option.source, !option.available))
            transport.setSyncSource(option.source);
        x += Theme::px(44.0f) + Theme::px(3.0f);
    }

    // This machine's load: CPU across all cores, its temperature (which is what
    // throttles it) and memory in use.
    stats.update();
    char cpuText[32];
    char memText[32];
    if (stats.cpuTempC() > 0.0f)
        std::snprintf(cpuText, sizeof cpuText, "CPU %2.0f%%  %2.0f\xc2\xb0", stats.cpuPercent(),
                      stats.cpuTempC());
    else
        std::snprintf(cpuText, sizeof cpuText, "CPU %2.0f%%", stats.cpuPercent());
    std::snprintf(memText, sizeof memText, "MEM %d MB", stats.memUsedMb());
    // the Pi throttles from about 80 C, so say so before it does
    const bool hot = stats.cpuTempC() >= 70.0f;
    widgets::text(ImVec2(x, y - Theme::px(1.0f)), cpuText, labelSize,
                  hot ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::labelAlpha));
    widgets::text(ImVec2(x, y + Theme::px(16.0f)), memText, labelSize, Theme::ink(Theme::labelAlpha));
    x += std::max(widgets::textSize(cpuText, labelSize).x, widgets::textSize(memText, labelSize).x);

    // The synth board's own load, kept apart by a rule so the two machines are not
    // read as one set of numbers.
    x += Theme::px(10.0f);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(x, y + Theme::px(1.0f)),
                                        ImVec2(x, y + controlHeight - Theme::px(3.0f)),
                                        Theme::ink(Theme::idleAlpha * 2.0f), 1.0f);
    x += Theme::px(8.0f);

    char synthTop[40];
    char synthBottom[40];
    const OdysseyLink::Telemetry& tel = link.telemetry();
    if (!link.isOpen()) {
        std::snprintf(synthTop, sizeof synthTop, "SYNTH --");
        std::snprintf(synthBottom, sizeof synthBottom, "no board");
    } else if (!tel.everSeen) {
        std::snprintf(synthTop, sizeof synthTop, "SYNTH --");
        std::snprintf(synthBottom, sizeof synthBottom, "waiting");
    } else {
        std::snprintf(synthTop, sizeof synthTop, "SYNTH %2d%%", tel.loadPercent);
        std::snprintf(synthBottom, sizeof synthBottom, "%d vc  %d MB", tel.voicesActive, tel.psramMb);
    }
    const bool busy = link.isOpen() && tel.everSeen && tel.loadPercent >= 90;
    widgets::text(ImVec2(x, y - Theme::px(1.0f)), synthTop, labelSize,
                  busy ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::labelAlpha));
    widgets::text(ImVec2(x, y + Theme::px(16.0f)), synthBottom, labelSize, Theme::ink(Theme::labelAlpha));

    char positionText[24];
    std::snprintf(positionText, sizeof positionText, "%03d.%d.%d", sequencer.bar(), sequencer.beat(),
                  sequencer.sixteenth());
    const float bigSize = Theme::px(26.0f);
    const ImVec2 positionSize = widgets::textSize(positionText, bigSize);
    const float right = pos.x + width - pad;
    widgets::text(ImVec2(right - positionSize.x, y + controlHeight - positionSize.y + Theme::px(2.0f)), positionText,
                  bigSize, Theme::ink(Theme::textAlpha));
    const char* state = stateName(transport.state());
    const ImVec2 stateSize = widgets::textSize(state, labelSize);
    widgets::text(ImVec2(right - stateSize.x, y - Theme::px(1.0f)), state, labelSize,
                  playing ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::labelAlpha));

    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x, pos.y + height() - 1.0f),
                                        ImVec2(pos.x + width, pos.y + height() - 1.0f),
                                        Theme::ink(Theme::idleAlpha), 1.0f);
}
