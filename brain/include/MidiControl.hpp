#pragma once

#include "ControlSource.hpp"

#include <memory>
#include <string>
#include <vector>

/// @file MidiControl.hpp
/// @brief MIDI control source: maps incoming MIDI CC to parameters.

/// @brief A @ref ControlSource that reads a MIDI input port and maps Control Change messages to
/// parameters, so a knob/fader controller automates the same parameters the UI edits.
///
/// Non-blocking: @ref poll drains queued messages on the control thread. Bindings (CC -> parameter)
/// are set with @ref bind, or learned later. RtMidi is kept out of this header via @ref Impl.
class MidiControl : public ControlSource {
public:
    MidiControl();
    ~MidiControl();
    MidiControl(const MidiControl&) = delete;
    MidiControl& operator=(const MidiControl&) = delete;

    /// @brief Open a MIDI input port by index, or a virtual port when @p port < 0.
    /// @return @c true on success.
    bool open(int port = -1);

    /// @brief The MIDI input ports there are to listen to, the app's own left out.
    std::vector<std::string> inputPorts() const;

    /// @brief Listen to the input port called @p port, or to the virtual port when it is "".
    ///
    /// Bindings are kept. A port that is not there leaves the virtual one open.
    /// @return @c true if the named port (or the virtual one, for "") opened.
    bool openNamed(const std::string& port);

    /// @brief The hardware port being listened to, or "" for the virtual port.
    const std::string& portName() const;

    /// @brief Listen to these hardware inputs as well as the virtual port (CONFIG > MIDI's
    ///        devices marked CONTROL); one not there now is looked for again at the next call.
    void listen(const std::vector<std::string>& ports);

    /// @brief Map a MIDI CC number to a parameter id (0..1 of the CC scales the parameter's range).
    void bind(int cc, const std::string& paramId);

    const char* name() const override { return "MIDI"; }
    void poll(Parameters& params) override;
    void sync(const Parameter& param) override;  ///< Send a bound parameter back out as a CC.

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
