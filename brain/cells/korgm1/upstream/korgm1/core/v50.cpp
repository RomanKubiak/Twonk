// NEC V50 on-chip peripherals (see v50.h). The ICU follows MAME's pic8259.cpp (BSD-3-Clause,
// Wilbert Pol and others), the TCU the 8254 data sheet as MAME's pit8253.cpp implements it, the SCU
// MAME's i8251.cpp v5x_scu_device register layout.

#include "v50.h"

namespace korgm1 {

// --- ICU ---------------------------------------------------------------------------------------

void V50Icu::reset()
{
	m_state = State::ICW1;
	m_isr = m_irr = m_prio = m_imr = 0;
	m_ocw3 = 2;
	m_current_level = -1;
	m_int = false;
}

void V50Icu::update()
{
	for (int n = 0, irq = m_prio; n < 8; n++, irq = (irq + 1) & 7)
	{
		const uint8_t mask = 1 << irq;
		if (m_isr & mask)
			break;
		if (m_state == State::READY && (m_irr & mask) && !(m_imr & mask))
		{
			m_current_level = irq;
			m_int = true;
			return;
		}
	}
	m_current_level = -1;
	m_int = false;
}

void V50Icu::set_irq_line(int irq, int state)
{
	// every call that changes the state ends in update(), so a line that stays where it was
	// changes nothing (the V50 sets the SCU's line after every timer edge)
	const uint8_t mask = 1 << irq;
	if (state && !(m_irq_lines & mask))
	{
		m_irr |= mask;
		m_irq_lines |= mask;
	}
	else if (!state && (m_irq_lines & mask))
	{
		m_irq_lines &= ~mask;
		m_irr &= ~mask;
	}
	else
		return;
	update();
}

uint8_t V50Icu::acknowledge()
{
	if (m_current_level != -1)
	{
		const uint8_t mask = 1 << m_current_level;
		if (!m_level_trig_mode)
			m_irr &= ~mask;
		if (!m_auto_eoi)
			m_isr |= mask;
		const uint8_t v = m_current_level + m_base;
		update();
		return v;
	}
	return m_base + 7;
}

uint8_t V50Icu::read(int offset)
{
	if (offset == 0)
	{
		if (m_ocw3 & 0x04)
		{
			uint8_t data = 0;
			if (m_current_level != -1)
			{
				data = 0x80 | m_current_level;
				if (!m_level_trig_mode)
					m_irr &= ~(1 << m_current_level);
				if (!m_auto_eoi)
					m_isr |= 1 << m_current_level;
				update();
			}
			m_ocw3 &= 0xfb;
			return data;
		}
		return (m_ocw3 & 0x01) ? (m_isr & ~m_imr) : m_irr;
	}
	return m_imr;
}

void V50Icu::write(int offset, uint8_t data)
{
	if (offset == 0)
	{
		if (data & 0x10)
		{
			m_imr = 0;
			m_isr = 0;
			m_level_trig_mode = (data & 0x08) ? 1 : 0;
			m_cascade = (data & 0x02) ? 0 : 1;
			m_icw4_needed = (data & 0x01) ? 1 : 0;
			m_state = State::ICW2;
			m_current_level = -1;
			m_irr = m_level_trig_mode ? m_irq_lines : 0;
			m_int = false;
		}
		else if (m_state == State::READY)
		{
			if ((data & 0x98) == 0x08)
			{
				if (data & 0x02)
					m_ocw3 = (m_ocw3 & 0xfe) | (data & 0x01);
				if (data & 0x04)
					m_ocw3 |= 0x04;
				if (data & 0x40)
					m_ocw3 = (m_ocw3 & 0xdf) | (data & 0x20);
			}
			else if ((data & 0x18) == 0x00)
			{
				int n = data & 7;
				uint8_t mask = 1 << n;
				switch (data & 0xe0)
				{
				case 0x00: m_prio = 0; break;
				case 0x20:
					for (n = 0, mask = 1 << m_prio; n < 8; n++, mask = (mask << 1) | (mask >> 7))
						if (m_isr & mask) { m_isr &= ~mask; break; }
					break;
				case 0x60: m_isr &= ~mask; break;
				case 0x80: m_prio = (m_prio + 1) & 7; break;
				case 0xa0:
					for (n = 0, mask = 1 << m_prio; n < 8; n++, mask = (mask << 1) | (mask >> 7))
						if (m_isr & mask) { m_isr &= ~mask; m_prio = (m_prio + 1) & 7; break; }
					break;
				case 0xc0: m_prio = (n + 1) & 7; break;
				case 0xe0:
					if (m_isr & mask) { m_isr &= ~mask; m_prio = (n + 1) & 7; }
					break;
				}
			}
		}
	}
	else
	{
		switch (m_state)
		{
		case State::ICW1: break;
		case State::ICW2:
			m_base = data & 0xf8;
			m_state = m_cascade ? State::ICW3 : (m_icw4_needed ? State::ICW4 : State::READY);
			break;
		case State::ICW3:
			m_state = m_icw4_needed ? State::ICW4 : State::READY;
			break;
		case State::ICW4:
			m_auto_eoi = (data & 0x02) ? 1 : 0;
			m_state = State::READY;
			break;
		case State::READY:
			m_imr = data;
			break;
		}
	}
	update();
}

// --- TCU ---------------------------------------------------------------------------------------

void V50Tcu::reset()
{
	for (auto &c : m_c)
		c = Counter();
}

void V50Tcu::set_out(int c, bool v)
{
	if (m_c[c].output != v)
	{
		m_c[c].output = v;
		if (on_out)
			on_out(c, v ? 1 : 0);
	}
}

void V50Tcu::load(int c)
{
	Counter &k = m_c[c];
	k.loaded = true;
	k.null_count = true;
	k.armed = true;
	if (k.mode == 0)
		set_out(c, false);
}

uint8_t V50Tcu::read(int offset)
{
	if (offset == 3)
		return 0xff;
	Counter &k = m_c[offset];
	uint16_t v = k.latched ? k.latch : k.value;
	uint8_t r;
	switch (k.rw)
	{
	case 1: r = v & 0xff; k.latched = false; break;
	case 2: r = v >> 8; k.latched = false; break;
	default:
		if (!k.read_msb) { r = v & 0xff; k.read_msb = true; }
		else { r = v >> 8; k.read_msb = false; k.latched = false; }
		break;
	}
	return r;
}

void V50Tcu::write(int offset, uint8_t data)
{
	if (offset == 3)
	{
		const int c = data >> 6;
		if (c == 3)
			return;   // read-back command: not used by the M1's OS
		Counter &k = m_c[c];
		const int rw = (data >> 4) & 3;
		if (rw == 0)
		{
			if (!k.latched) { k.latch = k.value; k.latched = true; k.read_msb = false; }
			return;
		}
		k.rw = rw;
		k.mode = (data >> 1) & 7;
		if (k.mode > 5)
			k.mode &= 3;
		k.bcd = data & 1;
		k.write_msb = false;
		k.read_msb = false;
		k.loaded = false;
		k.armed = false;
		set_out(c, k.mode != 0);
		return;
	}
	Counter &k = m_c[offset];
	switch (k.rw)
	{
	case 1: k.reload = (k.reload & 0xff00) | data; load(offset); break;
	case 2: k.reload = (k.reload & 0x00ff) | (data << 8); load(offset); break;
	default:
		if (!k.write_msb) { k.reload = (k.reload & 0xff00) | data; k.write_msb = true; if (k.mode == 0) set_out(offset, false); }
		else { k.reload = (k.reload & 0x00ff) | (data << 8); k.write_msb = false; load(offset); }
		break;
	}
}


// --- SCU ---------------------------------------------------------------------------------------

void V50Scu::reset()
{
	m_mode = 0;
	m_command = 0;
	m_simk = 0x03;
	m_mode_written = false;
	m_rx_full = m_tx_full = m_tx_shifting = m_overrun = false;
	m_tx_count = 0;
}

uint8_t V50Scu::read(int offset)
{
	switch (offset)
	{
	case 0: m_rx_full = false; return m_rx;
	case 1:
	{
		uint8_t s = 0;
		if (!m_tx_full) s |= 0x01;                       // TxRDY
		if (m_rx_full) s |= 0x02;                        // RxRDY
		if (!m_tx_full && !m_tx_shifting) s |= 0x04;     // TxEMPTY
		if (m_overrun) s |= 0x10;
		return s;
	}
	case 3: return m_simk;
	default: return 0;
	}
}

void V50Scu::write(int offset, uint8_t data)
{
	switch (offset)
	{
	case 0:
		m_tx = data;
		m_tx_full = true;
		break;
	case 1:
		m_command = data;
		if (data & 0x10) m_overrun = false;       // error reset
		break;
	case 2:
	{
		m_mode = data;
		m_mode_written = true;
		const int rate = data & 3;
		const int mul = rate == 1 ? 1 : rate == 2 ? 16 : rate == 3 ? 64 : 16;
		const int bits = 5 + ((data >> 2) & 3) + 2 + ((data & 0x10) ? 1 : 0) + (((data >> 6) & 3) >= 2 ? 1 : 0);
		m_clocks_per_byte = mul * bits;
		break;
	}
	case 3:
		m_simk = data;
		break;
	}
}

void V50Scu::clockTx()
{
	// transmitter: a byte leaves m_clocks_per_byte clocks after it entered the shift register
	if (!m_tx_shifting && m_tx_full && (m_command & 0x01))
	{
		m_tx_shifting = true;
		m_tx_full = false;
		m_tx_count = m_clocks_per_byte;
		if (on_transmit)
			on_transmit(m_tx);
	}
	if (m_tx_shifting && --m_tx_count <= 0)
		m_tx_shifting = false;
}

void V50Scu::receive_byte(uint8_t b)
{
	if (!(m_command & 0x04))
		return;   // receiver disabled
	if (m_rx_full)
		m_overrun = true;
	m_rx = b;
	m_rx_full = true;
}

// --- V50 ---------------------------------------------------------------------------------------

V50::V50(nec_bus &bus) : nec_cpu(bus)
{
	tcu.on_out = [this](int c, int s) { tout(c, s); };
	reset_all();
}

void V50::reset_all()
{
	reset();
	icu.reset();
	tcu.reset();
	scu.reset();
	m_TCKS = m_OPCN = m_OPSEL = m_OPHA = m_SULA = m_TULA = m_IULA = m_DULA = 0;
	m_intp = 0;
	m_tout1 = true;
	m_tcu_phase = 0;
	m_scu_phase = 0;
	update_int();
}

void V50::tout(int counter, int state)
{
	if (counter == 0)
		icu.set_irq_line(0, state);
	else if (counter == 1)
	{
		const bool rising = state && !m_tout1;
		m_tout1 = state;
		if (rising)
			scu.clock();
		if (m_OPCN & 0x08)
			icu.set_irq_line(2, state);
	}
	else if (counter == 2 && on_tout2)
		on_tout2(state);
	update_int();
}

void V50::set_intp(int n, int state)
{
	if (state) m_intp |= 1 << n; else m_intp &= ~(1 << n);
	if (n == 1 && (m_OPCN & 0x04)) { /* IR1 is the SCU's */ }
	else if (n == 2 && (m_OPCN & 0x08)) { /* IR2 is TOUT1 */ }
	else icu.set_irq_line(n, state);
	update_int();
}

void V50::update_int()
{
	if (m_OPCN & 0x04)
	{
		const bool s = scu.sint();
		if (icu.line(1) != s)
			icu.set_irq_line(1, s ? 1 : 0);
	}
	set_int_line(icu.int_out() ? 1 : 0);
}

bool V50::internal(offs_t a, int &which, int &offset) const
{
	if ((a >> 8) != m_OPHA)
		return false;
	const uint8_t lo = a & 0xff;
	if ((m_OPSEL & 0x02) && (lo & ~0x03) == (m_IULA & ~0x03)) { which = 1; offset = (lo >> 1) & 1; return true; }
	if ((m_OPSEL & 0x04) && (lo & ~0x07) == (m_TULA & ~0x07)) { which = 2; offset = (lo >> 1) & 3; return true; }
	if ((m_OPSEL & 0x08) && (lo & ~0x07) == (m_SULA & ~0x07)) { which = 3; offset = (lo >> 1) & 3; return true; }
	return false;
}

u8 V50::io_read_byte(offs_t a)
{
	if (a >= 0xfff0)
	{
		switch (a)
		{
		case 0xfff0: return m_TCKS;
		case 0xfff8: return m_SULA;
		case 0xfff9: return m_TULA;
		case 0xfffa: return m_IULA;
		case 0xfffb: return m_DULA;
		case 0xfffc: return m_OPHA;
		case 0xfffd: return m_OPSEL;
		case 0xfffe: return m_OPCN;
		default: return 0xff;
		}
	}
	int which, offset;
	if (internal(a, which, offset))
	{
		uint8_t v = 0xff;
		if (which == 1) v = icu.read(offset);
		else if (which == 2) v = tcu.read(offset);
		else if (which == 3) { v = scu.read(offset); update_int(); }
		return v;
	}
	return nec_cpu::io_read_byte(a);
}

u16 V50::io_read_word(offs_t a)
{
	int which, offset;
	if (a >= 0xfff0 || internal(a, which, offset))
		return io_read_byte(a) | (nec_cpu::io_read_byte((a + 1) & 0xffff) << 8);
	return nec_cpu::io_read_word(a);
}

void V50::io_write_byte(offs_t a, u8 v)
{
	if (a >= 0xfff0)
	{
		switch (a)
		{
		case 0xfff0: m_TCKS = v; break;
		case 0xfff8: m_SULA = v; break;
		case 0xfff9: m_TULA = v; break;
		case 0xfffa: m_IULA = v; break;
		case 0xfffb: m_DULA = v; break;
		case 0xfffc: m_OPHA = v; break;
		case 0xfffd: m_OPSEL = v; break;
		case 0xfffe: m_OPCN = v & 0x0f; update_int(); break;
		default: break;   // RFC, WMB, WCY1, WCY2: refresh and wait states, not modelled
		}
		return;
	}
	int which, offset;
	if (internal(a, which, offset))
	{
		if (which == 1) icu.write(offset, v);
		else if (which == 2) tcu.write(offset, v);
		else if (which == 3) scu.write(offset, v);
		update_int();
		return;
	}
	nec_cpu::io_write_byte(a, v);
}

void V50::io_write_word(offs_t a, u16 v)
{
	int which, offset;
	if (a >= 0xfff0 || internal(a, which, offset))
	{
		io_write_byte(a, v & 0xff);
		nec_cpu::io_write_byte((a + 1) & 0xffff, v >> 8);
		return;
	}
	nec_cpu::io_write_word(a, v);
}

template <typename Edge, typename Toggles>
void V50Tcu::tick(int n, Edge &&edge, Toggles &&toggles)
{
	// an output change, as set_out but to the caller's handler
	auto set_out = [&](int c, bool v) {
		if (m_c[c].output != v)
		{
			m_c[c].output = v;
			edge(c, v ? 1 : 0);
		}
	};
	for (int c = 0; c < 3; c++)
	{
		Counter &k = m_c[c];
		if (!k.loaded)
			continue;
		const uint32_t reload = k.reload ? k.reload : 0x10000;
		// n clocks with no event in them at once (the per-clock loop below gives the same values)
		if (!k.null_count)
		{
			const uint32_t v = k.value;
			if (k.mode == 2 && v > uint32_t(n) + 1)
			{
				k.value = uint16_t(v - uint32_t(n));
				continue;
			}
			if (k.mode == 3)
			{
				// the per-clock loop's square wave at once: down by two a clock, the output toggling
				// and the count reloading (even) when it reaches 0, t1 clocks from now and every h
				// clocks after
				const uint32_t w = v ? v : 0x10000;
				const uint32_t t1 = (w + 1) / 2;
				if (uint32_t(n) < t1)
				{
					k.value = uint16_t(w - 2u * uint32_t(n));
					continue;
				}
				uint32_t r = reload & ~1u;
				if (!r)
					r = 0x10000;
				const uint32_t h = r / 2, count = 1 + (uint32_t(n) - t1) / h;
				const uint32_t m = uint32_t(n) - t1 - (count - 1) * h;
				k.value = uint16_t(r - 2 * m);
				// the handler can take the run of edges at once (the output ends inverted when the
				// count is odd)
				const bool last = (count & 1) ? !k.output : k.output;
				if (toggles(c, count, last))
					k.output = last;
				else
					for (uint32_t i = 0; i < count; i++)
						set_out(c, !k.output);
				continue;
			}
			if ((k.mode == 0 || k.mode == 4) && (!k.armed || v > uint32_t(n)))
			{
				k.value = uint16_t(v - uint32_t(n));
				continue;
			}
			if (k.mode == 1 || k.mode == 5)
			{
				k.value = uint16_t(v - uint32_t(n));
				continue;
			}
		}
		for (int i = 0; i < n; i++)
		{
			if (k.null_count)
			{
				// the count is loaded on the first clock after it was written
				k.value = (uint16_t)reload;
				k.null_count = false;
				if (k.mode == 3)
					set_out(c, true);
				continue;
			}
			switch (k.mode)
			{
			case 0:
			case 4:
				k.value--;
				if (k.value == 0 && k.armed)
				{
					if (k.mode == 0) set_out(c, true);
					else { set_out(c, false); set_out(c, true); }
					k.armed = false;
				}
				break;
			case 2:
				k.value--;
				if (k.value == 1)
					set_out(c, false);
				else if (k.value == 0)
				{
					set_out(c, true);
					k.value = (uint16_t)reload;
				}
				break;
			case 3:
			{
				// square wave: counts down by two, toggling the output at each terminal count
				uint32_t v = k.value ? k.value : 0x10000;
				v = (v >= 2) ? v - 2 : 0;
				if (v == 0)
				{
					set_out(c, !k.output);
					v = reload & ~1u;
					if (!v) v = 0x10000;
				}
				k.value = (uint16_t)v;
				break;
			}
			default:
				k.value--;
				break;
			}
		}
	}
}

int V50::execute(int cycles)
{
	int done = 0;
	while (done < cycles)
	{
		// run in short slices so the timer, its interrupts and the serial unit stay close to the CPU
		const int slice = std::min(cycles - done, 16);
		const int used = run(slice);
		done += used > 0 ? used : slice;
		m_tcu_phase += used > 0 ? used : slice;
		const int div = tcu_divider();
		if (m_tcu_phase >= div)
		{
			const int n = m_tcu_phase / div;
			m_tcu_phase -= n * div;
			tcu.tick(
			    n, [this](int c, int state) { tout(c, state); },
			    [this](int c, uint32_t, bool last) {
				    // TOUT1's edges with only the idle SCU on them (not IR2): one interrupt update
				    // stands for them all, as nothing between them changes what it reads
				    if (c != 1 || (m_OPCN & 0x08) || scu.busy())
					    return false;
				    m_tout1 = last;
				    update_int();
				    return true;
			    });
		}
		update_int();
	}
	return done;
}

} // namespace korgm1
