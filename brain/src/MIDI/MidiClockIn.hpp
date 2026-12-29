#pragma once

#include "TRANSPORT/ClockFollower.hpp"

#include <memory>
#include <string>

/// @file MidiClockIn.hpp
/// @brief The MIDI clock from the one device marked CLOCK IN.

/// @brief Listens to one device's clock on a thread of its own, so every tick has the time it came,
///        whatever the frame rate. ALSA is kept out of this header.
class MidiClockIn {
public:
    MidiClockIn();
    ~MidiClockIn();
    MidiClockIn(const MidiClockIn&) = delete;
    MidiClockIn& operator=(const MidiClockIn&) = delete;

    /// @brief The device to listen to (its port, with or without ALSA's numbers); "" = none. One not
    ///        there now is taken when it is plugged in. Control thread, like the rest.
    void setDevice(const std::string& port);
    /// @brief The device chosen, as given to @ref setDevice, there or not.
    const std::string& device() const;
    bool connected() const;                             ///< @brief Whether it is there.
    /// @brief The port @p alsaName was unplugged: if it was the clock's, it is let go and the clock forgotten.
    void portGone(const std::string& alsaName);
    /// @brief The port @p alsaName came: taken if it is the device chosen.
    void portCame(const std::string& alsaName);
    ClockFollower::Line line() const;                   ///< @brief The clock as it is now.

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
