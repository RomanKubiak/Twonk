#include "machine.h"

#include <cmath>

namespace korgm1 {

namespace {
// The DACs' full scale (the MDE's 1.0) is 0 dBFS (the level: docs/improvements.md, "Level").
constexpr float kOutputGain = 1.0f;
}

Machine::Machine(std::vector<uint8_t> os, std::vector<int16_t> pcm, std::vector<uint8_t> tables)
	: m_board(std::move(os))
{
	m_board.setSoundRoms(std::move(pcm), std::move(tables));
	m_midiOut.reserve(4096);
	m_midiOutTaken.reserve(4096);
	setModel(m_board.model());
}

void Machine::setModel(int model)
{
	m_board.setModel(model);
	for (int c = 0; c < 4; ++c)
		m_dac[c] = DacBoard(model >= 2 ? DacBoard::slotOf(c) : 0.0);
}

void Machine::boot()
{
	m_board.powerOn();
	// the OS's start-up: RAM check, the chips' set-up, the boot screen, then the Program screen
	for (int i = 0; i < int(2.6 * kOutputRate); i++)
	{
		float o[4];
		m_board.sampleOut(o);
	}
}

void Machine::prepare(double hostRate)
{
	m_hostRate = hostRate;
	m_rsL = std::make_unique<Resampler>(kDacRate, hostRate, 0.9, 48);
	m_rsR = std::make_unique<Resampler>(kDacRate, hostRate, 0.9, 48);
	m_rs3 = std::make_unique<Resampler>(kDacRate, hostRate, 0.9, 48);
	m_rs4 = std::make_unique<Resampler>(kDacRate, hostRate, 0.9, 48);
	m_outL.clear();
	m_outR.clear();
	m_out3.clear();
	m_out4.clear();
	m_extra = false;
	for (auto &d : m_dac)
		d.reset();
}

double Machine::latencySamples() const
{
	return m_rsL ? (m_rsL->latencyInput() + DacBoard::kDelay) * m_hostRate / kDacRate : 0.0;
}

void Machine::step()
{
	// MIDI arrives at 31,250 baud: a byte every 320 us, ten output samples
	if (++m_midiPhase >= 10)
	{
		m_midiPhase = 0;
		if (m_midiCount > 0 && !m_board.cpu().scu.rx_busy())
		{
			m_board.midiIn(m_midi[m_midiHead]);
			m_midiHead = (m_midiHead + 1) & (kMidiQueue - 1);
			--m_midiCount;
		}
	}
	float o[4];
	m_board.sampleOut(o);
	for (const uint8_t b : m_board.takeMidiOut())
		m_midiOut.push_back({std::min(int(m_outL.size()), std::max(0, m_blockN - 1)), b});
	if (m_idleSleep && !m_board.asleep())
	{
		constexpr float kSilence = 1e-6f;   // -120 dB re the MDE's full scale
		if (std::abs(o[0]) < kSilence && std::abs(o[1]) < kSilence && m_board.voicesSilent())
		{
			if (++m_quiet >= int(0.1 * kOutputRate))
			{
				m_quiet = 0;
				if (m_board.effectPeak() < kSilence)
					m_board.setAsleep(true);
			}
		}
		else
			m_quiet = 0;
	}
	// the converter and the DAC board (dac.h), MASTER VOLUME (taken as an analog pot after the
	// converter), the host's rate
	const int outs = m_extra ? 4 : 2;
	Resampler *rs[4] = {m_rsL.get(), m_rsR.get(), m_rs3.get(), m_rs4.get()};
	std::vector<float> *dst[4] = {&m_outL, &m_outR, &m_out3, &m_out4};
	for (int c = 0; c < outs; ++c)
	{
		float d[2];
		m_dac[c].push(DacBoard::convert(o[c]) * kOutputGain * m_volume, d);
		if (m_board.muted())
			d[0] = d[1] = 0;
		rs[c]->push(d[0], *dst[c]);
		rs[c]->push(d[1], *dst[c]);
	}
}

void Machine::process(float *left, float *right, int n, float *out3, float *out4)
{
	if (!m_rsL)
		prepare(m_hostRate);
	const bool extra = out3 != nullptr || out4 != nullptr;
	if (extra && !m_extra)
	{
		// outputs 3/4 from now on: their resamplers start from silence, level with outputs 1/2
		m_rs3 = std::make_unique<Resampler>(kDacRate, m_hostRate, 0.9, 48);
		m_rs4 = std::make_unique<Resampler>(kDacRate, m_hostRate, 0.9, 48);
		m_out3.assign(m_outL.size(), 0.0f);
		m_out4.assign(m_outL.size(), 0.0f);
		m_dac[2].reset();
		m_dac[3].reset();
	}
	m_extra = extra;
	m_blockN = n;
	while (int(m_outL.size()) < n)
		step();
	for (int i = 0; i < n; i++)
	{
		left[i] = m_outL[size_t(i)];
		right[i] = m_outR[size_t(i)];
	}
	m_outL.erase(m_outL.begin(), m_outL.begin() + n);
	m_outR.erase(m_outR.begin(), m_outR.begin() + n);
	if (m_extra)
	{
		for (int i = 0; i < n; i++)
		{
			if (out3 != nullptr)
				out3[i] = m_out3[size_t(i)];
			if (out4 != nullptr)
				out4[i] = m_out4[size_t(i)];
		}
		m_out3.erase(m_out3.begin(), m_out3.begin() + n);
		m_out4.erase(m_out4.begin(), m_out4.begin() + n);
	}
}

} // namespace korgm1
