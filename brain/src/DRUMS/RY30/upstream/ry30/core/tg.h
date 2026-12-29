// The RY30's tone generator: the AWM2 chip at 02C0-02FF (its part number isn't readable on the
// board photos; no data sheet). 16 channels of 16-bit samples from the two 1 MB wave ROMs (one
// 1 M-word space, big-endian), each with its own pitch, loop, envelope, a cascade of four one-pole
// filter stages with resonance, level, pan and an output assign; a stereo mix and two individual
// outputs at 48 kHz.
//
// The register map is decoded from the firmware (docs/research.md, section 4; docs/firmware.md):
// what each write means is read from the code that computes it and from the tables it uses (the
// cutoff table a 13-bit float whose value is the one-pole coefficient). The parts the code can't
// settle (envelope and filter-sweep time scales, the damp time, resonance gain, the level step)
// are constants here, fitted to recordings (docs/improvements.md).
//
// Global registers:
//   C2/C3 W  key on: one bit a channel (C2 channels 15-8, C3 7-0), each byte acting on its own
//        R   with CB = 1: the wave word at the address in D5-D7 (C2 high byte)
//   C6/C7 W  key off (damp): the channels' envelopes fall fast to silence
//   CB       1: D5-D7 address wave memory for reads (the firmware's card and ROM checks)
//   CE/CF    channel select: the per-channel writes below go to every selected channel
//   FE/FF    stereo-mix enable, one bit a channel (the firmware: FFFF; its test mode clears it)
//   C4/C5, C8/C9 (0033), CA (01): written once at power-on, kept; no effect modelled
// Per channel (to the selected channels):
//   D0/D1    pitch: 4.12 fixed-point step through the wave, 1000 = one word a 48 kHz frame
//   D2/D3    start address bits 23-8
//   D4       flags: bit 2 reverse (the firmware's reversed waves); bits 1 and 3 kept, no effect
//   D5,D6/D7 loop start (bits 23-16, 15-0); DA,D8/D9 end; DB,DC/DD loop end (= end in all data)
//            past the loop end the address steps back by (loop end - loop start): one-shot waves
//            end in a few words of silence that loop
//   E0-E3    filter stages: E1 picks stage 0-3; E2 its mode (11 low pass, 13 high pass, 00 off);
//            E3 a byte of the stage's control: with E0 = 0, stages 0 and 2 hold the resonance
//            (a 13-bit float in bits 12-0, high byte at stage 0); E0 = 4: no resonance
//   EA/EB    cutoff: the one-pole coefficient as a 13-bit float (E bits 12-9, M bits 8-0,
//            g = (1 + M/512) 2^(E-16)); EC/ED the cutoff the filter EG sweeps to; EF its rate
//   F0       attack rate (7 bits; the firmware writes up to 40); F3 decay rate (6 bits, 0 holds);
//            F1, F2, F4-F7 kept (the firmware writes the same values for every voice). With attack
//            40 the voice starts louder for 20 ms (Fit::liftDb), measured, not decoded
//   F8       individual-output level; F9 level; FA/FB left/right level (pan; 0 off):
//            each 1/16 octave (0.375 dB) a step below FF, fitted (Fit::levelOctavesPerStep); the
//            firmware's pan pairs (ED/ED centre) then sum to a constant voltage
//   FC/FD    output assign: 20 INDIV OUT 1, 02 INDIV OUT 2 (in each byte)
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ry30 {

class Tg {
public:
	static constexpr int kChannels = 16;
	static constexpr double kRate = 48000.0;
	static constexpr int kOutputs = 4; // L, R, INDIV OUT 1, INDIV OUT 2

	// wave: the two wave ROMs one after the other (XJ293A0 then XJ294B0), 2 MB.
	explicit Tg(const std::vector<uint8_t> *wave);

	void reset();
	void write(uint8_t reg, uint8_t data); // reg 0x00-0x3f (address - 0x2c0)
	uint8_t read(uint8_t reg);
	uint8_t peekReg(uint8_t reg) const { return m_reg[reg & 0x3f]; }

	// One 48 kHz frame of the four outputs, full scale +-1 at the DAC.
	void frame(float out[kOutputs]);

	// Every channel silent (its envelope at the floor or damped out).
	bool silent() const;
	int activeChannels() const;
	uint32_t keyOns() const { return m_keyOns; }

	struct Channel {
		// registers
		uint16_t pitch = 0, start = 0;
		uint8_t flags = 0;
		uint32_t loopStart = 0, end = 0, loopEnd = 0;
		uint8_t fMode[4]{}, fCtl[4]{};
		uint8_t fPage = 0;
		uint16_t cutoff = 0, cutoffTarget = 0;
		uint8_t fRate = 0;
		uint8_t eg[8]{};
		uint8_t indLevel = 0, level = 0, panL = 0, panR = 0;
		uint8_t assign[2]{};
		// state
		uint32_t pos = 0;   // word address
		uint16_t frac = 0;  // 12-bit fraction
		bool playing = false, reverse = false;
		int egPhase = 0;    // 0 off, 1 attack, 2 decay, 3 damp
		float env = 0;      // linear 0-1
		float cutCode = 0;  // the cutoff code as the filter EG moves it
		float z[4]{};       // filter stage states
		// in a short loop of zero samples (a one-shot's end): silent once its filter has settled
		bool parked = false;
		// frames since key-on, to the end of the attack-64 lift (then left there; 0xffff: unknown,
		// as in a state saved before it was kept)
		uint16_t sinceOn = 0xffff;
	};
	static_assert(sizeof(Channel) == 92, "the saved state's layout: sinceOn sits in Channel's tail padding");
	const Channel &channel(int c) const { return m_ch[c]; }

	// Constants the recordings fit (tools/fit/envfit.py on both demo songs, band envelopes in 10 ms
	// frames, each band's offset removed: 6.06 dB rms with the first guesses, 4.65 with the time
	// scales fitted, 3.83 with the level step at 1/16 octave rather than 1/32; refitting the rest
	// after it moved nothing, 3.834; docs/improvements.md). The attack (0.26 or 1.6 ms make 0.02 dB
	// of difference) and the damp aren't resolved by 10 ms frames: the attack is the shorter fit,
	// the damp the first guess. The mix gain sets the DAC's level, which no recording shows: the
	// loudest voice where it was before the level step.
	struct Fit {
		double decayDbPerSecAt63 = 10240; // F3 = 63: dB a second
		double decayStepsPerDoubling = 4.73;
		double attackMsAt64 = 0.2566;     // F0 = 64: time to full
		double attackStepsPerDoubling = 8;
		double dampMs = 0.12;             // key off: time constant
		double sweepMsAt63 = 0.937;       // filter EG: a full octave at rate 63
		double sweepStepsPerDoubling = 5.39;
		double resonanceGain = 5.0;       // the ladder's feedback = gain x the resonance coefficient
		double liftDb = 2.65;             // attack 64: the voice this much louder ...
		double liftFrames = 984;          // ... for this long after key-on ...
		double liftFallFrames = 126;      // ... then back to its level over this long, straight in dB
		                                  // (the recordings on our solo renders, 760 hits: 0.17 dB rms)
		double mixGain = 0.2574;          // the mix bus into the DAC
		double levelOctavesPerStep = 1.0 / 16; // F8-FB: a step below FF (0.375 dB)
		bool interpolate = true;          // between wave words (false: each word held)
		bool operator==(const Fit &) const = default;
	};
	Fit fit;
	// Twonk: what a voice goes through before its level's bus, a channel at a time (null: nothing)
	struct Insert {
		virtual float run(int channel, float v) = 0;
		virtual ~Insert() = default;
	};
	Insert *insert = nullptr;
	uint32_t soloWave = 0; // tools (ry30seq --solo): only the voices playing the wave that starts here sound

	struct State {
		uint8_t reg[64];
		uint16_t select;
		uint16_t stereoEnable;
		uint8_t readMode, pad[3];
		uint32_t keyOns;
		Channel ch[kChannels];
	};
	void save(State &s) const;
	void load(const State &s, bool ages = true); // ages: the state keeps each voice's sinceOn

private:
	void perChannel(uint8_t reg, uint8_t data, Channel &c);
	void keyOn(Channel &c);
	float sample(uint32_t addr) const;
	void updateRates();

	const std::vector<uint8_t> *m_wave;
	uint8_t m_reg[64]{};
	uint16_t m_select = 0, m_stereoEnable = 0xffff;
	uint8_t m_readMode = 0;
	uint32_t m_keyOns = 0;
	std::array<Channel, kChannels> m_ch;
	// derived tables
	float m_db2lin[256];            // 255 - v level steps (Fit::levelOctavesPerStep)
	float m_decayPerFrame[64];      // envelope factor a frame
	float m_attackPerFrame[128];    // envelope increment a frame
	float m_sweepPerFrame[64];      // cutoff code a frame
	float m_dampPerFrame = 0;
	std::vector<float> m_lift;      // the attack-64 lift a frame after key-on, to its end
	Fit m_fitUsed{};
};

// The 13-bit float of the cutoff and resonance registers: g = (1 + M/512) 2^(E-16).
inline double tgFloat13(uint32_t code)
{
	code &= 0x1fff;
	const int e = int(code >> 9);
	const int m = int(code & 0x1ff);
	return (1.0 + m / 512.0) * double(1u << e) / 65536.0;
}

} // namespace ry30
