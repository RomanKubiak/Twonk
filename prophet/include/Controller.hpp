// SPDX-License-Identifier: GPL-3.0-or-later
/// @file
/// @brief The Prophet VS as a MIDI instrument: upstream's provs engine (Michi71's
/// PicoVintageSynthCollection, PicoFaceVS) driven by MIDI alone, with no panel.
///
/// The MIDI behaviour is PicoFaceVS's VS_Controller (receive modes 1/3/4, parameters over MIDI
/// as in the VS's table 14-1, VS program/bank/wave SysEx and the sample dump standard, bank
/// select between VS programs and Pro VS Mini patches, notes out for the arpeggiator and
/// overflow), carried over without its OLED pages. What the panel set there - volume, effect,
/// joystick, arpeggiator, chord set, MIDI channels, Write and Compare - is set here over NRPN
/// 16:n (see @ref Setting), so the groovecan core and its Ctrlr panel can do it.
#pragma once

#include <cstddef>
#include <cstdint>

#include "MidiParser.hpp"
#include "provs/engine.h"
#include "vs_dump.h"
#include "vs_store.h"

namespace prophet {

/// @brief What the panel used to hold, kept in flash (src/Flash.cpp).
struct Settings {
    std::uint8_t bank = 0;            ///< 0 VS programs, 1 Pro VS Mini patches
    std::uint8_t program = 0;
    std::uint8_t fx = 0;              ///< 0 as programmed, 1 off, 2 chorus, 3 ensemble, 4 VS chorus
    std::uint8_t volume = 80;         ///< 0..100; 80 is the engine's own level
    std::uint8_t arp = 0;             ///< 0 off, 1 on, 2 latch
    std::uint8_t arpClock = 0;        ///< 0 internal, 1 MIDI clock
    std::uint8_t clocks = 6;          ///< MIDI clocks per arpeggiator step, 1..24
    std::uint8_t chord = 0;           ///< 0 off, 1..8 chord set (needs the Pro VS Mini data)
    std::uint8_t midiMode = 0;        ///< 0 mode 1 (omni), 1 mode 3 (poly), 2 mode 4 (mono)
    std::uint8_t rightChannel = 0;    ///< 0..15, the base channel
    std::uint8_t leftChannel = 0;     ///< 0..15, the linked program of a split or double
    std::uint8_t arpChannel = 0;      ///< 0 off, 1..16: the arpeggiator's notes go out here
    std::uint8_t midiParams = 1;      ///< bit 0 receive, bit 1 transmit (on the VS both start off;
                                      ///< here the core is the panel, so receive is on)
    std::uint8_t overflow = 0;
    std::int8_t joyX = 0, joyY = 0;   ///< -64..+64; x toward C, y toward D
};

/// @brief groovecan's NRPN block: select 99 = 16, 98 = n, then the value in data entry 6
/// (seven bits, as they are; signed ones centred on 64).
enum class Setting : std::uint8_t {
    volume = 0,         ///< 0..100 (also CC 7, scaled from 0..127)
    fx = 1,             ///< 0..4, see Settings::fx
    arp = 2,            ///< 0..2
    clocks = 3,         ///< 1..24
    arpClock = 4,       ///< 0..1
    chord = 5,          ///< 0..8
    midiMode = 6,       ///< 0..2
    rightChannel = 7,   ///< 0..15
    leftChannel = 8,    ///< 0..15
    arpChannel = 9,     ///< 0..16
    midiParams = 10,    ///< 0..3
    overflow = 11,      ///< 0..1
    joyX = 12,          ///< 0..127, 64 = centre
    joyY = 13,          ///< 0..127, 64 = centre
    arpTranspose = 14,  ///< 0..127, 64 = none (middle C)
    write = 20,         ///< store the edit buffer as program 0..99
    compare = 21,       ///< 0..1: play the stored program instead of the edit buffer
    factoryReset = 23,  ///< 127: back to the banks embedded at build time
    sendEdit = 24,      ///< any: the edit buffer goes out as a program dump
};
inline constexpr std::uint8_t settingsNrpnMsb = 16;

/// @brief Moments the outside world has to know about (src/Main.cpp, test/).
struct ControllerHooks {
    void (*flashBegin)() = nullptr;                 ///< before a flash write: the audio goes quiet
    void (*flashEnd)() = nullptr;                   ///< after it
    bool (*loadSettings)(Settings&) = nullptr;
    void (*saveSettings)(const Settings&) = nullptr;
};

class Controller final : public MidiSink {
public:
    enum Bank : std::uint8_t { bankVs = 0, bankMini = 1 };

    Controller(provs::Engine& engine, vs::Store& store, const ControllerHooks& hooks)
        : engine(engine), store(store), hooks(hooks) {}

    /// @brief Embedded banks in, stored memory and settings over them, then the program.
    void init(const std::uint8_t* banks, std::size_t size);

    // MidiSink
    void noteOn(std::uint8_t channel, std::uint8_t note, std::uint8_t velocity) override;
    void noteOff(std::uint8_t channel, std::uint8_t note) override;
    void controlChange(std::uint8_t channel, std::uint8_t cc, std::uint8_t value) override;
    void programChange(std::uint8_t channel, std::uint8_t program) override;
    void pressure(std::uint8_t channel, std::uint8_t value) override;
    void pitchBend(std::uint8_t channel, std::int16_t bend) override;
    void realtime(std::uint8_t status) override;
    void sysEx(const std::uint8_t* data, std::size_t length) override;

    /// @brief Main-loop step: dumps going out, notes out, user wave levels, flash. Returns true
    /// when a note for this instrument came in since the last call (for the LED).
    bool poll(std::uint32_t nowMs);

    const Settings& settings() const { return set; }
    std::uint8_t bank() const { return set.bank; }
    std::uint8_t program() const { return set.program; }
    bool edited() const { return editedFlag; }
    const std::uint8_t* editBuffer() const { return edit; }
    bool sending() const { return dump.busy(); }

private:
    struct Target {
        unsigned voices;    ///< voice mask the message reaches
        int layer;          ///< mode 3 with two channels: 0 right, 1 left; -1 otherwise
        int voice;          ///< mode 4: the one voice; -1 otherwise
        bool global;        ///< mode 4: the channel below the range (controllers only)
    };
    bool target(std::uint8_t channel, Target& t) const;
    int count(std::uint8_t bank) const;
    void select(std::uint8_t bank, int program);
    void play();
    void applyOverrides();
    void applyArp();
    void applyMidi();
    void setting(std::uint8_t number, std::uint8_t value);
    void write(int slot);
    void factoryReset();
    void receiveWaves(const std::uint8_t* data, std::size_t length);
    /// @brief Every VS wave dump (F0 01 0A 7F) in the embedded .syx data: the factory user waves.
    void loadEmbeddedWaves(const std::uint8_t* data, std::size_t size);
    /// @brief One wave dump into the user waves 0-31; false when it isn't one.
    bool applyWaves(const std::uint8_t* data, std::size_t length);
    void sendEditBuffer();
    void sendChannelMessage(std::uint8_t status, std::uint8_t d1, std::uint8_t d2);
    void changed() { memChangedMs = nowMs; }
    void settingsChanged() { settingsDirty = true; settingsChangedMs = nowMs; }

    provs::Engine& engine;
    vs::Store& store;
    ControllerHooks hooks;
    VS_Dump dump;
    const std::uint8_t* banks = nullptr;
    std::size_t banksSize = 0;

    Settings set;
    std::uint8_t edit[provs::Engine::kVsFields]{};
    bool editedFlag = false;
    bool comparing = false;
    std::uint8_t midiBank = 0;                          ///< CC 32, held until a program change
    std::uint8_t paramLsb = 0, paramMsb = 0, dataLsb = 0;
    bool noteSeen = false;

    std::uint32_t nowMs = 0;
    std::uint32_t memChangedMs = 0;
    bool settingsDirty = false;
    std::uint32_t settingsChangedMs = 0;
};

}  // namespace prophet
