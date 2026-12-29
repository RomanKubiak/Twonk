#pragma once

#include "RollTools.hpp"
#include "SynthPlayer.hpp"
#include "TRANSPORT/Transport.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/PathPicker.hpp"
#include "UI/Widgets/Neon.hpp"

#include <array>
#include <bitset>
#include <functional>
#include <string>
#include <vector>

class Engine;
class Parameters;
class Parameter;
class RollNotes;
class SamplePacks;

/// @file RollView.hpp
/// @brief The NOTES page's piano roll.

/// @brief Writes and edits the two voices' rolls (SynthPlayer).
///
/// One finger works the tool chosen: DRAW, SELECT, LINE, ERASE. On a note it moves it, or by its end makes it longer, whatever
/// the tool; held still it opens the note's options. Two fingers move the roll, and pinched they zoom it, along and up apart.
/// What a tool panel (QUANTIZE, HUMANIZE, GROOVE, CHOP) does is seen and heard on the notes while it is set, worked out from
/// how they were; KEEP or CANCEL. Under the grid the lane has a bar for each note's velocity or the value of an event linked
/// to it. On the SLICER the rows are its slices, each with its wave.
class RollView final : public View {
public:
    /// @brief The page over @p player's rolls. Nothing is owned; @p notes plays what is touched and finds the sounds.
    RollView(Transport& transport, SynthPlayer& player, RollNotes& notes, Engine& engine, Parameters& params, SamplePacks& packs);

    const char* name() const override { return "ROLL"; }
    const char* alias() const override { return "roll"; }
    LiveTarget liveTarget() const override;   ///< the odyssey voice shown
    TabColours tabColours() const override { return {{IM_COL32(166, 122, 84, 255)}, 1}; }
    void draw(ImVec2 pos, ImVec2 size) override;
    void left() override;

    void setZoom(int steps, int rows);   ///< @brief Steps across, rows of pitch.
    /// @brief Plays a key of the voice's instrument, from the screen.
    std::function<void(int voice, int note, int velocity, bool down)> play;
    /// @brief The values a note can hold, by their paths: of what the session has.
    std::function<widgets::PathEntries()> events;
    std::function<std::vector<std::string>(const Parameter&)> where;   ///< @brief One's path.
    void demo(const std::string& what);   ///< @brief Notes and a panel open, for screenshots.

private:
    using Note = SynthPattern::Note;
    using Notes = std::vector<Note>;
    using Ids = std::vector<std::uint32_t>;
    enum class Tool { draw, select, line, erase };
    enum class Panel { none, quantize, humanize, groove, chop, options };
    enum class Hand { idle, pressed, moving, longer, box, drawing, lining, erasing, pinch, done };
    struct State { Notes notes; int length = 16, division = 0; };
    struct Area { float x, y, w, h; float right() const { return x + w; } float bottom() const { return y + h; } };

    SynthPattern& roll() { return player.pattern(voice); }
    // --- the page's parts
    void header();
    void tools(float y);
    void overview(const Area& a);
    void ruler(const Area& a);
    void keys(const Area& a);
    void grid(const Area& a);
    void lane(const Area& a, const Area& side);
    void toolPanel(const Area& a);
    void options(const Area& a);
    void envelope(const Area& a, SynthPattern::Sound s, const Note& note);
    void picker(const Area& a);
    // --- editing
    void hand(const Area& a);
    void pinch(const Area& a, ImVec2 p, ImVec2 q);
    void tap(int at, int pitch, int note);
    int hit(const Area& a, ImVec2 m, bool& end) const;    ///< @brief The note under the finger, and whether by its end.
    Ids chosen() const;                                    ///< @brief The selection, or every note.
    bool selected(std::uint32_t id) const { return rolltools::in(selection, id); }
    State state() const;
    void remember(State s);                                ///< @brief For UNDO, how it was before a change.
    void restore(const State& s);
    void change(const std::function<void(Note&)>& to);     ///< @brief On every note chosen, one step of UNDO a touch.
    void remove(const Ids& ids);
    void copy();
    void paste(int at);
    void open(Panel p);
    void work();                                           ///< @brief The panel's tool on the notes as they were.
    void keepWork();
    void clampView(const Area& a);
    int snap(int at) const;
    int snapDown(int at) const;
    int cellSize() const;                                  ///< @brief The SNAP's, in fine parts; FREE: a hair.
    void hear(int pitch, int velocity);                    ///< @brief A short note while the finger is down.
    void quiet();
    // --- what is shown
    float xOf(const Area& a, double fineAt) const { return a.x + static_cast<float>(fineAt / SynthPattern::fine - first) * a.w / across; }
    float yOf(const Area& a, double pitch) const { return a.y + static_cast<float>(top - pitch) * a.h / rows; }
    bool slicing() const;
    int sliceOf(int pitch) const;
    void wave(const std::vector<float>& peaks, double from, double to, const Area& a, ImU32 c) const;
    std::string laneName(const std::string& target) const;
    std::string valueText(const std::string& target, float v) const;
    std::string soundName(const SynthPattern::Sound& s) const;
    void pickOutput();
    void pickEvent();
    void pickSound();

    Transport& transport;
    SynthPlayer& player;
    RollNotes& notes;
    Engine& engine;
    Parameters& params;
    SamplePacks& packs;
    widgets::Neon ui;

    int voice = 0;
    Tool tool = Tool::draw;
    Panel panel = Panel::none;
    float across = 32.0f, rows = 25.0f, first = 0.0f, top = 72.0f;   ///< the zoom, and the first step and the highest pitch shown
    float gridHeight = 0.0f;
    int snapAt = 1;                      ///< into the SNAP list
    int newLength = SynthPattern::fine, newVelocity = 100;
    bool follow = true, showLane = true, showRecord = true, snapLines = true, wasRecording = false, wasSlicing = false;
    std::string laneTarget;              ///< "" the velocity, else an event's
    std::vector<std::string> laneAdded;  ///< lanes opened without a note that has it yet

    Ids selection;
    int regionFrom = -1, regionTo = -1;  ///< chosen on the ruler, in fine parts
    std::array<std::vector<State>, SynthPlayer::voiceCount> undo, redo;
    Notes clip;
    int clipLength = 0;

    // a touch
    Hand doing = Hand::idle;
    ImVec2 pressedAt{}, last{};
    double pressedTime = 0.0;
    int pressedNote = -1, pressedFine = 0, pressedPitch = 0;
    bool pressedEnd = false, changing = false, laneDown = false;
    std::uint32_t anchor = 0;
    State before;
    std::vector<float> line;
    int heardPitch = -1;
    struct { float dx, dy, across, rows; double step, pitch; } pinched{};

    // the panels
    State base;
    Ids baseIds;
    bool live = false;                   ///< the tool's work is on the notes now
    rolltools::Quantize quantizeBy;
    int quantizeGrid = 1;
    rolltools::Humanize humanizeBy;
    rolltools::Feel feelBy;
    rolltools::Generate generateBy;
    bool generating = false;
    rolltools::Chop chopBy;
    int eventPage = 0;

    // the list to pick from
    struct Item { std::string id, label; };
    struct Group { std::string name; std::vector<Item> items; };
    std::vector<Group> groups;
    std::string pickTitle;
    std::function<void(const Item&, const Group&)> picked;
    int pickGroup = 0, groupPage = 0, itemPage = 0;

    std::array<std::uint32_t, 2> sure{};
    std::bitset<128> livePitches;
};
