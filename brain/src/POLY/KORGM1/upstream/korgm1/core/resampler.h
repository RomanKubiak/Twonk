// Sample-rate conversion from the M1's 31.25 kHz to the host's rate (from machines/qvgt): a streaming
// windowed-sinc resampler (mono) with a precomputed polyphase kernel, Hann-windowed.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace korgm1 {

class Resampler {
public:
	// cutoffFraction: the passband's edge as a fraction of the lower Nyquist frequency.
	Resampler(double inRate, double outRate, double cutoffFraction = 0.9, int halfTaps = 24)
		: m_step(inRate / outRate), m_half(halfTaps), m_n(2 * halfTaps + 2), m_buf(size_t(2 * m_n), 0.0f), m_w(m_n - 1)
	{
		constexpr double kPi = 3.14159265358979323846;
		const double cutoff = std::min(1.0, outRate / inRate) * cutoffFraction;
		m_table.resize(size_t((kPhases + 1) * 2 * m_half));
		for (int p = 0; p <= kPhases; ++p) {
			const double frac = double(p) / kPhases;
			for (int j = 0; j < 2 * m_half; ++j) {
				const double t = (j - m_half + 1) - frac;
				const double s = std::fabs(t) < 1e-12 ? cutoff : std::sin(kPi * cutoff * t) / (kPi * t);
				const double w = 0.5 * (1 + std::cos(kPi * t / (m_half + 1)));
				m_table[size_t(p * 2 * m_half + j)] = float(s * w);
			}
		}
	}

	// The input-side latency in input samples (the kernel's centre).
	int latencyInput() const { return m_half; }

	void reset()
	{
		std::fill(m_buf.begin(), m_buf.end(), 0.0f);
		m_w = m_n - 1;
		m_pos = 0;
		m_inCount = 0;
	}

	// Pushes one input sample; appends the output samples it completes to `out`.
	template <typename Vec> void push(float x, Vec &out)
	{
		// the history, oldest first, is m_n samples from m_buf[m_w + 1]: each sample goes in twice,
		// m_n apart, so the window is always in one piece
		m_w = m_w + 1 == m_n ? 0 : m_w + 1;
		m_buf[size_t(m_w)] = m_buf[size_t(m_w + m_n)] = x;
		++m_inCount;
		while (m_pos <= double(m_inCount - m_half - 1)) {
			out.push_back(interp(m_pos - double(m_inCount - int64_t(m_n))));
			m_pos += m_step;
		}
	}

private:
	static constexpr int kPhases = 512;

	float interp(double p) const
	{
		const int i0 = int(std::floor(p));
		const double ph = (p - i0) * kPhases;
		const int p0 = int(ph);
		const float a = float(ph - p0);
		const float *k0 = &m_table[size_t(p0 * 2 * m_half)];
		const float *k1 = k0 + 2 * m_half;
		const int first = i0 - m_half + 1, taps = 2 * m_half;
		const float *hist = &m_buf[size_t(m_w + 1)];
		if (first < 0 || first + taps > m_n) { // only ever at the edges
			float acc = 0;
			for (int j = 0; j < taps; ++j) {
				const int idx = first + j;
				if (idx >= 0 && idx < m_n)
					acc += hist[idx] * (k0[j] + a * (k1[j] - k0[j]));
			}
			return acc;
		}
		// four running sums, for the vector units
		const float *x = hist + first;
		float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
		int j = 0;
		for (; j + 4 <= taps; j += 4) {
			s0 += x[j] * (k0[j] + a * (k1[j] - k0[j]));
			s1 += x[j + 1] * (k0[j + 1] + a * (k1[j + 1] - k0[j + 1]));
			s2 += x[j + 2] * (k0[j + 2] + a * (k1[j + 2] - k0[j + 2]));
			s3 += x[j + 3] * (k0[j + 3] + a * (k1[j + 3] - k0[j + 3]));
		}
		for (; j < taps; ++j)
			s0 += x[j] * (k0[j] + a * (k1[j] - k0[j]));
		return (s0 + s1) + (s2 + s3);
	}

	double m_step, m_pos = 0;
	// 64 bits on every system: Windows's long is 32, which wraps after 2^31 inputs, and then the
	// resampler gives no more output: silence
	int64_t m_inCount = 0;
	int m_half, m_n;
	std::vector<float> m_buf;
	int m_w;
	std::vector<float> m_table;
};

} // namespace korgm1
