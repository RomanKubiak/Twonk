#pragma once

#include "Arrange.hpp"
#include "ClipAudio.hpp"
#include "TON4BLE/Ton4bleView.hpp"
#include "UI/View.hpp"
#include "UI/Widgets/Neon.hpp"
#include "UI/Widgets/PathPicker.hpp"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

/// @file ArrangeView.hpp
/// @brief The ARRANGE page: the whole song on its tracks, and an editor for whatever on it is chosen.

/// @brief The ARRANGE page (Arrange plays it).
class ArrangeView final : public View {
public:
    /// @brief What the page asks the app for. All of them set before it is drawn.
    struct World {
        const Ton4bleView::World* clips = nullptr;   ///< targets, knobs, sequencers, playing a note: the TON4BLE page's
        std::function<void(double tick)> locate;     ///< the song from there
        std::function<bool()> playing;
        std::function<void()> toggle;                ///< SONG or LOOP
        std::function<double()> tempo;
        std::function<std::shared_ptr<const ClipAudio::Sound>(const std::string& file)> sound;   ///< null: not there, or not yet
        std::function<std::string(const std::string& file)> soundError;
        std::function<float(const std::string& key)> turned;                 ///< what a curve's key stands at, 0..1
        std::function<std::string(const std::string& key, float v)> valueText;
        std::function<bool(const std::string& key, Arrange::Clip& out, Ton4ble::Target& to)> patternNotes;   ///< a sequencer's pattern as notes
        std::function<void(const Ton4ble::Target& to, const Arrange::Event& e)> send;   ///< now
        std::function<widgets::PathEntries()> files;
        std::function<std::string(const std::string& key, double& beats)> takeFile;   ///< one of @ref files as a clip's key; @c beats: what it lasts, 0 unknown
    };
    explicit ArrangeView(Arrange& song) : arrange(song) {}
    World world;   ///< the app's

    const char* name() const override { return "ARRANGE"; }
    const char* alias() const override { return "song"; }
    LiveTarget liveTarget() const override;   ///< what the chosen track plays
    void draw(ImVec2 pos, ImVec2 size) override;
    void left() override { letGo(); }
    void demo();   ///< @brief Something in it, for the screenshots (TWONK_ARRANGE).

private:
    using Clip = Arrange::Clip;
    using Track = Arrange::Track;
    using Event = Arrange::Event;
    enum class Tool : int { hand, draw, event, cut, erase, count };
    enum class What { nothing, track, clip, event, point, marker, fresh };   ///< what the editor under the lanes is for
    enum class Doing { idle, pressed, pan, move, longer, sooner, movePart, sketch, wipe, pinch, done };
    struct Hit { int track = -1; What what = What::nothing; int index = -1; int zone = 0; };   ///< zone: -1 a clip's beginning, 1 its end

    // --- ArrangeView.cpp: the song ---
    static ImU32 hueOf(const Track& t);
    std::string nameOf(const Track& t);
    std::string sourceName(const std::string& key);
    std::string clipName(const Clip& c);
    const std::vector<Ton4bleView::Source>& sources();
    void tools(float y);
    void overview(float y, float h);
    void ruler(float y, float h);
    void lanes(float top, float foot);
    void heads(float top, float foot);
    void hand(float top, float foot);
    void clipPicture(const Clip& c, float x, float y, float w, float h, ImU32 colour);
    void wave(const Clip& c, float x, float y, float w, float h, ImU32 colour, double from, double span);
    void eventPicture(const Track& t, const Event& e, float x, float y, float h, bool chosen);
    Hit hit(ImVec2 m, float top) const;
    void tap(const Hit& h, double t, float value);
    void drag(ImVec2 m, float top);
    void addAt(int track, double t);
    float xOf(double t) const { return laneX + static_cast<float>((t - first) / span) * laneW; }
    double tOf(float x) const { return first + static_cast<double>((x - laneX) / laneW) * span; }
    double grid() const;
    double down(double t) const;      ///< to the grid's line before it
    double near(double t) const;      ///< to the nearest line
    double place() const;             ///< the song's, heard or the cursor's
    void fitSong();

    // --- ArrangeEdit.cpp: the chosen ---
    void editor(float top, float foot);
    void editTrack(Track& t, float top, float foot);
    void editFresh(float top, float foot);
    void editNotes(Track& t, Clip& c, float top, float foot);
    void editAudio(Track& t, Clip& c, float top, float foot);
    void editPattern(Track& t, Clip& c, float top, float foot);
    void editEvent(Track& t, Event& e, float top, float foot);
    void editPoint(Track& t, float top, float foot);
    void editMarker(float top, float foot);
    bool sourceButtons(const std::string& current, float top, float foot, std::string& picked);
    void pickTarget(unsigned track);
    void pickKnob(unsigned track);
    void pickFile(unsigned track, double at, unsigned clip);
    void generators();                ///< @brief A track for each sequencer there is.
    void hear(const Ton4ble::Target& to, int note, int velocity);
    void letGo();

    void remember(const std::string& what = {});   ///< @brief For UNDO; the same @p what again within a moment is one step.
    void back(std::vector<Arrange::Song>& from, std::vector<Arrange::Song>& to);
    void choose(What what, unsigned track = 0, unsigned clip = 0, int index = -1);
    void copy();
    void paste(double at);
    void erase();
    bool sure(const char* id, const char* word, float x, float y, float w, float h);

    Arrange& arrange;
    widgets::Neon ui;
    Tool tool = Tool::hand;
    int snap = 2;
    bool follow = true, full = false;
    double first = 0.0, span = 16.0 * Arrange::bar;   ///< ticks shown
    float laneX = 240.0f, laneW = 1700.0f, tall = 84.0f, scroll = 0.0f, shownH = 100.0f;
    What chosen = What::nothing;
    unsigned trackId = 0, clipId = 0;
    int part = -1;                    ///< the event, point or marker chosen
    // a finger on the lanes
    Doing doing = Doing::idle;
    Hit grabbed;
    ImVec2 pressedAt{}, last{};
    double pressedTick = 0.0, firstWas = 0.0;
    float scrollWas = 0.0f;
    bool changed = false;
    Arrange::Song before;
    struct { float dx, dy, tall; double span, tick; float lane; } pinched{};
    double rangeFrom = -1.0;
    // the notes' editor
    double noteFirst = 0.0, noteSpan = 4.0 * Arrange::bar, noteLength = 6.0;
    float noteTop = 72.0f, noteRows = 24.0f;
    int note = -1, noteVelocity = 100, noteSnap = 4;
    unsigned noteClip = 0;            ///< whose view that is
    Doing noteDoing = Doing::idle;
    int noteZone = 0;
    Clip noteBefore;
    ImVec2 notePressed{};
    double noteFirstWas = 0.0;
    float noteTopWas = 0.0f;
    struct { float dx, dy, rows; double span, tick; float pitch; } notePinched{};
    Ton4ble::Target heardTo;
    int heardNote = -1;
    double heardUntil = 0.0;
    // the rest
    std::vector<Arrange::Song> undo, redo;
    std::string lastEdit, sureOf;
    double lastEditAt = 0.0, sureAt = -9.0;
    std::vector<Clip> clipBoard;
    std::vector<Event> eventBoard;
    int page = 0;
    std::vector<Ton4bleView::Source> sourceList;
    double sourcesAt = -9.0;
    std::map<std::string, std::string> names;
    double namesAt = -9.0;
};
