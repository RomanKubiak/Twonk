#pragma once

#include <memory>

/// @file ExternalFx.hpp
/// @brief The outboard effect: the Stardust plugin on the effects host, reached through the
///        core's USB gadget (a sound card both ways and a MIDI port, on the USB-C port).

/// @brief Runs the link to the effects stick for the STARDUST insert type.
///
/// Audio: the gadget card is opened as one duplex device (one clock: the stick's), and two
/// lock-free rings carry blocks between it and the engine, whose clock is the main interface's.
/// The two drift apart slowly; whichever ring runs long drops the excess, one that runs dry
/// fills with silence, so the delay through the stick stays near two blocks plus its own.
///
/// The host runs up to four Stardust units, one per stereo pair of the card (8 channels: four;
/// a stereo gadget: one). A STARDUST insert picks its unit; one insert holds a unit at a time
/// (the first to use it, until it has been left alone for a moment), and any other insert on that
/// unit - or on a unit the card has no channels for - passes its signal through.
///
/// MIDI: each unit's 22 parameters go out as CC 1-22 on MIDI channel unit + 1, on the gadget's
/// port ("f_midi"), and all of them again whenever the port appears, so a restarted host picks
/// up the session's values.
class ExternalFx {
public:
    ExternalFx();   ///< @brief Installs itself as the effects' outboard hook (fx::setExternal).
    ~ExternalFx();
    ExternalFx(const ExternalFx&) = delete;
    ExternalFx& operator=(const ExternalFx&) = delete;

    /// @brief Open, reopen or close the link as needed. Control thread, every frame (cheap).
    /// @param engineRate the engine's sample rate, which the gadget side is opened at.
    void poll(unsigned int engineRate);
    /// @brief Set unit @p unit's (0-3) CC @p cc (1-22) to @p value (0-127), sending it if the
    ///        port is open. Control thread.
    void setCc(int unit, int cc, int value);

    bool audioLinked() const;   ///< @brief Whether the gadget card is open and running.
    /// @brief Whether audio is moving: the host has clocked the card in the last second (an
    ///        open card the host has stopped streaming carries nothing either way).
    bool streaming() const;
    /// @brief Start the link over: tell the host to restart (a SysEx, F0 7D 47 43 52 F7, on the
    ///        MIDI port while it is still there), then restart the core's USB gadget; the card
    ///        and the port are found again, and every CC resent, once the host is back. Control
    ///        thread; returns at once (the gadget restarts in the background).
    void reset();
    bool resetting() const;     ///< @brief Whether a @ref reset is still under way.
    bool midiLinked() const;    ///< @brief Whether the gadget's MIDI port is open.
    int units() const;          ///< @brief Units the open card carries (0 while it is closed).
    bool inUse() const;         ///< @brief Whether a slot has used any unit in the last second.
    bool inUse(int unit) const; ///< @brief Whether a slot has used unit @p unit in the last second.

private:
    /// @brief The hook a STARDUST slot calls (fx::ExternalHook). Audio or capture thread.
    static bool hook(void* context, const void* owner, int unit, float* left, float* right, unsigned int frames, float send,
                     float ret);

    struct Impl;
    std::unique_ptr<Impl> impl;
};
