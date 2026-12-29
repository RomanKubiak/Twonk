#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

/// @file MidiThru.hpp
/// @brief MIDI THRU: input ports patched straight to destinations of the hub.

class MidiHub;
class Prefs;

/// @brief MIDI THRU: an external input port patched straight to one of the hub's destinations
///        (a synth inside, an Evolver, a MIDI device...), everything it sends passed on as it is.
///
/// The ROUTING page makes the patches; they are kept in the prefs by the port's name, so they
/// find their ports again after a replug or a reboot. A port is opened only while patched.
class MidiThru {
public:
    /// @brief Over the hub it sends through and the prefs the patches are kept in (neither owned).
    MidiThru(MidiHub& hub, Prefs& prefs);
    ~MidiThru();

    /// @brief The input ports there are now ("US-16x08 MIDI IN", ...), the core's own left out.
    std::vector<std::string> ports();
    /// @brief Where port @p name goes: a hub destination, or 0 (MidiHub::off) for nowhere.
    int destination(const std::string& name) const;
    /// @brief Patch port @p name to @p destination (0: unpatch); kept in the prefs.
    void patch(const std::string& name, int destination);
    /// @brief Open the patched ports that have appeared, close the ones that went (call now and
    ///        then, from the UI thread).
    void refresh();
    /// @brief The port @p alsaName was unplugged: closed, for @ref refresh to open again. UI thread.
    void portGone(const std::string& alsaName);

private:
    struct Route;
    void save();
    MidiHub& hub;
    Prefs& prefs;
    mutable std::mutex lock;
    std::vector<std::unique_ptr<Route>> routes;
    std::vector<std::string> lastPorts;
};
