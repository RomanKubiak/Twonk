// license:BSD-3-Clause
// copyright-holders:Bryan McPhail
// The NEC V20/V30 core from MAME (src/devices/cpu/nec/nec.cpp), its execution loop and interrupt
// entry kept as MAME has them, outside MAME's device framework: the bus is nec_bus (nec.h).
// The instruction files are MAME's (tools/port_nec.py).

#include "nec.h"

#include <algorithm>
#include <iterator>

namespace korgm1 {

typedef uint8_t BOOLEAN;
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;

template <typename T> constexpr T BIT(T x, unsigned n) { return (x >> n) & 1; }
#define LOG_BUSLOCK 0
#define LOGMASKED(...) do { } while (0)

#include "necpriv.inc"

static uint8_t parity_table[256];

#include "necmodrm.h"

nec_cpu::nec_cpu(nec_bus &bus)
	: m_bus(bus)
	, m_chip_type(V30_TYPE)
{
	m_program_space.bus = &bus;
	static bool tables = false;
	if (!tables)
	{
		static const WREGS wreg_name[8] = { AW, CW, DW, BW, SP, BP, IX, IY };
		static const BREGS breg_name[8] = { AL, CL, DL, BL, AH, CH, DH, BH };
		for (unsigned i = 0; i < 256; i++)
		{
			unsigned c = 0;
			for (unsigned j = i; j > 0; j >>= 1)
				if (j & 1) c++;
			parity_table[i] = !(c & 1);
		}
		for (unsigned i = 0; i < 256; i++)
		{
			Mod_RM.reg.b[i] = breg_name[(i & 0x38) >> 3];
			Mod_RM.reg.w[i] = wreg_name[(i & 0x38) >> 3];
		}
		for (unsigned i = 0xc0; i < 0x100; i++)
		{
			Mod_RM.RM.w[i] = wreg_name[i & 7];
			Mod_RM.RM.b[i] = breg_name[i & 7];
		}
		tables = true;
	}
	std::memset(m_regs.w, 0, sizeof(m_regs.w));
	std::memset(m_sregs, 0, sizeof(m_sregs));
	reset();
}

void nec_cpu::prefetch()
{
	m_prefetch_count--;
}

void nec_cpu::do_prefetch()
{
	while (m_prefetch_count < 0)
	{
		m_prefetch_count++;
		if (m_cur_cycles > m_prefetch_cycles)
			m_cur_cycles -= m_prefetch_cycles;
		else
			m_icount -= m_prefetch_cycles;
	}

	if (m_prefetch_reset)
	{
		m_prefetch_count = 0;
		m_prefetch_reset = 0;
		return;
	}

	while (m_cur_cycles >= m_prefetch_cycles && m_prefetch_count < m_prefetch_size)
	{
		m_cur_cycles -= m_prefetch_cycles;
		m_prefetch_count++;
	}
}

uint8_t nec_cpu::fetch()
{
	prefetch();
	return m_program->read_byte((Sreg(PS) << 4) + m_ip++);
}

uint16_t nec_cpu::fetchword()
{
	uint16_t r = fetch();
	r |= (fetch() << 8);
	return r;
}

#include "necinstr.h"
#include "necmacro.h"
#include "necea.h"

uint8_t nec_cpu::fetchop()
{
	prefetch();
	return m_program->read_byte((Sreg(PS) << 4) + m_ip++);
}

void nec_cpu::reset()
{
	// the V30 leaves its general registers undefined on reset
	m_ip = 0;
	m_prev_ip = 0;
	m_rep_ip = 0;
	m_TF = 0;
	m_IF = 0;
	m_DF = 0;
	m_MF = 1;
	m_em = 1;
	m_SignVal = 0;
	m_AuxVal = 0;
	m_OverVal = 0;
	m_ZeroVal = 1;
	m_CarryVal = 0;
	m_ParityVal = 1;
	m_pending_irq = 0;
	m_nmi_state = 0;
	m_irq_state = 0;
	m_poll_state = 1;
	m_halted = 0;
	m_rep_params = 0;
	m_no_interrupt = 0;
	m_io_retry = false;
	m_io_word_pending = false;
	m_io_word_latch = 0;
	m_cur_cycles = 0;
	m_prefetch_count = 0;
	m_prefetch_reset = 0;
	m_prefix_base = 0;
	m_seg_prefix = 0;

	Sreg(PS) = 0xffff;
	Sreg(SS) = 0;
	Sreg(DS0) = 0;
	Sreg(DS1) = 0;

	CHANGE_PC;
}

void nec_cpu::nec_interrupt(unsigned int_num, int/*INTSOURCES*/ source)
{
	uint32_t dest_seg, dest_off;

	m_rep_params = 0;
	i_pushf();
	m_TF = m_IF = 0;
	m_MF = 1;

	if (source == INT_IRQ)  /* get vector */
		int_num = standard_irq_callback(0, PC());
	debugger_exception_hook(int_num);

	dest_off = read_mem_word(int_num * 4);
	dest_seg = read_mem_word(int_num * 4 + 2);

	PUSH(Sreg(PS));
	PUSH(m_ip);
	m_prev_ip = m_ip = (WORD)dest_off;
	Sreg(PS) = (WORD)dest_seg;
	CHANGE_PC;
}

void nec_cpu::nec_trap()
{
	(this->*s_nec_instruction[fetchop()])();
	nec_interrupt(NEC_TRAP_VECTOR, BRK);
}

void nec_cpu::nec_brk(unsigned int_num)
{
	m_em = 0;
	m_MF = 0;
	i_pushf();
	PUSH(Sreg(PS));
	PUSH(m_ip);
	m_prev_ip = m_ip = read_mem_word(int_num * 4);
	Sreg(PS) = read_mem_word(int_num * 4 + 2);
	CHANGE_PC;
}

void nec_cpu::external_int()
{
	if (m_pending_irq & NMI_IRQ)
	{
		nec_interrupt(NEC_NMI_VECTOR, NMI_IRQ);
		m_pending_irq &= ~NMI_IRQ;
	}
	else if (m_pending_irq)
	{
		nec_interrupt((uint32_t)-1, INT_IRQ);
		m_irq_state = CLEAR_LINE;
		m_pending_irq &= ~INT_IRQ;
	}
}

#include "necinstr.hxx"
#include "nec80inst.hxx"

void nec_cpu::set_int_line(int state)
{
	m_irq_state = state;
	if (state == CLEAR_LINE)
		m_pending_irq &= ~INT_IRQ;
	else
	{
		m_pending_irq |= INT_IRQ;
		m_halted = 0;
	}
}

void nec_cpu::set_nmi_line(int state)
{
	if (m_nmi_state == (uint32_t)state)
		return;
	m_nmi_state = state;
	if (state != CLEAR_LINE)
	{
		m_pending_irq |= NMI_IRQ;
		m_halted = 0;
	}
}

u16 nec_cpu::io_read_word(offs_t a)
{
	if (!(a & 1))
		return m_bus.io_read_word(a);
	return io_read_byte(a) | (io_read_byte((a + 1) & 0xffff) << 8);
}

void nec_cpu::io_write_word(offs_t a, u16 v)
{
	if (!(a & 1))
	{
		m_bus.io_write_word(a, v);
		return;
	}
	io_write_byte(a, v & 0xff);
	io_write_byte((a + 1) & 0xffff, v >> 8);
}

int nec_cpu::run(int cycles)
{
	m_icount = cycles;
	if (m_halted)
	{
		m_icount = 0;
		return cycles;
	}

	while (m_icount > 0)
	{
		m_prev_ip = m_ip;

		if (m_pending_irq && m_no_interrupt == 0)
		{
			if (m_pending_irq & NMI_IRQ)
				external_int();
			else if (m_IF)
				external_int();
		}

		if (m_no_interrupt)
			m_no_interrupt--;

		m_cur_cycles = 0;

		if (m_rep_params)
			cont_rep();
		else
		{
			if (m_MF)
				(this->*s_nec_instruction[fetchop()])();
			else
				(this->*s_nec80_instruction[fetchop()])();
		}
		do_prefetch();
		if (m_halted)
			break;
	}
	return cycles - m_icount;
}

void nec_cpu::serialize(korgm1::StateIo &io)
{
	io.all(m_regs, m_sregs, m_ip, m_prev_ip, m_rep_ip, m_SignVal, m_AuxVal, m_OverVal, m_ZeroVal, m_CarryVal, m_ParityVal);
	io.all(m_TF, m_IF, m_DF, m_MF, m_pending_irq, m_nmi_state, m_irq_state, m_poll_state, m_no_interrupt, m_halted, m_rep_params);
	io.all(m_io_retry, m_io_word_pending, m_io_word_latch, m_icount, m_cur_cycles, m_prefetch_cycles, m_prefetch_count, m_prefetch_reset);
	io.all(m_prefix_base, m_seg_prefix, m_EA, m_EO, m_E16, m_em, m_xa);
}

} // namespace korgm1
