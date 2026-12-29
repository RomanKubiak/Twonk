#include "board.h"

#include <cstddef>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>

namespace ry30 {

// ---------------------------------------------------------------------------------------------
// The LCD

void Hd44780::reset()
{
	std::fill(std::begin(ddram), std::end(ddram), uint8_t(' '));
	std::fill(std::begin(cgram), std::end(cgram), uint8_t(0));
	addr = 0;
	cgMode = false;
	incr = true;
	displayOn = cursorOn = blinkOn = false;
}

// The address counter in 2-line mode: 27h -> 40h and 67h -> 00h, and back (CGRAM: 6 bits).
void Hd44780::step()
{
	if (cgMode) {
		addr = (addr + (incr ? 1 : -1)) & 0x3f;
		return;
	}
	if (incr)
		addr = addr == 0x27 ? 0x40 : addr == 0x67 ? 0x00 : (addr + 1) & 0x7f;
	else
		addr = addr == 0x40 ? 0x27 : addr == 0x00 ? 0x67 : (addr - 1) & 0x7f;
}

void Hd44780::write(bool rs, uint8_t v)
{
	if (rs) {
		if (cgMode)
			cgram[addr & 0x3f] = v;
		else
			ddram[addr & 0x7f] = v;
		step();
		return;
	}
	if (v & 0x80) {
		cgMode = false;
		addr = v & 0x7f;
	} else if (v & 0x40) {
		cgMode = true;
		addr = v & 0x3f;
	} else if (v & 0x20) {
		// function set: 8 bits, two lines (the firmware's only setting)
	} else if (v & 0x10) {
		if (!(v & 0x08)) { // cursor move (no display shift)
			const bool keep = incr;
			incr = (v & 0x04) != 0;
			step();
			incr = keep;
		}
	} else if (v & 0x08) {
		displayOn = (v & 0x04) != 0;
		cursorOn = (v & 0x02) != 0;
		blinkOn = (v & 0x01) != 0;
	} else if (v & 0x04)
		incr = (v & 0x02) != 0;
	else if (v & 0x02) {
		addr = 0;
		cgMode = false;
	} else if (v & 0x01) {
		std::fill(std::begin(ddram), std::end(ddram), uint8_t(' '));
		addr = 0;
		cgMode = false;
		incr = true;
	}
}

uint8_t Hd44780::read(bool rs)
{
	if (!rs)
		return uint8_t(addr & 0x7f); // never busy: the firmware waits on bit 7
	const uint8_t v = cgMode ? cgram[addr & 0x3f] : ddram[addr & 0x7f];
	step();
	return v;
}

void Hd44780::line(int n, uint8_t out[kLcdColumns]) const
{
	std::memcpy(out, ddram + (n ? 0x40 : 0), kLcdColumns);
}

std::string Hd44780::text(int n) const
{
	std::string s;
	for (int i = 0; i < kLcdColumns; ++i) {
		const uint8_t c = ddram[(n ? 0x40 : 0) + i];
		s += (c >= 0x20 && c < 0x7f) ? char(c) : (c < 8 ? '#' : '?');
	}
	return s;
}

int Hd44780::cursor() const
{
	if (!displayOn || (!cursorOn && !blinkOn) || cgMode)
		return -1;
	if (addr < kLcdColumns)
		return addr;
	if (addr >= 0x40 && addr < 0x40 + kLcdColumns)
		return kLcdColumns + addr - 0x40;
	return -1;
}

// ---------------------------------------------------------------------------------------------
// The board

std::string Board::firmwareVersion(const std::vector<uint8_t> &rom)
{
	static const char kTag[] = "[ ver ";
	auto it = std::search(rom.begin(), rom.end(), kTag, kTag + 6);
	if (it == rom.end() || rom.end() - it < 10)
		return {};
	return std::string(it + 6, it + 10);
}

Board::Board(std::vector<uint8_t> rom, std::vector<uint8_t> wave)
	: m_rom(std::move(rom)), m_wave(std::move(wave)), m_cpu(*this), m_tg(&m_wave)
{
	m_hasProgram = m_rom.size() == kProgramSize;
	if (!m_hasProgram)
		m_rom.assign(kProgramSize, 0xff);
	if (m_wave.size() != kWaveSize)
		m_wave.assign(kWaveSize, 0);
	m_cpu.mapRom(0xc000, m_rom.data() + 0x1c000, 0x4000);
	m_lcd.reset();
	setSelector(0);
}

int Board::bank() const
{
	const uint8_t v = m_p2;
	return ((v >> 2) & 1) | (((v >> 5) & 1) << 1) | (((v >> 7) & 1) << 2);
}

void Board::powerOn()
{
	m_lcd.reset();
	m_tg.reset();
	m_p2 = 0xff;
	m_p5 = 0xff;
	m_rowLatch = 0xff;
	m_cycleOwed = 0;
	m_cpu.reset();
}

uint8_t Board::columns() const
{
	uint8_t closed = 0;
	for (int row = 0; row < 6; ++row)
		if (!(m_rowLatch & (1 << row)))
			closed |= m_matrix[row];
	if (!(m_p5 & 0x01))
		closed |= m_matrix[6];
	if (!(m_p5 & 0x02))
		closed |= m_matrix[7];
	return uint8_t(~closed);
}

uint8_t Board::read(uint16_t a)
{
	if (a >= 0xc000)
		return m_rom[0x1c000 + (a - 0xc000)];
	if (a >= 0x8000)
		return m_rom[size_t(bank()) * 0x4000 + (a - 0x8000)];
	if ((a & 0xff00) == 0x0200)
		return ioRead(a);
	return m_ram[a];
}

uint8_t Board::peek(uint16_t a)
{
	if (a >= 0x8000)
		return read(a);
	if ((a & 0xff00) == 0x0200)
		return a >= 0x2c0 ? m_tg.peekReg(uint8_t(a - 0x2c0)) : 0xff;
	return m_ram[a];
}

void Board::write(uint16_t a, uint8_t d)
{
	if (a >= 0x8000)
		return;
	if ((a & 0xff00) == 0x0200) {
		if (logIo)
			m_ioLog.push_back({a, d, m_cycles});
		ioWrite(a, d);
		return;
	}
	m_ram[a] = d;
}

uint8_t Board::ioRead(uint16_t a)
{
	switch (a & 0xc0) {
	case 0x00: return 0xff;
	case 0x40: { // the ADC0808's result
		const double v = std::clamp(m_adc[m_adcChannel & 7], 0.0, 1.0);
		return uint8_t(std::lround(v * 255.0));
	}
	case 0x80: return m_lcd.read((a & 1) != 0);
	default: return m_tg.read(uint8_t(a & 0x3f));
	}
}

void Board::ioWrite(uint16_t a, uint8_t d)
{
	switch (a & 0xc0) {
	case 0x00: m_rowLatch = d; break;
	case 0x40: m_adcChannel = uint8_t(a & 7); break; // ALE + START: the channel from A0-A2
	case 0x80: m_lcd.write((a & 1) != 0, d); break;
	default: m_tg.write(uint8_t(a & 0x3f), d); break;
	}
}

uint8_t Board::portRead(int port)
{
	if (port == 5)
		return columns();
	if (port == 4) // port 5: bit 7 the FOOT SW jack (high while the switch is closed)
		return m_footswitch ? 0xff : 0x7f;
	return 0xff;
}

void Board::portWrite(int port, uint8_t data, uint8_t ddr)
{
	(void)ddr;
	if (port == 1)
		m_p2 = data;
	else if (port == 4)
		m_p5 = data;
}

void Board::setMatrix(int row, int column, bool closed)
{
	const uint8_t bit = uint8_t(1 << (column & 7));
	if (closed)
		m_matrix[row & 7] |= bit;
	else
		m_matrix[row & 7] &= uint8_t(~bit);
}

void Board::setPad(int pad, bool down, double velocity)
{
	if (pad < 0 || pad >= 12)
		return;
	if (down)
		m_adc[kAdcPeak] = std::clamp(velocity, 0.0, 1.0);
	setMatrix(pad < 6 ? 0 : 1, pad % 6, down);
}

bool Board::pad(int pad) const
{
	return pad >= 0 && pad < 12 && matrix(pad < 6 ? 0 : 1, pad % 6);
}

void Board::setSelector(int position)
{
	m_selector = std::clamp(position, 0, kSelectorPositions - 1);
	m_matrix[7] = uint8_t(1 << m_selector);
}

bool Board::led(int n) const
{
	return (m_p5 & (n ? 0x20 : 0x40)) != 0;
}

void Board::midiIn(uint8_t byte)
{
	if (m_midiCount == kMidiInQueue)
		return; // full: dropped, as an overrun would
	m_midiQ[size_t((m_midiHead + m_midiCount) % kMidiInQueue)] = byte;
	++m_midiCount;
}

void Board::serialTx(uint8_t data)
{
	if (m_midiOutCount == kMidiQueue)
		return;
	m_midiOut[(m_midiOutHead + m_midiOutCount) % kMidiQueue] = data;
	++m_midiOutCount;
}

int Board::takeMidiOut(uint8_t *dst, int max)
{
	int n = 0;
	while (n < max && m_midiOutCount > 0) {
		dst[n++] = m_midiOut[m_midiOutHead];
		m_midiOutHead = (m_midiOutHead + 1) % kMidiQueue;
		--m_midiOutCount;
	}
	return n;
}

void Board::runFrame(float out[Tg::kOutputs])
{
	// MIDI IN: the next byte goes on the line once the last is on it and read
	if (m_midiCount > 0 && m_cpu.serialRxPending() == 0 && !m_cpu.serialRxFull()) {
		m_cpu.pushSerialRx(m_midiQ[size_t(m_midiHead)]);
		m_midiHead = (m_midiHead + 1) % kMidiInQueue;
		--m_midiCount;
	}
	m_cycleOwed += kFrameCyclesQ16;
	while (m_cycleOwed >= 65536) {
		const int ran = m_cpu.run(m_cycleOwed >> 16);
		m_cycles += uint64_t(ran);
		m_cycleOwed -= int32_t(ran) << 16;
	}
	m_tg.frame(out);
}

void Board::runFrames(int frames)
{
	float out[Tg::kOutputs];
	for (int i = 0; i < frames; ++i)
		runFrame(out);
}

std::vector<uint8_t> Board::takeMidiOut()
{
	std::vector<uint8_t> v(static_cast<size_t>(m_midiOutCount));
	v.resize(size_t(takeMidiOut(v.data(), int(v.size()))));
	return v;
}

std::vector<Board::IoWrite> Board::takeIoLog()
{
	std::vector<IoWrite> v;
	v.swap(m_ioLog);
	return v;
}

// ---------------------------------------------------------------------------------------------
// State

namespace {
constexpr uint8_t kTag[4] = {'R', 'Y', '3', 2}; // 2: the tone generator's channels keep sinceOn
bool tagOk(const uint8_t *d) { return std::memcmp(d, kTag, 3) == 0 && (d[3] == 1 || d[3] == 2); }
struct Plain {
	hd6303y::Cpu::State cpu;
	Tg::State tg;
	uint8_t ram[kRamSize];
	Hd44780 lcd;
	uint8_t p2, p5, rowLatch, adcChannel;
	uint8_t matrix[8];
	int32_t selector, cycleOwed;
	uint8_t footswitch, pad1[7];
	double adc[8];
	uint64_t cycles;
};
} // namespace

size_t Board::stateSize()
{
	return sizeof(kTag) + sizeof(Plain);
}

// Field by field, as Plain lays them out: no temporary, so the audio thread can save each block
// into a buffer that has grown once.
template <typename T> void putAt(std::vector<uint8_t> &v, size_t at, const T &x) { std::memcpy(v.data() + at, &x, sizeof(T)); }
template <typename T> void getAt(const uint8_t *d, T &x) { std::memcpy(&x, d, sizeof(T)); }

void Board::saveState(std::vector<uint8_t> &v) const
{
	v.clear();
	v.resize(stateSize(), 0);
	std::memcpy(v.data(), kTag, sizeof(kTag));
	const size_t o = sizeof(kTag);
	hd6303y::Cpu::State cpu{};
	m_cpu.save(cpu);
	putAt(v, o + offsetof(Plain, cpu), cpu);
	Tg::State tg{};
	m_tg.save(tg);
	putAt(v, o + offsetof(Plain, tg), tg);
	std::memcpy(v.data() + o + offsetof(Plain, ram), m_ram.data(), kRamSize);
	putAt(v, o + offsetof(Plain, lcd), m_lcd);
	putAt(v, o + offsetof(Plain, p2), m_p2);
	putAt(v, o + offsetof(Plain, p5), m_p5);
	putAt(v, o + offsetof(Plain, rowLatch), m_rowLatch);
	putAt(v, o + offsetof(Plain, adcChannel), m_adcChannel);
	std::memcpy(v.data() + o + offsetof(Plain, matrix), m_matrix.data(), 8);
	putAt(v, o + offsetof(Plain, selector), int32_t(m_selector));
	putAt(v, o + offsetof(Plain, cycleOwed), int32_t(m_cycleOwed));
	putAt(v, o + offsetof(Plain, footswitch), uint8_t(m_footswitch ? 1 : 0));
	std::memcpy(v.data() + o + offsetof(Plain, adc), m_adc, sizeof(m_adc));
	putAt(v, o + offsetof(Plain, cycles), m_cycles);
}

bool Board::loadState(const uint8_t *data, size_t size)
{
	if (size < stateSize() || !tagOk(data))
		return false;
	const uint8_t *d = data + sizeof(kTag);
	hd6303y::Cpu::State cpu{};
	getAt(d + offsetof(Plain, cpu), cpu);
	m_cpu.load(cpu);
	Tg::State tg{};
	getAt(d + offsetof(Plain, tg), tg);
	m_tg.load(tg, data[3] >= 2);
	std::memcpy(m_ram.data(), d + offsetof(Plain, ram), kRamSize);
	getAt(d + offsetof(Plain, lcd), m_lcd);
	getAt(d + offsetof(Plain, p2), m_p2);
	getAt(d + offsetof(Plain, p5), m_p5);
	getAt(d + offsetof(Plain, rowLatch), m_rowLatch);
	getAt(d + offsetof(Plain, adcChannel), m_adcChannel);
	std::memcpy(m_matrix.data(), d + offsetof(Plain, matrix), 8);
	int32_t i32 = 0;
	getAt(d + offsetof(Plain, selector), i32);
	m_selector = i32;
	getAt(d + offsetof(Plain, cycleOwed), i32);
	m_cycleOwed = i32;
	uint8_t foot = 0;
	getAt(d + offsetof(Plain, footswitch), foot);
	m_footswitch = foot != 0;
	std::memcpy(m_adc, d + offsetof(Plain, adc), sizeof(m_adc));
	getAt(d + offsetof(Plain, cycles), m_cycles);
	return true;
}

const uint8_t *Board::ramIn(const std::vector<uint8_t> &state)
{
	if (state.size() < stateSize() || !tagOk(state.data()))
		return nullptr;
	return state.data() + sizeof(kTag) + offsetof(Plain, ram);
}

} // namespace ry30
