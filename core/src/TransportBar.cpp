#include "TransportBar.hpp"

#include "Parameters.hpp"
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

TransportBar::TransportBar(Transport& transport, Sequencer& sequencer, Parameters& params)
    : transport(transport)
    , sequencer(sequencer)
    , params(params)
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
    if (Widgets::iconButton("play", playing ? Widgets::Icon::pause : Widgets::Icon::play,
                            ImVec2(Theme::px(64.0f), controlHeight), playing))
        transport.togglePlay();
    x += Theme::px(64.0f) + gap;

    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (Widgets::iconButton("stop", Widgets::Icon::stop, ImVec2(Theme::px(56.0f), controlHeight)))
        transport.stop();
    x += Theme::px(56.0f) + gap * 2.0f;

    const float labelSize = Theme::px(12.0f);
    Widgets::text(ImVec2(x, y - Theme::px(1.0f)), "TEMPO", labelSize, Theme::ink(Theme::labelAlpha));
    Parameter* tempo = params.find("transport.tempo");
    char tempoText[16];
    std::snprintf(tempoText, sizeof tempoText, "%d BPM", tempo ? tempo->intValue() : 0);
    ImGui::SetCursorScreenPos(ImVec2(x + Theme::px(46.0f), y));
    const int tempoDelta = Widgets::stepper("tempo", tempoText, ImVec2(Theme::px(150.0f), controlHeight));
    if (tempoDelta != 0 && tempo)
        tempo->nudge(tempoDelta);
    x += Theme::px(46.0f + 150.0f) + gap * 2.0f;

    Widgets::text(ImVec2(x, y - Theme::px(1.0f)), "SYNC", labelSize, Theme::ink(Theme::labelAlpha));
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
        if (Widgets::button(option.label, option.label, ImVec2(Theme::px(52.0f), controlHeight),
                            transport.sync() == option.source, !option.available))
            transport.setSyncSource(option.source);
        x += Theme::px(52.0f) + Theme::px(4.0f);
    }

    // system load: CPU across all cores and memory in use
    stats.update();
    char cpuText[24];
    char memText[24];
    std::snprintf(cpuText, sizeof cpuText, "CPU %2.0f%%", stats.cpuPercent());
    std::snprintf(memText, sizeof memText, "MEM %d MB", stats.memUsedMb());
    Widgets::text(ImVec2(x, y - Theme::px(1.0f)), cpuText, labelSize, Theme::ink(Theme::labelAlpha));
    Widgets::text(ImVec2(x, y + Theme::px(16.0f)), memText, labelSize, Theme::ink(Theme::labelAlpha));

    char positionText[24];
    std::snprintf(positionText, sizeof positionText, "%03d.%d.%d", sequencer.bar(), sequencer.beat(),
                  sequencer.sixteenth());
    const float bigSize = Theme::px(26.0f);
    const ImVec2 positionSize = Widgets::textSize(positionText, bigSize);
    const float right = pos.x + width - pad;
    Widgets::text(ImVec2(right - positionSize.x, y + controlHeight - positionSize.y + Theme::px(2.0f)), positionText,
                  bigSize, Theme::ink(Theme::textAlpha));
    const char* state = stateName(transport.state());
    const ImVec2 stateSize = Widgets::textSize(state, labelSize);
    Widgets::text(ImVec2(right - stateSize.x, y - Theme::px(1.0f)), state, labelSize,
                  playing ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::labelAlpha));

    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x, pos.y + height() - 1.0f),
                                        ImVec2(pos.x + width, pos.y + height() - 1.0f),
                                        Theme::ink(Theme::idleAlpha), 1.0f);
}
