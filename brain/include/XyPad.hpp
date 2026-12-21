#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

class Parameters;
class Parameter;

/// @file XyPad.hpp
/// @brief The X/Y pad: a modulation source with a physics of its own, played by up to three fingers.

/// @brief Each finger on the pad moves a point of its own, the first finger the first point.
/// A point is three parameters the MOD routes read as sources: "xypad.x", "xypad.y" (0..1, y up)
/// and "xypad.touch" (1 while a finger is on) for the first; "xypad.x2" .. "xypad.touch3" for
/// the second and third.
///
/// What a point does when its finger lets go is the pad's MODE:
///  - HOLD: it stays where it was left (a joystick without springs).
///  - SPRING: it goes back to the middle, as an analog joystick does, at the RETURN speed.
///  - BOUNCE: it flies on with the finger's speed and bounces off the edges - a ball, with
///    GRAVITY pulling it down, BOUNCE the energy a wall gives back and FRICTION slowing it.
///  - KAOSS: as Korg's Kaoss Pad: the point follows the finger, TOUCH is the effect's depth -
///    up while touched, fading out after (FADE), held on with HOLD.
///
/// REC records the points for BARS bars, then plays the take round and round (PLAY). With SYNC
/// on and the transport running, recording waits for the next bar and the take plays in step
/// with the transport; without, it starts at once and loops at the tempo on a clock of its own.
/// A finger on the pad overrides its point of the take while it is down. The take is kept with
/// the session.
class XyPad {
public:
    enum Mode : int { hold = 0, spring, bounce, kaoss, modeCount };
    static constexpr int points = 3;           ///< fingers, each a point
    static constexpr int pointsPerBeat = 48;   ///< the take's resolution
    static constexpr int maxBars = 8;

    struct Point {
        float x = 0.5f, y = 0.5f, touch = 0.0f;
    };
    using Frame = std::array<Point, points>;   ///< the points at one moment
    enum class Rec { idle, armed, recording };

    /// @brief Over the parameters it reads its settings from and writes its points to (not owned).
    explicit XyPad(Parameters& params);
    /// @brief Register the pad's parameters (call once, with the others).
    static void registerParams(Parameters& params);
    /// @brief The id of point @p which's (0-based) @p axis: "x", "y" or "touch".
    static std::string pointId(int which, const char* axis)
    {
        return std::string("xypad.") + axis + (which > 0 ? std::to_string(which + 1) : std::string());
    }
    /// @brief Whether @p id is one of the points' parameters, which the pad alone writes.
    static bool isPointParam(const std::string& id)
    {
        for (int p = 0; p < points; ++p)
            for (const char* axis : {"x", "y", "touch"})
                if (id == pointId(p, axis)) return true;
        return false;
    }
    /// @brief A point's parameter as the ROUTES page names it ("PAD X1"), or "" for another.
    static std::string pointLabel(const std::string& id)
    {
        for (int p = 0; p < points; ++p)
            for (const char* axis : {"x", "y", "touch"})
                if (id == pointId(p, axis)) return std::string("PAD ") + (axis[0] == 't' ? "TOUCH" : axis[0] == 'x' ? "X" : "Y") + std::to_string(p + 1);
        return {};
    }

    /// @brief Finger @p which (0..2) from a screen: on the pad at @p x, @p y (0..1, y up), or
    ///        lifted. @p source: 0 the small screen, 1 the visualizer's touch screen (the C2's),
    ///        2 the strip.
    void finger(int which, bool down, float x = 0.0f, float y = 0.0f, int source = 0);
    /// @brief The first finger (the C2's touch screen has one).
    void finger(bool down, float x = 0.0f, float y = 0.0f, int source = 0) { finger(0, down, x, y, source); }
    /// @brief Which screen the first point's finger is on (see finger).
    int fingerSource(int which = 0) const { return ball(which).source; }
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
    const std::vector<Frame>& takePoints() const { return take; }
    /// @brief Whether a point moves by itself now (a ball flying, a spring going back, a KAOSS
    ///        depth fading, the take playing) or under a finger: the screens keep their full
    ///        frame rate for it.
    bool moving() const;
    /// @brief Point @p which now (as written to the parameters).
    Point point(int which = 0) const { return ball(which).now; }
    bool fingerDown(int which = 0) const { return ball(which).down; }
    /// @brief Whether point @p which has been played (by a finger or the take): one never played
    ///        rests in the middle and is not drawn.
    bool used(int which) const { return ball(which).used; }
    /// @brief Finger @p which's recent path, oldest first, for the screen's trail.
    const std::vector<Point>& trail(int which = 0) const { return ball(which).path; }

    /// @brief The take as a session record ("xyrec ..."), or "" without one.
    std::string capture() const;
    /// @brief Take a session line; @return true when it was the pad's.
    bool apply(const std::string& line);
    /// @brief Forget the take (a session without one).
    void clear() { clearTake(); }

private:
    struct Sample { double t; float x, y; };
    /// @brief One point and the finger that plays it.
    struct Ball {
        Point now;                    ///< the point
        float vx = 0.0f, vy = 0.0f;   ///< its speed, pad widths a second
        bool down = false;
        bool used = false;
        int source = 0;
        float fx = 0.5f, fy = 0.5f;   ///< the finger
        std::vector<Point> path;      ///< the trail
        std::vector<Sample> recent;   ///< the finger's last positions, for the speed it is let go with
        Parameter* px = nullptr;
        Parameter* py = nullptr;
        Parameter* ptouch = nullptr;
    };
    const Ball& ball(int which) const;
    float setting(const char* key, float fallback) const;
    void move(Ball& b, int mode, float dt);
    void write();

    Parameters& params;
    std::array<Ball, points> balls;
    double last = -1.0;           ///< the clock at the last update
    std::int64_t lastTick = -1;
    double tickTime = 0.0;        ///< when lastTick came
    double ownBeat = 0.0;         ///< the free-running beat, without the transport
    Rec rec = Rec::idle;
    double recStart = 0.0;        ///< the beat the take started on
    int recFilled = -1;           ///< the last frame written
    double lastBeat = 0.0;
    std::vector<Frame> take;
    double takeOffset = 0.0;      ///< where in the loop beat 0 falls (the take's start)
    float position = 0.0f;
};
