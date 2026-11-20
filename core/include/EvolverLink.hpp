#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

class Prefs;

/// @file EvolverLink.hpp
/// @brief The EVO panel's MIDI: program parameters to and from up to four Evolvers.

/// @brief SysEx to and from the Evolvers the EVO panel plays.
///
/// An Evolver takes and sends its program parameters as the manual's Program Parameter
/// SysEx message (`F0 01 20 01 01 nn ls ms F7`); it has no NRPN. That message carries no
/// channel, so an Evolver is told apart by its port, and each unit here is a port pair:
///
/// - **A** and **B**: the Teensy's two instances, its USB MIDI ports 1 and 2, found by
///   name unless a port is chosen;
/// - **C** and **D**: external Evolvers on whatever ports CONFIG > MIDI names.
///
/// A knob turned on the panel goes out to its unit; a parameter or a whole edit buffer
/// coming back - a real Evolver's knob, or a dump asked for with @ref requestProgram -
/// is handed to the caller, which sets the panel without sending it back. All of it runs
/// on the control thread.
class EvolverLink {
public:
    static constexpr int unitCount = 4;
    static constexpr int programBytes = 192;   ///< 128 parameters, then 64 sequencer steps

    static const char* unitName(int unit);      ///< @brief "A", "B", "C", "D".
    static const char* outKey(int unit);        ///< @brief The Prefs key of a unit's output port.
    static const char* inKey(int unit);         ///< @brief ... and of its input port.
    /// @brief Whether a unit finds a port by name when none is chosen (the Teensy's two).
    static bool automatic(int unit) { return unit < 2; }

    explicit EvolverLink(const Prefs& prefs);
    ~EvolverLink();
    EvolverLink(const EvolverLink&) = delete;
    EvolverLink& operator=(const EvolverLink&) = delete;

    /// @brief Send program parameter @p number with raw @p value to @p unit.
    void sendParam(int unit, int number, int value);
    /// @brief Send a whole program to @p unit's edit buffer (@ref programBytes bytes).
    void sendProgram(int unit, const std::uint8_t* program);
    /// @brief Ask @p unit for its edit buffer; the answer arrives through @ref poll.
    void requestProgram(int unit);
    /// @brief Set main (global) parameter @p number (0 - 14: 2 master volume, 3 transpose...).
    void sendMain(int unit, int number, int value);
    /// @brief A channel message to @p unit on its channel (@ref channelOf): notes, wheels.
    void sendShort(int unit, int status, int data1, int data2);
    /// @brief The MIDI channel (1 - 16) a unit plays on: the Teensy's A on 1 and B on 2, as its
    ///        firmware listens; an external Evolver on 1.
    static int channelOf(int unit) { return unit == 1 ? 2 : 1; }

    /// @brief What @ref poll hands back.
    struct Handlers {
        std::function<void(int unit, int number, int value)> param;          ///< one parameter changed there
        std::function<void(int unit, const std::uint8_t* program)> program;  ///< its whole edit buffer
        std::function<void(int unit)> connected;                             ///< its output (re)opened
    };
    /// @brief Open what is missing (every few seconds) and read what has come in. Every frame.
    void poll(const Handlers& handlers);

    bool isConnected(int unit) const;          ///< @brief Whether its output is open.
    std::string outPort(int unit) const;       ///< @brief The output port it has open, or "".
    std::string inPort(int unit) const;        ///< @brief The input port it has open, or "".
    void reconnect();                          ///< @brief Forget the ports, so a new choice is picked up.

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
