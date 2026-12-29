#include "a3630/core/unit.h"

#include "a3630/core/circuit.h"
#include "a3630/core/stages.h"

#include <algorithm>
#include <cmath>

namespace a3630 {

namespace stages {

constexpr double kDbuRef = 0.7746; // V rms
constexpr double kSqrt2 = 1.4142135623730951;
constexpr double kDiodeA = kDiodeN * kVt;
constexpr double kGateGain = R37 / R39;
// The settle runs at this rate: the slow parts (C20, C40, C45) settle the same at any rate, and
// every step is stable there (C19 through R30: 0.56 ms).
constexpr double kSettleRate = 8000;

// An "A" (audio) taper pot: 10 % of the track at mid rotation. [EST]
double audioTaper(double x)
{
	x = std::clamp(x, 0.0, 1.0);
	return x < 0.5 ? 0.2 * x : 0.1 + 1.8 * (x - 0.5);
}

double par(double a, double b) { return a * b / (a + b); }
double decay(double fs, double tau) { return std::exp(-1.0 / (fs * tau)); }

// An LF347's output running into its swing: linear to 90 % of it (the data sheet's output stage is
// linear until it saturates), then a short smooth knee to +-swing.
double softClip(double v, double swing)
{
	constexpr double kKnee = 0.9;
	const double a = std::abs(v), k = kKnee * swing;
	if (a <= k)
		return v;
	if (swing <= 1e-6)
		return 0;
	const double w = swing - k;
	return std::copysign(k + w * std::tanh((a - k) / w), v);
}

// W(exp(L)), the Lambert W of e^L, for the diode equations.
double wexp(double L)
{
	if (L < -30)
		return std::exp(L);
	double w = L > 1 ? L - std::log(L) : std::exp(L) / (1 + std::exp(L));
	// Halley steps; once a step returns its own input, every later one would too, so stopping there
	// gives the same bits as all six.
	for (int i = 0; i < 6; i++) {
		const double next = w * (1 + L - std::log(w)) / (1 + w);
		if (next == w)
			break;
		w = next;
	}
	return w;
}

// Node A: D8 from A (anode) to U2 pin 7, R83 across it when soft, and the RATIO network (loadR) to
// ground. Returns V(A).
NodeA nodeAOf(double loadR, bool soft)
{
	const double g = 1 / loadR + (soft ? 1 / R83 : 0);
	return {g, std::log(kDiodeIs / (g * kDiodeA)), soft};
}

double nodeA(double v7, const NodeA &n)
{
	const double c = kDiodeIs + (n.soft ? v7 / R83 : 0);
	const double L = n.logIs + (c / n.g - v7) / kDiodeA;
	return c / n.g - kDiodeA * wexp(L);
}

double nodeA(double v7, double loadR, bool soft) { return nodeA(v7, nodeAOf(loadR, soft)); }

// The current through a 1N4148 in series with r for a total forward voltage v.
double diodeR(double v, double r, double logIs)
{
	const double L = logIs + (v + kDiodeIs * r) / kDiodeA;
	return kDiodeA / r * wexp(L) - kDiodeIs;
}

double diodeR(double v, double r) { return diodeR(v, r, std::log(kDiodeIs * r / kDiodeA)); }

double dbuToRms(double dbu) { return kDbuRef * std::pow(10, dbu / 20); }

// The THRESHOLD wiper (Thevenin); knob 0 = the R1 end, clockwise raises the threshold.
void thresholdWiper(double knob, double rail, double &v, double &r)
{
	const double x = std::clamp(knob, 0.0, 1.0);
	const double up = R1 + R119 * x, dn = R74 + R119 * (1 - x);
	v = rail - 2 * rail * up / (up + dn);
	r = par(up, dn);
}

// RATIO: the pot's section x R120 from the wiper to ground, (1 - x) R120 || R213 above it.
void ratioNetwork(double knob, double &gain, double &load)
{
	const double x = std::clamp(knob, 0.0, 1.0);
	const double lo = R120 * x, hi = R120 * (1 - x);
	const double top = hi > 0 ? par(hi, R213) : 0;
	gain = lo + top > 0 ? lo / (lo + top) : 0;
	load = lo + top;
}

void outputWiper(double knob, double rail, double &v, double &r)
{
	const double x = std::clamp(knob, 0.0, 1.0);
	v = rail * (2 * x - 1);
	r = R123 * x * (1 - x);
}

// The EC+ node's resistance to ground through every path; gOther: the conductance to the other
// channel's node or VCA pin. Static: the gate idle, so R30 carries nothing.
double ecNodeR(double outR, double gOther) { return 1 / (1 / R79 + 1 / R80 + 1 / (R81 + outR) + 1 / R30 + gOther); }
double ecNodeRStatic(double outR, double gOther) { return 1 / (1 / R79 + 1 / R80 + 1 / (R81 + outR) + gOther); }

// The 2252's input current for 0 V out: sqrt(IBIAS IT) / 2.9 (data sheet, typical).
double iin0(double rail)
{
	const double ibias = std::max(rail - k2252Pin2, 0.0) / R3;
	const double it = std::max(rail + k2252Pin6, 0.0) / R10;
	return std::max(std::sqrt(ibias * it) / 2.9, 1e-12);
}
double dbu2252Zero() { return 20 * std::log10(iin0(kRail) * R8 / kDbuRef); }

// The R84/R88 node (R124's top) seen from R88, with the comparator's output away: its Thevenin source.
void gateHNode(double rail, double &v, double &r)
{
	const double vl = rail * R86 / (R85 + R86), rl = par(R85, R86);
	const double g = 1 / R84 + 1 / (R124 + rl);
	v = (-rail / R84 + vl / (R124 + rl)) / g;
	r = 1 / g;
}

// U9 pin 1 high (open collector off): R92 from V+ against R88 into the H node; D9 off, C45 charged.
// (The sheet's "+10V = OPEN" is nominal: the divider gives 11.0 V at 15 V rails.)
void gateCompHigh(double rail, double &v, double &r)
{
	double vh, rh;
	gateHNode(rail, vh, rh);
	const double g = 1 / R92 + 1 / (R88 + rh);
	v = (rail / R92 + vh / (R88 + rh)) / g;
	r = 1 / g;
}

// The gate comparator's threshold (U9 pin 7) for an output state: R124's ends and its wiper.
double gateThresholdV(double taper, bool outHigh, double rail)
{
	const double vl = rail * R86 / (R85 + R86), rl = par(R85, R86);
	double vo = kCompLow * rail / kRail, ro;
	if (outHigh)
		gateCompHigh(rail, vo, ro);
	const double h = (-rail / R84 + vo / R88 + vl / (R124 + rl)) / (1 / R84 + 1 / R88 + 1 / (R124 + rl));
	const double ip = (vl - h) / (R124 + rl);
	const double left = vl - ip * rl;
	return left + (h - left) * taper;
}

// The ladders' taps from the chain's ground end: node = the top of the chain, fed by rTop from V- with
// rGnd to ground.
template <size_t N> void ladder(const double (&chain)[N], double rTop, double rGnd, double rail, double *taps);
void grTaps(double rail, double taps[12]) { ladder(kGrChain, R135, R133, rail, taps); }
void ioTaps(double rail, double taps[12]) { ladder(kIoChain, R164, R163, rail, taps); }

template <size_t N> void ladder(const double (&chain)[N], double rTop, double rGnd, double rail, double *taps)
{
	double total = 0;
	for (double r : chain)
		total += r;
	const double load = par(rGnd, total);
	const double node = -rail * load / (rTop + load);
	double cum = 0;
	for (size_t i = 0; i < N; ++i) {
		cum += chain[i];
		taps[i] = node * cum / total;
	}
}

} // namespace stages

using namespace stages;

double dbuToPeakVolts(double dbu) { return dbuToRms(dbu) * kSqrt2; }

double thresholdDbu(double knob)
{
	// The onset: U2 pin 7 at -0.4 V, where D8 starts to conduct into about 1k.
	double v, r;
	thresholdWiper(knob, kRail, v, r);
	const double v2252 = (0.4 - R16 * v / (R18 + r)) / (R16 / R17);
	return dbu2252Zero() + v2252 / k2252VPerDb;
}

double ratioValue(double knob)
{
	// The slope of gain reduction against level with D8 fully on, OUTPUT centred.
	double gain, load, gv, gr;
	ratioNetwork(knob, gain, load);
	outputWiper(0.5, kRail, gv, gr);
	const double perDbAtG = kVcaVPerDb * R80 / ecNodeRStatic(gr, 1 / R205);
	const double k = R16 / R17 * k2252VPerDb * gain * (1 + R20 / R21) / perDbAtG;
	return k >= 0.999 ? HUGE_VAL : 1 / (1 - k);
}

double attackTau(double knob) { return (R19 + R121 * audioTaper(knob)) * C39; }
double releaseTau(double knob) { return (R78 + R122 * audioTaper(knob)) * C40; }

// The EC+ node with no compression: the U8 followers are off, so their node G sits at the EC+ node's
// voltage through R80, which then carries nothing.
double stages::ecNodeFree(double outV, double outR, double gOther)
{
	return outV / (R81 + outR) / (1 / R79 + 1 / (R81 + outR) + gOther);
}

double outputDb(double knob)
{
	double v, r;
	outputWiper(knob, kRail, v, r);
	return ecNodeFree(v, r, 1 / R205) / kVcaVPerDb;
}

double gateThresholdDbu(double knob)
{
	const double thr = gateThresholdV(audioTaper(knob), false, kRail);
	if (thr >= 0)
		return -HUGE_VAL;
	return 20 * std::log10(-thr / kGateGain / kSqrt2 / kDbuRef);
}

double gateRateTau(double knob) { return (R125 * audioTaper(knob) + par(R95, R87)) * C20; }

double staticGainDb(const ChannelControls &c, double inputDbu)
{
	const double vcaDb = 20 * std::log10(R22 / R23);
	if (c.bypass)
		return vcaDb;
	// The -10 gain ahead of the detector is undone by the output pad.
	const double level = inputDbu + (c.minus10 ? 20 * std::log10(1 + R15 / R13) : 0);
	double v, r, ratioGain, load, gv, gr;
	thresholdWiper(c.threshold, kRail, v, r);
	ratioNetwork(c.ratio, ratioGain, load);
	outputWiper(c.output, kRail, gv, gr);
	const double swing = kRail - kOpAmpHeadroom;
	const double v2252 = k2252VPerDb * (level - dbu2252Zero());
	const double v7 = softClip(-R16 / R17 * v2252 - R16 * v / (R18 + r), swing);
	const double v1 = softClip(nodeA(v7, std::max(load, 1.0), c.softKnee) * ratioGain * (1 + R20 / R21), swing);
	// Settled, the U8 followers pull node G down to v1 when it is below the EC+ node (R80 then sums it
	// with the OUTPUT wiper); otherwise they are off and G follows the node (ecNodeFree).
	const double free = ecNodeFree(gv, gr, 1 / R205);
	const double vP = v1 < free ? (v1 / R80 + gv / (R81 + gr)) * ecNodeRStatic(gr, 1 / R205) : free;
	return vcaDb + vP / kVcaVPerDb;
}

Unit::Unit() : m_vfs(dbuToPeakVolts(kFullScaleDbu))
{
	m_unreg = kUnregOn;
	for (int i = 0; i < 2; i++) {
		Vca2150 &vca = m_ch[i].vca;
		vca.seed(uint64_t(i + 1));
		double gv, gr;
		outputWiper(0.5, kRail, gv, gr);
		vca.setPorts(ecNodeR(gr, 1 / R205 + (i == 1 ? 1 / kEco613 : 0)), R28, R209);
		// The factory trim (4.10): R24 for the least THD, 1 kHz at +4 dBu, no compression.
		vca.trim(dbuToPeakVolts(4) / R23, 0);
	}
	prepare(48000, 2);
}

void Unit::setSeed(uint64_t seed)
{
	m_seed = seed;
	for (int i = 0; i < 2; i++)
		m_ch[i].vca.seed(seed * 2 + uint64_t(i));
}

double Unit::opAmp(double v) const { return softClip(v, m_swing); }

void Unit::prepare(double hostRate, int oversample)
{
	m_hostRate = hostRate;
	for (int c = 0; c < 2; ++c) {
		m_os[size_t(c)].prepare(hostRate, oversample, 20000);
		m_osSc[size_t(c)].prepare(hostRate, oversample, 20000);
	}
	m_factor = m_os[0].factor();
	m_unregCharge = 1 - decay(hostRate, kUnregTau);
	m_unregDrop = kUnregDropPerS / hostRate;
	if (m_powerOn) {
		m_unreg = kUnregOn;
		m_rail = m_railCoefs = kRail;
	}
	resetStates();
	if (m_powerOn)
		runSilence(4.0);
	setModelRate(hostRate * m_factor);
	m_lamps = {};
	m_grHist = {};
	m_ioHist = {};
	m_openSum = {};
	m_closeSum = {};
	m_meterCount = 0;
	m_settled = false;
}

void Unit::setModelRate(double fs)
{
	m_fs = fs;
	m_hpDet = decay(fs, R8 * C11);
	m_hpVca = decay(fs, R23 * C16);
	m_hpGate = decay(fs, R39 * C24);
	for (auto &ch : m_ch) {
		ch.rms.setSampleRate(fs);
		ch.vca.setSampleRate(fs);
	}
	updateCoefs();
}

void Unit::setControls(const Controls &c)
{
	if (c == m_ctl)
		return;
	// A plug going in: its return's oversampler starts from rest, not from the last plug's signal.
	for (int i = 0; i < 2; i++)
		if (c.ch[i].sideChain && !m_ctl.ch[i].sideChain)
			m_osSc[size_t(i)].reset();
	m_ctl = c;
	updateCoefs();
}

void Unit::updateCoefs()
{
	const double T = 1 / m_fs, rail = m_railCoefs;
	m_swing = std::max(rail - kOpAmpHeadroom, 0.0);
	m_biasV = rail * R215 / (R215 + R214);
	m_iin0 = iin0(rail);
	// U8 pin 2's node: the pull-up to the bias and R77 to N.
	const double ra = R76 + R75 + par(R215, R214);
	m_kF = 1 - std::exp(-T * (1 / ra + 1 / R77) / C71);
	m_kN = 1 - decay(m_fs, R77 * C37);
	m_kG = 1 - decay(m_fs, R80 * C38);
	m_kQ = 1 - decay(m_fs, (R90 + R91) * C44);
	m_kQLink = 1 - decay(m_fs, (R90 + R91) / 2 * C44);
	// C45 charging: U9 pin 1's source (R92 against R88) through R93 and D9, against R89 to V-. D9's
	// drop is taken at the current that holds C45 charged (R89's), where the charge spends its time.
	double rHigh;
	gateCompHigh(rail, m_compHigh, rHigh);
	const double rs = R93 + rHigh;
	double vd = 0.45;
	for (int i = 0; i < 4; ++i) {
		const double g = 1 / rs + 1 / R89;
		m_kChargeTarget = ((m_compHigh - vd) / rs - rail / R89) / g;
		vd = kDiodeA * std::log(std::max((m_kChargeTarget + rail) / R89, 1e-9) / kDiodeIs + 1);
	}
	m_kKcharge = 1 - decay(m_fs, C45 / (1 / rs + 1 / R89));
	m_kKdis = 1 - decay(m_fs, R89 * C45);
	// D10 holds C45 at its drop for R89's current.
	m_d10 = -0.4;
	for (int i = 0; i < 3; ++i)
		m_d10 = -kDiodeA * std::log(std::max(rail + m_d10, 1.0) / R89 / kDiodeIs + 1);
	m_kSmooth = 1 - decay(m_fs, 2e-3);
	m_kIo = 1 - decay(m_fs, (R168 + R167) * C66);
	m_sinkE = kLm339Sink * T / C40;
	m_sinkF = kLm339Sink * T / C71;
	m_sinkN = kLm339Sink * T / C37;
	m_sinkG = kLm339Sink * T / C38;
	m_sinkIo = kLm339Sink * T / C66;
	m_dtL = T / C19;
	grTaps(rail, m_grTap);
	ioTaps(rail, m_ioTap);

	const bool link = m_ctl.link;
	for (int i = 0; i < 2; i++) {
		const ChannelControls &cc = m_ctl.ch[i];
		Coefs &k = m_ch[i].c;
		double v, r;
		thresholdWiper(cc.threshold, rail, v, r);
		k.thrCurrent = -R16 * v / (R18 + r);
		ratioNetwork(cc.ratio, k.ratioGain, k.loadR);
		k.loadR = std::max(k.loadR, 1.0);
		k.nodeA = nodeAOf(k.loadR, cc.softKnee);
		k.kAtt = 1 - decay(m_fs, attackTau(cc.attack));
		k.kRel = decay(m_fs, releaseTau(cc.release));
		const double rRel = R78 + R122 * audioTaper(cc.release);
		k.rmsTarget = rRel / (rRel + R82);
		k.kRelRms = decay(m_fs, par(rRel, R82) * C40);
		outputWiper(cc.output, rail, k.gainV, k.gainR);
		// What else hangs on the node: DUAL, R205 to the other channel's node, and on the slave's
		// node its VCA's ECO 6.13 1k; LINK, the slave VCA (with its 1k) sits on the master's node.
		const double gOther = link ? (i == 0 ? 1 / kEco613 : 0) : 1 / R205 + (i == 1 ? 1 / kEco613 : 0);
		k.rP = ecNodeR(k.gainR, gOther);
		k.rPStatic = ecNodeRStatic(k.gainR, gOther);
		k.nodeOther = link ? 0 : 1 / R205;
		const double taper = audioTaper(cc.gateThreshold);
		k.gateThrHigh = gateThresholdV(taper, true, rail);
		k.gateThrLow = gateThresholdV(taper, false, rail);
		k.rateR = R125 * audioTaper(cc.gateRate) + par(R95, R87);
		const double vRate = -rail * R87 / (R95 + R87);
		k.kRateClose = 1 - decay(m_fs, k.rateR * C20);
		k.kRateOpen = 1 - decay(m_fs, par(R33, k.rateR) * C20);
		k.rateOpenTarget = vRate * R33 / (R33 + k.rateR);
		k.rateCloseTarget = vRate;
		// Linked, the slave's pin 6 joins the master's, whose S4 picks CT.
		const bool peak = link ? m_ctl.ch[0].peak : cc.peak;
		m_ch[i].rms.setTiming(peak ? C42 : C43, std::max(rail + k2252Pin6, 0.1) / R10);
		m_ch[i].rms.setMaxChargeCurrent(k2252MaxCharge);
	}
	for (int i = 0; i < 2; i++)
		m_ch[i].vca.setPorts(link ? m_ch[0].c.rP : m_ch[i].c.rP, R28, R209);
}

void Unit::resetStates()
{
	// Every capacitor at its rest: what the circuit holds after the rails have been down a while.
	for (auto &ch : m_ch) {
		ch.rms.reset();
		ch.hpDetX = ch.hpDetY = ch.hpVcaX = ch.hpVcaY = ch.hpGateX = ch.hpGateY = 0;
		ch.c39 = ch.e = ch.f = ch.n = ch.g = 0;
		ch.vL = ch.vP = ch.vM = 0;
		ch.q = ch.k = ch.c20 = 0;
		ch.compHigh = true;
		ch.gateOpen = true;
		ch.u4 = ch.isq = ch.ioY = 0;
		ch.grDb = ch.vcaDb = 0;
		ch.gainV = ch.c.gainV;
	}
	for (auto &os : m_os)
		os.reset();
	for (auto &os : m_osSc)
		os.reset();
}

void Unit::runSilence(double seconds)
{
	const double fs = m_fs;
	setModelRate(kSettleRate);
	for (auto &ch : m_ch)
		ch.gainV = ch.c.gainV;
	const double x[2] = {0, 0};
	double y[2];
	const int n = int(seconds * kSettleRate);
	for (int i = 0; i < n; ++i)
		sample(x, nullptr, y);
	setModelRate(fs);
}

double Unit::detectorDbu(int ch) const
{
	return 10 * std::log10(m_ch[ch & 1].rms.meanSquare()) + 20 * std::log10(R8 / kDbuRef);
}

// The detector's output to the U8 (8,9,14) follower's output g.
void Unit::compressor(Channel &ch, const ChannelControls &cc)
{
	const Coefs &k = ch.c;
	const double v2252 = k2252VPerDb * 10 * std::log10(ch.rms.meanSquare() / (m_iin0 * m_iin0));
	const double v7 = opAmp(-R16 / R17 * v2252 + k.thrCurrent);
	const double vA = nodeA(v7, k.nodeA);
	const double v1 = opAmp(vA * k.ratioGain * (1 + R20 / R21));
	envelope(ch, cc, v1);
}

// U2 pin 1 (v1) on through the attack and release capacitors and the LM339 followers to node G.
void Unit::envelope(Channel &ch, const ChannelControls &cc, double v1)
{
	const Coefs &k = ch.c;
	// The attack RC, then U8 (1,6,7): sinks C40 down to C39; R78 + R122 let it go (to ground; in RMS,
	// S4 leaves R82 from U2 pin 1 on the node too).
	ch.c39 += (v1 - ch.c39) * k.kAtt;
	const double eRel = cc.peak ? ch.e * k.kRel : v1 * k.rmsTarget + (ch.e - v1 * k.rmsTarget) * k.kRelRms;
	ch.e = std::min(eRel, std::max(ch.c39, eRel - m_sinkE));

	// U8 (2,4,5): follows S4's pick, pulled up through R76 + R75 to the bias.
	const double v5 = cc.peak ? ch.e : v1;
	const double rb = par(R215, R214);
	const double ra = R76 + R75 + rb;
	const double fInf = (m_biasV / ra + ch.n / R77) / (1 / ra + 1 / R77);
	const double fRel = ch.f + (fInf - ch.f) * m_kF;
	ch.f = std::min(fRel, std::max(v5, fRel - m_sinkF));

	// U8 (10,11,13): pulls N down to the R76/R75 tap; R77 brings it back to f.
	const double tap = (ch.f * (R75 + rb) + m_biasV * R76) / ra;
	const double nRel = ch.n + (ch.f - ch.n) * m_kN;
	ch.n = std::min(nRel, std::max(tap, nRel - m_sinkN));

	// U8 (8,9,14): follows N; let go through R80 toward the EC+ node.
	const double gRel = ch.g + (ch.vM - ch.g) * m_kG;
	ch.g = std::min(gRel, std::max(ch.n, gRel - m_sinkG));
}

// The gate's rectifier (C44), then its comparator, hold and rate (gateTail).
void Unit::gate(Channel &ch, double qTarget, double qFloor, double kq)
{
	// U9 (8,9,14) and (10,11,13) wired: q <= -|u4|; R90 + R91 bring it back up to u4.
	ch.q += (qTarget - ch.q) * kq;
	ch.q = std::min(ch.q, qFloor);
	gateTail(ch);
}

void Unit::gateTail(Channel &ch)
{
	const Coefs &k = ch.c;
	const double rail = m_railCoefs;
	// U9 (1,6,7), hysteresis through R88; high (about +11 V) = open.
	ch.compHigh = (ch.compHigh ? k.gateThrHigh : k.gateThrLow) > ch.q;
	// R93/D9 charge C45 against R89; R89 discharges it toward V-; D10 holds it a diode drop under ground.
	if (ch.compHigh)
		ch.k += (m_kChargeTarget - ch.k) * m_kKcharge;
	else
		ch.k = std::max(m_d10, ch.k + (-rail - ch.k) * m_kKdis);
	ch.gateOpen = ch.k > 0;
	// Q1 on (open) holds C20 near 0 V through R33; off, R125 pulls it down.
	if (ch.gateOpen)
		ch.c20 += (k.rateOpenTarget - ch.c20) * k.kRateOpen;
	else
		ch.c20 += (k.rateCloseTarget - ch.c20) * k.kRateClose;
}

// The gate's mix (D5, R32, C19, R30) and the EC+ node. extra: the current from the other channel's
// node through R205.
void Unit::controlNode(Channel &ch, bool bypass, double extra)
{
	const Coefs &k = ch.c;
	ch.gainV += (k.gainV - ch.gainV) * m_kSmooth;
	const double vg = opAmp(ch.c20);
	static const double logIsR32 = std::log(kDiodeIs * R32 / kDiodeA);
	const double iD5 = diodeR(ch.vL - vg, R32, logIsR32);
	const double sum = ch.g / R80 + ch.gainV / (R81 + k.gainR) + ch.vL / R30;
	if (bypass) {
		// S10 grounds EC+; R80, R81 and R30 meet at a node of their own.
		ch.vP = 0;
		ch.vM = sum / (1 / R80 + 1 / (R81 + k.gainR) + 1 / R30);
	} else {
		ch.vP = ch.vM = (sum + extra) * k.rP;
	}
	ch.vL += m_dtL * (-iD5 - (ch.vL - ch.vM) / R30);
}

void Unit::sample(const double x[2], const double *sc, double y[2])
{
	constexpr double outPad = R42 / (R41 + R42);
	constexpr double inGainM10 = 1 + R15 / R13;
	const bool link = m_ctl.link;
	double xin[2];

	for (int c = 0; c < 2; c++) {
		Channel &ch = m_ch[c];
		// U2 (8,9,10), the input buffer; its output is the side-chain send.
		xin[c] = opAmp(x[c] * (m_ctl.ch[c].minus10 ? inGainM10 : 1));
		const double s = sc && m_ctl.ch[c].sideChain ? sc[c] : xin[c];
		const double d = s - ch.hpDetX + m_hpDet * ch.hpDetY;
		ch.hpDetX = s;
		ch.hpDetY = d;
		ch.isq = ch.rms.square(d / R8);
		const double gte = s - ch.hpGateX + m_hpGate * ch.hpGateY;
		ch.hpGateX = s;
		ch.hpGateY = gte;
		ch.u4 = opAmp(-kGateGain * gte);
	}

	// The detectors. Linked, T1 joins the 2252s' cap pins and S6 the gate rectifiers' outputs.
	if (link) {
		m_ch[0].rms.step(m_ch[0].isq + m_ch[1].isq, 2);
		m_ch[1].rms.setMeanSquare(m_ch[0].rms.meanSquare());
	} else {
		for (auto &ch : m_ch)
			ch.rms.step(ch.isq);
	}
	for (int c = 0; c < 2; c++)
		compressor(m_ch[c], m_ctl.ch[c]);
	if (link) {
		const double floor = -std::max(std::abs(m_ch[0].u4), std::abs(m_ch[1].u4));
		gate(m_ch[0], 0.5 * (m_ch[0].u4 + m_ch[1].u4), floor, m_kQLink);
		m_ch[1].q = m_ch[0].q;
		gateTail(m_ch[1]);
	} else {
		for (auto &ch : m_ch)
			gate(ch, ch.u4, -std::abs(ch.u4), m_kQ);
	}

	// The EC+ nodes. Linked, the slave VCA sits on the master's node.
	const double vpA = m_ch[0].vP;
	controlNode(m_ch[0], m_ctl.ch[0].bypass, m_ch[0].c.nodeOther * m_ch[1].vP);
	if (link)
		m_ch[1].vP = m_ch[0].vP;
	else
		controlNode(m_ch[1], m_ctl.ch[1].bypass, m_ch[1].c.nodeOther * vpA);

	// The base currents of the VCAs on each EC+ node (the last sample's). Bypass ties EC+ straight to
	// ground, so the node has no resistance there.
	double nodeI[2] = {m_ch[0].vca.nodeCurrent(), m_ch[1].vca.nodeCurrent()};
	if (link)
		nodeI[0] = nodeI[1] = nodeI[0] + nodeI[1];

	for (int c = 0; c < 2; c++) {
		Channel &ch = m_ch[c];
		const Channel &src = m_ch[link ? 0 : c];
		const bool bypass = m_ctl.ch[link ? 0 : c].bypass;
		const double v = xin[c] - ch.hpVcaX + m_hpVca * ch.hpVcaY;
		ch.hpVcaX = xin[c];
		ch.hpVcaY = v;
		const double nodeErr = bypass ? 0 : src.c.rP * nodeI[c];
		// U2 (12,13,14), the VCA's current-to-voltage stage.
		const double out = opAmp(ch.vca.process(v / R23, src.vP, nodeErr) * R22);
		// The I/O display's rectifier: S9 picks U2 pin 8 or the output; U18's two LM339 sections sink
		// C66 to -|x| (one follows x, the other, through R168/R167, -x); R168 + R167 bring it back to x.
		const double xm = m_ctl.ch[c].monitorOutput ? out : xin[c];
		const double t = -std::abs(xm);
		const double rel = ch.ioY + (xm - ch.ioY) * m_kIo;
		ch.ioY = rel > t ? std::max(t, rel - m_sinkIo) : rel;
		y[c] = m_ctl.ch[c].minus10 ? out * outPad : out;
	}
}

void Unit::stepRail()
{
	if (m_powerOn)
		m_unreg += (kUnregOn - m_unreg) * m_unregCharge;
	else
		m_unreg = std::max(m_unreg - m_unregDrop, 0.0);
	m_rail = std::clamp(m_unreg - kDropout, 0.0, kRail);
	if (m_rail != m_railCoefs && (std::abs(m_rail - m_railCoefs) > 0.05 || m_rail == kRail || m_rail == 0)) {
		m_railCoefs = m_rail;
		updateCoefs();
	}
}

void Unit::meterHostSample()
{
	const bool link = m_ctl.link;
	const double rail = m_railCoefs;
	for (int c = 0; c < 2; ++c) {
		const Channel &ch = m_ch[c];
		const Channel &src = m_ch[link ? 0 : c];
		// GAIN REDUCTION: the comparators read N (the master's, linked; S10 grounds it in bypass).
		const double n = m_ctl.ch[link ? 0 : c].bypass ? 0 : src.n;
		int k = 0;
		while (k < 12 && n < m_grTap[k])
			++k;
		++m_grHist[size_t(c)][size_t(k)];
		k = 0;
		while (k < 12 && ch.ioY < m_ioTap[k])
			++k;
		++m_ioHist[size_t(c)][size_t(k)];
		// GATE: U4 pin 7 through R165 to OPEN and D21 to V-, through R166 to CLOSE and ground; full
		// glow at about 4 mA. [EST] Linked, T3 gives the slave's LEDs the master's gate.
		const double pin7 = opAmp(src.c20);
		const double iOpen = (pin7 + rail - kZener - kLedV) / R165;
		const double iClose = (-kLedV - pin7) / R166;
		m_openSum[size_t(c)] += std::clamp(iOpen / 4e-3, 0.0, 1.0);
		m_closeSum[size_t(c)] += std::clamp(iClose / 4e-3, 0.0, 1.0);
	}
	++m_meterCount;
}

void Unit::meterBlockEnd()
{
	if (m_meterCount == 0)
		return;
	// The ladders' LED strings run from a current source off the rails. [EST]
	const float bright = float(std::clamp((m_railCoefs - 3) / 9, 0.0, 1.0));
	const float inv = 1.0f / float(m_meterCount);
	for (size_t c = 0; c < 2; ++c) {
		int above = m_meterCount;
		for (size_t j = 0; j < 12; ++j) {
			above -= m_grHist[c][j];
			m_lamps[c].gr[j] = float(above) * inv * bright;
		}
		above = m_meterCount;
		for (size_t j = 0; j < 12; ++j) {
			above -= m_ioHist[c][j];
			m_lamps[c].io[j] = float(above) * inv * bright;
		}
		m_lamps[c].open = float(m_openSum[c]) * inv;
		m_lamps[c].close = float(m_closeSum[c]) * inv;
		m_grHist[c] = {};
		m_ioHist[c] = {};
		m_openSum[c] = m_closeSum[c] = 0;
	}
	m_meterCount = 0;
}

// The host's NaN or infinity as silence, before it reaches the oversamplers' state.
static double finite(float x) { return std::isfinite(x) ? double(x) : 0.0; }

void Unit::process(const float *inL, const float *inR, float *outL, float *outR, int n, const float *scL,
                   const float *scR)
{
	const int f = m_factor;
	const bool plugA = m_ctl.ch[0].sideChain, plugB = m_ctl.ch[1].sideChain, sc = plugA || plugB;
	double xu[2][8] = {}, su[2][8] = {}, yu[2][8];
	for (int i = 0; i < n; ++i) {
		stepRail();
		if (dark()) {
			outL[i] = 0;
			if (outR)
				outR[i] = 0;
			continue;
		}
		m_os[0].up(finite(inL[i]) * m_vfs, xu[0]);
		if (inR)
			m_os[1].up(finite(inR[i]) * m_vfs, xu[1]);
		if (plugA)
			m_osSc[0].up(scL ? finite(scL[i]) * m_vfs : 0.0, su[0]);
		if (plugB)
			m_osSc[1].up(scR ? finite(scR[i]) * m_vfs : 0.0, su[1]);
		for (int k = 0; k < f; ++k) {
			const double x[2] = {xu[0][k], xu[1][k]};
			const double s[2] = {su[0][k], su[1][k]};
			double y[2];
			sample(x, sc ? s : nullptr, y);
			yu[0][k] = y[0];
			yu[1][k] = y[1];
		}
		outL[i] = float(m_os[0].down(yu[0]) / m_vfs);
		const float r = float(m_os[1].down(yu[1]) / m_vfs);
		if (outR)
			outR[i] = r;
		meterHostSample();
	}
	if (dark())
		m_lamps = {};
	meterBlockEnd();

	for (int c = 0; c < 2; ++c) {
		const Channel &src = m_ch[m_ctl.link ? 0 : c];
		m_ch[c].grDb = m_ctl.ch[m_ctl.link ? 0 : c].bypass ? 0 : std::max(0.0, -src.n * src.c.rPStatic / R80 / kVcaVPerDb);
		m_ch[c].vcaDb = m_ch[m_ctl.link ? 0 : c].vP / kVcaVPerDb;
	}

	// Settled: the slow parts moved under 10 uV over the block, the rails steady.
	std::array<double, 24> st;
	size_t j = 0;
	for (const auto &ch : m_ch)
		for (double v : {ch.c39, ch.e, ch.f, ch.n, ch.g, ch.vP, ch.vL, ch.c20, ch.k, ch.q, ch.ioY, ch.gainV})
			st[j++] = v;
	double moved = 0;
	for (size_t i = 0; i < st.size(); ++i)
		moved = std::max(moved, std::abs(st[i] - m_lastState[i]));
	m_lastState = st;
	const bool railsSteady = (m_powerOn && m_rail == kRail) || dark();
	m_settled = moved < 1e-5 && railsSteady;
}

void Unit::beginSleep()
{
	// The output while asleep: the VCA's offset at the settled gain, and its hiss.
	constexpr double outPad = R42 / (R41 + R42);
	const bool link = m_ctl.link;
	for (int c = 0; c < 2; ++c) {
		Channel &ch = m_ch[c];
		const Channel &src = m_ch[link ? 0 : c];
		const bool bypass = m_ctl.ch[link ? 0 : c].bypass;
		const double nodeI = link ? m_ch[0].vca.nodeCurrent() + m_ch[1].vca.nodeCurrent() : ch.vca.nodeCurrent();
		const double nodeErr = bypass ? 0 : src.c.rP * nodeI;
		const double pad = m_ctl.ch[c].minus10 ? outPad : 1;
		ch.dcOut = dark() ? 0 : opAmp(ch.vca.quiet(0, src.vP, nodeErr) * R22) * pad;
		ch.idleGain = dark() ? 0 : R22 * pad;
	}
}

void Unit::idle(float *outL, float *outR, int n)
{
	const double scale = std::sqrt(m_hostRate / 2);
	const bool link = m_ctl.link;
	for (int c = 0; c < 2; ++c) {
		float *out = c == 0 ? outL : outR;
		Channel &ch = m_ch[c];
		const double g0 = Vca2150::gainOf(m_ch[link ? 0 : c].vP);
		for (int i = 0; i < n; ++i) {
			const double v = ch.dcOut + ch.idleGain * ch.vca.noiseAt(g0, scale);
			if (out)
				out[i] = float(v / m_vfs);
		}
	}
}

void Unit::endSleep(int64_t hostSamplesAsleep)
{
	// The detectors' caps go on discharging while asleep.
	const double t = double(hostSamplesAsleep) / m_hostRate;
	const int nCh = m_ctl.link ? 1 : 2;
	for (int c = 0; c < nCh; ++c) {
		Rms2252 &r = m_ch[c].rms;
		const double floor = Rms2252::kFloor;
		r.setMeanSquare(floor + (r.meanSquare() - floor) * std::exp(-t * (m_ctl.link ? 2 : 1) / r.tau()));
	}
	if (m_ctl.link)
		m_ch[1].rms.setMeanSquare(m_ch[0].rms.meanSquare());
}

void Unit::powerOn()
{
	if (dark())
		resetStates();
	m_powerOn = true;
}

void Unit::powerOff() { m_powerOn = false; }

void Unit::setCold()
{
	m_powerOn = false;
	m_unreg = 0;
	m_rail = m_railCoefs = 0;
	updateCoefs();
	resetStates();
	m_lamps = {};
}

} // namespace a3630
