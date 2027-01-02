#include "TransportBar.hpp"

#include "ARRANGE/Arrange.hpp"

#include "UI/DeviceIcons.hpp"
#include <functional>
#include "NETWORK/Network.hpp"

#include "CONFIG/DeviceStatus.hpp"
#include "CTRLR/OdysseyLink.hpp"

#include "CORE/Parameters.hpp"
#include "SESSION/SessionDialog.hpp"
#include "SESSION/SessionStore.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file TransportBar.cpp
/// @brief The top bar drawn: its buttons, the tempo, the readout blocks.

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
                           const SessionStore& store, const OdysseyLink& link, const Arrange& song)
    : song(song)
    , transport(transport)
    , sequencer(sequencer)
    , params(params)
    , dialog(dialog)
    , store(store)
    , link(link)
{
}

const TransportBar::BlockInfo& TransportBar::blockInfo(int block)
{
    static const BlockInfo info[blockCount] = {
        {"cpu", "CPU", IM_COL32(34, 92, 62, 255), IM_COL32(255, 255, 255, 255)},          // green: this machine
        {"oddy", "ODDY", IM_COL32(112, 70, 36, 255), IM_COL32(255, 255, 255, 255)},       // brown
        {"evo", "EVO", IM_COL32(28, 74, 158, 255), IM_COL32(255, 255, 255, 255)},         // blue
        {"prophet", "PROPHET", IM_COL32(44, 46, 54, 255), IM_COL32(104, 172, 255, 255)},  // dark grey, blue letters
        {"xiao", "XIAO", IM_COL32(92, 56, 122, 255), IM_COL32(255, 255, 255, 255)},       // violet
        {"net", "NET", IM_COL32(0, 104, 112, 255), IM_COL32(255, 255, 255, 255)},         // teal
        {"live", "LIVE", IM_COL32(158, 28, 44, 255), IM_COL32(255, 255, 255, 255)},       // red: on air
    };
    return info[block];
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

    // what PLAY plays: round and round, or the ARRANGE page's song from its cursor
    if (Parameter* mode = params.find("transport.song")) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::button("songmode", mode->boolValue() ? "SONG" : "LOOP", ImVec2(Theme::px(66.0f), controlHeight), mode->boolValue())) mode->set(mode->boolValue() ? 0.0f : 1.0f);
        x += Theme::px(66.0f) + gap;
    }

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

    // The readouts: a block a device, all one size, in the device's colour - darker while it is
    // not there, its first line yellow when something is up. What does not fit is left out.
    char positionText[24];
    if (song.on()) {   // the song's own bars
        const double at = song.heard() >= 0.0 ? song.heard() : song.cursor;
        const int n = static_cast<int>(at / (Arrange::beat / 4.0) + 1e-6);
        std::snprintf(positionText, sizeof positionText, "%03d.%d.%d", n / 16 + 1, n / 4 % 4 + 1, n % 4 + 1);
    } else {
        std::snprintf(positionText, sizeof positionText, "%03d.%d.%d", sequencer.bar(), sequencer.beat(), sequencer.sixteenth());
    }
    const float bigSize = Theme::px(26.0f);
    const ImVec2 positionSize(monoWidth(positionText, bigSize), bigSize);
    const float right = pos.x + width - pad;
    const float blocksEnd = right - positionSize.x - gap;
    const ImVec2 blockSize(Theme::px(156.0f), controlHeight);
    char top[48];
    char bottom[48];
    // the machine each block is, drawn in its bottom right where its name was
    static constexpr icons::Device pictures[blockCount] = {icons::Device::pi, icons::Device::odyssey, icons::Device::evolver,
                                                           icons::Device::prophet, icons::Device::xiao, icons::Device::network,
                                                           icons::Device::live};
    // glyphs: small icons before the lines (the CPU block's chip and memory), or none
    // after: drawn after the second line, given where it ends (the throttle bolt)
    // returns whether it was drawn; it is the last item then, @c false for a hidden one
    const auto block = [&](Block which, bool there, bool warn, bool glyphs = false,
                           const std::function<void(float x, float y, float size)>& after = {}) {
        // a machine not there, or switched off, is not shown at all
        if (!there || !blockShown[which] || x + blockSize.x > blocksEnd) return false;
        const BlockInfo& info = blockInfo(which);
        // a very light, bright tint of the machine's colour, the text black over its picture
        const auto pastel = [](ImU32 c) {
            const auto ch = [&](int shift) { return static_cast<int>(255.0f - (255.0f - static_cast<float>(c >> shift & 0xffu)) * 0.24f); };
            return IM_COL32(ch(IM_COL32_R_SHIFT), ch(IM_COL32_G_SHIFT), ch(IM_COL32_B_SHIFT), 255);
        };
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + blockSize.x, y + blockSize.y), pastel(info.back), Theme::px(5.0f));
        const float size = Theme::px(13.0f), in = Theme::px(7.0f);
        const float lineGap = (blockSize.y - 2.0f * size) / 3.0f;
        // the picture: as tall as the block, at its right, under the text and faded for it
        const icons::Device picture = pictures[which];
        const float ph = blockSize.y - Theme::px(4.0f), pw = std::min(ph * icons::aspect(picture), blockSize.x * 0.62f);
        const float pictureX = x + blockSize.x - Theme::px(3.0f) - pw;
        icons::draw(dl, picture, ImVec2(pictureX, y + Theme::px(2.0f)), ImVec2(pictureX + pw, y + Theme::px(2.0f) + ph), 0.42f);
        const float glyphW = glyphs ? size * 1.25f : 0.0f;
        const float fit = blockSize.x - 2.0f * in - glyphW;
        float lineEnd = 0.0f;
        const auto line = [&](const char* t, float at, ImU32 c) {
            const float w = monoWidth(t, size);
            const float s = w > fit ? size * fit / w : size;
            monoText(ImVec2(x + in + glyphW, at + (size - s) * 0.5f), t, s, c);
            lineEnd = x + in + glyphW + w * s / size;
        };
        if (glyphs) {
            icons::draw(dl, icons::Device::chip, ImVec2(x + in, y + lineGap), ImVec2(x + in + size, y + lineGap + size));
            icons::draw(dl, icons::Device::ram, ImVec2(x + in, y + 2.0f * lineGap + size), ImVec2(x + in + size, y + 2.0f * lineGap + 2.0f * size));
        }
        line(top, y + lineGap, warn ? IM_COL32(200, 40, 0, 255) : IM_COL32(0, 0, 0, 255));
        line(bottom, y + 2.0f * lineGap + size, IM_COL32(0, 0, 0, 200));
        if (after) after(lineEnd, y + 2.0f * lineGap + size, size);
        x += blockSize.x + Theme::px(6.0f);
        return true;
    };

    // CPU: this machine's load across all cores, its temperature (which is what throttles it -
    // from about 80 C, so it says so before) and memory in use; the bolt after it: the firmware
    // held it back (red while under-voltage or throttled, yellow while capped or at the soft
    // limit, faint once over, fainter still when it never has), with how many times since the
    // program started; always there, so its absence says nothing went wrong
    stats.update();
    if (stats.cpuTempC() > 0.0f)
        std::snprintf(top, sizeof top, "%3.0f%% %2.0f\xc2\xb0" "C", stats.cpuPercent(), stats.cpuTempC());
    else
        std::snprintf(top, sizeof top, "%3.0f%%", stats.cpuPercent());
    std::snprintf(bottom, sizeof bottom, "%d MB", stats.memUsedMb());
    const std::uint32_t held = throttle.now();
    const int heldTimes = throttle.events();
    block(cpuBlock, true, stats.cpuTempC() >= 70.0f || held != 0, true, [&](float ex, float ey, float size) {
        const ImU32 c = held & (ThrottleWatch::underVoltage | ThrottleWatch::throttled) ? IM_COL32(220, 30, 20, 255)
                        : held != 0                                                    ? IM_COL32(214, 128, 0, 255)
                        : heldTimes > 0                                                ? IM_COL32(0, 0, 0, 120)
                                                                                       : IM_COL32(0, 0, 0, 55);
        const float bx = ex + Theme::px(4.0f);
        icons::bolt(dl, ImVec2(bx, ey), ImVec2(bx + size * 0.6f, ey + size), c);
        if (heldTimes > 0) {
            char n[8];
            std::snprintf(n, sizeof n, "%d", std::min(heldTimes, 99));
            monoText(ImVec2(bx + size * 0.7f, ey + size * 0.2f), n, size * 0.8f, c);
        }
    });

    // ODDY: the synth board
    const OdysseyLink::Telemetry& tel = link.telemetry();
    if (link.isOpen() && tel.everSeen) {
        std::snprintf(top, sizeof top, "%3d%%", tel.loadPercent);
        std::snprintf(bottom, sizeof bottom, "%d V %d MB", tel.voicesActive, tel.psramMb);
    } else {
        top[0] = 0;
        std::snprintf(bottom, sizeof bottom, "%s", link.isOpen() ? "waiting" : "not connected");
    }
    block(oddyBlock, link.isOpen(), link.isOpen() && tel.everSeen && tel.loadPercent >= 90);

    if (devices) {
        // EVO: the Teensy's two Evolvers
        const DeviceStatus::Evolver e = devices->evolver();
        if (e.present) {
            std::snprintf(top, sizeof top, "%2.0f%% MAX %2.0f", static_cast<double>(e.cpu), static_cast<double>(e.cpuMax));
            std::snprintf(bottom, sizeof bottom, "A %d%s B %d%s %d MB", e.voices[0], e.codec[0] ? "" : "!", e.voices[1], e.codec[1] ? "" : "!", e.psramMb);
        } else {
            top[0] = 0;
            std::snprintf(bottom, sizeof bottom, "not connected");
        }
        block(evoBlock, e.present, e.present && e.cpuMax >= 80.0f);

        // PROPHET: the VS board
        const DeviceStatus::Prophet p = devices->prophet();
        if (p.status) {
            std::snprintf(top, sizeof top, "%3d%%", p.load);
            std::snprintf(bottom, sizeof bottom, "%d V MAX %d", p.voices, p.peak);
        } else {   // connected but saying nothing: its firmware is from before it did
            top[0] = 0;
            std::snprintf(bottom, sizeof bottom, "%s", p.present ? "connected" : "not connected");
        }
        block(prophetBlock, p.present, p.status && p.peak >= 90);

        // XIAO: the GM synth (its firmware has no load to tell)
        std::snprintf(top, sizeof top, "XIAO");
        bottom[0] = 0;
        block(xiaoBlock, devices->xiaoPresent(), false);
    }

    // NET: the loop server (tapped: the last loop up); LIVE: the stream, while it runs
    if (network) {
        const NetClient::Status ns = network->client().status();
        const bool off = ns.state == NetClient::State::off, online = ns.state == NetClient::State::online;
        std::snprintf(top, sizeof top, "%s", online ? (ns.leader ? "LEAD" : "SYNC") : "");
        if (online && ns.uploadTotal > 0 && ns.uploadSent < ns.uploadTotal)
            std::snprintf(bottom, sizeof bottom, "UP %3.0f%%", 100.0 * static_cast<double>(ns.uploadSent) / static_cast<double>(ns.uploadTotal));
        else if (online)
            std::snprintf(bottom, sizeof bottom, "%d ON  %.0f MS", static_cast<int>(ns.users.size()), ns.rttMs);
        else
            std::snprintf(bottom, sizeof bottom, "%s", off ? "off" : ns.state == NetClient::State::failed ? "no server" : "connecting");
        const float x0 = x;
        if (block(netBlock, !off, !online)) {
            ImGui::SetCursorScreenPos(ImVec2(x0, y));
            if (ImGui::InvisibleButton("netupload", blockSize)) network->uploadLast();
        }
        const Streamer::Status ss = network->streamer().status();
        if (ss.running) {
            const int sec = static_cast<int>(ss.seconds);
            std::snprintf(top, sizeof top, "%d:%02d", sec / 60, sec % 60);
            std::snprintf(bottom, sizeof bottom, "%.0f KB %.1fx", ss.kbps, ss.speed);
            block(liveBlock, true, false);
        }
    }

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
