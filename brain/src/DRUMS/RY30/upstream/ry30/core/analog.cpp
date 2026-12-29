#include "analog.h"

#include <algorithm>
#include <cmath>

namespace ry30 {

Analog::Analog()
{
	setParams(Params{});
}

void Analog::setParams(const Params &p)
{
	m_params = p;
	constexpr double kPi = 3.14159265358979323846;
	// bilinear low-pass, prewarped
	const double w = std::tan(kPi * p.lowpassHz / kRate);
	const double q = p.lowpassQ;
	const double n = 1.0 / (1.0 + w / q + w * w);
	for (auto &b : m_lp) {
		b.b0 = float(w * w * n);
		b.b1 = float(2 * w * w * n);
		b.b2 = float(w * w * n);
		b.a1 = float(2 * (w * w - 1) * n);
		b.a2 = float((1 - w / q + w * w) * n);
	}
	m_hpA = float(1.0 / (1.0 + 2 * kPi * p.couplingHz / kRate));
	reset();
}

void Analog::reset()
{
	for (auto &b : m_lp)
		b.z1 = b.z2 = 0;
	for (int k = 0; k < kOutputs; ++k)
		m_hpX[k] = m_hpY[k] = 0;
}

void Analog::frame(const float in[kOutputs], float out[kAnalogOversample][kOutputs], int outputs)
{
	const float volts = float(m_params.dacVolts);
	for (int k = 0; k < outputs; ++k) {
		const float x = in[k] * volts;
		for (int s = 0; s < kAnalogOversample; ++s) {
			const float y = m_lp[k].run(x);
			// the coupling capacitor: a one-pole high-pass
			const float h = m_hpA * (m_hpY[k] + y - m_hpX[k]);
			m_hpX[k] = y;
			m_hpY[k] = h;
			out[s][k] = h;
		}
	}
	for (int k = outputs; k < kOutputs; ++k)
		for (int s = 0; s < kAnalogOversample; ++s)
			out[s][k] = 0;
}

bool Analog::steady(double v) const
{
	for (int k = 0; k < kOutputs; ++k)
		if (std::fabs(m_hpY[k]) > v || std::fabs(m_lp[k].z1) > v || std::fabs(m_lp[k].z2) > v)
			return false;
	return true;
}

void Analog::save(State &s) const
{
	for (int k = 0; k < kOutputs; ++k) {
		s.lp[k][0] = m_lp[k].z1;
		s.lp[k][1] = m_lp[k].z2;
		s.hpX[k] = m_hpX[k];
		s.hpY[k] = m_hpY[k];
	}
}

void Analog::load(const State &s)
{
	for (int k = 0; k < kOutputs; ++k) {
		m_lp[k].z1 = s.lp[k][0];
		m_lp[k].z2 = s.lp[k][1];
		m_hpX[k] = s.hpX[k];
		m_hpY[k] = s.hpY[k];
	}
}

void Analog::setVolume(double position)
{
	m_volume = std::clamp(position, 0.0, 1.0);
	// a log-taper slider: -20 dB at the centre, about 1 dB a tenth near the top, off at the bottom
	const double p = m_volume;
	m_volumeGain = p <= 0 ? 0.0 : (std::pow(10.0, 2.0 * p) - 1.0) / 99.0;
}

} // namespace ry30
