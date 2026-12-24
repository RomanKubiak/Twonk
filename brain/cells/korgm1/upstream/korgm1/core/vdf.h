// Korg M1 VDF I / VDF II (MB87404 x 2): per voice, a filter and (VDF II) an amplifier, with the
// cutoff and amplitude ramping in the chip toward targets the OS writes about every 20.8 ms.
// Registers, as the OS writes them (decoded from its writes, docs/vdf.md): 16-bit words, low byte
// at port P and high byte at P+2, port = chip base + 0x40 * param + 4 * voice:
//   param 0  (VDF II) pan: bus A level bits 0-5, B bits 6-11, C on bit 12, D on bit 13 (DS:0854)
//   param 4/5 (VDF II) amplitude ramp: signed rate, target 0..0x1FFF
//   param 6/7 cutoff ramp: signed rate (the OS sets (target - current) / 128, at least +-6), target
//            0..0x1FFF (VDF I clamped to 0x1FD2 by the OS)
// Filter: the first-order low-pass y = k (x + x1) - p y1 at 31.25 kHz, run twice a sample in each chip
// (four poles in all), its two coefficients from the chip's 16 KB ROM at cutoff >> 1 (signed Q13):
// p = tables 0/1, k = tables 2/3. The ROMs say so: VDF II's k is (1 + p) / 2 in 4095 of 4096 entries to
// one step, the gain of that section; VDF I's is the same over the square root of 2, so its two passes
// make a half, which the board takes back. Two passes is inferred from that root, and eight real
// recordings agree (docs/improvements.md). Ramps move 128 steps per OS update (650 samples).
#ifndef LEMUS_KORGM1_VDF_H
#define LEMUS_KORGM1_VDF_H

#pragma once

#include "stateio.h"

#include <array>
#include <cstdint>
#include <vector>

namespace korgm1 {

class Vdf
{
public:
	static constexpr int kVoices = 16;

	// rom: this chip's 16 KB (IC26 for VDF I at 0x8000, IC20 for VDF II at 0xC000 of the 64 KB)
	void setRom(const uint8_t *rom16k);
	void reset();
	// a byte written at chip offset 0x000-0x1FF (port - base)
	void write(int offset, uint8_t v);
	float process(int voice, float x);
	// model 1's filter (0.1.0 and 0.1.1), for the sessions saved with it: a one-pole with k = tables 2/3,
	// then a bilinear one-pole with its pole from tables 0/1, stepped twice a sample with the input held
	float processModel1(int voice, float x);
	float amplitude(int voice) const { return m_v[size_t(voice)].amp.value / 8191.0f; }
	uint16_t pan(int voice) const { return m_v[size_t(voice)].reg[0]; }
	// the amplifier at zero and heading nowhere else
	bool silent(int voice) const { return m_v[size_t(voice)].amp.target == 0 && !(m_v[size_t(voice)].amp.value > 0.0f); }
	void tickRamps();
	void serialize(StateIo &io) { io.io(m_v); }

private:
	struct Ramp
	{
		int16_t rate = 0;
		uint16_t target = 0;
		float value = 0;
		void step(float s);
	};
	struct Voice
	{
		uint16_t reg[8]{};
		uint8_t lo[8]{};
		Ramp cutoff, amp;
		float x1 = 0, y1 = 0, y2 = 0;   // the last input, and the last output of each pass (model 1: s1, the output, the last s1)
	};
	std::array<Voice, kVoices> m_v;
	std::vector<float> m_k, m_pole;
};

} // namespace korgm1

#endif
