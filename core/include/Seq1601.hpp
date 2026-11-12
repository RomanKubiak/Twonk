#pragma once

#include "OdysseyLink.hpp"
#include "SynthPatches.hpp"
#include "SynthPattern.hpp"

#include <array>
#include <cstdint>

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
/// It runs on the Core, off the same transport tick as everything else.
class Seq1601 {
public:
    static constexpr int stages = 8;      ///< Stages in a row.
    static constexpr int rows = 2;        ///< Rows of control voltage: A and B.
    static constexpr int gateBuses = 3;   ///< Gate buses: A, B and C.

    /// @brief What a row's voltage is wired to.
    enum class Dest : std::uint8_t {
        off,    ///< not patched to anything
        pitch,  ///< quantised to semitones and played, gated by @ref gateBus
        param,  ///< offsets a parameter, which the piano roll keeps playing over
    };

    /// @brief One row's output.
    struct Row {
        std::array<float, stages> cv{};   ///< 0..1 per stage
        Dest dest = Dest::off;
        int param = 0;                    ///< index into odyssey::paramInfoTable when dest is param
        float amount = 1.0f;              ///< how much of the voltage reaches the destination
    };

    Seq1601();

    // --- edited state -------------------------------------------------------
    Row& row(int index);                      ///< @brief Row A or B.
    const Row& row(int index) const;          ///< @brief Row A or B, read-only.
    bool gate(int bus, int stage) const;      ///< @brief Whether @p bus fires on @p stage.
    void setGate(int bus, int stage, bool on);///< @brief Set a gate.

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

    /// @brief The note a pitch row would play on @p stage, as it stands.
    int noteFor(int stage) const;

private:
    void enter(int newStage, OdysseyLink& link, const SynthPatches& patches);
    void sendRow(int index, OdysseyLink& link, const SynthPatches& patches);
    void restoreRow(int index, OdysseyLink& link, const SynthPatches& patches);

    std::array<Row, rows> rowData{};
    std::array<std::array<bool, stages>, gateBuses> gates{};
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
