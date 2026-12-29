#include "analog.h"

#include <cmath>

namespace hr16 {

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

Analog::Analog()
{
	setParams(Params{});
}

double Analog::cutoffHz() const
{
	return 1.0 / (2 * kPi * m_params.r * m_params.c);
}

double Analog::q() const
{
	// an equal-component Sallen-Key: Q = 1 / (3 - K), K its own gain (1)
	return 1.0 / (3.0 - m_params.filterGain);
}

void Analog::setParams(const Params &p)
{
	m_params = p;
	// H(s) = K w0^2 / (s^2 + s w0/Q + w0^2) in state space: x0' = x1, x1' = -w0^2 x0 - (w0/Q) x1 + w0^2 u,
	// y = K x0; held input: phi = e^(A T), gamma = A^-1 (phi - I) B
	const double w0 = 2 * kPi * cutoffHz(), qq = q(), t = 1.0 / kRate;
	const double a[2][2] = {{0, 1}, {-w0 * w0, -w0 / qq}};
	// e^(A t) by scaling and squaring a Taylor series
	int squarings = 0;
	double scale = t;
	while (std::fabs(w0 * scale) > 0.05) {
		scale /= 2;
		++squarings;
	}
	double e[2][2] = {{1, 0}, {0, 1}}, term[2][2] = {{1, 0}, {0, 1}};
	for (int k = 1; k <= 12; ++k) {
		double next[2][2];
		for (int i = 0; i < 2; ++i)
			for (int j = 0; j < 2; ++j)
				next[i][j] = (term[i][0] * a[0][j] + term[i][1] * a[1][j]) * scale / k;
		for (int i = 0; i < 2; ++i)
			for (int j = 0; j < 2; ++j) {
				term[i][j] = next[i][j];
				e[i][j] += next[i][j];
			}
	}
	for (int s = 0; s < squarings; ++s) {
		double sq[2][2];
		for (int i = 0; i < 2; ++i)
			for (int j = 0; j < 2; ++j)
				sq[i][j] = e[i][0] * e[0][j] + e[i][1] * e[1][j];
		for (int i = 0; i < 2; ++i)
			for (int j = 0; j < 2; ++j)
				e[i][j] = sq[i][j];
	}
	// gamma = A^-1 (phi - I) B, B = (0, w0^2)
	const double det = a[0][0] * a[1][1] - a[0][1] * a[1][0];
	const double inv[2][2] = {{a[1][1] / det, -a[0][1] / det}, {-a[1][0] / det, a[0][0] / det}};
	const double m[2][2] = {{e[0][0] - 1, e[0][1]}, {e[1][0], e[1][1] - 1}};
	const double mb[2] = {m[0][1] * w0 * w0, m[1][1] * w0 * w0};
	m_d.gamma[0] = inv[0][0] * mb[0] + inv[0][1] * mb[1];
	m_d.gamma[1] = inv[1][0] * mb[0] + inv[1][1] * mb[1];
	for (int i = 0; i < 2; ++i)
		for (int j = 0; j < 2; ++j)
			m_d.phi[i][j] = e[i][j];
	m_d.gain = m_params.gain * m_params.filterGain;
}

void Analog::reset()
{
	m_hold.fill(0);
	m_last.fill(0);
	m_filter = {};
}

void Analog::frame(const int32_t codes[Dm3ag::kOutputs], float out[kAnalogOversample][Dm3ag::kOutputs], int outputs)
{
	constexpr double kVoltsPerCode = kDacVolts / Dm3ag::kFullScale;
	const double a = m_params.holdCharge;
	for (int step = 0; step < kAnalogOversample; ++step) {
		// the 4052's slot: the DAC holds this output's code; its capacitor charges toward it
		m_hold[size_t(step)] += a * (-double(codes[step]) * kVoltsPerCode - m_hold[size_t(step)]);
		for (int o = 0; o < outputs; ++o) {
			auto &f = m_filter[size_t(o)];
			const double u = m_hold[size_t(o)];
			const double x0 = m_d.phi[0][0] * f.x0 + m_d.phi[0][1] * f.x1 + m_d.gamma[0] * u;
			const double x1 = m_d.phi[1][0] * f.x0 + m_d.phi[1][1] * f.x1 + m_d.gamma[1] * u;
			f.x0 = x0;
			f.x1 = x1;
			const double v = m_d.gain * x0;
			m_last[size_t(o)] = v;
			out[step][o] = float(v);
		}
		for (int o = outputs; o < Dm3ag::kOutputs; ++o)
			out[step][o] = 0;
	}
}

bool Analog::steady(double eps) const
{
	for (int o = 0; o < Dm3ag::kOutputs; ++o)
		if (std::fabs(m_last[size_t(o)] - m_params.gain * m_hold[size_t(o)]) > eps || std::fabs(m_filter[size_t(o)].x1) > eps * 1e5)
			return false;
	return true;
}

} // namespace hr16
