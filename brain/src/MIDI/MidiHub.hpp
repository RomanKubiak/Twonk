#pragma once

#include "CELLS/FxLines.hpp"
#include "99E/Rack99.hpp"
#include "CELLS/Synths.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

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
    enum Destination : int { off, oddy, evo, extA, extB, extC, extD, chip, destinationCount, device0 = destinationCount };
    /// @brief The MIDI devices of CONFIG > MIDI: each output enabled there has a slot, its own
    ///        destination number from @c device0, kept for good so a session's MIDI OUT stays put.
    static constexpr int maxDevices = 64;
    /// @brief Every insert cell that takes MIDI at once, each on the channel it picks: what sessions from
    ///        before @ref fxOut say; no list offers it (internal).
    static constexpr int vacmodOut = device0 + maxDevices;
    /// @brief The drone synths: channel 1 plays drone 1, channel 2 drone 2 (internal).
    static constexpr int droneOut = vacmodOut + 1;
    /// @brief The Schaltwerk's MIDI input: notes and controllers to it feed its effects (internal).
    static constexpr int schaltwerkIn = droneOut + 1;
    /// @brief The first Pro-One, any channel (internal; the others: @ref synthOut).
    static constexpr int proOneOut = schaltwerkIn + 1;
    /// @brief The MC-202: its synth, played live (internal).
    static constexpr int mc202Out = proOneOut + 1;
    /// @brief The Wasp: its synth, played live (internal).
    static constexpr int waspOut = mc202Out + 1;
    /// @brief The first PIF, played live (internal).
    static constexpr int pifOut = waspOut + 1, laikaOut = pifOut + 1;   ///< the first Laika
    static constexpr int slicerOut = laikaOut + 1;   ///< the LOOP page's SLICER
    static constexpr int polyOut = slicerOut + 1;     ///< the POLY page's synth: every message, any channel
    /// @brief The insert effects that take MIDI, one by one: each cell's line (FxLines.hpp), any channel.
    static constexpr int fxOut = polyOut + 1;
    /// @brief The ACID and POLY pages' synths past the first of each kind (Synths.hpp).
    static constexpr int moreSynthsOut = fxOut + fxlines::count;
    static constexpr int rackOut = moreSynthsOut + synths::more;   ///< The 99€ page's modular rack: every message, channels 1-16.
    static constexpr int lamaOut = rackOut + 1;   ///< The ACID page's Acid Lamas, one each.
    static constexpr int vcs3Out = lamaOut + synths::each;   ///< Its VCS3s, one each.
    static constexpr int manglerOut = vcs3Out + synths::each;   ///< Its MANGLERs, one each.
    static constexpr int avrOut = manglerOut + synths::each;   ///< Its AVRs, one each.
    /// @brief How many destination numbers there are; the hub keeps a port for each.
    static constexpr int allDestinations = avrOut + synths::each;
    /// @brief The destination of synth @p index (from 0) of @p kind (synths::Kind), of those that come and go.
    static constexpr int synthOut(int kind, int index)
    {
        if (kind == synths::lama) return lamaOut + index;
        if (kind == synths::vcs3) return vcs3Out + index;
        if (kind == synths::mangler) return manglerOut + index;
        if (kind == synths::avr) return avrOut + index;
        constexpr int first[synths::kinds] = {proOneOut, waspOut, pifOut, laikaOut, lamaOut, vcs3Out, manglerOut, avrOut, polyOut};
        return index > 0 ? moreSynthsOut + synths::moreOf(kind, index) : first[kind];
    }
    /// @brief Which synth @p destination is, the other way round; kind -1 when it is none.
    static constexpr synths::Id synthOf(int destination)
    {
        for (int k = 0; k < synths::kinds; ++k)
            for (int i = 0; i < synths::each; ++i)
                if (synthOut(k, i) == destination) return {k, i};
        return {};
    }
    /// @brief Whether it is an insert effect's line (from @ref fxOut).
    static bool isFx(int destination) { return destination >= fxOut && destination < fxOut + fxlines::count; }
    /// @brief Whether it is a slot of CONFIG > MIDI's devices, enabled or not.
    static bool isDevice(int destination) { return destination >= device0 && destination < device0 + maxDevices; }
    static const char* destinationName(int destination);   ///< @brief "OFF", "ODDY", "EVO", a device's name...
    /// @brief An ALSA port's name as a person would say it: "Teensy MIDIx4:Teensy MIDIx4 MIDI 1 20:0"
    ///        is "Teensy MIDIx4 MIDI 1" (the client's name, where the port repeats it, and ALSA's numbers off).
    static std::string displayName(const std::string& alsaName);
    /// @brief The Prefs key holding the port of an external destination ("midi.ext.a"...).
    static const char* prefsKey(int destination);
    /// @brief A device slot's Prefs key: "midi.dev.3" (its port's name), with @p field
    ///        ".out", ".clock", ".in", ".control" ("1" when on).
    static std::string deviceKey(int slot, const char* field = "");
    /// @brief The Prefs key naming the one device the transport's MIDI clock comes from (SYNC: MIDI).
    static constexpr const char* clockInKey = "midi.clockin";
    /// @brief What a MIDI OUT chooser lists: OFF, the board, the Evolver engine, CHIP, every
    ///        enabled device - and @p current, whatever it is. Any thread that is the UI's.
    static std::vector<int> outputChoices(int current);
    /// @brief The enabled device slot whose port name, or the name given it in CONFIG > MIDI, holds
    ///        @p fragment (any case): its destination, and its port's name in @p port. @c off
    ///        when there is none. A ctrlr6 file's "port": "prophet" finds its module this way.
    static int deviceNamed(const std::string& fragment, std::string* port = nullptr);
    /// @brief Read the devices from Prefs again (names, enabled outputs, clock out). Control thread.
    void refreshDevices();

    /// @brief Starts the sending thread; ports are opened when first needed. @p prefs is not owned.
    explicit MidiHub(const Prefs& prefs);
    ~MidiHub();
    MidiHub(const MidiHub&) = delete;
    MidiHub& operator=(const MidiHub&) = delete;

    /// @brief A note: on after @p delay, off @p length later. Control thread.
    /// @param channel 1-16.
    /// @param destination the output port's index.
    /// @param key MIDI note number.
    /// @param velocity 1-127.
    /// @param delay seconds from now to the note on.
    /// @param length seconds from the note on to its note off.
    void note(int destination, int channel, int key, int velocity, double delay, double length);
    /// @brief A note on now, held until `noteOff`: for players that know their own note
    ///        lengths (the roll, the 1601). Control thread.
    void noteOn(int destination, int channel, int key, int velocity);
    void noteOff(int destination, int channel, int key);   ///< @brief Its end, now.
    /// @brief A controller after @p delay. Control thread.
    void controller(int destination, int channel, int number, int value, double delay = 0.0);
    /// @brief Any message, now, as it is: SysEx, NRPN parts, a pitch bend. Control thread.
    void send(int destination, const std::vector<unsigned char>& bytes);
    /// @brief The same after @p delaySeconds (a note-off among them survives allNotesOff).
    void send(int destination, const std::vector<unsigned char>& bytes, double delaySeconds);
    /// @brief Run @p call on the hub's thread after @p delaySeconds: for outputs with links of
    ///        their own (the Evolvers). @p ending marks a note-off, which allNotesOff keeps.
    void callAt(double delaySeconds, std::function<void()> call, bool ending = false);
    /// @brief A program change, now. Control thread.
    void program(int destination, int channel, int number);
    /// @brief Send MIDI clock (24 a beat, with START / STOP / CONTINUE) to @p destination, or stop.
    ///        Control thread.
    void setClock(int destination, bool on);
    /// @brief The transport, every frame: the clock starts, stops and changes tempo with it.
    ///        Tick @p anchorTick is due at @p anchorTime (when the audio it goes with is heard);
    ///        START goes out then, and every tick on its time from there.
    void follow(bool playing, bool paused, double bpm, double anchorTick, std::chrono::steady_clock::time_point anchorTime);
    /// @brief Clock ticks sent since the last START, or -1 while stopped. Any thread.
    long long clockTicks() const;
    /// @brief Ports the clock must not go to: ones something else already clocks (the Evolver
    ///        link's synced units) - two clocks on one port would be twice the tempo. UI thread.
    void setClockSkip(const std::vector<std::string>& ports);
    /// @brief Keep the clock running while the transport is stopped (24 a beat at its tempo, no
    ///        START), so a device has its tempo locked before it starts. Prefs "midi.clockstopped".
    void setClockWhileStopped(bool on);
    /// @brief Note-offs for every note still held, at once (transport stopped, track removed).
    void allNotesOff();
    /// @brief Forget the open ports, so a changed choice in CONFIG is picked up. Control thread.
    void reconnect();
    /// @brief The port @p alsaName (as RtMidi names it, numbers and all) was unplugged: closed, as
    ///        ALSA dropped the connection though RtMidi still calls it open. The other ports are
    ///        left alone. Control thread.
    void portGone(const std::string& alsaName);
    /// @brief The port @p alsaName was plugged in: a destination that goes to it opens it on its
    ///        next message, and one taking the clock joins the running song with SONG POSITION and
    ///        CONTINUE on the next 16th. Control thread.
    void portCame(const std::string& alsaName);
    /// @brief The clock output as it is, in a line for CONFIG: the tempo measured from the ticks
    ///        really sent, and to which ports. Control thread.
    std::string clockState();
    /// @brief The port a destination resolves to now, or "" (for CONFIG's notes).
    std::string portOf(int destination) const;
    /// @brief Deliver @p destination's messages to @p sink instead of a port (CHIP: the app's
    ///        own chips, the channel naming the slot). Called on the hub's thread, on time.
    void setInternal(int destination, std::function<void(const unsigned char*, std::size_t)> sink);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
