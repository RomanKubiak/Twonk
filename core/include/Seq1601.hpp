#pragma once

#include "OdysseyLink.hpp"
#include "SynthPatches.hpp"
#include "SynthPattern.hpp"

#include <array>
#include <cstdint>
#include <string>

/// @file Seq1601.hpp
/// @brief An analogue step sequencer in the shape of the ARP 1601.

/// @brief Two rows of eight stages, three gate buses, and outputs that go anywhere.
///
/// The 1601 was the Odyssey's companion, and it is not a note sequencer: it is two rows of
/// control voltages and three gate buses, and what they are patched to is up to you. That
/// is the part worth keeping. A row can play the synth - its voltage quantised to
/// semitones, gated by one of the buses - or it can drive any parameter on the panel while
/// the piano roll plays the notes.
///
/// When it does play, the keyboard transposes rather than plays: a note from the roll (or
/// from a MIDI keyboard) sets how far the whole sequence is shifted, which is how the
/// hardware pair was used.
///
/// A row can also be wired to one oscillator's pitch, as the 1601's CV summed into a
/// single Odyssey VCO. In 8/2 with row A on VCO1 and row B on VCO2 that is two lines
/// at once under the one envelope - the Odyssey's duophony, from the sequencer.
///
/// It runs on the Core, off the same transport tick as everything else.
class Seq1601 {
public:
    static constexpr int rowStages = 8;   ///< Stages in a row.
    static constexpr int stages = 8;      ///< Stages in a row (kept as the row's own count).
    static constexpr int rows = 2;        ///< Rows of control voltage: A and B.
    static constexpr int allStages = rowStages * rows;  ///< Sliders in all: the 1601's sixteen.
    static constexpr int gateBuses = 3;   ///< Gate buses: 1, 2 and 3.

    /// @brief How the sixteen sliders are divided up, as the 1601's own switch does it.
    enum class Mode : std::uint8_t {
        split,   ///< 8/2: two rows of eight, run side by side
        single,  ///< 16/1: one run of sixteen, A then B
    };

    /// @brief Whether stages are played in order or picked at random.
    enum class Order : std::uint8_t { sequential, random };

    /// @brief What gate bus 3 does, beyond being a gate.
    ///
    /// On the hardware this switch is wired off the third bus, which is what makes the
    /// sequence able to change its own length and leave gaps.
    enum class Bus3 : std::uint8_t {
        off,    ///< nothing: it is just a third gate
        skip,   ///< a stage with bus 3 set is passed over
        reset,  ///< a stage with bus 3 set sends the sequence back to the first
    };

    /// @brief What a row's voltage is wired to.
    ///
    /// The values are stored in session files, so new ones go at the end.
    enum class Dest : std::uint8_t {
        off,        ///< not patched to anything
        pitch,      ///< quantised to semitones and played on both oscillators, gated by @ref gateBus
        param,      ///< offsets a parameter, which the piano roll keeps playing over
        vco1Pitch,  ///< quantised semitones added to VCO1 alone
        vco2Pitch,  ///< quantised semitones added to VCO2 alone
    };

    /// @brief One row's output.
    struct Row {
        std::array<float, stages> cv{};   ///< 0..1 per stage
        Dest dest = Dest::off;
        int param = 0;                    ///< index into odyssey::paramInfoTable when dest is param
        float amount = 1.0f;              ///< how much of the voltage reaches the destination
    };

    /// @brief Entries in the destination list: OFF, PITCH, VCO1 PITCH, VCO2 PITCH, then
    /// every parameter in @ref odyssey::paramInfoTable order.
    static int destinationCount();
    /// @brief The name shown for destination @p index, with parameters named by their
    /// module ("VCO2 TUNE", not "TUNE"), since many labels repeat across modules.
    static std::string destinationName(int index);
    /// @brief Where @p row sits in the destination list.
    static int destinationOf(const Row& row);
    /// @brief Patch @p row to destination @p index of the list.
    static void setDestination(Row& row, int index);

    Seq1601();

    // --- edited state -------------------------------------------------------
    Row& row(int index);                      ///< @brief Row A or B.
    const Row& row(int index) const;          ///< @brief Row A or B, read-only.
    /// @brief Whether @p bus fires on stage @p stage, which is 0..allStages-1.
    ///
    /// Each slider has its own gates, so row B's stage 3 is stage 11 here - the same
    /// sixteen gate switches the hardware has in a line above its sliders.
    bool gate(int bus, int stage) const;
    void setGate(int bus, int stage, bool on);///< @brief Set a gate.

    Mode mode() const { return runMode; }     ///< @brief 8/2 or 16/1.
    void setMode(Mode m);                     ///< @brief Set it, re-clamping the length.
    Order order() const { return runOrder; }  ///< @brief In order, or at random.
    void setOrder(Order o) { runOrder = o; }
    Bus3 bus3() const { return bus3Mode; }    ///< @brief What the third bus does.
    void setBus3(Bus3 b) { bus3Mode = b; }

    /// @brief The most stages this mode can run: eight per row, or all sixteen.
    int maxLength() const { return runMode == Mode::single ? allStages : rowStages; }

    /// @brief Whether the clock is on the slider at @p row, @p column.
    bool stagePlaying(int row, int column) const;

    int length() const { return steps; }      ///< @brief Stages played before looping.
    void setLength(int value);                ///< @brief Set the length, clamped to 1..stages.

    int division() const { return divisionIndex; }  ///< @brief Index into SynthPattern::divisions.
    void setDivision(int index);                    ///< @brief Set the clock division.

    bool playsNotes() const { return notesFromSeq; }  ///< @brief Whether it plays the synth.
    /// @brief Hand it the notes, or give them back to the piano roll.
    ///
    /// While it has them, the roll's notes only transpose: that is the switch the hardware
    /// pair effectively had, and it is what makes the keyboard useful over a running
    /// sequence.
    void setPlaysNotes(bool on) { notesFromSeq = on; }

    int noteGateBus() const { return gateBus; }   ///< @brief Which bus gates the notes.
    void setNoteGateBus(int bus);                 ///< @brief Choose the gating bus.

    int voice() const { return targetVoice; }     ///< @brief Which synth voice it drives.
    void setVoice(int index);                     ///< @brief Choose the voice.

    /// @brief Shift the whole sequence, in semitones.
    void setTranspose(int semitones) { transpose = semitones; }
    int transposeSemitones() const { return transpose; }

    // --- running ------------------------------------------------------------
    /// @brief Advance and send whatever the stage calls for.
    /// @param tick    Transport tick (24 PPQN).
    /// @param running Whether the transport is playing.
    /// @param link    The board; may be disconnected.
    /// @param patches The patches, read so a parameter row offsets rather than replaces.
    void update(std::int64_t tick, bool running, OdysseyLink& link, const SynthPatches& patches);

    /// @brief Release anything it is holding and put the parameters back.
    void stop(OdysseyLink& link, const SynthPatches& patches);

    int currentStage() const { return stage; }    ///< @brief Playing stage, or -1 when stopped.

    /// @brief The note a pitch row would play from the slider at @p row, @p column.
    int noteFor(int row, int column) const;

private:
    void enter(int newStage, OdysseyLink& link, const SynthPatches& patches);
    int advance(int from) const;              ///< the next position, honouring order and skip
    int gateIndex(int row, int position) const;  ///< which of the sixteen gates a row reads
    float cvAt(int row, int position) const;  ///< the voltage a row puts out at @p position
    void sendRow(int index, OdysseyLink& link, const SynthPatches& patches);
    void restoreRow(int index, OdysseyLink& link, const SynthPatches& patches);
    /// sets one oscillator's TUNE and OCT so it sounds @p semitones above the patch
    void sendOscillator(bool second, int semitones, OdysseyLink& link, const SynthPatches& patches);
    int semitonesAt(int row) const;           ///< a row's voltage at the playing stage, quantised

    std::array<Row, rows> rowData{};
    std::array<std::array<bool, allStages>, gateBuses> gates{};
    Mode runMode = Mode::split;
    Order runOrder = Order::sequential;
    Bus3 bus3Mode = Bus3::off;
    std::uint32_t randomSeed = 0x3f8a1c2du;
    int steps = 8;
    int divisionIndex = SynthPattern::defaultDivision;
    bool notesFromSeq = false;
    int gateBus = 0;
    int targetVoice = 0;
    int transpose = 0;

    int stage = -1;
    std::int64_t lastTick = -1;
    bool wasRunning = false;
    int soundingNote = -1;
};
