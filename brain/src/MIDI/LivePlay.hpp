#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class MidiHub;

/// @file LivePlay.hpp
/// @brief MIDI controllers play the instrument on screen.

/// @brief Every MIDI input that sends notes plays the instrument the screen shows: the ACID page's
///        303, Pro-One, MC-202 or Wasp, the CHIP slot, the drone, an odyssey voice, a CTRLR
///        instance's device... Pitch bend, the mod wheel and the other controllers go the same way.
///        On the DRUMS page the notes play the current kit tab's tracks.
///
/// "Unless specified otherwise": a port patched on the ROUTING page (MIDI THRU) keeps going there,
/// the ports the core reads for its own modules (the odyssey board, the Evolvers, a CTRLR
/// instance's MIDI IN) are left alone, and CONFIG > MIDI can take a device off (PLAY). The App
/// works those out (@ref listen) and says where the notes go (@ref setRoute), every frame.
///
/// Messages are handled on the input's own thread, at once, for every route the hub can take
/// (its sends are thread-safe, and the internal synths take MIDI through it). The 303s and the
/// drum tracks are played from the control thread: those wait in a queue for @ref take, a frame
/// at most. A note's end goes where its start went, whatever the screen shows by then; a port that is
/// unplugged while keys are down has them, its pedals and its bend let go.
class LivePlay {
public:
    /// @brief Where the notes go now.
    struct Route {
        /// @brief Who gets them: nobody, a destination of the hub, an Evolver unit, or the control thread
        ///        through @ref take.
        enum Kind { none, hub, evolver, queued } kind = none;   ///< what the numbers below mean
        int destination = 0;   ///< hub: MidiHub's destination
        int channel = 0;       ///< hub: 0-15
        int unit = 0;          ///< evolver: the unit; queued: what the App makes of it (a 303, the drums)
        /// @brief The same place, number for number.
        bool operator==(const Route& o) const
        {
            return kind == o.kind && destination == o.destination && channel == o.channel && unit == o.unit;
        }
    };
    /// @brief A message held for the control thread, with the route it was meant for.
    struct Queued {
        Route route;   ///< where it goes
        std::array<unsigned char, 3> bytes{};   ///< status, data 1, data 2; the status with the controller's own channel, 0 what a short one lacks
    };
    /// @brief What sends a short message to an Evolver unit (on the hub's thread).
    using EvolverSend = std::function<void(int unit, int status, int data1, int data2)>;

    /// @brief Over the hub (not owned) that sends, and what sends to the Evolvers. Listens to nothing yet.
    LivePlay(MidiHub& hub, EvolverSend evolver);
    ~LivePlay();
    LivePlay(const LivePlay&) = delete;
    LivePlay& operator=(const LivePlay&) = delete;

    /// @brief Where the notes go from now on. UI thread.
    void setRoute(const Route& route);
    /// @brief Where the notes go now. Any thread.
    Route route() const;
    /// @brief Listen to every input port there is but those in @p exclude, the core's own, and
    ///        the modules not in @p include; one that has gone is closed, one that came is opened.
    ///        UI thread, now and then.
    void listen(const std::vector<std::string>& exclude, const std::vector<std::string>& include);
    /// @brief The port @p alsaName was unplugged: closed, for @ref listen to open again. UI thread.
    void portGone(const std::string& alsaName);
    /// @brief A message that came from no port, as the computer's keyboard makes them: @p from names it. UI thread.
    void hear(const std::string& from, const std::vector<unsigned char>& message);
    /// @brief The ports listened to now, as people call them.
    std::vector<std::string> ports() const;
    /// @brief A note a controller played, whatever it was routed to.
    struct Heard {
        bool on = false;   ///< pressed; else let go
        /// @brief The note and its velocity, 0-127; let go, the release's velocity.
        int note = 0, velocity = 0, channel = 0;   ///< 0-15
        std::chrono::steady_clock::time_point at;   ///< when it came in
    };
    /// @brief The notes since the last call (the recorder's, the note sequencers'). UI thread.
    std::vector<Heard> takeHeard();
    /// @brief The messages for the control thread since the last call.
    std::vector<Queued> take();
    /// @brief A controller's control change delivered to a hub destination, for the page that
    ///        shows that device (CTRLR) to show it too.
    struct Forwarded {
        /// @brief MidiHub's destination it went to.
        int destination = 0, channel = 0;   ///< the channel it went out on, 0-15
        std::array<unsigned char, 3> bytes{};   ///< as the controller sent it, its own channel in the status
    };
    /// @brief The control changes delivered to hub destinations since the last call. UI thread.
    std::vector<Forwarded> takeForwarded();
    /// @brief Seconds since a note last came in (large when none has).
    double sinceNote() const;

    /// @brief Whether a port is one of the core's own (its virtual ports, the ALSA through port).
    static bool ownPort(const std::string& alsaName);
    /// @brief Whether a port is one of the modules (the odyssey board, an Evolver Teensy, the
    ///        prophet...): left out unless CONFIG > MIDI turns PLAY on for it.
    static bool modulePort(const std::string& name);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
