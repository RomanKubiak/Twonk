#include "board.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace korgm1 {

// Two-line mode: the address counter runs 0x00-0x27 then 0x40-0x67 and round again (the OS writes
// a whole screen, 80 characters, as one stream from its first line's start).
static int nextAddr(int addr, bool incr)
{
	if (incr)
		return addr == 0x27 ? 0x40 : addr == 0x67 ? 0x00 : (addr + 1) & 0x7f;
	return addr == 0x40 ? 0x27 : addr == 0x00 ? 0x67 : (addr - 1) & 0x7f;
}

void Hd44780::write(bool rs, uint8_t v)
{
	if (rs)
	{
		if (cgMode)
		{
			cgram[addr & 0x3f] = v;
			addr = (addr + (incr ? 1 : -1)) & 0x3f;
		}
		else
		{
			ddram[addr & 0x7f] = v;
			addr = nextAddr(addr, incr);
		}
		return;
	}
	if (v & 0x80) { cgMode = false; addr = v & 0x7f; }
	else if (v & 0x40) { cgMode = true; addr = v & 0x3f; }
	else if (v & 0x20) { }
	else if (v & 0x10) { }
	else if (v & 0x08) displayOn = (v & 0x04) != 0;
	else if (v & 0x04) incr = (v & 0x02) != 0;
	else if (v & 0x02) { addr = 0; cgMode = false; }
	else if (v & 0x01) { std::fill(std::begin(ddram), std::end(ddram), uint8_t(' ')); addr = 0; cgMode = false; incr = true; }
}

uint8_t Hd44780::read(bool rs)
{
	if (!rs)
		return addr & 0x7f;   // busy flag clear
	const uint8_t v = cgMode ? cgram[addr & 0x3f] : ddram[addr & 0x7f];
	addr = cgMode ? (addr + (incr ? 1 : -1)) & 0x3f : nextAddr(addr, incr);
	return v;
}

std::string Hd44780::text(int line) const
{
	std::string s;
	for (int i = 0; i < 40; ++i)
	{
		const uint8_t c = ddram[(line ? 0x40 : 0) + i];
		s += (c >= 0x20 && c < 0x7f) ? char(c) : (c < 8 ? '#' : '?');
	}
	return s;
}

Board::Board(std::vector<uint8_t> os)
	: m_ram(0x10000, 0)
	, m_os(std::move(os))
	, m_cpu(*this)
{
	m_os.resize(0x20000, 0xff);
	m_midiOut.reserve(4096);
	m_midiOutTaken.reserve(4096);
	// TOUT2 is wired to INTP2: the OS's 1.3 ms tick (counter 2, 2600 counts of the 2 MHz TCU clock)
	m_cpu.on_tout2 = [this](int s) { m_cpu.set_intp(2, s); };
	m_cpu.scu.on_transmit = [this](uint8_t b) { m_midiOut.push_back(b); };
}

void Board::powerOn()
{
	m_cpu.reset_all();
	std::fill(std::begin(m_pio_dir), std::end(m_pio_dir), 0xff);
	m_mute = true;   // Q1 off until the OS drives MUTE
}

void Board::run(int cycles)
{
	m_cpu.execute(cycles);
}

void Board::setSoundRoms(std::vector<int16_t> pcm, std::vector<uint8_t> tables)
{
	m_tables = tables;
	m_tables.resize(0x10000, 0);
	m_vdf1.setRom(&m_tables[0x8000]);
	m_vdf2.setRom(&m_tables[0xc000]);
	m_tg.setRoms(std::move(pcm), std::move(tables));
}

bool Board::voicesSilent() const
{
	for (int i = 0; i < ToneGenerator::kVoices; i++)
		if (m_tg.active(i) && !m_vdf2.silent(i))
			return false;
	return true;
}

void Board::sampleOut(float out[4])
{
	if (m_asleep)
	{
		m_cpu.execute(kCpuClock / 31250);
		if (voicesSilent())
		{
			m_tg.advance();
			m_vdf1.tickRamps();
			m_vdf2.tickRamps();
			out[0] = out[1] = out[2] = out[3] = 0;
			return;
		}
		m_asleep = false;
		std::array<int32_t, ToneGenerator::kVoices> v;
		m_tg.tick(v);
		finish(v, out);
		return;
	}
	std::array<int32_t, ToneGenerator::kVoices> v;
	sample(v);
	finish(v, out);
}

void Board::finish(const std::array<int32_t, ToneGenerator::kVoices> &v, float out[4])
{
	m_vdf1.tickRamps();
	m_vdf2.tickRamps();
	float bus[4] = { 0, 0, 0, 0 };
	// The buses into the MDE at an eighth of a voice's full scale (hypothesis: where the VDF II puts
	// a voice in its 18 bits is not known; with the TG II's 1226/2048 this is the highest level of
	// power-of-two steps at which Korg's demo songs stay under the converter's full scale, -3.1 dBFS
	// at most; improvements.md, "Level"). The router's x4 (words 115-125) then brings a dry voice to
	// half of the DACs' full scale.
	constexpr float kBusScale = 0.125f / 32768.0f;
	for (int i = 0; i < ToneGenerator::kVoices; i++)
	{
		const float in = v[i] * kBusScale;
		float x;
		if (m_model >= 2)
			x = m_vdf2.process(i, 2.0f * m_vdf1.process(i, in));   // x2: VDF I's coefficients halve the signal (vdf.h)
		else
		{
			m_vdf2.processModel1(i, m_vdf1.processModel1(i, in));
			x = m_vdf2.processModel1(i, m_vdf1.processModel1(i, in));
		}
		x *= m_vdf2.amplitude(i);
		const uint16_t pan = m_vdf2.pan(i);
		bus[0] += x * (pan & 63) / 63.0f;
		bus[1] += x * ((pan >> 6) & 63) / 63.0f;
		if (pan & 0x1000) bus[2] += x;
		if (pan & 0x2000) bus[3] += x;
	}
	// The MDE takes bus A (left) one sample later than bus B, whichever word reads it: effects that mix
	// the two lose treble by it (-4.8 dB at 9.5 kHz). Measured on real M1s, not derived: nine of nine
	// recordings have the dry left 1.24-1.28 samples behind the right (the rest is the DAC's, dac.h), and
	// a hall or early reflections fed by both lose that treble, as effect 1 and as effect 2 (docs/mde.md,
	// "Bus A a frame late"). C and D are taken as level: no recording has them.
	if (m_model >= 2)
		std::swap(bus[0], m_busA);
	// Out 1/L, 2/R, 3, 4 as the MDE's output strobes leave them
	m_mde.sample(bus, out);
	if (m_dry)
	{
		out[0] = 4.0f * bus[0];
		out[1] = 4.0f * bus[1];
	}
}

void Board::sample(std::array<int32_t, ToneGenerator::kVoices> &voices)
{
	m_cpu.execute(kCpuClock / 31250);
	m_tg.tick(voices);
}

u8 Board::read_byte(offs_t a)
{
	if (a < 0x10000) return m_ram[a];
	if (a >= 0xe0000) return m_os[a - 0xe0000];
	return 0xff;
}

void Board::write_byte(offs_t a, u8 v)
{
	if (a < 0x10000) m_ram[a] = v;
}

u16 Board::read_word(offs_t a)
{
	return read_byte(a) | (read_byte((a + 1) & 0xfffff) << 8);
}

void Board::write_word(offs_t a, u16 v)
{
	write_byte(a, v & 0xff);
	write_byte((a + 1) & 0xfffff, v >> 8);
}

uint8_t Board::pio_read(int offset)
{
	if (offset >= 5)
		return 0;
	uint8_t in = 0;
	switch (offset)
	{
	case 1: in = 0xc0 | (switches[m_pio_latch[0] & 7] & 0x3f); break;   // PB: switch row, card not inserted
	case 3: in = m_lcd_rd; break;                                           // PD: LCD data bus (read cycle)
	case 4: in = 0x00; break;                                               // PE3 = 1: a card is inserted
	default: break;
	}
	const uint8_t mask = offset == 4 ? (m_pio_dir[4] & 0x0f) : m_pio_dir[offset];
	return (in & mask) | (m_pio_latch[offset] & ~mask);
}

void Board::lcd_port_e(uint8_t v)
{
	// PE0 = RS, PE1 = R/W, PE2 = E: a write takes the data on the falling edge of E; a read puts
	// the busy flag and address (RS 0) or the data (RS 1, moving the address once) on the bus while
	// E is high
	const uint8_t e = (v >> 2) & 1;
	if (!m_lcd_e && e && (v & 2))
		m_lcd_rd = m_lcd.read(v & 1);
	if (m_lcd_e && !e && !(v & 2))
		m_lcd.write(v & 1, m_pio_latch[3]);
	m_lcd_e = e;
}

void Board::pio_write(int offset, uint8_t v)
{
	if (offset < 5)
	{
		m_pio_latch[offset] = v;
		if (offset == 0)
			m_adc_sel = (v >> 3) & 7;
		if (offset == 2)
		{
			m_lampRows[v & 15] = uint8_t(v >> 4);
			m_lampsLit[v & 15] |= uint8_t(v >> 4);
		}
		if (offset == 4)
			lcd_port_e(v);
	}
	else if (offset == 6)
	{
		for (int port = 0; port < 4; port++, v >>= 2)
			m_pio_dir[port] = ((v & 1) ? 0x0f : 0) | ((v & 2) ? 0xf0 : 0);
	}
	else if (offset == 7)
		m_pio_dir[4] = (v & 0x0f) | 0xf0;
}

u8 Board::io_read_byte(offs_t a)
{
	uint8_t v = 0xff;
	if (a >= 0x0a00 && a < 0x0a10)
		return pio_read((a - 0x0a00) >> 1);
	if (a >= 0x0900 && a < 0x0a00)
		return adc[m_adc_sel];
	if (a >= 0x1000 && a < 0x1400)
		v = (a & 1) ? (tg[(a - 0x1000) >> 1] >> 8) : (tg[(a - 0x1000) >> 1] & 0xff);
	else if (a >= 0x0100 && a < 0x0500)
		v = 0;   // VDF: the OS polls the even port for 0 (ready) before writing a register pair
	if (a == 0x1254)
		v &= ~1;   // TG ready
	if (on_io) on_io(false, a, v, false);
	return v;
}

void Board::io_write_byte(offs_t a, u8 v)
{
	if (a >= 0x0a00 && a < 0x0a10)
	{
		pio_write((a - 0x0a00) >> 1, v);
		if (on_io) on_io(true, a, v, false);
		return;
	}
	if (a >= 0x1000 && a < 0x1400)
	{
		uint16_t &r = tg[(a - 0x1000) >> 1];
		r = (a & 1) ? ((r & 0xff) | (v << 8)) : ((r & 0xff00) | v);
		m_tg.write(a, v);
	}
	else if (a >= 0x0100 && a < 0x0500)
	{
		uint16_t &r = vdf[(a - 0x0100) >> 1];
		r = (a & 1) ? ((r & 0xff) | (v << 8)) : ((r & 0xff00) | v);
		if (!(a & 1))
		{
			if (a < 0x0300) m_vdf1.write(a - 0x0100, v);
			else m_vdf2.write(a - 0x0300, v);
		}
	}
	else if (a == 0x080e)
		m_mute = (v & 1) != 0;
	else if (a >= 0x0500 && a < 0x0510)
	{
		const int reg = (a - 0x0500) >> 1;
		mde_port[reg] = v;
		m_mde.portWrite(reg, v);
		if (reg == 6)
			for (int i = 0; i < 6; i++)
				mde_prog[v & 0x7f][i] = mde_port[i];
	}
	if (on_io) on_io(true, a, v, false);
}

u16 Board::io_read_word(offs_t a)
{
	if (a >= 0x1000 && a < 0x1400 && !(a & 1))
	{
		uint16_t v = tg[(a - 0x1000) >> 1];
		if (a == 0x1254) v &= ~1;
		if (on_io) on_io(false, a, v, true);
		return v;
	}
	if (a >= 0x0100 && a < 0x0500 && !(a & 1))
	{
		if (on_io) on_io(false, a, 0, true);
		return 0;
	}
	return io_read_byte(a) | (io_read_byte((a + 1) & 0xffff) << 8);
}

void Board::io_write_word(offs_t a, u16 v)
{
	if (a >= 0x1000 && a < 0x1400 && !(a & 1)) { tg[(a - 0x1000) >> 1] = v; m_tg.write(a, v & 0xff); m_tg.write(a + 1, v >> 8); if (on_io) on_io(true, a, v, true); return; }
	if (a >= 0x0100 && a < 0x0500 && !(a & 1)) { vdf[(a - 0x0100) >> 1] = v; if (on_io) on_io(true, a, v, true); return; }
	io_write_byte(a, v & 0xff);
	io_write_byte((a + 1) & 0xffff, v >> 8);
}

namespace {
constexpr uint32_t kStateMagic = 0x53314d4b;   // "KM1S"
constexpr uint32_t kStateVersion = 3;   // 2: MUTE (version 1 loads with the outputs on); 3: bus A's last sample
}

std::vector<uint8_t> Board::saveState()
{
	std::vector<uint8_t> out;
	StateIo io(out);
	uint32_t magic = kStateMagic, version = kStateVersion;
	io.all(magic, version);
	io.vec(m_ram);
	m_cpu.serialize(io);
	m_tg.serialize(io);
	m_vdf1.serialize(io);
	m_vdf2.serialize(io);
	m_mde.serialize(io);
	m_lcd.serialize(io);
	io.all(m_pio_latch, m_pio_dir, m_lcd_e, m_lcd_rd, m_adc_sel, switches, adc, tg, vdf, mde_port, mde_prog, m_asleep, m_mute, m_busA);
	return out;
}

bool Board::loadState(const std::vector<uint8_t> &state)
{
	StateIo probe(state.data(), state.size());
	uint32_t magic = 0, version = 0;
	probe.all(magic, version);
	if (magic != kStateMagic || version < 1 || version > kStateVersion)
		return false;
	StateIo io(state.data(), state.size());
	io.all(magic, version);
	std::vector<uint8_t> ram;
	io.vec(ram);
	if (!io.ok() && ram.size() != m_ram.size())
		return false;
	m_ram = ram;
	m_cpu.serialize(io);
	m_tg.serialize(io);
	m_vdf1.serialize(io);
	m_vdf2.serialize(io);
	m_mde.serialize(io);
	m_lcd.serialize(io);
	io.all(m_pio_latch, m_pio_dir, m_lcd_e, m_lcd_rd, m_adc_sel, switches, adc, tg, vdf, mde_port, mde_prog, m_asleep);
	m_mute = false;
	if (version >= 2)
		io.all(m_mute);
	m_busA = 0;
	if (version >= 3)
		io.all(m_busA);
	return io.ok();
}

} // namespace korgm1

