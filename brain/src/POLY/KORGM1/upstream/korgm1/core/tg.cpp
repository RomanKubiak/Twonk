#include "tg.h"

namespace korgm1 {

void ToneGenerator::setRoms(std::vector<int16_t> pcm, std::vector<uint8_t> kernel)
{
	m_pcm = std::move(pcm);
	m_kernel = std::move(kernel);
	m_taps.assign(4096 * 8, 0.0f);
	if (m_kernel.size() < 0x8000)
		return;
	static const int w[8] = { 1, 1, 2, 8, 8, 2, 1, 1 };
	for (int p = 0; p < 4096; p++)
		for (int k = 0; k < 8; k++)
		{
			const uint8_t b = m_kernel[size_t(p * 8 + k)];
			const int v = (k == 3 || k == 4) ? int(b) : int(int8_t(b));
			m_taps[size_t(p * 8 + k)] = float(v * w[k]) / 2048.0f;
		}
}

void ToneGenerator::reset()
{
	for (auto &v : m_v)
		v = Voice();
}

void ToneGenerator::write(uint16_t port, uint8_t value)
{
	const int off = port - 0x1000;
	if (off < 0 || off >= 0x280)
		return;
	if (off >= 0x200)
	{
		const int v = (off - 0x200) >> 1;
		if (v >= kVoices || (off & 1))
			return;
		Voice &k = m_v[v];
		if (value & 1)
		{
			const uint32_t start = k.reg[1][1] | (k.reg[1][2] << 8) | (k.reg[1][3] << 16);   // 20.4
			k.pos = (uint64_t(start) << 8) + (uint64_t(bank(k)) << 32);   // to word << 12
			k.on = true;
		}
		else
			k.on = false;
		return;
	}
	const int bank = off >> 7;
	const int v = (off & 0x7f) >> 3;
	const int r = (off & 7) >> 1;
	if (off & 1)
		return;
	m_v[v].reg[bank][r] = value;
}

void ToneGenerator::tick(std::array<int32_t, kVoices> &out)
{
	for (int i = 0; i < kVoices; i++)
	{
		Voice &k = m_v[i];
		if (!k.on)
		{
			out[i] = 0;
			continue;
		}
		const uint32_t pitch = k.reg[0][2] | (k.reg[0][3] << 8);
		const uint32_t loop = loopOf(k), end = endOf(k);
		const uint32_t a = uint32_t(k.pos >> 12);
		const uint32_t f = uint32_t(k.pos & 0xfff);
		if (m_taps.empty() || m_kernel.size() < 0x8000)
			out[i] = sample(a);
		else
		{
			const float *t = &m_taps[size_t(f * 8)];
			float acc = 0;
			for (int lane = 0; lane < 8; lane++)
			{
				uint32_t w = a + 4 - uint32_t(lane);
				if (end > loop && w >= end)
					w -= end - loop;   // taps from the end on read from the loop start
				acc += t[lane] * float(sample(w));
			}
			out[i] = int32_t(acc);
		}
		k.pos += pitch;
		pastEnd(k, loop, end);
	}
}

void ToneGenerator::advance()
{
	for (auto &k : m_v)
	{
		if (!k.on)
			continue;
		const uint32_t pitch = k.reg[0][2] | (k.reg[0][3] << 8);
		const uint32_t loop = loopOf(k), end = endOf(k);
		k.pos += pitch;
		pastEnd(k, loop, end);
	}
}

} // namespace korgm1
