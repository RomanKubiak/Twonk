// The RY30's own hiss at its outputs (always on, as every Lemus machine has it; it runs on while
// the board sleeps). Added at the host's rate after the resampler. No schematic of the output stage
// is public: the level is fitted to the quiet stretches of recordings once their chain's floor is
// ruled out (docs/improvements.md), white to the outputs' low-pass. Deterministic (a fixed seed from
// prepare), so renders repeat. No JUCE.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ry30 {

class Hiss {
public:
	static constexpr int kOutputs = 4;

	// rms: volts RMS at each jack over 20 kHz.
	void prepare(double rate, double rms)
	{
		m_rate = rate;
		// white over the host's band: its RMS scaled to the 20 kHz the figure is for
		m_scale = rms * std::sqrt(rate / 2 / 20000.0); // white: the same density over the whole band
		m_state = 0x2545f4914f6cdd1dull;
		m_bits = 0;
		m_left = 0;
		m_table = &normalTable(); // built here, off the audio thread
	}

	void sample(float out[kOutputs])
	{
		for (int k = 0; k < kOutputs; ++k)
			out[k] = float(gauss() * m_scale);
	}

private:
	// A standard normal sample: a 64-bit xorshift draw gives four 12-bit indices into a table of the
	// normal distribution's quantiles (4096 of them, scaled to unit variance).
	double gauss()
	{
		if (m_left == 0) {
			m_state ^= m_state << 13;
			m_state ^= m_state >> 7;
			m_state ^= m_state << 17;
			m_bits = m_state;
			m_left = 4;
		}
		--m_left;
		const float v = (*m_table)[size_t(m_bits & 4095)];
		m_bits >>= 16;
		return double(v);
	}
	static const std::array<float, 4096> &normalTable()
	{
		static const std::array<float, 4096> t = [] {
			std::array<float, 4096> q{};
			double sum2 = 0;
			for (int i = 0; i < 4096; ++i) {
				const double p = (i + 0.5) / 4096.0;
				double lo = -6, hi = 6; // the quantile: 0.5 erfc(-x / sqrt 2) = p
				for (int k = 0; k < 60; ++k) {
					const double x = 0.5 * (lo + hi);
					(0.5 * std::erfc(-x / 1.4142135623730951) < p ? lo : hi) = x;
				}
				q[size_t(i)] = float(0.5 * (lo + hi));
				sum2 += double(q[size_t(i)]) * q[size_t(i)];
			}
			const double norm = 1.0 / std::sqrt(sum2 / 4096.0);
			for (auto &v : q)
				v = float(v * norm);
			return q;
		}();
		return t;
	}

	double m_rate = 48000, m_scale = 0;
	uint64_t m_state = 1, m_bits = 0;
	int m_left = 0;
	const std::array<float, 4096> *m_table = &normalTable();
};

} // namespace ry30
