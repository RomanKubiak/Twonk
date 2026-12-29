#pragma once

#include "NOTES/KeyArp.hpp"
#include <memory>
#include "MIDI/LiveKeys.hpp"
#include "UI/Widgets/Keyboard.hpp"

#include "ctrlr/ctrlr.hpp"
#include "UI/View.hpp"

#include <functional>
#include <map>
#include <memory>
#include <bitset>
#include <string>
#include <vector>

/// @file CtrlrView.hpp
/// @brief The CTRLR page: editors for instruments outside, from ctrlr6 device files.

class RtMidiIn;

class MidiHub;
class Parameter;
class Parameters;

/// @brief The CTRLR page: editors for outboard gear over MIDI, each one a ctrlr6 device file.
///
/// The device files are found in ctrlr6/ (see ctrlr/ctrlr.hpp for what one holds). The
/// selector at the top left picks one and ADD makes an instance of it: as many as there are
/// boxes (three Evolvers, each on its own port or channel). Every instance has its own MIDI
/// OUT, channel and tab.
///
/// Every parameter of an instance is a parameter of the core, "ctrlr.<instance>.<param>"
/// (and "ctrlr.<instance>.program"), listed in the folder `CTRLR/<INSTANCE>/<page>/<panel>/<group>`
/// - so it is saved with the session, can be modulated, learnt and mapped. A knob only sets
/// it; App hands every change, whoever made it, to @ref apply, which sends what the device
/// file says. Removing the instance retires its parameters.
///
/// A page can be a front panel (sections, keys with LEDs, an LCD, knobs on the panel's own vars),
/// and the device file's Lua hooks (onLoad, onVar, onParam, a key's tap and lit) change the
/// panel through ui.* - bind a knob to another parameter, relabel, show and hide, write the
/// display, turn the page - see ctrlr/ctrlr.hpp.
///
/// The instances, where they send, their values and vars are also kept in a state file (ctrlr6.json
/// in the prefs folder) and come back at the next start.
class CtrlrView : public View {
public:
    /// @brief Over the registry the instances' parameters go into and the hub they send through (not owned).
    CtrlrView(Parameters& params, MidiHub& hub) : params(params), hub(hub) {}
    ~CtrlrView() override;

    const char* name() const override { return "CTRLR"; }
    /// @brief The instance shown: its device, on its channel.
    LiveTarget liveTarget() const override;
    /// @brief The ports the instances read their device's own MIDI from (not a controller's).
    std::vector<std::string> instanceInputs() const;
    /// @brief The port @p alsaName was plugged in or out: an input on it is closed, and looked for
    ///        again on the next frame.
    void portChanged(const std::string& alsaName);
    /// @brief A controller's message the live route delivered to @p destination on @p channel
    ///        (0-15): the instances there show what it changed, without sending it again.
    void forwarded(int destination, int channel, const std::vector<unsigned char>& message);
    const char* alias() const override { return "ctrlr"; }
    TabColours tabColours() const override { return {{IM_COL32(232, 118, 40, 255), IM_COL32(150, 150, 146, 255), IM_COL32(60, 130, 230, 255)}, 3}; }
    void draw(ImVec2 pos, ImVec2 size) override;

    /// @brief Load the device files in @p devicesDir and the instances kept in @p statePath
    ///        ("" keeps nothing: a screenshot run). After the fixed parameters are registered.
    void setup(const std::string& devicesDir, const std::string& statePath);

    /// @brief A changed parameter of an instance (ParamRole::ctrlrParam / ctrlrProgram): send it.
    void apply(const Parameter& param);
    /// @brief Every frame, whichever page is shown: who takes the MIDI clock, and the onTick hooks.
    void frame();
    /// @brief Send every value of every instance sending to @p destination (a board that has
    ///        just turned up starts from its own defaults).
    void sendAllTo(int destination);
    /// @brief The instance of device @p deviceId on channel @p channel (1-16), made if there is
    ///        none: for bringing an old session's patches across. @return its parameters'
    ///        prefix ("ctrlr.oddy_1."), or "" when there is no such device file.
    std::string instanceFor(const std::string& deviceId, int channel);
    /// @brief Where instance @p key ("evolver_2") sends: MidiHub's, off for one that is not there.
    int destinationOf(const std::string& key) const;
    /// @brief Clock wanted on @p destination by any instance (CONFIG adds the devices' own).
    bool wantsClock(int destination) const;
    /// @brief Set every parameter of the instance of @p deviceId on @p channel (made if there is
    ///        none) to what @p value gives for it; a negative answer leaves it. @return false
    ///        when there is no such device file.
    bool importValues(const std::string& deviceId, int channel, const std::function<int(const ctrlr::Param&)>& value);

private:
    friend class CtrlrHost;
    // CtrlrHost reaches setVar, touched, hub and the instances
    /// @brief What hooks changed about an element: shown or not (-1 as the file says), its
    ///        label, the parameter it is bound to, its colour.
    struct Override {
        int shown = -1;
        int dimmed = -1;                    ///< ui.dim: -1 as the file says
        bool hasLabel = false, hasParam = false;
        std::string label, param, colour;
    };
    /// @brief One controller of a device: where it sends, and its parameters.
    struct Instance {
        int device = 0;                     ///< into devices
        std::string key;                    ///< "evolver_2": its parameters' ids are "ctrlr.<key>.<param>"
        std::string name;                   ///< "EVOLVER 2"
        int destination = 0;                ///< MidiHub's
        int channel = 1;                    ///< 1-16
        int page = 0, noteMap = 0;
        std::vector<Parameter*> params;     ///< one per device parameter
        Parameter* program = nullptr;       ///< when the device has programs
        int octave = 2;                     ///< its keyboard
        std::bitset<128> held;              ///< the keys down on it: the pointer and every other finger (a chord)
        float pitch = 0.5f, mod = 0.0f;     ///< its wheels
        widgets::Keyboard keys, frontKeys;  ///< the keyboard under the panel, the one in its front panel
        std::shared_ptr<KeyArp> arp = std::make_shared<KeyArp>();   ///< its ARP / LATCH, to its MIDI OUT
        live::Follow follow;                ///< the wheels following a MIDI controller
        std::map<std::string, int> vars;    ///< the panel's state (the device file's "vars")
        std::map<std::string, Override> overrides;
        std::string display[2];             ///< what hooks wrote on the LCD
        int touchedParam = -1;              ///< the parameter last turned, for the LCD
        bool clock = false;                 ///< MIDI clock to its MIDI OUT, following the transport
        long long lastTick = -1;            ///< what its onTick hook last saw
        int look = 0;                       ///< into the device's looks
        int preset = 0;                     ///< the preset its picker shows
        int bank = 0;                       ///< the program bank (when the device has banks)
        std::string input;                  ///< MIDI IN: the device's own port, or a controller's, "" for none
        std::map<int, int> received;        ///< values the device reported, not to be sent back to it
        std::map<int, double> sentAt;       ///< when each parameter last went to the device (seconds)
        int receivedProgram = -1;           ///< likewise its Program Change
        int nrpn[3][2] = {{-1, -1}, {-1, -1}, {-1, -1}};   ///< the (N)RPN each origin addresses: MSB, LSB
        bool rpn[3] = {false, false, false};               ///< ... and whether it is an RPN
        int dataLsb[3] = {0, 0, 0};                        ///< ... and its last data LSB (CC 38)
    };
    /// @brief An open MIDI IN port, read every frame for the instances listening to it.
    struct Input {
        std::shared_ptr<RtMidiIn> in;       ///< shared: its deleter is made where RtMidiIn is known
        double triedAt = -100.0;            ///< when it was last looked for (one not there: every 2 s)
    };

    /// @brief A new instance of @p device, its parameters registered. @return it.
    Instance& addInstance(int device, int number = 0);
    /// @brief Whether device @p device may have another instance (its file's maxInstances).
    bool canAdd(int device) const;
    void removeInstance(int index);
    Instance* instanceOf(const Parameter& param);
    void send(Instance& in, int param, int value);
    void sendAll(Instance& in);
    /// @brief Read the MIDI IN ports the instances listen to (every frame).
    void pollInputs();
    /// @brief Where a message for an instance came from, which decides whether its change goes
    ///        on to the device: the device's own (shown, never sent back, and a value it reports
    ///        just after one went to it is its echo of an older one: left alone), a controller
    ///        on its MIDI IN (shown and sent on), or a controller whose message the live route
    ///        already delivered (shown only).
    enum class Origin { device, controller, forwarded };
    /// @brief A message from instance @p index's MIDI IN (or the live route): values, program, its hooks.
    void receive(int index, const std::vector<unsigned char>& message, Origin origin = Origin::device);
    /// @brief Parameter @p param of instance @p index to @p value, from @p origin.
    void received(int index, int param, int value, Origin origin = Origin::device);
    /// @brief Whether instance @p in's MIDI IN is the device itself (its MIDI OUT's port, or a module).
    bool inputIsDevice(const Instance& in) const;
    /// @brief The MIDI input ports there are (listed again every 2 s), the app's own left out.
    const std::vector<std::string>& inputPorts();
    void loadState();
    void saveState();
    void touched();   ///< @brief Something to save changed.
    /// @brief Run hook @p ref for instance @p index (an error is shown in the top bar).
    void runHook(int index, int ref, int value);
    bool lit(int index, int ref);   ///< @brief A key's "lit" script.
    /// @brief Var @p name of instance @p index to @p value, and its onVar hook when it changed.
    void setVar(int index, const std::string& name, int value);
    /// @brief An instance's start: its onLoad hook, which sets up what its vars and values imply.
    void startInstance(int index);
    /// @brief A front-panel page (Page::absolute).
    void drawFront(int index, const ctrlr::Page& page, ImVec2 pos, ImVec2 size);
    void drawFrontKeyboard(Instance& in, ImVec2 pos, ImVec2 size, float scale, bool wheels, ImU32 accent);
    /// @brief A panel of boxes in the look it names: flowed across, every row stretched to the
    ///        width, every box @p boxHeight tall (0: only measure, returning the height they could take).
    float drawPanel(Instance& in, const ctrlr::Panel& panel, int panelIndex, ImVec2 pos, ImVec2 size, float boxHeight);
    /// @brief Bring the notes sounding on @p in's destination to @p want: offs for the keys let go,
    ///        then ons for the new ones (a poly chain frees its voices before it takes more).
    void setHeld(Instance& in, const std::bitset<128>& want, int velocity);
    void drawKeyboard(Instance& in, ImVec2 pos, ImVec2 size, ImU32 accent);
    /// @brief What a MIDI controller playing @p in (its destination and channel) would be.
    static LiveTarget instanceTarget(const Instance& in);
    /// @brief The keys a MIDI controller holds, when it plays @p in.
    std::bitset<128> liveLit(const Instance& in) const;
    /// @brief Parameter @p param of instance @p index as its display shows @p value.
    std::string textOf(int index, int param, int value);
    /// @brief Load preset @p preset of the instance's device into instance @p index.
    void loadPreset(int index, int preset);
    /// @brief The instance's values as a new user preset. @return its index.
    int savePreset(int index);
    std::string presetsPath(const ctrlr::Device& d) const;   ///< where its user presets are kept

    Parameters& params;
    MidiHub& hub;
    std::vector<std::unique_ptr<ctrlr::Device>> devices;
    std::vector<std::string> errors;   ///< the files that did not load, and why
    std::vector<Instance> instances;
    int current = -1;                  ///< the instance shown
    int chosen = 0;                    ///< the device the selector shows
    std::string statePath;
    bool dirty = false;
    double changedAt = 0.0;
    std::string lastError;
    /// A wave element's table: the resource file's samples, read the first time it is drawn.
    std::map<std::string, std::vector<short>> tables;
    std::map<std::string, Input> inputs;   ///< by port name
    std::vector<std::string> inputNames;
    double inputsListedAt = -100.0;
    const std::vector<short>& table(const std::string& path);
};
