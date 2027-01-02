#pragma once

#include "TON4BLE/Ton4ble.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

/// @file Arrange.hpp
/// @brief The ARRANGE page's engine: a song from its first bar to its last, on tracks.

/// @brief The whole song: tracks with clips, events and curves, and how the transport goes through it.
///
/// A track plays an instrument (a synth, a drum kit, a MIDI output), or audio through a mixer strip, or turns one thing.
/// On it lie clips (notes of its own, a stretch in which a sequencer elsewhere is heard, a sound file), single events (MIDI
/// messages, a value set, clips of the TON4BLE page started) or the points of a curve.
///
/// The song runs on the transport: while SONG is @ref on, a place in it is the transport's tick, shifted where the cycle went
/// round or SONG was switched on in the middle (@ref songAt). The transport itself never jumps, so whatever else keeps
/// time by it goes straight on. UI thread only; the App pumps it once a frame.
class Arrange final : public SessionPart {
public:
    using Target = Ton4ble::Target;
    static constexpr double beat = TransportLine::ppqn, bar = 4.0 * beat;   ///< in ticks
    static constexpr double ahead = Ton4ble::ahead;   ///< seconds that are settled: more than any sequencer plays ahead
    static constexpr int strips = 8;   ///< the mixer strips audio can go through: the LOOP racks'

    /// @brief A note of a clip, in ticks from the start of what the clip holds.
    struct Note {
        double at = 0.0, length = 6.0;
        int pitch = 60, velocity = 100;
        bool operator==(const Note& o) const { return at == o.at && length == o.length && pitch == o.pitch && velocity == o.velocity; }
    };
    /// @brief Something on a track from one moment to another.
    struct Clip {
        enum Kind : int { notes, pattern, audio, kinds } kind = notes;
        unsigned id = 0;               ///< its own as long as it is there
        double from = 0.0, length = bar;   ///< on the song, in ticks
        bool mute = false;
        double offset = 0.0;           ///< how far into what it holds it begins, in ticks (notes, and audio with @ref beats)
        /// @name Notes: what it holds goes round, if the clip is longer
        /// @{
        std::vector<Note> list;
        double content = bar;          ///< once round, in ticks
        /// @}
        std::string key;               ///< pattern: the sequencer's (Ton4ble::passes); audio: the file
        /// @name Audio
        /// @{
        double beats = 0.0;            ///< the file is played so fast that it lasts these beats; 0: as it was recorded
        double into = 0.0;             ///< without @ref beats: seconds of the file that are left out at the front
        bool around = false;           ///< again from its beginning when it is over
        float gain = 0.0f;             ///< dB
        float fadeIn = 0.0f, fadeOut = 0.0f;   ///< seconds
        /// @}
        double to() const { return from + length; }
    };
    /// @brief Something that happens once.
    struct Event {
        /// @brief What. The MIDI ones go where the track's notes go.
        enum What : int { controller, program, bend, pressure, message, value, set, launch, stopClips, whats };
        double at = 0.0;
        int what = controller;
        int a = 1, b = 64;             ///< controller: number, value; program, pressure, bend: b; set: a the row; launch: a column, b row (from 0)
        std::string key;               ///< value: as a curve's; message: its bytes in hex, "F0 7E 7F 09 01 F7"
        float v = 0.5f;                ///< value: 0..1
    };
    static const char* whatName(int what);   ///< "CONTROLLER"
    static std::vector<unsigned char> bytesOf(const std::string& hex);   ///< @brief A whole MIDI message, or nothing when it is none.
    static std::vector<unsigned char> bytesOf(const Event& e);   ///< @brief The same of a MIDI event, for channel 1; of the others nothing.

    /// @brief A point of a curve. What follows it, up to the next, is straight, bent or held.
    struct Point {
        double at = 0.0;
        float v = 0.5f;                ///< 0..1
        float bent = 0.0f;             ///< -1 quickly there .. 1 late; 0 straight
        bool hold = false;             ///< stays, and is at the next one at once
    };
    struct Track {
        enum Kind : int { instrument, audio, curve, kinds } kind = instrument;
        unsigned id = 0;
        Target to;                     ///< instrument
        int strip = 0;                 ///< audio: 0 .. strips - 1
        std::string key;               ///< curve: what it turns ("param:...", "cc:...", as Ton4ble::Clip::key)
        std::string draws;             ///< instrument: a clip drawn here is of this sequencer; "": of notes
        bool mute = false, solo = false;
        int hue = 0;
        std::vector<Clip> clips;       ///< in time, no two at once
        std::vector<Event> events;     ///< in time
        std::vector<Point> points;     ///< in time
    };
    struct Marker { double at = 0.0; std::string name; };

    /// @brief What is written: all that UNDO brings back.
    struct Song {
        std::vector<Track> tracks;
        std::vector<Marker> markers;   ///< in time
    };
    Song song;
    bool cycle = false;                ///< round and round from @ref cycleFrom to @ref cycleTo
    double cycleFrom = 0.0, cycleTo = 4.0 * bar;
    bool othersRest = false;           ///< sequencers that have no clip in the song are silent, rather than playing on
    double cursor = 0.0;               ///< where PLAY starts

    /// @brief A sound to start.
    struct Sound {
        std::uint64_t key = 0, frame = 0;
        std::string file;
        int strip = 0;
        double into = 0.0;             ///< seconds of it left out at the front
        double speed = 1.0;
        float gain = 1.0f, attack = 0.003f, release = 0.005f;   ///< a factor, seconds
    };
    /// @brief The instrument around it.
    struct Ports : Ton4ble::Ports {
        virtual void message(const Target& to, const std::vector<unsigned char>& bytes, std::uint64_t frame) = 0;   ///< any MIDI message, its channel the target's
        virtual void clips(int what, int a, int b) = 0;                  ///< Event::set, launch, stopClips
        virtual double seconds(const std::string& file) = 0;             ///< how long it is; 0: not loaded yet, or not there
        virtual bool play(const Sound& s) = 0;                           ///< @return whether it could
        virtual void stop(std::uint64_t key, std::uint64_t frame) = 0;   ///< a @ref Sound's, frame 0: now
        virtual void ended() = 0;                                        ///< the song is over
    };
    void connect(Ports& to) { ports = &to; }   ///< before anything else; not owned

    // --- writing ------------------------------------------------------------------------------------
    unsigned fresh() { return ++lastId; }      ///< an id for a clip or a track
    Track* track(unsigned id);
    Clip* clip(unsigned id, Track** in = nullptr);
    Track& add(int kind, int after = -1);      ///< @brief A track behind the one in place @p after (-1: at the end).
    /// @brief A clip onto a track; what it covers of others there makes room.
    Clip& place(Track& t, Clip c);
    void cut(Track& t, double at);             ///< @brief The clip there in two.
    Clip part(const Clip& c, double from, double to) const;   ///< @brief What of it lies between two ticks of the song.
    void clear(Track& t, double from, double to);   ///< @brief Nothing of a clip between the two.
    Clip pulled(const Clip& c, double from) const;   ///< @brief The same with its beginning at @p from, its content staying where it is.
    void insertTime(double at, double length);   ///< @brief Everything from @p at on later, on every track.
    void removeTime(double from, double to);     ///< @brief What lies there gone, what follows sooner.
    void repeat(double from, double to);         ///< @brief That stretch again behind itself, what follows later.
    static void sort(Track& t);
    double length() const;                     ///< @brief Up to the end of the bar in which the last thing ends; 0: empty.
    double contentTicks(const Clip& c) const;  ///< @brief Once through what it holds, at the tempo now; 0 not known.
    static float curveAt(const std::vector<Point>& points, double at);   ///< @brief 0..1; before the first point its value.

    // --- playing ------------------------------------------------------------------------------------
    /// @brief SONG or LOOP. Switched on while the transport runs it begins at the next bar, from @ref cursor.
    void turn(bool on);
    bool on() const { return isOn; }
    /// @brief The tick of the song at a tick of the transport, as far ahead as is settled; -1: it does not play then.
    double songAt(double tick) const;
    double heard() const { return here; }      ///< the place heard now; -1: it stands
    /// @brief Whether what the sequencer @p key (Ton4ble::passes's) plays at the transport's @p tick is heard.
    bool passes(const std::string& key, double tick) const;
    bool willPass(const std::string& key, double at) const;   ///< @brief The same at a tick of the song: before PLAY, which starts at @ref cursor.
    bool holds() const;                        ///< whether it holds any sequencer back: else everything passes
    bool owns(const std::string& key) const;   ///< whether a clip is of it
    std::optional<float> standing(const std::string& parameter) const;   ///< as Ton4ble::standing
    bool audible(const Track& t) const;        ///< neither muted nor beside a solo

    /// @brief Play what falls due up to frame @p horizon. Every frame, before the sequencers. @p stopped: the transport stands
    ///        at its start rather than paused.
    void pump(std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line, bool stopped);
    void silence();                            ///< @brief All let go of and put back, now.

    std::string capture() const override;      ///< "arrange ..." lines
    void apply(const std::string& body) override;

private:
    struct Segment { double from = 0.0, at = 0.0; bool cycle = false; double a = 0.0, b = 0.0; bool jump = true; };   ///< from a tick of the transport on: the song's tick there
    struct Piece { double tick = 0.0, from = 0.0, to = 0.0; bool fresh = false; };   ///< the transport's tick, the song's stretch; fresh: it jumped there
    struct Sounding { unsigned track; Target to; int note; double end; };
    struct Voice { std::uint64_t key; unsigned clip, track; double turn, begun, end; std::string looks; bool over = false; };
    struct Due { double tick; Event e; };
    struct Turned { std::optional<float> stood; float sent = -1.0f; };

    static double wrapped(const Segment& s, double tick);
    std::vector<Piece> pieces(double from, double to) const;
    void followCycle();
    void playNotes(const Track& t, const Piece& p, const TransportLine::Snapshot& l);
    void playAudio(double from, double until, std::int64_t now, const TransportLine::Snapshot& l);
    void send(const Track& t, const Event& e, double tick, const TransportLine::Snapshot& l);
    void chase(const Piece& p, const TransportLine::Snapshot& l);
    void start(const Track& t, const Note& n, double tick, double end, const TransportLine::Snapshot& l);
    void release(double until, bool all, const TransportLine::Snapshot& l, double at);
    void turnCurves(double at);
    std::uint64_t frameOf(double tick, const TransportLine::Snapshot& l) const;

    Ports* ports = nullptr;
    bool isOn = false, going = false, joins = false;
    unsigned lastId = 0;
    std::uint64_t lastKey = 0;
    std::vector<Segment> segments;
    double done = 0.0, settled = 0.0, here = -1.0, tempo = 120.0;
    std::int64_t clock = 0;
    std::vector<Sounding> sounding;
    std::vector<Voice> voices;
    std::vector<Due> due;
    std::map<std::string, Turned> turned;
};
