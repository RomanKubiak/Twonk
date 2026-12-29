// From the analog stage's rate (200 kHz) down to the host's rate: a streaming windowed-sinc
// (Kaiser) polyphase resampler over several channels at once. The passband ends at 20 kHz; the
// transition runs from there to where its alias folds back onto 20 kHz, so nothing folds into the
// audible band.
#pragma once

#include <cstdint>

#include <algorithm>
#include <cmath>
#include <vector>

namespace tr707 {

class Resampler {
public:
	void prepare(double inRate, double outRate, int channels)
	{
		constexpr double kPi = 3.14159265358979323846;
		m_channels = channels;
		m_step = inRate / outRate;
		const double pass = std::min(20000.0, 0.45 * outRate);
		const double stop = std::max(pass + 1000.0, outRate - pass); // its alias lands on `pass`
		const double fc = 0.5 * (pass + stop) / inRate;              // cycles per input sample
		const double width = (stop - pass) / inRate;
		constexpr double kAtten = 96.0;
		const double beta = 0.1102 * (kAtten - 8.7);
		m_half = std::max(8, int(std::ceil((kAtten - 8) / (2.285 * 2 * kPi * width) / 2)));
		const int taps = 2 * m_half;
		m_table.assign(size_t((kPhases + 1) * taps), 0.0f);
		auto bessel0 = [](double x) {
			double s = 1, t = 1;
			for (int k = 1; k < 40; ++k) {
				t *= (x / (2 * k)) * (x / (2 * k));
				s += t;
			}
			return s;
		};
		const double i0b = bessel0(beta);
		for (int p = 0; p <= kPhases; ++p) {
			const double frac = double(p) / kPhases;
			for (int j = 0; j < taps; ++j) {
				const double t = (j - m_half + 1) - frac; // input samples from the output instant
				const double s = std::fabs(t) < 1e-12 ? 2 * fc : std::sin(2 * kPi * fc * t) / (kPi * t);
				const double r = t / (m_half + 1);
				const double w = std::fabs(r) >= 1 ? 0 : bessel0(beta * std::sqrt(1 - r * r)) / i0b;
				m_table[size_t(p * taps + j)] = float(s * w);
			}
		}
		m_coeffs.assign(size_t(taps), 0.0f);
		m_len = 2 * taps; // ring, doubled for wrap-free reads
		m_hist.assign(size_t(channels * 2 * m_len), 0.0f);
		reset();
	}

	void reset()
	{
		std::fill(m_hist.begin(), m_hist.end(), 0.0f);
		m_write = 0;
		m_pos = 0;
		m_count = 0;
	}

	// Where it stands in time (for a session saved while quiet: the history is zeros then).
	struct Phase {
		double pos;
		int64_t count;
		int write;
	};
	Phase phase() const { return {m_pos, m_count, m_write}; }
	void setPhase(const Phase &p)
	{
		std::fill(m_hist.begin(), m_hist.end(), 0.0f);
		m_pos = p.pos;
		m_count = p.count;
		m_write = ((p.write % m_len) + m_len) % m_len;
	}

	// The delay it adds, in output samples.
	double latencyOut() const { return m_half / m_step; }
	int channels() const { return m_channels; }

	// Pushes one input frame (a value per channel). Returns whether an output frame is due, and
	// if so writes it to out (one value per channel, only where `want` is non-null or all).
	bool push(const float *in, float *out, const bool *want = nullptr)
	{
		for (int c = 0; c < m_channels; ++c) {
			float *h = &m_hist[size_t(c * 2 * m_len)];
			h[m_write] = in[c];
			h[m_write + m_len] = in[c];
		}
		m_write = (m_write + 1) % m_len;
		if (++m_count > (int64_t(1) << 40)) { // keep the position's fraction exact: both by the same integer
			m_count -= int64_t(1) << 39;
			m_pos -= double(int64_t(1) << 39);
		}
		// output instant t = m_pos (in input samples): taps on inputs floor(t) - half + 1 ..
		// floor(t) + half, so it is due once the newest input reaches floor(t) + half
		const int64_t i = int64_t(std::floor(m_pos));
		if (m_count - 1 < i + m_half)
			return false;
		const double ph = (m_pos - double(i)) * kPhases;
		const int p0 = std::min(int(ph), kPhases - 1);
		const float a = float(ph - p0);
		const int taps = 2 * m_half;
		const float *k0 = &m_table[size_t(p0 * taps)];
		const float *k1 = k0 + taps;
		int first = int(((i - m_half + 1) % m_len + m_len) % m_len);
		// the usual case, only the first two wanted (the MIX OUT): one coefficient per tap for both
		bool pair = m_channels >= 2 && want && want[0] && want[1];
		for (int c = 2; pair && c < m_channels; ++c)
			pair = !want[c];
		if (pair) {
			const float *x = &m_hist[size_t(first)];
			const float *y = &m_hist[size_t(2 * m_len + first)];
			float s0 = 0, s1 = 0, s2 = 0, s3 = 0, t0 = 0, t1 = 0, t2 = 0, t3 = 0;
			int j = 0;
			for (; j + 4 <= taps; j += 4) {
				const float c0 = k0[j] + a * (k1[j] - k0[j]);
				const float c1 = k0[j + 1] + a * (k1[j + 1] - k0[j + 1]);
				const float c2 = k0[j + 2] + a * (k1[j + 2] - k0[j + 2]);
				const float c3 = k0[j + 3] + a * (k1[j + 3] - k0[j + 3]);
				s0 += x[j] * c0;
				s1 += x[j + 1] * c1;
				s2 += x[j + 2] * c2;
				s3 += x[j + 3] * c3;
				t0 += y[j] * c0;
				t1 += y[j + 1] * c1;
				t2 += y[j + 2] * c2;
				t3 += y[j + 3] * c3;
			}
			for (; j < taps; ++j) {
				const float cj = k0[j] + a * (k1[j] - k0[j]);
				s0 += x[j] * cj;
				t0 += y[j] * cj;
			}
			out[0] = (s0 + s1) + (s2 + s3);
			out[1] = (t0 + t1) + (t2 + t3);
			for (int c = 2; c < m_channels; ++c)
				out[c] = 0;
			m_pos += m_step;
			return true;
		}
		// Twonk: the coefficients between the two phases once, not for every channel
		float *const k = m_coeffs.data();
		for (int j = 0; j < taps; ++j)
			k[j] = k0[j] + a * (k1[j] - k0[j]);
		for (int c = 0; c < m_channels; ++c) {
			if (want && !want[c]) {
				out[c] = 0;
				continue;
			}
			const float *x = &m_hist[size_t(c * 2 * m_len + first)];
			float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
			int j = 0;
			for (; j + 4 <= taps; j += 4) {
				s0 += x[j] * k[j];
				s1 += x[j + 1] * k[j + 1];
				s2 += x[j + 2] * k[j + 2];
				s3 += x[j + 3] * k[j + 3];
			}
			for (; j < taps; ++j)
				s0 += x[j] * k[j];
			out[c] = (s0 + s1) + (s2 + s3);
		}
		m_pos += m_step;
		return true;
	}

private:
	static constexpr int kPhases = 256;
	int m_channels = 1;
	double m_step = 1, m_pos = 0;
	int64_t m_count = 0; // int64_t: long is 32 bits on Windows
	int m_half = 8, m_len = 32, m_write = 0;
	std::vector<float> m_table, m_hist, m_coeffs;
};

} // namespace tr707
