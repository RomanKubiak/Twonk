#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct lua_State;

/// @def CTRLR_API
/// @brief Marks what libctrlr exports. The shared library is built with every other symbol
///        hidden (Lua's included); a user of the static one defines CTRLR_STATIC (its CMake
///        target does that).
#if defined(CTRLR_STATIC)
#define CTRLR_API
#elif defined(_WIN32)
#if defined(CTRLR_BUILDING)
#define CTRLR_API __declspec(dllexport)
#else
#define CTRLR_API __declspec(dllimport)
#endif
#else
#define CTRLR_API __attribute__((visibility("default")))
#endif

/// @brief libctrlr's version (major.minor.patch), the same as its CMake project's.
#define CTRLR_VERSION_MAJOR 1
#define CTRLR_VERSION_MINOR 0
#define CTRLR_VERSION_PATCH 0

/// @file ctrlr.hpp
/// @brief libctrlr's one public header. A ctrlr6 device file: one JSON file per device, describing its MIDI implementation
///        and the panel to edit it with. The CTRLR page loads every one it finds.
///
/// A device lives in a directory of its own under ctrlr6/ - its .json file and any images,
/// icons or waveforms the file names, by paths relative to it. The file:
///
///     {
///       "format": "ctrlr6", "version": 1,
///       "device": { "id", "name", "manufacturer", "model", "channel" (default 1), "programs" (0: none),
///                   "banks" (0: none), "bankCc" (the controller that selects one, 0 - banks-1; default 0) },
///       "midi": {
///         "parameters": [
///           { "id", "name", "type": "cc" | "cc14" | "nrpn" | "rpn" | "program" | "pitchbend" | "sysex",
///             "number", "min", "max", "default", "options": [names], "center": (shown relative to it),
///             "sysex": [tokens]         - a static message, or
///             "script": "lua code"      - a Lua body returning the bytes (or a list of messages) } ]
///       },
///       "ui": {
///         "targets": [ { "name": "desktop" | "touch" | "mobile" | "plugin", "width", "height", "capabilities": [] } ],
///         "resources": { "icon": "icon.svg", ... },
///         "noteMaps": [ "GM 808", "GM 909" ],      - which of a group's "notes" its title plays
///         "keyboard": true,                         - a keyboard to play the device
///         "pages": [ { "name", "panels": [ { "title", "width" (share of the row), "ink", "background", "accent",
///                      "groups": [ { "title", "note" | "notes": [..], "controls": [ { "param", "label", "widget": "knob" | "switch", "style" } ] } ] } ] } ]
///       },
///       "vars": { "osc": 1, ... },               - the panel's own state, for keys to set and hooks to read
///       "hooks": { "onLoad": "lua", "onVar": { "osc": "lua" }, "onParam": { "<param id>": "lua" } }
///     }
///
/// A page can instead be laid out like a front panel: "layout": "absolute", "design": [w, h]
/// (the units of every position, scaled to the screen), "background", "theme" (box, edge,
/// print, dim, led colours), "cell": [w, h] (a knob's size), and "elements", each with a
/// "type" and an optional "id" for hooks to reach it:
///   - section  "rect": [x, y, w, h], "title"
///   - knob     "pos": [x, y], "param" (may name a var: "osc_{osc}_level") or "var" with
///              "min", "max", "options"; "label", "style"
///   - choice   "rect", "param" (or "var" with "items"), "label": the value by name in a box;
///              a tap opens the whole list to pick from (a modulation destination of 69)
///   - key      "pos", "label"; and "var" + "value" (lights when it holds it, sets it when
///              tapped), "param" (toggles it), "action": "sendAll" | "page:<name>", or the
///              scripts "lit" (returns whether it lights) and "tap"; "led": "red" | "blue"
///   - led      "pos", "var" + "value": a lamp alone
///   - text     "rect", "text", "size", "colour" (print | dim | accent | \#rrggbb), "align"
///   - list     "rect", "var", "items", "rows": the printed list a var picks from
///   - display  "rect": the LCD - the instance and the parameter last touched, or what hooks write
///   - wave     "rect", "param", "table" (a resource: little-endian int16 samples, one equal row
///              per value of the parameter), "label": a small screen drawing the row the
///              parameter picks - the waveshape an oscillator plays
///   - joystick "rect", "param" (left-right: min at the left), "paramY" (up-down: min at the top),
///              "items" (four names: left, top, right, bottom): an X-Y stick in a square well;
///              a double tap centres it
///   - keyboard "rect", "wheels": a keyboard (and pitch and mod wheels) playing the device
///   - meter    "rect", "meter", "label": a reading of a cell's (a panel from @ref ctrlr::loadPanel)
///   - canvas   "rect", "id": an area a cell's Lua draws (its onDraw)
/// Any element can carry "when": { "var", "in": [values] } to be shown only then.
///
/// MIDI from the device (an instance's MIDI IN): its CC, NRPN and RPN on the instance's channel
/// set the parameters that send them, without sending them back; "onProgramIn" runs (with
/// `value`) on a Program Change from it - and on one chosen on the panel while the instance has
/// a MIDI IN, as the device's values change with it - "onSysex" on each SysEx message (with `bytes`, a table
/// of the whole message, F0 to F7) - "onNrpn" on an NRPN no parameter takes (with `bytes` =
/// { number MSB, number LSB, data MSB, data LSB (CC 38, 0 when none came) }, at its CC 6). param.update(id, v) sets a value as the device reported it
/// (not sent back), and param.list() gives every parameter as { id, number, type, kind, min,
/// max } - kind is the fifth byte of a static SysEx message (the device's message kind), else -1.
///
/// "onTick" runs, with the tick count (24 a beat, -1 once when the clock stops), on every frame
/// the MIDI clock an instance is given has moved on - for a sequencer's playing step.
/// Hooks are Lua bodies run on the panel's events: "onLoad" when an instance is made or comes
/// back (it sets up whatever the vars and values imply - bindings, labels), "onVar"
/// when a var changes and "onParam" when a parameter does (each with `value`), and a key's
/// "tap" and "lit". They reach the panel through:
///   ui.get(var), ui.set(var, v), ui.show(id, bool), ui.label(id, text), ui.bind(id, param),
///   ui.colour(id, "#rrggbb"), ui.display(line, text), ui.page(name), ui.channel(),
///   ui.clock(on), ui.ticks(), ui.instance(),
///   ui.dim(id, bool), ui.look(), param.get(id), param.set(id, v), midi.send{bytes}
///
/// More of the file:
///   - a parameter's "display": a Lua body of (value) returning the text to show for it
///   - "hooks": { "lib": "lua" } runs once when the file loads: helpers the others share
///   - "looks": [ { "name", "background", "theme": {...}, "ink", "panelBackground", "accent",
///     "texture": "speckle" } ] - the same panels in other colours, picked per instance
///   - "presets": [ { "name", "program", "values": { "<param id>": value } } ] - parameters
///     not named go to their defaults; the user's own are kept beside the instances
///   - front-panel elements "slider" ("pos" or "rect", "param", "cap", "bipolar", "label"),
///     "switch" ("rect", "param", "label"), "title" ("rect", "text": a module's name box) and
///     "line" ("rect": a rule, its longer side)
/// Hooks of one device share one Lua state, so onLoad can define functions the others call. A
/// script that runs too long is stopped.
///
/// SysEx tokens: two hex digits are a byte as it is ("F0"); "ch" is the channel (0-15); "pp" the
/// parameter's number (7 bits), "ppl" / "pph" its low and high 7 bits; "vv" the value (7 bits),
/// "vl" / "vh" its low and high nibble, "v7l" / "v7h" its low and high 7 bits. A script is the
/// body of a Lua function of (value, channel, number) - channel 0-15 - returning a table of
/// bytes, or a table of such tables for several messages.
namespace ctrlr {

/// @brief What hooks act on: the panel instance running them (CtrlrView's).
class CTRLR_API HookHost {
public:
    virtual ~HookHost() = default;
    virtual int var(const std::string& name) = 0;
    virtual void setVar(const std::string& name, int value) = 0;
    virtual int param(const std::string& id) = 0;   ///< -1 when there is none
    virtual void setParam(const std::string& id, int value) = 0;
    /// @brief Set a parameter to what the device itself reported: shown, not sent back to it.
    virtual void updateParam(const std::string& id, int value) = 0;
    virtual void show(const std::string& element, bool shown) = 0;
    virtual void label(const std::string& element, const std::string& text) = 0;
    virtual void bind(const std::string& element, const std::string& param) = 0;
    virtual void colour(const std::string& element, const std::string& colour) = 0;
    virtual void display(int line, const std::string& text) = 0;
    virtual void page(const std::string& name) = 0;
    virtual void send(const std::vector<unsigned char>& bytes) = 0;
    virtual int channel() = 0;   ///< 1-16
    virtual void clock(bool on) = 0;            ///< send MIDI clock to the instance's MIDI OUT, or stop
    virtual long long ticks() = 0;              ///< clock ticks it has had since START, -1 when it gets none
    virtual std::string instance() = 0;         ///< the instance's key ("evolver_2"), to keep state apart
    virtual void dim(const std::string& element, bool dimmed) = 0;   ///< greyed out: shown, but not what applies now
    virtual std::string look() = 0;             ///< the instance's look's name ("DARK"), "" when the file has none
};

enum class Type { cc, cc14, nrpn, rpn, program, pitchbend, sysex, none };

/// @brief One parameter of the device and the message that sets it.
struct CTRLR_API Param {
    std::string id, name;
    Type type = Type::cc;
    int number = 0;
    int min = 0, max = 127, def = 0;
    int center = -1;                     ///< shown relative to it (a pan's 64), -1 for none
    std::vector<std::string> options;    ///< a name for each value from min, for a switch
    std::vector<std::string> sysex;      ///< the static message's tokens
    std::string script;                  ///< the Lua body, when the message is built by code
    int scriptRef = -1;                  ///< its compiled function, in the device's Lua state
    std::string group;                   ///< its folder under the instance's ("OSCILLATORS/OSC 1"), or "" for where the panel shows it
    std::string display;                 ///< a Lua body of (value) returning how to show it ("4.0 kHz", "C#3"), or ""
    int displayRef = -1;                 ///< its compiled function
    /// @brief The value as the panel shows it: its name, or the number (relative to the centre).
    std::string text(int value) const;
};

struct Control {
    std::string param, label, widget = "knob", style;
    int index = -1;                      ///< the parameter, resolved
};

struct Group {
    std::string title;
    std::vector<int> notes;              ///< what its title plays, one per note map (-1: nothing)
    std::vector<Control> controls;
};

struct Panel {
    std::string title;
    float width = 1.0f;
    std::string ink, background, accent; ///< "#rrggbb", empty for the app's theme
    std::vector<Group> groups;
};

/// @brief One thing on a front-panel page (see the file's description).
struct Element {
    std::string type, id;
    float x = 0, y = 0, w = 0, h = 0;
    std::string param;                   ///< a knob's or key's parameter id, perhaps with "{var}" in it
    std::string paramY;                  ///< a joystick's up-down parameter ("param" is its left-right)
    std::string meter;                   ///< a meter's reading, by the owner's id (a cell's panel)
    std::string var;                     ///< what a key, led, list or var knob works on
    int value = 0;                       ///< the var's value a key sets and lights on
    int min = 0, max = 127;              ///< a var knob's range
    std::vector<std::string> items;      ///< a var knob's or list's names
    std::string label, text, colour, align = "left", led = "red", style, action;
    float size = 12.0f;
    int rows = 0;                        ///< a list's rows per column
    bool wheels = false;
    int litRef = -1, tapRef = -1;        ///< a key's scripts
    bool bipolar = false;                ///< a slider's trail runs from its middle
    std::string cap;                     ///< a slider's cap colour: blue teal salmon yellow grey red
    std::string table;                   ///< a wave's resource: int16 samples, one equal row per value of its param
    std::string whenVar;                 ///< shown only while this var...
    std::vector<int> whenIn;             ///< ... holds one of these
};

struct Page {
    std::string name;
    std::vector<Panel> panels;
    // a front-panel page
    bool absolute = false;
    float designW = 0, designH = 0, cellW = 76, cellH = 100;
    std::string background;
    std::map<std::string, std::string> theme;
    std::vector<Element> elements;
};

/// @brief One of a device's looks: the same panel in other colours ("LIGHT", "DARK").
struct Look {
    std::string name;
    std::string background;              ///< a front panel's background
    std::map<std::string, std::string> theme;   ///< over each front panel's own theme
    std::string ink, panelBackground, accent;   ///< over each plain panel's colours
    std::string texture;                 ///< "speckle": flecks over the background
};

/// @brief A stored sound: values by parameter id (any not named go to their defaults).
struct Preset {
    std::string name;
    std::map<std::string, int> values;
    int program = -1;                    ///< a program change with it, -1 for none
    bool whole = true;                   ///< false: parameters it does not name are left as they are
    bool user = false;                   ///< saved here, not shipped in the device file
};

struct Target {
    std::string name;
    int width = 0, height = 0;
    std::vector<std::string> capabilities;
};

/// @brief A loaded device file.
class CTRLR_API Device {
public:
    Device();
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    std::string path, dir;               ///< the file, and the directory its resources are in
    std::string id, name, manufacturer, model;
    int channel = 1, programs = 0;
    int banks = 0, bankCc = 0;           ///< program banks, and the CC choosing one (sent before each Program Change)
    std::string port;                    ///< "oddy" | "evo": where a new instance sends, "" for nowhere yet
    bool channelPerInstance = false;     ///< instance N on channel N (the board's voices)
    int maxInstances = 0;                ///< how many instances it may have (the board's voices), 0: no limit
    std::vector<Param> params;
    std::unordered_map<std::string, int> byId;
    std::vector<Target> targets;
    std::map<std::string, std::string> resources;   ///< name -> absolute path
    std::vector<std::string> noteMaps;
    bool keyboard = false;
    std::vector<Page> pages;
    std::map<std::string, int> vars;     ///< the panel's state and where it starts
    int onLoad = -1;                     ///< hooks, compiled
    int onTick = -1;                     ///< while the instance takes the clock: each frame the tick count moved
    int onProgramIn = -1;                ///< a Program Change came in from the device
    int onSysex = -1;                    ///< a SysEx message came in from the device (with `bytes`)
    int onNrpn = -1;                     ///< an NRPN no parameter takes came in (with `bytes`: number MSB, LSB, data MSB, LSB)
    std::map<std::string, int> onVar, onParam;
    std::vector<Look> looks;             ///< none: the panel as its pages colour it
    std::vector<Preset> presets;         ///< the file's, then the ones saved by the user

    /// @brief Parameter @p index's value @p value as the panel shows it: its display script's
    ///        string (run for @p host, so it can read the other parameters), else Param::text.
    std::string text(int index, int value, HookHost* host, std::string* error = nullptr) const;

    int find(const std::string& paramId) const;
    /// @brief Run hook @p ref for @p host with @p value. @return its result as a bool (for
    ///        "lit"), false (with @p error) when it failed.
    bool run(int ref, HookHost& host, int value, std::string* error = nullptr) const;
    /// @brief Run hook @p ref with a table of @p bytes as its argument (onSysex).
    bool run(int ref, HookHost& host, const std::vector<unsigned char>& bytes, std::string* error = nullptr) const;
    /// @brief The MIDI that sets parameter @p index to @p value on @p channel (1-16): one or
    ///        more messages. @return false (with @p error) when a script failed.
    bool messages(int index, int value, int channel, std::vector<std::vector<unsigned char>>& out, std::string* error = nullptr) const;
    /// @brief A program change.
    static std::vector<unsigned char> programChange(int program, int channel);

private:
    friend struct Loader;   // reads the files (ctrlr.cpp)
    bool call(int ref, HookHost& host, const std::function<void(lua_State*)>& argument, std::string* error) const;
    lua_State* lua = nullptr;            ///< the scripts' interpreter (one per device), or none
};

/// @brief Read presets in the file format ({"presets": [...]}) from @p path into @p device,
///        marked as the user's. @return false (with @p error) when the file is there but bad.
CTRLR_API bool loadPresets(Device& device, const std::string& path, std::string& error);
/// @brief Write @p device's user presets to @p path in that format.
CTRLR_API bool savePresets(const Device& device, const std::string& path);

/// @brief Load and check the device file at @p path. @return null, with @p error, when it is not one.
CTRLR_API std::unique_ptr<Device> load(const std::string& path, std::string& error);
/// @brief A panel for parameters someone else owns (a cell's, scripture/brain/cells.md): the ctrlr6
///        document @p text, called @p name in errors, whose controls name @p params. It needs no
///        "device" and has no "midi" or "hooks" (its scripts are the owner's), nor resources.
///        @return null, with @p error, when it is not one.
CTRLR_API std::unique_ptr<Device> loadPanel(const std::string& text, const std::string& name, const std::vector<Param>& params,
                                            std::string& error);
/// @brief The device files under @p root: every `<dir>/<name>.json` one level down.
CTRLR_API std::vector<std::string> catalogue(const std::string& root);

/// @brief Where the device files are (ctrlr6/ next to the binary, or the repo's). Set at start-up.
CTRLR_API void setFolder(const std::string& dir);
CTRLR_API const std::string& folder();

}  // namespace ctrlr
