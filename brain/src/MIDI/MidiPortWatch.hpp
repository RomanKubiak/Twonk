#pragma once

#include <memory>
#include <string>
#include <vector>

/// @file MidiPortWatch.hpp
/// @brief MIDI devices plugged in and out, as it happens.

/// @brief Hears from ALSA itself (the sequencer's System:Announce port) which MIDI ports came and
///        which went.
///
/// Looking at the list of port names now and then is not enough. ALSA drops every connection to a
/// device when it is unplugged, but RtMidi goes on calling its port open and sending into nothing,
/// and a device plugged back in quickly has the same name and the same numbers as before: the list
/// looks as if nothing had happened. The announcements name every one of them, in order.
///
/// Twonk's own ports are left out (they come and go with every probe), and so is Midi Through.
/// ALSA is kept out of this header.
class MidiPortWatch {
public:
    /// @brief One port that came or went.
    struct Event {
        bool plugged = false;   ///< it came; else it went
        std::string name;       ///< as RtMidi names it, numbers and all: "MiniBrute:MiniBrute 36:0"
        bool in = false;        ///< it can be listened to
        bool out = false;       ///< it can be sent to
        std::string device;     ///< "USB 1c75:0401" where the kernel knows, else ""
    };

    MidiPortWatch();
    ~MidiPortWatch();
    MidiPortWatch(const MidiPortWatch&) = delete;
    MidiPortWatch& operator=(const MidiPortWatch&) = delete;

    /// @brief What came and went since the last call, in order. Never waits: call it every frame,
    ///        from one thread. The ports there at the first call are not reported.
    std::vector<Event> poll();

    /// @brief One line for the MIDI monitor: "PLUGGED IN  IN + OUT  USB 1c75:0401  (36:0)".
    static std::string describe(const Event& event);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
