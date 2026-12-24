#include "tg.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace ry30 {

namespace {
constexpr double kPi = 3.14159265358979323846;

// The cutoff code (13 bits) as the one-pole coefficient, clamped below 1; and, for the resonant
// ladder, the coefficient of a trapezoidal one-pole whose analog cutoff is the stage's -3 dB point
// (the frequency the firmware's display table shows for the code), not prewarped.
struct Float13Table {
	float g[8192], ladder[8192];
	Float13Table()
	{
		for (int c = 0; c < 8192; ++c) {
			const double G = std::min(tgFloat13(uint32_t(c)), 0.9995), p = 1 - G;
			g[c] = float(G);
			// y += G (x - y): |H|^2 = G^2 / (1 - 2 p cos w + p^2) = 1/2
			const double cw = (1 + p * p - 2 * G * G) / (2 * p);
			const double w3 = cw <= -1 ? 0.999 * kPi : std::acos(std::min(cw, 1.0));
			ladder[c] = float(w3 / 2 / (1 + w3 / 2));
		}
	}
};
const Float13Table &float13()
{
	static const Float13Table t;
	return t;
}
} // namespace

Tg::Tg(const std::vector<uint8_t> *wave) : m_wave(wave)
{
	updateRates();
	reset();
}

void Tg::updateRates()
{
	m_fitUsed = fit;
	for (int v = 0; v < 256; ++v)
		m_db2lin[v] = float(std::exp2(-(255 - v) * fit.levelOctavesPerStep));
	m_decayPerFrame[0] = 1.0f;
	for (int r = 1; r < 64; ++r) {
		const double dbps = fit.decayDbPerSecAt63 * std::exp2((r - 63) / fit.decayStepsPerDoubling);
		m_decayPerFrame[r] = float(std::pow(10.0, -dbps / 20.0 / kRate));
	}
	m_attackPerFrame[0] = 0.0f;
	for (int r = 1; r < 128; ++r) {
		const double ms = fit.attackMsAt64 * std::exp2((64 - r) / fit.attackStepsPerDoubling);
		m_attackPerFrame[r] = float(1.0 / std::max(ms * kRate / 1000.0, 1.0));
	}
	m_sweepPerFrame[0] = 0.0f;
	for (int r = 1; r < 64; ++r) {
		const double ms = fit.sweepMsAt63 * std::exp2((63 - r) / fit.sweepStepsPerDoubling);
		m_sweepPerFrame[r] = float(512.0 / std::max(ms * kRate / 1000.0, 1e-3));
	}
	m_dampPerFrame = float(std::exp(-1000.0 / (fit.dampMs * kRate)));
	const int hold = std::max(0, int(fit.liftFrames)), fall = std::max(1, int(fit.liftFallFrames));
	m_lift.assign(size_t(std::min(hold + fall, 0xfffe)), 1.0f);
	for (size_t i = 0; i < m_lift.size(); ++i)
		m_lift[i] = float(std::pow(10.0, fit.liftDb / 20.0 * (int(i) < hold ? 1.0 : 1.0 - double(int(i) - hold) / fall)));
}

void Tg::reset()
{
	std::memset(m_reg, 0, sizeof(m_reg));
	m_select = 0;
	m_stereoEnable = 0xffff;
	m_readMode = 0;
	m_keyOns = 0;
	for (auto &c : m_ch)
		c = Channel{};
}

void Tg::keyOn(Channel &c)
{
	const bool wasOff = c.egPhase == 0;
	c.reverse = (c.flags & 0x04) != 0;
	c.pos = c.reverse ? c.loopEnd : (uint32_t(c.start) << 8);
	c.frac = 0;
	c.playing = true;
	c.parked = false;
	c.egPhase = 1;
	c.env = 0;
	c.sinceOn = 0;
	c.cutCode = float(c.cutoff & 0x1fff);
	if (wasOff)
		std::fill(std::begin(c.z), std::end(c.z), 0.0f);
	++m_keyOns;
}

void Tg::perChannel(uint8_t reg, uint8_t d, Channel &c)
{
	switch (reg) {
	case 0x10: c.pitch = uint16_t((c.pitch & 0x00ff) | (d << 8)); break;
	case 0x11: c.pitch = uint16_t((c.pitch & 0xff00) | d); break;
	case 0x12: c.start = uint16_t((c.start & 0x00ff) | (d << 8)); break;
	case 0x13: c.start = uint16_t((c.start & 0xff00) | d); break;
	case 0x14: c.flags = d; break;
	case 0x15: c.loopStart = (c.loopStart & 0x00ffff) | (uint32_t(d) << 16); break;
	case 0x16: c.loopStart = (c.loopStart & 0xff00ff) | (uint32_t(d) << 8); break;
	case 0x17: c.loopStart = (c.loopStart & 0xffff00) | d; break;
	case 0x18: c.end = (c.end & 0xff00ff) | (uint32_t(d) << 8); break;
	case 0x19: c.end = (c.end & 0xffff00) | d; break;
	case 0x1a: c.end = (c.end & 0x00ffff) | (uint32_t(d) << 16); break;
	case 0x1b: c.loopEnd = (c.loopEnd & 0x00ffff) | (uint32_t(d) << 16); break;
	case 0x1c: c.loopEnd = (c.loopEnd & 0xff00ff) | (uint32_t(d) << 8); break;
	case 0x1d: c.loopEnd = (c.loopEnd & 0xffff00) | d; break;
	case 0x20: c.fPage = d; break;
	case 0x22: c.fMode[m_reg[0x21] & 3] = d; break;
	case 0x23: c.fCtl[m_reg[0x21] & 3] = d; break;
	case 0x2a: c.cutoff = uint16_t((c.cutoff & 0x00ff) | (d << 8)); break;
	case 0x2b: c.cutoff = uint16_t((c.cutoff & 0xff00) | d); break;
	case 0x2c: c.cutoffTarget = uint16_t((c.cutoffTarget & 0x00ff) | (d << 8)); break;
	case 0x2d: c.cutoffTarget = uint16_t((c.cutoffTarget & 0xff00) | d); break;
	case 0x2f: c.fRate = d; break;
	case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
		c.eg[reg - 0x30] = d;
		break;
	case 0x38: c.indLevel = d; break;
	case 0x39: c.level = d; break;
	case 0x3a: c.panL = d; break;
	case 0x3b: c.panR = d; break;
	case 0x3c: c.assign[0] = d; break;
	case 0x3d: c.assign[1] = d; break;
	default: break;
	}
}

void Tg::write(uint8_t reg, uint8_t d)
{
	reg &= 0x3f;
	m_reg[reg] = d;
	switch (reg) {
	case 0x02: case 0x03: { // key on
		const int base = reg == 0x02 ? 8 : 0;
		for (int b = 0; b < 8; ++b)
			if (d & (1 << b))
				keyOn(m_ch[base + b]);
		return;
	}
	case 0x06: case 0x07: { // key off: damp
		const int base = reg == 0x06 ? 8 : 0;
		for (int b = 0; b < 8; ++b)
			if ((d & (1 << b)) && m_ch[base + b].egPhase != 0)
				m_ch[base + b].egPhase = 3;
		return;
	}
	case 0x0b: m_readMode = d; return;
	case 0x0e: m_select = uint16_t((m_select & 0x00ff) | (d << 8)); return;
	case 0x0f: m_select = uint16_t((m_select & 0xff00) | d); return;
	case 0x3e: m_stereoEnable = uint16_t((m_stereoEnable & 0x00ff) | (d << 8)); return;
	case 0x3f: m_stereoEnable = uint16_t((m_stereoEnable & 0xff00) | d); return;
	case 0x21: return; // the filter stage index
	default: break;
	}
	if (m_readMode && reg >= 0x15 && reg <= 0x17)
		return; // the wave-memory read address (read())
	if (reg < 0x10)
		return; // C0/C1, C4/C5, C8-CA: kept, no effect modelled
	for (int ch = 0; ch < kChannels; ++ch)
		if (m_select & (1 << ch))
			perChannel(reg, d, m_ch[ch]);
}

uint8_t Tg::read(uint8_t reg)
{
	reg &= 0x3f;
	if ((reg == 0x02 || reg == 0x03) && m_readMode) {
		const uint32_t a = (uint32_t(m_reg[0x15]) << 16) | (uint32_t(m_reg[0x16]) << 8) | m_reg[0x17];
		uint16_t w = 0xffff; // card space with no card: the bus floats high
		if (a < 0x100000 && m_wave && m_wave->size() >= 0x200000)
			w = uint16_t(((*m_wave)[a * 2] << 8) | (*m_wave)[a * 2 + 1]);
		return reg == 0x02 ? uint8_t(w >> 8) : uint8_t(w);
	}
	return 0;
}

float Tg::sample(uint32_t a) const
{
	if (a >= 0x100000 || !m_wave || m_wave->size() < 0x200000)
		return 0.0f;
	const uint8_t *p = m_wave->data() + a * 2;
	return float(int16_t(uint16_t((p[0] << 8) | p[1]))) * (1.0f / 32768.0f);
}

bool Tg::silent() const
{
	for (const auto &c : m_ch) {
		if (c.egPhase == 0 || c.env <= 1e-5f)
			continue;
		if (!c.parked && c.playing)
			return false;
		for (float z : c.z)
			if (std::fabs(z) > 1e-7f)
				return false;
	}
	return true;
}

int Tg::activeChannels() const
{
	int n = 0;
	for (const auto &c : m_ch)
		n += c.egPhase != 0;
	return n;
}

void Tg::frame(float out[kOutputs])
{
	if (!(m_fitUsed == fit))
		updateRates();
	const Float13Table &g13 = float13();
	float l = 0, r = 0, i1 = 0, i2 = 0;
	for (int ch = 0; ch < kChannels; ++ch) {
		Channel &c = m_ch[ch];
		if (c.egPhase == 0)
			continue;
		// envelope
		switch (c.egPhase) {
		case 1:
			c.env += m_attackPerFrame[c.eg[0] & 0x7f];
			if (c.env >= 1.0f) {
				c.env = 1.0f;
				c.egPhase = 2;
			}
			break;
		case 2:
			c.env *= m_decayPerFrame[c.eg[3] & 0x3f];
			if (c.env < 1.5e-5f) { // -96 dB
				c.env = 0;
				c.egPhase = 0;
			}
			break;
		case 3:
			c.env *= m_dampPerFrame;
			if (c.env < 1.5e-5f) {
				c.env = 0;
				c.egPhase = 0;
			}
			break;
		}
		if (c.egPhase == 0)
			continue;
		// the wave
		float s = 0;
		if (c.playing) {
			const uint32_t len = c.loopEnd > c.loopStart ? c.loopEnd - c.loopStart : 0;
			const float f = c.frac * (1.0f / 4096.0f);
			if (!c.reverse) {
				uint32_t n = c.pos + 1;
				if (n > c.loopEnd && len)
					n -= len;
				const float s0 = sample(c.pos), s1 = sample(n);
				s = m_fitUsed.interpolate ? s0 + (s1 - s0) * f : s0;
				const uint32_t acc = uint32_t(c.frac) + c.pitch;
				c.frac = uint16_t(acc & 0xfff);
				c.pos += acc >> 12;
				if (c.pos > c.loopEnd) {
					if (len) {
						while (c.pos > c.loopEnd)
							c.pos -= len;
						if (!c.parked && len <= 64) {
							bool zero = true;
							for (uint32_t a = c.loopStart; a <= c.loopEnd && zero; ++a)
								zero = sample(a) == 0.0f;
							c.parked = zero;
						}
					} else
						c.playing = false;
				}
			} else {
				const uint32_t first = uint32_t(c.start) << 8;
				const float s0 = sample(c.pos), s1 = c.pos > first ? sample(c.pos - 1) : 0.0f;
				s = m_fitUsed.interpolate ? s0 + (s1 - s0) * f : s0;
				const uint32_t acc = uint32_t(c.frac) + c.pitch;
				c.frac = uint16_t(acc & 0xfff);
				const uint32_t step = acc >> 12;
				if (c.pos < first + step)
					c.playing = false;
				else
					c.pos -= step;
			}
		}
		// the filter: up to four one-pole stages; with resonance, the low-pass ones as a ladder
		const int target = c.cutoffTarget & 0x1fff;
		if (c.fRate && c.cutCode != float(target)) {
			const float step = m_sweepPerFrame[c.fRate & 0x3f];
			if (c.cutCode < target)
				c.cutCode = std::min(c.cutCode + step, float(target));
			else
				c.cutCode = std::max(c.cutCode - step, float(target));
		}
		const int code = int(c.cutCode) & 0x1fff;
		const uint8_t m0 = c.fMode[0], m1 = c.fMode[1], m2 = c.fMode[2], m3 = c.fMode[3];
		if (m0 | m1 | m2 | m3) {
			const float g = g13.g[code];
			// high-pass stages at unity gain at Nyquist: (1 - G/2)(1 - z^-1) / (1 - (1 - G) z^-1), whose
			// -3 dB points match the firmware's HPF display table
			const float hpGain = 1 - 0.5f * g;
			const bool lowPass = m0 == 0x11 || m1 == 0x11 || m2 == 0x11 || m3 == 0x11;
			const uint32_t rc = !lowPass || (c.fPage & 0x04) ? 0 : ((uint32_t(c.fCtl[0]) << 8) | c.fCtl[2]) & 0x1fff;
			float x = s;
			if (!rc) {
				for (int k = 0; k < 4; ++k) {
					const uint8_t m = c.fMode[k];
					if (m != 0x11 && m != 0x13)
						continue;
					const float d = x - c.z[k];
					c.z[k] += g * d;
					x = m == 0x11 ? c.z[k] : hpGain * d;
				}
			} else {
				// resonance (low-pass only, the owner's manual): the low-pass stages as trapezoidal
				// one-poles under zero-delay feedback, their cutoff the stage's -3 dB point unwarped,
				// so the peak sits 8 % under it at 8 kHz, as on the unit's hat (demo song 1); the
				// feedback kept under 4, where the ladder runs away
				const float fb = float(std::min(fit.resonanceGain * tgFloat13(rc), 3.99));
				const float gt = g13.ladder[code];
				float G = 1, S = 0;
				for (int k = 0; k < 4; ++k)
					if (c.fMode[k] == 0x11) {
						S = gt * S + (1 - gt) * c.z[k];
						G *= gt;
					}
				x = (x - fb * S) / (1 + fb * G);
				for (int k = 0; k < 4; ++k) {
					if (c.fMode[k] == 0x11) {
						const float v = (x - c.z[k]) * gt;
						x = v + c.z[k];
						c.z[k] = x + v;
					}
				}
				for (int k = 0; k < 4; ++k) {
					if (c.fMode[k] == 0x13) {
						const float d = x - c.z[k];
						c.z[k] += g * d;
						x = hpGain * d;
					}
				}
			}
			s = x;
		}
		// attack 64 (the firmware writes no more): for 20.5 ms the voice 2.65 dB over the level it then
		// holds or decays from, falling to it over 2.6 ms; on every such voice of the demo songs and
		// presets, and on none with attack 63 or lower (docs/improvements.md)
		float lift = 1.0f;
		if (c.sinceOn < m_lift.size()) {
			if ((c.eg[0] & 0x7f) >= 0x40)
				lift = m_lift[c.sinceOn];
			++c.sinceOn;
		}
		if (soloWave && (uint32_t(c.start) << 8) != soloWave)
			continue;
		float v = s * c.env * lift * m_db2lin[c.level];
		if (insert)
			v = insert->run(ch, v);
		if (m_stereoEnable & (1 << ch)) {
			if (c.panL)
				l += v * m_db2lin[c.panL];
			if (c.panR)
				r += v * m_db2lin[c.panR];
		}
		const uint8_t as = c.assign[0] | c.assign[1];
		if (as & 0x22) {
			const float vi = v * m_db2lin[c.indLevel];
			if (as & 0x20)
				i1 += vi;
			if (as & 0x02)
				i2 += vi;
		}
	}
	const float k = float(fit.mixGain);
	out[0] = std::clamp(l * k, -1.0f, 1.0f);
	out[1] = std::clamp(r * k, -1.0f, 1.0f);
	out[2] = std::clamp(i1 * k, -1.0f, 1.0f);
	out[3] = std::clamp(i2 * k, -1.0f, 1.0f);
}

void Tg::save(State &s) const
{
	std::memset(&s, 0, sizeof(s));
	std::memcpy(s.reg, m_reg, sizeof(m_reg));
	s.select = m_select;
	s.stereoEnable = m_stereoEnable;
	s.readMode = m_readMode;
	s.keyOns = m_keyOns;
	for (int i = 0; i < kChannels; ++i)
		s.ch[i] = m_ch[i];
}

void Tg::load(const State &s, bool ages)
{
	std::memcpy(m_reg, s.reg, sizeof(m_reg));
	m_select = s.select;
	m_stereoEnable = s.stereoEnable;
	m_readMode = s.readMode;
	m_keyOns = s.keyOns;
	for (int i = 0; i < kChannels; ++i) {
		m_ch[i] = s.ch[i];
		if (!ages)
			m_ch[i].sinceOn = 0xffff; // not kept then: those bytes were padding
	}
}

} // namespace ry30
