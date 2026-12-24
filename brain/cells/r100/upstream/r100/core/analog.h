// The R-100's audio path after the DGU (service manual p5 CPU board sm300/p-06.png, p7 SY-100
// p-08.png, p9 PA-100 p-09.png; docs/circuit.md has it block by block with every part):
//
//   DAC312 (U40, 1 mA reference: 4 mA full scale) into its I-V converter (U45 TL072, R52 3.9K
//   from TP100 back to the summing node, R46 220 between the op-amp and TP100): 0 .. 15.6 V at
//   TP100, mid-scale 7.8 V at rest; two MB84051Bs (U38, U39) hand it to ten 100 pF hold
//   capacitors in turn (slots R, 1-8, L, 3.2 us apart), each on a TL072 follower with 100 ohms out
//   (R33-R42) to J10.
//   PA-100, per INDIVIDUAL output: a unity-gain Sallen-Key (3.3K, 3.3K; 5,600 pF to the output,
//   2,700 pF to ground: 12.2 kHz, Q 0.72 with the follower's 100 ohms), 10 uF, 47K to ground,
//   560 ohms and a 2,200 pF EMI filter to the jack.
//   PA-100, L and R: the same Sallen-Key (U5), 10 uF and 10K (R43, R42) to the top of STEREO
//   VOLUME (off-board, J3: a 50K linear dual, value from the R-50's service manual, the R-100's
//   gives none), which the metronome joins through 22K (R44, R45) from SG; the wiper through
//   1 uF (C44, C45) to U6 (uPC4556, + input 22K to ground; 220K with C41 across from the
//   output to -, 22K from - to ground: gain 11, unity at the top; C41 is drawn 100 pF, a pole at
//   7.2 kHz, but real units have about 22 pF, 33 kHz: docs/circuit.md, 8), 10 uF
//   (C48, C42) to 47K, then 10K/10K to the jack (half the level) and 220 ohms to PHONES.
//   SY-100: the metronome (core/metronome.h) through 3,900 pF + 10K each into 10K, METRONOME
//   VOLUME (off-board, J2: value not given, taken as 50K linear), the METRONOME jack, whose
//   normally closed contact is SG: plugging METRONOME takes the click out of the mix.
//
// L, R and the metronome share one network through SG (STEREO VOLUME's tops tied through
// R44 + R45), so they are one coupled linear system here: 11 capacitor voltages plus a 4-pole
// anti-alias low-pass on the metronome's gate outputs (not a circuit part: 32 kHz Butterworth,
// so the 0/5 V edges, which pass straight through the series capacitors, are band-limited before
// the 125 kHz samples). Each section is built from its netlist (every capacitor's voltage a
// state) by nodal analysis and discretised exactly (matrix exponential); inputs step at their own
// instants: the hold capacitors at their slot's instant in the frame, the metronome's gates at
// each edge's time.
//
// It runs at four times the frame rate (125 kHz). The I-V converter clips at the TL072's swing
// (TP100 over about 12.3 V, the DAC's codes below about -1180 of 2048 on the ROM's side); U6 at
// the uPC4556's (+/-14 V).
#pragma once

#include "metronome.h"
#include "pcm.h"
#include "stateio.h"

#include <array>
#include <cstdint>

namespace r100 {

constexpr int kAnalogOversample = 4;

class Analog {
public:
	// Volts at the I-V converter's output across half the DAC's codes: the DAC312's full-scale
	// current (4 x its reference, R54 15K from 15 V: 1 mA; 3.999 mA) into R52 3.9K is 15.6 V over
	// 4,096 codes, centred on 7.8 V. The output is inverted against the ROM's samples (every
	// strong match on a real unit is: docs/improvements.md); the DGU's coding does it (every stage
	// after the DAC is non-inverting).
	static constexpr double kDacVolts = 7.8;
	// U45's swing toward +15 V (TL072 typical: +/-13.5 V at 10K; it drives R46 + R52, 4.1K, to the
	// summing node): a guess. TP100 = I x 3.9K up to its output's 13 V, then 13 V - I x 220.
	static constexpr double kIvSwing = 13.0;
	static constexpr double kR52 = 3.9e3, kR46 = 220;
	// The mix amplifier's rails (U6 uPC4556 on +/-15 V: +/-14 V typical, Renesas data sheet).
	static constexpr double kRail = 14.0;

	static constexpr int kMix = 2; // L, R after the mix stage
	static constexpr int kIndividual = 8;

	static constexpr double kRate = kFrameRate * kAnalogOversample;

	Analog();
	void reset();

	// One frame: the ten DAC codes (slot order) in; out[step] = {L, R, IND 1..8} volts at the jacks
	// (unloaded). individuals: whether to run the eight INDIVIDUAL filters (off while nothing takes
	// them: they rest, and start from rest when back on, as a cable plugged in). met: the
	// metronome's lines as the CPU board's latch U23 (4300h) holds them through the frame: bit 0
	// MET1 (latch bit 4), bit 1 MET2 (latch bit 5). metro, if given: the METRONOME jack's four
	// steps (volts, unloaded).
	void frame(const int32_t codes[Pcm::kOutputs], float out[kAnalogOversample][kMix + kIndividual], bool individuals,
			   uint8_t met = 0, float metro[kAnalogOversample] = nullptr);

	// The controls take effect at the next frame (a pot that keeps moving: every 4 ms at most).
	// STEREO VOLUME (front), 0 .. 1 (linear: 50KB).
	void setVolume(double position);
	double volume() const { return m_volume; }
	// METRONOME VOLUME (rear), 0 .. 1 (linear, value a guess: 50K).
	void setMetronomeVolume(double position);
	double metronomeVolume() const { return m_metroVolume; }
	// A plug in the METRONOME jack (its normally closed contact opens: no click in the mix).
	void setMetronomePlugged(bool plugged);
	bool metronomePlugged() const { return m_metroPlugged; }
	// A plug in OUTPUT R. Without one, R's normally closed contact ties the tips through their 1K
	// (R34, R39): L/MONO carries (L + R) / 2.
	void setRightPlugged(bool plugged) { m_rightPlugged = plugged; }
	bool rightPlugged() const { return m_rightPlugged; }

	// PHONES (R46, R54 220 ohms from the 47K nodes): twice the L/R jacks' level, unloaded.
	static constexpr double kPhonesPerJack = 2.0;

	// Settled: the metronome idle, the held voltages within eps of rest, every state and output
	// within eps x kCouplingSlack. Once the sound ends, what is left is the coupling capacitors'
	// charge (C1, C34, C40, C44, C45, C48: 22 ms to 0.6 s) and the parts it drives (C41's, F1's,
	// the jacks); it decays below 1 Hz, and what a reset drops of it is under 1e-5 V for eps
	// 1e-7 (-120 dBFS at 10 V full scale). At eps itself a full-level hit's tail runs 4.5 s.
	static constexpr double kCouplingSlack = 100;
	bool steady(double eps) const;
	// A one-shot running or an oscillator still recovering.
	bool metronomeBusy() const { return m_metronome.busy(); }

	// Warm-load state: every state the sections and the metronome hold, not the coefficients or
	// the controls.
	void io(StateIo &s);

	// --- for tools/circuitrun and the SPICE suite ---

	// A circuit: resistors, capacitors (each one's voltage, a to b, is a state, in part order),
	// ideal voltage inputs from a node to ground (in order) and ideal op-amps (+, -, out).
	struct Netlist {
		static constexpr int kMaxParts = 64, kMaxNodes = 32, kMaxIo = 4;
		enum Kind : uint8_t { kR, kC, kIn, kOpamp };
		struct Part {
			Kind kind;
			int a, b, c; // R, C: a, b. In: a (to ground). Opamp: a +, b -, c out.
			double value;
			char name[12];
		};
		Part part[kMaxParts]{};
		int parts = 0;
		char node[kMaxNodes][12]{}; // node 0 is ground ("0")
		int nodes = 1;
		int output[kMaxIo]{}; // node indices
		char outputName[kMaxIo][12]{};
		int outputs = 0;
		int inputs = 0;
		int states = 0;

		int at(const char *name);
		void r(const char *name, const char *a, const char *b, double ohms);
		void c(const char *name, const char *a, const char *b, double farads);
		void in(const char *name, const char *a);
		void opamp(const char *name, const char *plus, const char *minus, const char *out);
		void out(const char *name, const char *a);
	};

	// x' = A x + B u, y = C x + D u.
	struct Section {
		static constexpr int kMaxStates = 16, kMaxIo = 4;
		int n = 0, m = 0, p = 0;
		double a[kMaxStates][kMaxStates]{}, b[kMaxStates][kMaxIo]{}, c[kMaxIo][kMaxStates]{}, d[kMaxIo][kMaxIo]{};
		bool ok = true;
	};

	// One INDIVIDUAL output: input the held voltage (centred on 7.8 V), output its jack.
	static Netlist individualNetlist();
	// L, R and the metronome: inputs the held R and L voltages and the metronome's gate outputs
	// (their mean, after the anti-alias low-pass); outputs U6 L, U6 R, the METRONOME jack.
	static Netlist mixNetlist(double volume, double metroVolume, bool metroPlugged);
	// Nodal analysis: the netlist's state space.
	static Section build(const Netlist &netlist);
	// The anti-alias low-pass on the metronome's input (4-pole Butterworth, kAntiAlias Hz).
	static constexpr double kAntiAlias = 32e3;
	static Section antiAlias();
	// The I-V converter's output (centred volts) for a code's centred volts.
	static double ivConverter(double volts);
	// The C48/C42 coupling's time constant (10 uF into 47K || 20K).
	static double outputCoupling();

private:
	static constexpr int kMaxN = Section::kMaxStates, kMaxIn = Section::kMaxIo;
	static constexpr int kOffsets = 5; // slot offsets within a step: 0, 1.6, 3.2, 4.8, 6.4 us
	static constexpr int kGrid = 16;   // the edge input's table: h / 16

	// x[k+1] = phi x[k] + sum_j gamma_j u_j (held through the step) + gk_j (u_j' - u_j) for an
	// input that steps to u_j' at offset k (gk = gamma(h - tau)); edges at any tau from the table
	// (Hermite on gamma and its derivative phi(s) B).
	struct Discrete {
		int n = 0, m = 0, p = 0;
		int nMain = 0; // states 0 .. nMain-1; nMain .. n-1 only move while the edge input is active
		int edgeInput = -1;
		double phi[kMaxN][kMaxN]{};
		double gamma[kMaxIn][kMaxN]{};
		double gk[kMaxIn][kOffsets][kMaxN]{};
		double grid[kGrid + 1][kMaxN]{}, slope[kGrid + 1][kMaxN]{};
		double c[kMaxIn][kMaxN]{}, d[kMaxIn][kMaxIn]{};
	};
	static void discretise(const Section &s, int nMain, int edgeInput, Discrete &out);
	static void edgeTable(const Section &s, Discrete &d); // the edge input's table (built when an edge first needs it)
	static Section withAntiAlias(const Section &mix);
	void rebuildMix();
	void requestRebuild(); // a control moved: the next frame rebuilds (no sooner than kRebuildFrames after the last)
	static constexpr int kRebuildFrames = 125; // 4 ms: a moving pot rebuilds the mix at most this often

	struct Individual {
		double x[4]{};
		double held = 0;
	};
	struct Mix {
		double x[kMaxN]{};
		double held[2]{}; // R, L held volts
		double q = 0;     // the metronome's gates' mean, volts
		uint8_t active = 0; // the anti-alias states non-zero
		double f[2]{};    // U6 L, R (clamped) at the last step
		double v48[2]{};  // C48 (L), C42 (R)
		double metro = 0;
	};

	Discrete m_individual, m_mix;
	std::array<Individual, kIndividual> m_ind{};
	Mix m_state{};
	Metronome m_metronome;
	double m_volume = 1.0, m_metroVolume = 0.5;
	bool m_metroPlugged = false, m_rightPlugged = true;
	double m_couplingA = 0; // C48's step: e^(-h / tau)
	Section m_mixSection{};  // the mix as built (with the anti-alias), for the edge table
	bool m_edgesReady = false, m_pending = false;
	int m_sinceBuild = kRebuildFrames;
};

} // namespace r100
