#include "dm3ag.h"

#include <algorithm>
#include <iterator>

namespace hr16 {

namespace {

constexpr int kOff = 32; // an attenuation shift that silences a side

// A sample (16-bit) times the mantissa (4-bit, /16) lands in the 18-bit sum two bits below the top,
// so four full-scale voices fit before the DAC clips (a guess: docs/dm3ag.md).
constexpr int kHeadroom = 4;

// Each side's gain for pan 0-7, in 1/256. Pan 0 is hard right: the firmware shows the seven positions
// as 3> 2> 1> <> <1 <2 <3 for 0-6 (the service manual's SysEx notes say 0 is left; the firmware drives
// the chip, so it is followed). Pan 1 puts the far side 14.1 dB under (unit 1's hats: 14.2, 14.0 dB):
// 50/256 (-14.2 dB); pan 2 half that in dB, 114/256 (-7.0 dB), a guess.
constexpr int kPanLeft[8] = {0, 50, 114, 256, 256, 256, 256, 256};
constexpr int kPanRight[8] = {256, 256, 256, 256, 114, 50, 0, 256};

} // namespace

void Dm3ag::reset()
{
	m_voices = {};
	m_count = 0;
	m_commands = 0;
	std::fill(std::begin(m_cmd), std::end(m_cmd), uint8_t(0));
}

void Dm3ag::writeByte(uint8_t v)
{
	if (m_count >= 5)
		m_count = 0;
	m_cmd[m_count++] = v;
	if (m_count < 5)
		return;
	m_count = 0;
	start(m_cmd);
}

void Dm3ag::command(const uint8_t cmd[5])
{
	std::copy(cmd, cmd + 5, m_cmd);
	m_count = 0;
	start(m_cmd);
}

void Dm3ag::start(const uint8_t cmd[5])
{
	++m_commands;
	if (commandLog)
		commandLog->push_back({cmd[0], cmd[1], cmd[2], cmd[3], cmd[4]});
	Voice &v = m_voices[size_t(cmd[4] & 0x0f)];
	v.pos = (uint32_t(cmd[0]) << 12) | (uint32_t(cmd[1]) << 4);
	v.shift = 8;
	v.phase = 0;
	v.step = (cmd[2] & 0x1f) + 16;
	v.mantissa = cmd[3] & 0x0f;
	const int exponent = cmd[3] >> 4;
	const int pan = cmd[4] >> 5;
	v.gainL = kPanLeft[pan];
	v.gainR = kPanRight[pan];
	v.shiftL = v.gainL == 0 ? kOff : std::min(kOff, kHeadroom + exponent);
	v.shiftR = v.gainR == 0 ? kOff : std::min(kOff, kHeadroom + exponent);
	v.bus = (cmd[4] & 0x10) ? 0 : 1;
	v.active = true;
	if (v.mantissa == 0 || (v.shiftL >= kOff && v.shiftR >= kOff)) {
		v.active = false; // the firmware's "off" (level F8h is mantissa 8 at exponent 15: inaudible, kept)
		v.sample = 0;
		return;
	}
	const uint8_t b = rom(v.pos);
	if (b == 0x80) {
		// a sound never starts on a marker: as the advance would take it
		v.pos--;
		v.active = advance(v);
	} else {
		v.sample = int32_t(int8_t(b)) * 256;
	}
}

// To the next sample byte, taking the scale markers. False at the sound's end.
bool Dm3ag::advance(Voice &v)
{
	uint8_t b = rom(++v.pos);
	if (b == 0x80) {
		int run = 1;
		while (run < 3 && rom(v.pos + uint32_t(run)) == 0x80)
			++run;
		if (run >= 3)
			return false;
		if (v.shift > 0)
			--v.shift;
		v.pos += uint32_t(run);
		b = rom(v.pos);
	}
	v.sample = int32_t(int8_t(b)) * (1 << v.shift);
	return true;
}

void Dm3ag::tick(int32_t out[kOutputs])
{
	int32_t sum[kOutputs] = {};
	for (Voice &v : m_voices) {
		if (!v.active)
			continue;
		// truncated toward zero: a voice parked at level F8h leaves no residue
		const int32_t scaled = v.sample * v.mantissa;
		const int32_t mag = scaled < 0 ? -scaled : scaled;
		if (v.shiftL < kOff) {
			const int32_t s = ((mag * v.gainL) >> 8) >> v.shiftL;
			sum[v.bus * 2] += scaled < 0 ? -s : s;
		}
		if (v.shiftR < kOff) {
			const int32_t s = ((mag * v.gainR) >> 8) >> v.shiftR;
			sum[v.bus * 2 + 1] += scaled < 0 ? -s : s;
		}
		v.phase += v.step;
		for (; v.phase >= 32 && v.active; v.phase -= 32)
			v.active = advance(v);
		if (!v.active)
			v.sample = 0;
	}
	for (int i = 0; i < kOutputs; ++i)
		out[i] = std::clamp(sum[i], -kFullScale, kFullScale - 1);
}

bool Dm3ag::busy() const
{
	for (const Voice &v : m_voices)
		if (v.active)
			return true;
	return false;
}

Dm3ag::State Dm3ag::state() const
{
	State s{};
	s.voices = m_voices;
	std::copy(std::begin(m_cmd), std::end(m_cmd), s.cmd);
	s.count = m_count;
	s.commands = m_commands;
	return s;
}

void Dm3ag::setState(const State &s)
{
	m_voices = s.voices;
	std::copy(std::begin(s.cmd), std::end(s.cmd), m_cmd);
	m_count = std::clamp(s.count, 0, 4);
	m_commands = s.commands;
}

} // namespace hr16
