#pragma once

class Parameters;
class Parameter;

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

    /// @brief Drain pending input and write it to @p params (surface -> parameters). Control thread.
    virtual void poll(Parameters& params) = 0;

    /// @brief Reflect a changed parameter back to the surface (parameters -> surface): update a HUI
    ///        display, motor fader or LED. Called on the control thread after a change is applied.
    ///        The default ignores it, for input-only surfaces.
    virtual void sync(const Parameter& param) { (void)param; }
};
