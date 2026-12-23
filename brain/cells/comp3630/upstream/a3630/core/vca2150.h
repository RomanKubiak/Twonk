// THAT 2150A VCA, behavioural, with the imperfections the 3630's circuit brings out.
//
// Class-AB Blackmer cell: the input current splits between an NPN (top) and a PNP (bottom) half with
// I_top * I_bot = Iq^2, and each half is antilogged by the control voltage. Modelled imperfections
// (2150 data sheet, rev 10/25/96):
//  - Control-port source impedance: the core's base currents follow the signal, so through the
//    resistances at EC+ (pin 2), SYM (pin 4) and EC- (pin 3) they modulate each half's gain. The data
//    sheet wants 0 ohm at pins 2 and 3 ("even 100 ohms can spoil the good performance"); the 3630 has
//    about 30 ohm at both and 47 ohm (R28) to pin 4. NPN beta about 300, PNP about 100: mostly
//    even-order distortion that grows with level.
//  - Ohmic emitter resistance: odd-order distortion away from 0 dB of gain, fitted to the data sheet's
//    0.05 % THD at +-15 dB.
//  - Symmetry: a static offset between the halves (pin 4 against pin 2), set by trim() as the factory
//    does. A residual mismatch turns the idle current into a gain-dependent DC offset at the output:
//    the thumps on fast gain changes.
//  - Noise: -96 dBV at 0 dB of gain and -86 dBV at +15 dB (20 Hz-20 kHz, 20k output resistor), split
//    into a part at the output and a part that scales with the gain. Always on.
#pragma once

#include <cmath>
#include <cstdint>

namespace a3630 {

class Vca2150 {
public:
	static constexpr double kVPerDb = 6.1e-3;
	static constexpr double kIq = 20e-6; // the gain cell's idling current
	static constexpr double kBetaN = 300, kBetaP = 100;
	static constexpr double kRe = 0.5; // effective ohmic emitter resistance
	static constexpr double kVt = 0.0259;
	// Noise current densities (A/rtHz) at the output: fixed, and times the gain.
	static constexpr double kNoiseOut = 4.72e-12;
	static constexpr double kNoiseIn = 3.04e-12;

	// Resistances the control pins see: the shared EC+ node (to ground), pin 4 (in series to the EC+
	// node), pin 3 (to ground).
	void setPorts(double rEc, double rSym, double rEcMinus)
	{
		m_rEc = rEc;
		m_rSym = rSym;
		m_rEcm = rEcMinus;
	}
	void setSymmetry(double v) { m_vSym = v; }
	double symmetry() const { return m_vSym; }
	void setSampleRate(double fs) { m_noiseScale = std::sqrt(fs / 2); }
	void seed(uint64_t s) { m_rng = s * 0x9E3779B97F4A7C15ull + 1; }

	// The current this VCA's EC+/SYM bases push into the shared EC+ node, from the last sample.
	double nodeCurrent() const { return m_nodeI; }

	static double gainOf(double vEc) { return std::exp(vEc * kLn10 / (20 * kVPerDb)); }

	// The output noise current at a control voltage, one sample at the rate setSampleRate gave; noiseAt:
	// one sample at a rate whose sqrt(rate / 2) is scale.
	double noise(double g0) { return noiseAt(g0, m_noiseScale); }
	double noiseAt(double g0, double scale) { return scale * (kNoiseOut * gauss() + kNoiseIn * g0 * gauss()); }
	// The output current without the noise (a settled output's DC).
	double quiet(double iin, double vEc, double nodeErr) { return core(iin, vEc, nodeErr, gainOf(vEc)); }

	// iin: input current (A). vEc: the EC+ node's voltage from the control circuit; nodeErr: the EC+
	// node's voltage from the base currents of every VCA on it (rEc times the sum of nodeCurrent()).
	// Returns the output current (A).
	double process(double iin, double vEc, double nodeErr)
	{
		const double g0 = gainOf(vEc);
		return core(iin, vEc, nodeErr, g0) + noise(g0);
	}

	// Set the symmetry for the least second harmonic with a sine of peak current ipk at control voltage
	// vEc, as the factory trim (R24) does.
	void trim(double ipk, double vEc)
	{
		double lo = -2e-3, hi = 2e-3;
		for (int it = 0; it < 60; it++) {
			const double a = lo + (hi - lo) * 0.382, b = lo + (hi - lo) * 0.618;
			if (h2(ipk, vEc, a) < h2(ipk, vEc, b))
				hi = b;
			else
				lo = a;
		}
		m_vSym = 0.5 * (lo + hi);
	}

private:
	static constexpr double kLn10 = 2.302585092994046;

	double core(double iin, double vEc, double nodeErr, double g0)
	{
		const double s = std::sqrt(0.25 * iin * iin + kIq * kIq);
		const double it = 0.5 * iin + s, ib = it - iin;
		// Base currents follow the mean of each half's input and output.
		const double bt = it * (1 + g0) / 2 / kBetaN, bb = ib * (1 + g0) / 2 / kBetaP;
		m_nodeI = bb - bt;
		const double ecm = -m_rEcm * (bt - bb);
		const double vt = vEc + nodeErr - ecm;
		const double vb = vt + m_rSym * bb + m_vSym;
		const double gt = gainOf(vt);
		const double gb = gainOf(vb);
		const double ot = gt * it * (1 + it * (1 - gt) * kRe / kVt);
		const double ob = gb * ib * (1 + ib * (1 - gb) * kRe / kVt);
		return ot - ob;
	}

	// The second harmonic's magnitude of the static response at symmetry v.
	double h2(double ipk, double vEc, double v)
	{
		m_vSym = v;
		const int n = 64;
		const double g0 = gainOf(vEc);
		double re = 0, im = 0;
		for (int k = 0; k < n; k++) {
			const double ph = 2 * 3.141592653589793 * k / n;
			core(ipk * std::sin(ph), vEc, 0, g0);
			const double y = core(ipk * std::sin(ph), vEc, m_rEc * m_nodeI, g0);
			re += y * std::cos(2 * ph);
			im += y * std::sin(2 * ph);
		}
		return re * re + im * im;
	}

	// An approximate unit Gaussian (Irwin-Hall, 4 uniforms).
	double gauss()
	{
		double sum = 0;
		for (int i = 0; i < 4; i++) {
			m_rng ^= m_rng >> 12;
			m_rng ^= m_rng << 25;
			m_rng ^= m_rng >> 27;
			sum += double((m_rng * 0x2545F4914F6CDD1Dull) >> 11) * (1.0 / 9007199254740992.0);
		}
		return (sum - 2) * 1.7320508075688772;
	}

	double m_rEc = 33, m_rSym = 47, m_rEcm = 33;
	double m_vSym = 0;
	double m_nodeI = 0;
	double m_noiseScale = 155;
	uint64_t m_rng = 0x853c49e6748fea9bull;
};

} // namespace a3630
