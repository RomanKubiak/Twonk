#include "machine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ry30 {

namespace {
constexpr int kSleepFrames = int(0.1 * Machine::kFrameRate); // 100 ms quiet before sleeping
constexpr uint8_t kMachineTag[4] = {'R', 'Y', 'M', 1};
// the tag, asleep, powered, the resampler's phase, the analog filters, the DAC steps not yet read
constexpr size_t kTrailer = 4 + 2 + sizeof(Resampler::Phase) + sizeof(Analog::State) + sizeof(float) * kAnalogOversample * Machine::kOutputs + 4;
} // namespace

Machine::Machine(std::vector<uint8_t> rom, std::vector<uint8_t> wave)
{
	m_board = std::make_unique<Board>(std::move(rom), std::move(wave));
	m_resampler.prepare(kNativeRate, m_rate, kOutputs);
	m_hiss.prepare(m_rate, kHissRms);
}

void Machine::prepare(double hostRate)
{
	m_rate = hostRate;
	m_resampler.prepare(kNativeRate, hostRate, kOutputs);
	m_hiss.prepare(hostRate, kHissRms);
	m_stepRead = kAnalogOversample;
}

void Machine::powerOn()
{
	m_powered = true;
	m_board->powerOn();
	m_analog.reset();
	m_resampler.reset();
	m_stepRead = kAnalogOversample;
	m_asleep = false;
	m_quietFrames = 0;
}

void Machine::powerOff()
{
	m_powered = false;
	m_analog.reset();
	m_resampler.reset();
	m_stepRead = kAnalogOversample;
}

void Machine::wake()
{
	m_asleep = false;
	m_quietFrames = 0;
}

void Machine::runFrame()
{
	float tg[kOutputs];
	m_board->runFrame(tg);
	const uint32_t ons = m_board->tg().keyOns();
	const bool busy = !m_board->tg().silent() || ons != m_lastKeyOns;
	m_lastKeyOns = ons;
	if (m_asleep && busy)
		wake();
	if (!m_asleep) {
		m_analog.frame(tg, m_steps, m_want[2] || m_want[3] ? kOutputs : 2);
		m_quietFrames = busy ? 0 : m_quietFrames + 1;
		if (m_quietFrames > kSleepFrames && m_analog.steady(1e-7)) {
			// settled at rest: silence becomes exact zeros (the hiss goes on on top)
			m_asleep = true;
			m_analog.reset();
			m_resampler.setPhase(m_resampler.phase());
		}
	}
	if (m_asleep)
		std::memset(m_steps, 0, sizeof(m_steps));
	m_stepRead = 0;
}

void Machine::render(float *const out[kOutputs], int n)
{
	for (int k = 0; k < kOutputs; ++k)
		m_want[size_t(k)] = out[k] != nullptr;
	const float scale = float(1.0 / kVoltsFullScale);
	const float vol = float(m_analog.volume());
	float hiss[kOutputs]{};
	for (int i = 0; i < n; ++i) {
		if (!m_powered) {
			for (int k = 0; k < kOutputs; ++k)
				if (out[k])
					out[k][i] = 0;
			continue;
		}
		bool due = false;
		while (!due) {
			if (m_stepRead >= kAnalogOversample)
				runFrame();
			due = m_resampler.push(m_steps[m_stepRead++], m_outFrame.data(), m_want.data(), m_asleep);
		}
		if (m_hissOn)
			m_hiss.sample(hiss);
		for (int k = 0; k < kOutputs; ++k)
			if (out[k]) {
				const float v = m_asleep ? 0.0f : m_outFrame[size_t(k)];
				out[k][i] = (v * (k < 2 ? vol : 1.0f) + hiss[k]) * scale;
			}
	}
}

void Machine::renderNative(float *const out[kOutputs], int frames)
{
	const float scale = float(1.0 / kVoltsFullScale);
	const float vol = float(m_analog.volume());
	for (int f = 0; f < frames; ++f) {
		if (!m_powered) {
			for (int k = 0; k < kOutputs; ++k)
				if (out[k])
					std::fill(out[k] + f * kAnalogOversample, out[k] + (f + 1) * kAnalogOversample, 0.0f);
			continue;
		}
		runFrame();
		m_stepRead = kAnalogOversample;
		for (int s = 0; s < kAnalogOversample; ++s)
			for (int k = 0; k < kOutputs; ++k)
				if (out[k])
					out[k][f * kAnalogOversample + s] = m_steps[s][k] * scale * (k < 2 ? vol : 1.0f);
	}
}

// The board's state, then the machine's: asleep or not, powered, the resampler's phase while
// asleep, so a restored unit runs on sample for sample.
std::vector<uint8_t> Machine::saveState() const
{
	std::vector<uint8_t> v;
	saveState(v);
	return v;
}

void Machine::saveState(std::vector<uint8_t> &v) const
{
	m_board->saveState(v); // clears v first
	v.insert(v.end(), kMachineTag, kMachineTag + 4);
	v.push_back(m_asleep ? 1 : 0);
	v.push_back(m_powered ? 1 : 0);
	const auto ph = m_resampler.phase();
	const auto *p = reinterpret_cast<const uint8_t *>(&ph);
	v.insert(v.end(), p, p + sizeof(ph));
	Analog::State an{};
	m_analog.save(an);
	p = reinterpret_cast<const uint8_t *>(&an);
	v.insert(v.end(), p, p + sizeof(an));
	p = reinterpret_cast<const uint8_t *>(m_steps);
	v.insert(v.end(), p, p + sizeof(m_steps));
	const int32_t read = m_stepRead;
	p = reinterpret_cast<const uint8_t *>(&read);
	v.insert(v.end(), p, p + sizeof(read));
}

size_t Machine::stateSize() { return Board::stateSize() + kTrailer; }

bool Machine::loadState(const std::vector<uint8_t> &state)
{
	const size_t boardSize = Board::stateSize();
	if (state.size() != boardSize + kTrailer || std::memcmp(state.data() + boardSize, kMachineTag, 4) != 0)
		return false;
	if (!m_board->loadState(state.data(), boardSize))
		return false;
	const bool asleep = state[boardSize + 4] != 0;
	m_powered = state[boardSize + 5] != 0;
	size_t at = boardSize + 6;
	Resampler::Phase ph{};
	std::memcpy(&ph, state.data() + at, sizeof(ph));
	at += sizeof(ph);
	Analog::State an{};
	std::memcpy(&an, state.data() + at, sizeof(an));
	at += sizeof(an);
	std::memcpy(m_steps, state.data() + at, sizeof(m_steps));
	at += sizeof(m_steps);
	int32_t read = 0;
	std::memcpy(&read, state.data() + at, sizeof(read));
	m_analog.load(an);
	m_resampler.reset();
	m_resampler.setPhase(ph); // the same output instants as before (its history starts empty)
	m_stepRead = std::clamp(int(read), 0, kAnalogOversample);
	m_asleep = asleep;
	m_quietFrames = 0;
	m_lastKeyOns = m_board->tg().keyOns();
	return true;
}

std::vector<uint8_t> Machine::factoryState(const std::vector<uint8_t> &rom, const std::vector<uint8_t> &wave)
{
	Machine m(rom, wave);
	auto &b = m.board();
	if (!b.hasProgram())
		return {};
	auto run = [&](double s) { b.runFrames(int(s * kFrameRate)); };
	std::fill(b.ram().begin(), b.ram().end(), uint8_t(0xff)); // a new battery: nothing the firmware knows
	b.setKey(kNum6, true);
	b.setKey(kStop, true);
	m.powerOn();
	run(2.5);
	b.setKey(kNum6, false);
	b.setKey(kStop, false);
	run(0.3);
	b.setKey(kEnter, true); // YES
	run(0.3);
	b.setKey(kEnter, false);
	run(3.0);
	return m.saveState();
}

bool Machine::loadRam(const std::vector<uint8_t> &ram)
{
	if (ram.size() != kRamSize)
		return false;
	std::copy(ram.begin(), ram.end(), m_board->ram().begin());
	powerOn();
	return true;
}

} // namespace ry30
