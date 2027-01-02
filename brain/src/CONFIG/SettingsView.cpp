#include "SettingsView.hpp"

#include "CONTROL/Bluetooth.hpp"
#include "AUDIO/BtHeadphones.hpp"
#include "CELLS/CellRack.hpp"
#include "UI/Widgets/Keyboard.hpp"

#include "MIXER/Tascam.hpp"

#include "MIXER/ChannelMixer.hpp"
#include "CTRLR/EvolverLink.hpp"
#include "MIDI/LivePlay.hpp"

#include "MIDI/MidiHub.hpp"

#include "MIDI/MidiNames.hpp"
#include "CTRLR/OdysseyLink.hpp"
#include "TRANSPORT/TransportBar.hpp"
#include "SESSION/Prefs.hpp"
#include "DRUMS/SequencerView.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "NETWORK/Network.hpp"

#include <algorithm>
#include <cfloat>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <utility>

/// @file SettingsView.cpp
/// @brief The CONFIG page's tabs.

namespace fs = std::filesystem;

namespace {

constexpr const char* tabNames[] = {"AUDIO", "MIDI", "CONTROL", "LOCATIONS", "UI", "MOD", "NETWORK", "CELLS"};
constexpr int tabCount = 8;

/// The mounted drives a session folder could go on: the user's removable media and /mnt.
std::vector<std::string> mountedDrives()
{
    std::vector<std::string> found;
    const char* user = std::getenv("USER");
    std::vector<fs::path> roots{"/mnt"};
    if (user)
        roots.insert(roots.begin(), fs::path("/media") / user);
    roots.push_back("/media");
    std::error_code ec;
    for (const fs::path& root : roots)
        for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_directory(ec))
                continue;
            const std::string path = it->path().string();
            if (user && path == (fs::path("/media") / user).string())
                continue;   // the user's own media folder holds drives; it is not one
            if (std::find(found.begin(), found.end(), path) == found.end())
                found.push_back(path);
        }
    return found;
}

}  // namespace

SettingsView::SettingsView(Engine& engine, OdysseyLink& odyssey, Prefs& prefs, ControlProbe& probe, AdcCalibration& calibration)
    : engine(engine)
    , odyssey(odyssey)
    , prefs(prefs)
    , probe(probe)
    , calibration(calibration)
{
}

void SettingsView::attach(Hooks newHooks)
{
    hooks = std::move(newHooks);
}

void SettingsView::setTab(int index)
{
    tab = static_cast<Tab>(std::clamp(index, 0, tabCount - 1));
}

void SettingsView::refresh()
{
    audioOut = engine.audioDevices();
    audioIn = engine.audioInputs();
    controlOut = engine.midiPorts();
    controlIn = hooks.midiInputs ? hooks.midiInputs() : std::vector<std::string>{};
    portsOut = OdysseyLink::outputPorts();
    portsIn = OdysseyLink::inputPorts();
    folders.clear();
    for (const std::string& drive : mountedDrives())
        folders.push_back((fs::path(drive) / "twonk").string() + "/");
    fontFiles = hooks.fonts ? hooks.fonts() : std::vector<std::string>{};
    loaded = true;
}

void SettingsView::midiPortChanged(const MidiPortWatch::Event& event)
{
    monitor.portChanged(event.name, event.plugged, MidiPortWatch::describe(event));
    if (!loaded) return;   // read whole when CONFIG is first shown
    controlOut = engine.midiPorts();
    controlIn = hooks.midiInputs ? hooks.midiInputs() : std::vector<std::string>{};
    portsOut = OdysseyLink::outputPorts();
    portsIn = OdysseyLink::inputPorts();
}

bool SettingsView::row(ImVec2& at, float width, const char* label, const char* title, int& index,
                       const std::vector<std::string>& options, bool enabled)
{
    const float rowH = Theme::px(34.0f);
    const float labelW = Theme::px(150.0f);
    widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), label, Theme::px(13.0f),
                      Theme::ink(enabled ? Theme::labelAlpha : Theme::outlineAlpha));
    bool changed = false;
    ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y));
    if (enabled) {
        changed = widgets::choice(label, title, index, static_cast<int>(options.size()),
                                  [&options](int i) { return options[static_cast<std::size_t>(i)]; },
                                  ImVec2(width - labelW, rowH));
    } else {
        widgets::button(label, options.empty() ? "" : options.front().c_str(), ImVec2(width - labelW, rowH),
                        false, true);
    }
    at.y += rowH + Theme::px(4.0f);
    return changed;
}

void SettingsView::note(ImVec2& at, float width, const std::string& text)
{
    const float h = Theme::px(20.0f);
    const float labelW = Theme::px(150.0f);
    widgets::textLeft(ImVec2(at.x + labelW + Theme::px(6.0f), at.y - Theme::px(4.0f)),
                      ImVec2(at.x + width, at.y - Theme::px(4.0f) + h), text.c_str(), Theme::px(12.0f),
                      Theme::ink(Theme::labelAlpha));
    at.y += h;
}

void SettingsView::draw(ImVec2 pos, ImVec2 size)
{
    if (!loaded)
        refresh();

    const float pad = Theme::px(6.0f);
    const float headerH = Theme::px(30.0f);
    const float gap = Theme::px(4.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);
    const float inner = size.x - 2.0f * pad;

    // the tabs, with REFRESH at the far right as PRESET is on the synth screen
    const float refreshW = Theme::px(90.0f);
    const float tabW = (inner - refreshW - gap - static_cast<float>(tabCount - 1) * gap) / tabCount;
    for (int t = 0; t < tabCount; ++t) {
        ImGui::SetCursorScreenPos(ImVec2(at.x + static_cast<float>(t) * (tabW + gap), at.y));
        ImGui::PushID(t);
        if (widgets::button("tab", tabNames[t], ImVec2(tabW, headerH), static_cast<int>(tab) == t)) {
            tab = static_cast<Tab>(t);
            refresh();    // a card or drive may have come or gone since
        }
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(ImVec2(at.x + inner - refreshW, at.y));
    if (widgets::button("refresh", "REFRESH", ImVec2(refreshW, headerH)))
        refresh();

    const ImVec2 body(at.x, at.y + headerH + Theme::px(8.0f));
    const float width = std::min(inner, Theme::px(1200.0f));   // room for the names and the input cards
    switch (tab) {
        case Tab::audio: drawAudio(body, width); break;
        case Tab::midi: {
            // the monitor on the right, the whole height; the devices in the rest
            const float monW = std::clamp(inner * 0.36f, Theme::px(380.0f), Theme::px(680.0f));
            const float rowsW = inner - monW - Theme::px(10.0f);
            drawMonitor(ImVec2(body.x + rowsW + Theme::px(10.0f), body.y), ImVec2(monW, pos.y + size.y - body.y - pad));
            // more rows than fit: they scroll, with the wide bar the other panels use
            const float bar = Theme::px(28.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, bar);
            ImGui::SetCursorScreenPos(body);
            ImGui::BeginChild("midirows", ImVec2(rowsW, pos.y + size.y - body.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
            const ImVec2 top = ImGui::GetCursorScreenPos();
            const float bottom = drawMidi(top, std::min(Theme::px(1400.0f), rowsW - bar - Theme::px(8.0f)));
            ImGui::SetCursorScreenPos(top);
            ImGui::Dummy(ImVec2(rowsW - bar, bottom - top.y + Theme::px(8.0f)));
            // a drag on the empty space scrolls it, as the track list does
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
                ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
            ImGui::EndChild();
            ImGui::PopStyleVar();
            break;
        }
        case Tab::control: {   // INPUTS (two columns: the whole width), the GPIO monitor or the controllers
            const float subW = Theme::px(120.0f), subH = Theme::px(30.0f);
            ImGui::SetCursorScreenPos(body);
            if (widgets::button("inputs", "INPUTS", ImVec2(subW, subH), controlPage == 0)) controlPage = 0;
            ImGui::SetCursorScreenPos(ImVec2(body.x + subW + gap, body.y));
            if (widgets::button("gpio", "GPIO", ImVec2(subW, subH), controlPage == 1)) controlPage = 1;
            ImGui::SetCursorScreenPos(ImVec2(body.x + 2.0f * (subW + gap), body.y));
            if (widgets::button("bluetooth", "BLUETOOTH", ImVec2(subW, subH), controlPage == 2)) controlPage = 2;
            const ImVec2 under(body.x, body.y + subH + Theme::px(8.0f));
            if (controlPage == 2) controllers.draw(under, ImVec2(inner, pos.y + size.y - under.y));
            else if (controlPage == 1) drawGpio(under, ImVec2(inner, pos.y + size.y - under.y));
            else drawControl(under, inner);
            break;
        }
        case Tab::locations: drawLocations(body, width); break;
        case Tab::ui: drawUi(body, width); break;
        case Tab::mod:
            if (modView)
                modView->draw(ImVec2(pos.x, body.y), ImVec2(size.x, pos.y + size.y - body.y));
            break;
        case Tab::network:
            if (network)
                network->draw(body, ImVec2(inner, pos.y + size.y - body.y));
            break;
        case Tab::cells: {   // more than fit: they scroll
            ImGui::SetCursorScreenPos(body);
            ImGui::BeginChild("cellrows", ImVec2(inner, pos.y + size.y - body.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
            const ImVec2 top = ImGui::GetCursorScreenPos();
            const float bottom = drawCells(top, std::min(inner - Theme::px(36.0f), Theme::px(1400.0f)));
            ImGui::SetCursorScreenPos(top);
            ImGui::Dummy(ImVec2(inner - Theme::px(36.0f), bottom - top.y + Theme::px(8.0f)));
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
                ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
            ImGui::EndChild();
            break;
        }
    }
}

float SettingsView::drawCells(ImVec2 pos, float width)
{
    ImVec2 at = pos;
    if (!cells) return at.y;
    // RUNNING: a line for each one running (one per insert whose effect is a cell), and RESTART
    {
        const float labelW = Theme::px(150.0f), rowH = Theme::px(34.0f), resetW = Theme::px(120.0f);
        const auto list = cells->status();
        widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), "RUNNING", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        ImGui::SetCursorScreenPos(ImVec2(at.x + width - resetW, at.y + Theme::px(2.0f)));
        if (widgets::button("cellsrestart", "RESTART", ImVec2(resetW, rowH - Theme::px(4.0f)), false))
            cells->restartAll();
        if (list.empty()) {
            widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width - resetW - Theme::px(12.0f), at.y + rowH),
                              "NONE RUNNING (A CELL STARTS WITH ITS INSERT)", Theme::px(13.0f), Theme::ink(Theme::textAlpha));
            at.y += rowH;
        }
        for (const CellRack::Status& c : list) {
            char line[200];
            if (c.live)
                std::snprintf(line, sizeof line, "%s  %s  PID %d  RESTARTS %u  %s %llu  %s", c.slot.c_str(), c.program.c_str(), c.pid, c.restarts,
                              c.synchronous ? "MISSED" : "LATE", static_cast<unsigned long long>(c.late), c.synchronous ? "NO DELAY" : c.behind ? "1 BLOCK DELAY, IT KEPT MISSING" : "1 BLOCK DELAY");
            else
                std::snprintf(line, sizeof line, "%s  %s  DOWN - %s", c.slot.c_str(), c.program.c_str(), c.event.c_str());
            widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width - resetW - Theme::px(12.0f), at.y + rowH), line, Theme::px(13.0f),
                              c.live ? Theme::ink(Theme::textAlpha) : IM_COL32(226, 58, 40, 255));
            at.y += rowH;
        }
        at.y += Theme::px(4.0f);
        note(at, width, "Each cell is a process of its own; while one restarts its insert passes the signal dry.");
    }


    // AVAILABLE: every cell there is, by category, as each describes itself
    CellCatalog& catalog = cells->catalog();
    const float rowH = Theme::px(30.0f), labelW = Theme::px(150.0f), scanW = Theme::px(120.0f);
    at.y += Theme::px(10.0f);
    widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), "AVAILABLE", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    char head[160];
    std::snprintf(head, sizeof head, "%zu IN %s", catalog.entries().size(), catalog.directory().c_str());
    widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width - scanW - Theme::px(12.0f), at.y + rowH), head, Theme::px(13.0f),
                      Theme::ink(Theme::textAlpha));
    ImGui::SetCursorScreenPos(ImVec2(at.x + width - scanW, at.y));
    if (widgets::button("cellsscan", "RESCAN", ImVec2(scanW, rowH - Theme::px(4.0f)), false))
        catalog.scan();
    at.y += rowH + Theme::px(4.0f);
    for (const auto& [category, list] : catalog.byCategory()) {
        std::string title = category;
        for (char& ch : title) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        widgets::textLeft(at, ImVec2(at.x + width, at.y + rowH), title.c_str(), Theme::px(14.0f), Theme::accent(1.0f));
        at.y += rowH;
        for (const CellCatalog::Entry* e : list) {
            char audio[48], line[320];
            if (e->audioIn + e->audioOut == 0) std::snprintf(audio, sizeof audio, "NO AUDIO");
            else std::snprintf(audio, sizeof audio, "AUDIO %u IN (%u PAIR) %u OUT (%u PAIR)", e->audioIn, e->pairsIn, e->audioOut, e->pairsOut);
            std::snprintf(line, sizeof line, "%s   MIDI IN %s  OUT %s%s%s   %u VALUES %u METERS%s", audio, CellCatalog::midiKinds(e->midiIn).c_str(),
                          CellCatalog::midiKinds(e->midiOut).c_str(), e->rawIn + e->rawOut ? "   RAW DEVICES " : "",
                          e->rawIn + e->rawOut ? (std::to_string(e->rawIn) + " IN " + std::to_string(e->rawOut) + " OUT").c_str() : "", e->params,
                          e->meters, e->deduced ? "   (CATEGORY DEDUCED)" : "");
            widgets::textLeft(ImVec2(at.x + Theme::px(16.0f), at.y), ImVec2(at.x + labelW + Theme::px(60.0f), at.y + rowH), e->name.c_str(),
                              Theme::px(13.0f), Theme::ink(Theme::textAlpha));
            const float modeW = Theme::px(170.0f);
            widgets::textLeft(ImVec2(at.x + labelW + Theme::px(70.0f), at.y), ImVec2(at.x + width - modeW - Theme::px(8.0f), at.y + rowH), line,
                              Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
            // its latency: waited for (no delay, a deadline each block) or a block behind (never waited for)
            const bool behind = cells->pipelined(e->program);
            ImGui::SetCursorScreenPos(ImVec2(at.x + width - modeW, at.y + Theme::px(1.0f)));
            if (widgets::button(("cellmode" + e->program).c_str(), behind ? "1 BLOCK DELAY" : "NO DELAY", ImVec2(modeW, rowH - Theme::px(4.0f)), !behind)) {
                cells->setPipelined(e->program, !behind);
                prefs.set(Prefs::cellsPipelined, cells->pipelinedList());
            }
            at.y += rowH;
        }
    }
    for (const CellCatalog::Entry& e : catalog.entries()) {   // the ones that did not answer
        if (e.error.empty()) continue;
        char line[320];
        std::snprintf(line, sizeof line, "%s: %s", e.program.c_str(), e.error.c_str());
        widgets::textLeft(at, ImVec2(at.x + width, at.y + rowH), line, Theme::px(12.0f), IM_COL32(226, 58, 40, 255));
        at.y += rowH;
    }
    note(at, width, "Each cell is asked at start-up (and on RESCAN) to describe itself: its program prints JSON on --describe.");
    note(at, width, "NO DELAY: the core waits for each block, until 60% of its time; a block it misses goes out dry. 1 BLOCK DELAY: never waited for.");
    return at.y;
}

void SettingsView::drawAudio(ImVec2 pos, float width)
{
    ImVec2 at = pos;
    char status[96];
    if (engine.isRunning())
        std::snprintf(status, sizeof status, "ENGINE  %u Hz  %u ch", engine.sampleRate(), engine.channels());
    else
        std::snprintf(status, sizeof status, "ENGINE  STOPPED");
    widgets::textLeft(at, ImVec2(at.x + width, at.y + Theme::px(28.0f)), status, Theme::px(13.0f),
                      Theme::ink(Theme::labelAlpha));
    at.y += Theme::px(34.0f);

    std::vector<std::string> outs{"SYSTEM DEFAULT"};
    for (const Engine::AudioDevice& d : audioOut) outs.push_back(d.name);
    int out = engine.currentAudioDevice() + 1;
    if (row(at, width, "OUTPUT", "AUDIO OUTPUT", out, outs, engine.isRunning()))
        engine.setAudioDevice(out - 1);

    std::vector<std::string> ins{"SAME AS OUTPUT"};
    for (const Engine::AudioDevice& d : audioIn) ins.push_back(d.name);
    int in = engine.currentAudioInput() + 1;
    if (row(at, width, "INPUT", "AUDIO INPUT", in, ins, engine.isRunning()))
        engine.setAudioInput(in - 1);
    note(at, width, "Each input is a strip on the mixer. Inputs 1-2 also feed the input modulation and the looper.");

    // the sample rate and the buffer: reopened at once (a click, while it does)
    {
        static constexpr unsigned rates[] = {44100, 48000, 88200, 96000};
        static constexpr unsigned periods[] = {32, 64, 128, 256, 512, 1024};
        const unsigned rate = engine.isRunning() ? engine.sampleRate() : 48000;
        const unsigned period = engine.periodFrames();
        int ri = 1, pi = 2;
        for (int k = 0; k < 4; ++k) if (rates[k] == rate) ri = k;
        for (int k = 0; k < 6; ++k) if (periods[k] == period) pi = k;
        std::vector<std::string> rateNames, periodNames;
        for (unsigned r : rates) rateNames.push_back(std::to_string(r) + " Hz");
        for (unsigned p : periods) {
            char t[48];
            std::snprintf(t, sizeof t, "%u frames  (%.1f ms)", p, 1000.0 * p / static_cast<double>(rate ? rate : 48000));
            periodNames.emplace_back(t);
        }
        if (row(at, width, "SAMPLE RATE", "SAMPLE RATE", ri, rateNames, engine.isRunning())) {
            prefs.set("audio.rate", std::to_string(rates[ri]));
            engine.setStreamFormat(rates[ri], period);
        }
        if (row(at, width, "BUFFER", "BUFFER (A PERIOD; THREE OF THEM)", pi, periodNames, engine.isRunning())) {
            prefs.set("audio.period", std::to_string(periods[pi]));
            engine.setStreamFormat(rate, periods[pi]);
        }
        char lat[128];
        std::snprintf(lat, sizeof lat, "Output latency %.1f ms (three periods); in and back out about %.1f ms.",
                      engine.outputLatencySeconds() * 1000.0, engine.outputLatencySeconds() * 2000.0);
        note(at, width, lat);
        note(at, width, "Smaller buffers cost more CPU; 96 kHz about twice the CPU of 48 kHz.");
    }

    // the master in Bluetooth headphones too, beside OUTPUT
    if (bluetooth && headphones) {
        bluetooth->want();
        const BtHeadphones::Status s = headphones->status();
        std::vector<std::string> names{"NONE"}, addresses{""};
        int pick = 0;
        for (const Bluetooth::Device& d : bluetooth->state().devices) {
            if (!d.headphones || !d.paired) continue;
            if (d.address == s.address) pick = static_cast<int>(names.size());
            names.push_back((d.name.empty() ? d.address : d.name) + (d.connected ? "  (connected)" : ""));
            addresses.push_back(d.address);
        }
        if (pick == 0 && !s.address.empty()) {   // chosen, and Bluetooth has not answered yet
            pick = static_cast<int>(names.size());
            names.push_back(s.name.empty() ? s.address : s.name);
            addresses.push_back(s.address);
        }
        at.y += Theme::px(10.0f);
        const float pairW = Theme::px(150.0f), rowTop = at.y;
        if (row(at, width - pairW - Theme::px(6.0f), "BLUETOOTH", "BLUETOOTH HEADPHONES", pick, names))
            headphones->choose(addresses[static_cast<std::size_t>(pick)], pick ? names[static_cast<std::size_t>(pick)].substr(0, names[static_cast<std::size_t>(pick)].find("  (connected)")) : "");
        ImGui::SetCursorScreenPos(ImVec2(pos.x + width - pairW, rowTop));
        if (widgets::button("btpair", "PAIR NEW", ImVec2(pairW, Theme::px(34.0f)))) {
            tab = Tab::control;
            controlPage = 2;
        }
        if (!s.address.empty()) at.y = controllers.drawHeadphones(at, width, Theme::px(150.0f));
        note(at, width, "The master, besides OUTPUT. Bluetooth is late by a fifth of a second or so: for listening, not for playing.");
    }

    // the input channels in pairs, as cards: what each pair is on the interface, STEREO (one
    // strip) or MONO (two), and their levels
    // (the twonk mixer's channels after the interface's, while it is linked)
    const int channels = engine.inputChannels();
    const bool mixerHere = engine.mixerLinked();
    {
        const float rowH = Theme::px(34.0f), labelW = Theme::px(150.0f);
        widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), "MIXER", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + rowH), mixerHere ? engine.mixerStatus().c_str() : "NOT LINKED (NOT PLUGGED IN)",
                          Theme::px(13.0f), Theme::ink(mixerHere ? Theme::textAlpha : Theme::labelAlpha));
        at.y += rowH + Theme::px(4.0f);
    }
    const float labelW = Theme::px(150.0f), gap = Theme::px(8.0f);
    char label[32];
    std::snprintf(label, sizeof label, "INPUTS  (%d)", channels);
    widgets::textLeft(at, ImVec2(at.x + labelW, at.y + Theme::px(34.0f)), label, Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    if (channels < 2 && !mixerHere) {
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(at.x + width, at.y + Theme::px(34.0f)),
                          channels == 1 ? "one mono input" : "no input open", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        at.y += Theme::px(38.0f);
        return;
    }
    unsigned links = engine.inputLinks();
    const int own = std::min(channels, ChannelMixer::inputTracks) / 2;   // the interface's pairs
    const int pairs = own + (mixerHere ? ChannelMixer::mxrTracks / 2 : 0);
    const int perRow = 4;
    const float cardW = (width - labelW - gap * static_cast<float>(perRow - 1)) / static_cast<float>(perRow);
    const float cardH = Theme::px(96.0f);
    const bool tascamHere = tascam && tascam->present();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int card = 0; card < pairs; ++card) {
        const float x = at.x + labelW + static_cast<float>(card % perRow) * (cardW + gap);
        const float y = at.y + static_cast<float>(card / perRow) * (cardH + gap);
        const bool mxr = card >= own;
        const int p = mxr ? card - own + ChannelMixer::inputTracks / 2 : card;   // the pair's bit in the links
        const bool linked = (links >> p) & 1u;
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cardW, y + cardH), Theme::ink(0.08f), Theme::px(6.0f));
        char title[32];
        const int first = 2 * p + 1 - (mxr ? ChannelMixer::inputTracks : 0);
        std::snprintf(title, sizeof title, "%s %d + %d", mxr ? "MXR" : "IN", first, first + 1);
        widgets::textLeft(ImVec2(x + Theme::px(10.0f), y + Theme::px(4.0f)), ImVec2(x + cardW, y + Theme::px(28.0f)), title, Theme::px(16.0f),
                          Theme::ink(Theme::textAlpha));
        // what the US-16x08 has there
        const char* kind = mxr ? "MIXER" : !tascamHere ? "" : p < 4 ? "MIC (XLR)" : p == 4 ? "MIC / LINE / INST" : "LINE (TRS)";
        const float titleW = widgets::textSize(title, Theme::px(16.0f)).x;
        widgets::textLeft(ImVec2(x + Theme::px(18.0f) + titleW, y + Theme::px(4.0f)), ImVec2(x + cardW - Theme::px(8.0f), y + Theme::px(28.0f)), kind,
                          Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        // STEREO / MONO
        const float bw = (cardW - Theme::px(20.0f) - gap) * 0.5f, by = y + Theme::px(32.0f), bh = Theme::px(32.0f);
        ImGui::PushID(p);
        ImGui::SetCursorScreenPos(ImVec2(x + Theme::px(10.0f), by));
        if (widgets::button("stereo", "STEREO", ImVec2(bw, bh), linked) && !linked) {
            links |= 1u << p;
            engine.setInputLinks(links);
            prefs.set(Prefs::inputLinks, std::to_string(links | Prefs::inputLinksMixer));
        }
        ImGui::SetCursorScreenPos(ImVec2(x + Theme::px(10.0f) + bw + gap, by));
        if (widgets::button("mono", "2 x MONO", ImVec2(bw, bh), !linked) && linked) {
            links &= ~(1u << p);
            engine.setInputLinks(links);
            prefs.set(Prefs::inputLinks, std::to_string(links | Prefs::inputLinksMixer));
        }
        ImGui::PopID();
        // the two channels' levels, as the interface meters them
        if (tascamHere && !mxr)
            for (int s = 0; s < 2; ++s) {
                const float v = std::sqrt(std::clamp(tascam->meter(2 * p + s), 0.0f, 1.0f));
                const float my = y + Theme::px(72.0f) + static_cast<float>(s) * Theme::px(10.0f);
                const float mx0 = x + Theme::px(10.0f), mx1 = x + cardW - Theme::px(10.0f);
                dl->AddRectFilled(ImVec2(mx0, my), ImVec2(mx1, my + Theme::px(6.0f)), Theme::ink(Theme::idleAlpha), Theme::px(2.0f));
                if (v > 0.0f) dl->AddRectFilled(ImVec2(mx0, my), ImVec2(mx0 + v * (mx1 - mx0), my + Theme::px(6.0f)),
                                                v > 0.95f ? IM_COL32(255, 70, 50, 255) : IM_COL32(60, 196, 204, 255), Theme::px(2.0f));
            }
    }
    at.y += static_cast<float>((pairs + perRow - 1) / perRow) * (cardH + gap) + Theme::px(4.0f);
    note(at, width, "STEREO: the pair is one stereo strip on the mixer (and one in the monitor mixer). 2 x MONO: two strips, each its own fader, pan, effects and sends.");
}

void SettingsView::drawMonitor(ImVec2 pos, ImVec2 size)
{
    monitor.poll(ImGui::GetTime());
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float headH = Theme::px(30.0f), gap = Theme::px(4.0f), bw = Theme::px(84.0f);
    widgets::textLeft(pos, ImVec2(pos.x + size.x - 4.0f * (bw + gap), pos.y + headH), "MIDI MONITOR", Theme::px(14.0f), Theme::ink(Theme::textAlpha));
    float x = pos.x + size.x - bw;
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    if (widgets::button("monclear", "CLEAR", ImVec2(bw, headH))) monitor.clear();
    x -= bw + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    if (widgets::button("monpause", "PAUSE", ImVec2(bw, headH), monitor.paused)) monitor.paused = !monitor.paused;
    x -= bw + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    if (widgets::button("monclock", "CLOCK", ImVec2(bw, headH), monitor.showClock)) monitor.showClock = !monitor.showClock;
    x -= bw + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));   // the odyssey board's heartbeat, hidden unless asked for
    if (widgets::button("monstatus", "STATUS", ImVec2(bw, headH), monitor.showStatus)) monitor.showStatus = !monitor.showStatus;

    // the terminal: monospaced, newest at the bottom; it follows the end unless scrolled back
    const ImVec2 at(pos.x, pos.y + headH + gap), box(size.x, size.y - headH - gap);
    draw->AddRectFilled(at, ImVec2(at.x + box.x, at.y + box.y), IM_COL32(12, 14, 18, 255), Theme::px(4.0f));
    std::uint64_t added = 0;
    const std::vector<MidiMonitor::Line> lines = monitor.lines(&added);
    ImFont* font = Theme::mono ? Theme::mono : ImGui::GetFont();
    const float fontPx = Theme::px(12.5f), lineH = fontPx * 1.25f, pad = Theme::px(6.0f);
    ImGui::SetCursorScreenPos(at);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, Theme::px(20.0f));
    ImGui::BeginChild("monitor", box, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_HorizontalScrollbar);
    const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - lineH;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float sourceW = font->CalcTextSizeA(fontPx, FLT_MAX, 0.0f, "MMMMMMMMMMMM").x;
    const float timeW = font->CalcTextSizeA(fontPx, FLT_MAX, 0.0f, "00:00:00.000 ").x;
    float widest = 0.0f;
    const float viewTop = ImGui::GetScrollY(), viewBottom = viewTop + box.y;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const float y = pad + static_cast<float>(i) * lineH;
        const MidiMonitor::Line& l = lines[i];
        std::string source = l.source.size() > 12 ? l.source.substr(0, 11) + "~" : l.source;
        const float textX = pad + timeW + sourceW + Theme::px(8.0f);
        widest = std::max(widest, textX + font->CalcTextSizeA(fontPx, FLT_MAX, 0.0f, l.text.c_str()).x);
        if (y + lineH < viewTop || y > viewBottom) continue;   // drawn only where it shows
        const ImU32 textCol = l.kind == 1 ? IM_COL32(255, 196, 80, 255) : l.kind == 2 ? IM_COL32(140, 190, 255, 255)
                              : l.kind == 3 ? IM_COL32(90, 240, 120, 255) : l.kind == 4 ? IM_COL32(255, 110, 90, 255) : IM_COL32(200, 230, 200, 255);
        list->AddText(font, fontPx, ImVec2(origin.x + pad, origin.y + y), IM_COL32(110, 120, 130, 255), l.time.c_str());
        list->AddText(font, fontPx, ImVec2(origin.x + pad + timeW, origin.y + y), IM_COL32(120, 200, 230, 255), source.c_str());
        list->AddText(font, fontPx, ImVec2(origin.x + textX, origin.y + y), textCol, l.text.c_str());
    }
    if (lines.empty())
        list->AddText(font, fontPx, ImVec2(origin.x + pad, origin.y + pad), IM_COL32(110, 120, 130, 255), "listening to every MIDI input...");
    ImGui::Dummy(ImVec2(widest + pad, pad * 2.0f + static_cast<float>(lines.size()) * lineH));
    if (added != monitorSeen && atEnd) ImGui::SetScrollHereY(1.0f);
    monitorSeen = added;
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
        ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

float SettingsView::drawMidi(ImVec2 pos, float width)
{
    // One row per MIDI device - every port there is, and every one set up before that is not
    // plugged in now - with what the core does with its output and its input. The board and the
    // Evolver engine are found by name and need nothing here.
    ImVec2 at = pos;
    struct Device {
        std::string name;
        bool out = false, in = false, present = false;
    };
    std::vector<Device> list;
    const auto entry = [&](const std::string& name) -> Device& {
        for (Device& d : list)
            if (samePort(d.name, name)) return d;
        list.push_back({name});
        return list.back();
    };
    const auto own = [](const std::string& name) {
        std::string l = name;
        for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return l.find("twonk") != std::string::npos || l.find("groovecan") != std::string::npos || l.find("midi through") != std::string::npos;
    };
    for (const std::string& port : portsOut)
        if (!own(port)) { Device& d = entry(midiPortKey(port)); d.out = d.present = true; }
    for (const std::string& port : portsIn)
        if (!own(port)) { Device& d = entry(midiPortKey(port)); d.in = d.present = true; }
    for (int s = 0; s < MidiHub::maxDevices; ++s)   // set up before, not here now
        if (const std::string name = prefs.get(MidiHub::deviceKey(s)); !name.empty()) {
            Device& d = entry(name);
            d.out = d.out || prefs.get(MidiHub::deviceKey(s, ".out")) == "1";
            d.in = d.in || prefs.get(MidiHub::deviceKey(s, ".in")) == "1";
        }

    // a device's slot: found by its name, or the first free one when something is switched on
    const auto slotOf = [&](const std::string& name) {
        for (int s = 0; s < MidiHub::maxDevices; ++s)
            if (const std::string at = prefs.get(MidiHub::deviceKey(s)); !at.empty() && samePort(at, name)) return s;
        return -1;
    };
    const auto claim = [&](const std::string& name) {
        if (const int s = slotOf(name); s >= 0) return s;
        for (int s = 0; s < MidiHub::maxDevices; ++s)
            if (prefs.get(MidiHub::deviceKey(s)).empty()) {
                prefs.set(MidiHub::deviceKey(s), name);
                return s;
            }
        return -1;
    };
    const auto flag = [&](const std::string& name, const char* field) {
        const int s = slotOf(name);
        return s >= 0 && prefs.get(MidiHub::deviceKey(s, field)) == "1";
    };

    const float rowH = Theme::px(40.0f), gap = Theme::px(6.0f);
    const float bw = Theme::px(118.0f);
    const float inX = at.x + width - 4.0f * bw - 3.0f * gap;      // IN: ENABLED, CONTROL, CLOCK IN, PLAY
    const float outX = inX - Theme::px(28.0f) - 2.0f * bw - gap;   // OUT: ENABLED, CLOCK
    const ImU32 label = Theme::ink(Theme::labelAlpha);
    widgets::textLeft(at, ImVec2(outX, at.y + Theme::px(22.0f)), "DEVICE", Theme::px(12.0f), label);
    widgets::textLeft(ImVec2(outX, at.y), ImVec2(inX, at.y + Theme::px(22.0f)), "OUT", Theme::px(12.0f), label);
    widgets::textLeft(ImVec2(inX, at.y), ImVec2(at.x + width, at.y + Theme::px(22.0f)), "IN", Theme::px(12.0f), label);
    at.y += Theme::px(26.0f);
    if (list.empty()) {
        note(at, width, "No MIDI devices found. Plug one in: it appears here by itself.");
        return at.y;
    }
    bool changed = false;
    // NAME: a device's own name, typed on the keyboard, in place of the list
    if (!renaming.empty()) {
        widgets::textLeft(at, ImVec2(at.x + width, at.y + Theme::px(24.0f)), ("NAME FOR  " + MidiHub::displayName(renaming)).c_str(), Theme::px(14.0f),
                          Theme::ink(Theme::textAlpha));
        at.y += Theme::px(30.0f);
        const float kw = std::min(width, Theme::px(560.0f)), kh = Theme::px(330.0f);
        const int done = widgets::textKeyboard(at, ImVec2(kw, kh), renameText);   // ENTER, ESC
        const float bx = at.x + kw + Theme::px(16.0f), bwide = Theme::px(150.0f), bh = Theme::px(44.0f);
        const auto finish = [&](const std::string& name) {
            const int s = claim(renaming);
            if (s >= 0) prefs.set(MidiHub::deviceKey(s, ".name"), name), changed = true;
            renaming.clear();
        };
        ImGui::SetCursorScreenPos(ImVec2(bx, at.y));
        if (widgets::button("rsave", "SAVE", ImVec2(bwide, bh), true) || done > 0) {
            std::string name = renameText;
            for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            finish(name);
        }
        ImGui::SetCursorScreenPos(ImVec2(bx, at.y + bh + Theme::px(8.0f)));
        if (widgets::button("rdefault", "DEFAULT", ImVec2(bwide, bh))) finish("");
        ImGui::SetCursorScreenPos(ImVec2(bx, at.y + 2.0f * (bh + Theme::px(8.0f))));
        if (widgets::button("rcancel", "CANCEL", ImVec2(bwide, bh)) || done < 0) renaming.clear();
        at.y += kh + Theme::px(8.0f);
        if (changed && hooks.midiDevicesChanged)
            hooks.midiDevicesChanged();
        return at.y;
    }
    const std::string clockIn = prefs.get(MidiHub::clockInKey);
    for (std::size_t i = 0; i < list.size(); ++i) {
        const Device& d = list[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + width, at.y + rowH), Theme::ink(Theme::idleAlpha * 0.5f), Theme::px(4.0f));
        // its own name if it has one, else the port's, shortened; NAME sets one
        const int slot = slotOf(d.name);
        const std::string custom = slot >= 0 ? prefs.get(MidiHub::deviceKey(slot, ".name")) : std::string();
        std::string shown = custom.empty() ? MidiHub::displayName(d.name) : custom + "  (" + MidiHub::displayName(d.name) + ")";
        if (!d.present) shown += "   (not connected)";
        const float nameW = Theme::px(84.0f);
        const float nameX = outX - Theme::px(20.0f) - nameW;
        widgets::textLeft(ImVec2(at.x + Theme::px(10.0f), at.y), ImVec2(nameX - gap, at.y + rowH), shown.c_str(), Theme::px(14.0f),
                          Theme::ink(d.present ? Theme::textAlpha : Theme::labelAlpha));
        ImGui::SetCursorScreenPos(ImVec2(nameX, at.y + Theme::px(3.0f)));
        if (widgets::button("name", "NAME", ImVec2(nameW, rowH - Theme::px(6.0f)), !custom.empty())) {
            renaming = d.name;
            renameText = custom;
            for (char& c : renameText) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        const auto toggle = [&](const char* id, const char* text, float x, const char* field, bool enabled) {
            const bool on = flag(d.name, field);
            ImGui::SetCursorScreenPos(ImVec2(x, at.y + Theme::px(3.0f)));
            if (widgets::button(id, text, ImVec2(bw, rowH - Theme::px(6.0f)), on && enabled, !enabled) && enabled) {
                const int s = claim(d.name);
                if (s >= 0) prefs.set(MidiHub::deviceKey(s, field), on ? "" : "1"), changed = true;
            }
        };
        if (d.out) {
            const bool outOn = flag(d.name, ".out");
            toggle("out", "ENABLED", outX, ".out", true);
            toggle("clock", "CLOCK OUT", outX + bw + gap, ".clock", outOn);
        }
        if (d.in) {
            const bool inOn = flag(d.name, ".in");
            toggle("in", "ENABLED", inX, ".in", true);
            toggle("control", "CONTROL", inX + bw + gap, ".control", inOn);
            // CLOCK IN: one device at most - picking another moves it
            const bool isClock = !clockIn.empty() && samePort(clockIn, d.name);
            ImGui::SetCursorScreenPos(ImVec2(inX + 2.0f * (bw + gap), at.y + Theme::px(3.0f)));
            if (widgets::button("clockin", "CLOCK IN", ImVec2(bw, rowH - Theme::px(6.0f)), isClock && inOn, !inOn) && inOn) {
                prefs.set(MidiHub::clockInKey, isClock ? "" : d.name);
                changed = true;
            }
            // PLAY: its notes play the instrument on screen (LivePlay) - on, unless it is one of
            // the modules, until switched
            const int ps = slotOf(d.name);
            const std::string playPref = ps >= 0 ? prefs.get(MidiHub::deviceKey(ps, ".play")) : std::string();
            const bool playOn = playPref.empty() ? !LivePlay::modulePort(d.name) : playPref == "1";
            ImGui::SetCursorScreenPos(ImVec2(inX + 3.0f * (bw + gap), at.y + Theme::px(3.0f)));
            if (widgets::button("play", "PLAY", ImVec2(bw, rowH - Theme::px(6.0f)), playOn)) {
                const int s = claim(d.name);
                if (s >= 0) prefs.set(MidiHub::deviceKey(s, ".play"), playOn ? "0" : "1"), changed = true;
            }
        }
        ImGui::PopID();
        at.y += rowH + Theme::px(4.0f);
    }
    // the clock for all of them at once, and while the transport is stopped
    at.y += Theme::px(8.0f);
    {
        const float bwide = Theme::px(230.0f), bh = Theme::px(36.0f);
        bool all = true, any = false;
        for (const Device& d : list)
            if (d.out && flag(d.name, ".out")) { any = true; all = all && flag(d.name, ".clock"); }
        ImGui::SetCursorScreenPos(at);
        if (widgets::button("allclock", all && any ? "CLOCK OUT: ALL ON" : "CLOCK OUT TO ALL", ImVec2(bwide, bh), all && any, !any) && any) {
            for (const Device& d : list)
                if (d.out && flag(d.name, ".out")) {
                    const int s = claim(d.name);
                    if (s >= 0) prefs.set(MidiHub::deviceKey(s, ".clock"), all ? "" : "1");
                }
            changed = true;
        }
        const bool stopped = prefs.get("midi.clockstopped", "1") == "1";
        ImGui::SetCursorScreenPos(ImVec2(at.x + bwide + Theme::px(10.0f), at.y));
        if (widgets::button("clockstopped", "CLOCK WHILE STOPPED", ImVec2(bwide, bh), stopped)) prefs.set("midi.clockstopped", stopped ? "0" : "1");
        at.y += bh + Theme::px(8.0f);
    }
    if (hooks.midiClockState) {   // what is really going out, not only what is switched on
        widgets::textLeft(at, ImVec2(at.x + width, at.y + Theme::px(22.0f)), ("CLOCK NOW: " + hooks.midiClockState()).c_str(), Theme::px(13.0f),
                          Theme::ink(Theme::textAlpha));
        at.y += Theme::px(28.0f);
    }
    if (hooks.midiClockInState) {
        widgets::textLeft(at, ImVec2(at.x + width, at.y + Theme::px(22.0f)), ("CLOCK IN: " + hooks.midiClockInState()).c_str(), Theme::px(13.0f),
                          Theme::ink(Theme::textAlpha));
        at.y += Theme::px(28.0f);
    }
    if (changed && hooks.midiDevicesChanged)
        hooks.midiDevicesChanged();
    note(at, width, "OUT ENABLED: in every MIDI OUT list (tracks, 303s, ROLL, 1601, CTRLR).  CLOCK OUT: it gets the transport's MIDI clock.");
    note(at, width, "The clock is timed to the audio: START (or SONG POSITION + CONTINUE, on the next 16th) when that beat is heard. A port the Evolver link clocks is not clocked twice.");
    note(at, width, "IN ENABLED: the core listens to it.  CONTROL: its controllers move mapped parameters.  CLOCK IN: the one device whose clock SYNC MIDI follows.  PLAY: its notes, bend and mod wheel play the instrument on screen.");
    note(at, width, "The odyssey board (ODDY) and the Evolver engine on the Teensy are found by name.");
    return at.y;
}

void SettingsView::drawControl(ImVec2 pos, float width)
{
    probe.want();
    const ControlProbe::Snapshot s = probe.snapshot();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float lineH = Theme::px(23.0f);
    const float labelW = Theme::px(96.0f);
    const float font = Theme::px(12.0f);
    char text[160];

    // Two columns: what the panel, the bus and the ADS1115 do on the left, the precision
    // hat's eight inputs on the right. The view is wider than the other tabs use.
    const float gap = Theme::px(16.0f);
    const float colW = (width - gap) * 0.5f;
    ImVec2 at = pos;
    float right = pos.x + colW;

    const auto line = [&](const char* label, const std::string& value, bool good) {
        widgets::textLeft(at, ImVec2(at.x + labelW, at.y + lineH), label, font, Theme::ink(Theme::labelAlpha));
        widgets::textLeft(ImVec2(at.x + labelW, at.y), ImVec2(right, at.y + lineH), value.c_str(), font,
                          Theme::ink(good ? Theme::textAlpha : Theme::outlineAlpha));
        at.y += lineH;
    };
    const auto bar = [&](const char* label, float fraction, const std::string& value, bool warn) {
        const float valueW = Theme::px(118.0f);
        const float barW = right - at.x - labelW - valueW - Theme::px(8.0f);
        const ImVec2 min(at.x + labelW, at.y + Theme::px(6.0f));
        const ImVec2 max(min.x + barW, at.y + lineH - Theme::px(6.0f));
        widgets::textLeft(at, ImVec2(at.x + labelW, at.y + lineH), label, font, Theme::ink(Theme::labelAlpha));
        draw->AddRectFilled(min, max, Theme::ink(Theme::idleAlpha), Theme::px(4.0f));
        draw->AddRectFilled(min, ImVec2(min.x + barW * std::clamp(fraction, 0.0f, 1.0f), max.y),
                            warn ? Theme::accent(0.9f) : Theme::ink(Theme::enabledAlpha), Theme::px(4.0f));
        widgets::textLeft(ImVec2(max.x + Theme::px(8.0f), at.y), ImVec2(right, at.y + lineH), value.c_str(), font,
                          Theme::ink(warn ? Theme::textAlpha : Theme::labelAlpha));
        at.y += lineH;
    };
    const auto space = [&] { at.y += Theme::px(5.0f); };
    // An analogue input with its usable range: the reading across the converter's span,
    // ticks where the range starts and ends, the volts and where they sit in the range, and
    // MIN / MAX to take the range's ends from the control as it is now, R to forget them.
    const auto calibrated = [&](const char* label, const std::string& input, double volts, double fullScale, bool clipped) {
        const float buttonW = Theme::px(30.0f);
        const float buttonsW = 3.0f * buttonW + 2.0f * Theme::px(3.0f);
        const float valueW = Theme::px(92.0f);
        const float barW = right - at.x - labelW - valueW - buttonsW - Theme::px(12.0f);
        const ImVec2 min(at.x + labelW, at.y + Theme::px(6.0f));
        const ImVec2 max(min.x + barW, at.y + lineH - Theme::px(6.0f));
        widgets::textLeft(at, ImVec2(at.x + labelW, at.y + lineH), label, font, Theme::ink(Theme::labelAlpha));
        draw->AddRectFilled(min, max, Theme::ink(Theme::idleAlpha), Theme::px(4.0f));
        const float f = fullScale > 0.0 ? static_cast<float>(std::clamp(volts / fullScale, 0.0, 1.0)) : 0.0f;
        draw->AddRectFilled(min, ImVec2(min.x + barW * f, max.y), clipped ? Theme::accent(0.9f) : Theme::ink(Theme::enabledAlpha),
                            Theme::px(4.0f));
        const auto [lo, hi] = calibration.range(input, fullScale);
        if (calibration.isSet(input)) {
            for (const double edge : {lo, hi}) {
                const float x = min.x + barW * static_cast<float>(std::clamp(edge / fullScale, 0.0, 1.0));
                draw->AddLine(ImVec2(x, min.y - Theme::px(3.0f)), ImVec2(x, max.y + Theme::px(3.0f)), Theme::accent(1.0f), Theme::px(2.0f));
            }
        }
        char value[32];
        std::snprintf(value, sizeof value, "%.3fV %3.0f%%", volts, static_cast<double>(calibration.normalize(input, volts, fullScale) * 100.0f));
        widgets::textLeft(ImVec2(max.x + Theme::px(6.0f), at.y), ImVec2(max.x + Theme::px(6.0f) + valueW, at.y + lineH), value,
                          font, Theme::ink(clipped ? Theme::textAlpha : Theme::labelAlpha));
        float bx = right - buttonsW;
        ImGui::PushID(input.c_str());
        const ImVec2 buttonSize(buttonW, lineH - Theme::px(2.0f));
        ImGui::SetCursorScreenPos(ImVec2(bx, at.y + Theme::px(1.0f)));
        if (widgets::button("min", "MIN", buttonSize))
            calibration.setMin(input, volts, fullScale);
        bx += buttonW + Theme::px(3.0f);
        ImGui::SetCursorScreenPos(ImVec2(bx, at.y + Theme::px(1.0f)));
        if (widgets::button("max", "MAX", buttonSize))
            calibration.setMax(input, volts, fullScale);
        bx += buttonW + Theme::px(3.0f);
        ImGui::SetCursorScreenPos(ImVec2(bx, at.y + Theme::px(1.0f)));
        if (widgets::button("reset", "R", buttonSize, false, !calibration.isSet(input)))
            calibration.reset(input);
        ImGui::PopID();
        at.y += lineH;
    };

    if (!s.scanned) {
        line("", "LOOKING...", false);
        return;
    }

    // --- left: the touch panel ---------------------------------------------------------
    line("TOUCH", s.touch.empty() ? "NOT FOUND" : s.touch.front().name + " (" + s.touch.front().handler + ")",
         !s.touch.empty());
    if (hooks.touch) {
        const TouchSeen t = hooks.touch();
        if (t.secondsAgo < 0.0)
            std::snprintf(text, sizeof text, "no touches yet");
        else
            std::snprintf(text, sizeof text, "WORKING  %d touches, last %.0f s ago", t.touches, t.secondsAgo);
        line("", text, t.secondsAgo >= 0.0);
    }
    space();

    // --- the I2C bus -------------------------------------------------------------------
    if (!s.i2cOpen) {
        line("I2C 1", "NOT AVAILABLE  " + s.i2cError, false);
    } else {
        std::string found;
        for (int a : s.i2cAddresses) {
            std::snprintf(text, sizeof text, "%s0x%02X", found.empty() ? "" : "  ", a);
            found += text;
        }
        line("I2C 1", found.empty() ? "nothing answering" : found, !found.empty());
    }
    space();

    // --- the NeoSlider -----------------------------------------------------------------
    if (s.neoPresent) {
        std::snprintf(text, sizeof text, "0x%02X  product %d%s", ControlProbe::neoSliderAddress, s.neoProduct,
                      s.neoProduct == 5295 ? " (NeoSlider)" : "");
        line("NEOSLIDER", text, true);
        std::snprintf(text, sizeof text, "%d / 1023", s.neoValue);
        bar("  SLIDER", static_cast<float>(s.neoValue) / 1023.0f, text, false);
    } else {
        std::snprintf(text, sizeof text, "NOT FOUND at 0x%02X", ControlProbe::neoSliderAddress);
        line("NEOSLIDER", text, false);
    }
    space();

    // --- the ADS1115: the joystick's three axes on A1..A3; A0 is free ---------------------
    if (!s.adcPresent) {
        line("ADS1115", "NO DRIVER (ti-ads1015 not bound)", false);
    } else {
        std::snprintf(text, sizeof text, "0x%02X %s", s.adcAddress, s.adcNode.c_str());
        line("ADS1115", text, true);
        // the converter's span: the driver starts at +-2.048 V, short of a 3.3 V joystick
        {
            constexpr int ranges = static_cast<int>(sizeof ControlProbe::adcRanges / sizeof ControlProbe::adcRanges[0]);
            int range = 2;
            for (int r = 0; r < ranges; ++r)
                if (std::fabs(ControlProbe::adcRanges[r] - s.adcFullScale) < 0.01) range = r;
            widgets::textLeft(at, ImVec2(at.x + labelW, at.y + lineH), "  RANGE", font, Theme::ink(Theme::labelAlpha));
            ImGui::SetCursorScreenPos(ImVec2(at.x + labelW, at.y + Theme::px(1.0f)));
            if (widgets::choice("adcrange", "ADS1115  ->  RANGE", range, ranges,
                                [](int r) {
                                    char t[24];
                                    std::snprintf(t, sizeof t, "+-%.3f V", ControlProbe::adcRanges[r]);
                                    return std::string(t);
                                },
                                ImVec2(Theme::px(150.0f), lineH - Theme::px(2.0f)))) {
                char value[16];
                std::snprintf(value, sizeof value, "%.3f", ControlProbe::adcRanges[range]);
                rangeError = ControlProbe::setAdcRange(ControlProbe::adcRanges[range]);
                if (rangeError.empty()) prefs.set(Prefs::adcRange, value);
            }
            at.y += lineH;
            if (!rangeError.empty())
                line("", "cannot set: " + rangeError, false);
        }
        for (int c = 0; c < ControlProbe::adcChannels; ++c) {
            const ControlProbe::AdcChannel& ch = s.adc[static_cast<std::size_t>(c)];
            const bool joystick = c >= ControlProbe::joystickFirst && c < ControlProbe::joystickFirst + 3;
            char label[16];
            std::snprintf(label, sizeof label, joystick ? "  JOY A%d" : "  A%d", c);
            calibrated(label, "ads.a" + std::to_string(c), ch.millivolts / 1000.0, s.adcFullScale, ch.clipped);
        }
    }

    // --- right: the precision AD/DA hat --------------------------------------------------
    at = ImVec2(pos.x + colW + gap, pos.y);
    right = at.x + colW;
    if (!s.hatPresent) {
        line("AD/DA HAT", s.hatError.empty() ? "NOT FOUND" : s.hatError, false);
    } else {
        line("ADS1256", "24-bit, 0..5 V, 1000 SPS, vs AINCOM", true);
        for (int c = 0; c < ControlProbe::hatChannels; ++c) {
            char label[16];
            std::snprintf(label, sizeof label, "  AD%d", c);
            calibrated(label, "hat.ad" + std::to_string(c), s.hatVolts[static_cast<std::size_t>(c)], 5.0,
                       s.hatClipped[static_cast<std::size_t>(c)]);
        }
    }
    space();
    // The DAC only takes writes, so there is nothing to read back from it - but its chip
    // select is worth watching: held by anything else, the ADC's traffic writes the DAC too.
    line("DAC8532", s.dacSelectTaken ? "select GPIO23 held by another driver!"
                                     : "2 outputs, write-only, select free",
         !s.dacSelectTaken);
}

void SettingsView::drawGpio(ImVec2 pos, ImVec2 size)
{
    const double now = ImGui::GetTime();
    if (now - gpioPolled >= 0.1) {   // ten times a second while shown
        gpioPolled = now;
        gpio.poll(now);
    }
    const GpioMonitor::Snapshot& s = gpio.snapshot();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float gap = Theme::px(3.0f);

    // the 40-pin header from above, the header at the top edge of the board: the even pins on
    // the outer row (top), the odd ones inside (bottom), pin 1 at the bottom left
    static const int gpioOfPin[41] = {-1, -1, -1, 2, -1, 3, -1, 4, 14, -1, 15, 17, 18, 27, -1, 22, 23, -1, 24, 10, -1,
                                      9, 25, 11, 8, -1, 7, 0, 1, 5, -1, 6, 12, 13, -1, 19, 16, 26, 20, -1, 21};
    const auto powerOf = [](int pin) -> const char* {
        if (pin == 1 || pin == 17) return "3V3";
        if (pin == 2 || pin == 4) return "5V";
        return "GND";
    };
    const float boxH = std::min(size.y * 0.62f, Theme::px(210.0f));
    const ImVec4 in = widgets::groupBox(pos, ImVec2(size.x, boxH),
                                        "RASPBERRY PI  -  40-pin header from above, pin 1 bottom left  (filled = HIGH)");
    const float cw = (in.z - in.x - 19.0f * gap) / 20.0f;
    const float numH = Theme::px(13.0f);
    const float ch = std::min(cw * 1.5f, (in.w - in.y - 2.0f * numH - gap - Theme::px(26.0f)) * 0.5f);
    const float rowTop = in.y + numH, rowBottom = rowTop + ch + gap;
    const ImU32 red = IM_COL32(200, 70, 60, 255), orange = IM_COL32(220, 150, 50, 255);
    for (int pin = 1; pin <= 40; ++pin) {
        const int col = (pin - 1) / 2;
        const bool top = pin % 2 == 0;
        const ImVec2 a(in.x + static_cast<float>(col) * (cw + gap), top ? rowTop : rowBottom);
        const ImVec2 b(a.x + cw, a.y + ch);
        char num[8];
        std::snprintf(num, sizeof num, "%d", pin);
        const float ny = top ? a.y - numH : b.y;
        widgets::textCentered(ImVec2(a.x, ny), ImVec2(b.x, ny + numH), num, Theme::px(9.5f), Theme::ink(Theme::labelAlpha));
        const int g = gpioOfPin[pin];
        const bool sel = gpioSelected == pin;
        if (g < 0) {   // power and ground
            const char* what = powerOf(pin);
            const ImU32 c = what[0] == 'G' ? Theme::ink(0.5f) : what[0] == '5' ? red : orange;
            dl->AddRectFilled(a, b, Theme::mix(Theme::background(), c, 0.25f), Theme::px(4.0f));
            widgets::textCentered(a, b, what, Theme::px(10.0f), c);
            continue;
        }
        const GpioMonitor::Pin& p = s.pins[static_cast<std::size_t>(g)];
        const bool known = s.pinsRead;
        dl->AddRectFilled(a, b, known && p.level ? Theme::accent(0.85f) : Theme::ink(Theme::idleAlpha), Theme::px(4.0f));
        dl->AddRect(a, b, sel ? Theme::ink(Theme::textAlpha) : Theme::ink(Theme::outlineAlpha), Theme::px(4.0f), sel ? Theme::px(2.0f) : 1.0f);
        const ImU32 txt = known && p.level ? Theme::onEnabled() : Theme::ink(Theme::textAlpha);
        char gn[12];
        std::snprintf(gn, sizeof gn, "%d", g);
        widgets::textCentered(ImVec2(a.x, a.y + ch * 0.08f), ImVec2(b.x, a.y + ch * 0.5f), gn, Theme::px(13.0f), txt);
        const char* alt = GpioMonitor::altName(g, p.function);
        const char* fn = alt[0] ? alt : GpioMonitor::functionName(p.function);
        widgets::textCentered(ImVec2(a.x, a.y + ch * 0.5f), ImVec2(b.x, a.y + ch * 0.92f), known ? fn : "-", Theme::px(8.5f),
                              known && p.level ? Theme::onEnabled() : Theme::ink(Theme::labelAlpha));
        if (p.used) dl->AddCircleFilled(ImVec2(b.x - Theme::px(4.0f), a.y + Theme::px(4.0f)), Theme::px(2.2f), Theme::ink(Theme::labelAlpha), 8);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(pin);
        if (ImGui::InvisibleButton("pin", ImVec2(cw, ch))) gpioSelected = sel ? -1 : pin;
        ImGui::PopID();
    }
    // the tapped pin, in words
    {
        std::string line;
        if (!s.pinsError.empty()) line = s.pinsError;
        else if (gpioSelected >= 1 && gpioSelected <= 40 && gpioOfPin[gpioSelected] >= 0) {
            const int g = gpioOfPin[gpioSelected];
            const GpioMonitor::Pin& p = s.pins[static_cast<std::size_t>(g)];
            const char* alt = GpioMonitor::altName(g, p.function);
            char t[200];
            std::snprintf(t, sizeof t, "GPIO%d  -  pin %d  -  %s%s%s  -  %s  -  %s", g, gpioSelected,
                          p.function == 0 ? "INPUT" : p.function == 1 ? "OUTPUT" : GpioMonitor::functionName(p.function),
                          alt[0] ? " " : "", alt, p.level ? "HIGH" : "LOW",
                          p.used ? (p.consumer.empty() ? "held (no name)" : ("held by " + p.consumer).c_str()) : "free");
            line = t;
        } else {
            line = "tap a pin for what holds it;  a dot = held by a driver or a program";
        }
        widgets::textLeft(ImVec2(in.x, rowBottom + ch + numH + Theme::px(2.0f)), ImVec2(in.z, rowBottom + ch + numH + Theme::px(22.0f)),
                          line.c_str(), Theme::px(12.0f), Theme::ink(s.pinsError.empty() ? Theme::textAlpha : Theme::outlineAlpha));
    }

    // the MCP23017s, side by side: port A over port B, A0/B0 at the left
    const float y0 = pos.y + boxH + Theme::px(14.0f);
    if (!s.i2cError.empty() || s.expanders.empty()) {
        const std::string t = !s.i2cError.empty() ? s.i2cError : "MCP23017: none answering at 0x20..0x27 on i2c-1";
        widgets::textLeft(ImVec2(pos.x, y0), ImVec2(pos.x + size.x, y0 + Theme::px(22.0f)), t.c_str(), Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    const int n = static_cast<int>(s.expanders.size());
    const float perRow = std::max(1.0f, std::floor(size.x / Theme::px(300.0f)));
    const float bw = (size.x - (perRow - 1.0f) * Theme::px(10.0f)) / perRow;
    const float bh = std::min(Theme::px(120.0f), pos.y + size.y - y0);
    for (int e = 0; e < n; ++e) {
        const GpioMonitor::Expander& x = s.expanders[static_cast<std::size_t>(e)];
        const float bx = pos.x + std::fmod(static_cast<float>(e), perRow) * (bw + Theme::px(10.0f));
        const float by = y0 + std::floor(static_cast<float>(e) / perRow) * (bh + Theme::px(10.0f));
        char title[64];
        std::snprintf(title, sizeof title, "MCP23017 @ 0x%02X", x.address);
        const ImVec4 b = widgets::groupBox(ImVec2(bx, by), ImVec2(bw, bh), title);
        const float lw = Theme::px(16.0f);
        const float ew = (b.z - b.x - lw - 7.0f * gap) / 8.0f;
        const float eh = std::min(ew * 1.1f, (b.w - b.y - gap) * 0.5f);
        for (int port = 0; port < 2; ++port) {
            const float ry = b.y + static_cast<float>(port) * (eh + gap);
            widgets::textCentered(ImVec2(b.x, ry), ImVec2(b.x + lw, ry + eh), port == 0 ? "A" : "B", Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
            for (int i = 0; i < 8; ++i) {
                const int bit = port * 8 + i;
                const bool input = (x.inputs >> bit) & 1u, high = (x.levels >> bit) & 1u;
                const ImVec2 a(b.x + lw + static_cast<float>(i) * (ew + gap), ry), c(a.x + ew, ry + eh);
                dl->AddRectFilled(a, c, high ? Theme::accent(0.85f) : Theme::ink(Theme::idleAlpha), Theme::px(4.0f));
                dl->AddRect(a, c, Theme::ink(Theme::outlineAlpha), Theme::px(4.0f));
                char t[12];
                std::snprintf(t, sizeof t, "%d", i);
                widgets::textCentered(ImVec2(a.x, a.y + eh * 0.05f), ImVec2(c.x, a.y + eh * 0.55f), t, Theme::px(12.0f),
                                      high ? Theme::onEnabled() : Theme::ink(Theme::textAlpha));
                widgets::textCentered(ImVec2(a.x, a.y + eh * 0.5f), ImVec2(c.x, a.y + eh * 0.95f), input ? "IN" : "OUT", Theme::px(8.5f),
                                      high ? Theme::onEnabled() : Theme::ink(Theme::labelAlpha));
            }
        }
    }
}

void SettingsView::drawLocations(ImVec2 pos, float width)
{
    ImVec2 at = pos;
    const std::string missing = hooks.missingMediaDir ? hooks.missingMediaDir() : std::string();
    const std::string inUse = hooks.sessionsDir ? hooks.sessionsDir() : std::string();
    const std::string current = missing.empty() ? inUse : missing;   // the choice, shown even while its drive is away
    const std::string fallback = hooks.defaultSessionsDir ? hooks.defaultSessionsDir() : std::string();

    std::vector<std::string> options{"APP DATA FOLDER"};
    int index = 0;
    for (std::size_t i = 0; i < folders.size(); ++i) {
        options.push_back(folders[i]);
        if (folders[i] == current) index = static_cast<int>(i) + 1;
    }
    if (index == 0 && !current.empty() && current != fallback) {   // a folder whose drive is not mounted now
        options.push_back(current);
        index = static_cast<int>(options.size()) - 1;
    }
    if (row(at, width, "MEDIA", "MEDIA STORAGE", index, options) && hooks.setSessionsDir)
        hooks.setSessionsDir(index == 0 ? std::string() : options[static_cast<std::size_t>(index)]);
    if (!missing.empty())
        note(at, width, "The drive is not there - using " + (inUse.empty() ? std::string("no storage") : inUse) + " until it is back");
    else
        note(at, width, current.empty() ? "No storage" : current);
    note(at, width, "Sessions, autosaves, loops, saved racks and drum packs; sample packs too when deployed there (packs and drum packs from the next start)");
    at.y += Theme::px(8.0f);

    int plugins = 0;
    row(at, width, "PLUGINS", "PLUGINS FOLDER", plugins, {"LATER"}, false);
}

void SettingsView::drawUi(ImVec2 pos, float width)
{
    ImVec2 at = pos;
    int theme = Theme::isDark() ? 1 : 0;
    if (row(at, width, "THEME", "THEME", theme, {"LIGHT", "DARK"})) {
        Theme::setDark(theme == 1);
        prefs.set(Prefs::theme, theme == 1 ? "dark" : "light");
    }

    if (hooks.fonts) {
        std::vector<std::string> names;
        int font = 0;
        const std::string chosen = prefs.get(Prefs::font, "Roboto-Medium.ttf");   // what the app loads by default
        for (std::size_t i = 0; i < fontFiles.size(); ++i) {
            names.push_back(fs::path(fontFiles[i]).stem().string());
            if (fontFiles[i] == chosen) font = static_cast<int>(i);
        }
        if (!names.empty() && row(at, width, "FONT", "FONT", font, names)) {
            prefs.set(Prefs::font, fontFiles[static_cast<std::size_t>(font)]);
            hooks.setFont(fontFiles[static_cast<std::size_t>(font)]);
        }
    }

    int names = widgets::keyboardNoteNames ? 1 : 0;
    if (row(at, width, "KEYBOARD", "NOTE NAMES", names, {"C ONLY", "ALL KEYS"})) {
        widgets::keyboardNoteNames = names == 1;
        prefs.set(Prefs::keyNames, names == 1 ? "1" : "0");
    }
    note(at, width, "The music keyboards: a name on every key, or only on the Cs");

    // the top bar's blocks, a switch each
    const float rowH = Theme::px(34.0f), labelW = Theme::px(150.0f), gap = Theme::px(6.0f);
    widgets::textLeft(at, ImVec2(at.x + labelW, at.y + rowH), "TOP BAR", Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
    const float w = (width - labelW - gap * static_cast<float>(TransportBar::blockCount - 1)) / static_cast<float>(TransportBar::blockCount);
    for (int b = 0; b < TransportBar::blockCount; ++b) {
        const TransportBar::BlockInfo& info = TransportBar::blockInfo(b);
        bool& shown = TransportBar::blockShown[static_cast<std::size_t>(b)];
        const ImVec2 p0(at.x + labelW + static_cast<float>(b) * (w + gap), at.y);
        ImGui::SetCursorScreenPos(p0);
        ImGui::PushID(b);
        if (widgets::button("bar", info.name, ImVec2(w, rowH), shown)) {
            shown = !shown;
            prefs.set(std::string(Prefs::barBlock) + info.key, shown ? "" : "0");
        }
        ImGui::PopID();
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p0.x + Theme::px(4), p0.y + rowH - Theme::px(5)),
                                                  ImVec2(p0.x + w - Theme::px(4), p0.y + rowH - Theme::px(2)), info.back);
    }
    at.y += rowH + Theme::px(8.0f);
    note(at, width, "The blocks at the top of the screen: which are shown (LIVE only while streaming)");
}
