#pragma once

#include "TRANSPORT/ClockFollower.hpp"
#include "TRANSPORT/Transport.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

/// @file MidiSync.hpp
/// @brief The transport following a MIDI clock (SYNC: MIDI).

/// @brief Once a frame: starts, stops and steers the transport as the clock says.
///
///  - its START plays from the top, CONTINUE from its position, STOP pauses there;
///  - while it only ticks, its tempo is taken, and a song played from here stays on its ticks;
///  - PLAY pressed here while it runs joins it where it is; STOP pressed here holds until its next
///    START, or PLAY;
///  - a clock that goes quiet leaves the transport as it is, at the last tempo.
class MidiSync {
public:
    /// @brief Follow the clock for this frame. Control thread.
    /// @param transport what is started, stopped and steered.
    /// @param l the clock as it is now (MidiClockIn::line).
    /// @param frameHeardAt the audio frame heard at a time (Engine::frameHeardAt).
    /// @return whether the clock sets the tempo now.
    template <typename FrameHeardAt>
    bool follow(Transport& transport, const ClockFollower::Line& l, FrameHeardAt&& frameHeardAt)
    {
        const bool stopped = l.stops != stops;
        if (l.starts != starts) {
            starts = l.starts;
            begin = l.running;
            if (begin && transport.isPlaying()) {   // over again: everyone who follows sees it stop first
                transport.stop();
                stops = l.stops;
                return true;
            }
        }
        if (stopped) {
            stops = l.stops;
            if (!l.running) {
                begin = false;
                if (transport.isPlaying()) transport.pause();
            }
        }
        if (!l.ticking) {
            begin = false;
            count = l.count;
            return false;
        }
        const std::int64_t frame = static_cast<std::int64_t>(std::llround(frameHeardAt(l.at)));
        const double bpm = l.bpm > 0.0 ? l.bpm : transport.tempo();
        if (begin) {
            // Its first tick was heard before anyone here could play it, and maybe a few more if the
            // screen was slow. The transport starts on that first one a moment from now, so no step
            // is lost and whoever follows us gets a START, and catches up from the next look on.
            begin = false;
            const bool fresh = (l.tick - l.from) * 60.0 / (24.0 * bpm) < 0.25;
            const std::int64_t soon = transport.now() + static_cast<std::int64_t>(0.01 * transport.snapshot().rate);
            transport.playAt(std::max(frame, soon), fresh ? l.from : l.tick, bpm);
            count = l.count;
            return l.bpm > 0.0;
        }
        if (l.bpm <= 0.0) return false;
        if (l.count == count) return true;
        count = l.count;
        if (!transport.isPlaying()) {
            transport.setTempo(bpm);
            return true;
        }
        double tick = l.tick;
        if (!l.running) tick = std::round(transport.snapshot().tickAt(frame));   // on its ticks, whichever they are
        errorMs = transport.align(frame, tick, bpm) * 1000.0;
        return true;
    }

    /// @brief SYNC was just switched to MIDI: what the clock did before is not news.
    void begins(const ClockFollower::Line& l)
    {
        starts = l.starts;
        stops = l.stops;
        count = l.count;
        begin = false;
    }
    double error() const { return errorMs; }   ///< @brief ms the transport was ahead of the clock, at the last look.

private:
    std::uint32_t starts = 0, stops = 0;
    std::uint64_t count = 0;
    bool begin = false;
    double errorMs = 0.0;
};
