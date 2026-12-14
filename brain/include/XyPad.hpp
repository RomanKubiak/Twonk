#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Parameters;
class Parameter;

/// @file XyPad.hpp
/// @brief The small screen's X/Y pad: a modulation source with a physics of its own.

/// @brief A finger on the pad moves a point; the point is three parameters the MOD routes read
/// as sources - "xypad.x", "xypad.y" (0..1, y up) and "xypad.touch" (1 while a finger is on).
///
/// What the point does when the finger lets go is the pad's MODE:
///  - HOLD: it stays where it was left (a joystick without springs).
///  - SPRING: it goes back to the middle, as an analog joystick does, at the RETURN speed.
///  - BOUNCE: it flies on with the finger's speed and bounces off the edges - a ball, with
///    GRAVITY pulling it down, BOUNCE the energy a wall gives back and FRICTION slowing it.
///  - KAOSS: as Korg's Kaoss Pad: the point follows the finger, TOUCH is the effect's depth -
///    up while touched, fading out after (FADE), held on with HOLD.
///
/// REC records the point for BARS bars, then plays the take round and round (PLAY). With SYNC on
/// and the transport running, recording waits for the next bar and the take plays in step with
/// the transport; without, it starts at once and loops at the tempo on a clock of its own. A
/// finger on the pad overrides the take while it is down. The take is kept with the session.
class XyPad {
public:
    enum Mode : int { hold = 0, spring, bounce, kaoss, modeCount };
    static constexpr int pointsPerBeat = 48;   ///< the take's resolution
    static constexpr int maxBars = 8;

    struct Point {
        float x = 0.5f, y = 0.5f, touch = 0.0f;
    };
    enum class Rec { idle, armed, recording };

    /// @brief Over the parameters it reads its settings from and writes its point to (not owned).
    explicit XyPad(Parameters& params);
    /// @brief Register the pad's parameters (call once, with the others).
    static void registerParams(Parameters& params);

    /// @brief The finger, from a screen: on the pad at @p x, @p y (0..1, y up), or lifted.
    ///        @p source: 0 the small screen, 1 the visualizer's touch screen (the C2's).
    void finger(bool down, float x = 0.0f, float y = 0.0f, int source = 0);
    /// @brief Which screen the finger down is on (see finger).
    int fingerSource() const { return source; }
    /// @brief Run the pad, once a frame. @p seconds a steady clock; @p tick the transport's
    ///        (24 a beat) while @p playing; @p bpm its tempo.
    void update(double seconds, std::int64_t tick, bool playing, double bpm);

    /// @brief REC: arm (or start) a take; again while armed or recording: stop (a recording cut
    ///        short keeps what it has, rounded to whole beats).
    void record();
    void clearTake();
    Rec recState() const { return rec; }
    bool hasTake() const { return !take.empty(); }
    /// @brief Where the take is, 0..1: being recorded, or played.
    float takePosition() const { return position; }
    const std::vector<Point>& takePoints() const { return take; }
    /// @brief The point now (as written to the parameters).
    Point point() const { return now; }
    bool fingerDown() const { return down; }
    /// @brief The finger's recent path, oldest first, for the screen's trail.
    const std::vector<Point>& trail() const { return path; }

    /// @brief The take as a session record ("xyrec ..."), or "" without one.
    std::string capture() const;
    /// @brief Take a session line; @return true when it was the pad's.
    bool apply(const std::string& line);
    /// @brief Forget the take (a session without one).
    void clear() { clearTake(); }

private:
    float setting(const char* key, float fallback) const;
    void write();

    Parameters& params;
    Parameter* px = nullptr;
    Parameter* py = nullptr;
    Parameter* ptouch = nullptr;
    Point now;                    ///< the point
    float vx = 0.0f, vy = 0.0f;   ///< its speed, pad widths a second
    bool down = false;
    int source = 0;
    float fx = 0.5f, fy = 0.5f;   ///< the finger
    float lastFx = 0.5f, lastFy = 0.5f;
    double last = -1.0;           ///< the clock at the last update
    std::int64_t lastTick = -1;
    double tickTime = 0.0;        ///< when lastTick came
    double ownBeat = 0.0;         ///< the free-running beat, without the transport
    Rec rec = Rec::idle;
    double recStart = 0.0;        ///< the beat the take started on
    int recFilled = -1;           ///< the last point written
    double lastBeat = 0.0;
    std::vector<Point> take;
    double takeOffset = 0.0;      ///< where in the loop beat 0 falls (the take's start)
    float position = 0.0f;
    std::vector<Point> path;      ///< the trail
    struct Sample { double t; float x, y; };
    std::vector<Sample> recent;   ///< the finger's last positions, for the speed it is let go with
};
