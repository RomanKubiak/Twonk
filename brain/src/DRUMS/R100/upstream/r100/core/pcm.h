// The R-100's sample player: the M60009-0104 AGU (U22, address generation) and the M60009-0103
// DGU (U26, data generation) on their own 5 MHz crystal, 8 voices from the 512 KB sound mask ROM
// (U24) into one 12-bit DAC (U40, DAC312) time-shared by ten outputs.
//
// There is no data sheet. What is here comes from the service manual (the timing diagram on the
// CPU schematic), the firmware's voice trigger (DCAB-DD3D, rev C), the sound ROM and recordings of
// real units (docs/pcm.md says which is which, and docs/improvements.md holds the fits).
//
// Registers (certain: the firmware writes them; nothing reads them): voice v at 4000h + 8v,
//   +0  bits 7-4 the pan; bit 3 to the stereo mix, bit 2 to INDIVIDUAL v+1 (the OUTPUT setting:
//       BOTH 0Ch, STEREO 08h, INDIV 04h); bit 0 starts the voice. The firmware writes it last,
//       twice: first with bits 3-0 clear, then with the outputs and bit 0 set.
//   +1  the start page (1024 words), +2 the end page (exclusive, 00 = the ROM's end)
//   +3  the level, 00-7F
//   +4  +5 the pitch step, low then high byte: 4.12 fixed point, 1000h = the sound's own rate
//   +6  written with 8v (its use is unknown; ignored)
//   4007h is written with FFh once at reset (ignored).
//
// Samples (certain, docs/research.md "The sound ROM"): 16-bit words, 12 bits used: bit 11 the sign,
// bits 10-8 an exponent, bits 7-0 a mantissa (a hidden bit above exponent 0).
//
// Timing (certain): a frame of 32 us (160 clocks of 5 MHz) hands the DAC to ten outputs in slots of
// 3.2 us: R, INDIVIDUAL 1-8, L. Every output updates at 31,250 Hz; recordings play at 31,240-31,270.
//
// Guesses, to be fitted (docs/improvements.md):
//   - the read pointer steps by the pitch step each frame and reads the word at its integer part
//     (no interpolation);
//   - the level is an attenuation: gain 2^-((7F - level) / kLevelStepsPerOctave);
//   - the pan scales the two sides by a table of 16;
//   - the mix and the individual outputs keep the top 12 bits of the scaled sum, saturating; a
//     voice at full level reaches an eighth of the DAC's range.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace r100 {

constexpr double kPcmClock = 5e6;
constexpr int kFrameClocks = 160;
constexpr double kFrameRate = kPcmClock / kFrameClocks; // 31,250 Hz

class Pcm {
public:
	static constexpr int kVoices = 8;
	// The DAC's ten destinations, in slot order.
	enum Output { kR, kInd1, kInd2, kInd3, kInd4, kInd5, kInd6, kInd7, kInd8, kL, kOutputs };
	static constexpr int32_t kFullScale = 2048; // the 12-bit DAC's half range

	struct Params {
		// The level register's law: linear (level / 127), or logarithmic at levelStepsPerOctave steps
		// per halving. Linear fits the recorded hits (docs/pcm.md, "Level"): their levels fill 0 to
		// -18 dB below each sound's loudest, the firmware's floor (10h) in a linear law; a log law at
		// 0.75 dB a step (8 a halving) would leave nothing between full level and -12.75 dB.
		bool linearLevel = true;
		double levelStepsPerOctave = 8.0;
		// The pan nibble's gain per side, 1/32768: measured, centre 8 at -2.14 dB a side.
		std::array<int32_t, 16> panL{}, panR{};
		// Bits dropped from a full-level, full-scale sample (65,280) to the DAC's 12 bits: 8 puts one
		// voice at an eighth of the DAC's range, so eight never clip (a guess).
		int shift = 8;
	};
	static Params defaults();

	Pcm();
	void setParams(const Params &p);
	const Params &params() const { return m_params; }

	// The sound ROM as words (2 bytes each, little-endian as dumped); size a power of two.
	void setRom(const uint8_t *rom, size_t size);
	// Another sound ROM in the socket, its words already in memory and kept by the caller, so this
	// is safe on the audio thread; count a power of two. Sounds playing stop.
	void useWords(const uint16_t *words, size_t count);
	// A dump's bytes as those words.
	static std::vector<uint16_t> words(const uint8_t *rom, size_t size);
	void reset();

	// A CPU write to 4000h-403Fh.
	void write(uint8_t offset, uint8_t value);

	// One frame: the ten outputs' DAC codes, in slot order.
	void tick(int32_t out[kOutputs]);

	// Any voice playing.
	bool busy() const { return m_active != 0; }
	uint32_t starts() const { return m_starts; }

	struct Voice {
		uint32_t pos = 0;  // word address << 12
		uint32_t end = 0;  // word address << 12
		uint16_t step = 0x1000;
		uint8_t level = 0, pan = 0, route = 0;
		int32_t gainL = 0, gainR = 0, gain = 0; // 1/32768
	};
	const Voice &voice(int v) const { return m_voices[size_t(v & 7)]; }
	const uint8_t *regs() const { return m_regs; }

	// The sample word's value, -65280 .. 65280: bit 11 the sign, bits 10-0 the magnitude's log2 in
	// 1/128 octave steps, 2^((w & 7FFh) / 128) (docs/pcm.md, "Samples").
	static int32_t decode(uint16_t w);

	struct State {
		uint8_t regs[64];
		std::array<Voice, kVoices> voices;
		uint8_t active;
		uint32_t starts;
	};
	State state() const;
	void setState(const State &s);

	// Tools: every voice start (voice, regs +0..+7), if set.
	std::vector<std::array<uint8_t, 9>> *startLog = nullptr;
	// Tools: every register write (offset, value), if set.
	std::vector<std::array<uint8_t, 2>> *writeLog = nullptr;

private:
	void start(int v);
	void gains(Voice &v) const;

	Params m_params;
	std::array<int32_t, 128> m_levelGain{};
	const uint16_t *m_rom = nullptr;
	std::vector<uint16_t> m_words;
	uint32_t m_romMask = 0;
	uint8_t m_regs[64] = {};
	std::array<Voice, kVoices> m_voices{};
	uint8_t m_active = 0;
	uint32_t m_starts = 0;
};

} // namespace r100
