#pragma once

class Parameters;

/// @file ControlSource.hpp
/// @brief Interface for external parameter automation (MIDI, I2C-HUI, ...).

/// @brief A source of external control that drives @ref Parameters in parallel with the UI.
///
/// Every editable value is a @ref Parameter, so automating it from outside means implementing this
/// interface and writing the parameters - the UI is just one more writer. @ref MidiControl is the
/// MIDI implementation; an I2C-HUI surface is added by implementing this and registering it with the
/// App alongside the others. @ref poll runs on the control thread each frame.
class ControlSource {
public:
    virtual ~ControlSource() = default;

    /// @brief Short name for logs/UI.
    virtual const char* name() const = 0;

    /// @brief Drain pending input and write it to @p params. Control thread; must not block.
    virtual void poll(Parameters& params) = 0;
};
