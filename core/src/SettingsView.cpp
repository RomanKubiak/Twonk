#include "SettingsView.hpp"

#include "EvolverLink.hpp"

#include "MidiHub.hpp"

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

constexpr const char* tabNames[] = {"AUDIO", "MIDI", "CONTROL", "LOCATIONS", "UI", "MOD"};
constexpr int tabCount = 6;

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
        case Tab::midi: {
            // more rows than fit: they scroll, with the wide bar the other panels use
            const float bar = Theme::px(28.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, bar);
            ImGui::SetCursorScreenPos(body);
            ImGui::BeginChild("midirows", ImVec2(inner, pos.y + size.y - body.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
            const ImVec2 top = ImGui::GetCursorScreenPos();
            const float bottom = drawMidi(top, std::min(width, inner - bar - Theme::px(8.0f)));
            ImGui::SetCursorScreenPos(top);
            ImGui::Dummy(ImVec2(inner - bar, bottom - top.y + Theme::px(8.0f)));
            // a drag on the empty space scrolls it, as the track list does
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
                ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
            ImGui::EndChild();
            ImGui::PopStyleVar();
            break;
        }
        case Tab::control: drawControl(body, inner); break;   // two columns: the whole width
        case Tab::locations: drawLocations(body, width); break;
        case Tab::ui: drawUi(body, width); break;
        case Tab::mod:
            if (modView)
                modView->draw(ImVec2(pos.x, body.y), ImVec2(size.x, pos.y + size.y - body.y));
            break;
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

float SettingsView::drawMidi(ImVec2 pos, float width)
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
    note(at, width, "Tracks with MIDI OUT on EVO play here (found by name when NONE).");
    at.y += Theme::px(8.0f);

    // The EVO panel's four units: the Teensy's two instances (its USB MIDI ports 1 and 2,
    // found by name when AUTO), and two external Evolvers on any port. Each is a port pair,
    // since an Evolver's SysEx carries no channel.
    bool evoChanged = false;
    for (int u = 0; u < EvolverLink::unitCount; ++u) {
        const bool autoFind = EvolverLink::automatic(u);
        const std::string name = std::string("EVO ") + EvolverLink::unitName(u);
        ImGui::PushID(1000 + u);
        int out = indexOfPort(portsOut, prefs.get(EvolverLink::outKey(u))) + 1;
        if (row(at, width, (name + " OUT").c_str(), (name + "  ->  OUTPUT").c_str(), out, withFirst(autoFind ? "AUTO" : "NONE", portsOut))) {
            prefs.set(EvolverLink::outKey(u), out > 0 ? midiPortKey(portsOut[static_cast<std::size_t>(out - 1)]) : "");
            evoChanged = true;
        }
        int in = indexOfPort(portsIn, prefs.get(EvolverLink::inKey(u))) + 1;
        if (row(at, width, (name + " IN").c_str(), (name + "  ->  INPUT").c_str(), in, withFirst(autoFind ? "AUTO" : "NONE", portsIn))) {
            prefs.set(EvolverLink::inKey(u), in > 0 ? midiPortKey(portsIn[static_cast<std::size_t>(in - 1)]) : "");
            evoChanged = true;
        }
        ImGui::PopID();
    }
    if (evoChanged && hooks.evolverPortsChanged)
        hooks.evolverPortsChanged();
    note(at, width, "EVO A and B: the Teensy's ports 1 and 2. C and D: any Evolver, parameters as SysEx both ways.");
    at.y += Theme::px(8.0f);

    // the external synths the tracks' MIDI OUT can name: a port each
    bool changed = false;
    for (int d = MidiHub::extA; d <= MidiHub::extD; ++d) {
        int chosen = indexOfPort(portsOut, prefs.get(MidiHub::prefsKey(d))) + 1;
        const std::string label = MidiHub::destinationName(d);
        ImGui::PushID(d);
        if (row(at, width, label.c_str(), (label + "  ->  OUTPUT").c_str(), chosen, withFirst("NONE", portsOut))) {
            prefs.set(MidiHub::prefsKey(d), chosen > 0 ? midiPortKey(portsOut[static_cast<std::size_t>(chosen - 1)]) : "");
            changed = true;
        }
        ImGui::PopID();
    }
    if (changed && hooks.midiDestinationsChanged)
        hooks.midiDestinationsChanged();
    note(at, width, "Where tracks with MIDI OUT on EXT A-D send their notes.");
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
