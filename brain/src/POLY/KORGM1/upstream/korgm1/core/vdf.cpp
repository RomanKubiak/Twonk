#include "vdf.h"

#include <algorithm>

namespace korgm1 {

namespace {
constexpr float kRampStepsPerSample = 128.0f / 650.0f;   // hypothesis: one OS update spans 128 steps
}

void Vdf::Ramp::step(float s)
{
	const float t = float(target);
	const float d = std::abs(float(rate)) * s;
	if (value < t) value = std::min(t, value + d);
	else if (value > t) value = std::max(t, value - d);
}

void Vdf::setRom(const uint8_t *rom)
{
	m_k.resize(4096);
	m_pole.resize(4096);
	for (int i = 0; i < 4096; i++)
	{
		const int16_t w01 = int16_t(rom[i] | (rom[0x1000 + i] << 8));
		const int16_t w23 = int16_t(rom[0x2000 + i] | (rom[0x3000 + i] << 8));
		m_pole[i] = w01 / 8192.0f;
		m_k[i] = w23 / 8192.0f;
	}
}

void Vdf::reset()
{
	for (auto &v : m_v)
		v = Voice();
}

void Vdf::write(int offset, uint8_t value)
{
	if (offset < 0 || offset >= 0x200)
		return;
	const int param = offset >> 6;
	const int voice = (offset >> 2) & 15;
	Voice &v = m_v[voice];
	if (!(offset & 2))
	{
		v.lo[param] = value;
		return;
	}
	const uint16_t w = uint16_t(v.lo[param] | (value << 8));
	v.reg[param] = w;
	switch (param)
	{
	case 4: v.amp.rate = int16_t(w); break;
	case 5: v.amp.target = w & 0x1fff; break;
	case 6: v.cutoff.rate = int16_t(w); break;
	case 7: v.cutoff.target = w & 0x1fff; break;
	default: break;
	}
}

void Vdf::tickRamps()
{
	for (auto &v : m_v)
	{
		v.cutoff.step(kRampStepsPerSample);
		v.amp.step(kRampStepsPerSample);
	}
}

float Vdf::process(int voice, float x)
{
	Voice &v = m_v[voice];
	if (m_k.empty())
		return x;
	const int idx = std::clamp(int(v.cutoff.value) >> 1, 0, 4095);
	const float k = m_k[idx];
	const float p = m_pole[idx];
	const float a = k * (x + v.x1) - p * v.y1;
	const float b = k * (a + v.y1) - p * v.y2;
	v.x1 = x;
	v.y1 = a;
	v.y2 = b;
	return b;
}

float Vdf::processModel1(int voice, float x)
{
	Voice &v = m_v[voice];
	if (m_k.empty())
		return x;
	const int idx = std::clamp(int(v.cutoff.value) >> 1, 0, 4095);
	const float k = m_k[idx];
	const float p = m_pole[idx];
	v.x1 += k * (x - v.x1);
	const float y = -p * v.y1 + (1.0f + p) * 0.5f * (v.x1 + v.y2);
	v.y2 = v.x1;
	v.y1 = y;
	return y;
}

} // namespace korgm1
