// Korg M1 MDE (MB87405), the effect DSP: the instruction set decoded from the OS (docs/mde.md).
// Instruction k = address A, operand select and coefficient from word k; ALU op, write flag and the
// T latch flag F8 from word k+1. One multiplier c*X; op picks the adder's other input (0, X, ACC, T).
// The sample frame starts at word 126: the delay pointer moves between words 125 and 126 (the Q
// field is ((k + 2) >> 5) & 3, the frame's quarter). A word whose Q differs from that is an output
// strobe: the ACC from before it goes to an output DAC (Q3 Out 1/L, Q2 Out 2/R, Q1 Out 3, Q0 Out 4);
// every program has those four once (docs/mde.md, "Output section"). Words 114-127 are the router:
// serial, effect 1's outputs (and C/D by Out 3/4 Pan) into effect 2's input cells; parallel, the
// mix of both effects to Out 1/2. The LFO unit is behavioural (20-bit phase, A x 31250 / 2^20 Hz;
// unipolar sine or triangle), an open item. Overdrive and Distortion use the sign step (H 4 latches
// the operand's sign, H 8 multiplies the operand by it).
#ifndef LEMUS_KORGM1_MDE_H
#define LEMUS_KORGM1_MDE_H

#pragma once

#include "stateio.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace korgm1 {

class Mde
{
public:
	Mde();
	void reset();
	// a write to the MDE's CPU port (0x500-0x50E, byte registers 0-7)
	void portWrite(int reg, uint8_t v);
	// one 31.25 kHz frame: the four buses A-D in, the four outputs as their strobes left them
	void sample(const float bus[4], float out[4]);
	// the largest magnitude in the delay memory and the registers (for sleep)
	float peak() const;
	// the program, the registers and the outputs; not the delay memory (a reload starts its tails
	// from silence)
	void serialize(StateIo &io)
	{
		io.all(m_prog, m_port, m_base, m_acc, m_T, m_MR, m_CR, m_MOD, m_AR, m_ph, m_out);
		if (!io.saving())
		{
			m_dirty = true;
			std::fill(m_mem.begin(), m_mem.end(), 0.0f);
		}
	}

private:
	struct Ins
	{
		uint16_t A;
		float c;
		uint8_t src, op, H, G, gnext, hnext;
		bool wr, f8, b10, csign, tri, lfoctx, modread;
		int8_t dac;   // output strobe: 0-3 = Out 1-4, -1 none
		uint8_t gl;   // the latches the next word asks for (CR 1, MOD 2, AR or CR <- frac 4)
		bool plain;   // none of the above, no LFO, no b10: the loop's short path
		uint8_t kind; // a plain word's shape for that path: (operand 0-6, the buses 3-6) x 4 + op, x 2 + write
		bool special; // in an Overdrive / Distortion slot (m_special)
	};
	void decodeWord(int k);
	void decodeAll();

	std::array<std::array<uint8_t, 6>, 128> m_prog{};
	std::array<Ins, 128> m_ins{};
	bool m_dirty = true;
	uint8_t m_port[8]{};
	std::vector<float> m_mem;
	uint16_t m_base = 0;
	float m_acc = 0, m_T = 0, m_MR = 0, m_CR = 0, m_MOD = 0;
	uint16_t m_AR = 0;
	uint32_t m_ph[2]{};
	float m_out[4]{};
	// Overdrive and Distortion (effect types 21/22): a slot with H 4, 8 or C words and no LFO phase
	// word runs the sign step (mde.cpp, docs/mde.md). [0] effect 2 (words 0-56), [1] effect 1 (57-113)
	bool m_special[2]{};
	float m_sign = 1;   // the sign an H 4 word latched
};

} // namespace korgm1

#endif
