// NEC V50 (uPD70216): the V30 core (core/nec, from MAME) with the on-chip peripherals the Korg M1's
// OS uses: the interrupt controller (ICU, an 8259), the timer/counter (TCU, an 8254) and the serial
// unit (SCU, an 8251 in asynchronous mode), mapped by the OPHA/OPSEL/xULA registers at 0xFFF0-0xFFFF
// as MAME's v5x.cpp maps them (BSD-3-Clause, R. Belmont, Patrick Mackinlay and others). The DMA unit
// is left out: the M1's OS leaves it disabled (OPSEL = 0x0E).
#ifndef LEMUS_KORGM1_V50_H
#define LEMUS_KORGM1_V50_H

#pragma once

#include "nec/nec.h"
#include "stateio.h"

#include <array>
#include <cstdint>
#include <functional>

namespace korgm1 {

// 8259-type interrupt controller, x86 mode, as MAME's pic8259 (single, no cascade).
class V50Icu
{
public:
	void reset();
	uint8_t read(int offset);
	void write(int offset, uint8_t data);
	void set_irq_line(int irq, int state);
	uint8_t acknowledge();
	bool int_out() const { return m_int; }
	bool line(int irq) const { return (m_irq_lines >> irq) & 1; }
	void serialize(StateIo &io)
	{
		io.all(m_state, m_isr, m_irr, m_prio, m_imr, m_irq_lines, m_ocw3, m_level_trig_mode, m_cascade, m_icw4_needed, m_base, m_auto_eoi, m_current_level, m_int);
	}

private:
	void update();

	enum class State : uint8_t { ICW1, ICW2, ICW3, ICW4, READY };
	State m_state = State::ICW1;
	uint8_t m_isr = 0, m_irr = 0, m_prio = 0, m_imr = 0, m_irq_lines = 0, m_ocw3 = 2;
	uint8_t m_level_trig_mode = 0, m_cascade = 0, m_icw4_needed = 0, m_base = 0;
	uint8_t m_auto_eoi = 0;
	int m_current_level = -1;
	bool m_int = false;
};

// 8254-type timer/counter. Counters are clocked by tick() at the TCU input rate.
class V50Tcu
{
public:
	void reset();
	uint8_t read(int offset);
	void write(int offset, uint8_t data);
	// advance every counter by n input clocks: edge(c, state) on each output edge; a square
	// wave's run of edges goes to toggles(c, count, last) first, which returns true if it took them
	template <typename Edge, typename Toggles>
	void tick(int n, Edge &&edge, Toggles &&toggles);
	std::function<void(int counter, int state)> on_out;
	bool out(int c) const { return m_c[size_t(c)].output; }
	void serialize(StateIo &io) { io.io(m_c); }

private:
	struct Counter
	{
		uint8_t mode = 0, rw = 3, bcd = 0;
		uint16_t reload = 0, value = 0, latch = 0;
		bool latched = false, read_msb = false, write_msb = false;
		bool loaded = false, null_count = true, output = true, gate = true;
		uint8_t lsb_written = 0;
		bool armed = false;
	};
	void set_out(int c, bool v);
	void load(int c);
	std::array<Counter, 3> m_c;
};

// 8251-type serial unit, asynchronous only, as the V50's SCU (data, status/command, mode, mask).
class V50Scu
{
public:
	void reset();
	uint8_t read(int offset);
	void write(int offset, uint8_t data);
	// one tick of the transmit/receive clock (TCU output 1): nothing to do unless a byte is waiting
	// or on its way out
	void clock()
	{
		if (busy())
			clockTx();
	}
	bool busy() const { return m_tx_shifting || m_tx_full; }
	void receive_byte(uint8_t b);     // a whole received byte (MIDI in)
	bool sint() const
	{
		// SIMK bit 0 masks the receive interrupt, bit 1 the transmit interrupt
		const bool rx = m_rx_full && !(m_simk & 0x01);
		const bool tx = !m_tx_full && (m_command & 0x01) && !(m_simk & 0x02);
		return rx || tx;
	}
	std::function<void(uint8_t)> on_transmit;
	bool rx_busy() const { return m_rx_full; }
	void serialize(StateIo &io)
	{
		io.all(m_mode, m_command, m_simk, m_mode_written, m_rx, m_tx, m_rx_full, m_tx_full, m_tx_shifting, m_overrun, m_tx_count, m_clocks_per_byte);
	}

private:
	void clockTx();
	uint8_t m_mode = 0, m_command = 0, m_simk = 0x03;
	bool m_mode_written = false;
	uint8_t m_rx = 0, m_tx = 0;
	bool m_rx_full = false, m_tx_full = false, m_tx_shifting = false, m_overrun = false;
	int m_tx_count = 0;
	int m_clocks_per_byte = 160;   // x16, 10 bits
};

class V50 : public nec_cpu
{
public:
	explicit V50(nec_bus &bus);

	void reset_all();
	// run for `cycles` CPU clocks, ticking the TCU at its input rate
	int execute(int cycles);
	// external interrupt pins INTP1-7 (ICU IR1-7 as OPCN routes them)
	void set_intp(int n, int state);

	std::function<void(int)> on_tout2;   // the TOUT2 pin (on the M1 it is INTP2: the system tick)

	V50Icu icu;
	V50Tcu tcu;
	V50Scu scu;
	uint8_t TCKS() const { return m_TCKS; }
	// the TCU's input divider from the CPU clock (TCKS bits 0-1): CPU clock / (2 << (TCKS & 3)),
	// MAME's device clock (twice the CPU clock) / (4 << (TCKS & 3))
	int tcu_divider() const { return 2 << (m_TCKS & 3); }
	void serialize(StateIo &io)
	{
		nec_cpu::serialize(io);
		icu.serialize(io);
		tcu.serialize(io);
		scu.serialize(io);
		io.all(m_TCKS, m_OPCN, m_OPSEL, m_OPHA, m_SULA, m_TULA, m_IULA, m_DULA, m_intp, m_tout1, m_tcu_phase, m_scu_phase);
	}

protected:
	u8 io_read_byte(offs_t a) override;
	u16 io_read_word(offs_t a) override;
	void io_write_byte(offs_t a, u8 v) override;
	void io_write_word(offs_t a, u16 v) override;
	u8 standard_irq_vector() override { return icu.acknowledge(); }

private:
	bool internal(offs_t a, int &which, int &offset) const;
	void update_int();
	void tout(int counter, int state);

	uint8_t m_TCKS = 0, m_OPCN = 0, m_OPSEL = 0, m_OPHA = 0, m_SULA = 0, m_TULA = 0, m_IULA = 0, m_DULA = 0;
	uint8_t m_intp = 0;
	bool m_tout1 = true;
	int m_tcu_phase = 0;
	int m_scu_phase = 0;
};

} // namespace korgm1

#endif
