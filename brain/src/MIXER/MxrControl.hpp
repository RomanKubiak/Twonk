#pragma once

#include <cstdint>
#include <memory>

#include "../../mixer/include/MixerSpec.hpp"   // the mixer firmware's own (mixer/include)

/// @file MxrControl.hpp
/// @brief The twonk mixer's settings and meters, over its USB MIDI port (its SysEx protocol).

/// @brief Keeps a copy of every parameter of the mixer, sends what is changed here, and takes
///        what changes there. The mixer holds the settings (and its EEPROM keeps them); on
///        connecting it is asked for all of them.
///
/// Everything is called from the UI thread; only the MIDI input's thread writes the copy too.
class MxrControl {
public:
    MxrControl();
    ~MxrControl();
    MxrControl(const MxrControl&) = delete;
    MxrControl& operator=(const MxrControl&) = delete;

    /// @brief Find the mixer's port, send what has changed, ask for what is missing. Every frame.
    void poll();
    /// @brief The page is on screen: the mixer is asked for its meters. Every frame it is.
    void shown();

    bool connected() const;   ///< @brief The port is open and the mixer's settings have come.

    /// @brief Parameter @p index of @p target (MixerSpec.hpp), as its 14-bit number.
    int raw(std::uint8_t target, std::uint8_t index) const;
    /// @brief Set it as that number, 0 to 16383. Ignored while the mixer is not connected.
    void setRaw(std::uint8_t target, std::uint8_t index, int raw);
    float value(std::uint8_t target, std::uint8_t index) const;   ///< @brief The same parameter in its own unit (MixerSpec.hpp).
    void set(std::uint8_t target, std::uint8_t index, float value);   ///< @brief Set it in its own unit.

    float inputDb(int strip) const;       ///< @brief A strip's peak as it comes in, dB.
    float outputDb(int output) const;     ///< @brief An output's peak, dB.
    float reductionDb(int strip) const;   ///< @brief A strip's gain reduction, dB (0 or more).

    /// @brief What the mixer says of itself: its protocol's version, how many audio boards it found, its sample rate in kHz,
    ///        its peak processor load in percent, its PSRAM in MB, and whether its settings came from its EEPROM.
    struct Status { int version = 0, boards = 0, kHz = 0, cpu = 0, psramMb = 0; bool stored = false; };
    Status status() const;   ///< @brief As last reported.

    void store();          ///< @brief Keep the settings in the mixer (they come back at power-on).
    bool unsaved() const;  ///< @brief Something has been changed here since.

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
