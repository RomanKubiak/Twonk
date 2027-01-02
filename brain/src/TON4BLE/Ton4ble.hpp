#pragma once

#include "POLY/PolySeq.hpp"
#include "SESSION/Session.hpp"
#include "TRANSPORT/TransportLine.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/// @file Ton4ble.hpp
/// @brief The TON4BLE page's engine: a grid of clips started in time, and the songs recorded from playing it.

/// @brief A grid of clips, one playing in each column at most.
///
/// Pressing a clip's start queues it: it begins on the next line of the QUANT grid of the transport, and what played in its
/// column ends there. What a column plays is a list of @ref Span in transport ticks, decided a little further ahead than
/// anything is played (@ref ahead), so that the notes, the switches and the sources it holds back all agree on the moment.
///
/// A clip is a pattern of notes (a PolySeq), a chord arpeggiated, a curve that turns a parameter or a MIDI controller, or a
/// source: a sequencer elsewhere in the instrument that is heard only while a clip of it plays (@ref passes).
///
/// A song is the same spans written down: recorded from what was started, edited, and played back into the columns.
/// UI thread only; the App pumps it once a frame.
class Ton4ble final : public SessionPart {
public:
    static constexpr int columns = 16, rows = 32, songs = 8, points = 64;   ///< @c points: of a curve
    static constexpr double bar = 4.0 * TransportLine::ppqn;   ///< in ticks
    static constexpr double ahead = 0.14;   ///< seconds: what is less far off is settled. More than any source plays ahead

    /// @brief What a clip is.
    enum Kind : int { notes, arp, curve, source, kinds };
    static const char* kindName(int kind);   ///< "NOTES"
    /// @brief What comes after a clip has been through its times: again; silence; the next clip down its column.
    enum Then : int { loop, once, next, thens };
    static const char* thenName(int then);   ///< "THEN STOP"

    /// @brief Where a clip's notes go.
    struct Target {
        /// @brief Which of the members below says it.
        enum Where : int { none, engine, kit, midi } where = none;
        int number = 0;      ///< engine: as HiveView::targetKind has it (samplers, drums, synths); midi: a MidiHub destination
        int channel = 1;     ///< midi: 1..16
        std::string name;    ///< kit: a tab of the DRUMS page
        std::string save() const;                        ///< "engine:37", "kit:TR-909", "midi:9:1", "-"
        static Target load(const std::string& text);     ///< none for what it cannot read
        bool operator==(const Target& o) const { return save() == o.save(); }   ///< the same place
    };

    /// @brief One clip.
    struct Clip {
        int kind = notes;
        Target to;                        ///< notes, arp
        int then = loop, times = 1;       ///< see @ref Then; 1..16
        int length = 2;                   ///< arp, curve, source: once through, a place in @ref lengthName
        PolySeq seq{0};                   ///< notes
        /// @name An arpeggio
        /// @{
        std::vector<int> chord{60, 63, 67};   ///< in the order they were chosen
        int division = 14, mode = 0, scale = 0, octaves = 1, velocity = 100;   ///< KeyArp's
        float gate = 0.5f;
        /// @}
        /// @name A curve
        /// @{
        std::string key;                  ///< "param:chip.1.p3" and the like (ModMatrix), or "cc:<destination>:<channel>:<number>"
        std::array<float, points> at{};   ///< 0..1
        bool smooth = true;               ///< straight lines between the points; else steps
        float low = 0.0f, high = 1.0f;    ///< where 0 and 1 are on what it turns; low may be over high
        /// @}
        std::string from;                 ///< source: its key, see @ref passes

        double ticks() const;             ///< once through
        float value(double tick) const;   ///< a curve's, @p tick from its start: 0..1 of what it turns
        std::vector<int> arpeggio() const;   ///< the note of each step, once round
        std::string save() const;         ///< in one line
        void load(const std::string& line);   ///< @ref save's; what is not said is as new

    private:
        friend class Ton4ble;
        struct Sounding { int note; double end; };
        std::vector<Sounding> on;         ///< the arpeggio's
        double done = 0.0;                ///< the arpeggio's tick up to which it went out
        bool going = false;
    };
    static constexpr int lengths = 8;
    static const char* lengthName(int length);   ///< "1/4 BAR" .. "16 BARS"
    static double lengthTicks(int length);

    /// @brief The instrument around it.
    struct Ports {
        virtual ~Ports() = default;
        virtual void on(const Target& to, int note, int velocity, std::uint64_t frame) = 0;   ///< frame 0: now
        virtual void off(const Target& to, int note, std::uint64_t frame) = 0;
        virtual void turn(const std::string& key, float value) = 0;           ///< a curve's key, 0..1
        virtual std::optional<float> stands(const std::string& key) = 0;      ///< its value in its own units; none: it has none to go back to
        virtual void putBack(const std::string& key, float value) = 0;        ///< @ref stands's
        virtual void sourceStarts(const std::string& key) { (void)key; }      ///< a clip of it was started: a sequencer with a switch of its own is on
        virtual void start() = 0;   ///< the transport
    };
    static std::string packed(const std::string& s);     ///< @brief A name without spaces, as a session line has it: "TR%20909".
    static std::string unpacked(const std::string& s);   ///< @brief @ref packed's back.
    void connect(Ports& to) { ports = &to; }   ///< before anything else; not owned

    // --- the grid -------------------------------------------------------------------------------------
    Clip* clip(int column, int row) const;   ///< null: an empty cell, or none
    Clip& make(int column, int row, int kind);          ///< in place of what is there
    void put(int column, int row, const std::string& saved);   ///< @brief Clip::save's text, in place of what is there.
    void erase(int column, int row);
    bool rowUsed(int row) const;
    int quant = 3;                     ///< a place in @ref quantName
    bool emptyStops = true;            ///< a set started stops the columns it has no clip for
    static constexpr int quants = 6;
    static const char* quantName(int q);
    static double quantTicks(int q);

    // --- playing ----------------------------------------------------------------------------------------
    void launch(int column, int row);  ///< @brief At the next line; the transport starts if it stands. Nothing for an empty cell.
    void launchSet(int row);           ///< @brief The whole row.
    void stop(int column);             ///< @brief At the next line.
    void stopAll();
    /// @brief The clip's own button: starts it; playing, stops it; waiting to start, lets it be.
    void press(int column, int row);
    enum State : int { idle, waiting, playing, ending };
    State state(int column, int row) const;   ///< as it is heard now
    double phase(int column, int row) const;  ///< how far through it is, 0..1; -1 not playing
    int playingRow(int column) const;         ///< -1: none

    /// @brief Whether what the source @p key plays at tick @p tick is heard: always when no clip is of it, else while one plays.
    ///        Keys: "notes:<owner>", "roll:<voice>", "seq:<owner>", "drums:<tab>".
    bool passes(const std::string& key, double tick) const;
    bool hasSources() const;           ///< whether any clip is of a source: else everything passes
    bool owns(const std::string& key) const;   ///< whether any clip is of that source
    /// @brief A parameter's own value while a curve holds it elsewhere, in its units: what a session is to have.
    std::optional<float> standing(const std::string& parameter) const;

    /// @brief Play what falls due up to frame @p horizon. Every frame, before the sources are played.
    void pump(std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line);
    void silence();   ///< @brief Every note let go of, everything turned put back, now; nothing plays.

    // --- the songs ---------------------------------------------------------------------------------------
    /// @brief A clip playing in a song, in ticks from the song's start.
    struct Block {
        int column = 0, row = 0;
        double from = 0.0, to = bar;
        double offset = 0.0;           ///< how far into the clip it begins
        bool operator==(const Block& o) const { return column == o.column && row == o.row && from == o.from && to == o.to && offset == o.offset; }
    };
    /// @brief One of the songs.
    struct Song {
        std::vector<Block> blocks;     ///< no two of a column at once
        double length = 0.0;           ///< in ticks; 0: nothing is in it
    };
    std::array<Song, songs> songList;
    int song = 0;                      ///< the one shown and played
    bool songLoops = false;
    void placeBlock(Song& s, Block b);   ///< @brief In; what it covers of others in its column makes room, the song grows to hold it.
    void playSong(double from = 0.0);  ///< @brief At the next bar, from a tick of it.
    void stopSong();
    bool songPlaying() const { return songOn; }
    double songAt() const;             ///< the tick of it heard now, -1: it does not play
    /// @brief Writes what is started from the next bar on into the first empty song (all full: the one shown); again: to the
    ///        bar's end, and done. The transport stopping ends it too.
    void record();
    bool recording() const { return recFrom >= 0.0; }
    double recorded() const;           ///< ticks so far, below 0 before its bar

    std::string capture() const override;            ///< "ton4ble ..." lines
    void apply(const std::string& body) override;    ///< everything as those lines have it, silent

private:
    static constexpr double forever = std::numeric_limits<double>::infinity();
    /// @brief A clip playing in a column, in transport ticks.
    struct Span {
        int row = 0;
        double from = 0.0, origin = 0.0, to = forever;   ///< origin: the tick that is the clip's first
        bool song = false, ended = false;
    };
    struct Out;   ///< a clip's PolySeq's way out
    using Held = std::map<std::pair<int, int>, Target>;   ///< (cell, note): where its note-on went

    static int cell(int column, int row) { return row * columns + column; }
    void noteOn(int cell, const Target& to, int note, int velocity, std::uint64_t frame);
    void noteOff(int cell, int note, std::uint64_t frame);
    void quiet(int column, int row, std::uint64_t frame);
    void cut(int column, double tick);      ///< from @p tick on nothing
    double line(double grid) const;         ///< the next line of a grid that is not settled yet
    void rewind();
    void playSpan(int column, Span& s, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line);
    void playArp(int cell, Clip& c, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line);
    void turnCurves(bool running);
    void songAhead(double settled);
    void log(int column, const Span& s, double until);
    void finishRecording(double end);

    Ports* ports = nullptr;
    std::array<std::unique_ptr<Clip>, static_cast<std::size_t>(columns * rows)> cells;
    std::array<std::vector<Span>, static_cast<std::size_t>(columns)> spans;
    Held held;
    struct Turned { std::optional<float> stood; float sent = -1.0f; };
    std::map<std::string, Turned> turned;   ///< what the curves hold
    double tick = 0.0, settled = 0.0;       ///< heard now; and up to where everything is decided
    bool running = false;
    bool songOn = false;
    double songFrom = 0.0, songDone = 0.0;  ///< the tick of the transport its start is on; up to where its blocks are in the columns
    double recFrom = -1.0, recTo = forever;
    std::vector<Block> taken;
};
