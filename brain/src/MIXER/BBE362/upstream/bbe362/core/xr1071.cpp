#include "xr1071.h"

#include <cmath>
#include <initializer_list>

namespace bbe362 {

void Channel::prepare(double rate)
{
	m_rate = rate;
	m_in.set(1.0 / (2 * kPi * (kR6 + kRin) * kC21), rate);
	m_lp.set(1.0 / (2 * kPi * kRlp * kC17), rate);
	m_hp.set(1.0 / (2 * kPi * kRhp * kC15), rate);
	m_vc.set(1.0 / (2 * kPi * kRv * kC13), rate);
	m_sum.set(1.0 / (2 * kPi * kRf * kC11), rate);
	m_outc.set(1.0 / (2 * kPi * (kR4 + kR14) * kC9), rate);
	m_att = 1.0 - std::exp(-1.0 / (kAttackS * rate));
	m_rel = std::exp(-1.0 / (kReleaseTau * rate));
	// White noise of density e (V/sqrt(Hz)) at this rate: a sample's sigma is e * sqrt(rate / 2).
	const double band = std::sqrt(rate / 2);
	m_sigBuf = kNoiseBuffer * band;
	m_sigBbe = kNoiseBbe * band;
	m_sigBass = kNoiseBass * band;
}

void Channel::setCalibration(const Calibration &c)
{
	m_gain = std::pow(10.0, c.chipGainDb / 20);
}

void Channel::reset()
{
	for (auto *f : {&m_in, &m_lp, &m_hp, &m_vc, &m_outc})
		f->s = 0;
	m_sum.reset();
	m_env = m_vca = m_out = 0;
}

} // namespace bbe362
