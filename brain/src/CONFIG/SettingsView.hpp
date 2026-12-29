#pragma once

#include "CONTROL/AdcCalibration.hpp"
#include "CONTROL/ControlProbe.hpp"
#include "CONTROL/ControllersPanel.hpp"
#include "CONTROL/GpioMonitor.hpp"
#include "MIDI/MidiMonitor.hpp"
#include "MIDI/MidiPortWatch.hpp"
#include "AUDIO/Engine.hpp"
#include "UI/View.hpp"

#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

/// @file SettingsView.hpp
/// @brief The CONFIG page and what it changes in the App.

class OdysseyLink;
class Prefs;

/// @brief Settings screen, in eight tabs: AUDIO, MIDI, CONTROL, LOCATIONS, UI, MOD, NETWORK and CELLS.
///
/// Every multi-way setting is a "- name +" choice whose name opens a scrolling list, the
/// same control as everywhere else. Device and port lists are read when a tab is shown
/// and on REFRESH, not every frame, since asking ALSA is slow on the Pi.
class SettingsView : public View {
public:
    /// @brief What the App has seen of the touch panel.
    struct TouchSeen {
        int devices = 0;            ///< touch devices SDL has
        std::string name;           ///< the first one's name, as SDL has it
        int touches = 0;            ///< fingers down since start
        double secondsAgo = -1.0;   ///< since the last one; negative = none yet
        /// @brief Where the last touch was, across the screen, 0..1.
        float x = 0.0f, y = 0.0f;   ///< and down it, 0..1
    };

    /// @brief What the screen changes that belongs to the App rather than to a part it holds.
    struct Hooks {
        std::function<std::vector<std::string>()> midiInputs;        ///< control input ports
        std::function<std::string()> midiInput;                      ///< the one listened to, "" = virtual
        std::function<void(const std::string&)> setMidiInput;        ///< listen to a port, "" = virtual
        std::function<std::vector<std::string>()> fonts;             ///< font files shipped in fonts/
        std::function<void(const std::string&)> setFont;             ///< use one, "" = the default
        std::function<std::string()> defaultSessionsDir;             ///< the app's data folder
        std::function<std::string()> sessionsDir;                    ///< where sessions are kept now
        std::function<void(const std::string&)> setSessionsDir;      ///< move them, "" = the default
        std::function<std::string()> missingMediaDir;                ///< the media folder chosen whose drive is not there, or ""
        std::function<TouchSeen()> touch;                            ///< the touch panel as the App sees it
        std::function<void()> midiDestinationsChanged;               ///< an EXT port was chosen: reconnect
        std::function<void()> evolverPortsChanged;                   ///< an EVO unit's port was chosen: reconnect
        std::function<void()> midiDevicesChanged;                    ///< a device's IN or OUT was switched
        std::function<std::string()> midiClockState;                 ///< where the MIDI clock goes now, in a line
        std::function<std::string()> midiClockInState;               ///< the clock coming in, in a line
    };

    /// @brief Construct over the parts it configures (not owned; must outlive the view).
    SettingsView(Engine& engine, OdysseyLink& odyssey, Prefs& prefs, ControlProbe& probe, AdcCalibration& calibration);
    /// @brief The US-16x08, for what each input pair is and their levels (not owned).
    void setTascam(const class Tascam* t) { tascam = t; }

    /// @brief Give it the App's side of things. Call before the first draw.
    void attach(Hooks hooks);

    /// @brief A MIDI device was plugged in or out: said in the monitor, and the device list with it.
    void midiPortChanged(const MidiPortWatch::Event& event);

    /// @brief Show tab @p index: 0 AUDIO, 1 MIDI, 2 CONTROL, 3 LOCATIONS, 4 UI, 5 MOD.
    void setTab(int index);
    int currentTab() const { return static_cast<int>(tab); }   ///< the tab showing
    /// @brief The MOD screen, shown as the MOD tab until the second display takes it (not owned).
    void setModView(View* view) { modView = view; }
    /// @brief CONTROL > BLUETOOTH's parts (not owned).
    void setControllers(class Bluetooth* b, const BtPads* p) { bluetooth = b, controllers.attach(b, p); }
    /// @brief The Bluetooth headphones, for AUDIO and CONTROL > BLUETOOTH (not owned).
    void setHeadphones(class BtHeadphones* h) { headphones = h, controllers.setHeadphones(h); }
    /// @brief What CONFIG > NETWORK draws.
    void setNetwork(class Network* n) { network = n; }
    /// @brief The Stardust link, for the AUDIO tab's status and RESET.
    void setCells(class CellRack* r) { cells = r; }

    const char* name() const override { return "CONFIG"; }
    const char* alias() const override { return "settings"; }   ///< what --view and the scripts call it
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    enum class Tab { audio, midi, control, locations, ui, mod, network, cells };
    View* modView = nullptr;   ///< See @ref setModView.
    class Network* network = nullptr;   ///< See @ref setNetwork.
    class CellRack* cells = nullptr;   ///< See @ref setCells.

    void refresh();                                   ///< @brief Re-read the device, port and folder lists.
    void drawAudio(ImVec2 pos, float width);
    float drawMidi(ImVec2 pos, float width);   ///< @return the y below its last row
    /// @brief The MIDI monitor beside the devices: every input's messages, decoded.
    void drawMonitor(ImVec2 pos, ImVec2 size);
    void drawControl(ImVec2 pos, float width);
    /// @brief CONTROL > GPIO: the Pi's 40-pin header as on the board, and the MCP23017s found.
    void drawGpio(ImVec2 pos, ImVec2 size);
    void drawLocations(ImVec2 pos, float width);
    void drawUi(ImVec2 pos, float width);
    float drawCells(ImVec2 pos, float width);   ///< @brief CELLS: the running ones and the catalog; returns the bottom.

    /// @brief One labelled row with a list choice; @return @c true when the pick changed.
    bool row(ImVec2& at, float width, const char* label, const char* title, int& index,
             const std::vector<std::string>& options, bool enabled = true);
    /// @brief One labelled row of plain text under a setting.
    void note(ImVec2& at, float width, const std::string& text);

    Engine& engine;                         ///< Audio and control MIDI (not owned).
    OdysseyLink& odyssey;                   ///< The synth board's link (not owned).
    Prefs& prefs;                           ///< Saved settings (not owned).
    const class Tascam* tascam = nullptr;
    Hooks hooks;                            ///< The App's side.
    Tab tab = Tab::audio;                   ///< Tab showing.
    bool loaded = false;                    ///< Whether the lists have been read yet.
    int controlPage = std::getenv("TWONK_PAD_DEMO") ? 2 : 0;                    ///< CONTROL shows 0 the inputs, 1 the GPIO monitor, 2 the Bluetooth controllers
    ControllersPanel controllers;
    class Bluetooth* bluetooth = nullptr;   ///< See @ref setControllers.
    class BtHeadphones* headphones = nullptr;   ///< See @ref setHeadphones.
    std::string renaming;                   ///< the MIDI device being given a name of its own ("" none)
    std::string renameText;                 ///< what has been typed for it
    int gpioSelected = -1;                  ///< the header pin (1..40) or expander pin (1000 + 16 * n + bit) tapped
    double gpioPolled = -1.0;
    GpioMonitor gpio;
    MidiMonitor monitor;                    ///< CONFIG > MIDI's terminal
    std::uint64_t monitorSeen = 0;          ///< lines added when it was last drawn (to follow the end)
    ControlProbe& probe;                    ///< The hardware controls; read while CONTROL shows (not owned).
    AdcCalibration& calibration;            ///< The analogue inputs' usable ranges (not owned).
    std::string rangeError;                 ///< Why the ADS1115 range could not be set, if it could not.

    std::vector<Engine::AudioDevice> audioOut;  ///< Audio outputs, as last read.
    std::vector<Engine::AudioDevice> audioIn;   ///< Audio inputs, as last read.
    std::vector<std::string> controlOut;        ///< Engine MIDI output ports.
    std::vector<std::string> controlIn;         ///< Control input ports.
    std::vector<std::string> portsOut;          ///< Every MIDI output, for the synths.
    std::vector<std::string> portsIn;           ///< Every MIDI input, for the synths.
    std::vector<std::string> folders;           ///< Where sessions could go.
    std::vector<std::string> fontFiles;         ///< Fonts there are.
};
