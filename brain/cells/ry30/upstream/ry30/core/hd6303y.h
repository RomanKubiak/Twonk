// license:BSD-3-Clause
// copyright-holders:Aaron Giles (MAME m6800/m6801 cores), standalone port (first for the DX7
// emulator, then the HD6301X peripherals for the TR-707)
//
// Hitachi HD6303Y (port: the HD6303X core extended to MAME's hd6303y_cpu_device: 256 bytes
// of internal RAM at 0x40-0x13f, an 8-bit DDR2, port 5 with its DDR (0x20), the port 6 control/
// status register (0x21) with its IS flag and interrupt, and TRCSR2 (0x1e) kept as a plain
// register as MAME leaves it). What follows describes the HD6303X it started from.
//
// Hitachi HD6303X: the 6301 instruction set (AIM/OIM/EIM/TIM, XGDX, SLP, TRAP) with the HD6301X
// on-chip peripherals, as MAME's src/devices/cpu/m6800 (m6800.cpp, m6801.cpp, 6800ops.hxx)
// implements its hd6303x_cpu_device (hd6301x_cpu_device with the hd6303x_io map): 192 bytes of
// internal RAM at 0x40-0xff, port 2 (2-bit DDR), port 5 (input only; P50/P51 read IRQ1/IRQ2),
// port 6, the 16-bit free-running counter with output compare 1 and 2, input capture and
// overflow, the 8-bit timer 2 (T2CNT, TCONR, TCSR3, TOUT3 on P26), the SCI (its clock from the
// prescaler or timer 2), RMCR/TRCSR, the RAM control register (IRQ1 and IRQ2 enables), and IRQ1,
// IRQ2, NMI, TIN, and STBY. Ports 1, 3, 4 and 7 are the HD6303X's address/data bus and are not
// registers. MAME's device framework is replaced by a small Bus interface. Behaviour, including
// MAME's open questions (see the TODO list in hd6303x.cpp), is unchanged; the few additions are
// marked "port:" in the source.
//
// Clocking: run() counts E cycles (the crystal / 4; the TR-707's 4 MHz crystal gives E = 1 MHz).
// The free-running counter, timer 2, the SCI's internal clock and the optional external SCI
// clock generator all advance from those cycles inside the core.
#pragma once

#include <cstddef>
#include <cstdint>

namespace ry30::hd6303y {

// Input lines (MAME: M6800_IRQ_LINE, M6801_TIN_LINE, M6801_IS3_LINE, M6801_STBY_LINE,
// INPUT_LINE_NMI). For IRQ1, NMI, IS3 and STBY `true` = asserted (/IRQ1, /NMI, /IS3, /STBY
// pulled low); IRQ1 is a level, NMI and IS3 act on the asserting edge, STBY latches until reset.
// TIN (P20, input capture) takes the pin level: TCSR IEDG = 0 captures on the falling edge
// (true -> false), IEDG = 1 on the rising edge.
enum Line { IRQ1 = 0, TIN = 1, IS3 = 2, STBY = 3, NMI = 4, IRQ2 = 5 };

// Interrupt vectors (big endian words): 0xfffe reset, 0xfffc NMI, 0xfffa SWI, 0xfff8 IRQ1,
// 0xfff6 ICI (input capture), 0xfff4 OCI (output compare 1 or 2), 0xfff2 TOI (overflow),
// 0xfff0 SCI (RDRF/ORFE/TDRE), 0xffee TRAP (illegal opcode), 0xffec CMI (timer 2 match),
// 0xffea IRQ2.

class Bus {
public:
	virtual ~Bus() = default;

	// The external bus: every address the chip does not decode itself. MAME's HD6303X decodes
	// reads of 0x01, 0x03, 0x08-0x12, 0x14-0x17 and 0x19-0x1d, writes of 0x01, 0x03, 0x08-0x0c,
	// 0x0f-0x11, 0x13, 0x14, 0x16, 0x17 and 0x19-0x1d (the rest of 0x00-0x3f falls through to the
	// external bus as in MAME), and 0x40-0xff (internal RAM).
	virtual uint8_t read(uint16_t addr) = 0;
	virtual void write(uint16_t addr, uint8_t data) = 0;
	// Side-effect-free read for tools (disassembly, traces). Defaults to read().
	virtual uint8_t peek(uint16_t addr) { return read(addr); }

	// Ports: 1 = P2, 4 = P5 (input only), 5 = P6 (0, 2, 3 are unused on the HD6303X: its P1, P3
	// and P4 are the bus).
	// portRead returns the pin levels (MAME in_pN_cb, default 0xff); the chip mixes in its
	// outputs through the data direction register.
	virtual uint8_t portRead(int port) { (void)port; return 0xff; }
	// portWrite is MAME's out_pN_cb: `data` has 1s on the input pins ((latch & ddr) | ~ddr;
	// for P2 the chip's own (latch & ddr) | ~ddr masked to the 5 bits, with P24 = TX when the
	// transmitter is enabled), `ddr` is the output mask.
	virtual void portWrite(int port, uint8_t data, uint8_t ddr) { (void)port; (void)data; (void)ddr; }

	// SCI transmit line (P24) level, called when it changes (MAME out_ser_tx_cb).
	virtual void serialTxLine(bool level) { (void)level; }
	// port: the byte whose stop bit has just started (the frame has been shifted out).
	virtual void serialTx(uint8_t data) { (void)data; }
	// SC2/OS3 output strobe of the port 3 handshake (MAME out_sc2_cb).
	virtual void sc2(bool state) { (void)state; }
	// STBY notifier (MAME standby_cb): true when the chip enters standby, false on reset.
	virtual void standby(bool state) { (void)state; }

	// Called before every instruction when Cpu::setTrace(true) (MAME's debugger hook).
	virtual void trace(uint16_t pc) { (void)pc; }
};

class Cpu {
public:
	static constexpr int kRxQueueSize = 8192; // a 32-voice bulk dump is 4104 bytes

	explicit Cpu(Bus &bus);

	// Optional fast path: reads of [base, base + size) come from `data` without calling the Bus
	// (and writes there are dropped, as MAME's ROM entries do). Nothing is copied. base >= 0x100.
	void mapRom(uint16_t base, const uint8_t *data, uint32_t size);

	void reset();

	// Runs at least `cycles` E cycles and at least one instruction (MAME's execute loop is a
	// do-while: an interrupt taken at the start of run() is followed by the handler's first
	// instruction). Instructions are not split, so the return value (the cycles used) can exceed
	// `cycles` by up to one instruction plus an interrupt entry: carry the excess into the next
	// slice. Behaviour does not depend on the slice length.
	int run(int cycles);

	// Input lines. Changing a line during run() (from a Bus callback) makes the core re-check
	// its interrupts before the next instruction, as MAME's synced set_input_line does by
	// ending the timeslice.
	void setInput(Line line, bool asserted);

	// --- SCI clocking ---------------------------------------------------------------------------
	// With RMCR CC = 11 the SCI is clocked from P22 at 8x the bit rate (MAME m_sclk_divider = 8).
	// Two ways to feed it:
	//  - clockSerial(): MAME's clock_serial(), one P22 clock pulse. Call it from the board if it
	//    produces the clock itself.
	//  - setExternalSerialClock(hz, eHz): a free-running P22 clock generated inside the core,
	//    phase-accumulated per E cycle (32.32 fixed point), so the bit ticks land on the right
	//    instruction boundary whatever the board's run() slicing. For the DX7: 250 kHz and
	//    E = 9.4265 MHz / 8, i.e. 31.25 kbaud. 0 turns it off.
	// The pulses are only counted while RMCR selects the external clock, as in MAME. Use one
	// source or the other, not both.
	void clockSerial();
	void setExternalSerialClock(double clockHz, double eClockHz);

	// --- SCI receive input ----------------------------------------------------------------------
	// port: by default the receiver (and port 2 bit 3 reads) see a serial line driven from an
	// internal queue: each pushed byte goes out as start bit, 8 data bits (LSB first) and stop
	// bit, one bit per SCI bit tick, back to back. Push bytes when they arrive (between run()
	// slices). While the SCI has no bit clock the queued bytes wait (on the real thing they
	// would be lost). With setSerialRxFromPin(true) the receiver samples P23 through
	// Bus::portRead(1) instead, exactly as MAME.
	bool pushSerialRx(uint8_t data); // false if the queue is full
	int serialRxPending() const { return m_rxCount + (m_rxFrameBits ? 1 : 0); }
	// port: the receive data register holds a byte the firmware hasn't read yet (TRCSR RDRF).
	bool serialRxFull() const { return (m_trcsr & 0x80) != 0; }
	void clearSerialRx() { m_rxHead = m_rxCount = 0; }
	void setSerialRxFromPin(bool fromPin) { m_rxFromPin = fromPin; }

	// MAME in_pN_override_mask: pins forced to inputs whatever the DDR says.
	void setPortDdrOverride(int port, uint8_t mask) { m_port_ddr_override[port & 3] = mask; }

	// Tools.
	void setTrace(bool on) { m_trace = on; }
	uint8_t peek(uint16_t addr); // no side effects
	uint16_t pc() const { return m_pc; }
	uint16_t ppc() const { return m_ppc; }
	uint16_t sp() const { return m_s; }
	uint16_t x() const { return m_x; }
	uint8_t a() const { return m_a; }
	uint8_t b() const { return m_b; }
	uint16_t d() const { return uint16_t((m_a << 8) | m_b); }
	uint8_t cc() const { return m_cc; }
	bool waiting() const { return (m_wai_state & (M6800_WAI | M6800_SLP)) != 0; }
	bool inStandby() const { return m_standby; }
	int trapCount() const { return m_trapCount; } // illegal opcodes executed since construction
	uint32_t counter() const { return m_counter & 0xffff; }
	uint8_t portLatch(int port) const { return m_port_data[port & 3]; }
	uint8_t portDdr(int port) const { return m_port_ddr[port & 3]; }
	const uint8_t *ram() const { return m_ram; }
	uint8_t *ram() { return m_ram; }
	// Debug setters (tests).
	void setPc(uint16_t v) { m_pc = v; }
	void setSp(uint16_t v) { m_s = v; }
	void setX(uint16_t v) { m_x = v; }
	void setA(uint8_t v) { m_a = v; }
	void setB(uint8_t v) { m_b = v; }
	void setCc(uint8_t v) { m_cc = v; }

	// Serialisable state (everything but the configuration: ROM mapping, external clock rate,
	// RX source).
	struct State {
		uint16_t pc, ppc, s, x, ea;
		uint8_t a, b, cc, waiState, nmiState, nmiPending;
		uint8_t irqState[6];
		uint8_t ram[256];
		uint8_t portDdr[4], portData[4], portDdrOverride[4];
		uint8_t p3csr, tcsr, pendingTcsr, ramCtrl;
		uint32_t counter, outputCompare, timerOver, timerNext;
		uint16_t inputCapture;
		uint8_t pendingIsfClear, port3Latched, port2Written;
		uint8_t trcsr, rmcr, rdr, tdr, rsr, tshr;
		int32_t rxbits, txbits, txstate, trcsrReadTdre, trcsrReadOrfe, trcsrReadRdrf, tx, sciClocks;
		uint8_t useExtSerclock, latch09, is3State, standby;
		// port: the SCI's internal clock (MAME's emu_timer), the P22 generator phase, the RX line.
		uint8_t sciTimerOn, rxLine, txByte, pad0;
		int32_t sciPeriod, sciLeft;
		uint64_t extClkAcc;
		uint16_t rxFrame;
		int32_t rxFrameBits;
		int32_t rxHead, rxCount;
		uint8_t rxQueue[kRxQueueSize];
		// HD6301X
		uint8_t tcsr2, pendingTcsr2, t2cnt, tconr, tcsr3, tout3, t2cntWritten, pad1;
		uint32_t outputCompare2;
		uint8_t p6Ddr, p6Data, p5Ddr, p5Data, p6csr, trcsr2, pad2[2];
	};
	void save(State &s) const;
	void load(const State &s);

private:
	typedef void (Cpu::*OpFunc)();
	static const OpFunc s_insn[256];
	static const uint8_t s_cycles[256];
	static const uint8_t s_flags8i[256];
	static const uint8_t s_flags8d[256];

	enum { M6800_WAI = 8, M6800_SLP = 0x10 };

	// memory
	uint8_t rm(uint16_t addr);
	void wm(uint16_t addr, uint8_t data);
	uint16_t rm16(uint16_t addr) { return uint16_t((rm(addr) << 8) | rm(uint16_t(addr + 1))); }
	void wm16(uint16_t addr, uint16_t data) { wm(addr, uint8_t(data >> 8)); wm(uint16_t(addr + 1), uint8_t(data)); }
	uint8_t immbyte() { return rm(m_pc++); }
	uint16_t immword() { const uint16_t w = rm16(m_pc); m_pc += 2; return w; }
	void pushbyte(uint8_t b) { wm(m_s, b); --m_s; }
	void pushword(uint16_t w) { pushbyte(uint8_t(w)); pushbyte(uint8_t(w >> 8)); }
	uint8_t pullbyte() { ++m_s; return rm(m_s); }
	uint16_t pullword() { const uint16_t h = pullbyte(); return uint16_t((h << 8) | pullbyte()); }
	uint16_t getD() const { return uint16_t((m_a << 8) | m_b); }
	void setD(uint16_t v) { m_a = uint8_t(v >> 8); m_b = uint8_t(v); }
	uint8_t regRead(uint8_t offset, bool sideEffects);
	void regWrite(uint8_t offset, uint8_t data);

	// m6800 core
	void enter_interrupt(uint16_t irq_vector);
	void check_irq_lines();
	bool check_irq1_enabled() const { return m_irq_state[IRQ1] != 0 && (m_ram_ctrl & 1); } // HD6301X
	void execute_one();
	void take_trap() { enter_interrupt(0xffee); }

	// m6801 peripherals
	bool check_irq2_ici() const;
	bool check_irq2_oci() const;
	bool check_irq2_toi() const;
	bool check_irq2_sci() const;
	void check_irq2();
	void take_irq2(uint16_t irq_vector);
	void increment_counter(int amount);
	void eat_cycles();
	void cleanup_counters();
	void set_timer_event();
	void modified_counters();
	void check_timer_event();
	void set_rmcr(uint8_t data);
	void write_port2();
	int m6801_rx();
	void serial_transmit();
	void serial_receive();
	void sci_tick();
	void sci_clock_internal(uint8_t divider);
	void reset_sci_timer();
	void set_os3(int state) { m_bus.sc2(state != 0); }
	void sci_advance(int amount); // port: runs the SCI clocks for `amount` E cycles
	int sci_cycles_to_tick() const; // port: E cycles until the next SCI bit tick (or a large number)
	void rx_line_tick(); // port: the queue-driven RX line

	void p1_ddr_w(uint8_t data);
	uint8_t p1_data_r();
	void p1_data_w(uint8_t data);
	void p2_ddr_w(uint8_t data);
	uint8_t p2_data_r();
	void p2_data_w(uint8_t data);
	void p3_ddr_w(uint8_t data);
	uint8_t p3_data_r(bool sideEffects);
	void p3_data_w(uint8_t data);
	uint8_t p3_csr_r(bool sideEffects);
	void p3_csr_w(uint8_t data);
	void p4_ddr_w(uint8_t data);
	uint8_t p4_data_r();
	void p4_data_w(uint8_t data);
	uint8_t tcsr_r(bool sideEffects);
	void tcsr_w(uint8_t data);
	uint8_t ch_r(bool sideEffects);
	uint8_t cl_r();
	void ch_w(uint8_t data);
	void cl_w(uint8_t data);
	uint8_t ocrh_r();
	uint8_t ocrl_r();
	void ocrh_w(uint8_t data);
	void ocrl_w(uint8_t data);
	uint8_t icrh_r(bool sideEffects);
	uint8_t icrl_r();
	uint8_t sci_rmcr_r();
	void sci_rmcr_w(uint8_t data);
	uint8_t sci_trcsr_r(bool sideEffects);
	void sci_trcsr_w(uint8_t data);
	uint8_t sci_rdr_r(bool sideEffects);
	void sci_tdr_w(uint8_t data);
	uint8_t rcr_r();
	void rcr_w(uint8_t data);
	// HD6301X
	void p2_ddr_2bit_w(uint8_t data);
	uint8_t p5_data_r();
	void p5_ddr_w(uint8_t data);
	void p5_data_w(uint8_t data);
	uint8_t p6_csr_r(bool sideEffects);
	void p6_csr_w(uint8_t data);
	void clear_pending_isf();
	void p6_ddr_w(uint8_t data);
	uint8_t p6_data_r();
	void p6_data_w(uint8_t data);
	uint8_t tcsr2_r(bool sideEffects);
	void tcsr2_w(uint8_t data);
	uint8_t ocr2h_r();
	uint8_t ocr2l_r();
	void ocr2h_w(uint8_t data);
	void ocr2l_w(uint8_t data);
	void increment_t2cnt(int amount);
	uint8_t t2cnt_r();
	void t2cnt_w(uint8_t data);
	void tconr_w(uint8_t data);
	uint8_t tcsr3_r();
	void tcsr3_w(uint8_t data);

	// opcodes (6800ops.hxx, the ones the HD6301/HD6303 table uses)
	void aba(); void abx(); void adca_di(); void adca_ex(); void adca_im(); void adca_ix();
	void adcb_di(); void adcb_ex(); void adcb_im(); void adcb_ix(); void adda_di(); void adda_ex();
	void adda_im(); void adda_ix(); void addb_di(); void addb_ex(); void addb_im(); void addb_ix();
	void addd_di(); void addd_ex(); void addd_im(); void addd_ix(); void aim_di(); void aim_ix();
	void anda_di(); void anda_ex(); void anda_im(); void anda_ix(); void andb_di(); void andb_ex();
	void andb_im(); void andb_ix(); void asl_ex(); void asl_ix(); void asla(); void aslb(); void asld();
	void asr_ex(); void asr_ix(); void asra(); void asrb(); void bcc(); void bcs(); void beq();
	void bge(); void bgt(); void bhi(); void bita_di(); void bita_ex(); void bita_im(); void bita_ix();
	void bitb_di(); void bitb_ex(); void bitb_im(); void bitb_ix(); void ble(); void bls(); void blt();
	void bmi(); void bne(); void bpl(); void bra(); void brn(); void bsr(); void bvc(); void bvs();
	void cba(); void clc(); void cli(); void clr_ex(); void clr_ix(); void clra(); void clrb(); void clv();
	void cmpa_di(); void cmpa_ex(); void cmpa_im(); void cmpa_ix(); void cmpb_di(); void cmpb_ex();
	void cmpb_im(); void cmpb_ix(); void com_ex(); void com_ix(); void coma(); void comb(); void daa();
	void dec_ex(); void dec_ix(); void deca(); void decb(); void des(); void dex(); void eim_di();
	void eim_ix(); void eora_di(); void eora_ex(); void eora_im(); void eora_ix(); void eorb_di();
	void eorb_ex(); void eorb_im(); void eorb_ix(); void inc_ex(); void inc_ix(); void inca(); void incb();
	void ins(); void inx(); void jmp_ex(); void jmp_ix(); void jsr_di(); void jsr_ex(); void jsr_ix();
	void lda_di(); void lda_ex(); void lda_im(); void lda_ix(); void ldb_di(); void ldb_ex(); void ldb_im();
	void ldb_ix(); void ldd_di(); void ldd_ex(); void ldd_im(); void ldd_ix(); void lds_di(); void lds_ex();
	void lds_im(); void lds_ix(); void ldx_di(); void ldx_ex(); void ldx_im(); void ldx_ix(); void lsr_ex();
	void lsr_ix(); void lsra(); void lsrb(); void lsrd(); void mul(); void neg_ex(); void neg_ix();
	void nega(); void negb(); void nop(); void oim_di(); void oim_ix(); void ora_di(); void ora_ex();
	void ora_im(); void ora_ix(); void orb_di(); void orb_ex(); void orb_im(); void orb_ix(); void psha();
	void pshb(); void pshx(); void pula(); void pulb(); void pulx(); void rol_ex(); void rol_ix();
	void rola(); void rolb(); void ror_ex(); void ror_ix(); void rora(); void rorb(); void rti(); void rts();
	void sba(); void sbca_di(); void sbca_ex(); void sbca_im(); void sbca_ix(); void sbcb_di(); void sbcb_ex();
	void sbcb_im(); void sbcb_ix(); void sec(); void sei(); void sev(); void slp(); void sta_di(); void sta_ex();
	void sta_ix(); void stb_di(); void stb_ex(); void stb_ix(); void std_di(); void std_ex(); void std_ix();
	void sts_di(); void sts_ex(); void sts_ix(); void stx_di(); void stx_ex(); void stx_ix(); void suba_di();
	void suba_ex(); void suba_im(); void suba_ix(); void subb_di(); void subb_ex(); void subb_im();
	void subb_ix(); void subd_di(); void subd_ex(); void subd_im(); void subd_ix(); void swi(); void tab();
	void tap(); void tba(); void tim_di(); void tim_ix(); void tpa(); void tst_ex(); void tst_ix(); void tsta();
	void tstb(); void tsx(); void txs(); void undoc1(); void undoc2(); void wai(); void xgdx(); void cpx_di();
	void cpx_ex(); void cpx_im(); void cpx_ix(); void trap();

	Bus &m_bus;
	const uint8_t *m_rom = nullptr;
	uint32_t m_romBase = 0, m_romSize = 0;
	bool m_trace = false;
	bool m_inRun = false;
	bool m_abortSlice = false;
	bool m_sciBusy = false;
	bool m_rxFromPin = false;
	uint64_t m_extClkInc = 0; // P22 pulses per E cycle, 32.32 fixed point (0 = no generator)

	// m6800
	uint16_t m_ppc = 0, m_pc = 0, m_s = 0, m_x = 0, m_ea = 0;
	uint8_t m_a = 0, m_b = 0, m_cc = 0;
	uint8_t m_wai_state = 0, m_nmi_state = 0, m_nmi_pending = 0;
	uint8_t m_irq_state[6] = {}; // [IRQ1, TIN, IS3, STBY, -, IRQ2]
	int m_icount = 0;

	// m6801
	uint8_t m_ram[256] = {};
	uint8_t m_port_ddr[4] = {}, m_port_data[4] = {}, m_port_ddr_override[4] = {};
	uint8_t m_p3csr = 0, m_tcsr = 0, m_pending_tcsr = 0, m_ram_ctrl = 0;
	uint32_t m_counter = 0;        // free running counter (CTD; low 16 bits = CT, high = CTH)
	uint32_t m_output_compare = 0; // OCD (OC, OCH)
	uint16_t m_input_capture = 0;
	bool m_pending_isf_clear = false;
	int m_port3_latched = 0;
	bool m_port2_written = false;
	uint8_t m_trcsr = 0, m_rmcr = 0, m_rdr = 0, m_tdr = 0, m_rsr = 0, m_tshr = 0;
	int m_rxbits = 0, m_txbits = 0, m_txstate = 0, m_trcsr_read_tdre = 0, m_trcsr_read_orfe = 0,
		m_trcsr_read_rdrf = 0, m_tx = 0, m_sci_clocks = 0;
	bool m_use_ext_serclock = false;
	uint8_t m_latch09 = 0;
	int m_is3_state = 0;
	uint32_t m_timer_over = 0; // TOD (TOH)
	uint32_t m_timer_next = 0;
	const int m_sclk_divider = 16; // HD6301X
	bool m_standby = false;

	// HD6301X
	uint8_t m_tcsr2 = 0, m_pending_tcsr2 = 0;
	uint32_t m_output_compare2 = 0; // OC2D (OC2, OC2H)
	uint8_t m_t2cnt = 0, m_tconr = 0, m_tcsr3 = 0;
	bool m_tout3 = false, m_t2cnt_written = false;
	uint8_t m_p6_ddr = 0, m_p6_data = 0;
	uint8_t m_p5_ddr = 0, m_p5_data = 0, m_p6csr = 7, m_trcsr2 = 0; // port: HD6301Y

	// port: the SCI's internal clock (MAME uses a periodic emu_timer), the P22 generator, the RX
	// line and the byte being sent.
	bool m_sciTimerOn = false;
	int m_sciPeriod = 0, m_sciLeft = 0;
	uint64_t m_extClkAcc = 0;
	uint8_t m_rxLine = 1;
	uint16_t m_rxFrame = 0;
	int m_rxFrameBits = 0;
	int m_rxHead = 0, m_rxCount = 0;
	uint8_t m_rxQueue[kRxQueueSize] = {};
	uint8_t m_txByte = 0;
	uint32_t m_extPending = 0; // P22 pulses not yet given to clock_serial (inside a tick)
	int m_trapCount = 0;
};

} // namespace ry30::hd6303y
