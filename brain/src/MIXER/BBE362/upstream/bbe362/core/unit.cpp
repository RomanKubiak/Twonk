#include "unit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace bbe362 {

namespace {
// The switches' share of the bypass path at pin 16's voltage (rails: VEE's share of -12 V).
double mixAt(double v16, double rails)
{
	const double d = v16 - (-kRail * rails + 1.4);
	if (d <= -1.0)
		return 0.0;
	if (d >= 1.0)
		return 1.0;
	return 1.0 / (1.0 + std::exp(-d / kBypassWidth));
}
} // namespace

void Unit::prepare(double hostRate, int oversample)
{
	m_hostRate = hostRate;
	m_dt = 1.0 / hostRate;
	m_factor = oversample;
	for (int ch = 0; ch < kChannels; ++ch) {
		m_os[size_t(ch)].prepare(hostRate, oversample, 20000);
		m_ch[size_t(ch)].prepare(hostRate * oversample);
		m_idle[size_t(ch)].prepare(hostRate);
	}
	applyControls();
	setCalibration(m_cal);
	reset();
}

void Unit::applyControls()
{
	for (auto *set : {&m_ch, &m_idle})
		for (auto &c : *set) {
			c.setLo(m_controls.lo);
			c.setDef(m_controls.process);
		}
}

void Unit::setControls(const Controls &c)
{
	m_controls = c;
	applyControls();
}

void Unit::setCalibration(const Calibration &c)
{
	m_cal = c;
	for (auto *set : {&m_ch, &m_idle})
		for (auto &ch : *set)
			ch.setCalibration(c);
}

void Unit::setSeed(uint64_t base)
{
	for (int ch = 0; ch < kChannels; ++ch) {
		m_ch[size_t(ch)].setSeed(base * 4 + uint64_t(ch));
		m_idle[size_t(ch)].setSeed(base * 4 + 2 + uint64_t(ch));
	}
}

void Unit::setHiss(bool on)
{
	for (auto *set : {&m_ch, &m_idle})
		for (auto &c : *set)
			c.setHiss(on);
}

void Unit::reset()
{
	for (int ch = 0; ch < kChannels; ++ch) {
		m_ch[size_t(ch)].reset();
		m_idle[size_t(ch)].reset();
		m_os[size_t(ch)].reset();
	}
	m_power = true;
	m_rails = 1;
	m_offFor = 0;
	// pin 16 at rest: at VEE with FUNCTION in, where R1's current meets the sink's with it out
	m_v16 = m_controls.in ? -kRail : kRail - kSink * kR1;
	m_mix = mixAt(m_v16, 1);
	m_vb = {};
	m_clipLed = {};
	m_inGain = m_inTarget;
}

void Unit::powerOn()
{
	if (m_power)
		return;
	m_power = true;
	m_offFor = 0;
	if (m_rails == 0) {
		// From cold: the capacitors discharged, C8 too.
		for (int ch = 0; ch < kChannels; ++ch) {
			m_ch[size_t(ch)].reset();
			m_idle[size_t(ch)].reset();
			m_os[size_t(ch)].reset();
		}
		m_v16 = 0;
		m_vb = {};
	}
}

void Unit::powerOff()
{
	if (!m_power)
		return;
	m_power = false;
	m_offFor = 0;
}

void Unit::setOff()
{
	m_power = false;
	m_rails = 0;
	m_offFor = kHoldS;
	m_v16 = 0;
	m_mix = 1;
	m_vb = {};
	m_clipLed = {};
}

// One host sample of what the channels share: the supply and pin 16.
void Unit::stepShared()
{
	if (m_power) {
		m_rails = std::min(1.0, m_rails + m_dt / kRiseS);
	} else if ((m_offFor += m_dt) > kHoldS) {
		m_rails = std::max(0.0, m_rails - m_dt / kFallS);
	}
	// Pin 16: R1 from V+ with FUNCTION out, the sink to VEE (it stops as the pin reaches VEE).
	const double vee = -kRail * m_rails, vcc = kRail * m_rails;
	const double in = m_controls.in ? 0.0 : (vcc - m_v16) / kR1;
	const double sink = kSink * std::clamp((m_v16 - vee) / 0.2, 0.0, 1.0) * (m_rails > 0 ? 1.0 : 0.0);
	m_v16 += (in - sink) / kC8 * m_dt;
	m_mix = mixAt(m_v16, m_rails);
}

// One host sample of a CLIP circuit: pin 15 through R9 and D13 into C33 and R11, Q1 (MPS-A14, a
// Darlington) following C33 into the LED, R13 2.2k on its collector. As the 362XL builds it: the
// 1993 drawing's C35 in series has no DC return, so it would charge to the first peak and hold the
// LED dark (docs/research.md, "CLIP").
void Unit::stepClip(int ch, double pin15Peak)
{
	double &vb = m_vb[size_t(ch)];
	const double drive = pin15Peak - 0.6 - vb;
	const double i = (drive > 0 ? drive / 10e3 : 0.0) - vb / 100e3;
	vb += i / 1e-6 * m_dt;
	// A red LED, 1 mA at 1.75 V and 52 mV a factor of e, to R13's limit.
	const double ve = vb - 1.2;
	constexpr double kMax = (kRail - 0.9 - 1.82) / 2.2e3;
	const double led = ve < 1.4 ? 0.0 : 1e-3 * std::exp((ve - 1.75) / 0.052);
	m_clipLed[size_t(ch)] = m_rails > 0.5 ? std::min(1.0, led / kMax) : 0.0;
}

void Unit::process(float *const *io, int channels, int n)
{
	channels = std::min(channels, kChannels);
	double up[8];
	for (int i = 0; i < n; ++i) {
		stepShared();
		if (m_inGain != m_inTarget)
			m_inGain = std::abs(m_inTarget - m_inGain) < 1e-6 ? m_inTarget : m_inGain + (m_inTarget - m_inGain) * 0.002;
		for (int ch = 0; ch < channels; ++ch) {
			auto &c = m_ch[size_t(ch)];
			float x = io[ch][i];
			if (!std::isfinite(x))
				x = 0; // the host's NaN or infinity as silence
			m_os[size_t(ch)].up(double(x) * m_inGain * m_vfs, up);
			double peak = 0;
			for (int k = 0; k < m_factor; ++k) {
				up[k] = c.process(up[k], m_mix) * m_rails;
				peak = std::max(peak, c.chipOut());
			}
			io[ch][i] = float(m_os[size_t(ch)].down(up) / m_vfs);
			stepClip(ch, peak);
		}
	}
	if (m_rails == 0) {
		// Dead: the capacitors drained, nothing comes out.
		for (int ch = 0; ch < channels; ++ch) {
			m_ch[size_t(ch)].reset();
			m_os[size_t(ch)].reset();
			std::fill(io[ch], io[ch] + n, 0.0f);
		}
	}
}

void Unit::idle(float *const *out, int channels, int n)
{
	channels = std::min(channels, kChannels);
	for (int i = 0; i < n; ++i) {
		stepShared();
		for (int ch = 0; ch < channels; ++ch) {
			out[ch][i] = float(m_idle[size_t(ch)].process(0.0, m_mix) * m_rails / m_vfs);
			stepClip(ch, 0.0);
		}
	}
	for (int ch = 0; ch < channels; ++ch)
		m_ch[size_t(ch)].decay(n * m_dt);
	m_inGain = m_inTarget; // asleep there is no input to scale: INPUT lands where it was going
}

bool Unit::restful(int channels) const
{
	for (int ch = 0; ch < std::min(channels, kChannels); ++ch)
		if (Channel::lawOf(m_ch[size_t(ch)].detector()) > 0 || m_clipLed[size_t(ch)] > 0)
			return false;
	return true;
}

} // namespace bbe362
