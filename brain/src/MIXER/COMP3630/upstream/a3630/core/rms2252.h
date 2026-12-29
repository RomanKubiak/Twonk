// THAT 2252 rms-level detector, behavioural.
//
// Pin 1 is a virtual-ground current input. The chip logs |Iin|^2, and the cap on pin 6 (CT, biased by
// IT through RT to V-) makes a one-pole log-domain filter: the cap holds the log of the exponentially
// weighted mean square,
//     d(ms)/dt = (Iin^2 - ms) / tau,   tau = VT CT / IT.
// The charging current, IT Iin^2 / ms, comes from a transistor that can't supply much for a large jump
// (the data sheet's "Time Constants"): iMax caps it. The output is 6.1 mV/dB of rms level, 0 V at Iin0.
//
// Several chips can share one pin 6 node (the 3630's stereo link ties the slave's cap pin to the
// master's): their charging currents and ITs add, so the node settles on the mean of their squares with
// tau / n.
#pragma once

#include <algorithm>
#include <cmath>

namespace a3630 {

class Rms2252 {
public:
	static constexpr double kVt = 0.0259;
	// OA1/OA2's bias residue: 1 dB of error at 31.6 nA (data sheet).
	static constexpr double kFloor = 1e-15;

	void setSampleRate(double fs)
	{
		m_fs = fs;
		update();
	}

	// ct: the timing cap (F); it: the timing current (A).
	void setTiming(double ct, double it)
	{
		m_ct = ct;
		m_it = it;
		update();
	}
	void setMaxChargeCurrent(double a)
	{
		m_iMax = a;
		update();
	}
	// Symmetry error (a fraction) between the rectifier's two halves; 0 = trimmed.
	void setSymmetry(double e) { m_sym = e; }

	double timingCurrent() const { return m_it; }
	double tau() const { return kVt * m_ct / m_it; }

	// The input current squared, after the rectifier.
	double square(double iin) const
	{
		const double i = iin > 0 ? iin * (1 + m_sym) : iin;
		return i * i;
	}

	// One sample. sumSq: the sum of the squared input currents of the n chips on this pin 6 node.
	double step(double sumSq, int n = 1)
	{
		const int k = n > 1 ? 1 : 0;
		const double target = sumSq / n + kFloor;
		const double next = m_ms + (target - m_ms) * m_k[k];
		// The charging current n IT target / ms is capped at n iMax.
		m_ms = std::min(next, m_ms * m_grow[k]);
		return m_ms;
	}

	double meanSquare() const { return m_ms; }
	void setMeanSquare(double ms) { m_ms = std::max(ms, kFloor); }
	void reset() { m_ms = kFloor; }

private:
	void update()
	{
		for (int n = 1; n <= 2; ++n) {
			m_k[n - 1] = 1 - std::exp(-n / (m_fs * tau()));
			m_grow[n - 1] = std::exp(n * (m_iMax - m_it) / (kVt * m_ct * m_fs));
		}
	}

	double m_k[2] = {}, m_grow[2] = {};
	double m_fs = 48000;
	double m_ct = 1e-6, m_it = 16.4e-6;
	double m_sym = 0;
	double m_iMax = HUGE_VAL;
	double m_ms = kFloor;
};

} // namespace a3630
