#include "pcm.h"

#include <algorithm>
#include <cmath>

namespace r100 {

Pcm::Params Pcm::defaults()
{
	Params p;
	// Each side's gain against the pan, measured: one sound swept across in YouTube jbr9KAT-Lik at
	// 410-416 s, each step within 0.3 dB over both passes (docs/pcm.md, "Pan"). dB for the side the
	// sound moves toward, from hard away (off) through centre (-2.14) to hard toward (full).
	static constexpr double kTowardDb[15] = {-1e9, -20.38, -10.48, -7.43, -5.44, -3.97, -2.92, -2.14,
	                                          -1.83, -1.46, -1.25, -0.95, -0.65, -0.28, 0.0};
	auto gain = [](int q) { return q <= -7 ? 0 : int32_t(std::lround(32768.0 * std::pow(10.0, kTowardDb[q + 7] / 20))); };
	for (int n = 0; n < 16; ++n) {
		const int d = std::max(n - 8, -7); // the panel's -7 (left) .. +7; n = 0 unused, taken as -7
		p.panL[size_t(n)] = gain(-d);
		p.panR[size_t(n)] = gain(d);
	}
	return p;
}

Pcm::Pcm()
{
	setParams(defaults());
}

void Pcm::setParams(const Params &p)
{
	m_params = p;
	for (int l = 0; l < 128; ++l)
		m_levelGain[size_t(l)] = l == 0 ? 0
		                         : p.linearLevel ? int32_t((int64_t(32768) * l + 63) / 127)
		                                         : int32_t(std::lround(32768.0 * std::exp2(-(127 - l) / p.levelStepsPerOctave)));
	for (auto &v : m_voices)
		gains(v);
}

void Pcm::setRom(const uint8_t *rom, size_t size)
{
	m_words = words(rom, size);
	m_rom = m_words.empty() ? nullptr : m_words.data();
	m_romMask = m_words.empty() ? 0 : uint32_t(m_words.size() - 1);
}

std::vector<uint16_t> Pcm::words(const uint8_t *rom, size_t size)
{
	std::vector<uint16_t> w(size / 2);
	for (size_t i = 0; i < w.size(); ++i)
		w[i] = uint16_t(rom[2 * i] | rom[2 * i + 1] << 8);
	return w;
}

void Pcm::useWords(const uint16_t *words, size_t count)
{
	m_rom = count == 0 ? nullptr : words;
	m_romMask = count == 0 ? 0 : uint32_t(count - 1);
	m_active = 0;
}

void Pcm::reset()
{
	std::fill(std::begin(m_regs), std::end(m_regs), uint8_t(0));
	m_voices = {};
	m_active = 0;
}

namespace {
// 2^(v / 128) for the 11-bit magnitude code v, rounded
struct LogTable {
	int32_t mag[2048];
	LogTable()
	{
		for (int v = 0; v < 2048; ++v)
			mag[v] = int32_t(std::lround(std::exp2(v / 128.0)));
	}
};
const LogTable kLog;
} // namespace

int32_t Pcm::decode(uint16_t w)
{
	const int32_t mag = kLog.mag[w & 0x7ff];
	return (w & 0x800) ? -mag : mag;
}

void Pcm::gains(Voice &v) const
{
	v.gain = m_levelGain[v.level & 0x7f];
	v.gainL = int32_t((int64_t(v.gain) * m_params.panL[size_t(v.pan & 15)]) >> 15);
	v.gainR = int32_t((int64_t(v.gain) * m_params.panR[size_t(v.pan & 15)]) >> 15);
}

void Pcm::write(uint8_t offset, uint8_t value)
{
	offset &= 0x3f;
	m_regs[offset] = value;
	if (writeLog)
		writeLog->push_back({offset, value});
	const int v = offset >> 3;
	if ((offset & 7) == 0) {
		auto &voice = m_voices[size_t(v)];
		if (value & 1)
			start(v);
		else
			m_active &= uint8_t(~(1 << v));
		voice.pan = uint8_t(value >> 4);
		voice.route = uint8_t(value & 0x0c);
		gains(voice);
	}
}

void Pcm::start(int v)
{
	const uint8_t *r = &m_regs[v * 8];
	auto &voice = m_voices[size_t(v)];
	voice.pos = uint32_t(r[1]) << 22; // page << 10 words << 12
	voice.end = (r[2] ? uint32_t(r[2]) : 256u) << 22;
	voice.step = uint16_t(r[4] | r[5] << 8);
	voice.level = uint8_t(r[3] & 0x7f);
	m_active |= uint8_t(1 << v);
	++m_starts;
	if (startLog) {
		std::array<uint8_t, 9> e{uint8_t(v)};
		std::copy(r, r + 8, e.begin() + 1);
		startLog->push_back(e);
	}
}

void Pcm::tick(int32_t out[kOutputs])
{
	int64_t l = 0, r = 0;
	for (int o = 0; o < kOutputs; ++o)
		out[o] = 0;
	const int shift = 15 + m_params.shift;
	auto clip = [](int64_t x) { return int32_t(std::clamp<int64_t>(x, -kFullScale, kFullScale - 1)); };
	for (int v = 0; v < kVoices; ++v) {
		if (!(m_active & (1 << v)))
			continue;
		auto &voice = m_voices[size_t(v)];
		if (voice.pos >= voice.end) {
			m_active &= uint8_t(~(1 << v));
			continue;
		}
		const int32_t s = m_rom ? decode(m_rom[(voice.pos >> 12) & m_romMask]) : 0;
		voice.pos += voice.step;
		if (voice.route & 8) {
			l += int64_t(s) * voice.gainL;
			r += int64_t(s) * voice.gainR;
		}
		if (voice.route & 4)
			out[kInd1 + v] = clip((int64_t(s) * voice.gain) >> shift);
	}
	out[kL] = clip(l >> shift);
	out[kR] = clip(r >> shift);
}

Pcm::State Pcm::state() const
{
	State s{};
	std::copy(std::begin(m_regs), std::end(m_regs), s.regs);
	s.voices = m_voices;
	s.active = m_active;
	s.starts = m_starts;
	return s;
}

void Pcm::setState(const State &s)
{
	std::copy(std::begin(s.regs), std::end(s.regs), m_regs);
	m_voices = s.voices;
	m_active = s.active;
	m_starts = s.starts;
	for (auto &v : m_voices)
		gains(v);
}

} // namespace r100
