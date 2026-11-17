#pragma once

#include <memory>

/// @file ExternalFx.hpp
/// @brief The outboard effect: the Stardust plugin on the effects stick, reached through the
///        core's USB gadget (a stereo sound card both ways and a MIDI port, on the USB-C port).

/// @brief Runs the link to the effects stick for the STARDUST insert type.
///
/// Audio: the gadget card is opened as one duplex device (one clock: the stick's), and two
/// lock-free rings carry blocks between it and the engine, whose clock is the main interface's.
/// The two drift apart slowly; whichever ring runs long drops the excess, one that runs dry
/// fills with silence, so the delay through the stick stays near two blocks plus its own.
///
/// There is one Stardust, so one insert slot holds it at a time: the first to use it, until it
/// has been left alone for a moment. Any other STARDUST slot meanwhile passes its signal through.
///
/// MIDI: the plugin's 22 parameters go out as CC 1-22 on the gadget's port ("f_midi"), and all
/// of them again whenever the port appears, so a rebooted stick picks up the session's values.
class ExternalFx {
public:
    ExternalFx();   ///< @brief Installs itself as the effects' outboard hook (fx::setExternal).
    ~ExternalFx();
    ExternalFx(const ExternalFx&) = delete;
    ExternalFx& operator=(const ExternalFx&) = delete;

    /// @brief Open, reopen or close the link as needed. Control thread, every frame (cheap).
    /// @param engineRate the engine's sample rate, which the gadget side is opened at.
    void poll(unsigned int engineRate);
    /// @brief Set CC @p cc (1-22) to @p value (0-127), sending it if the port is open. Control thread.
    void setCc(int cc, int value);

    bool audioLinked() const;   ///< @brief Whether the gadget card is open and running.
    bool midiLinked() const;    ///< @brief Whether the gadget's MIDI port is open.
    bool inUse() const;         ///< @brief Whether a slot has used the effect in the last second.

private:
    /// @brief The hook a STARDUST slot calls (fx::ExternalHook). Audio or capture thread.
    static bool hook(void* context, const void* owner, float* left, float* right, unsigned int frames, float send, float ret);

    struct Impl;
    std::unique_ptr<Impl> impl;
};
