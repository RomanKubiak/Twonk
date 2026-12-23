// One channel of the BBE 362 (schematic Rev A, 23 Feb 1993): the input network, one half of the
// Exar XR-1071 "BBE II" chip, and the output network. No JUCE; volts in and out.
//
// The chip's topology is its data sheet's (Exar XR-1071, Sept 1996 Rev 1.00, Figure 1 and "System
// description"): a buffered input X; a low-pass L (an internal resistor with the external 0.47 uF on
// pin 9); a high-pass H fed from the All Pass output through the external 4.7 nF into pin 10; the
// band-pass made as L + H - X; the high band through a VCA (DEF and a wide-band peak detector set its
// gain) coupled to the Sum Node by the external 47 nF; the bass boost outputs (G1, G2, tied on the
// 362) into the Sum Node through LO CONTOUR; and the output summer, with the external 220 pF from Sum
// Node to the output across its feedback resistor. The internal values the data sheet doesn't give
// are fitted to its Figures 2, 3 and 5 (tools/research/fit_xr1071.py; docs/research.md, "The chip").
#pragma once

#include <cmath>
#include <cstdint>

namespace bbe362 {

constexpr double kPi = 3.14159265358979323846;

// ---- the parts around the chip (schematic sheet 1)
constexpr double kR6 = 1e3;     // input series resistor (R6, R7)
constexpr double kC21 = 2.2e-6; // input coupling (C21, C22)
constexpr double kRin = 50e3;   // the chip's input resistance: the manual's 50k input impedance
constexpr double kC17 = 0.47e-6; // pin 9 Low Pass (C17, C18)
constexpr double kC15 = 4.7e-9;  // pins 8-10 All Pass -> High Pass (C15, C16)
constexpr double kC13 = 47e-9;   // pin 11 VCA Out -> 14 Sum Node (C13, C14)
constexpr double kC11 = 220e-12; // pin 14 Sum Node -> 15 Out (C11, C12)
constexpr double kC9 = 1e-6;     // output coupling (C9, C10)
constexpr double kR4 = 1e3;      // output series resistor (R4, R5)
constexpr double kR14 = 100e3;   // output to ground at the jack (R14, R15)
constexpr double kRail = 12.0;   // 7812 / 7912
constexpr double kVLo = 100e3;   // LO CONTOUR, VR1A/B, 100k dual
constexpr double kVProcess = 5e3; // PROCESS, VR2, 5k linear from ground to V-

// ---- the chip's insides, fitted (docs/research.md, "The chip"; private/docs/digitized/)
// Figure 3's five curves to 0.06-0.08 dB rms each, Figure 2's phase inside its bundle.
constexpr double kRlp = 1877.7;  // with C17: the low band's corner, 180 Hz
constexpr double kRhp = 13041.4; // with C15: the high band's corner, 2.60 kHz
constexpr double kRf = 23369.4;  // the output summer's feedback: with C11 a pole at 31.0 kHz
constexpr double kRv = 14122.5;  // the VCA's output into C13: 240 Hz
constexpr double kKL = 2.32544, kKH = 2.39508, kKX = 1.26493; // the summer's weights: L, H, X
constexpr double kVcaMax = 2.06152; // the VCA at full DEF (Figure 3's top curve, linear in DEF)
// The bass boost: G1 and G2 tied (pins 12-13, as on the 362) into the Sum Node through LO CONTOUR:
// K * Rth / (Rth + R). Figure 5's path #4 (K, Rth), its #2 and #3 separately (0.708 with 11.8k, 1.301
// with 6.36k) add to the same: Norton currents into the virtual ground.
constexpr double kBassK = 2.009, kBassRth = 4078.0;

// ---- the detector and the definition control. The XR-1071's data sheet gives neither its law nor its
// times; NJR's NJM2153, which NJR's cross-reference lists as the XR1071's replacement, gives both
// (its data sheet: high-band gain 12 / 9.2 / 0 dB at 0 / -35 / -50 dBV, attack 100 us, recovery
// 500 ms). Its width and times are kept; its floor is 15 dB lower here: a real 362's boost holds flat
// through a drum loop's and a vocal's dynamics where the NJM2153's floor lets it fall 1 dB, and the
// 362's calibration procedure's 5 kHz check reads the detector nearly full at -10 dBu (docs/research.md,
// "The detector"). Waits on data: a 362 recording of a tone at several levels (improvements.md).
constexpr double kLawFloorDbv = -65.0; // no boost at or under
constexpr double kLawWidthDb = 15.0;   // 63 % of full boost 15 dB above the floor
constexpr double kAttackS = 100e-6;
constexpr double kRecoveryS = 0.500;   // the detector falls 50 dB in this time

// The pot laws. LO CONTOUR: R between the tied G outputs and the Sum Node, an audio taper reading
// from its clockwise end (the data sheet's "two ganged audio-taper 100 kOhm potentiometers"; the 362XL's
// parts list marks it 100KC): 10 % of the track at mid-rotation.
inline double audioTaper(double x)
{
	constexpr double k = 4.394449154672439; // (e^(k/2) - 1) / (e^k - 1) = 0.1
	return (std::exp(k * x) - 1) / (std::exp(k) - 1);
}
inline double loContourOhms(double rotation) { return kVLo * audioTaper(1.0 - rotation); }
inline double bassBoost(double rotation)
{
	const double r = loContourOhms(rotation);
	return kBassK * kBassRth / (kBassRth + r);
}


// The chip's noise, input-referred white densities fitted to the data sheet's three figures (IEC-A,
// a 22 kHz band): BBE on, -95 dBA with the bass boost at its minimum and -93 at its maximum; bypass,
// -113 dBA. The buffer's (both paths), the band-splitter's (the BBE path) and the bass amplifiers'
// (G1, G2: their share of the boost). Unweighted over 20 kHz the 362 at noon comes to -90.9 dBu: the
// manual's -90 dBu.
constexpr double kNoiseBuffer = 2.009e-8; // V/sqrt(Hz)
constexpr double kNoiseBbe = 1.6209e-7;
constexpr double kNoiseBass = 7.1982e-8;

// The rails' reach: the chip's output swings to about 1.5 V from each 12 V rail (NJM2153, the
// XR-1071's successor: 8.4 V rms on +-15 V, the same headroom); its input buffer to about 1 V.
constexpr double kOutSwing = 10.5;
constexpr double kInSwing = 11.0;

// The unit's calibration: what may differ from chip to chip within the data sheet's spread.
struct Calibration {
	// The fixed paths' gain against the data sheet's typical chip (the output summer's resistor
	// ratio): -0.5 dB puts every check in the 362's calibration procedure within its +-0.5 dB
	// (tools/service); the data sheet's spread is +-0.5 dB (A_LB1 0.0-1.0 dB, A_HB -0.4-1.6 dB).
	double chipGainDb = -0.5;
	bool operator==(const Calibration &o) const { return chipGainDb == o.chipGainDb; }
};

// A trapezoidal (TPT) one-pole: lp() and hp() share the state.
struct OnePole {
	double g = 0, s = 0;
	void set(double fc, double rate)
	{
		const double t = std::tan(kPi * std::fmin(fc, 0.49 * rate) / rate);
		g = t / (1 + t);
	}
	double lp(double x)
	{
		const double v = (x - s) * g;
		const double y = v + s;
		s = y + v;
		return y;
	}
	double hp(double x) { return x - lp(x); }
};

// A low-pass pole high in the band (the output's 31 kHz): its pole by the matched z-transform and a
// zero placed so the magnitude is the analog's at DC and at 18 kHz. A bilinear one-pole at twice
// 44.1 kHz reads 0.76 dB high at 20 kHz (warped to Nyquist); this, under 0.015 dB from 20 Hz to
// 20 kHz at 88.2 kHz and up.
struct HighPole {
	double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
	void set(double fc, double rate)
	{
		a1 = -std::exp(-2 * kPi * fc / rate);
		const double fm = std::fmin(18000.0, 0.4 * rate), w = 2 * kPi * fm / rate, c = std::cos(w);
		// |b0 + b1 e^-jw|^2 = |1 + a1 e^-jw|^2 |Ha(fm)|^2 with b0 + b1 = 1 + a1 (DC)
		const double target = (1 + 2 * a1 * c + a1 * a1) / (1 + (fm / fc) * (fm / fc));
		const double sum = 1 + a1;
		const double qa = 2 - 2 * c, qb = -2 * sum + 2 * sum * c, qc = sum * sum - target;
		const double disc = std::sqrt(std::fmax(0.0, qb * qb - 4 * qa * qc));
		b0 = (-qb + disc) / (2 * qa);
		b1 = sum - b0;
	}
	double run(double x)
	{
		const double y = b0 * x + b1 * x1 - a1 * y1;
		x1 = x;
		y1 = y;
		return y;
	}
	void reset() { x1 = y1 = 0; }
};

// A soft limit: straight to 90 % of `limit`, then bending into it.
inline double softLimit(double v, double limit)
{
	const double knee = 0.9 * limit;
	const double a = std::fabs(v);
	if (a <= knee)
		return v;
	const double w = limit - knee;
	return std::copysign(knee + w * std::tanh((a - knee) / w), v);
}

// xoshiro256+ and a cheap near-Gaussian (four uniforms): hiss under -90 dBu needs no better.
struct Noise {
	uint64_t st[4] = {0x9E3779B97F4A7C15ull, 0xBF58476D1CE4E5B9ull, 0x94D049BB133111EBull, 0x2545F4914F6CDD1Dull};
	void seed(uint64_t s)
	{
		for (auto &v : st) { // splitmix64
			s += 0x9E3779B97F4A7C15ull;
			uint64_t z = s;
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
			v = z ^ (z >> 31);
		}
	}
	uint64_t next()
	{
		const uint64_t r = st[0] + st[3], t = st[1] << 17;
		st[2] ^= st[0];
		st[3] ^= st[1];
		st[1] ^= st[2];
		st[0] ^= st[3];
		st[2] ^= t;
		st[3] = (st[3] << 45) | (st[3] >> 19);
		return r;
	}
	// Unit variance.
	double gauss()
	{
		const uint64_t a = next(), b = next();
		const double k = 1.0 / 4294967296.0;
		const double u = double(a & 0xffffffffu) + double(a >> 32) + double(b & 0xffffffffu) + double(b >> 32);
		return (u * k - 2.0) * 1.7320508075688772;
	}
};

// One channel at the rate it's prepared at (the plugin's: the host's times two).
class Channel {
public:
	void prepare(double rate);
	void setCalibration(const Calibration &c);
	// LO CONTOUR's rotation, 0-1.
	void setLo(double rotation) { m_beta = bassBoost(rotation); }
	// DEF's share of the full definition: PROCESS's rotation (VR2's wiper, ground to V-).
	void setDef(double fraction) { m_def = fraction; }
	void setSeed(uint64_t s) { m_noise.seed(s); }
	// For tools only: no hiss (the tail and the response measured without it).
	void setHiss(bool on) { m_hiss = on; }
	void reset();

	// A sample: the jack's volts in (from a low-impedance source); mix: the bypass switches, 0 the
	// BBE path, 1 the buffer. Returns the jack's volts out (unloaded: R14 100k to ground only).
	double process(double vin, double mix)
	{
		// The input: R6 into the clamps (D9, D10 to the rails), C21 into the chip's 50k.
		const double a = inputClamp(vin);
		double x = m_in.hp(a) * (kRin / (kR6 + kRin));
		if (m_hiss)
			x += m_sigBuf * m_noise.gauss();
		x = softLimit(x, kInSwing);
		// The peak detector on the buffered input, and the definition it sets.
		const double ax = std::fabs(x);
		m_env = ax > m_env ? m_env + (ax - m_env) * m_att : m_env * m_rel;
		// (PROCESS at MIN: DEF times the law is zero whatever the law reads; skipping its pow is exact)
		m_vca = m_def > 0 ? kVcaMax * m_def * lawOf(m_env) : 0.0;
		// The bands.
		const double xb = m_hiss ? x + m_sigBbe * m_noise.gauss() : x;
		const double l = m_lp.lp(xb), h = m_hp.hp(xb);
		const double bass = m_hiss ? l + m_sigBass * m_noise.gauss() : l;
		const double v = m_vc.hp(m_vca * h);
		const double sum = m_gain * (kKL * l + kKH * h - kKX * xb + m_beta * bass + v);
		const double on = softLimit(m_sum.run(sum), kOutSwing);
		m_out = on + mix * (x - on);
		// C9 into R4 and R14.
		return m_outc.hp(m_out) * (kR14 / (kR4 + kR14));
	}

	// The VCA's gain and the detector's level (peak volts), the last sample's.
	double vcaGain() const { return m_vca; }
	double detector() const { return m_env; }
	// Pin 15, the chip's output, the last sample's.
	double chipOut() const { return m_out; }
	// The definition the detector gives at a peak level (volts): 0 at the floor or under, 63 % 15 dB over.
	static double lawOf(double env)
	{
		const double r = env * kLawRef;
		return r <= 1.0 ? 0.0 : 1.0 - std::pow(r, kLawExp);
	}
	// The detector's level after `seconds` with no input (asleep): it only falls.
	void decay(double seconds) { m_env *= std::exp(-seconds / kReleaseTau); }

	// The detector's fall: exponential in volts, 50 dB in kRecoveryS.
	static constexpr double kReleaseTau = kRecoveryS * 8.685889638065035 / 50.0;

private:
	// 1 / (the floor's peak volts): a sine at kLawFloorDbv (10^(-65/20)).
	static constexpr double kLawRef = 1.0 / (1.4142135623730951 * 5.623413251903491e-4);
	static_assert(kLawFloorDbv == -65.0, "kLawRef holds the floor's volts");
	static constexpr double kLawExp = -20.0 / (kLawWidthDb * 2.302585092994046);

	OnePole m_in, m_lp, m_hp, m_vc, m_outc;
	HighPole m_sum;
	Noise m_noise;
	double m_rate = 96000;
	double m_beta = bassBoost(0.5), m_def = 0.5, m_gain = 1;
	double m_att = 0, m_rel = 1, m_env = 0, m_vca = 0;
	double m_sigBuf = 0, m_sigBbe = 0, m_sigBass = 0;
	double m_out = 0;
	bool m_hiss = true;

	// Volts at the node after R6, with D9 and D10 to the rails (1N4148s, about 0.6 V on): only past
	// the rails does it differ from the input.
	static double inputClamp(double v)
	{
		const double a = std::fabs(v), on = kRail + 0.4;
		return a <= on ? v : std::copysign(on + 0.3 * std::tanh((a - on) / 0.3), v);
	}
};

} // namespace bbe362
