#pragma once

/// @file Boards.hpp
/// @brief The four Metasonix units as netlists for @ref ms::Net, after the schematics towmotor drew
///        on Modwiggler from Eric Barbour's drawings (food/metasonix; scripture/brain/cells/metasonix.md):
///  - TX-1 Vacuum Tube Agonizer (rev B): a 12AU6 pentode into the 13Z10's gated-beam section, its
///    accelerator fed through 10k and pulled down by the 13Z10's own beam power pentode (POUND, CV);
///    GRIND feeds the accelerator back to the gate; the neon (STRANGLE) clamps the plate.
///  - TX-2 Butt Probe: three 4BN6 gated-beam tubes, FIST and REAM their accelerators, the third's
///    accelerator wired back to its gate through a twin-T whose leg is the SCREW and a vactrol (CV).
///  - TM-1 Waveshaper / Ringmod: a 6CY5 VCA (its screen on the VCA jack), a 6BQ7 cathode-coupled
///    multivibrator (PULSE TUNE) and a 6AR8 sheet-beam tube whose deflectors a square carrier
///    (LM1458 relaxation oscillator, CARRIER TUNE, RANGE) throws between its two plates: the stereo
///    out. BEAM SCREEN sets its accelerator.
///  - TM-7 Scrotum Smasher: two 6AK5 pentodes (the second's screen on the CV jack) into a 6BN6;
///    DOUBLE SCROTUM feeds the second's output back to the first's grid through 500 pF, SMASH takes
///    the 6BN6 (or the stage before it) to the output.
/// The knobs are 0..1 as the panel turns them (clockwise is up); the cell glides them.
#include <memory>

#include "Net.hpp"

namespace ms {

enum Model { tx1, tx2, tm1, tm7, modelCount };

/// @brief What the panel sets, as the cell passes it each block.
struct Controls {
    double knob[6] = {0.5, 0.5, 0.5, 0.5, 0.5, 0.5};   ///< the model's knobs, in its own order (Boards.cpp)
    int sw[3] = {0, 0, 0};                             ///< its switches
    double bplus = 1.0;                                ///< the supply, as a share of the unit's own
    bool cvPatched = false;                            ///< something in the CV jack
};

/// @brief One oversampled sample's inputs, in volts.
struct Drive {
    double in = 0.0;        ///< at the INPUT jack
    double cv = 0.0;        ///< at the CV jack (when patched)
    double carrier = 0.0;   ///< TM-1: an outside carrier, when sw[1] says so
};

class Board {
public:
    virtual ~Board() = default;
    /// @brief The unit's own B+ (volts).
    virtual double supply() const = 0;
    /// @brief Make the netlist (control thread), and size it for @p rate with its operating point.
    virtual bool prepare(double rate)
    {
        rateHz = rate;
        return net.prepare(rate);
    }
    /// @brief The panel (audio thread: no allocation).
    virtual void apply(const Controls& c) = 0;
    /// @brief One sample: @p l and @p r the unit's two outputs in volts (both the same for a mono one).
    virtual void run(const Drive& d, double& l, double& r) = 0;
    /// @brief The neon's or the lamp's light 0..1, where the unit has one.
    virtual double glow() const { return 0.0; }
    /// @brief TM-1: the carrier's frequency (Hz); 0 for the others.
    virtual double carrierHz() const { return 0.0; }
    /// @brief TM-1: the pulse oscillator's rate (Hz), 0 when it rests; 0 for the others.
    virtual double pulseHz() const { return 0.0; }
    /// @brief The DC operating point again (after a jump, or a NaN).
    virtual bool settle() { return net.operatingPoint(); }
    /// @brief The board as one netlist, for ngspice (tools/metasonix): its net, or, where the cell
    ///        runs it split (TM-1), the whole.
    virtual const Net& deck() const { return net; }
    Net net;

protected:
    double rateHz = 96000.0;
};

std::unique_ptr<Board> makeBoard(Model m);

/// @brief Pot tapers: linear, and audio (log, 15 % at half way).
inline double linear(double t) { return t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t; }
inline double audio(double t)
{
    t = linear(t);
    return (std::pow(25.0, t) - 1.0) / 24.0;
}

}  // namespace ms
