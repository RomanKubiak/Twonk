// The R-100's metronome, its logic half (service manual p7 SY-100, sm300/p-08.png; docs/circuit.md
// "Metronome"): two 74HC123 one-shots (U5) and two gated RC oscillators of 74HC00 gates (U6).
//
//   MET1 (J5 pin 1, the CPU board's latch U23 at 4300h, bit 4: the bar's first beat) triggers U5a
//   (B, pin 10); its Q gates the oscillator U6 pins 11-13 + 8-10 (R30 560, R29 220, C10 82 nF).
//   MET2 (J5 pin 2, latch bit 5: every beat) triggers U5b (B, pin 2); its Q gates U6 pins 1-3 + 4-6
//   (R31 560, R32 220, C11 0.1 uF).
//   Each one-shot: R35/R28 100K, C9/C8 0.1 uF: tW = 0.45 Rx Cx = 4.5 ms (TI CD74HC123 data sheet,
//   VCC 5 V), retriggerable; triggered on B's rising edge (A, pins 9 and 1, not drawn: taken as tied
//   low, which the data sheet requires for B to trigger).
//   Each oscillator is the two-gate CMOS astable: gate A (a NAND, its other input the one-shot's Q)
//   drives R30 to the timing node T (gate A's input); gate B (inputs tied, through R33/R34 220) inverts
//   gate A's output into Q, which drives the capacitor back to T through R29. Disabled, gate A's output
//   is high and Q low. T's input protection diodes clamp it at VCC + 0.6 V and -0.6 V (through R29).
//   Q (0 or 5 V) leaves through C12/C13 3,900 pF and R40/R41 10K into the passive network that
//   core/analog.cpp models with the stereo mix (the summing node, METRONOME VOLUME, the jack).
//
// This class runs the one-shots and oscillators event by event (the RC's exponentials solved for
// each threshold crossing), and hands core/analog.cpp each gate output edge with its exact time.
// Ideal gates: switching at VCC / 2, no output resistance, no propagation delay (HC00: some ns).
#pragma once

#include "stateio.h"

#include <cstdint>

namespace r100 {

class Metronome {
public:
	static constexpr double kVcc = 5.0;
	static constexpr double kThreshold = kVcc / 2; // HC00 switching threshold (typical, VCC / 2)
	static constexpr double kDiode = 0.6;          // HC00 input clamp diodes
	static constexpr double kPulse = 0.45 * 100e3 * 100e-9; // HC123: tW = 0.45 Rx Cx at VCC = 5 V
	static constexpr double kR30[2] = {560, 560};  // gate A output to T: R30, R31
	static constexpr double kR29[2] = {220, 220};  // T to the capacitor: R29, R32
	static constexpr double kC10[2] = {82e-9, 100e-9}; // C10 (MET1), C11 (MET2)

	struct Edge {
		double t;   // seconds into the frame
		int line;   // 0 MET1's oscillator, 1 MET2's
		double level; // its gate output (Q) after the edge, volts
	};
	static constexpr int kMaxEdges = 16;

	Metronome() { reset(); }
	void reset();

	// One stretch of `duration` seconds (a frame): the trigger lines as they stand from its start
	// (bit 0 MET1, bit 1 MET2). Returns the number of gate output edges written, in time order.
	int run(uint8_t lines, double duration, Edge edges[kMaxEdges]);

	// The gate outputs (Q) now, volts.
	double level(int line) const { return m_line[line & 1].p ? 0.0 : kVcc; }
	// A one-shot running, or an oscillator's capacitor not yet back at rest.
	bool busy() const;

	void io(StateIo &s);

	// Tools: the oscillator's half periods (s): the first after the one-shot fires (through the clamp),
	// and the steady ones, from the same equations as run().
	static double firstHalfPeriod(int line);
	static double steadyHalfPeriod(int line);

private:
	struct Line {
		uint8_t in = 0;    // the trigger line as last seen
		uint8_t on = 0;    // the one-shot's Q
		uint8_t p = 1;     // gate A's output high (then Q is low)
		double timer = 0;  // the one-shot's time left, s
		double m = kVcc;   // node M: the capacitor's terminal toward R29 (the other is Q)
	};
	void advance(Line &l, int line, double dt) const;
	double nextSwitch(const Line &l, int line) const; // time to gate A's next switch (or the clamp's release), s; < 0 none
	Line m_line[2];
};

} // namespace r100
