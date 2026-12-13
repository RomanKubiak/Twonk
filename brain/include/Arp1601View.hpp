#pragma once

#include "View.hpp"

#include <array>

class Parameters;
class Seq1601;

/// @brief The 1601 screen: two ARP sequencers, one above the other, each one panel.
///
/// Laid out as the 1601's front panel has it, with what the sequence is and where it goes on
/// the one face rather than on separate SEQ and ROUTE pages: the gate-assign switches over the
/// sixteen sliders (A 1 - 8, B 9 - 16), the 16/1 and SEQUENTIAL / RANDOM switches under them,
/// STEP and RESET with the SKIP / OFF / RESET switch between, the clock section with START /
/// STOP, and the two quantizers on the right - the engine each output plays notes on (an
/// Odyssey voice, an Evolver, a 303) and the bus that gates them. The outputs and the gate
/// buses are also MOD matrix sources ("seq1601.1.a"...), to drive any parameter of any engine.
class Arp1601View : public View {
public:
    explicit Arp1601View(std::array<Seq1601*, 2> sequencers) : seqs(sequencers) {}

    const char* name() const override { return "1601"; }
    const char* alias() const override { return "seq"; }
    /// @brief The lighter brown of the sequencers that play the board.
    TabColours tabColours() const override { return {{IM_COL32(190, 156, 112, 255)}, 1}; }
    void draw(ImVec2 pos, ImVec2 size) override;

    /// @brief Draw only sequencer @p index (0 or 1), or both (-1) one above the other.
    void showOnly(int index) { shown = index; }

    /// @brief The parameters, for the voices' MIDI OUT (not owned).
    void setParams(Parameters* p) { params = p; }

private:
    /// @brief One sequencer as the 1601's panel, numbered @p index (0 or 1).
    void drawPanel(int index, ImVec2 pos, ImVec2 size);
    /// @brief A slide switch over @p count positions, its names beside it; @return whether moved.
    bool slideSwitch(const char* id, ImVec2 pos, ImVec2 size, const char* const* names, int count, int& at, bool vertical);

    std::array<Seq1601*, 2> seqs;
    Parameters* params = nullptr;
    int shown = -1;
};
