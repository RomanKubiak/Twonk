#pragma once

#include "TRANSPORT/TransportLine.hpp"
#include "UI/Widgets/Keyboard.hpp"

#include "imgui.h"

#include <bitset>
#include <cstdint>
#include <string>
#include <vector>

/// @file KeyArp.hpp
/// @brief The arpeggiator and HOLD every synth keyboard on the screen has, in a strip over its keys.

/// @brief What a keyboard's keys play when ARP or HOLD is on, in place of the panel playing them.
///
/// The panel hands it the keys held on the screen every frame (@ref input); the App, every frame,
/// lets each one play the notes falling due in the next stretch of the audio clock (@ref pump),
/// so the arpeggio keeps time with the sample clock, not with the screen.
/// - LATCH (@c hold): a key touched goes into the notes, touched again comes out; they play on
///   (as a chord, or arpeggiated) until LATCH or ARP is turned off. Without it, the keys held on
///   the screen - every finger: the screen takes ten touches.
/// - ARP: the held (or held over) notes one after the other, in one of @ref Mode's ways, over 1 to 4
///   octaves; SYNC steps on the transport's divisions (on the tempo when it is stopped), FREE at
///   its own rate, 0.1 to 30 steps a second.
/// - A scale: the arpeggio runs through it instead of the notes alone. The lowest key (in PLAYED the
///   first) is the tonic, and every key held starts a run of the same scale from its own place in
///   it. A scale that comes down another way than it goes up (a raga's avaroha) does so in the
///   modes that go down.
/// UI thread only.
class KeyArp {
public:
    /// @brief Where its notes go: an engine (a Seq1601 target), or a MIDI hub destination and channel.
    struct Out {
        virtual ~Out() = default;
        virtual void on(const KeyArp& arp, int note, int velocity, std::uint64_t frame) = 0;   ///< frame 0: now
        /// @brief @p note let go of at @p frame of the audio clock; 0: now.
        virtual void off(const KeyArp& arp, int note, std::uint64_t frame) = 0;
    };
    /// @brief The order the notes are played in: rising, falling, there and back, from both ends to the middle and the
    ///        other way, in thirds, the lowest between the others, a step up or down by chance, any, as they were touched.
    enum Mode : int { up, down, upDown, downUp, converge, diverge, thirds, pedal, walk, random, played, modeCount };
    static constexpr int divisionCount = 24;  ///< SYNC's divisions: 0 is the longest
    static const char* divisionName(int d);   ///< "4/1" .. "1/64T": D dotted, T triplet, Q five and S seven in the time of four
    static double divisionTicks(int d);       ///< ticks of TransportLine::ppqn, not always whole
    static const char* modeName(int m);       ///< "UP-DN", as the strip has it
    /// @brief A scale the arpeggio can run through.
    struct Scale {
        const char* group;                    ///< "INDIAN", "" for the Western ones
        const char* name;                     ///< "YAMAN"
        std::uint16_t up, down;               ///< bit n: n semitones over the tonic; going up, coming down
    };
    static int scaleCount();                  ///< 0 is OFF: the notes held, as they are
    static const Scale& scaleAt(int s);       ///< scale @p s, held to 0 .. scaleCount() - 1
    static constexpr float slowest = 0.1f, fastest = 30.0f;   ///< FREE, steps a second, in tenths

    /// @brief One time round of @p mode, the note of each step: @p held, in the order touched, over @p octaves or through @p scale.
    static std::vector<int> sequence(const std::vector<int>& held, int mode, int scale, int octaves);

    /// @brief An arp on the App's list (@ref all) for as long as it lives. The engines' are made by @ref of.
    explicit KeyArp(int target = -1);
    ~KeyArp();
    KeyArp(const KeyArp&) = delete;
    KeyArp& operator=(const KeyArp&) = delete;

    /// @brief The KeyArp of engine @p target (a Seq1601::Target): one each, kept for the program's life.
    static KeyArp& of(int target);
    /// @brief Every KeyArp there is (the engines' and the CTRLR instances'), for the App to pump.
    static const std::vector<KeyArp*>& all();

    /// @brief Every arp's settings for the session file, an "arp" record for each one not at its
    ///        defaults (steps, modes and scales by name: a table may grow). The notes latched are not in it.
    static std::string capture();
    /// @brief Back to the defaults, all of them, the notes latched let go: before a session's records.
    static void resetAll();
    void reset();                     ///< @brief The settings at their defaults, nothing latched.
    /// @brief A session's record, what follows "arp ". One for an instance that is not there waits for it.
    static void restore(const std::string& record);
    /// @brief The name a hub one's (a CTRLR instance's) record goes by, without spaces, not starting
    ///        with a digit; takes the record waiting for it.
    void setKey(const std::string& name);

    // the settings (the strip changes them)
    bool on = false, hold = false, sync = true;   ///< ARP, LATCH, SYNC (else FREE)
    /// @brief Its place in the divisions (see @ref divisionName), its @ref Mode, its scale (0: OFF) and its range, 1 to 4 octaves.
    int division = 14 /* 1/16 */, mode = up, scale = 0, octaves = 1;
    float hz = 8.0f;                              ///< FREE's rate; @ref setHz keeps it on the tenths
    void setHz(float v);                          ///< 0.1 to 30, in tenths
    float gate = 0.5f;                             ///< how much of a step its note sounds, held to 0.05 .. 0.95
    int velocity = 100;                            ///< MIDI, of every note it plays

    int target = -1;               ///< a Seq1601::Target, or -1: the hub's
    int hubDestination = -1, hubChannel = 0;   ///< when target is -1: a MidiHub destination and the channel, from 0

    /// @brief Whether it plays the keys (ARP or LATCH on); the panel then doesn't.
    bool takes() const { return on || hold; }
    /// @brief The keys held on the screen now.
    void input(const std::bitset<128>& down);
    /// @brief The notes it holds and the one sounding, to light on the keys.
    std::bitset<128> lit() const;
    /// @brief Play what falls due up to frame @p horizon (the audio clock at @p now).
    void pump(Out& out, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line);
    /// @brief Let go of everything it plays, now.
    void silence(Out& out);

private:
    std::string key;                  ///< see @ref setKey
    std::string settings() const;     ///< @brief As the record has them, after the name.
    void apply(const std::string& fields);
    std::vector<int> order;           ///< the notes held (or held over), in the order played
    std::bitset<128> lastDown, sounding;
    std::int64_t nextFrame = -1;      ///< the next step's frame, -1: not running
    std::int64_t lastFrame = -1;      ///< the last one's, -1: none yet
    std::int64_t nextStep = 0;        ///< on the transport: the next step, counted in divisions from its start
    double stepTicks = 0.0;           ///< the division that is counted in
    bool onTicks = false;
    int position = 0;
    std::uint32_t seed = 0x2545F491u;
    struct Pending { int note; std::int64_t frame; bool sent; };
    std::vector<Pending> offs;        ///< note-offs to come: sent when due (a slow step's is seconds away), kept till they have passed
    int nextNote(const std::vector<int>& seq);
    void endAll(Out& out);            ///< @brief The offs not sent yet, now.
};

namespace widgets {
/// @brief The strip over a keyboard: ARP, LATCH, SYNC / FREE, the rate, the mode, the scale, the octaves.
void arpStrip(const char* id, ImVec2 pos, ImVec2 size, KeyArp& arp);
/// @brief The strip (its height taken from the top of @p size) and the keyboard under it. When the
///        arp @ref KeyArp::takes the keys it is given them; @p lit gets the arp's notes too.
KeyboardResult arpKeyboard(const char* id, ImVec2 pos, ImVec2 size, Keyboard& kb, std::bitset<128> lit, KeyArp& arp);
/// @brief The strip's height, for a panel laying out its keyboard.
float arpStripHeight();
}  // namespace widgets
