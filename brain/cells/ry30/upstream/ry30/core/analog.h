// The RY30's audio path after the tone generator: the DAC holding each 48 kHz frame, its
// reconstruction low-pass, the output coupling capacitor, VOLUME on the stereo pair (the
// individual outputs aren't after it: manual, "VOLUME control"), and the outputs' hiss. No
// schematic of the board is public: the DAC part isn't readable on the photos, and the filter is
// fitted to recordings (docs/improvements.md).
//
// It runs at four times the frame rate (192 kHz): the DAC's zero-order hold is modelled, with its
// droop near 20 kHz, and the filter's images fall where the resampler takes them out.
#pragma once

#include <cstdint>

namespace ry30 {

constexpr int kAnalogOversample = 4;

class Analog {
public:
	static constexpr int kOutputs = 4; // L, R, INDIV OUT 1, INDIV OUT 2
	static constexpr double kRate = 48000.0 * kAnalogOversample;

	struct Params {
		double dacVolts = 2.0;     // the jacks' volts at the DAC's full scale
		double lowpassHz = 17000;  // the reconstruction filter: a 2-pole Butterworth
		double lowpassQ = 0.707;
		double couplingHz = 3.0;   // the output capacitor into the load
	};

	Analog();
	void setParams(const Params &p);
	const Params &params() const { return m_params; }
	void reset();

	// One frame: the four outputs' DAC values (+-1) in, their volts at the jacks (before VOLUME)
	// for the four steps out: out[step][output]. outputs: how many to run (2: the stereo pair alone).
	void frame(const float in[kOutputs], float out[kAnalogOversample][kOutputs], int outputs);
	// Every output's filters at rest within `volts`.
	bool steady(double volts) const;

	// The filters' state, for a saved session.
	struct State {
		float lp[kOutputs][2];
		float hpX[kOutputs], hpY[kOutputs];
	};
	void save(State &s) const;
	void load(const State &s);

	// VOLUME (0 bottom .. 1 top) as the stereo pair's gain.
	void setVolume(double position);
	double volume() const { return m_volumeGain; }
	double volumePosition() const { return m_volume; }

private:
	struct Biquad {
		float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
		float z1 = 0, z2 = 0;
		float run(float x)
		{
			const float y = b0 * x + z1;
			z1 = b1 * x - a1 * y + z2;
			z2 = b2 * x - a2 * y;
			return y;
		}
	};
	Params m_params;
	Biquad m_lp[kOutputs];
	float m_hpA = 0, m_hpX[kOutputs]{}, m_hpY[kOutputs]{};
	double m_volume = 1.0, m_volumeGain = 1.0;
};

} // namespace ry30
