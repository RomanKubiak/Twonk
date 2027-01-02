#pragma once

#include <bitset>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <unordered_map>
#include <vector>

#include "CORE/Png.hpp"
#include "cell/Abi.hpp"
#include "ctrlr/ctrlr.hpp"

struct lua_State;

/// @file CellUi.hpp
/// @brief A cell's panel: what its program file carries (a ctrlr6 JSON panel, Lua), or one the
///        core makes from its parameters' widget types - the model, with no drawing in it
///        (MixerView draws it; see scripture/brain/cells.md, "Panels").

namespace cellui {

/// @brief What a cell's program file carries for its panel: the contents of its ".twonk.ui"
///        (a ctrlr6 panel, JSON) and ".twonk.lua" (Lua) sections, each empty when it has none.
struct Sections {
    /// The panel, a ctrlr6 one in JSON ...
    std::string json, lua;   ///< ... and its Lua.
    std::string presets;   ///< ".twonk.presets": its presets, for InsertPresets
};

/// @brief Read the panel sections of the ELF program at @p path. A program without them is
///        fine (both come back empty); false, with @p error, only when the file cannot be read
///        or is no 64-bit little-endian ELF.
bool readSections(const std::string& path, Sections& out, std::string& error);

}  // namespace cellui

/// @brief The panel of one cell's slot: its pages, the state its Lua changes, and what the Lua
///        draws.
///
/// Which panel a cell gets:
///   - JSON and Lua: the JSON's pages; the Lua adds mechanics (onParam, onTick, onTap, lit),
///     changes the pages (ui.show, ui.dim, ui.label, ui.page, vars) and draws the pages' canvases.
///   - JSON only: its pages as they are.
///   - Lua only: when it has an onDraw, that draws the whole panel; without one, the made panel
///     with the Lua's mechanics.
///   - neither: the made panel, a box per parameter group, each parameter drawn as its widget
///     type says (cell::Widget), and the meters.
///
/// Control thread only (the UI's). A script runs for at most a few million instructions a call;
/// one that fails is not called again and its message is in @ref error.
class CellUi {
public:
    /// @brief The cell's slot, as the panel's scripts and widgets reach it.
    struct Host {
        virtual ~Host() = default;
        virtual float value(int index) = 0;                       ///< Parameter @p index (the cell's).
        virtual void setValue(int index, float value) = 0;        ///< ... set, as if turned on the panel.
        virtual std::string text(int index) = 0;                  ///< ... as the cell writes it.
        virtual float stands(int index) { return value(index); }  ///< ... where it stands (cell::Instance::stands).
        virtual float meter(int index) = 0;                       ///< The latest reading of meter @p index.
        /// Waveform @p index into @p out: how many points, 0 for none, -1 while it is being written (cell::Trace).
        virtual int trace(int /*index*/, float* /*out*/, int /*capacity*/) { return 0; }
        virtual bool coreValue(const std::string& id, float& value) = 0;   ///< Any parameter of the core.
        virtual bool setCoreValue(const std::string& id, float value) = 0; ///< One of the slot's own (Host says).
        /// What the core's value @p id can be now, each with its name: the strips there are, the MIDI destinations.
        virtual std::vector<std::pair<int, std::string>> choices(const std::string& /*id*/) { return {}; }
        virtual double tempo() = 0;                               ///< BPM.
        virtual double beat() = 0;                                ///< The transport's beat (quarter notes).
        virtual bool running() = 0;                               ///< Whether it plays.
        virtual std::string slot() = 0;                           ///< "track.2.fx1".
        virtual void play(int /*note*/, int /*velocity*/) {}      ///< A note to the cell at once, where it takes them (a drum machine, a synth of the POLY page: there velocity 0 ends it).
        /// A preset of the user's for this cell's program: its name, and the values by id.
        struct Preset {
            std::string name;   ///< As the user typed it.
            std::vector<std::pair<std::string, float>> values;   ///< By the cell's own ids ("freq").
        };
        virtual std::string folder() { return {}; }               ///< The folder the cell's program is in, for the ones whose panel is in parts (the script's folder.*).
        virtual unsigned int presetsVersion() { return 0; }       ///< Another number when they have changed.
        virtual std::vector<Preset> presets() { return {}; }      ///< The user's, A to Z.
        virtual bool savePreset(const std::string& /*name*/, std::vector<std::pair<std::string, float>> /*values*/) { return false; }   ///< Kept, over one of that name.
        virtual void removePreset(const std::string& /*name*/) {}   ///< Deletes the one of that name.
    };

    /// @brief A colour: an RGBA value, or one of the theme's.
    struct Colour {
        /// Where it comes from: @c rgba, or a colour of the theme, which changes with it.
        enum Theme { literal, ink, dim, accent, panel, well };   ///< well: a meter's empty track
        Theme theme = ink;   ///< @c literal for the value in @c rgba.
        std::uint32_t rgba = 0;   ///< 0xRRGGBBAA, for @c literal.
    };

    /// @brief One thing a script drew, in its canvas's pixels from the top left.
    struct Kept;
    /// @brief One thing a script drew. Lengths are in its canvas's pixels, from the top left. Which fields count depends
    ///        on its kind.
    struct Command {
        /// What it is: a shape, text, a widget or meter of the cell's, a button, rows of dots, a bare knob, or what
        /// draw.keep has.
        enum class Kind { rect, line, circle, text, widget, meter, button, pixels, knob, path, kept, image };
        Kind kind = Kind::rect;   ///< Which of them.
        /// Its left and top edge, its width and its height.
        float x = 0, y = 0, w = 0, h = 0;   ///< A line: from (x, y) to (w, h); a circle: centre (x, y), radius w.
        /// A line's or an outline's width, how round a rectangle's corners are, and a text's height (0: the usual one) or a dot's.
        float thick = 1.0f, round = 0.0f, size = 0.0f;   ///< A text's height (0: the usual one), or how large one dot is.
        float glow = 0.0f;  ///< A rectangle, a line, pixels: light round it, this far out.
        /// Whether a shape is filled, not an outline.
        bool fill = false, lit = false;   ///< Whether a button is lit.
        bool dark = false;  ///< A widget, a meter: light print and a black knob, for a dark panel in either theme.
        Colour colour;   ///< The colour it is drawn in.
        /// A bare knob's scale (colour: its pointer), or a path's filling; rgba 0 for none.
        Colour band{Colour::literal, 0}, cap{Colour::literal, 0};   ///< A bare knob's top; rgba 0 for none.
        std::vector<float> points;   ///< A path's: x and y in turn.
        float base = -1.0f;          ///< A path's: when not negative, what lies between it and this height is filled with @c band.
        std::string text;   ///< Text, a button's or a widget's label ("" for its own); pixels: rows of them, '\n' between, a space an empty one.
        int index = -1;     ///< A widget's parameter, a meter's meter.
        int widget = -1;    ///< A widget drawn as this cell::Widget, -1 as its parameter says.
        int align = 0;      ///< Text: 0 left, 1 centre, 2 right.
        std::shared_ptr<const Picture> picture;   ///< An image's: its dots are @c size large.
        std::shared_ptr<Kept> kept;   ///< Kind kept: what draw.keep has, to be drawn here.
    };
    /// @brief What a function given to draw.keep drew. It does not change; who draws it may keep its triangles with it.
    struct Kept {
        std::vector<Command> list;   ///< In the order drawn.
        std::size_t things = 0;      ///< With what is kept inside it.
        std::shared_ptr<void> made;  ///< The view's own.
    };

    /// @brief The finger or pointer over a canvas, in its pixels.
    struct Pointer {
        /// From the canvas's left edge ...
        float x = 0, y = 0;   ///< ... and from its top.
        bool inside = false;    ///< Over the canvas, or held since it went down on it.
        bool down = false;      ///< Held.
        bool pressed = false;   ///< Went down this frame.
        long long id = 0;       ///< Whose it is, as @ref Other::id; 0 when nobody holds.
        /// @brief Another finger that went down on the canvas and holds.
        struct Other {
            float x = 0, y = 0;     ///< Where it is.
            long long id = 0;       ///< The same for as long as it is down.
            bool pressed = false;   ///< Went down this frame.
        };
        std::vector<Other> others;   ///< All of them but the one above.
    };

    /// @param descriptor the cell's, as it said when it started.
    /// @param sections what its program file carries.
    /// @param host the slot.
    /// @param name for messages: the cell's program.
    CellUi(const cell::Descriptor& descriptor, const cellui::Sections& sections, Host& host, const std::string& name);
    ~CellUi();
    CellUi(const CellUi&) = delete;
    CellUi& operator=(const CellUi&) = delete;

    /// @brief The cell as it described itself when the panel was made.
    const cell::Descriptor& descriptor() const { return desc; }
    /// @brief The pages to draw: the JSON's, or the made one (one page).
    const std::vector<ctrlr::Page>& pages() const;
    bool fromJson() const { return layout != nullptr; }   ///< @brief Whether the pages are the JSON's.
    bool hasLua() const { return lua != nullptr; }        ///< @brief Whether there is Lua (it loaded).
    /// @brief Whether the Lua draws a rack strip (it has onRack): the insert's small view, canvas "rack" of @ref draw;
    ///        the rest of the panel is then its full view.
    bool hasRack() const { return onRack >= 0; }
    bool luaPanel() const;   ///< @brief Whether the Lua draws the whole panel (no JSON, and it has onDraw).
    /// @brief The first thing that went wrong: the JSON or the Lua not loading, or a script
    ///        failing. "" while all is well.
    const std::string& error() const { return problem; }

    int find(const std::string& id) const;        ///< @brief Parameter @p id's index, -1 for none.
    int findMeter(const std::string& id) const;   ///< @brief Meter @p id's index, -1 for none.
    /// @brief The widget a control or element of parameter @p index is drawn as when @p asked
    ///        names none ("" or unknown): cell::Widget.
    int widgetOf(int index, const std::string& asked) const;

    bool shown(const std::string& id) const;    ///< @brief Not hidden by ui.show(id, false).
    bool dimmed(const std::string& id) const;   ///< @brief Greyed by ui.dim(id).
    /// @brief The label ui.label gave @p id, or @p fallback (a copy: the fallback is often a temporary).
    std::string label(const std::string& id, const std::string& fallback) const;
    /// @brief A colour by name: "#rrggbb", "#rrggbbaa", a theme's (ink, dim, accent, panel,
    ///        well) or a plain one (red, green, amber, blue); ink for anything else.
    static Colour colour(const std::string& name);
    int var(const std::string& name) const;   ///< @brief A var of the panel (0 when there is none).
    void setVar(const std::string& name, int value);   ///< @brief Set one; its onVar runs at the next tick.
    int page() const { return current; }   ///< @brief The page shown, from 0.
    void setPage(int page);   ///< @brief Show page @p page; one outside the panel's is brought within it.
    bool keysUnder = false;   ///< The page has a keyboard of its own under the panel (core.under): a panel with keys at its foot leaves them out.

    /// @brief Parameter @p index changed (whoever changed it): its onParam runs at the next tick.
    void changed(int index);
    /// @brief Every frame: the onParam and onVar waiting, then onTick.
    void tick();
    /// @brief Element @p id (a key) was tapped: onTap(id).
    void tap(const std::string& id);
    /// @brief Whether element @p id lights, by lit(id): 1 or 0, -1 when the Lua has no lit.
    int lit(const std::string& id);
    /// @brief Run onDraw(w, h, canvas) for canvas @p canvas ("" for the whole panel; "rack": onRack(w, h),
    ///        where there is one), @p w x @p h pixels, with the pointer @p pointer. @return what it drew.
    const std::vector<Command>& draw(const std::string& canvas, float w, float h, const Pointer& pointer);
    /// @brief The same with the list put in @p into, whose room the next one is made in: for a caller that keeps
    ///        one a canvas and draws every frame, without a copy. What draw.keep has is in it as one thing (Kind::kept);
    ///        the list the other one returns has those things themselves.
    void draw(const std::string& canvas, float w, float h, const Pointer& pointer, std::vector<Command>& into);

private:
    friend struct CellUiLua;
    friend struct CellUiFolder;
    void makePage();
    void loadLua(const std::string& code, const std::string& name);
    bool call(int& ref, const char* what, int args);   ///< The function and its args are pushed.
    void fail(const std::string& message);

    const std::unique_ptr<const cell::Descriptor> own;   ///< (half a megabyte: not on anybody's stack)
    const cell::Descriptor& desc;
    std::unordered_map<std::string, int> params, meters;   ///< Where each is, by its id.
    Host& host;
    std::unique_ptr<ctrlr::Device> layout;   ///< The JSON's.
    std::vector<ctrlr::Page> made;           ///< Without JSON: one page from the parameters.
    lua_State* lua = nullptr;
    int onLoad = -1, onParam = -1, onVar = -1, onTick = -1, onDraw = -1, onRack = -1, onTap = -1, litRef = -1;
    std::string problem;
    std::map<std::string, int> vars;
    std::map<std::string, bool> hidden, greyed;
    std::map<std::string, std::string> labels;
    std::vector<int> paramsChanged;
    std::vector<std::string> varsChanged;
    int current = 0;
    std::vector<Command> commands;   ///< What the call of draw that is running drew.
    std::size_t things = 0;          ///< ... how many, with those in what is kept.
    std::vector<Command> flat;
    std::unordered_map<std::string, std::shared_ptr<Kept>> kept;   ///< draw.keep's, by its key and the canvas drawn (@ref canvasKey).
    std::string canvasKey;
    struct Seen {
        long long stamp = -1;
        std::shared_ptr<const Picture> picture;
    };
    std::unordered_map<std::string, Seen> pictures;   ///< draw.image's, by file.
    Pointer pointer;
    void hold(const std::bitset<128>& want, int velocity);   ///< core.keys: the new ones played, those gone ended.
    std::bitset<128> holding;    ///< The keys core.keys holds now.
    int sinceKeys = 0;           ///< Ticks since it was last called: the panel is not drawn any more.
};
