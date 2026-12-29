#pragma once

#include <chrono>
#include <cstdint>
#include <deque>

/// @file ClockFollower.hpp
/// @brief A MIDI clock coming in, made into a tempo and a position.

/// @brief Takes the clock's messages with the time each came, and draws the line they lie on.
///
/// The ticks of a MIDI clock come a millisecond or so early or late, 24 a beat: the time between two
/// says little about the tempo. A line fitted through the last four beats gives it to a few
/// hundredths of a BPM, and where the clock is now to a fraction of a millisecond. When the ticks
/// leave the line (the tempo was turned) it is drawn from the newest ones again. Pure: no MIDI, no
/// threads; the times are given to it.
class ClockFollower {
public:
    using Time = std::chrono::steady_clock::time_point;   ///< the steady clock's, as MIDI input stamps it

    /// @brief What is known now.
    struct Line {
        bool ticking = false;       ///< the clock comes in
        bool running = false;       ///< between its START / CONTINUE and its STOP: @ref tick is its position
        double tick = 0.0;          ///< the clock's newest tick, 24 a beat; counted from anywhere while not running
        Time at{};                  ///< when it was due
        double bpm = 0.0;           ///< 0: not known yet (it takes four ticks)
        double from = 0.0;          ///< the tick the last START or CONTINUE began on
        std::uint32_t starts = 0;   ///< STARTs and CONTINUEs so far (each once its first tick came)
        std::uint32_t stops = 0;    ///< STOPs so far
        std::uint64_t count = 0;    ///< ticks so far
    };

    /// @brief One message: clock (F8), START (FA), CONTINUE (FB), STOP (FC), SONG POSITION (F2).
    ///        Any other is let by.
    void message(const unsigned char* bytes, std::size_t count, Time at);
    Line line(Time now) const;   ///< what is known; @p now says whether the clock still comes
    void reset();   ///< @brief Another clock, or this one was unplugged. The counts of starts and stops stay.

    static constexpr double silence = 0.5;   ///< seconds without a tick, and the clock is gone

private:
    void tick(Time at);
    void fit();

    struct Tick { double n, t; };   ///< its number, and seconds from @ref origin
    std::deque<Tick> ticks;
    Time origin{};
    double number = 0.0;            ///< the newest tick's, since the last reset
    double lastSeconds = 0.0;
    double slope = 0.0, base = 0.0; ///< seconds a tick, and tick 0's time
    double bpm = 0.0;               ///< as given out: it moves when the measured one really has
    int off = 0;                    ///< ticks in a row on the same side of the line, + late, - early
    bool running = false, starting = false;
    double from = 0.0;              ///< see Line::from
    double nextPosition = 0.0;      ///< of the next tick, while running or about to be
    std::uint32_t starts = 0, stops = 0;
    std::uint64_t total = 0;
};
