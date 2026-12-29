#include "mde.h"

#include <algorithm>
#include <cmath>

namespace korgm1 {

namespace {
constexpr float kModScale = 256.0f;   // samples per unit of MOD (docs/mde.md)
constexpr float kTwoPi = 6.28318530717958647692f;
// Overdrive and Distortion run up to their level word with the limit this far under the data path's:
// the one constant those two effects keep (docs/mde.md, "The sign step")
constexpr float kDriveScale = 22.0f, kRail = 4.0f, kDriveRail = kRail / kDriveScale;
}

Mde::Mde() : m_mem(65536, 0.0f)
{
	reset();
}

void Mde::reset()
{
	std::fill(m_mem.begin(), m_mem.end(), 0.0f);
	m_base = 0;
	m_acc = m_T = m_MR = m_CR = m_MOD = 0;
	m_AR = 0;
	m_ph[0] = m_ph[1] = 0;
	m_sign = 1;
	m_out[0] = m_out[1] = m_out[2] = m_out[3] = 0;
}

void Mde::portWrite(int reg, uint8_t v)
{
	m_port[reg & 7] = v;
	if ((reg & 7) == 6)
	{
		const int a = v & 0x7f;
		for (int i = 0; i < 6; i++)
			m_prog[a][i] = m_port[i];
		m_dirty = true;
	}
}

void Mde::decodeWord(int k)
{
	const auto &a = m_prog[k];
	const auto &b = m_prog[(k + 1) & 127];
	Ins &i = m_ins[k];
	const uint16_t W1 = a[2] | (a[3] << 8), W1n = b[2] | (b[3] << 8);
	i.A = a[0] | (a[1] << 8);
	float c = (W1 & 0x1ff) / 512.0f;
	i.csign = (W1 >> 9) & 1;
	i.c = i.csign ? -c : c;
	i.b10 = (W1 >> 10) & 1;
	i.src = (W1 >> 11) & 7;
	i.op = (W1n >> 14) & 3;
	i.wr = (b[5] >> 6) & 1;
	i.f8 = (b[4] >> 3) & 1;
	i.H = a[5] & 0x1f;
	i.G = ((a[4] >> 4) & 7) | ((a[4] >> 4) & 8);
	i.gnext = ((b[4] >> 4) & 7) | ((b[4] >> 4) & 8);
	i.hnext = b[5] & 0x1f;
	i.tri = (a[5] >> 5) & 1;
	// Inside an LFO block a b10 coefficient is the table's +-f (the behavioural LFO interpolates
	// itself, so it is left out); on a delay read (operand MR) it is the modulated read's fraction,
	// even on a word that also carries the next block's phase offset (Symphonic Ensemble's second
	// and third taps: H 2 with MR).
	i.lfoctx = ((i.H != 0 && i.H != 1) || i.src == 3) && i.src != 0;
	i.modread = i.H == 1;
	const int q = a[4] & 3, slot = ((k + 2) >> 5) & 3;
	i.dac = int8_t(q != slot ? 3 - q : -1);
	i.gl = (i.hnext == 0 || i.hnext == 1) ? i.gnext : 0;
	i.plain = !i.modread && (i.H == 0 || i.H == 1) && i.src != 3 && !i.b10 && i.dac < 0 && i.gl == 0;
	i.kind = uint8_t(((i.src < 3 ? i.src : i.src - 1) * 4 + i.op) * 2 + (i.wr ? 1 : 0));
}

void Mde::decodeAll()
{
	for (int k = 0; k < 128; k++)
		decodeWord(k);
	// a slot with the special unit's operations (H 4, 8 or C) and no LFO phase word (H with bit 1)
	for (int slot = 0; slot < 2; slot++)
	{
		bool special = false, phase = false;
		for (int k = slot ? 57 : 0; k <= (slot ? 113 : 56); k++)
		{
			const uint8_t h = m_ins[k].H;
			if (h == 4 || h == 8 || h == 0xc)
				special = true;
			if (h != 0 && h != 1 && (h & 2))
				phase = true;
		}
		// Overdrive and Distortion: a slot with the special unit's operations (H 4, 8 or C) and no LFO
		// phase word (docs/mde.md, "The sign step"). Its plain words build a constant s at the limit
		// (src 3 is the table's value with the phase held; any positive one does), write the input x
		// at the first H 4 word and read it back at the second, and from e = s - |x| the chain of four
		// (Distortion) or two (Overdrive) blocks takes q = s (e / s)^(2^N) off s: a soft clipper. An
		// H 4 word latches its operand's sign and an H 8 word (H C is both) multiplies its operand by
		// it, so the chain sees |x| and the level word (the last H 8) puts the sign back. Up to the
		// level word the limit is kDriveRail, CR loads 64 / kDriveRail x ACC (the chain's 1/64 brings
		// a full-scale value to 1), and the b10 words on T that add a product's low part are 0, since
		// float keeps the whole product. The EQ, the DRY/EFF mix and the output words after the level
		// word run as any program's.
		m_special[slot] = special && !phase;
		const int b = slot ? 57 : 0;
		int level = -1;
		for (int k = b; k <= b + 56; k++)
		{
			m_ins[k].special = false;
			if (m_special[slot] && m_ins[k].H == 8)
				level = k;
		}
		for (int k = b; k <= level; k++)
		{
			m_ins[k].special = true;
			m_ins[k].plain = false;
		}
	}
	m_dirty = false;
}

void Mde::sample(const float bus[4], float out[4])
{
	if (m_dirty)
		decodeAll();
	float acc = m_acc, T = m_T, MR = m_MR, CR = m_CR, MOD = m_MOD;
	uint16_t AR = m_AR;
	// the frame starts at word 126, with the pointer one on
	const uint16_t base = uint16_t(m_base - 1);
	m_base = base;
	bool stepped[2] = { false, false };
	uint16_t lfoOff[2] = { 0, 0 };
	int lfoSel = 0;
	float sign = m_sign;
	for (int n = 0; n < 128; n++)
	{
		const int k = (n + 126) & 127;
		const Ins &i = m_ins[k];
		if (i.plain)
		{
			// the same arithmetic as below, without the branches a plain word doesn't need: one jump
			// on the word's shape (operand, op, write), the rest straight through
			const uint16_t paddr = uint16_t(i.A + base);
			const float c = i.c;
			const float prev = acc;
#define KM1_OP(O, X) (O == 0 ? c * (X) : O == 1 ? (X) + c * (X) : O == 2 ? prev + c * (X) : T + c * (X))
#define KM1_WORD(S, O, W, X)                     \
	case ((S) * 4 + (O)) * 2 + (W):              \
	{                                            \
		acc = KM1_OP(O, X);                      \
		if (acc > 4.0f) acc = 4.0f;              \
		else if (acc < -4.0f) acc = -4.0f;       \
		if (i.f8) T = acc;                       \
		if (W) { m_mem[paddr] = prev; MR = 0; } \
		else MR = m_mem[paddr];                  \
		continue;                                \
	}
#define KM1_OPS(S, X) KM1_WORD(S, 0, 0, X) KM1_WORD(S, 0, 1, X) KM1_WORD(S, 1, 0, X) KM1_WORD(S, 1, 1, X) \
	KM1_WORD(S, 2, 0, X) KM1_WORD(S, 2, 1, X) KM1_WORD(S, 3, 0, X) KM1_WORD(S, 3, 1, X)
			switch (i.kind)
			{
				KM1_OPS(0, MR)
				KM1_OPS(1, acc)
				KM1_OPS(2, T)
				KM1_OPS(3, bus[0])
				KM1_OPS(4, bus[1])
				KM1_OPS(5, bus[2])
				KM1_OPS(6, bus[3])
			default: break;
			}
#undef KM1_OPS
#undef KM1_WORD
#undef KM1_OP
			continue;
		}
		uint16_t addr;
		float frac = 0;
		if (i.modread)
		{
			// A line's newest sample is cell 7 of its 16 K block: the program writes the line's input
			// to cell 6 after these reads, and cells 0-5 hold its EQ's state (the chorus and flanger
			// layout, docs/mde.md). The behavioural LFO can take a flanger at zero delay up to ten
			// samples below that (Nimbus, MagicOrgan, Stratos), into the EQ's state, a burst once a
			// sweep; the chip's sweep stops at the line's start, so this one does too.
			const float pos = std::max(MOD * kModScale, float(7 - int(AR & 0x3fff)));
			const float fl = std::floor(pos);
			frac = pos - fl;
			// within the effect's own half of the memory (bit 15 of AR): the behavioural LFO can take
			// a sweep a few samples past the line's start, which the chip's does not
			const int lo = AR & 0x8000;
			int off = (int(AR) + int(i.A) + int(fl)) & 0xffff;
			if ((off & 0x8000) != lo)
				off = fl < 0 ? lo : lo + 0x7fff;
			addr = uint16_t(off + base);
		}
		else
			addr = uint16_t(i.A + base);

		if (i.H != 0 && i.H != 1 && (i.H & 2))
		{
			lfoSel = i.H & 1;
			if (!stepped[lfoSel] && i.A != 0 && i.A != 0x2000 && i.A != 0xa000 && i.A != 0xc000 && i.A != 0xe000)
			{
				m_ph[lfoSel] = (m_ph[lfoSel] + i.A) & 0xfffff;
				stepped[lfoSel] = true;
				lfoOff[lfoSel] = 0;
			}
			else
				lfoOff[lfoSel] = i.A;
		}

		float X;
		switch (i.src)
		{
		case 0: X = MR; break;
		case 1: X = acc; break;
		case 2: X = T; break;
		case 3:
		{
			if (i.special)
			{
				X = 1.0f;
				break;
			}
			const uint16_t ph = uint16_t((m_ph[lfoSel] >> 4) + lfoOff[lfoSel]);
			const float x = ph / 65536.0f;
			X = i.tri ? 1.0f - std::fabs(2.0f * x - 1.0f) : 0.5f - 0.5f * std::cos(kTwoPi * x);
			break;
		}
		default: X = bus[i.src - 4]; break;
		}

		if (i.special && (i.H == 4 || i.H == 8 || i.H == 0xc))
		{
			const float raw = X;
			if (i.H & 8)
				X *= sign;
			if (i.H & 4)
				sign = raw < 0 ? -1.0f : 1.0f;
		}

		float c = i.c;
		if (i.b10)
			c = i.lfoctx || (i.special && i.src == 2) ? 0.0f : (i.csign ? -CR : CR);

		const float prev = acc;
		if (i.dac >= 0)
			m_out[i.dac] = prev;
		switch (i.op)
		{
		case 0: acc = c * X; break;
		case 1: acc = X + c * X; break;
		case 2: acc = prev + c * X; break;
		default: acc = T + c * X; break;
		}
		// saturate two bits above the DACs' full scale (the word widths and rounding are open)
		const float rail = i.special ? kDriveRail : kRail;
		if (acc > rail) acc = rail;
		else if (acc < -rail) acc = -rail;
		if (i.f8)
			T = acc;
		const uint8_t gl = i.gl;
		if (gl & 1)
			CR = i.special ? std::clamp(64.0f / kDriveRail * acc, -1.0f, 1.0f) : acc;
		if (gl & 2)
			MOD = acc;
		if (gl & 4)
		{
			if (i.modread) CR = frac;
			else AR = i.A;
		}
		if (i.wr)
		{
			m_mem[addr] = prev;
			MR = 0;
		}
		else
			MR = m_mem[addr];
	}
	for (int c = 0; c < 4; c++)
		out[c] = m_out[c];
	m_acc = acc; m_T = T; m_MR = MR; m_CR = CR; m_MOD = MOD; m_AR = AR;
	m_sign = sign;
}

float Mde::peak() const
{
	float p = std::max({ std::abs(m_acc), std::abs(m_T), std::abs(m_MR) });
	for (const float x : m_mem)
		p = std::max(p, std::abs(x));
	return p;
}

} // namespace korgm1
