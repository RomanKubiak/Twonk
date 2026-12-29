#pragma once

#include "SESSION/Prefs.hpp"
#include "SAMPLER/SamplePacks.hpp"
#include "Sequencer.hpp"
#include "UI/View.hpp"

#include <string>
#include <vector>

class Parameters;
class Parameter;
class ParamLocks;

/// @file SequencerView.hpp
/// @brief What the step screens of the DRUMS page have in common: the grid, its gestures, the step menu.

/// @brief A step cell drawn this frame (screen position), used to hit-test touches.
struct StepCell {
    int track;      ///< Track index.
    int step;       ///< Step index.
    ImVec2 center;  ///< Centre on screen.
    float radius;   ///< Hexagon circumradius.
    int lane = -1;  ///< The parameter lock lane it is of, -1: the track itself.
    ImVec2 half{};  ///< A lane's cell: half its size.
};

/// @brief A step-sequencer screen (x0x): per track a hexagon naming it and 16 hexagon steps of the page.
///
/// The base of the sampler and drum synth screens: they differ in what a track is called, its
/// colours, its properties and its picker, and each shows its own block of the sequencer's tracks.
///
/// Tapping a track's options hexagon opens full-screen edit mode: the edited track moves to the
/// top as the only visible row and its properties panel fills the rest of the view down to the
/// menu bar. Tapping the hexagon again leaves edit mode.
///
/// Steps take three touch gestures:
/// - tap: toggle the step;
/// - drag sideways from a step: paint - every step the finger crosses (in any row) is set to the
///   opposite of the first step's state, so one stroke fills or clears a run; a mostly vertical
///   drag scrolls the track list instead;
/// - long press: opens the step menu, a hex flower around the step whose six petals set the step's
///   VEL, PITCH, CUT, RESO, DECAY and STUTTER (ratchet: 1-16 sub-hits, drawn as that many small
///   hexagons in the step). Drag a petal up/down to change it, tap a petal to reset it, tap the
///   middle to toggle the step, tap outside to close.
class SequencerView : public View {
public:
    /// @brief Construct over the sequencer it edits and the parameters its panels drive (not owned).
    /// @param kind The tracks this screen shows: its lane of the sequencer.
    /// @param sequencer The sequencer it edits (not owned).
    /// @param params The parameters its panels drive (not owned).
    SequencerView(Sequencer& sequencer, Parameters& params, Sequencer::Kind kind);
    /// @brief Construct a screen over every track in use, of all kinds (the x0x screen); ADD
    ///        TRACK then asks which kind.
    SequencerView(Sequencer& sequencer, Parameters& params);

    void draw(ImVec2 pos, ImVec2 size) override;

    /// @brief Open or close a track's full-screen edit mode.
    /// @param trackIndex Track to edit, or <0 to leave edit mode.
    /// @param expanded   Target edit state.
    /// @param animate    Unused; kept for call-site compatibility.
    void setExpanded(int trackIndex, bool expanded, bool animate = true);

    /// @brief Open the step menu of @p step on @p trackIndex (as a long press on it would).
    void openStepMenu(int trackIndex, int step);

    /// @brief What the parameter lock lanes can lock, and its names and values (not owned); null: no lanes.
    void setLocks(const ParamLocks* l) { locks = l; }
    /// @brief The list of parameters to lock, for lane @p lane of track @p index (-1: a new one).
    void openLockPicker(int index, int lane);

    /// @brief Until a list is given its own order: every choice A to Z (true), or filed by
    ///        group in the choices' own order (the old global Prefs::pickerSort).
    static inline bool pickerByName = false;
    /// @brief Where each list's own order is kept (Prefs::pickerSortOf + its key); null: nowhere.
    static inline Prefs* pickerPrefs = nullptr;

protected:
    /// @brief What a track is called on its hexagon.
    struct TrackNames {
        std::string title;     ///< Large text.
        std::string subtitle;  ///< Small text under it.
    };

    virtual TrackNames trackNames(int index) const = 0;           ///< @brief The names of a track.
    virtual const TrackPalette& trackPalette(int index) const = 0;///< @brief The colours of a track.
    /// @brief The full-screen properties panel for the edited track.
    virtual void drawProperties(int index, ImVec2 pos, ImVec2 size) = 0;
    virtual const char* pickerTitle() const = 0;                  ///< @brief The picker's heading.
    /// @brief Which list the picker shows, for its sort order kept apart from the others'
    ///        (a drum model's presets, a machine's sounds...): by default the heading.
    virtual std::string pickerListKey(int index) const { (void)index; return pickerTitle(); }
    virtual int pickerCount(int index) const = 0;                 ///< @brief Choices in the picker.
    virtual int pickerCurrent(int index) const = 0;               ///< @brief The chosen one, or -1.
    virtual std::string pickerName(int index, int item) const = 0;///< @brief The name of a choice.
    virtual void pickerChoose(int index, int item) = 0;           ///< @brief Act on a choice.
    /// @brief Whether the picker stays open after a choice, for the next (a drum's presets: each
    ///        is heard as it is tapped); CLOSE or a tap beside it closes it.
    virtual bool pickerStaysOpen(int index) const { (void)index; return false; }
    /// @brief Another list to go back to from this one ("MACHINES", from its sounds), or "" for none.
    virtual std::string pickerBackName(int index) const { (void)index; return {}; }
    /// @brief Go back to it.
    virtual void pickerBack(int index) { (void)index; }
    /// @brief Groups the choices are filed in (a column beside them); below 2, one plain list.
    virtual int pickerGroupCount(int index) const { (void)index; return 0; }
    /// @brief The name of a group.
    virtual std::string pickerGroupName(int index, int group) const { (void)index; (void)group; return {}; }
    /// @brief The group a choice is in.
    virtual int pickerGroupOf(int index, int item) const { (void)index; (void)item; return 0; }

    /// @brief LEN, MUTE, OUT, DIVISION and the MIDI OUT (destination, channel, note), as three
    ///        rows of the panel, and a line of help. @return the y below them.
    float drawCommonRows(int index, float x, float y, float width);
    /// @brief Rows @ref drawCommonRows takes, for the panels that size a box around them.
    static constexpr int commonRows = 4;

    /// @brief The GROOVE box (Groove.hpp) with SWING in it: its preset, its knobs and, where there
    ///        is room, a bar for each step as it will play.
    void drawGroove(int index, ImVec2 pos, ImVec2 size);
    /// @brief How tall @ref drawGroove needs to be at @p width.
    static float grooveHeight(float width);
    /// @brief Whether a TRACK box and a GROOVE box go side by side in @p width.
    static bool grooveBeside(float width);

    /// @brief The tracks the list shows, in order: this screen's lane (every track in use, on
    ///        the x0x screen). The DRUMS screen's tabs show a part of it.
    virtual std::vector<int> listedTracks() const;
    /// @brief Whether ADD TRACK is offered: a track of a kind it adds is free.
    virtual bool roomToAdd() const;
    /// @brief ADD TRACK was tapped: add one of this screen's kind, or ask which kind.
    virtual void addTrackTapped();

    const ParamLocks* locks = nullptr;   ///< See @ref setLocks.
    Sequencer& sequencer;     ///< Edited sequencer (not owned).
    Parameters& params;       ///< Parameters the panels edit (not owned).
    bool pickerOpen = false;  ///< The picker overlay is showing.
    bool groovePicker = false;///< The picker lists the GROOVE presets, not the screen's own choices.
    int lockPicker = -2;      ///< The lock lane the picker is for, -1: a new one, -2: it lists something else.
    int pickerGroup = -1;     ///< The group the picker shows; -1: the chosen item's, when it opens.
    int pickerGroupTrack = -1;///< The track @ref pickerGroup was picked for.

private:
    friend class X0xView;   ///< hands each track to the screen of its kind

    /// @brief Whether @p index is one of this screen's tracks.
    bool ownsTrack(int index) const
    {
        return index >= 0 && index < Sequencer::trackTotal && (allKinds || Sequencer::kindOf(index) == kind) &&
               sequencer.isActive(index);
    }
    /// @brief The "add which kind of track?" choice over the view, for @ref addAsk.
    void drawAddAsk(ImVec2 pos, ImVec2 size);
    /// @brief The "remove this track?" question over the view, for @ref removeAsk.
    void drawRemoveAsk(ImVec2 pos, ImVec2 size);

    /// @brief Draw one track row (options hexagon + 16 step hexagons). @return its height.
    float drawTrackRow(Track& track, int index, ImVec2 pos, float width, bool editing);
    /// @name The parameter locks (ParamLock.hpp): a lane under the track for each, its steps as bars that show the
    ///       value; a tap turns one on or off, dragging sideways paints, up or down on a lit one sets its value,
    ///       and holding it opens VALUE and STUTTER.
    /// @{
    static float laneHeight(float width);
    float drawLanes(Track& track, int index, ImVec2 pos, float width);   ///< @return their height.
    /// @brief In edit mode: the lanes, scrolling when they are many, and + PARAMETER LOCK. @return their height.
    float drawLaneEditor(Track& track, int index, ImVec2 pos, ImVec2 size);
    void drawLockMenu(ImVec2 pos, ImVec2 size);
    plock::Lane* laneOf(int track, int lane) const;
    /// @}
    void drawHeader(Track& track, int index, ImVec2 pos, float width, bool editing);  ///< @brief Options hexagon.
    void drawSteps(Track& track, int trackIndex, ImVec2 pos, float width);  ///< @brief The 16 step hexagons.
    /// @brief The full-screen picker overlay.
    void drawPicker(int index, ImVec2 pos, ImVec2 size);
    /// @name What the picker lists: the GROOVE presets, or the screen's own choices.
    /// @{
    std::string listKey(int index) const;
    int listCount(int index) const;
    int listCurrent(int index) const;
    std::string listName(int index, int item) const;
    void listChoose(int index, int item);
    int listGroupCount(int index) const;
    std::string listGroupName(int index, int group) const;
    int listGroupOf(int index, int item) const;
    /// @}
    /// @brief The parameter of a GROOVE setting of track @p index.
    Parameter* grooveParam(int index, int field) const;
    /// @brief Long press / paint / tap state machine over the step cells (run once per frame after
    ///        the rows are drawn, while the cells' positions are known).
    void updateGesture();
    /// @brief Step under a screen point, or nullptr. @return the cell drawn there this frame.
    const StepCell* cellAt(ImVec2 point) const;
    /// @brief The step menu (hex flower) for @ref menuTrack / @ref menuStep, over the whole view.
    void drawStepMenu(ImVec2 pos, ImVec2 size);
    Sequencer::Kind kind;    ///< Which tracks this screen shows (unless @ref allKinds).
    bool allKinds = false;   ///< Every kind: the x0x screen.
    bool addAsk = false;     ///< The kind of a new track is being asked for.
    int removeAsk = -1;      ///< Track whose removal is being asked about, or -1.
    int removeLane = -1;     ///< ...or of this lock lane of it only.
    std::vector<plock::Choice> lockChoices;   ///< What the lock picker lists.
    std::vector<std::string> lockGroups;      ///< ...and their groups.
    int lockTrack = -1;      ///< Its track.
    bool headerHeld = false; ///< The current press on a track's hexagon became a long press.
    int editingTrack = -1;   ///< Track in full-screen edit mode, or -1 for the list.

    /// @brief What a finger that went down on a step is doing.
    enum class Gesture {
        none,      ///< No finger on a step.
        pending,   ///< Down, not yet moved or held long enough to decide.
        paint,     ///< Sideways drag: setting every crossed step to @ref paintOn.
        scroll,    ///< Vertical drag: the list scrolls, steps are left alone.
        consumed,  ///< Long press opened the menu: ignore the rest of this touch.
        value,     ///< Up or down on a lit lock: its value.
        nudge,     ///< Two fingers held on a step: the first moves it in time.
    };
    Gesture gesture = Gesture::none;  ///< Current step gesture.
    int pressTrack = -1;              ///< Track of the step the finger went down on.
    int pressStep = -1;               ///< That step's index.
    int pressLane = -1;               ///< Its lock lane, -1: the track itself.
    float valueStart = 0.0f;          ///< The lock's value when the drag began.
    ImVec2 pressPos{};                ///< Where the finger went down.
    bool paintOn = false;             ///< State painted onto crossed steps.
    std::vector<StepCell> cells;       ///< Step cells drawn this frame, for hit-testing.

    int menuTrack = -1;               ///< Track whose step menu is open, or -1.
    float stepSpacing = 0.0f;         ///< pixels from one step to the next, as drawn
    float nudgeStart = 0.0f;          ///< the step's nudge when the move began
    int menuStep = -1;                ///< Step the menu edits.
    int menuLane = -1;                ///< The lock lane it is of, -1: the track itself.
    ImVec2 menuAnchor{};              ///< Centre of that step on screen when the menu opened.
    bool menuAnchorPending = false;   ///< Opened without a touch: anchor on the step's cell once drawn.
    int menuPress = -1;               ///< Petal (0-5), 6 = middle, -2 = outside, -1 = no touch.
    bool menuMoved = false;           ///< The current menu touch has dragged (not a tap).
    float menuValue = 0.0f;           ///< Value of the dragged petal when the finger went down.
};
