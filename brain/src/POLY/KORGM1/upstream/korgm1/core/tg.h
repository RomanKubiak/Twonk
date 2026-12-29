// Korg M1 tone generator: TG I (MB87402, sample addressing) and TG II (MB87403A, interpolation),
// 16 voices, from the registers the OS writes (decoded from the OS's writes, docs/tg.md):
//   0x1000 + 8v + {0,2}   bank 0 regs 0-1: (open)
//   0x1000 + 8v + {4,6}   bank 0 regs 2-3: pitch, a 4.12 phase increment per output sample (lo, hi)
//   0x1080 + 8v + {2,4,6} bank 1: start address, 20.4 (lo, mid, hi byte)
//   0x1100 + 8v + {0,2,4} bank 2: loop start, word address (lo, mid, hi)
//   0x1100 + 8v + 6       bank 2 reg 3: bit 2 set, the voice loops; clear, it plays once and stops
//                         at the end (the OS clears it for all 52 one-shot samples of the factory
//                         programs and sets it for all 272 others)
//   0x1180 + 8v + {0,2,4} bank 3: end, word address (lo, mid, hi); the loop runs [loop, end);
//                         bit 4 of the hi byte is address bit 20 for start, loop and end
//   0x1200 + 2v           key: 0 stops the voice, 1 starts it at the start address
// The PCM is 2 M words at the 31.25 kHz output rate (a loop of middle C is 119 samples). TG II
// interpolates with its 8-tap kernel (IC30): the phase is the address's 12-bit fraction.
#ifndef LEMUS_KORGM1_TG_H
#define LEMUS_KORGM1_TG_H

#pragma once

#include "stateio.h"

#include <array>
#include <cstdint>
#include <vector>

namespace korgm1 {

class ToneGenerator
{
public:
	static constexpr int kVoices = 16;

	// pcm: 2 M 16-bit words (IC36-39 low bytes, IC40-43 high bytes); kernel: the 64 KB IC30/26/20
	// content (TG II uses 0x0000-0x7FFF)
	void setRoms(std::vector<int16_t> pcm, std::vector<uint8_t> kernel);
	void reset();
	// a register write as the board decodes it (byte port 0x1000-0x13FF)
	void write(uint16_t port, uint8_t v);
	// one output sample per voice (16-bit, before the VDFs)
	void tick(std::array<int32_t, kVoices> &out);
	bool active(int v) const { return m_v[size_t(v)].on; }
	// the voices' addresses move on as tick() moves them, without reading the PCM (asleep)
	void advance();
	void serialize(StateIo &io) { io.io(m_v); }

private:
	struct Voice
	{
		uint8_t reg[4][4]{};      // bank, register
		bool on = false;
		uint64_t pos = 0;         // word address << 12
	};
	int32_t sample(uint32_t addr) const { return addr < m_pcm.size() ? m_pcm[addr] : 0; }
	// Address bit 20, the PCM's upper million words, is bit 4 of the end address's top byte; it
	// holds for the voice's start and loop too (the loops of samples there are seamless only so).
	static uint32_t bank(const Voice &k) { return (k.reg[3][2] >> 4) & 1; }
	static uint32_t loopOf(const Voice &k) { return uint32_t(k.reg[2][0] | (k.reg[2][1] << 8) | ((k.reg[2][2] & 0x0f) << 16)) | (bank(k) << 20); }
	static uint32_t endOf(const Voice &k) { return uint32_t(k.reg[3][0] | (k.reg[3][1] << 8) | ((k.reg[3][2] & 0x0f) << 16)) | (bank(k) << 20); }
	static bool loops(const Voice &k) { return (k.reg[2][3] & 4) != 0; }
	// Past the end a looping voice goes on from its loop start, and a one-shot stops. The one-shots'
	// loop start is five words before their end, or past it; a real M1's Drop has no trace of those five
	// words repeating (docs/improvements.md, 2026-12-22).
	static void pastEnd(Voice &k, uint32_t loop, uint32_t end)
	{
		if ((k.pos >> 12) < end)
			return;
		if (loops(k) && end > loop)
			k.pos -= uint64_t(end - loop) << 12;
		else
			k.on = false;
	}
	std::array<Voice, kVoices> m_v;
	std::vector<int16_t> m_pcm;
	std::vector<uint8_t> m_kernel;
	// TG II: 4096 phases x 8 taps, from IC30 0x0000-0x7FFF (lanes weighted 1,1,2,8,8,2,1,1; lanes 3
	// and 4 unsigned; every phase sums to 1226) shifted right by 11, a gain of 1226/2048 (hypothesis:
	// a power of two; the PCM is normalised to full scale, so 1024 would overflow); lane k reads word
	// a+4-k
	std::vector<float> m_taps;
};

} // namespace korgm1

#endif
