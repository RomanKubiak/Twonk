#include "SettingsView.hpp"

#include "MidiNames.hpp"
#include "OdysseyLink.hpp"
#include "Prefs.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <utility>

namespace fs = std::filesystem;

namespace {

constexpr const char* tabNames[] = {"AUDIO", "MIDI", "LOCATIONS", "UI"};
constexpr int tabCount = 4;

/// Where a stored port name sits in @p ports, or -1. Saved names carry no ALSA numbers.
int indexOfPort(const std::vector<std::string>& ports, const std::string& saved)
{
    if (saved.empty())
        return -1;
    for (std::size_t i = 0; i < ports.size(); ++i)
        if (samePort(ports[i], saved))
            return static_cast<int>(i);
    return -1;
}

/// A list with a first entry meaning "none of these", then the ports by their stable names.
std::vector<std::string> withFirst(const char* first, const std::vector<std::string>& ports)
{
    std::vector<std::string> out{first};
    for (const std::string& port : ports)
        out.push_back(midiPortKey(port));
    return out;
}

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

SettingsView::SettingsView(Engine& engine, OdysseyLink& odyssey, Prefs& prefs)
    : engine(engine)
    , odyssey(odyssey)
    , prefs(prefs)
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
        folders.push_back((fs::path(drive) / "groovecan").string() + "/");
    fontFiles = hooks.fonts ? hooks.fonts() : std::vector<std::string>{};
    loaded = true;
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
    const float width = std::min(inner, Theme::px(640.0f));
    switch (tab) {
        case Tab::audio: drawAudio(body, width); break;
        case Tab::midi: drawMidi(body, width); break;
        case Tab::locations: drawLocations(body, width); break;
        case Tab::ui: drawUi(body, width); break;
    }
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
    note(at, width, "The input feeds the meters and the input modulation.");
}

void SettingsView::drawMidi(ImVec2 pos, float width)
{
    ImVec2 at = pos;

    int ctlOut = engine.currentMidiPort() + 1;
    if (row(at, width, "CONTROL OUT", "CONTROL MIDI OUTPUT", ctlOut, withFirst("NONE", controlOut)))
        engine.setMidiPort(ctlOut - 1);

    if (hooks.midiInput) {
        int ctlIn = indexOfPort(controlIn, hooks.midiInput()) + 1;
        if (row(at, width, "CONTROL IN", "CONTROL MIDI INPUT", ctlIn, withFirst("VIRTUAL PORT", controlIn)))
            hooks.setMidiInput(ctlIn > 0 ? midiPortKey(controlIn[static_cast<std::size_t>(ctlIn - 1)]) : std::string());
    }
    at.y += Theme::px(8.0f);

    // The synth board: found by name unless a port is chosen. Notes and parameters go
    // out on one port, telemetry comes back on the other.
    int odyOut = indexOfPort(portsOut, prefs.get(Prefs::odysseyOut)) + 1;
    int odyIn = indexOfPort(portsIn, prefs.get(Prefs::odysseyIn)) + 1;
    bool odyChanged = row(at, width, "ODYSSEY OUT", "ODYSSEY  ->  OUTPUT", odyOut, withFirst("AUTO", portsOut));
    odyChanged = row(at, width, "ODYSSEY IN", "ODYSSEY  ->  INPUT", odyIn, withFirst("AUTO", portsIn)) || odyChanged;
    if (odyChanged) {
        const std::string chosenOut = odyOut > 0 ? midiPortKey(portsOut[static_cast<std::size_t>(odyOut - 1)]) : "";
        const std::string chosenIn = odyIn > 0 ? midiPortKey(portsIn[static_cast<std::size_t>(odyIn - 1)]) : "";
        prefs.set(Prefs::odysseyOut, chosenOut);
        prefs.set(Prefs::odysseyIn, chosenIn);
        odyssey.choosePorts(chosenOut, chosenIn);
    }
    note(at, width, odyssey.isOpen() ? "Connected: " + midiPortKey(odyssey.portName()) : "Not connected");
    at.y += Theme::px(8.0f);

    // Kept now so the Evolver engine finds its ports when it arrives.
    int evoOut = indexOfPort(portsOut, prefs.get(Prefs::evolverOut)) + 1;
    if (row(at, width, "EVOLVER OUT", "EVOLVER  ->  OUTPUT", evoOut, withFirst("NONE", portsOut)))
        prefs.set(Prefs::evolverOut, evoOut > 0 ? midiPortKey(portsOut[static_cast<std::size_t>(evoOut - 1)]) : "");
    int evoIn = indexOfPort(portsIn, prefs.get(Prefs::evolverIn)) + 1;
    if (row(at, width, "EVOLVER IN", "EVOLVER  ->  INPUT", evoIn, withFirst("NONE", portsIn)))
        prefs.set(Prefs::evolverIn, evoIn > 0 ? midiPortKey(portsIn[static_cast<std::size_t>(evoIn - 1)]) : "");
    note(at, width, "Saved for the Evolver engine; nothing uses them yet.");
}

void SettingsView::drawLocations(ImVec2 pos, float width)
{
    ImVec2 at = pos;
    const std::string current = hooks.sessionsDir ? hooks.sessionsDir() : std::string();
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
    if (row(at, width, "SESSIONS", "SESSIONS FOLDER", index, options) && hooks.setSessionsDir)
        hooks.setSessionsDir(index == 0 ? std::string() : options[static_cast<std::size_t>(index)]);
    note(at, width, current.empty() ? "No storage" : current);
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
}
