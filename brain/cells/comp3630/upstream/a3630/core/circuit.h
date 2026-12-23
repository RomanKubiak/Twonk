// Alesis 3630 part values, master channel designators, from the service manual's schematic (sheet 1
// MSTRSKE rev D 3-26-91; the slave sheet matches) and parts list (docs/circuit.md). A value not on the
// schematic is marked:
//   [DS]  from a data sheet (docs/sources.md) or a standard part model
//   [EST] estimated (docs/research.md, open questions)
// Schematic error: C43 is printed 0.22 uF; the parts list (22 uF electrolytic, with C11/29/55) and the
// slave sheet's C55 say 22 uF.
#pragma once

namespace a3630 {

constexpr double kRail = 15.0;           // 7815 / 7915
// The supply (sheet 3): the doublers' reservoirs (C4/C5 1000 uF) and the regulators' dropout. [EST]
constexpr double kUnregOn = 22.0;         // the reservoirs' loaded voltage
constexpr double kUnregTau = 0.05;        // their charge time constant through the adapter (s)
constexpr double kUnregDropPerS = 40.0;   // their discharge with the switch off (V/s: ~40 mA)
constexpr double kDropout = 2.0;          // 7815 / 7915
constexpr double kOpAmpHeadroom = 1.5;    // LF347 swing +-13.5 V at +-15 V into 10k [DS]
constexpr double kLm339Sink = 16e-3;      // LM339 output sink current, typ at 1.5 V [DS]

// Input buffer U2 (8,9,10): R14 into +, R15 feedback, S2 at -10 adds R13 to ground.
constexpr double R12 = 100e3;
constexpr double R13 = 2.2e3;
constexpr double R15 = 6.2e3;
// Output: R26 series; the -10 pad R41 series, R42 to ground.
constexpr double R26 = 470.0;
constexpr double R41 = 6.2e3;
constexpr double R42 = 2.2e3;

// VCA: C16 -> R23 -> 2150A pin 1; output into U2 (12,13,14) with R22 (C15 56 pF across).
constexpr double C16 = 10e-6;
constexpr double R23 = 20e3;
constexpr double R22 = 22e3;
constexpr double kVcaVPerDb = 6.1e-3;     // EC+ (pin 2): gain rises 1 dB per 6.1 mV [DS]
// Control-pin resistances: R28 from SYM (pin 4) to the EC+ node, R209 from EC- (pin 3) to ground;
// R24 trims symmetry through R27/R208 (150k).
constexpr double R28 = 47.0;
constexpr double R209 = 33.0;

// EC+ node: R79 to ground; the control currents sum into it (no buffer).
constexpr double R79 = 33.0;
constexpr double R80 = 620.0;             // from U8 (8,9,14), the compressor's follower
constexpr double C38 = 0.047e-6;
constexpr double R81 = 3.3e3;             // from the OUTPUT pot's wiper
constexpr double R123 = 10e3;             // OUTPUT, 10k B between V+ and V-
constexpr double R30 = 560.0;             // from the gate's node (C19)
constexpr double R205 = 4.7e3;            // master EC+ -> slave VCA EC+ in DUAL
constexpr double R102 = 33.0;             // the slave's R79
constexpr double kEco613 = 1e3;           // ECO 6.13: 1k from the slave VCA's EC+ (U7 pin 2) to ground

// 2252 detector (U1): C11 + R8 into pin 1; RT = R10 from pin 6 to V-; IBIAS through R3 from V+.
constexpr double C11 = 22e-6;
constexpr double R8 = 10e3;
constexpr double R10 = 1e6;
constexpr double R3 = 560e3;               // pin 2 to ground: IBIAS = (0 - (V- + 2.1 V)) / R3
constexpr double k2252Pin2 = 2.1;         // pin 2 sits 2.1 V over V- [DS, "Current Programming"]
constexpr double k2252Pin6 = 1.5;         // pin 6 (CAP) over ground: the DS's IT 7.5 uA through 2M2 [DS]
constexpr double C42 = 0.1e-6;            // CT, PEAK
constexpr double C43 = 22e-6;             // CT, RMS (see the typo above)
constexpr double k2252VPerDb = 6.1e-3;    // [DS]
constexpr double k2252MaxCharge = 10e-3;  // the charging transistor's limit [EST]

// Threshold: R1 (+V) - R119 10k B - R74 (-V), wiper -> R18 -> U2 (5,6,7).
constexpr double R1 = 6.8e3;
constexpr double R119 = 10e3;
constexpr double R74 = 6.2e3;
constexpr double R18 = 100e3;
constexpr double R17 = 3e3;               // from the 2252's output
constexpr double R16 = 20e3;              // feedback (C10 56 pF across it)
// D8 (1N4148) from node A (anode) to U2 pin 7; S5 SOFT puts R83 across D8.
constexpr double R83 = 1e3;
constexpr double kDiodeIs = 2.52e-9;      // 1N4148 [DS]
constexpr double kDiodeN = 1.752;         // [DS]
constexpr double kVt = 0.02585;

// RATIO: R120 1k B from node A to ground, R213 across its upper section, wiper to U2 pin 3;
// U2 (1,2,3) gain 1 + R20/R21.
constexpr double R120 = 1e3;
constexpr double R213 = 470.0;
constexpr double R20 = 2.2e3;
constexpr double R21 = 1e3;

// ATTACK: R19 + R121 (1M A, a rheostat) into C39, U8 (1,6,7) follower.
constexpr double R19 = 470.0;
constexpr double R121 = 1e6;
constexpr double C39 = 0.047e-6;
// RELEASE: C40 with R78 + R122 (2M A) to ground on U8 pin 1.
constexpr double C40 = 0.47e-6;
constexpr double R78 = 30e3;
constexpr double R122 = 2e6;
// R82 from C40's node to S4's common: shorted in PEAK, so in RMS (S4 on U2 pin 1) it ties C40 to U2 pin 1.
constexpr double R82 = 1e6;

// S4's second pole: U8 (2,4,5) fed from U8 pin 1 (PEAK) or U2 pin 1 (RMS). U8 pin 2: C71, pulled up
// through R76 + R75 to the R215/R214 bias (ECO 6.11); the R76/R75 tap goes to U8 (10,11,13), which
// pulls node N (C37, fed from pin 2 through R77) down to it.
constexpr double C71 = 0.047e-6;
constexpr double R76 = 1.5e3;
constexpr double R75 = 3e3;
constexpr double R215 = 150.0;
constexpr double R214 = 10e3;
constexpr double R77 = 100e3;
constexpr double C37 = 0.22e-6;

// Gate (section 3.22): C24 + R39 into U4 (8,9,10) with R37.
constexpr double C24 = 1e-6;
constexpr double R39 = 4.7e3;
constexpr double R37 = 100e3;
// The full-wave rectifier U9 (8,9,14) + U9 (10,11,13), R90/R91, C44.
constexpr double R90 = 10e3;
constexpr double R91 = 10e3;
constexpr double C44 = 0.1e-6;
// THRESH comparator U9 (1,6,7): R124 10k A between R85/R86 and R84, hysteresis R88 from the output,
// pull-up R92.
constexpr double R85 = 10e3;
constexpr double R86 = 100.0;
constexpr double R124 = 10e3;
constexpr double R84 = 8.2e3;
constexpr double R88 = 18e3;
constexpr double R92 = 4.7e3;
constexpr double kCompLow = -14.8;        // LM339 saturated to V- [DS]; high: R92's pull-up (unit.cpp)
// Hold: R93 + D9 into C45, R89 to V-, D10 clamps at a diode under ground; U9 (2,4,5) against 0 V.
constexpr double R93 = 4.7e3;
constexpr double C45 = 0.1e-6;
constexpr double R89 = 1e6;
// RATE: Q1 + R33 hold C20; R125 (1M A) to the R95/R87 divider.
constexpr double R33 = 270.0;
constexpr double C20 = 1e-6;
constexpr double R125 = 1e6;
constexpr double R95 = 10e3;
constexpr double R87 = 30e3;
// Into EC+: U4 (5,6,7) -> D5 -> R32 -> C19 -> R30.
constexpr double R32 = 1e3;
constexpr double C19 = 1e-6;
// The gate LEDs: U4 pin 7 through R165 2k to the OPEN LED and D21 (5.1 V zener) to V-, through R166
// 2k to the CLOSE LED to ground.
constexpr double R165 = 2e3;
constexpr double R166 = 2e3;
constexpr double kZener = 5.1;
constexpr double kLedV = 2.0;             // a red/green LED's forward drop [EST]

// GR ladder: taps on R146 ... R134 from ground (-1 dB first) to a node fed by R135 from V- and R133 to
// ground. The comparators read node N (T6).
constexpr double kGrChain[12] = {2e3, 2e3, 2e3, 2e3, 2e3, 2e3, 6.2e3, 6.2e3, 6.2e3, 10e3, 10e3, 10e3};
constexpr double R133 = 8.2e3;
constexpr double R135 = 20e3;
// I/O ladder: S9 picks U2 pin 8 (IN) or the output (OUT); R206 to ground, R168 and R167 to C66, U18's
// two LM339 sections sinking it to -|x|. Taps on R151 ... R162 from ground (-30 dB first) to a node fed by
// R164 from V- and R163 to ground.
constexpr double R206 = 100e3;
constexpr double R168 = 10e3;
constexpr double R167 = 10e3;
constexpr double C66 = 4.7e-6;
constexpr double kIoChain[12] = {680, 560, 1e3, 2e3, 3.3e3, 4.7e3, 3.3e3, 3.9e3, 5.1e3, 6.2e3, 8.2e3, 10e3};
constexpr double R163 = 20e3;
constexpr double R164 = 47e3;

} // namespace a3630
