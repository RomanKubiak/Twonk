// The HR-16's audio path after the DM3AG (service manual 5.1, the parts list p.18-19; docs/circuit.md):
// the PCM54HP DAC (U18, 16 bits, two more through R63 and R73-R75: an 18-bit code, +/-3 V), the
// CD4052 (U19) handing its output to the four outputs' hold capacitors in turn each frame, and per
// output a follower and a Sallen-Key low-pass with a little gain (a quarter of U20 and of U21,
// TL084), OUT 1 through the VOLUME slider. No schematic of the board is public: the topology and
// the values are inferred from the manual's text and the parts list (docs/circuit.md says how; the
// fits against real units are in docs/improvements.md).
//
// It runs at four times the frame rate (187.5 kHz), one step a 4052 slot: in step k the DAC's
// output charges output k's hold capacitor, the others hold.
#pragma once

#include "dm3ag.h"

#include <array>
#include <cstdint>

namespace hr16 {

constexpr int kAnalogOversample = 4; // = Dm3ag::kOutputs: one 4052 slot a step

class Analog {
public:
	// Volts at the DAC's full-scale code (PCM54 data sheet: +/-3 V voltage output). The output is
	// inverted against the ROM's samples (every strong match on two units is: docs/improvements.md).
	static constexpr double kDacVolts = 3.0;

	struct Params {
		// The hold capacitor's share of the step toward the DAC's output it takes in its slot:
		// 1 - exp(-t_on / RC), t_on the switch's time on, R R68 + the 4052's switch, C the hold
		// capacitor (docs/circuit.md, "The hold capacitors"). Fitted per model on its measured unit
		// (hr16(), hr16b()).
		double holdCharge = 0.50;
		// The buffer on the hold capacitor with "a little gain" (SM 5.1): 1 + 1K/2K = 1.5 from the parts
		// list's pairs (R64/R67/R69/R72 1K, R65/R66/R70/R71 2K); then an equal-component unity-gain
		// Sallen-Key (R55-R62 5.6K, C30-C46 2,200 pF): 12.9 kHz, Q 0.5. Both units' responses fit that
		// placing of the gain better than gain in the filter (Q 0.67; docs/improvements.md).
		double r = 5.6e3, c = 2.2e-9, gain = 1.5, filterGain = 1.0;
	};
	// Each model's unit: the HR-16's (unit 1, ei1EJjGN4DE) and the HR-16:B's (SampleRadar's hits).
	static Params hr16()
	{
		return {};
	}
	static Params hr16b()
	{
		Params p;
		p.holdCharge = 0.43;
		return p;
	}

	Analog();
	void setParams(const Params &p);
	const Params &params() const { return m_params; }
	void reset();

	// One frame: the four outputs' codes in, their volts at the jacks (before VOLUME, which
	// volume() gives) for the four steps out: out[step][output].
	// outputs: how many of the four to run (2: OUT 1 alone, while nothing takes OUT 2; its filters then
	// stand still and pick up from there when it is taken again).
	void frame(const int32_t codes[Dm3ag::kOutputs], float out[kAnalogOversample][Dm3ag::kOutputs], int outputs = Dm3ag::kOutputs);

	// OUT 1's VOLUME slider (front), 0 bottom .. 1 top: a 10K linear stereo slide pot (parts list,
	// "10KB SLIDE POT STER"), wiper to the jack.
	void setVolume(double position) { m_volume = position < 0 ? 0 : position > 1 ? 1 : position; }
	double volume() const { return m_volume; }

	// Every output's filter at rest within eps volts of its hold.
	bool steady(double eps) const;
	// The filters' cutoff and Q as built (tools).
	double cutoffHz() const;
	double q() const;

	// The filter's discretisation (tools/circuitrun, tools/spice/suite.py): x' = A x + B u, y = gain x0,
	// exact for an input held through each step: x[n+1] = phi x[n] + gamma u[n].
	struct Discrete {
		double phi[2][2]{}, gamma[2]{}, gain = 1;
	};
	const Discrete &discrete() const { return m_d; }
	static constexpr double kRate = kFrameRate * 4; // the steps' rate

private:
	struct Filter {
		double x0 = 0, x1 = 0;
	};
	Discrete m_d;
	Params m_params;
	std::array<double, Dm3ag::kOutputs> m_hold{};
	std::array<Filter, Dm3ag::kOutputs> m_filter{};
	std::array<double, Dm3ag::kOutputs> m_last{};
	double m_volume = 1.0;
};

} // namespace hr16
