#include "TransportBar.hpp"
#include "Network.hpp"

#include "DeviceStatus.hpp"
#include "OdysseyLink.hpp"

#include "Parameters.hpp"
#include "SessionDialog.hpp"
#include "SessionStore.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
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
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // the readouts in the monospaced font: their digits all one width, so nothing shifts
    ImFont* mono = Theme::mono ? Theme::mono : ImGui::GetFont();
    const auto monoText = [&](ImVec2 at, const char* t, float size, ImU32 c) { dl->AddText(mono, size, at, c, t); };
    const auto monoWidth = [&](const char* t, float size) { return mono->CalcTextSizeA(size, FLT_MAX, 0.0f, t).x; };

    // TEMPO: a slider - dragged sideways, a BPM every few pixels (it does not jump to the
    // finger), the wheel a BPM a notch; the fill shows where it is in 40 - 300
    Parameter* tempo = params.find("transport.tempo");
    const float tempoW = Theme::px(210.0f);
    if (tempo) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::InvisibleButton("tempo", ImVec2(tempoW, controlHeight));
        const bool active = ImGui::IsItemActive();
        float bpm = tempo->value();
        if (active) {
            tempoDrag += ImGui::GetIO().MouseDelta.x / Theme::px(4.0f);
            const float whole = std::trunc(tempoDrag);
            if (whole != 0.0f) {
                bpm = std::clamp(bpm + whole, tempo->min(), tempo->max());
                tempoDrag -= whole;
                tempo->set(bpm);
            }
        } else {
            tempoDrag = 0.0f;
        }
        if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f)
            tempo->set(std::clamp(bpm + (ImGui::GetIO().MouseWheel > 0.0f ? 1.0f : -1.0f), tempo->min(), tempo->max()));
        const ImVec2 t0(x, y), t1(x + tempoW, y + controlHeight);
        dl->AddRectFilled(t0, t1, Theme::ink(0.08f), Theme::px(6.0f));
        const float f = (tempo->value() - tempo->min()) / std::max(1.0f, tempo->max() - tempo->min());
        dl->AddRectFilled(t0, ImVec2(x + f * tempoW, t1.y), Theme::accent(active ? Theme::enabledAlpha : Theme::enabledAlpha * 0.45f), Theme::px(6.0f));
        dl->AddRect(t0, t1, Theme::ink(Theme::outlineAlpha), Theme::px(6.0f), 1.0f);
        char text[24];
        if (transport.tempoFollows()) std::snprintf(text, sizeof text, "%.1f BPM", transport.tempo());   // the clock's
        else std::snprintf(text, sizeof text, "%3d BPM", tempo->intValue());
        const float big = Theme::px(22.0f);
        const float tw = monoWidth(text, big);
        monoText(ImVec2(x + (tempoW - tw) * 0.5f, y + (controlHeight - big) * 0.5f), text, big, Theme::ink(Theme::textAlpha));
    }
    x += tempoW + gap;

    widgets::text(ImVec2(x, y - Theme::px(1.0f)), "SYNC", labelSize, Theme::ink(Theme::labelAlpha));
    if (transport.sync() == Transport::SyncSource::midi) {   // under it: whether the clock comes in
        const bool locked = transport.midiClock() == Transport::MidiClock::locked;
        widgets::text(ImVec2(x, y + Theme::px(16.0f)), locked ? "LOCK" : "WAIT", labelSize, locked ? Theme::ink(Theme::textAlpha) : Theme::accent(Theme::enabledAlpha));
    }
    x += Theme::px(38.0f);
    const struct {
        const char* label;
        Transport::SyncSource source;
        bool available;
    } syncOptions[] = {
        {"INT", Transport::SyncSource::internal, true},
        {"MIDI", Transport::SyncSource::midi, transport.midiClock() != Transport::MidiClock::none},
        {"EXT", Transport::SyncSource::external, false},
    };
    for (const auto& option : syncOptions) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::button(option.label, option.label, ImVec2(Theme::px(44.0f), controlHeight),
                            transport.sync() == option.source, !option.available))
            transport.setSyncSource(option.source);
        x += Theme::px(44.0f) + Theme::px(3.0f);
    }
    x += Theme::px(6.0f);

    // a block of two readout lines, a rule before it so the machines are not read as one
    const auto block = [&](const char* top, const char* bottom, bool warn, bool rule) {
        if (rule) {
            x += Theme::px(10.0f);
            dl->AddLine(ImVec2(x, y + Theme::px(1.0f)), ImVec2(x, y + controlHeight - Theme::px(3.0f)), Theme::ink(Theme::idleAlpha * 2.0f), 1.0f);
            x += Theme::px(10.0f);
        }
        monoText(ImVec2(x, y - Theme::px(1.0f)), top, labelSize, warn ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::labelAlpha));
        monoText(ImVec2(x, y + Theme::px(16.0f)), bottom, labelSize, Theme::ink(Theme::labelAlpha));
        x += std::max(monoWidth(top, labelSize), monoWidth(bottom, labelSize));
    };

    // This machine's load: CPU across all cores, its temperature (which is what throttles it -
    // from about 80 C, so it says so before) and memory in use
    stats.update();
    char cpuText[40];
    char memText[40];
    if (stats.cpuTempC() > 0.0f)
        std::snprintf(cpuText, sizeof cpuText, "CPU %3.0f%%  %2.0f\xc2\xb0" "C", stats.cpuPercent(), stats.cpuTempC());
    else
        std::snprintf(cpuText, sizeof cpuText, "CPU %3.0f%%", stats.cpuPercent());
    std::snprintf(memText, sizeof memText, "MEM %5d MB", stats.memUsedMb());
    block(cpuText, memText, stats.cpuTempC() >= 70.0f, false);

    // ODDY: the synth board
    char top[48];
    char bottom[48];
    const OdysseyLink::Telemetry& tel = link.telemetry();
    if (!link.isOpen()) {
        std::snprintf(top, sizeof top, "ODDY  --");
        std::snprintf(bottom, sizeof bottom, "no board");
    } else if (!tel.everSeen) {
        std::snprintf(top, sizeof top, "ODDY  --");
        std::snprintf(bottom, sizeof bottom, "waiting");
    } else {
        std::snprintf(top, sizeof top, "ODDY %3d%%", tel.loadPercent);
        std::snprintf(bottom, sizeof bottom, "%2d vc %3d MB", tel.voicesActive, tel.psramMb);
    }
    block(top, bottom, link.isOpen() && tel.everSeen && tel.loadPercent >= 90, true);

    // EVO: the Teensy's two Evolvers, while it is there
    if (devices) {
        const DeviceStatus::Evolver e = devices->evolver();
        if (e.present) {
            std::snprintf(top, sizeof top, "EVO %4.1f%% %4.1f", static_cast<double>(e.cpu), static_cast<double>(e.cpuMax));
            std::snprintf(bottom, sizeof bottom, "A %d%s B %d%s %2d MB", e.voices[0], e.codec[0] ? "" : "!", e.voices[1], e.codec[1] ? "" : "!", e.psramMb);
            block(top, bottom, e.cpuMax >= 80.0f, true);
        }
        // XIAO: the GM synth (its firmware only passes MIDI on: it has no load to tell)
        if (devices->xiaoPresent()) block("XIAO", "GM ready", false, true);
    }

    // NET: the loop server (tapped: the last loop up); LIVE: the stream
    if (network) {
        const NetClient::Status ns = network->client().status();
        if (ns.state != NetClient::State::off) {
            const bool online = ns.state == NetClient::State::online;
            const float x0 = x + Theme::px(20.0f);
            std::snprintf(top, sizeof top, "NET %s", online ? (ns.leader ? "LEAD" : "SYNC") : "--");
            if (online && ns.uploadTotal > 0 && ns.uploadSent < ns.uploadTotal)
                std::snprintf(bottom, sizeof bottom, "up %3.0f%%", 100.0 * static_cast<double>(ns.uploadSent) / static_cast<double>(ns.uploadTotal));
            else if (online)
                std::snprintf(bottom, sizeof bottom, "%d on %3.0f ms", static_cast<int>(ns.users.size()), ns.rttMs);
            else
                std::snprintf(bottom, sizeof bottom, "%s", ns.state == NetClient::State::failed ? "no server" : "connecting");
            block(top, bottom, !online, true);
            ImGui::SetCursorScreenPos(ImVec2(x0, y));
            if (ImGui::InvisibleButton("netupload", ImVec2(std::max(1.0f, x - x0), controlHeight))) network->uploadLast();
        }
        const Streamer::Status ss = network->streamer().status();
        if (ss.running) {
            const int sec = static_cast<int>(ss.seconds);
            std::snprintf(top, sizeof top, "LIVE %d:%02d", sec / 60, sec % 60);
            std::snprintf(bottom, sizeof bottom, "%4.0f kb %3.1fx", ss.kbps, ss.speed);
            block(top, bottom, true, true);
        }
    }

    char positionText[24];
    std::snprintf(positionText, sizeof positionText, "%03d.%d.%d", sequencer.bar(), sequencer.beat(),
                  sequencer.sixteenth());
    const float bigSize = Theme::px(26.0f);
    const ImVec2 positionSize(monoWidth(positionText, bigSize), bigSize);
    const float right = pos.x + width - pad;
    monoText(ImVec2(right - positionSize.x, y + controlHeight - positionSize.y + Theme::px(2.0f)), positionText, bigSize,
             Theme::ink(Theme::textAlpha));
    const char* state = stateName(transport.state());
    const ImVec2 stateSize = widgets::textSize(state, labelSize);
    widgets::text(ImVec2(right - stateSize.x, y - Theme::px(1.0f)), state, labelSize,
                  playing ? Theme::accent(Theme::enabledAlpha) : Theme::ink(Theme::labelAlpha));

    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x, pos.y + height() - 1.0f),
                                        ImVec2(pos.x + width, pos.y + height() - 1.0f),
                                        Theme::ink(Theme::idleAlpha), 1.0f);
}
