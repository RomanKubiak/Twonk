// The Alesis 3630, both channels, modelled stage by stage from the service manual's schematic
// (docs/circuit.md, docs/model.md). No JUCE.
//
// Per channel: input buffer -> side-chain send/return -> 2252 rms detector -> U2 threshold summer -> D8
// (R83 across it for soft knee) -> RATIO pot -> U2 gain stage -> [PEAK: attack RC + U8 release hold] ->
// U8 two-stage follower (R77/C37) -> U8 follower -> R80 into the VCA's EC+ node, where it sums with the
// OUTPUT pot (R81) and the gate (R30) across R79 = 33 ohm. The LM339 sections are open-collector
// followers: they pull down hard and let go through resistors, which is where the attack and release
// shapes come from. The 2150A (vca2150.h) sees that node's resistance at its control pins.
//
// It runs at a multiple of the host's rate (prepare's oversample), through half-band filters.
#pragma once

#include "a3630/core/oversampler.h"
#include "a3630/core/rms2252.h"
#include "a3630/core/stages.h"
#include "a3630/core/vca2150.h"

#include <array>
#include <cstdint>
#include <functional>

namespace a3630 {

struct ChannelControls {
	// Knob positions, 0 = fully counter-clockwise, 1 = fully clockwise.
	double threshold = 1.0;     // -40 .. +20 dBu
	double ratio = 0.5;         // 1:1 .. inf:1
	double attack = 0.5;        // 0.1 .. 200 ms (PEAK)
	double release = 0.5;       // 50 ms .. 3 s (PEAK)
	double output = 0.5;        // -20 .. +20 dB
	double gateThreshold = 0.0; // OFF .. -10 dB
	double gateRate = 0.5;      // 20 ms .. 2 s
	bool peak = false;          // PEAK/RMS: false = RMS
	bool softKnee = true;       // HARD KNEE/SOFT KNEE: out = SOFT KNEE
	bool bypass = false;        // BYPASS/COMP: true = BYPASS
	bool monitorOutput = true;  // INPUT/OUTPUT: what the I/O display shows; out = OUTPUT
	bool minus10 = false;       // the rear's -10dBV/+4dBu IN/OUT LEVEL switch: true = -10 dBV
	bool sideChain = false;     // a plug in the rear's SIDE CHAIN jack: the detector and gate hear its
	                            // tip (the return) instead of the input buffer

	// Exactly the same settings (a change of any size is a change).
	bool operator==(const ChannelControls &o) const
	{
		const std::equal_to<double> same;
		return same(threshold, o.threshold) && same(ratio, o.ratio) && same(attack, o.attack) && same(release, o.release) &&
		       same(output, o.output) && same(gateThreshold, o.gateThreshold) && same(gateRate, o.gateRate) && peak == o.peak &&
		       softKnee == o.softKnee && bypass == o.bypass && monitorOutput == o.monitorOutput && minus10 == o.minus10 &&
		       sideChain == o.sideChain;
	}
	bool operator!=(const ChannelControls &o) const { return !(*this == o); }
};

struct Controls {
	ChannelControls ch[2];
	bool link = false; // STEREO LINK (CHA MASTER) / DUAL MONO

	bool operator==(const Controls &o) const { return ch[0] == o.ch[0] && ch[1] == o.ch[1] && link == o.link; }
	bool operator!=(const Controls &o) const { return !(*this == o); }
};

// The level a host sample of 1.0 stands for: a sine peaking at full scale is +22 dBu, so -18 dBFS is
// +4 dBu (0 VU, EBU R68).
constexpr double kFullScaleDbu = 22.0;
double dbuToPeakVolts(double dbu);

// What a channel's lamps show, over the last block: each LED's share of the time it was lit (0-1).
struct Lamps {
	std::array<float, 12> gr{};   // GAIN REDUCTION, -1 dB first
	std::array<float, 12> io{};   // INPUT/OUTPUT, -30 dB first
	float open = 0, close = 0;    // GATE
};

// Physical values of the knob positions, from the circuit (for tests and service checks).
double thresholdDbu(double knob);     // the hard knee's onset, a sine's rms level
double ratioValue(double knob);       // above the knee; inf near fully clockwise
double attackTau(double knob);        // s, R19 + R121 with C39
double releaseTau(double knob);       // s, R78 + R122 with C40
double outputDb(double knob);         // the OUTPUT pot's gain at 0 V of compression
double gateThresholdDbu(double knob); // the opening level, a sine's rms level; -inf = never closes
double gateRateTau(double knob);      // s
// The steady-state gain (dB) from the input jack to the output jack for a sine of inputDbu, the gate
// open: the static curve.
double staticGainDb(const ChannelControls &c, double inputDbu);

class Unit {
public:
	Unit();

	// hostRate: the host's rate; oversample: 1, 2, 4 or 8. Comes up warm and settled with the controls
	// set so far.
	void prepare(double hostRate, int oversample = 2);
	double hostRate() const { return m_hostRate; }
	int oversample() const { return m_os[0].factor(); }
	// The oversampler's delay, in host samples (the processor reports it as latency).
	double latency() const { return m_os[0].roundTripDelay(); }

	void setControls(const Controls &c);
	const Controls &controls() const { return m_ctl; }
	void setSeed(uint64_t seed);

	// Process n host samples. inR/outR null: channel A alone (a mono host). scL/scR: what comes back
	// on each SIDE CHAIN jack's tip where a plug is in (ChannelControls::sideChain); null: nothing
	// (a plug with nothing on its other end). Without a plug the jack is normalled to the input
	// buffer and these are not read.
	void process(const float *inL, const float *inR, float *outL, float *outR, int n,
	             const float *scL = nullptr, const float *scR = nullptr);

	// Asleep: the circuit holds still; its output is the hiss and DC offset it had settled to.
	// outR null: channel A alone.
	void idle(float *outL, float *outR, int n);
	// The slow parts stopped moving over the last block (the processor sleeps when this holds and the
	// input has been silent long enough).
	bool settled() const { return m_settled; }
	// Before sleeping and on waking: the detectors' mean squares go on decaying while asleep.
	void beginSleep();
	void endSleep(int64_t hostSamplesAsleep);

	// POWER: on comes up through the doublers and regulators; off keeps going on the reservoir caps
	// for a while, then the rails fall.
	void powerOn();
	void powerOff();
	bool powerSwitch() const { return m_powerOn; }
	// The rails as they stand (V; 15 when up).
	double rail() const { return m_rail; }
	// No rails at all: the output is silent and nothing moves.
	bool dark() const { return !m_powerOn && m_rail <= 0; }
	// Off and cold: as after a long time unplugged.
	void setCold();

	const Lamps &lamps(int ch) const { return m_lamps[ch & 1]; }
	double gainReductionDb(int ch) const { return m_ch[ch & 1].grDb; }
	double vcaGainDb(int ch) const { return m_ch[ch & 1].vcaDb; }
	bool gateOpen(int ch) const { return m_ch[ch & 1].gateOpen; }
	double detectorDbu(int ch) const;

private:
	friend struct UnitProbe; // tools/stages: one stage at a time, against ngspice

	struct Coefs {
		double thrCurrent = 0;           // U2's summing current from the THRESH wiper
		double ratioGain = 0, loadR = 1; // the RATIO divider's gain and its load on node A
		stages::NodeA nodeA;             // node A's solve at loadR and the knee
		double kAtt = 0, kRel = 0;       // attack RC, release decay
		double rmsTarget = 0, kRelRms = 0; // RMS: C40 toward U2 pin 1 through R82
		double gainV = 0, gainR = 0;     // the OUTPUT wiper's Thevenin
		double rP = 0;                   // the EC+ node's resistance, all paths
		double rPStatic = 0;             // the same with the gate idle (R30 carries nothing)
		double gateThrHigh = 0, gateThrLow = 0; // U9 pin 7 for each output state
		double rateR = 0;                // R125 + R95 || R87
		double kRateClose = 0, kRateOpen = 0, rateOpenTarget = 0, rateCloseTarget = 0;
		double nodeOther = 0;            // 1 / the resistor to the other channel's EC+ node (R205), 0 linked
	};
	struct Channel {
		Rms2252 rms;
		Vca2150 vca;
		double hpDetX = 0, hpDetY = 0;   // C11 / R8
		double hpVcaX = 0, hpVcaY = 0;   // C16 / R23
		double hpGateX = 0, hpGateY = 0; // C24 / R39
		double c39 = 0, e = 0, f = 0, n = 0, g = 0;
		double vL = 0, vP = 0, vM = 0;
		double q = 0, k = 0, c20 = 0;
		bool compHigh = true, gateOpen = true;
		double u4 = 0, isq = 0;
		double ioY = 0;                  // C66, the I/O display's rectifier
		double gainV = 0;                // the OUTPUT wiper as it turns (the host's steps, smoothed)
		double grDb = 0, vcaDb = 0;
		double dcOut = 0, idleGain = 1;  // the output's settled DC and the VCA's gain (for sleep)
		Coefs c{};
	};

	void setModelRate(double fs);
	void updateCoefs();
	void compressor(Channel &ch, const ChannelControls &cc);
	void envelope(Channel &ch, const ChannelControls &cc, double v1);
	void gate(Channel &ch, double qTarget, double qFloor, double kq);
	void gateTail(Channel &ch);
	void controlNode(Channel &ch, bool bypass, double extra);
	void stepRail();
	void meterHostSample();
	// One model-rate sample of both channels: x in volts at the input jacks, y out at the output jacks.
	void sample(const double x[2], const double *sc, double y[2]);
	void meterBlockEnd();
	void resetStates();
	void runSilence(double seconds);
	double opAmp(double v) const;

	double m_hostRate = 48000, m_fs = 96000;
	int m_factor = 2;
	double m_vfs;
	std::array<Oversampler, 2> m_os, m_osSc;
	double m_hpDet = 0, m_hpVca = 0, m_hpGate = 0;
	double m_kF = 0, m_kN = 0, m_kG = 0, m_kQ = 0, m_kQLink = 0, m_kIo = 0;
	double m_kKcharge = 0, m_kKdis = 0, m_kSmooth = 0;
	double m_compHigh = 11.0; // U9 pin 1 high (gateCompHigh)
	double m_d10 = -0.4;      // C45's floor: D10's drop
	double m_kChargeTarget = 10.4; // where R93/D9 take C45 against R89
	double m_sinkE = 0, m_sinkF = 0, m_sinkN = 0, m_sinkG = 0, m_sinkIo = 0;
	double m_dtL = 0;
	double m_grTap[12] = {}, m_ioTap[12] = {};
	double m_biasV = 0, m_swing = 13.5, m_iin0 = 1e-6;
	Controls m_ctl;
	Channel m_ch[2];

	// POWER and the rails
	bool m_powerOn = true;
	double m_unreg = 0;          // the doublers' reservoir (V)
	double m_rail = 15, m_railCoefs = 15;
	double m_unregCharge = 0, m_unregDrop = 0;

	// meters over a block
	std::array<Lamps, 2> m_lamps;
	std::array<std::array<int, 13>, 2> m_grHist{}, m_ioHist{};
	std::array<double, 2> m_openSum{}, m_closeSum{};
	int m_meterCount = 0;

	bool m_settled = false;
	std::array<double, 24> m_lastState{};
	uint64_t m_seed = 1;
};

} // namespace a3630
