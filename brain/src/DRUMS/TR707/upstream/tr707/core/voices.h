// The TR-707's voicing board after the digital side (board.h hands it one Slot every 5 us): the
// amplitude envelopes (C47-C58 through the shared R79), the multiplexed DAC (IC37, a DAC08 whose
// reference current the selected envelope sets) and its sample-and-holds, the hi-hat's high-pass,
// envelope and transistor VCA, the cymbals' 6-bit DACs, high-passes and transistor VCAs, then per
// channel the band-pass, the LEVEL fader's inverting stage and the 15.9 kHz low-pass, and the
// mixer: pan resistors, master VOLUME, the output band-passes. Runs at the slot rate (200 kHz).
//
// The circuit after the service notes (docs/circuit/); docs/model.md says how each block is
// modelled and where that departs from MAME's model (roland_tr707.cpp, BSD-3-Clause, AJR and
// m1macrophage): the band-passes' diode branches, the transistor VCAs, the hat's two-capacitor
// envelope, the envelope buffers' and op-amps' output swing.
#pragma once

#include "board.h"

#include <array>
#include <cstdint>

namespace tr707 {

// The mixer's channels, in the order of the LEVEL faders left to right.
enum Channel : int {
	kChBass, kChSnare, kChLowTom, kChMidTom, kChHiTom, kChRim, kChClap, kChHiHat, kChCrash, kChRide,
	kChannelCount
};

class Voices {
public:
	Voices();

	// The slot rate (200 kHz times the unit's resonator ratio): the analog side's time step.
	void prepare(double slotRate);
	// Every capacitor at rest (power-on).
	void reset();

	// One slot: the board's output in, the 10 channels' outputs (after each channel's low-pass,
	// volts, as the individual outs carry them) and the mixed L/R (volts at the output jacks).
	void slot(const Slot &s, float channel[kChannelCount], float &left, float &right);

	// LEVEL faders (VR202-VR211) and VOLUME (VR212), 0-1.
	void setLevel(int channel, double position);
	void setVolume(double position);
	double level(int channel) const { return m_level[size_t(channel)]; }
	double volume() const { return m_volume; }
	// A plug in a channel's individual out takes that channel out of the mix (its switch jack).
	void setPlugged(int channel, bool plugged) { m_plugged[size_t(channel)] = plugged; }
	bool plugged(int channel) const { return m_plugged[size_t(channel)]; }

	// The triggers released and every output at rest (with the address counters stopped: Board::soundIdle).
	bool settled(float eps) const;

	// The state (capacitor voltages) as it stands, and back.
	struct State {
		std::array<double, 8> muxEg{};
		std::array<double, 2> cymEg{};         // C50, C49
		double hatC70 = 0, hatC71 = 0;         // the hat's two-capacitor envelope
		std::array<double, 8> hold{};          // the S/H outputs
		double hatHpf = 0;
		std::array<double, 2> cymHpf{};
		// per channel input network: node voltage, C1's current, C2's voltage, the branch current
		std::array<double, kChannelCount> vn{}, i1{}, vc2{}, i2{}, lp{};
		double outL1 = 0, outL2 = 0, outR1 = 0, outR2 = 0;
		uint16_t triggers = 0x3ff;
		uint8_t voiceSelect = 0;
		uint8_t pad = 0;
	};
	const State &state() const { return m_s; }

	// Slots whose diode-network solve had not converged after 12 Newton steps (since construction).
	uint64_t unconverged() const { return m_unconverged; }

	// For tools/spice: blocks alone at a given step. runNetwork: a channel's input network, the
	// input in volts, out the current into its level stage (A). runHatEnvelope: Q32's base current
	// for a trigger pulse. runCymbalEnvelope: Q14's (0) or Q15's (1) base current, the cap from v0.
	static void runNetwork(int channel, const double *in, double *out, int n, double slotRate);
	static void runHatEnvelope(bool closed, double pulseSeconds, double *ib, int n, double slotRate);
	static void runCymbalEnvelope(int which, double v0, double *ib, int n, double slotRate);
	void setState(const State &s);

private:
	void triggersChanged(uint16_t triggers, uint8_t accent);
	void levelsChanged();
	struct Net;
	static double netStep(const Net &n, double vin, double &vn, double &i1, double &vc2, double &i2, uint64_t &unconverged);
	static double hatStep(double t, bool triggering, bool closed, double &c70, double &c71);
	static double cymbalStep(int which, double t, double &v);

	struct Eg {
		double target = 0, a = 1; // v <- target + (v - target) * a per slot
	};
	double m_t = 5e-6;           // seconds per slot
	uint8_t m_accent = 0;
	std::array<Eg, 8> m_muxEg{};
	std::array<Eg, 2> m_cymEg{}; // while triggered (charging); else the transistor's base draws
	bool m_hatTriggering = false, m_hatClosed = false;

	// per channel input network (docs/model.md): companion conductances of C1, C2 at the slot rate
	struct Net {
		double gc1 = 0, a = 0, k = 0, r1inv = 0, r2 = 0;
		int diode = -1; // which diode branch table, -1 none
	};
	std::array<Net, kChannelCount> m_net{};
	uint64_t m_unconverged = 0;
	// per channel: the network's last input, and whether its last step left it where it was
	std::array<double, kChannelCount> m_netIn{};
	std::array<bool, kChannelCount> m_still{};
	double m_lpG = 0;   // the 1k/0.01u low-pass, TPT one-pole coefficient
	double m_hatHpfA = 0, m_cymHpfA = 0;
	struct Bpf {
		double g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, gain = 0;
	};
	Bpf m_outBpf{};
	std::array<double, kChannelCount> m_mixL{}, m_mixR{};

	std::array<double, kChannelCount> m_level{};
	std::array<bool, kChannelCount> m_plugged{};
	double m_volume = 0.75;
	std::array<double, kChannelCount> m_levelGain{};

	State m_s;
};

} // namespace tr707
