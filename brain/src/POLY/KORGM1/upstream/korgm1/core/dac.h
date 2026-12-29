// The converter (KLM-1261, service manual p. 8): one PCM54HP for the four outputs, its 16-bit two's
// complement mantissa from the MDE's DA19-DA4, and a gain range from DA0-DA2: each drives one switch
// of a uPD4053 (IC13) whose commons are tied, so one of three taps of the divider after the I/V
// stage (R89 1.00 k, R87 499, R86 499, 1 %) goes to the sample-and-holds: x1, x998/1998 (-6.03 dB)
// or x499/1998 (-12.05 dB). A floating-point DAC: the steps shrink with the range to 2^-17 of full
// scale, and the taps fall 0.1 % short of exact halves, a step of that size where a signal crosses
// half or a quarter of full scale. Hypotheses: the MDE picks the smallest range that holds the word,
// truncates the mantissa (two's complement) and saturates it at full scale, where the converter
// clips (the level: improvements.md, "Level").
//
// The DAC board after the converter, per output: a sample-and-hold
// (uPD4053 into a 3300 pF hold capacitor; its 3 us acquisition is left out) and two unity-gain
// Sallen-Key low-passes (10 k, 10 k, 1 nF to the output, 470 pF to ground: f0 23.2 kHz, Q 0.73
// each), then the inverting output stage (24 k / 10 k; its 47 pF pole at 141 kHz is left out).
//
// The hold is a zero-order hold at 31.25 kHz: the baseband falls as sinc(f / 31.25 kHz) (-3.9 dB at
// 15.6 kHz) and the images (31.25 kHz - f, ...) come through as far as the filters let them. Here
// the 31.25 kHz stream is zero-stuffed to 62.5 kHz, which makes the first image band (15.6-31.25
// kHz), and filtered by an FIR whose response over 0-31.25 kHz is the board's: the hold's sinc and
// half-sample delay times the two filters, magnitude and phase. The host's resampler then takes it
// from 62.5 kHz.
//
// The one converter serves the outputs in turn, a quarter of a sample each: the MDE's Q field names
// both the output and its quarter of the frame (docs/mde.md), Out 4 in the first, then Out 3, Out 2/R
// and Out 1/L. So the left comes out a quarter of a sample (8 us) after the right, as it does on the
// recordings (0.18-0.31 samples). Here each is early or late against the middle of outputs 1 and 2, so
// the latency is the same with and without it (model 1 has all four at once). The output stage's gain is not applied: the outputs' level stays the DACs' full
// scale at 0 dBFS.
#ifndef LEMUS_KORGM1_DAC_H
#define LEMUS_KORGM1_DAC_H

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace korgm1 {

class DacBoard
{
public:
	// 32 taps at 62.5 kHz (16 per phase), 4 samples' delay: within 0.2 dB of the board below 24 kHz
	static constexpr int kTaps = 32;
	static constexpr int kDelay = 4;

	// slot: when the converter serves this output, in samples against the middle of outputs 1 and 2
	explicit DacBoard(double slot = 0) : m_slot(slot) { design(); }
	// output: 0..3 for Out 1/L, 2/R, 3, 4
	static constexpr double slotOf(int output) { return 0.25 * (3 - output) - 0.625; }

	// The converter's output for the MDE's value x (full scale 1).
	static float convert(float x)
	{
		static constexpr float kTap[3] = { 1.0f, 998.0f / 1998.0f, 499.0f / 1998.0f };
		const float a = std::fabs(x);
		const int range = a < 0.25f ? 2 : a < 0.5f ? 1 : 0;
		const float m = std::floor(x * float(32768 << range));
		return std::min(32767.0f, std::max(-32768.0f, m)) * (kTap[range] / 32768.0f);
	}

	// One 31.25 kHz sample in, the two 62.5 kHz samples of the board's output out.
	void push(float x, float out[2])
	{
		m_hist[size_t(m_pos)] = x;
		const int n = kTaps / 2;
		float a = 0, b = 0;
		for (int k = 0; k < n; ++k)
		{
			const float v = m_hist[size_t((m_pos - k + n) % n)];
			a += m_even[size_t(k)] * v;
			b += m_odd[size_t(k)] * v;
		}
		m_pos = (m_pos + 1) % n;
		out[0] = a;
		out[1] = b;
	}
	void reset() { m_hist.fill(0.0f); }

	// The board's response at f Hz (continuous; for the tools and the tests).
	static std::complex<double> response(double f)
	{
		constexpr double kPi = 3.14159265358979323846;
		const double fs = 31250.0;
		const double x = kPi * f / fs;
		const double sinc = std::abs(x) < 1e-12 ? 1.0 : std::sin(x) / x;
		const std::complex<double> hold = sinc * std::exp(std::complex<double>(0, -x));
		// each Sallen-Key stage: w0^2 / (s^2 + s w0 / Q + w0^2)
		const double r = 10e3, c1 = 1e-9, c2 = 470e-12;
		const double w0 = 1.0 / std::sqrt(r * r * c1 * c2);
		const double q = std::sqrt(r * r * c1 * c2) / (c2 * 2 * r);
		const std::complex<double> s(0, 2 * kPi * f);
		const std::complex<double> sk = w0 * w0 / (s * s + s * w0 / q + w0 * w0);
		return hold * sk * sk;
	}

private:
	void design()
	{
		// frequency sampling over 0-31.25 kHz (the 62.5 kHz Nyquist), the delay kDelay added,
		// then a window over the taps; x2 for the zero-stuffing
		constexpr double kPi = 3.14159265358979323846;
		constexpr int kGrid = 1024;
		const double fs2 = 62500.0;
		std::array<double, kTaps> h{};
		for (int t = 0; t < kTaps; ++t)
		{
			double acc = 0;
			for (int k = 0; k <= kGrid / 2; ++k)
			{
				const double f = fs2 * k / kGrid;
				const std::complex<double> g = response(f) * std::exp(std::complex<double>(0, -2 * kPi * f * (kDelay + 2 * m_slot) / fs2));
				const double w = (k == 0 || k == kGrid / 2) ? 1.0 : 2.0;
				acc += w * (g * std::exp(std::complex<double>(0, 2 * kPi * k * t / double(kGrid)))).real();
			}
			const double win = 0.5 + 0.5 * std::cos(kPi * (t - kDelay) / double(kTaps - kDelay));
			h[size_t(t)] = 2.0 * acc / kGrid * (t <= kDelay ? 1.0 : win);
		}
		// each phase passes DC exactly (the board's DC gain is 1)
		double se = 0, so = 0;
		for (int k = 0; k < kTaps / 2; ++k)
		{
			se += h[size_t(2 * k)];
			so += h[size_t(2 * k + 1)];
		}
		for (int k = 0; k < kTaps / 2; ++k)
		{
			m_even[size_t(k)] = float(h[size_t(2 * k)] / se);
			m_odd[size_t(k)] = float(h[size_t(2 * k + 1)] / so);
		}
	}

	std::array<float, kTaps / 2> m_even{}, m_odd{}, m_hist{};
	int m_pos = 0;
	double m_slot = 0;
};

} // namespace korgm1

#endif
