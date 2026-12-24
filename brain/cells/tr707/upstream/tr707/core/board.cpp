// The TR-707's digital side (board.h). The circuits around the CPU follow MAME's roland_tr707.cpp
// (BSD-3-Clause, AJR and m1macrophage), checked against the service notes (docs/circuit/control.md).
#include "board.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace tr707 {

namespace {

constexpr double kVcc = 5.0;
// IC3 (4584) at 5 V: thresholds inside the data sheet's range (VN 0.9-2.8 V, about 0.7 V of
// hysteresis), chosen so that with TM-1 trimmed for 250 at FAST the TEMPO knob's SLOW end is the
// spec's 38 (MAME's typical 2.1 V gives 27): docs/service.md.
constexpr double kNegThresh = 2.75;
constexpr double kPosThresh = 3.45;

// Time for an RC from v0 toward target to reach v (seconds), or -1 if it never does.
double rcTime(double r, double c, double v0, double target, double v)
{
	const double num = v - target, den = v0 - target;
	if (den == 0 || num / den <= 0 || num / den >= 1)
		return num == 0 ? -1 : (num / den >= 1 ? 0 : -1);
	return -r * c * std::log(num / den);
}

// MAME's RES_AUDIO_POT_LAW: an audio-taper pot's resistance at a position 0-1.
double audioPotLaw(double x)
{
	return (std::exp(4.60517 * x) - 1.0) / (std::exp(4.60517) - 1.0);
}

struct Writer {
	std::vector<uint8_t> &v;
	template <class T> void put(const T &x)
	{
		const auto *p = reinterpret_cast<const uint8_t *>(&x);
		v.insert(v.end(), p, p + sizeof(T));
	}
	void bytes(const uint8_t *p, size_t n) { v.insert(v.end(), p, p + n); }
};
struct Reader {
	const uint8_t *p;
	size_t n, at = 0;
	bool ok = true;
	template <class T> void get(T &x)
	{
		if (at + sizeof(T) > n) {
			ok = false;
			return;
		}
		std::memcpy(&x, p + at, sizeof(T));
		at += sizeof(T);
	}
	void bytes(uint8_t *d, size_t k)
	{
		if (at + k > n) {
			ok = false;
			return;
		}
		std::memcpy(d, p + at, k);
		at += k;
	}
};

constexpr uint32_t kStateMagic = 0x37303742; // "B707"
constexpr uint32_t kStateVersion = 1;

} // namespace

Board::Board(std::vector<uint8_t> program, std::vector<uint8_t> voices, std::vector<uint8_t> crash, std::vector<uint8_t> ride)
	: m_program(std::move(program)), m_voices(std::move(voices)), m_crash(std::move(crash)), m_ride(std::move(ride)), m_cpu(*this)
{
	m_hasProgram = m_program.size() == kProgramSize;
	if (!m_hasProgram)
		m_program.clear();
	m_voices.resize(kVoiceRomSize, 0x80);
	m_crash.resize(kCymbalRomSize, 0x80);
	m_ride.resize(kCymbalRomSize, 0x80);
	if (m_hasProgram) {
		m_cpu.mapRom(0x8000, m_program.data(), uint32_t(m_program.size()));
		// the mirror at C000-FFFF goes through read()
	}
	m_counters.fill(0x1fff);
	powerOn();
}

void Board::setMacClockRatio(double ratio)
{
	m_cyclesPerSlot = kECycleHz / (kSlotRate * std::clamp(ratio, 0.9, 1.1));
}

void Board::powerOn()
{
	m_lcd.reset();
	m_cycle = 0;
	m_cycleFrac = 0;
	m_triggers = 0x3ff;
	m_accentCode = 0;
	m_voiceSelect = 0;
	m_macOut = 0;
	m_xck = 0;
	m_xst = 0xff;
	m_counters.fill(0x1fff);
	m_muxVoice = 0;
	m_muxSample = 0x80;
	m_cymCounter = {0x8000, 0x8000};
	m_cymLatch = {0x20, 0x20};
	m_macC = false;
	m_ledCols = 0;
	m_ledLatch = {};
	m_p2Out = m_p6Out = 0xff;
	m_cartBank = 0;
	m_cartLed = 0;
	m_dinOut = {};
	m_tempoSource = 0xff;
	m_tempoQ = false;
	m_tempoRestartAt = -1;
	tempoPeriodChanged(true);
	m_accV = kVcc;
	m_accT = 0;
	m_accTarget = kVcc;
	m_accRc = 1e-3;
	m_accQ = false;
	m_accClear = false;
	m_accClearAt = -1;
	m_cpu.clearSerialRx();
	m_midiIn.clear();
	if (m_hasProgram) {
		m_cpu.reset();
		updateTin();
		accentAdcUpdate();
	}
}

// ---------------------------------------------------------------------------------------------
// the bus

uint8_t Board::read(uint16_t a)
{
	if (a >= 0x8000)
		return m_program[a & 0x3fff];
	switch (a >> 12) {
	case 0x0:
		if (a >= 0x0800)
			return keyScan();
		return 0x00; // unmapped, data bus pulled low (RA301)
	case 0x1:
		m_lcd.resetCounterStrobe();
		return 0x00;
	case 0x2:
		return m_ram[a & 0x0fff];
	case 0x3:
		return m_cartIn ? m_cart[size_t((m_cartBank << 12) | (a & 0x0fff))] : 0x00;
	case 0x6:
		trigger(uint16_t(a & 0x0fff));
		return 0x00;
	default:
		return 0x00;
	}
}

uint8_t Board::peek(uint16_t a)
{
	if (a >= 0x8000)
		return m_program[a & 0x3fff];
	switch (a >> 12) {
	case 0x0: return a >= 0x0800 ? keyScan() : 0;
	case 0x2: return m_ram[a & 0x0fff];
	case 0x3: return m_cartIn ? m_cart[size_t((m_cartBank << 12) | (a & 0x0fff))] : 0x00;
	default: return 0;
	}
}

void Board::write(uint16_t a, uint8_t d)
{
	if (logIo && a >= 0x4000 && a < 0x8000)
		m_ioLog.push_back({a, d, m_cycle, m_cpu.pc()});
	switch (a >> 12) {
	case 0x1: m_lcd.write(d); break;
	case 0x2: m_ram[a & 0x0fff] = d; break;
	case 0x3:
		if (m_cartIn)
			m_cart[size_t((m_cartBank << 12) | (a & 0x0fff))] = d;
		break;
	case 0x4:
		m_ledCols = d & 0x3f;
		for (int r = 0; r < 4; ++r)
			if (!(m_p6Out & (1 << r)))
				m_ledLatch[size_t(r)] = m_ledCols;
		break;
	case 0x5: m_accentCode = d & 0x3f; break;
	case 0x6: trigger(uint16_t(a & 0x0fff)); break;
	case 0x7: m_voiceSelect = d; break;
	default: break;
	}
}

void Board::trigger(uint16_t offset)
{
	if (logIo)
		m_ioLog.push_back({uint16_t(0x6000 | offset), 0, m_cycle, m_cpu.pc()});
	m_cartBank = uint8_t((offset >> 10) & 1);
	m_cartLed = (offset >> 10) & 3;
	const uint16_t old = m_triggers;
	m_triggers = offset & 0x3ff;
	// MB63H114 XST0-XST7: a counter restarts on its start input's falling edge (MAME: "not sure if
	// level- or edge-triggered").
	const uint8_t xst = uint8_t(m_triggers & 0xff);
	for (int i = 0; i < 8; ++i)
		if ((m_xst & (1 << i)) && !(xst & (1 << i)))
			m_counters[size_t(i)] = 0, m_counterFrac[size_t(i)] = 0;
	m_xst = xst;
	// The cymbals' counters reset on the trigger's rising edge (through 100 pF into their reset).
	for (int i = 0; i < 2; ++i) {
		const int bit = 8 + i;
		if (!(old & (1 << bit)) && (m_triggers & (1 << bit)))
			m_cymCounter[size_t(i)] = 0, m_counterFrac[size_t(8 + i)] = 0;
	}
}

uint8_t Board::keyScan() const
{
	bool active[4];
	for (int r = 0; r < 4; ++r)
		active[r] = !(m_p6Out & (1 << r));
	// Rows 2 and 3 have no diode per key: two keys down in one column join the rows.
	if ((active[2] || active[3]) && (m_keyRows[2] & m_keyRows[3]))
		active[2] = active[3] = true;
	uint8_t d = 0;
	for (int r = 0; r < 4; ++r)
		if (active[r])
			d |= m_keyRows[size_t(r)];
	return d;
}

uint8_t Board::portRead(int port)
{
	switch (port) {
	case 1: // P2: P20 TIN as an input pin reads the selected clock; P23 is MIDI (the core's line)
		return 0xff;
	case 4: { // P5
		uint8_t d = 0x0c; // P52, P53 pulled up; P50 to ground
		if (m_accQ)
			d |= 0x02; // P51 is /IRQ2's pin: IC4b's Q (port: MAME reads it 0)
		const auto din = [&](int which) { return m_dinConnected ? !m_dinIn[size_t(which)] : !m_dinOut[size_t(which)]; };
		if (!m_cartIn)
			d |= 0x10;
		if (din(2))
			d |= 0x20;
		if (din(0))
			d |= 0x40;
		if (m_startStopJack)
			d |= 0x80; // inverted by Q16
		return d;
	}
	case 5: // P6 (outputs)
		return 0xff;
	default: return 0xff;
	}
}

void Board::portWrite(int port, uint8_t data, uint8_t ddr)
{
	if (port == 1) {
		const uint8_t old = m_p2Out;
		m_p2Out = uint8_t((data & ddr) | (~ddr & 0xff));
		const uint8_t changed = uint8_t(old ^ m_p2Out);
		// P21 DIN SYNC clock, P26 continue, P27 start/stop: each inverted by its output transistor
		if (changed & 0x02) {
			m_dinOut[1] = !(m_p2Out & 0x02);
			updateTin();
		}
		if (changed & 0x40)
			m_dinOut[2] = !(m_p2Out & 0x40);
		if (changed & 0x80) {
			m_dinOut[0] = !(m_p2Out & 0x80);
			dinStartOutChanged(m_dinOut[0]);
		}
		// P22 clocks IC4b (D tied high)
		if ((changed & 0x04) && (m_p2Out & 0x04)) {
			if (!m_accClear && !m_accQ) {
				accentAdcUpdate(); // C15 up to now on its old segment
				m_accQ = true;
				accentAdcUpdate();
			}
		}
	} else if (port == 5) {
		m_p6Out = uint8_t((data & ddr) | (~ddr & 0xff));
		for (int r = 0; r < 4; ++r)
			if (!(m_p6Out & (1 << r)))
				m_ledLatch[size_t(r)] = m_ledCols;
		const uint8_t src = uint8_t((m_p6Out >> 4) & 7);
		if (src != m_tempoSource) {
			m_tempoSource = src;
			updateTin();
		}
	}
}

void Board::serialTx(uint8_t data)
{
	if (midiLoop)
		m_midiIn.push_back(data);
	else
		m_midiOut.push_back(data);
}

std::vector<uint8_t> Board::takeMidiOut()
{
	std::vector<uint8_t> out;
	out.swap(m_midiOut);
	return out;
}

std::vector<Board::IoWrite> Board::takeIoLog()
{
	std::vector<IoWrite> out;
	out.swap(m_ioLog);
	return out;
}

// ---------------------------------------------------------------------------------------------
// tempo: C10 from 5 V through R318, TM-1 and VR301 to IC3b's lower threshold, then back to 5 V
// through Q3; each crossing clocks IC4a, a divide-by-two whose /Q is the internal clock (24 per
// quarter note).

namespace {
constexpr double kC10 = 0.047e-6, kR318 = 47e3, kTM1 = 200e3, kVR301 = 1e6;

// C10's charge time from 5 V down to IC3b's lower threshold, in seconds.
double tempoSeconds(double position, double tm1)
{
	// VR301 is a C (inverse audio) taper wired so that clockwise lowers it: an A law in position.
	const double knob = kVR301 * audioPotLaw(1.0 - position);
	const double trim = kTM1 * (1.0 - tm1);
	const double r = kR318 + trim + knob;
	return -r * kC10 * std::log(kNegThresh / kVcc);
}
} // namespace

// a quarter note = 24 clocks of IC4a, two crossings each
double Board::tempoBpm(double position, double tm1) { return 60.0 / (48.0 * tempoSeconds(position, tm1)); }

double Board::tempoPosition(double bpm, double tm1)
{
	const double r = 60.0 / (48.0 * bpm * kC10 * -std::log(kNegThresh / kVcc));
	const double law = (r - kR318 - kTM1 * (1.0 - tm1)) / kVR301;
	const double x = std::log(1.0 + std::max(0.0, law) * (std::exp(4.60517) - 1.0)) / 4.60517;
	return std::clamp(1.0 - x, 0.0, 1.0);
}

void Board::tempoPeriodChanged(bool capReset)
{
	const double period = tempoSeconds(m_tempoPos, m_tm1) * kECycleHz;
	double remaining = period;
	if (!capReset && m_tempoPeriod > 0 && m_tempoNext > double(m_cycle))
		remaining = period * (m_tempoNext - double(m_cycle)) / m_tempoPeriod;
	m_tempoPeriod = period;
	m_tempoNext = double(m_cycle) + remaining;
}

void Board::tempoTick()
{
	m_tempoQ = !m_tempoQ;
	updateTin();
}

void Board::dinStartOutChanged(bool startHigh)
{
	if (!startHigh)
		return;
	// IC3d: a start discharges the timing capacitor, clears IC4a at once and presets it about 9 ms
	// later (R5, C11), as DIN sync wants its first clock 9 ms after start.
	m_tempoNext = 1e300;
	m_tempoQ = false;
	updateTin();
	const double dt = -1e6 * 0.01e-6 * std::log(kNegThresh / kVcc);
	m_tempoRestartAt = double(m_cycle) + dt * kECycleHz;
}

void Board::updateTin()
{
	const auto dinClock = m_dinConnected ? !m_dinIn[1] : !m_dinOut[1];
	const bool tempo = !((m_tempoSource & 1) && !m_tempoQ); // IC2b: src and IC4a's /Q
	const bool din = !((m_tempoSource & 2) && dinClock);
	const bool tape = !((m_tempoSource & 4) && m_tapeIn);
	const bool selected = !(tempo && din && tape);
	m_cpu.setInput(hd6303x::TIN, selected);
}

// ---------------------------------------------------------------------------------------------
// ACCENT: IC4b's /Q charges C15 toward 5 V, Q discharges it, both through R159 + TM-2 + (TM-3 ||
// VR201); its fall through IC3e's lower threshold clears IC4b (IRQ2), its rise through the upper
// one releases the clear.

void Board::accentAdcUpdate()
{
	const double now = double(m_cycle);
	// C15 brought up to now along the segment it was on
	if (now > m_accT)
		m_accV = m_accTarget + (m_accV - m_accTarget) * std::exp(-(now - m_accT) / kECycleHz / m_accRc);
	m_accT = now;

	constexpr double C15 = 0.27e-6, R159 = 1e3, TM2 = 50e3, TM3 = 200e3, VR201 = 50e3;
	const double acc = VR201 * m_accentPos, tm2 = TM2 * m_tm2, tm3 = TM3 * m_tm3;
	const double par = (tm3 > 0 && acc > 0) ? tm3 * acc / (tm3 + acc) : 0;
	const double r = R159 + tm2 + par;
	const bool charging = !m_accQ; // IC4b's /Q
	m_accTarget = charging ? kVcc : 0.0;
	m_accRc = r * C15;
	m_accClearAt = -1;
	if (charging && m_accClear && m_accV < kPosThresh) {
		const double t = rcTime(r, C15, m_accV, m_accTarget, kPosThresh);
		if (t >= 0) {
			m_accClearAt = now + t * kECycleHz;
			m_accClearAssert = false;
		}
	} else if (!charging && m_accV > kNegThresh) {
		const double t = rcTime(r, C15, m_accV, m_accTarget, kNegThresh);
		if (t >= 0) {
			m_accClearAt = now + t * kECycleHz;
			m_accClearAssert = true;
		}
	}
	m_cpu.setInput(hd6303x::IRQ2, !m_accQ);
}

void Board::setAccent(double position)
{
	position = std::clamp(position, 0.0, 1.0);
	if (position == m_accentPos)
		return;
	m_accentPos = position;
	if (m_hasProgram)
		accentAdcUpdate();
}

void Board::setTempo(double position)
{
	position = std::clamp(position, 0.0, 1.0);
	if (position == m_tempoPos)
		return;
	m_tempoPos = position;
	if (m_tempoNext < 1e299)
		tempoPeriodChanged(false);
}

void Board::setTrimmers(double tm1, double tm2, double tm3)
{
	m_tm1 = std::clamp(tm1, 0.0, 1.0);
	m_tm2 = std::clamp(tm2, 0.0, 1.0);
	m_tm3 = std::clamp(tm3, 0.0, 1.0);
	if (m_tempoNext < 1e299)
		tempoPeriodChanged(false);
}

// ---------------------------------------------------------------------------------------------
// jacks and panel

void Board::setKey(int key, bool down)
{
	if (key < 0 || key >= kKeyCount)
		return;
	const uint8_t bit = uint8_t(1 << (key & 7));
	auto &row = m_keyRows[size_t(key >> 3)];
	row = down ? uint8_t(row | bit) : uint8_t(row & ~bit);
}

bool Board::key(int key) const
{
	return key >= 0 && key < kKeyCount && (m_keyRows[size_t(key >> 3)] & (1 << (key & 7)));
}

bool Board::ledLit(int led) const
{
	if (led < 0 || led >= kLedCount)
		return false;
	return (m_ledLatch[size_t(led / 6)] >> (led % 6)) & 1;
}

void Board::setStartStopJack(bool closed)
{
	m_startStopJack = closed;
}

void Board::setDinSyncIn(bool connected, bool start, bool clock, bool cont)
{
	const bool clockChanged = connected != m_dinConnected || clock != m_dinIn[1];
	m_dinConnected = connected;
	m_dinIn = {start, clock, cont};
	if (clockChanged)
		updateTin();
}

void Board::setTapeSyncIn(bool level)
{
	if (level == m_tapeIn)
		return;
	m_tapeIn = level;
	updateTin();
}

void Board::setLatches(uint16_t triggers, uint8_t accent, uint8_t voiceSelect)
{
	m_accentCode = accent & 0x3f;
	m_voiceSelect = voiceSelect;
	trigger(uint16_t((triggers & 0x3ff) | (m_cartBank << 10)));
}

// ---------------------------------------------------------------------------------------------
// running

void Board::runCpuTo(uint64_t target)
{
	while (m_cycle < target) {
		// MIDI IN: as on a cable, the next byte follows the last one on the line with no gap, whether
		// the firmware has read the last one yet or not (waiting for the read left an idle bit
		// between bytes, 352 us a byte instead of 320). The UART keeps at most one byte waiting.
		if (!m_midiIn.empty() && m_cpu.serialRxPending() <= 1) {
			m_cpu.pushSerialRx(m_midiIn.front());
			m_midiIn.pop_front();
		}
		// the next board event
		double next = double(target);
		next = std::min(next, m_tempoNext);
		if (m_tempoRestartAt >= 0)
			next = std::min(next, m_tempoRestartAt);
		if (m_accClearAt >= 0)
			next = std::min(next, m_accClearAt);
		uint64_t stop = uint64_t(std::ceil(std::max(next, double(m_cycle) + 1)));
		stop = std::min(stop, target);
		if (stop > m_cycle) {
			const int want = int(stop - m_cycle);
			const int used = m_cpu.run(want);
			m_cycle += uint64_t(std::max(used, 1));
		}
		const double now = double(m_cycle);
		if (m_tempoNext <= now) {
			// the capacitor is recharged at once (Q3) and starts again
			m_tempoNext += m_tempoPeriod;
			if (m_tempoNext <= now)
				m_tempoNext = now + m_tempoPeriod;
			tempoTick();
		}
		if (m_tempoRestartAt >= 0 && m_tempoRestartAt <= now) {
			m_tempoRestartAt = -1;
			m_tempoQ = true; // IC4a preset
			updateTin();
			tempoPeriodChanged(true);
		}
		if (m_accClearAt >= 0 && m_accClearAt <= now) {
			// C15 at the threshold
			m_accV = m_accClearAssert ? kNegThresh : kPosThresh;
			m_accT = m_accClearAt;
			m_accClearAt = -1;
			if (double(m_cycle) > m_accT)
				m_accV = m_accTarget + (m_accV - m_accTarget) * std::exp(-(double(m_cycle) - m_accT) / kECycleHz / m_accRc);
			m_accT = double(m_cycle);
			if (m_accClearAssert) {
				m_accClear = true;
				m_accQ = false; // cleared: /Q high, C15 charges; IRQ2 asserted
			} else {
				m_accClear = false;
			}
			accentAdcUpdate();
		}
	}
}

void Board::runSlot(Slot &out)
{
	// m_cycleFrac: E cycles the CPU owes the slots so far (negative after an instruction ran past
	// the last slot's end: the overshoot is charged to the next slot)
	m_cycleFrac += m_cyclesPerSlot;
	const double whole = std::floor(m_cycleFrac);
	if (whole >= 1) {
		const uint64_t before = m_cycle;
		if (m_hasProgram)
			runCpuTo(m_cycle + uint64_t(whole));
		else
			m_cycle += uint64_t(whole);
		m_cycleFrac -= double(m_cycle - before);
	}
	macStep(out);
}

void Board::runSlots(int slots)
{
	Slot s{};
	for (int i = 0; i < slots; ++i)
		runSlot(s);
}

// MB63H114 (MAME mb63h114.cpp and advance_sample_w in roland_tr707.cpp): every 5 us the next of
// the eight counters is put out on the address bus with its index on CBA (and D, the 12.5 kHz
// clock); the sample it addresses reaches the DAC one slot later. The counters' clocks are the A-D
// outputs, wired per voice: BD, SD, RIM/COW, HCP/TAMB on B (50 kHz, their address's LSB the
// variation: 25 kHz each), HH on C (25 kHz), the toms on D (12.5 kHz).
void Board::macStep(Slot &out)
{
	const auto counterSteps = [this](int k) {
		const double rate = m_counterRate[size_t(k)];
		if (rate == 1.0)
			return 1;
		const double to = m_counterFrac[size_t(k)] + rate;
		const int whole = int(to);
		m_counterFrac[size_t(k)] = to - whole;
		return whole;
	};
	const uint8_t offset = m_macOut;
	const uint16_t data = m_counters[offset & 7];

	// the sample addressed last slot is on the DAC now
	out.dacVoice = m_muxVoice;
	out.dacData = m_muxSample;

	// the counters' clock inputs (XCK0-7), negative edge
	const uint8_t b = (offset >> 1) & 1, c = (offset >> 2) & 1, d = (offset >> 3) & 1;
	const uint8_t xck2 = d; // TR-707: XCK2 on D (the TR-727 has it on C)
	const uint8_t xck = uint8_t((b << 7) | (b << 6) | (c << 5) | (d << 4) | (d << 3) | (xck2 << 2) | (b << 1) | b);
	for (int i = 0; i < 8; ++i)
		if ((m_xck & (1 << i)) && !(xck & (1 << i)) && m_counters[size_t(i)] < 0x1fff)
			m_counters[size_t(i)] = uint16_t(std::min(0x1fff, m_counters[size_t(i)] + counterSteps(i)));
	m_xck = xck;

	// the next sample
	m_muxVoice = offset & 7;
	uint16_t addr = data;
	switch (m_muxVoice) {
	case 0: addr = uint16_t((data & 0x1ffe) | (m_voiceSelect & 1)); break;        // BD 1/2
	case 1: addr = uint16_t((data & 0x1ffe) | ((m_voiceSelect >> 1) & 1)); break; // SD 1/2
	case 6: addr = uint16_t((data & 0x1ffe) | ((m_voiceSelect >> 6) & 1)); break; // RIM/COW
	case 7: addr = uint16_t((data & 0x1ffe) | ((m_voiceSelect >> 7) & 1)); break; // HCP/TAMB
	default: break;
	}
	m_muxSample = m_voices[size_t((m_muxVoice << 13) | addr)];

	// the cymbals: their counters step on C's falling edge and the ROM's byte is latched into the
	// 6-bit DAC on its rising edge (MAME: really B halved by a flip-flop, the same edges)
	const bool cNow = c != 0;
	for (int i = 0; i < 2; ++i) {
		if (m_cymCounter[size_t(i)] >= 0x8000)
			continue; // stopped: bit 15 holds the counter and no new data is latched
		if (m_macC && !cNow)
			m_cymCounter[size_t(i)] = uint16_t(std::min(0x8000, m_cymCounter[size_t(i)] + counterSteps(8 + i)));
		else if (!m_macC && cNow) {
			const auto &rom = i == 0 ? m_crash : m_ride;
			m_cymLatch[size_t(i)] = uint8_t(rom[m_cymCounter[size_t(i)] & 0x7fff] >> 2);
		}
	}
	m_macC = cNow;

	out.cymbal[0] = m_cymLatch[0];
	out.cymbal[1] = m_cymLatch[1];
	out.triggers = m_triggers;
	out.accent = m_accentCode;
	out.voiceSelect = m_voiceSelect;

	m_macOut = uint8_t((m_macOut + 1) & 0x0f);
}

// ---------------------------------------------------------------------------------------------
// state

void Board::saveState(std::vector<uint8_t> &into) const
{
	into.clear();
	Writer w{into};
	w.put(kStateMagic);
	w.put(kStateVersion);
	hd6303x::Cpu::State cs;
	m_cpu.save(cs);
	w.put(cs);
	w.put(m_lcd.count);
	w.put(m_lcd.data);
	w.put(m_lcd.ram);
	w.put(m_lcd.blank);
	w.put(m_lcd.displayMode);
	w.put(m_lcd.driveMode);
	w.bytes(m_ram.data(), m_ram.size());
	w.bytes(m_cart.data(), m_cart.size());
	w.put(m_cartIn);
	w.put(m_cartBank);
	w.put(m_cartLed);
	w.put(m_cycle);
	w.put(m_cycleFrac);
	w.put(m_keyRows);
	w.put(m_ledCols);
	w.put(m_ledLatch);
	w.put(m_p2Out);
	w.put(m_p6Out);
	w.put(m_triggers);
	w.put(m_accentCode);
	w.put(m_voiceSelect);
	w.put(m_macOut);
	w.put(m_xck);
	w.put(m_xst);
	w.put(m_counters);
	w.put(m_muxVoice);
	w.put(m_muxSample);
	w.put(m_cymCounter);
	w.put(m_cymLatch);
	w.put(m_macC);
	w.put(m_tempoPos);
	w.put(m_accentPos);
	w.put(m_tm1);
	w.put(m_tm2);
	w.put(m_tm3);
	w.put(m_tempoPeriod);
	w.put(m_tempoNext);
	w.put(m_tempoRestartAt);
	w.put(m_tempoQ);
	w.put(m_tempoSource);
	w.put(m_accV);
	w.put(m_accT);
	w.put(m_accTarget);
	w.put(m_accRc);
	w.put(m_accQ);
	w.put(m_accClearAt);
	w.put(m_accClearAssert);
	w.put(m_accClear);
	w.put(m_dinConnected);
	w.put(m_dinIn);
	w.put(m_dinOut);
	w.put(m_tapeIn);
	w.put(m_startStopJack);
	const uint32_t pending = uint32_t(m_midiIn.size());
	w.put(pending);
	for (uint8_t b : m_midiIn)
		w.put(b);
}

bool Board::loadState(const uint8_t *data, size_t size)
{
	Reader r{data, size};
	uint32_t magic = 0, version = 0;
	r.get(magic);
	r.get(version);
	if (!r.ok || magic != kStateMagic || version != kStateVersion)
		return false;
	auto cs = std::make_unique<hd6303x::Cpu::State>();
	r.get(*cs);
	Hd61602 lcd;
	r.get(lcd.count);
	r.get(lcd.data);
	r.get(lcd.ram);
	r.get(lcd.blank);
	r.get(lcd.displayMode);
	r.get(lcd.driveMode);
	std::array<uint8_t, kRamSize> ram;
	std::array<uint8_t, kCartSize> cart;
	r.bytes(ram.data(), ram.size());
	r.bytes(cart.data(), cart.size());
	if (!r.ok)
		return false;
	m_cpu.load(*cs);
	m_lcd = lcd;
	m_ram = ram;
	m_cart = cart;
	r.get(m_cartIn);
	r.get(m_cartBank);
	r.get(m_cartLed);
	r.get(m_cycle);
	r.get(m_cycleFrac);
	r.get(m_keyRows);
	r.get(m_ledCols);
	r.get(m_ledLatch);
	r.get(m_p2Out);
	r.get(m_p6Out);
	r.get(m_triggers);
	r.get(m_accentCode);
	r.get(m_voiceSelect);
	r.get(m_macOut);
	r.get(m_xck);
	r.get(m_xst);
	r.get(m_counters);
	r.get(m_muxVoice);
	r.get(m_muxSample);
	r.get(m_cymCounter);
	r.get(m_cymLatch);
	r.get(m_macC);
	r.get(m_tempoPos);
	r.get(m_accentPos);
	r.get(m_tm1);
	r.get(m_tm2);
	r.get(m_tm3);
	r.get(m_tempoPeriod);
	r.get(m_tempoNext);
	r.get(m_tempoRestartAt);
	r.get(m_tempoQ);
	r.get(m_tempoSource);
	r.get(m_accV);
	r.get(m_accT);
	r.get(m_accTarget);
	r.get(m_accRc);
	r.get(m_accQ);
	r.get(m_accClearAt);
	r.get(m_accClearAssert);
	r.get(m_accClear);
	r.get(m_dinConnected);
	r.get(m_dinIn);
	r.get(m_dinOut);
	r.get(m_tapeIn);
	r.get(m_startStopJack);
	uint32_t pending = 0;
	r.get(pending);
	m_midiIn.clear();
	for (uint32_t i = 0; i < pending && r.ok; ++i) {
		uint8_t b = 0;
		r.get(b);
		m_midiIn.push_back(b);
	}
	return r.ok;
}

} // namespace tr707
