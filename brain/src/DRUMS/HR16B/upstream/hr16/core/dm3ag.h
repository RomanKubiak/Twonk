// The DM3AG (U17, Alesis 2-27-0002): the HR-16's sample player, 16 voices from the two 512 KB
// mask ROMs into one DAC, time-shared by the four outputs.
//
// There is no data sheet; the service manual (4.0) gives the pins only. What is here was worked out
// from the firmware and the sample ROMs (docs/dm3ag.md), and what is certain and what is a guess is
// marked there and below.
//
// Host interface (certain): a write to 0000h strobes STRES, which restarts the command's byte
// count; each write to 0002h strobes STB and latches a byte. Five bytes start a voice:
//   b0 b1  the sample's start address, A19-A4 (sounds start on 16-byte boundaries)
//   b2     bits 0-4: tune, 0-31, 16 the sound's own pitch
//   b3     level: bits 4-7 an exponent (0 loudest), bits 0-3 a mantissa
//   b4     bits 5-7: pan 0 (right) to 6 (left); bit 4: 1 OUT 1, 0 OUT 2; bits 0-3: the voice
// The firmware silences a voice by starting it at level F8h.
//
// Samples (certain): signed bytes. A sound starts at full scale (byte << 8); each single 80h halves
// the scale, an 8-bit mantissa with a falling exponent as the sound decays. Three or more 80h in a
// row end it.
//
// Guesses, to be checked against real units (docs/improvements.md):
//   - a frame is 127 clocks of 6 MHz, 47,244 Hz (two units: kFrameRate);
//   - tune steps the read pointer by (tune + 16) / 32 bytes a frame, no interpolation ("32
//     increments over an octave and a half", owner's manual);
//   - level = mantissa / 16 x 2^-exponent;
//   - pan attenuates the far side: pan 1 ("2>") by 14.1 dB (unit 1), pan 2 by half that in dB (a
//     guess), pans 0 and 6 to nothing;
//   - the voices are summed into the 18-bit output with two bits of headroom (a full-scale voice
//     reaches a quarter of the DAC), saturating at full scale.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hr16 {

// The frame rate: 6 MHz / 127 = 47,244 Hz. Two real units, matched against the ROM's own samples at
// candidate rates, play at about 47,225 Hz (an HR-16, YouTube ei1EJjGN4DE) and 47,275 Hz (an
// HR-16:B, SampleRadar's hits): within a cent of 6 MHz / 127 either way, and 0.75-0.85 % above the
// 46,875 Hz that 128 clocks (16 voices x 8) would give (docs/improvements.md). A frame of 127 clocks
// of the 6 MHz CLOCK fits both; the 80C31 (12 MHz) runs 127/6 machine cycles a frame.
constexpr int kFrameClocks = 127;
constexpr double kFrameRate = 6e6 / kFrameClocks;

class Dm3ag {
public:
	static constexpr int kVoices = 16;
	// The DAC's four destinations, in the order the 4052 takes them each frame (a guess).
	enum Output { kOut1L, kOut1R, kOut2L, kOut2R, kOutputs };
	static constexpr int32_t kFullScale = 1 << 17; // the 18-bit output's half range

	// The two mask ROMs as one 1 MB space: U16 at 00000h, U15 at 80000h (A19 picks the chip).
	void setRom(const uint8_t *rom, size_t size)
	{
		m_rom = rom;
		m_romMask = uint32_t(size - 1);
	}
	void reset();

	void strobeReset() { m_count = 0; }
	void writeByte(uint8_t v);
	// A whole command at once (voice mode, tools).
	void command(const uint8_t cmd[5]);

	// One frame: the four outputs' 18-bit codes.
	void tick(int32_t out[kOutputs]);

	// Any voice still playing (not at level F8h or ended).
	bool busy() const;
	// Commands since reset (tools; wakes the machine).
	uint32_t commands() const { return m_commands; }
	const uint8_t *lastCommand() const { return m_cmd; }
	// Tools: every command as it starts, if set.
	std::vector<std::array<uint8_t, 5>> *commandLog = nullptr;

	struct Voice {
		bool active = false;
		uint32_t pos = 0;   // the ROM address of the current byte
		int shift = 8;      // the current mantissa's scale
		int phase = 0;      // the read pointer's fraction, 1/32 byte
		int step = 32;      // the read pointer's step, 1/32 byte
		int32_t sample = 0; // the current 16-bit value
		int mantissa = 0;
		int shiftL = 32, shiftR = 32; // the exponent and the headroom, per side (32: off)
		int gainL = 256, gainR = 256; // the pan, per side, in 1/256
		int bus = 0;                  // 0 OUT 1, 1 OUT 2
	};
	const Voice &voice(int v) const { return m_voices[size_t(v & 15)]; }

	// Plain data from here (the state): the voices, the command being latched.
	struct State {
		std::array<Voice, kVoices> voices;
		uint8_t cmd[5];
		int count;
		uint32_t commands;
	};
	State state() const;
	void setState(const State &s);

private:
	void start(const uint8_t cmd[5]);
	bool advance(Voice &v);
	uint8_t rom(uint32_t a) const { return m_rom ? m_rom[a & m_romMask] : 0x80; }

	const uint8_t *m_rom = nullptr;
	uint32_t m_romMask = 0;
	std::array<Voice, kVoices> m_voices{};
	uint8_t m_cmd[5] = {};
	int m_count = 0;
	uint32_t m_commands = 0;
};

} // namespace hr16
