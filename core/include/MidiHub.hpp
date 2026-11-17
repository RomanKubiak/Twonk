#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

class Prefs;

/// @file MidiHub.hpp
/// @brief Where the sequencers' notes go when they go to MIDI hardware.

/// @brief Sends notes and controllers to the MIDI destinations, on time.
///
/// A track (and later the roll and the 1601) names a destination rather than a port: ALSA
/// renumbers ports at every replug, and the session should not care which USB socket a synth
/// is in. The destinations are fixed - the odyssey board, the Evolver engine on the Teensy, and
/// four external slots whose ports are chosen in CONFIG > MIDI - so a session stores a number
/// that keeps its meaning.
///
/// The sequencer runs on the UI frame, far too coarse for a ratchet or a note-off, so messages
/// carry a delay and a thread sends each at its time. A port is opened the first time it is
/// needed and found again after a replug.
class MidiHub {
public:
    /// @brief The destinations, as a track's MIDI OUT stores them. New ones go at the end.
    enum Destination : int { off, oddy, evo, extA, extB, extC, extD, destinationCount };
    static const char* destinationName(int destination);   ///< @brief "OFF", "ODDY", "EVO", "EXT A", ...
    /// @brief The Prefs key holding the port of an external destination ("midi.ext.a"...).
    static const char* prefsKey(int destination);

    explicit MidiHub(const Prefs& prefs);
    ~MidiHub();
    MidiHub(const MidiHub&) = delete;
    MidiHub& operator=(const MidiHub&) = delete;

    /// @brief A note: on after @p delay, off @p length later. Control thread.
    /// @param channel 1-16.
    void note(int destination, int channel, int key, int velocity, double delay, double length);
    /// @brief A note on now, held until @ref noteOff: for players that know their own note
    ///        lengths (the roll, the 1601). Control thread.
    void noteOn(int destination, int channel, int key, int velocity);
    void noteOff(int destination, int channel, int key);   ///< @brief Its end, now.
    /// @brief A controller after @p delay. Control thread.
    void controller(int destination, int channel, int number, int value, double delay = 0.0);
    /// @brief Note-offs for every note still held, at once (transport stopped, track removed).
    void allNotesOff();
    /// @brief Forget the open ports, so a changed choice in CONFIG is picked up. Control thread.
    void reconnect();
    /// @brief The port a destination resolves to now, or "" (for CONFIG's notes).
    std::string portOf(int destination) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
