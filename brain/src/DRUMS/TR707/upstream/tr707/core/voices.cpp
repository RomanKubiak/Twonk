// The TR-707's voicing board after the digital side (voices.h). docs/model.md walks through it.
#include "voices.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace tr707 {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kVcc = 5.0;
constexpr double kVbe = 0.6;
constexpr double kVt = 0.02585;

constexpr double kR79 = 100; // the envelopes' shared charge resistor

// The multiplexed voices: envelope capacitors and discharge resistors.
constexpr double kMuxEgC[8] = {0.047e-6, 0.047e-6, 0.047e-6, 0.047e-6, 0.047e-6, 1e-6, 0.047e-6, 0.047e-6}; // C53 C48 C54 C52 C58 C47 C57 C55
constexpr double kMuxEgR[8] = {4.7e6, 2.2e6, 4.7e6, 4.7e6, 4.7e6, 4.7e6, 2.2e6, 4.7e6};                   // R96 R102 R92 R93 R85 R104 R82 R91
// The envelope buffers (IC38, IC39, TL064 on +5 V / -10 V) swing no higher than about 1.4 V under
// their positive rail: an envelope charged above it reaches the DAC as this much.
constexpr double kEgBufferMax = 3.6;

// The cymbals' envelopes: C50 (crash) discharges only into Q14's base through R58; C49 (ride)
// into Q15's base through R61 and to ground through R73, charged through the germanium D17. R58
// prints 47k (a 47 ms decay; MAME's 470k fits the CC0 crash recording to 0.5 dB, and a photo of
// an early board reads 470k). R73 is the printed 2.2M, which the same photo reads. D17 drops
// 0.1 V, a germanium junction at the few uA the charge ends on (docs/model.md).
constexpr double kCymEgC[2] = {1e-6, 1e-6};
constexpr double kR58 = 470e3, kR61 = 470e3, kR73 = 2.2e6;
constexpr double kGeDrop = 0.1;

// The cymbals' output stages: C35/C34 into R59/R60 22k, R63/R64 to ground at the tap, Q14/Q15
// into IC26 with R62/R65 as feedback. The service notes print R62/R65 "47K" and R63/R64 "100"
// struck through, with 10K and 470 below: a production change (a photo of an early board reads
// 47k/100, a later 707's and a TR-727's 10k/470). Every recording of a real unit has the cymbals
// where 47k/100 put them (+9 to +15 dB over 10k/470 against the other voices), so those are taken.
constexpr double kR59 = 22e3, kR63 = 100, kR62 = 47e3;

// The transistor VCAs (Q14, Q15, Q32: 2SD1469, the signal on the collector, the emitter at an
// inverting stage's virtual ground): the collector-emitter conductance near Vce = 0 follows the
// base current, g = kQ * Ib (kQ is about the reverse hFE over Vt). The stage's gain is
// R62/R59 * x / (1 + x), x = g times the tap's source resistance (R59 || R63). The cymbals' kQ
// fitted to decays and levels together (docs/model.md): the crash's 2030 and the ride's 1220
// (each its own 2SD1469) put samplivor's crash at the other voices' accent codes (40, 63) to 0.3
// and 0.9 dB rms, the ride as loud against the other voices as the factory-pattern video has it
// at the codes the firmware writes, and the CC0 curve and four packs' rides within 0.95 dB rms
// on average. The hat's 1000 to five units' closed and open hats.
constexpr double kQCym[2] = {2030, 1220}, kQHat = 1000;
constexpr double kQIs = 2e-15; // the base-emitter junction: Vbe = 0.6 V at 20 uA

// The diodes (D12, D201-D210): 1N4148-like.
constexpr double kDIs = 2.52e-9, kDN = 1.752;

// The op-amps on the Volume board and the hat/cymbal VCAs run from +5 V / -10 V: their outputs
// swing from about -8.7 V to +3.7 V.
constexpr double kOpampHi = 3.7, kOpampLo = -8.7;

// The channel input networks {R1, Rd (0 = none), C1, C2, R2}: R1 (with Rd and two antiparallel
// diodes across it on the bass, snare and toms) into C1 to ground, C2 on to R2 at the inverting
// stage's virtual ground; the LEVEL fader is the feedback resistor.
constexpr double kNet[kChannelCount][5] = {
	{22e3, 10e3, 0.01e-6, 1e-6, 33e3},     // BD: R231, R255 + D201/D202, C213, C214, R234
	{22e3, 2.2e3, 470e-12, 1e-6, 33e3},    // SD: R232, R256 + D203/D204, C216, C215, R233
	{22e3, 4.7e3, 0.01e-6, 1e-6, 47e3},    // LT: R235, R257 + D205/D206, C217, C218, R238
	{22e3, 4.7e3, 0.01e-6, 1e-6, 47e3},    // MT: R236, R258 + D207/D208, C220, C219, R237
	{22e3, 4.7e3, 0.01e-6, 1e-6, 47e3},    // HT: R239, R259 + D209/D210, C221, C222, R242
	{22e3, 0, 470e-12, 0.01e-6, 47e3},     // RIM/COW: R240, C224, C223, R241
	{22e3, 0, 470e-12, 0.01e-6, 33e3},     // HCP/TAMB: R243, C225, C226, R246
	{22e3, 0, 470e-12, 0.01e-6, 22e3},     // HH: R244, C228, C227, R245
	{10e3, 0, 470e-12, 0.01e-6, 22e3},     // CRASH: R247, C229, C230, R250
	{10e3, 0, 470e-12, 0.01e-6, 22e3},     // RIDE: R248, C232, C231, R249
};
constexpr double kFader = 50e3;  // VR202-VR211
constexpr double kMaster = 50e3; // VR212a/b
// Pan resistors into the left and right summing amps.
constexpr double kMixL[kChannelCount] = {22e3, 33e3, 22e3, 33e3, 47e3, 33e3, 33e3, 47e3, 33e3, 22e3};
constexpr double kMixR[kChannelCount] = {22e3, 33e3, 47e3, 33e3, 22e3, 33e3, 33e3, 22e3, 22e3, 47e3};

// The multiplexed DAC (IC37 and its reference): the envelope through Q44 sets part of the
// reference current, R156 from +5 V the rest; the output current pulls the node fed from the
// envelope through R147 + R148; two emitter followers (Q43, Q41) after it.
double muxDacVolts(double vEg, uint8_t data)
{
	constexpr double R156 = 12e3, R153 = 2.2e3, R147 = 2.2e3, R148 = 2.2e3;
	const double vIn = std::max(std::min(vEg, kEgBufferMax) - kVbe, 0.0); // Q44 off below one Vbe
	const double iRef = kVcc / R156 + vIn / R153;
	const double iOut = double(data) / 256.0 * iRef;
	return vIn - (R147 + R148) * iOut - 2 * kVbe;
}

// A function of a voltage as a table (linear interpolation), with its slope.
struct Table {
	double lo = 0, step = 1, inv = 1;
	std::vector<float> y;
	template <typename F> void build(double from, double to, double dv, F f)
	{
		lo = from;
		step = dv;
		inv = 1.0 / dv;
		const int n = int(std::ceil((to - from) / dv)) + 1;
		y.resize(size_t(n));
		for (int i = 0; i < n; ++i)
			y[size_t(i)] = float(f(from + i * dv));
	}
	// value and slope at v (clamped to the table's ends, the slope there kept)
	double at(double v, double &slope) const
	{
		double x = (v - lo) * inv;
		const int last = int(y.size()) - 2;
		int i = int(std::floor(x));
		i = std::clamp(i, 0, last);
		const double f = x - i;
		const double y0 = y[size_t(i)], y1 = y[size_t(i) + 1];
		slope = (y1 - y0) * inv;
		return y0 + (y1 - y0) * f;
	}
};

// Current through R in series with a junction (Is, n), at v across both (v > 0; 0 below).
double seriesJunction(double v, double r, double is, double nvt)
{
	if (v <= 0)
		return 0;
	// i = (v - nvt ln(i/is + 1)) / r: Newton on i, from the larger of the two bounds' guesses
	double i = std::max(v / r * 0.5, 1e-15);
	for (int k = 0; k < 60; ++k) {
		const double vd = nvt * std::log(i / is + 1);
		const double f = i * r + vd - v;
		const double df = r + nvt / (i + is);
		double next = i - f / df;
		if (next <= 0)
			next = i * 0.1;
		if (std::fabs(next - i) < 1e-15 + 1e-9 * i) {
			i = next;
			break;
		}
		i = next;
	}
	return i;
}

struct Tables {
	Table diode[3];       // Rd 10k, 2.2k, 4.7k with two antiparallel diodes: odd, in amps
	Table base[3];        // base current through R58, R61, R124 into a 2SD1469
	Table closed;         // R123 + D12 + Q31 (closed hat)
	Tables()
	{
		const double rd[3] = {10e3, 2.2e3, 4.7e3};
		for (int k = 0; k < 3; ++k)
			diode[k].build(-12, 12, 1e-3, [&](double v) {
				const double i = seriesJunction(std::fabs(v), rd[k], kDIs, kDN * kVt);
				return v < 0 ? -i : i;
			});
		const double rb[3] = {kR58, kR61, 220e3};
		for (int k = 0; k < 3; ++k)
			base[k].build(-1, 6, 0.5e-3, [&](double v) { return seriesJunction(v, rb[k], kQIs, kVt); });
		closed.build(-1, 6, 0.5e-3, [&](double v) { return seriesJunction(v - 0.05, 10e3, kDIs, kDN * kVt); });
	}
};
const Tables &tables()
{
	static const Tables t;
	return t;
}

// A band-pass H(s) = gain * (w0/Q) s / (s^2 + (w0/Q) s + w0^2) as a TPT state-variable filter.
void designBpf(double fc, double q, double gain, double t, double &g, double &k, double &a1, double &a2, double &a3, double &outGain)
{
	g = std::tan(kPi * fc * t);
	k = 1.0 / q;
	a1 = 1.0 / (1.0 + g * (g + k));
	a2 = g * a1;
	a3 = g * a2;
	outGain = gain * k;
}

// MAME's rc_rr_bandpass_calc.
void rcRr(double r1, double r2, double c1, double c2, double &fc, double &q, double &gain)
{
	const double x = std::sqrt(r1 * r2 * c1 * c2), y = r1 * c1 + r2 * c2 + r2 * c1, z = r2 * c1;
	fc = 1.0 / (2 * kPi * x);
	q = x / y;
	gain = z / y;
}

inline double bpfStep(double x, double &s1, double &s2, double a1, double a2, double a3)
{
	const double v3 = x - s2;
	const double v1 = a1 * s1 + a2 * v3;
	const double v2 = s2 + a2 * s1 + a3 * v3;
	s1 = 2 * v1 - s1;
	s2 = 2 * v2 - s2;
	return v1;
}

// A transistor VCA's gain from its input divider (Rs into Rp to ground, the collector at the tap)
// to its inverting stage (Rf): -Rf * g * Rp / (Rs + Rp + g Rp Rs), which saturates at -Rf/Rs.
inline double vcaGain(double g, double rs, double rp, double rf)
{
	return -rf * g * rp / (rs + rp + g * rp * rs);
}

} // namespace

Voices::Voices()
{
	m_level.fill(0.75);
	(void)tables();
	prepare(kSlotRate);
	reset();
}

void Voices::prepare(double slotRate)
{
	m_t = 1.0 / slotRate;
	m_still.fill(false);
	for (int i = 0; i < kChannelCount; ++i) {
		auto &n = m_net[size_t(i)];
		const double r1 = kNet[i][0], rd = kNet[i][1], c1 = kNet[i][2], c2 = kNet[i][3], r2 = kNet[i][4];
		n.gc1 = 2 * c1 / m_t;
		const double gc2 = 2 * c2 / m_t;
		n.k = 1.0 / (1 + gc2 * r2);
		n.a = gc2 * n.k;
		n.r1inv = 1.0 / r1;
		n.r2 = r2;
		n.diode = rd == 10e3 ? 0 : rd == 2.2e3 ? 1 : rd == 4.7e3 ? 2 : -1;
		m_mixL[size_t(i)] = -kMaster / kMixL[i];
		m_mixR[size_t(i)] = -kMaster / kMixR[i];
	}
	{
		double fc, q, gain;
		// R114, R112, C79 in series with C211 (the master stage's coupling cap; nothing holds the
		// node between them), C76
		rcRr(1e3, 47e3, 1e-6 * 10e-6 / (1e-6 + 10e-6), 0.01e-6, fc, q, gain);
		designBpf(fc, q, gain, m_t, m_outBpf.g, m_outBpf.k, m_outBpf.a1, m_outBpf.a2, m_outBpf.a3, m_outBpf.gain);
	}
	const auto onePole = [&](double rc) {
		const double g = std::tan(kPi * m_t / (2 * kPi * rc));
		return g / (1 + g);
	};
	m_lpG = onePole(1e3 * 0.01e-6);
	m_hatHpfA = onePole((10e3 + 220) * 1e-6);
	m_cymHpfA = onePole((22e3 + 470) * 1e-6);
	levelsChanged();
	triggersChanged(m_s.triggers, m_accent);
}

void Voices::reset()
{
	m_s = State{};
	m_still.fill(false);
	m_hatTriggering = false;
	m_hatClosed = false;
	// the sample-and-holds at the DAC's resting output (no envelope, code 0x80), every coupling
	// capacitor charged to it
	for (auto &h : m_s.hold)
		h = muxDacVolts(0, 0x80);
	const int muxCh[8] = {kChBass, kChSnare, kChLowTom, kChMidTom, kChHiTom, -1, kChRim, kChClap};
	for (int v = 0; v < 8; ++v)
		if (muxCh[v] >= 0) {
			m_s.vn[size_t(muxCh[v])] = m_s.hold[size_t(v)];
			m_s.vc2[size_t(muxCh[v])] = m_s.hold[size_t(v)];
		}
	m_s.hatHpf = m_s.hold[5];
	triggersChanged(0x3ff, 0);
}

void Voices::setState(const State &s)
{
	m_s = s;
	m_still.fill(false);
	m_hatClosed = (m_s.voiceSelect >> 5) & 1;
	m_hatTriggering = !(m_s.triggers & (1 << 5));
	triggersChanged(m_s.triggers, m_accent);
}

void Voices::setLevel(int channel, double position)
{
	if (channel < 0 || channel >= kChannelCount)
		return;
	m_level[size_t(channel)] = std::clamp(position, 0.0, 1.0);
	levelsChanged();
}

void Voices::setVolume(double position)
{
	m_volume = std::clamp(position, 0.0, 1.0);
}

void Voices::levelsChanged()
{
	for (int i = 0; i < kChannelCount; ++i)
		m_levelGain[size_t(i)] = -kFader * m_level[size_t(i)];
}

// The triggered envelopes charge through R79 from the ACCENT CV; every triggered capacitor and
// discharge path hangs on R79 at once, so two voices together charge more slowly and lower.
void Voices::triggersChanged(uint16_t triggers, uint8_t accent)
{
	m_s.triggers = triggers;
	m_accent = accent;
	const double accentV = kVcc * double(accent & 0x3f) / 63.0 - kVbe;
	double c = 0, gInv = 0;
	for (int i = 0; i < 8; ++i)
		if (!(triggers & (1 << i))) {
			c += kMuxEgC[i];
			gInv += 1.0 / kMuxEgR[i];
		}
	for (int i = 0; i < 2; ++i)
		if (!(triggers & (1 << (8 + i)))) {
			c += kCymEgC[i];
			gInv += 1.0 / (i == 0 ? kR58 : kR61); // the base current, roughly
		}
	const double rd = gInv > 0 ? 1.0 / gInv : 1e12;
	const double rCharge = kR79 * rd / (kR79 + rd);
	const double vCharge = std::max(accentV, 0.0) * rd / (kR79 + rd);
	for (int i = 0; i < 8; ++i) {
		Eg &eg = m_muxEg[size_t(i)];
		if (!(triggers & (1 << i))) {
			eg.target = vCharge;
			eg.a = std::exp(-m_t / (rCharge * c));
		} else {
			eg.target = 0;
			eg.a = std::exp(-m_t / (kMuxEgR[i] * kMuxEgC[i]));
		}
	}
	for (int i = 0; i < 2; ++i) {
		Eg &eg = m_cymEg[size_t(i)];
		eg.target = i == 1 ? std::max(vCharge - kGeDrop, 0.0) : vCharge;
		eg.a = std::exp(-m_t / (rCharge * c));
	}
}

// One slot of a channel's input network, trapezoidal: f(vin - vn) = C1's current + the C2/R2
// branch's, f = R1 (and the diode branch); Newton on vn from the last slot's. Returns the current
// into the level stage's virtual ground.
double Voices::netStep(const Net &n, double vin, double &vn, double &i1, double &vc2, double &i2, uint64_t &unconverged)
{
	const double b = (-n.a * vc2 - n.k * i2);
	const double g = n.gc1 + n.a;
	const double h = -n.gc1 * vn - i1 + b;
	double x;
	if (n.diode < 0) {
		x = (vin * n.r1inv - h) / (g + n.r1inv);
	} else {
		const Table &d = tables().diode[n.diode];
		x = vn;
		bool converged = false;
		for (int it = 0; it < 12; ++it) {
			const double u = vin - x;
			double slope;
			const double f = u * n.r1inv + d.at(u, slope) - g * x - h;
			const double dx = f / (n.r1inv + slope + g);
			x += dx;
			if (std::fabs(dx) < 1e-7) {
				converged = true;
				break;
			}
		}
		if (!converged)
			++unconverged;
	}
	i1 = n.gc1 * (x - vn) - i1;
	i2 = n.a * x + b;
	vc2 = x - i2 * n.r2;
	vn = x;
	return i2;
}

// One slot of the hat's envelope (backward Euler, the junction currents linearised at C71's
// voltage): C70 charged from +5 V through Q20 and R128 while the hat is triggered; R127 on to C71,
// which R126, Q32's base (R124) and, for the closed hat, R123 + D12 + Q31 discharge. Returns Q32's
// base current.
double Voices::hatStep(double t, bool triggering, bool closed, double &c70v, double &c71v)
{
	const Tables &tb = tables();
	constexpr double C70 = 1e-6, C71 = 1e-6, R128 = 100, R127 = 4.7e3, R126 = 1e6, Vs = kVcc - 0.1;
	double d1, d2 = 0;
	double i0 = tb.base[2].at(c71v, d1);
	if (closed) {
		i0 += tb.closed.at(c71v, d2);
		d1 += d2;
	}
	const double on = triggering ? 1.0 / R128 : 0.0;
	const double a11 = C70 / t + on + 1 / R127, a12 = -1 / R127;
	const double a21 = -1 / R127, a22 = C71 / t + 1 / R127 + 1 / R126 + d1;
	const double b1 = C70 / t * c70v + on * Vs;
	const double b2 = C71 / t * c71v - i0 + d1 * c71v;
	const double det = a11 * a22 - a12 * a21;
	c70v = (b1 * a22 - a12 * b2) / det;
	c71v = (a11 * b2 - a21 * b1) / det;
	return tb.base[2].at(c71v, d1);
}

// One slot of a cymbal envelope with its switch off (backward Euler): the base current, and R73 on
// the ride. Returns the base current.
double Voices::cymbalStep(int which, double t, double &v)
{
	const Tables &tb = tables();
	double dI;
	double iNow = tb.base[which].at(v, dI);
	if (which == 1) {
		iNow += v / kR73;
		dI += 1.0 / kR73;
	}
	v -= t * iNow / (kCymEgC[which] + t * dI);
	return tb.base[which].at(v, dI);
}

void Voices::runNetwork(int channel, const double *in, double *out, int n, double slotRate)
{
	Voices v;
	v.prepare(slotRate);
	const Net &net = v.m_net[size_t(channel)];
	double vn = in[0], i1 = 0, vc2 = in[0], i2 = 0;
	uint64_t unconverged = 0;
	for (int k = 0; k < n; ++k)
		out[k] = netStep(net, in[k], vn, i1, vc2, i2, unconverged);
}

void Voices::runHatEnvelope(bool closed, double pulseSeconds, double *ib, int n, double slotRate)
{
	double c70 = 0, c71 = 0;
	for (int k = 0; k < n; ++k)
		ib[k] = hatStep(1.0 / slotRate, k < pulseSeconds * slotRate, closed, c70, c71);
}

void Voices::runCymbalEnvelope(int which, double v0, double *ib, int n, double slotRate)
{
	double v = v0;
	for (int k = 0; k < n; ++k)
		ib[k] = cymbalStep(which, 1.0 / slotRate, v);
}

void Voices::slot(const Slot &s, float channel[kChannelCount], float &left, float &right)
{
	const Tables &tb = tables();
	if (s.triggers != m_s.triggers || (s.triggers != 0x3ff && s.accent != m_accent))
		triggersChanged(s.triggers, s.accent);
	else
		m_accent = s.accent;
	m_hatTriggering = !(s.triggers & (1 << 5));
	m_hatClosed = (s.voiceSelect >> 5) & 1;
	m_s.voiceSelect = s.voiceSelect;

	// envelopes
	for (int i = 0; i < 8; ++i) {
		auto &v = m_s.muxEg[size_t(i)];
		v = m_muxEg[size_t(i)].target + (v - m_muxEg[size_t(i)].target) * m_muxEg[size_t(i)].a;
	}
	double cymG[2];
	for (int i = 0; i < 2; ++i) {
		auto &v = m_s.cymEg[size_t(i)];
		if (!(s.triggers & (1 << (8 + i)))) {
			v = m_cymEg[size_t(i)].target + (v - m_cymEg[size_t(i)].target) * m_cymEg[size_t(i)].a;
			double dI;
			cymG[i] = kQCym[i] * tb.base[i].at(v, dI);
		} else {
			cymG[i] = kQCym[i] * cymbalStep(i, m_t, v);
		}
	}
	const double hatG = kQHat * hatStep(m_t, m_hatTriggering, m_hatClosed, m_s.hatC70, m_s.hatC71);

	// the DAC's output for the voice on it this slot, into its sample-and-hold
	m_s.hold[s.dacVoice & 7] = muxDacVolts(m_s.muxEg[s.dacVoice & 7], s.dacData);

	// per channel source voltages
	double src[kChannelCount];
	src[kChBass] = m_s.hold[0];
	src[kChSnare] = m_s.hold[1];
	src[kChLowTom] = m_s.hold[2];
	src[kChMidTom] = m_s.hold[3];
	src[kChHiTom] = m_s.hold[4];
	src[kChRim] = m_s.hold[6];
	src[kChClap] = m_s.hold[7];
	{
		// the hat: C69 into R125, R121 to ground at the tap, Q32 from the tap into IC42a (R120)
		const double x = m_s.hold[5];
		const double v = m_hatHpfA * (x - m_s.hatHpf);
		const double lp = v + m_s.hatHpf;
		m_s.hatHpf = lp + v;
		const double hp = x - lp;
		src[kChHiHat] = std::clamp(vcaGain(hatG, 10e3, 220, 4.7e3) * hp, kOpampLo, kOpampHi);
	}
	for (int i = 0; i < 2; ++i) {
		// C35/C34 into R59/R60, R63/R64 to ground at the tap, Q14/Q15 into IC26 (R62/R65)
		const double x = kVcc * double(s.cymbal[i] & 0x3f) / 63.0;
		double &st = m_s.cymHpf[size_t(i)];
		const double v = m_cymHpfA * (x - st);
		const double lp = v + st;
		st = lp + v;
		src[kChCrash + i] = std::clamp(vcaGain(cymG[i], kR59, kR63, kR62) * (x - lp), kOpampLo, kOpampHi);
	}

	double mixL = 0, mixR = 0;
	for (int i = 0; i < kChannelCount; ++i) {
		// a network at an exact fixed point with the same input stays there: its step is skipped
		// (bit-identical: the step is a function of the input and the state alone)
		const size_t c = size_t(i);
		if (!(m_still[c] && src[i] == m_netIn[c])) {
			const double vn = m_s.vn[c], i1 = m_s.i1[c], vc2 = m_s.vc2[c], i2 = m_s.i2[c];
			netStep(m_net[c], src[i], m_s.vn[c], m_s.i1[c], m_s.vc2[c], m_s.i2[c], m_unconverged);
			m_still[c] = src[i] == m_netIn[c] && vn == m_s.vn[c] && i1 == m_s.i1[c] && vc2 == m_s.vc2[c] && i2 == m_s.i2[c];
			m_netIn[c] = src[i];
		}
		const double i2 = m_s.i2[c];
		const double y0 = std::clamp(i2 * m_levelGain[size_t(i)], kOpampLo, kOpampHi);
		double &st = m_s.lp[size_t(i)];
		const double v = m_lpG * (y0 - st);
		const double y = v + st;
		st = y + v;
		channel[i] = float(y);
		if (!m_plugged[size_t(i)]) {
			mixL += m_mixL[size_t(i)] * y;
			mixR += m_mixR[size_t(i)] * y;
		}
	}
	// the master stage (VOLUME as its feedback), then C211/C212 and the output networks
	const double l = std::clamp(mixL * m_volume, kOpampLo, kOpampHi);
	const double r = std::clamp(mixR * m_volume, kOpampLo, kOpampHi);
	left = float(bpfStep(l, m_s.outL1, m_s.outL2, m_outBpf.a1, m_outBpf.a2, m_outBpf.a3) * m_outBpf.gain);
	right = float(bpfStep(r, m_s.outR1, m_s.outR2, m_outBpf.a1, m_outBpf.a2, m_outBpf.a3) * m_outBpf.gain);
}

// With every address counter stopped (Board::soundIdle) the DACs hold still: what is left is the
// coupling capacitors settling, so the outputs alone say when it is quiet.
bool Voices::settled(float eps) const
{
	if (m_s.triggers != 0x3ff)
		return false;
	for (int i = 0; i < kChannelCount; ++i)
		if (std::fabs(m_s.lp[size_t(i)]) > eps)
			return false;
	return std::fabs(m_s.outL1) < eps && std::fabs(m_s.outR1) < eps;
}

} // namespace tr707
