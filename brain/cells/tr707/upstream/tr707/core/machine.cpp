#include "machine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tr707 {

namespace {
constexpr int kSleepSlots = int(0.1 * kSlotRate); // 100 ms quiet before sleeping
constexpr uint8_t kMachineTag[4] = {'T', '7', 'M', 1};
constexpr float kSettleVolts = 1e-6f;
} // namespace

Machine::Machine(std::vector<uint8_t> program, std::vector<uint8_t> voices, std::vector<uint8_t> crash, std::vector<uint8_t> ride)
{
	m_board = std::make_unique<Board>(std::move(program), std::move(voices), std::move(crash), std::move(ride));
	m_want.fill(true);
	prepare(m_rate);
}

void Machine::prepare(double hostRate)
{
	m_rate = hostRate;
	m_voices.prepare(slotRate());
	m_resampler.prepare(slotRate(), hostRate, kOutputs);
	m_slotsPerSample = slotRate() / hostRate;
	m_slotAcc = 0;
}

void Machine::setMacClockRatio(double ratio)
{
	ratio = std::clamp(ratio, 0.95, 1.05);
	if (ratio == m_macRatio)
		return;
	m_macRatio = ratio;
	m_board->setMacClockRatio(ratio);
	prepare(m_rate);
}

void Machine::powerOn()
{
	m_powered = true;
	m_board->powerOn();
	m_voices.reset();
	m_resampler.reset();
	m_asleep = false;
	m_quietSlots = 0;
	m_slotAcc = 0;
}

void Machine::powerOff()
{
	m_powered = false;
	m_voices.reset();
	m_resampler.reset();
}

void Machine::wake()
{
	if (m_asleep)
		m_resampler.reset();
	m_asleep = false;
	m_quietSlots = 0;
}

// The firmware's default note map: the trigger line and the voice select bits it sets.
namespace {
struct NoteMap {
	int trigger;    // Trigger enum, -1 none
	uint8_t set;    // select bits set
	uint8_t clear;  // select bits cleared
};
NoteMap noteMap(uint8_t note)
{
	switch (note) {
	case 35: return {kTrigBass, 0, 0x01};
	case 36: return {kTrigBass, 0x01, 0};
	case 37: return {kTrigRim, 0, 0x40};
	case 38: return {kTrigSnare, 0, 0x02};
	case 39: return {kTrigClap, 0, 0x80};
	case 40: return {kTrigSnare, 0x02, 0};
	case 41: case 43: return {kTrigLowTom, 0, 0};
	case 42: case 44: return {kTrigHiHat, 0x20, 0};
	case 45: case 47: return {kTrigMidTom, 0, 0};
	case 46: return {kTrigHiHat, 0, 0x20};
	case 48: case 50: return {kTrigHiTom, 0, 0};
	case 49: return {kTrigCrash, 0, 0};
	case 51: return {kTrigRide, 0, 0};
	case 54: return {kTrigClap, 0x80, 0};
	case 56: return {kTrigRim, 0x40, 0};
	default: return {-1, 0, 0};
	}
}
constexpr int kPulseSlots = int(1.3e-3 * kSlotRate); // the firmware's trigger pulse, about 1.3 ms
} // namespace

int Machine::triggerOf(uint8_t note)
{
	return noteMap(note).trigger;
}

void Machine::voiceNote(uint8_t note, uint8_t velocity)
{
	const NoteMap m = noteMap(note);
	if (m.trigger < 0 || velocity == 0)
		return;
	m_select = uint8_t((m_select | m.set) & ~m.clear);
	// the accent CV as the firmware sets it from the velocity (0x7f -> 0x3f)
	m_pulseTriggers = uint16_t(m_pulseTriggers & ~(1 << m.trigger));
	m_pulseSlots = kPulseSlots;
	m_board->setLatches(m_pulseTriggers, uint8_t(velocity >> 1), m_select);
}

void Machine::midiIn(uint8_t byte)
{
	if (m_board->hasProgram()) {
		m_board->midiIn(byte);
		return;
	}
	if (byte >= 0xf8)
		return; // real time
	if (byte & 0x80) {
		m_midiStatus = byte < 0xf0 ? byte : 0;
		m_midiCount = 0;
		return;
	}
	if (!m_midiStatus)
		return;
	m_midiData[m_midiCount++] = byte;
	const uint8_t kind = m_midiStatus & 0xf0;
	const int need = (kind == 0xc0 || kind == 0xd0) ? 1 : 2;
	if (m_midiCount < need)
		return;
	m_midiCount = 0;
	if (kind == 0x90) // any channel, as a new instance's firmware (OMNI ON)
		voiceNote(m_midiData[0], m_midiData[1]);
}

void Machine::runSlot(float frame[kOutputs])
{
	if (m_pulseSlots > 0 && --m_pulseSlots == 0) {
		m_pulseTriggers = 0x3ff;
		m_board->setLatches(0x3ff, 0, m_select);
	}
	m_board->runSlot(m_slot);
	const bool busy = m_slot.triggers != 0x3ff;
	if (m_asleep && busy)
		wake();
	if (m_asleep)
		return;
	float l, r;
	m_voices.slot(m_slot, frame + 2, l, r);
	frame[0] = l;
	frame[1] = r;
	m_quietSlots = busy ? 0 : m_quietSlots + 1;
	if (m_quietSlots > kSleepSlots && (m_quietSlots & 255) == 0 && m_board->soundIdle() && m_voices.settled(kSettleVolts))
		m_asleep = true; // settled at rest: silence becomes exact zeros
}

void Machine::render(float *const out[kOutputs], int n)
{
	for (int k = 0; k < kOutputs; ++k)
		m_want[size_t(k)] = out[k] != nullptr;
	const float scale = float(1.0 / kVoltsFullScale);
	float frame[kOutputs]{};
	for (int i = 0; i < n; ++i) {
		if (!m_powered) {
			for (int k = 0; k < kOutputs; ++k)
				if (out[k])
					out[k][i] = 0;
			continue;
		}
		if (m_asleep) {
			// the board at its pace, the outputs silent, until a trigger wakes the voices
			m_slotAcc += m_slotsPerSample;
			while (m_slotAcc >= 1.0 && m_asleep) {
				m_slotAcc -= 1.0;
				runSlot(frame);
			}
			if (m_asleep) {
				for (int k = 0; k < kOutputs; ++k)
					if (out[k])
						out[k][i] = 0;
				continue;
			}
			// woken mid-sample: the slots it owes this sample go through the resampler below
		}
		bool due = false;
		while (!due) {
			runSlot(frame);
			due = m_resampler.push(frame, m_outFrame.data(), m_want.data());
			if (m_asleep)
				break;
		}
		for (int k = 0; k < kOutputs; ++k)
			if (out[k])
				out[k][i] = m_asleep ? 0.0f : m_outFrame[size_t(k)] * scale;
	}
}

void Machine::renderNative(float *const out[kOutputs], int slots)
{
	const float scale = float(1.0 / kVoltsFullScale);
	float frame[kOutputs]{};
	for (int s = 0; s < slots; ++s) {
		if (m_powered) {
			runSlot(frame);
			if (m_asleep)
				std::fill(frame, frame + kOutputs, 0.0f);
		} else {
			std::fill(frame, frame + kOutputs, 0.0f);
		}
		for (int k = 0; k < kOutputs; ++k)
			if (out[k])
				out[k][s] = frame[k] * scale;
	}
}

// The board's state, then the analog side's, then the machine's.
std::vector<uint8_t> Machine::saveState() const
{
	std::vector<uint8_t> v;
	saveState(v);
	return v;
}

void Machine::saveState(std::vector<uint8_t> &v) const
{
	m_board->saveState(v);
	const uint32_t boardSize = uint32_t(v.size());
	const auto put = [&](const void *p, size_t n) { v.insert(v.end(), static_cast<const uint8_t *>(p), static_cast<const uint8_t *>(p) + n); };
	put(kMachineTag, 4);
	put(&boardSize, 4);
	const Voices::State &vs = m_voices.state();
	put(&vs, sizeof(vs));
	const uint8_t flags = uint8_t((m_asleep ? 1 : 0) | (m_powered ? 2 : 0));
	put(&flags, 1);
	put(&m_slotAcc, sizeof(m_slotAcc));
}

bool Machine::loadState(const std::vector<uint8_t> &state)
{
	// the trailer: tag, board size, voices, flags, slot phase
	constexpr size_t kTrailer = 4 + 4 + sizeof(Voices::State) + 1 + sizeof(double);
	if (state.size() < kTrailer)
		return false;
	const size_t at = state.size() - kTrailer;
	if (std::memcmp(state.data() + at, kMachineTag, 4) != 0)
		return false;
	uint32_t boardSize = 0;
	std::memcpy(&boardSize, state.data() + at + 4, 4);
	if (boardSize != at || !m_board->loadState(state.data(), boardSize))
		return false;
	Voices::State vs;
	std::memcpy(&vs, state.data() + at + 8, sizeof(vs));
	m_voices.setState(vs);
	const uint8_t flags = state[at + 8 + sizeof(vs)];
	std::memcpy(&m_slotAcc, state.data() + at + 9 + sizeof(vs), sizeof(double));
	m_asleep = (flags & 1) != 0;
	m_powered = (flags & 2) != 0;
	m_resampler.reset();
	m_quietSlots = 0;
	return true;
}

std::vector<uint8_t> Machine::factoryState(const std::vector<uint8_t> &program, const std::vector<uint8_t> &voices,
                                           const std::vector<uint8_t> &crash, const std::vector<uint8_t> &ride)
{
	Machine m(program, voices, crash, ride);
	auto &b = m.board();
	if (!b.hasProgram())
		return {};
	b.setKey(kTrack, true);
	b.setKey(kGroupA, true);
	m.powerOn();
	b.runSlots(int(1.0 * kSlotRate));
	b.setKey(kTrack, false);
	b.setKey(kGroupA, false);
	b.runSlots(int(0.5 * kSlotRate));
	m.powerOn();
	b.runSlots(int(2.0 * kSlotRate)); // past the firmware's first LCD write: a new instance shows it
	// OMNI ON, with the unit's own keys (SHIFT + MIDI CH + ENTER, owner's manual p.43): the firmware
	// starts a unit on channel 10 with OMNI off (D941), and a DAW's track sends on channel 1
	b.setKey(kShift, true);
	b.setKey(kShuffle, true); // MIDI CH with SHIFT
	b.runSlots(int(0.3 * kSlotRate));
	b.setKey(kEnter, true);
	b.runSlots(int(0.1 * kSlotRate));
	b.setKey(kEnter, false);
	b.runSlots(int(0.3 * kSlotRate));
	b.setKey(kShuffle, false);
	b.setKey(kShift, false);
	b.runSlots(int(0.6 * kSlotRate));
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

} // namespace tr707
