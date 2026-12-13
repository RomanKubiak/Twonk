#pragma once

#include "TransportLine.hpp"
#include "Widgets/Keyboard.hpp"

#include "imgui.h"

#include <bitset>
#include <cstdint>
#include <vector>

/// @file KeyArp.hpp
/// @brief The arpeggiator and HOLD every synth keyboard on the screen has, in a strip over its keys.

/// @brief What a keyboard's keys play when ARP or HOLD is on, in place of the panel playing them.
///
/// The panel hands it the keys held on the screen every frame (@ref input); the App, every frame,
/// lets each one play the notes falling due in the next stretch of the audio clock (@ref pump),
/// so the arpeggio keeps time with the sample clock, not with the screen.
/// - LATCH (@ref hold): a key touched goes into the notes, touched again comes out; they play on
///   (as a chord, or arpeggiated) until LATCH or ARP is turned off. Without it, the keys held on
///   the screen - every finger: the screen takes ten touches.
/// - ARP: the held (or held over) notes one after the other - UP, DOWN, UP-DN, RANDOM or in the
///   order played - over 1 to 4 octaves; SYNC steps on the transport's divisions (on the tempo
///   when it is stopped), FREE at its own rate.
/// UI thread only.
class KeyArp {
public:
    /// @brief Where its notes go: an engine (a Seq1601 target), or a MIDI hub destination and channel.
    struct Out {
        virtual ~Out() = default;
        virtual void on(const KeyArp& arp, int note, int velocity, std::uint64_t frame) = 0;   ///< frame 0: now
        virtual void off(const KeyArp& arp, int note, std::uint64_t frame) = 0;
    };
    enum Mode : int { up, down, upDown, random, played, modeCount };
    static constexpr int divisionCount = 6;
    static const char* divisionName(int d);   ///< "1/4" .. "1/32"
    static int divisionTicks(int d);          ///< ticks of TransportLine::ppqn
    static const char* modeName(int m);
    static constexpr float rates[] = {1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 25, 30};   ///< FREE, steps a second
    static constexpr int rateCount = static_cast<int>(sizeof rates / sizeof rates[0]);

    explicit KeyArp(int target = -1);
    ~KeyArp();
    KeyArp(const KeyArp&) = delete;
    KeyArp& operator=(const KeyArp&) = delete;

    /// @brief The KeyArp of engine @p target (a Seq1601::Target): one each, kept for the program's life.
    static KeyArp& of(int target);
    /// @brief Every KeyArp there is (the engines' and the CTRLR instances'), for the App to pump.
    static const std::vector<KeyArp*>& all();

    // the settings (the strip changes them)
    bool on = false, hold = false, sync = true;   ///< ARP, LATCH, SYNC (else FREE)
    int division = 3, rate = 6, mode = up, octaves = 1;
    float gate = 0.5f;
    int velocity = 100;

    int target = -1;               ///< a Seq1601::Target, or -1: the hub's
    int hubDestination = -1, hubChannel = 0;   ///< when target is -1

    /// @brief Whether it plays the keys (ARP or HOLD on, or notes still sounding) - the panel doesn't.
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
    std::vector<int> order;           ///< the notes held (or held over), in the order played
    std::bitset<128> lastDown, sounding;
    std::int64_t nextFrame = -1;      ///< the next step's frame, -1: not running
    std::int64_t nextTick = 0;
    bool onTicks = false;
    int position = 0, direction = 1;
    std::uint32_t seed = 0x2545F491u;
    struct Pending { int note; std::int64_t frame; };
    std::vector<Pending> offs;        ///< note-offs queued, until their frame has passed
    std::vector<int> sequence() const;
    int nextNote(const std::vector<int>& seq);
};

namespace widgets {
/// @brief The strip over a keyboard: ARP, LATCH, SYNC / FREE, the rate, the mode, the octaves.
void arpStrip(const char* id, ImVec2 pos, ImVec2 size, KeyArp& arp);
/// @brief The strip (its height taken from the top of @p size) and the keyboard under it. When the
///        arp @ref KeyArp::takes the keys it is given them; @p lit gets the arp's notes too.
KeyboardResult arpKeyboard(const char* id, ImVec2 pos, ImVec2 size, Keyboard& kb, std::bitset<128> lit, KeyArp& arp);
/// @brief The strip's height, for a panel laying out its keyboard.
float arpStripHeight();
}  // namespace widgets
