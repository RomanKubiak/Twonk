// license:BSD-3-Clause
// copyright-holders:Aaron Giles (MAME m6800/m6801 cores), standalone port (DX7, then the TR-707's HD6303X)
//
// Ported from MAME's src/devices/cpu/m6800: m6800.cpp (core, interrupts), 6800ops.hxx (opcodes),
// m6801.cpp (the HD6301 opcode/cycle tables, the 6801 peripherals and the hd6301x_cpu_device
// additions as hd6303x_cpu_device uses them). MAME's open questions, kept as they are (from m6800.cpp/m6801.cpp):
//   TODO:
//   - verify invalid opcodes for the different CPU types
//   - improve serial emulation: receiver listens to start bit at 8*data rate,
//     and will start reading 1.5 'bits' after the start bit
//   - improve RAM control register (RAME does not gate the internal RAM here)
//   - improve STBY pin? RES pin (reset) should be ineffective while STBY is low
//   - IS3 interrupt for 6801 port 3 handshake (only the latch/flag are emulated)
//   - address TRAP (at the moment, only illegal opcode TRAP is emulated)
//   - on reset port 2 should be read to determine the operating mode (bits 0-2)
//   - biphase SCI format (RMCR CC = 00) is not emulated: the SCI gets no clock
// Deviations from MAME (all marked "port:" below):
//   - The SCI's internal clock is a cycle countdown inside the core rather than an emu_timer;
//     its ticks happen between instructions, as MAME's timer callbacks do.
//   - An optional free-running P22 clock generator (setExternalSerialClock) feeds clock_serial().
//   - The SCI receiver can read a queue-driven serial line instead of P23 (pushSerialRx).
//   - Bus::serialTx gets each transmitted byte when its stop bit starts.
//   - MAME re-checks interrupts at the start of every timeslice (and a synced input-line
//     change ends the timeslice). Here the core restarts its execute loop (check_irq_lines,
//     cleanup_counters) after an input-line change, a TRCSR write and an SCI bit tick, i.e. it
//     behaves as MAME with a timeslice ending there. This makes the result independent of how
//     the board slices run(); without it, e.g. TDRE+TIE set by a TRCSR write would wait for the
//     next timeslice start or timer event.
//   - No standard_irq_callback (HOLD_LINE acknowledge): lines are plain levels.
//   - No NVRAM/battery backup handling (the TR-707's battery-backed RAM is external).
#include "hd6303y.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <iterator>

namespace ry30::hd6303y {

namespace {

// serial I/O
constexpr uint8_t M6801_TRCSR_RDRF = 0x80; // Receive Data Register Full
constexpr uint8_t M6801_TRCSR_ORFE = 0x40; // Over Run Framing Error
constexpr uint8_t M6801_TRCSR_TDRE = 0x20; // Transmit Data Register Empty
constexpr uint8_t M6801_TRCSR_RIE = 0x10;  // Receive Interrupt Enable
constexpr uint8_t M6801_TRCSR_RE = 0x08;   // Receive Enable
constexpr uint8_t M6801_TRCSR_TIE = 0x04;  // Transmit Interrupt Enable
constexpr uint8_t M6801_TRCSR_TE = 0x02;   // Transmit Enable
constexpr uint8_t M6801_TRCSR_WU = 0x01;   // Wake Up

constexpr uint8_t M6801_PORT2_IO4 = 0x10;
constexpr uint8_t M6801_PORT2_IO3 = 0x08;

constexpr uint8_t M6801_P3CSR_LE = 0x08;
constexpr uint8_t M6801_P3CSR_OSS = 0x10;
constexpr uint8_t M6801_P3CSR_IS3_FLAG = 0x80;

constexpr int M6801_RMCR_SS[] = { 16, 128, 1024, 4096 };

constexpr int M6801_SERIAL_START = 0;
constexpr int M6801_SERIAL_STOP = 9;

enum { M6801_TX_STATE_INIT = 0, M6801_TX_STATE_READY };

// Timer Control and Status Register bits
constexpr uint8_t TCSR_OLVL = 0x01;
constexpr uint8_t TCSR_IEDG = 0x02;
constexpr uint8_t TCSR_ETOI = 0x04;
constexpr uint8_t TCSR_EOCI = 0x08;
constexpr uint8_t TCSR_EICI = 0x10;
constexpr uint8_t TCSR_TOF = 0x20;
constexpr uint8_t TCSR_OCF = 0x40;
constexpr uint8_t TCSR_ICF = 0x80;

constexpr uint8_t TCSR2_OE1 = 0x01;
constexpr uint8_t TCSR2_OE2 = 0x02;
constexpr uint8_t TCSR2_OLVL2 = 0x04;
constexpr uint8_t TCSR2_EOCI2 = 0x08;
constexpr uint8_t TCSR2_OCF2 = 0x20;

// hd6303y_io: the internal registers the chip decodes (the rest of 0x00-0x3f is external).
constexpr bool regReadable(uint16_t a)
{
	return a == 0x01 || a == 0x03 || (a >= 0x08 && a <= 0x12) || (a >= 0x14 && a <= 0x17) ||
		(a >= 0x19 && a <= 0x1e) || a == 0x20 || a == 0x21; // port: 0x1e, 0x20, 0x21 (HD6303Y)
}
constexpr bool regWritable(uint16_t a)
{
	return a == 0x01 || a == 0x03 || (a >= 0x08 && a <= 0x0c) || (a >= 0x0f && a <= 0x11) ||
		a == 0x13 || a == 0x14 || a == 0x15 || a == 0x16 || a == 0x17 || (a >= 0x19 && a <= 0x1e) ||
		a == 0x20 || a == 0x21; // port: 0x15, 0x1e, 0x20, 0x21 (HD6303Y)
}

// MAME's PAIR halves of the 32-bit counters (CT/CTH, OC/OCH, TOH).
inline uint16_t lo16(uint32_t v) { return uint16_t(v); }
inline uint16_t hi16(uint32_t v) { return uint16_t(v >> 16); }
inline void setLo16(uint32_t &v, uint16_t w) { v = (v & 0xffff0000u) | w; }
inline void setHi16(uint32_t &v, uint16_t w) { v = (v & 0x0000ffffu) | (uint32_t(w) << 16); }

} // namespace

// m6800.cpp register and flag macros
#define PC m_pc
#define S m_s
#define X m_x
#define A m_a
#define B m_b
#define CC m_cc
#define EA m_ea
#define EAD m_ea

#define RM(Addr) rm(uint16_t(Addr))
#define WM(Addr, Value) wm(uint16_t(Addr), uint8_t(Value))
#define IMMBYTE(b) b = immbyte()

#define CLR_HNZVC CC &= 0xd0
#define CLR_NZV CC &= 0xf1
#define CLR_HNZC CC &= 0xd2
#define CLR_NZVC CC &= 0xf0
#define CLR_Z CC &= 0xfb
#define CLR_ZC CC &= 0xfa
#define CLR_C CC &= 0xfe

#define SET_Z(a) if (!(a)) SEZ
#define SET_Z8(a) SET_Z(uint8_t(a))
#define SET_Z16(a) SET_Z(uint16_t(a))
#define SET_N8(a) CC |= (((a) & 0x80) >> 4)
#define SET_N16(a) CC |= (((a) & 0x8000) >> 12)
#define SET_H(a, b, r) CC |= ((((a) ^ (b) ^ (r)) & 0x10) << 1)
#define SET_C8(a) CC |= (((a) & 0x100) >> 8)
#define SET_C16(a) CC |= (((a) & 0x10000) >> 16)
#define SET_V8(a, b, r) CC |= ((((a) ^ (b) ^ (r) ^ ((r) >> 1)) & 0x80) >> 6)
#define SET_V16(a, b, r) CC |= ((((a) ^ (b) ^ (r) ^ ((r) >> 1)) & 0x8000) >> 14)

#define SET_FLAGS8I(a) { CC |= s_flags8i[(a) & 0xff]; }
#define SET_FLAGS8D(a) { CC |= s_flags8d[(a) & 0xff]; }

#define SET_NZ8(a) { SET_N8(a); SET_Z8(a); }
#define SET_NZ16(a) { SET_N16(a); SET_Z16(a); }
#define SET_FLAGS8(a, b, r) { SET_N8(r); SET_Z8(r); SET_V8(a, b, r); SET_C8(r); }
#define SET_FLAGS16(a, b, r) { SET_N16(r); SET_Z16(r); SET_V16(a, b, r); SET_C16(r); }

#define SIGNED(b) (int16_t((b) & 0x80 ? (b) | 0xff00 : (b)))

#define DIRECT IMMBYTE(EAD)
#define IMM8 EA = PC++
#define IMM16 { EA = PC; PC += 2; }
#define EXTENDED EA = immword()
#define INDEXED { EA = uint16_t(X + uint8_t(rm(PC))); PC++; }

#define SEC CC |= 0x01
#define CLC CC &= 0xfe
#define SEZ CC |= 0x04
#define CLZ CC &= 0xfb
#define SEN CC |= 0x08
#define CLN CC &= 0xf7
#define SEV CC |= 0x02
#define CLV CC &= 0xfd
#define SEH CC |= 0x20
#define CLH CC &= 0xdf
#define SEI CC |= 0x10
#define CLI CC &= ~0x10

#define DIRBYTE(b) { DIRECT; b = RM(EAD); }
#define DIRWORD(w) { DIRECT; w = rm16(EAD); }
#define EXTBYTE(b) { EXTENDED; b = RM(EAD); }
#define EXTWORD(w) { EXTENDED; w = rm16(EAD); }
#define IDXBYTE(b) { INDEXED; b = RM(EAD); }
#define IDXWORD(w) { INDEXED; w = rm16(EAD); }

#define BRANCH(f) { IMMBYTE(t); if (f) { PC += SIGNED(t); } }
#define NXORV ((CC & 0x08) ^ ((CC & 0x02) << 2))
#define NXORC ((CC & 0x08) ^ ((CC & 0x01) << 3))

const uint8_t Cpu::s_flags8i[256] = /* increment */
{
	0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x0a,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08
};

const uint8_t Cpu::s_flags8d[256] = /* decrement */
{
	0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,
	0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08,0x08
};

// m6801.cpp cycles_63701 (the HD6301/HD6303 table; MAME's hd6301_cpu_device uses it for the
// HD6303R too). To prevent the possibility of MAME locking up, illegal opcodes count 4.
#define XX 4
const uint8_t Cpu::s_cycles[256] =
{
	    /* 0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F */
	/*0*/ XX, 1,XX,XX, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
	/*1*/  1, 1,XX,XX,XX,XX, 1, 1, 2, 2, 4, 1,XX,XX,XX,XX,
	/*2*/  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
	/*3*/  1, 1, 3, 3, 1, 1, 4, 4, 4, 5, 1,10, 5, 7, 9,12,
	/*4*/  1,XX,XX, 1, 1,XX, 1, 1, 1, 1, 1,XX, 1, 1,XX, 1,
	/*5*/  1,XX,XX, 1, 1,XX, 1, 1, 1, 1, 1,XX, 1, 1,XX, 1,
	/*6*/  6, 7, 7, 6, 6, 7, 6, 6, 6, 6, 6, 5, 6, 4, 3, 5,
	/*7*/  6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 4, 6, 4, 3, 5,
	/*8*/  2, 2, 2, 3, 2, 2, 2,XX, 2, 2, 2, 2, 3, 5, 3,XX,
	/*9*/  3, 3, 3, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 5, 4, 4,
	/*A*/  4, 4, 4, 5, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5,
	/*B*/  4, 4, 4, 5, 4, 4, 4, 4, 4, 4, 4, 4, 5, 6, 5, 5,
	/*C*/  2, 2, 2, 3, 2, 2, 2,XX, 2, 2, 2, 2, 3,XX, 3,XX,
	/*D*/  3, 3, 3, 4, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4,
	/*E*/  4, 4, 4, 5, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5,
	/*F*/  4, 4, 4, 5, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5
};
#undef XX

// m6801.cpp hd63701_insn
#define O(f) &Cpu::f
const Cpu::OpFunc Cpu::s_insn[256] = {
// 0/8      1/9       2/A       3/B       4/C       5/D       6/E       7/F
O(trap),   O(nop),   O(trap),   O(trap),   O(lsrd),   O(asld),   O(tap),    O(tpa),    // 0
O(inx),    O(dex),   O(clv),    O(sev),    O(clc),    O(sec),    O(cli),    O(sei),
O(sba),    O(cba),   O(undoc1), O(undoc2), O(trap),   O(trap),   O(tab),    O(tba),    // 1
O(xgdx),   O(daa),   O(slp),    O(aba),    O(trap),   O(trap),   O(trap),   O(trap),
O(bra),    O(brn),   O(bhi),    O(bls),    O(bcc),    O(bcs),    O(bne),    O(beq),    // 2
O(bvc),    O(bvs),   O(bpl),    O(bmi),    O(bge),    O(blt),    O(bgt),    O(ble),
O(tsx),    O(ins),   O(pula),   O(pulb),   O(des),    O(txs),    O(psha),   O(pshb),   // 3
O(pulx),   O(rts),   O(abx),    O(rti),    O(pshx),   O(mul),    O(wai),    O(swi),
O(nega),   O(trap),  O(trap),   O(coma),   O(lsra),   O(trap),   O(rora),   O(asra),   // 4
O(asla),   O(rola),  O(deca),   O(trap),   O(inca),   O(tsta),   O(trap),   O(clra),
O(negb),   O(trap),  O(trap),   O(comb),   O(lsrb),   O(trap),   O(rorb),   O(asrb),   // 5
O(aslb),   O(rolb),  O(decb),   O(trap),   O(incb),   O(tstb),   O(trap),   O(clrb),
O(neg_ix), O(aim_ix),O(oim_ix), O(com_ix), O(lsr_ix), O(eim_ix), O(ror_ix), O(asr_ix), // 6
O(asl_ix), O(rol_ix),O(dec_ix), O(tim_ix), O(inc_ix), O(tst_ix), O(jmp_ix), O(clr_ix),
O(neg_ex), O(aim_di),O(oim_di), O(com_ex), O(lsr_ex), O(eim_di), O(ror_ex), O(asr_ex), // 7
O(asl_ex), O(rol_ex),O(dec_ex), O(tim_di), O(inc_ex), O(tst_ex), O(jmp_ex), O(clr_ex),
O(suba_im),O(cmpa_im),O(sbca_im),O(subd_im),O(anda_im),O(bita_im),O(lda_im), O(trap),   // 8
O(eora_im),O(adca_im),O(ora_im), O(adda_im),O(cpx_im), O(bsr),    O(lds_im), O(trap),
O(suba_di),O(cmpa_di),O(sbca_di),O(subd_di),O(anda_di),O(bita_di),O(lda_di), O(sta_di), // 9
O(eora_di),O(adca_di),O(ora_di), O(adda_di),O(cpx_di), O(jsr_di), O(lds_di), O(sts_di),
O(suba_ix),O(cmpa_ix),O(sbca_ix),O(subd_ix),O(anda_ix),O(bita_ix),O(lda_ix), O(sta_ix), // A
O(eora_ix),O(adca_ix),O(ora_ix), O(adda_ix),O(cpx_ix), O(jsr_ix), O(lds_ix), O(sts_ix),
O(suba_ex),O(cmpa_ex),O(sbca_ex),O(subd_ex),O(anda_ex),O(bita_ex),O(lda_ex), O(sta_ex), // B
O(eora_ex),O(adca_ex),O(ora_ex), O(adda_ex),O(cpx_ex), O(jsr_ex), O(lds_ex), O(sts_ex),
O(subb_im),O(cmpb_im),O(sbcb_im),O(addd_im),O(andb_im),O(bitb_im),O(ldb_im), O(trap),   // C
O(eorb_im),O(adcb_im),O(orb_im), O(addb_im),O(ldd_im), O(trap),   O(ldx_im), O(trap),
O(subb_di),O(cmpb_di),O(sbcb_di),O(addd_di),O(andb_di),O(bitb_di),O(ldb_di), O(stb_di), // D
O(eorb_di),O(adcb_di),O(orb_di), O(addb_di),O(ldd_di), O(std_di), O(ldx_di), O(stx_di),
O(subb_ix),O(cmpb_ix),O(sbcb_ix),O(addd_ix),O(andb_ix),O(bitb_ix),O(ldb_ix), O(stb_ix), // E
O(eorb_ix),O(adcb_ix),O(orb_ix), O(addb_ix),O(ldd_ix), O(std_ix), O(ldx_ix), O(stx_ix),
O(subb_ex),O(cmpb_ex),O(sbcb_ex),O(addd_ex),O(andb_ex),O(bitb_ex),O(ldb_ex), O(stb_ex), // F
O(eorb_ex),O(adcb_ex),O(orb_ex), O(addb_ex),O(ldd_ex), O(std_ex), O(ldx_ex), O(stx_ex)
};
#undef O

Cpu::Cpu(Bus &bus) : m_bus(bus) {}

void Cpu::mapRom(uint16_t base, const uint8_t *data, uint32_t size)
{
	m_rom = data;
	m_romBase = base;
	m_romSize = data ? std::min<uint32_t>(size, 0x10000u - base) : 0;
}

// ---------------------------------------------------------------------------------------------
// memory

uint8_t Cpu::rm(uint16_t a)
{
	if (a < 0x140) { // port: internal RAM 0x40-0x13f
		if (a >= 0x40)
			return m_ram[a - 0x40];
		if (regReadable(a))
			return regRead(uint8_t(a), true);
	} else if (uint32_t(a - m_romBase) < m_romSize) {
		return m_rom[a - m_romBase];
	}
	return m_bus.read(a);
}

void Cpu::wm(uint16_t a, uint8_t d)
{
	if (a < 0x140) { // port: internal RAM 0x40-0x13f
		if (a >= 0x40) {
			m_ram[a - 0x40] = d;
			return;
		}
		if (regWritable(a)) {
			regWrite(uint8_t(a), d);
			return;
		}
	} else if (uint32_t(a - m_romBase) < m_romSize) {
		return;
	}
	m_bus.write(a, d);
}

uint8_t Cpu::peek(uint16_t a)
{
	if (a < 0x140) { // port: internal RAM 0x40-0x13f
		if (a >= 0x40)
			return m_ram[a - 0x40];
		if (regReadable(a))
			return regRead(uint8_t(a), false);
	} else if (uint32_t(a - m_romBase) < m_romSize) {
		return m_rom[a - m_romBase];
	}
	return m_bus.peek(a);
}

// hd6303x_io
uint8_t Cpu::regRead(uint8_t offset, bool se)
{
	switch (offset) {
	case 0x01: return 0xff; // ff_r
	case 0x03: return p2_data_r();
	case 0x08: return tcsr_r(se);
	case 0x09: return ch_r(se);
	case 0x0a: return cl_r();
	case 0x0b: return ocrh_r();
	case 0x0c: return ocrl_r();
	case 0x0d: return icrh_r(se);
	case 0x0e: return icrl_r();
	case 0x0f: return tcsr2_r(se);
	case 0x10: return sci_rmcr_r();
	case 0x11: return sci_trcsr_r(se);
	case 0x12: return sci_rdr_r(se);
	case 0x14: return rcr_r();
	case 0x15: return p5_data_r();
	case 0x16: return 0xff; // ff_r
	case 0x17: return p6_data_r();
	case 0x19: return ocr2h_r();
	case 0x1a: return ocr2l_r();
	case 0x1b: return tcsr3_r();
	case 0x1c: return 0xff; // ff_r
	case 0x1d: return t2cnt_r();
	case 0x1e: return m_trcsr2; // port: kept as a register (MAME leaves TRCSR2 unmapped)
	case 0x20: return 0xff; // ff_r (P5DDR is write-only)
	case 0x21: return p6_csr_r(se);
	default: return 0xff;
	}
}

void Cpu::regWrite(uint8_t offset, uint8_t data)
{
	switch (offset) {
	case 0x01: p2_ddr_w(data); break; // HD6301Y: 8-bit DDR2
	case 0x03: p2_data_w(data); break;
	case 0x08: tcsr_w(data); break;
	case 0x09: ch_w(data); break;
	case 0x0a: cl_w(data); break;
	case 0x0b: ocrh_w(data); break;
	case 0x0c: ocrl_w(data); break;
	case 0x0f: tcsr2_w(data); break;
	case 0x10: sci_rmcr_w(data); break;
	case 0x11: sci_trcsr_w(data); break;
	case 0x13: sci_tdr_w(data); break;
	case 0x14: rcr_w(data); break;
	case 0x16: p6_ddr_w(data); break;
	case 0x17: p6_data_w(data); break;
	case 0x19: ocr2h_w(data); break;
	case 0x1a: ocr2l_w(data); break;
	case 0x1b: tcsr3_w(data); break;
	case 0x1c: tconr_w(data); break;
	case 0x1d: t2cnt_w(data); break;
	case 0x15: p5_data_w(data); break;
	case 0x1e: m_trcsr2 = data; break;
	case 0x20: p5_ddr_w(data); break;
	case 0x21: p6_csr_w(data); break;
	default: break;
	}
}

// ---------------------------------------------------------------------------------------------
// m6800 core

void Cpu::enter_interrupt(uint16_t irq_vector)
{
	int cycles_to_eat = 0;

	if (m_wai_state & M6800_WAI) {
		cycles_to_eat = 4;
		m_wai_state &= ~M6800_WAI;
	} else {
		pushword(PC);
		pushword(X);
		pushbyte(A);
		pushbyte(B);
		pushbyte(CC);
		cycles_to_eat = 12;
	}
	SEI;
	PC = rm16(irq_vector);

	increment_counter(cycles_to_eat);
}

void Cpu::check_irq_lines()
{
	if (m_nmi_pending) {
		m_wai_state &= ~M6800_SLP;
		m_nmi_pending = false;
		enter_interrupt(0xfffc);
	} else if (check_irq1_enabled()) {
		// standard IRQ
		m_wai_state &= ~M6800_SLP;

		if (!(CC & 0x10))
			enter_interrupt(0xfff8);
	} else {
		check_irq2();
	}
}

void Cpu::reset()
{
	// m6800_cpu_device::device_reset
	m_cc = 0xc0;
	SEI; // IRQ disabled
	PC = rm16(0xfffe);

	m_wai_state = 0;
	m_nmi_state = 0;
	m_nmi_pending = 0;

	// MAME's pre-reset lifts SUSPEND_REASON_CLOCK (standby)
	m_standby = false;

	// m6801_cpu_device::device_reset
	m_bus.standby(false);
	m_is3_state = 0;

	std::fill(std::begin(m_port_ddr), std::end(m_port_ddr), 0);
	m_p3csr = 0x00;
	m_pending_isf_clear = false;
	m_port2_written = false;
	m_port3_latched = 0;
	// TODO: on reset port 2 should be read to determine the operating mode (bits 0-2)
	m_tcsr = 0x00;
	m_pending_tcsr = 0x00;
	m_counter = 0x0000;
	m_output_compare = 0xffff;
	m_timer_over = 0xffff;
	m_timer_next = 0xffff;
	m_ram_ctrl |= 0x40;
	m_latch09 = 0;

	m_trcsr = M6801_TRCSR_TDRE;

	m_txstate = M6801_TX_STATE_INIT;
	m_txbits = m_rxbits = 0;
	m_tx = 1;
	m_trcsr_read_tdre = 0;
	m_trcsr_read_orfe = 0;
	m_trcsr_read_rdrf = 0;
	m_use_ext_serclock = false;

	set_rmcr(0);

	// hd6301x_cpu_device::device_reset
	m_p6_ddr = 0; // std::fill(m_portx_ddr, 0)
	m_tcsr2 = 0x00;
	m_pending_tcsr2 = 0x00;
	m_output_compare2 = 0xffff;
	m_ram_ctrl = uint8_t((m_ram_ctrl & 0x80) | 0x78); // hd6301y_cpu_device::device_reset
	m_p6csr = 7;
	m_p5_ddr = 0;
	m_trcsr2 = 0;

	m_t2cnt = 0x00;
	m_tconr = 0xff;
	m_tcsr3 = 0x00;
	m_tout3 = false;
	m_t2cnt_written = false;

	m_p3csr = 0; // does not have this reg
}

void Cpu::setInput(Line line, bool asserted)
{
	const int state = asserted ? 1 : 0;
	switch (line) {
	case STBY:
		if (!m_standby && state) {
			// clock stops, MCU goes into reset state, all pins except XTAL and STBY go high impedance
			m_standby = true;
			m_bus.standby(true);
			// once in standby, it can only recover from it after a reset
		}
		break;

	case IS3:
		if (!m_is3_state && state) {
			m_p6csr |= 0x80; // port: HD6301Y IS flag (MAME: falling edge of IS3)
			m_pending_isf_clear = false;
			if (!m_port3_latched && (m_p3csr & M6801_P3CSR_LE)) {
				// latch input data to port 3
				const uint8_t ddr = m_port_ddr[2] & ~m_port_ddr_override[2];
				m_port_data[2] = (m_bus.portRead(2) & ~ddr) | (m_port_data[2] & ddr);
				m_port3_latched = 1;

				// set IS3 flag bit
				m_p3csr |= M6801_P3CSR_IS3_FLAG;
			}
		}
		m_is3_state = state;
		break;

	case TIN:
		if (state != m_irq_state[TIN]) {
			m_irq_state[TIN] = uint8_t(state);
			if (((m_tcsr & TCSR_IEDG) ^ (state == 0 ? TCSR_IEDG : 0)) != 0) {
				// active edge in
				m_tcsr |= TCSR_ICF;
				m_pending_tcsr |= TCSR_ICF;
				m_input_capture = lo16(m_counter);
			}
		}
		break;

	case NMI:
		if (!m_nmi_state && state)
			m_nmi_pending = true;
		m_nmi_state = uint8_t(state);
		break;

	case IRQ1:
	case IRQ2:
	default:
		m_irq_state[line] = uint8_t(state);
		break;
	}

	// port: MAME's synced set_input_line ends the timeslice; the next one starts with
	// check_irq_lines()
	if (m_inRun)
		m_abortSlice = true;
}

int Cpu::run(int cycles)
{
	if (m_standby)
		return cycles; // the clock is stopped

	m_icount = cycles;
	m_inRun = true;
	do {
		// m6800_cpu_device::execute_run
		m_abortSlice = false;
		check_irq_lines();
		cleanup_counters();

		do {
			if (m_wai_state & (M6800_WAI | M6800_SLP))
				eat_cycles();
			else
				execute_one();
		} while (m_icount > 0 && !m_abortSlice && !m_standby);
	} while (m_icount > 0 && !m_standby);
	m_inRun = false;

	const int used = cycles - m_icount;
	return m_standby ? std::max(used, cycles) : used;
}

void Cpu::execute_one()
{
	m_ppc = m_pc;
	if (m_trace)
		m_bus.trace(m_pc);
	const uint8_t ireg = rm(m_pc);
	m_pc++;
	(this->*s_insn[ireg])();
	increment_counter(s_cycles[ireg]);
}

// ---------------------------------------------------------------------------------------------
// m6801 interrupts, timer

bool Cpu::check_irq2_ici() const
{
	return (m_tcsr & (TCSR_EICI | TCSR_ICF)) == (TCSR_EICI | TCSR_ICF);
}

bool Cpu::check_irq2_oci() const
{
	return (m_tcsr & (TCSR_EOCI | TCSR_OCF)) == (TCSR_EOCI | TCSR_OCF);
}

bool Cpu::check_irq2_toi() const
{
	return (m_tcsr & (TCSR_ETOI | TCSR_TOF)) == (TCSR_ETOI | TCSR_TOF);
}

bool Cpu::check_irq2_sci() const
{
	return ((m_trcsr & (M6801_TRCSR_RIE | M6801_TRCSR_RDRF)) == (M6801_TRCSR_RIE | M6801_TRCSR_RDRF)) ||
		((m_trcsr & (M6801_TRCSR_RIE | M6801_TRCSR_ORFE)) == (M6801_TRCSR_RIE | M6801_TRCSR_ORFE)) ||
		((m_trcsr & (M6801_TRCSR_TIE | M6801_TRCSR_TDRE)) == (M6801_TRCSR_TIE | M6801_TRCSR_TDRE));
}

void Cpu::take_irq2(uint16_t irq_vector)
{
	m_wai_state &= ~M6800_SLP;

	if (!(m_cc & 0x10))
		enter_interrupt(irq_vector);
}

// hd6301x_cpu_device::check_irq2
void Cpu::check_irq2()
{
	// hd6301y_cpu_device::check_irq2: the port 6 handshake (IS flag with its enable)
	if ((m_p6csr & 0xc0) == 0xc0) {
		take_irq2(0xfff8);
		return;
	}
	if (check_irq2_ici())
		take_irq2(0xfff6);
	else if (check_irq2_oci() || (m_tcsr2 & (TCSR2_EOCI2 | TCSR2_OCF2)) == (TCSR2_EOCI2 | TCSR2_OCF2))
		take_irq2(0xfff4);
	else if (check_irq2_toi())
		take_irq2(0xfff2);
	else if ((m_tcsr3 & 0xc0) == 0xc0)
		take_irq2(0xffec); // CMI
	else if (m_irq_state[IRQ2] != 0 && (m_ram_ctrl & 2))
		take_irq2(0xffea); // IRQ2
	else if (check_irq2_sci())
		take_irq2(0xfff0);
}

void Cpu::set_timer_event()
{
	m_timer_next = (m_output_compare < m_timer_over) ? m_output_compare : m_timer_over;
	if (m_output_compare2 < m_timer_next) // hd6301x
		m_timer_next = m_output_compare2;
}

// when change freerunningcounter or outputcapture
void Cpu::modified_counters()
{
	setHi16(m_output_compare, (lo16(m_output_compare) >= lo16(m_counter)) ? hi16(m_counter) : uint16_t(hi16(m_counter) + 1));
	setHi16(m_output_compare2, (lo16(m_output_compare2) >= lo16(m_counter)) ? hi16(m_counter) : uint16_t(hi16(m_counter) + 1));
	set_timer_event();
}

// check OCI or TOI
void Cpu::check_timer_event()
{
	// OCI
	if (m_counter >= m_output_compare) {
		setHi16(m_output_compare, uint16_t(hi16(m_output_compare) + 1)); // next IRQ point
		m_tcsr |= TCSR_OCF;
		m_pending_tcsr |= TCSR_OCF;

		// if output on P21 is enabled, let's do it
		if (m_tcsr2 & TCSR2_OE1) {
			m_port_data[1] &= ~2;
			m_port_data[1] |= (m_tcsr & TCSR_OLVL) << 1;
			m_port2_written = true;
			write_port2();
		}
	}
	if (m_counter >= m_output_compare2) {
		setHi16(m_output_compare2, uint16_t(hi16(m_output_compare2) + 1)); // next IRQ point
		m_tcsr2 |= TCSR2_OCF2;
		m_pending_tcsr2 |= TCSR2_OCF2;

		// if output on P25 is enabled, let's do it
		if (m_tcsr2 & TCSR2_OE2) {
			if (m_tcsr2 & TCSR2_OLVL2)
				m_port_data[1] |= 0x20;
			else
				m_port_data[1] &= ~0x20;
			m_port2_written = true;
			write_port2();
		}
	}

	// TOI
	if (m_counter >= m_timer_over) {
		setHi16(m_timer_over, uint16_t(hi16(m_timer_over) + 1)); // next IRQ point
		m_tcsr |= TCSR_TOF;
		m_pending_tcsr |= TCSR_TOF;
	}

	check_irq2();

	// set next event
	set_timer_event();
}

// hd6301x_cpu_device::increment_counter
void Cpu::increment_counter(int amount)
{
	m_icount -= amount;
	if (m_t2cnt_written)
		m_t2cnt_written = false;
	else if (m_tcsr3 & 0x10) {
		switch (m_tcsr3 & 0x03) {
		case 0x00: // Timer 2 input = E clock
			increment_t2cnt(amount);
			break;
		case 0x01: // Timer 2 input = E clock/8
			increment_t2cnt(int((uint32_t(amount) + (m_counter & 0x0007)) >> 3));
			break;
		case 0x02: // Timer 2 input = E clock/128
			increment_t2cnt(int((uint32_t(amount) + (m_counter & 0x007f)) >> 7));
			break;
		case 0x03: // Timer 2 input = external Tclk
			break;
		}
	}
	m_counter += uint32_t(amount);
	if (m_counter >= m_timer_next || (m_tcsr3 & 0xc0) == 0xc0) {
		if (m_counter < m_output_compare && m_counter < m_output_compare2 && m_counter < m_timer_over) {
			// only timer 2's match (the HACK) or a CMI: check_timer_event with no OCI, OCI2 or TOI
			check_irq2();
			set_timer_event();
		} else
			check_timer_event();
	}
	sci_advance(amount); // port: MAME's SCI timer / external clock
}

void Cpu::eat_cycles()
{
	// hd6301x: with timer 2 running, one cycle at a time (MAME)
	if (m_tcsr3 & 0x10) {
		while (m_icount > 0 && (m_wai_state & (M6800_WAI | M6800_SLP)))
			increment_counter(1);
		return;
	}
	int cycles_to_eat = std::min(int(m_timer_next - m_counter), m_icount);
	// port: stop at the next SCI bit tick too (MAME's timeslice ends at its timer)
	cycles_to_eat = std::min(cycles_to_eat, sci_cycles_to_tick());
	if (cycles_to_eat > 0)
		increment_counter(cycles_to_eat);
}

// cleanup high-word of counters
void Cpu::cleanup_counters()
{
	setHi16(m_output_compare2, uint16_t(hi16(m_output_compare2) - hi16(m_counter))); // hd6301x
	setHi16(m_output_compare, uint16_t(hi16(m_output_compare) - hi16(m_counter)));
	setHi16(m_timer_over, uint16_t(hi16(m_timer_over) - hi16(m_counter)));
	setHi16(m_counter, 0);
	set_timer_event();
	if (m_counter >= m_timer_next)
		check_timer_event();
}

// ---------------------------------------------------------------------------------------------
// m6801 SCI

// hd6301x_cpu_device::set_rmcr
void Cpu::set_rmcr(uint8_t data)
{
	if (m_rmcr == data)
		return;

	m_rmcr = data;

	switch ((m_rmcr & 0x1c) >> 2) {
	case 0: // TODO: clock sync
	case 3:
	case 7: // external clock
		reset_sci_timer();
		m_use_ext_serclock = true;
		break;

	case 1:
	case 2:
	case 4: // TODO: clock sync
	case 5:
	case 6:
		if (m_rmcr & 0x20) {
			// Timer 2 clock
			reset_sci_timer();
		} else {
			// MAME: m_sci_timer->adjust(period, 0, period), period = divisor E cycles
			const int divisor = M6801_RMCR_SS[m_rmcr & 0x03];
			m_sciPeriod = divisor;
			m_sciLeft = divisor;
			m_sciTimerOn = true;
		}
		m_use_ext_serclock = false;
		break;
	}
}

int Cpu::m6801_rx()
{
	if (!m_rxFromPin)
		return m_rxLine; // port: the queue-driven line
	return (m_bus.portRead(1) & M6801_PORT2_IO3) >> 3;
}

void Cpu::serial_transmit()
{
	if (m_trcsr & M6801_TRCSR_TE) {
		const int old_m_tx = m_tx; // Detect line change

		// force Port 2 bit 4 as output
		m_port_ddr[1] |= M6801_PORT2_IO4;

		switch (m_txstate) {
		case M6801_TX_STATE_INIT:
			m_tx = 1;
			m_txbits++;

			if (m_txbits == 10) {
				m_txstate = M6801_TX_STATE_READY;
				m_txbits = M6801_SERIAL_START;
			}
			break;

		case M6801_TX_STATE_READY:
			switch (m_txbits) {
			case M6801_SERIAL_START:
				if (m_trcsr & M6801_TRCSR_TDRE) {
					// transmit buffer is empty, send nothing
					return;
				} else {
					// transmit buffer is full, send data

					// load TDR to shift register
					m_tshr = m_tdr;
					m_txByte = m_tdr; // port

					// transmit buffer is empty, set TDRE flag
					m_trcsr |= M6801_TRCSR_TDRE;

					// send start bit '0'
					m_tx = 0;

					m_txbits++;
				}
				break;

			case M6801_SERIAL_STOP:
				// send stop bit '1'
				m_tx = 1;

				m_bus.serialTx(m_txByte); // port

				check_irq_lines();

				m_txbits = M6801_SERIAL_START;
				break;

			default:
				// send data bit '0' or '1'
				m_tx = m_tshr & 0x01;

				// shift transmit register
				m_tshr >>= 1;

				m_txbits++;
				break;
			}
			break;
		}

		if (old_m_tx != m_tx) // call callback only if line has changed
			m_bus.serialTxLine(m_tx == 1);
		m_port2_written = true;
		write_port2();
	}
}

void Cpu::serial_receive()
{
	if (m_trcsr & M6801_TRCSR_RE) {
		if (m_trcsr & M6801_TRCSR_WU) {
			// wait for 10 bits of '1'
			if (m6801_rx() == 1) {
				m_rxbits++;

				if (m_rxbits == 10) {
					m_trcsr &= ~M6801_TRCSR_WU;
					m_rxbits = M6801_SERIAL_START;
				}
			} else {
				m_rxbits = M6801_SERIAL_START;
			}
		} else {
			// receive data
			switch (m_rxbits) {
			case M6801_SERIAL_START:
				if (m6801_rx() == 0) {
					// start bit found
					m_rxbits++;
				}
				break;

			case M6801_SERIAL_STOP:
				if (m6801_rx() == 1) {
					if (m_trcsr & M6801_TRCSR_RDRF) {
						// overrun error
						m_trcsr |= M6801_TRCSR_ORFE;

						check_irq_lines();
					} else {
						if (!(m_trcsr & M6801_TRCSR_ORFE)) {
							// transfer data into receive register
							m_rdr = m_rsr;

							// set RDRF flag
							m_trcsr |= M6801_TRCSR_RDRF;

							check_irq_lines();
						}
					}
				} else {
					// framing error
					if (!(m_trcsr & M6801_TRCSR_ORFE)) {
						// transfer unframed data into receive register
						m_rdr = m_rsr;
					}

					m_trcsr |= M6801_TRCSR_ORFE;
					m_trcsr &= ~M6801_TRCSR_RDRF;

					check_irq_lines();
				}

				m_rxbits = M6801_SERIAL_START;
				break;

			default:
				// shift receive register
				m_rsr >>= 1;

				// receive bit into register
				m_rsr |= uint8_t(m6801_rx() << 7);

				m_rxbits++;
				break;
			}
		}
	}
}

void Cpu::sci_tick()
{
	if (!m_rxFromPin)
		rx_line_tick(); // port: the line moves to its next bit before the receiver samples it
	serial_transmit();
	serial_receive();

	// port: let the run loop re-check the interrupts (see the deviations at the top)
	if (m_inRun)
		m_abortSlice = true;
}

void Cpu::sci_clock_internal(uint8_t divider)
{
	m_sci_clocks++;

	if (m_sci_clocks >= divider) {
		m_sci_clocks = 0;
		sci_tick();
	}
}

void Cpu::clockSerial()
{
	if (m_sciBusy) {
		// port: called from inside an SCI tick (a Bus callback); handled when the tick returns
		m_extPending++;
		return;
	}
	m_sciBusy = true;
	if (m_use_ext_serclock)
		sci_clock_internal(uint8_t(m_sclk_divider));
	m_sciBusy = false;
}

void Cpu::reset_sci_timer()
{
	m_sci_clocks = 0;
	m_sciTimerOn = false; // m_sci_timer->adjust(attotime::never)
}

void Cpu::setExternalSerialClock(double clockHz, double eClockHz)
{
	if (clockHz <= 0.0 || eClockHz <= 0.0)
		m_extClkInc = 0;
	else
		m_extClkInc = uint64_t(std::llround(clockHz / eClockHz * 4294967296.0));
}

void Cpu::sci_advance(int amount)
{
	if (m_sciTimerOn)
		m_sciLeft -= amount;
	if (m_extClkInc) {
		m_extClkAcc += m_extClkInc * uint64_t(amount);
		const uint32_t pulses = uint32_t(m_extClkAcc >> 32);
		m_extClkAcc &= 0xffffffffu;
		// pulses only count while RMCR selects the external clock (clock_serial)
		if (m_use_ext_serclock)
			m_extPending += pulses;
	}
	if (m_sciBusy)
		return; // an interrupt entry from inside a tick: the outer loop catches up
	m_sciBusy = true;
	while (m_sciTimerOn && m_sciLeft <= 0) {
		m_sciLeft += m_sciPeriod;
		sci_tick();
	}
	while (m_extPending > 0) {
		m_extPending--;
		if (m_use_ext_serclock)
			sci_clock_internal(uint8_t(m_sclk_divider));
	}
	m_sciBusy = false;
}

int Cpu::sci_cycles_to_tick() const
{
	int64_t n = INT_MAX;
	if (m_sciTimerOn)
		n = std::max(1, m_sciLeft);
	if (m_extClkInc && m_use_ext_serclock) {
		const int pulses = std::max(1, m_sclk_divider - m_sci_clocks);
		const uint64_t need = (uint64_t(pulses) << 32) - m_extClkAcc;
		const int64_t cyc = int64_t((need + m_extClkInc - 1) / m_extClkInc);
		n = std::min<int64_t>(n, std::max<int64_t>(1, cyc));
	}
	return int(n);
}

bool Cpu::pushSerialRx(uint8_t data)
{
	if (m_rxCount >= kRxQueueSize)
		return false;
	m_rxQueue[(m_rxHead + m_rxCount) % kRxQueueSize] = data;
	m_rxCount++;
	return true;
}

void Cpu::rx_line_tick()
{
	if (m_rxFrameBits == 0 && m_rxCount > 0) {
		// start bit, 8 data bits LSB first, stop bit
		m_rxFrame = uint16_t(0x200 | (m_rxQueue[m_rxHead] << 1));
		m_rxHead = (m_rxHead + 1) % kRxQueueSize;
		m_rxCount--;
		m_rxFrameBits = 10;
	}
	if (m_rxFrameBits) {
		m_rxLine = m_rxFrame & 1;
		m_rxFrame >>= 1;
		m_rxFrameBits--;
	} else {
		m_rxLine = 1; // idle
	}
}

// ---------------------------------------------------------------------------------------------
// m6801 internal registers

void Cpu::p1_ddr_w(uint8_t data)
{
	if (m_port_ddr[0] != data) {
		m_port_ddr[0] = data;
		m_bus.portWrite(0, (m_port_data[0] & m_port_ddr[0]) | (m_port_ddr[0] ^ 0xff), m_port_ddr[0]);
	}
}

uint8_t Cpu::p1_data_r()
{
	const uint8_t ddr = m_port_ddr[0] & ~m_port_ddr_override[0];

	if (ddr == 0xff)
		return m_port_data[0];
	else
		return (m_bus.portRead(0) & ~ddr) | (m_port_data[0] & ddr);
}

void Cpu::p1_data_w(uint8_t data)
{
	m_port_data[0] = data;
	m_bus.portWrite(0, (m_port_data[0] & m_port_ddr[0]) | (m_port_ddr[0] ^ 0xff), m_port_ddr[0]);
}

// hd6301x_cpu_device::write_port2
void Cpu::write_port2()
{
	if (!m_port2_written)
		return;

	uint8_t ddr = m_port_ddr[1];
	if (m_tcsr2 & TCSR2_OE1)
		ddr |= 0x02;
	if (m_tcsr2 & TCSR2_OE2)
		ddr |= 0x20;

	uint8_t data = uint8_t((m_port_data[1] & ddr) | (ddr ^ 0xff));

	if (m_trcsr & M6801_TRCSR_TE) {
		data = uint8_t((data & 0xef) | (m_tx << 4));
		ddr |= 0x10;
	}
	if ((m_tcsr3 & 0x0c) != 0) {
		data = uint8_t((data & 0xbf) | (m_tout3 << 6));
		ddr |= 0x40;
	}

	m_bus.portWrite(1, data, ddr);
}

void Cpu::p2_ddr_w(uint8_t data)
{
	if (m_port_ddr[1] != data) {
		m_port_ddr[1] = data;
		write_port2();
	}
}

uint8_t Cpu::p2_data_r()
{
	const uint8_t ddr = m_port_ddr[1] & ~m_port_ddr_override[1];

	if (ddr == 0xff)
		return m_port_data[1];

	uint8_t in = m_bus.portRead(1);
	if (!m_rxFromPin)
		in = uint8_t((in & ~M6801_PORT2_IO3) | (m_rxLine << 3)); // port: P23 is the queue's line
	return (in & ~ddr) | (m_port_data[1] & ddr);
}

void Cpu::p2_data_w(uint8_t data)
{
	m_port_data[1] = data;
	m_port2_written = true;
	write_port2();
}

void Cpu::p3_ddr_w(uint8_t data)
{
	if (m_port_ddr[2] != data) {
		m_port_ddr[2] = data;
		m_bus.portWrite(2, (m_port_data[2] & m_port_ddr[2]) | (m_port_ddr[2] ^ 0xff), m_port_ddr[2]);
	}
}

uint8_t Cpu::p3_data_r(bool se)
{
	if (se) {
		if (m_pending_isf_clear) {
			m_p3csr &= ~M6801_P3CSR_IS3_FLAG;
			m_pending_isf_clear = false;
		}

		if (!(m_p3csr & M6801_P3CSR_OSS))
			set_os3(1);
	}

	uint8_t data;
	const uint8_t ddr = m_port_ddr[2] & ~m_port_ddr_override[2];

	if ((m_p3csr & M6801_P3CSR_LE) || (ddr == 0xff))
		data = m_port_data[2];
	else
		data = (m_bus.portRead(2) & ~ddr) | (m_port_data[2] & ddr);

	if (se) {
		m_port3_latched = 0;

		if (!(m_p3csr & M6801_P3CSR_OSS))
			set_os3(0);
	}

	return data;
}

void Cpu::p3_data_w(uint8_t data)
{
	if (m_pending_isf_clear) {
		m_p3csr &= ~M6801_P3CSR_IS3_FLAG;
		m_pending_isf_clear = false;
	}

	if (m_p3csr & M6801_P3CSR_OSS)
		set_os3(1);

	m_port_data[2] = data;
	m_bus.portWrite(2, (m_port_data[2] & m_port_ddr[2]) | (m_port_ddr[2] ^ 0xff), m_port_ddr[2]);

	if (m_p3csr & M6801_P3CSR_OSS)
		set_os3(0);
}

uint8_t Cpu::p3_csr_r(bool se)
{
	if ((m_p3csr & M6801_P3CSR_IS3_FLAG) && se)
		m_pending_isf_clear = true;

	return m_p3csr;
}

void Cpu::p3_csr_w(uint8_t data)
{
	m_p3csr = data;
}

void Cpu::p4_ddr_w(uint8_t data)
{
	if (m_port_ddr[3] != data) {
		m_port_ddr[3] = data;
		m_bus.portWrite(3, (m_port_data[3] & m_port_ddr[3]) | (m_port_ddr[3] ^ 0xff), m_port_ddr[3]);
	}
}

uint8_t Cpu::p4_data_r()
{
	const uint8_t ddr = m_port_ddr[3] & ~m_port_ddr_override[3];

	if (ddr == 0xff)
		return m_port_data[3];
	else
		return (m_bus.portRead(3) & ~ddr) | (m_port_data[3] & ddr);
}

void Cpu::p4_data_w(uint8_t data)
{
	m_port_data[3] = data;
	m_bus.portWrite(3, (m_port_data[3] & m_port_ddr[3]) | (m_port_ddr[3] ^ 0xff), m_port_ddr[3]);
}

uint8_t Cpu::tcsr_r(bool se)
{
	if (se)
		m_pending_tcsr = 0;
	return m_tcsr;
}

void Cpu::tcsr_w(uint8_t data)
{
	data &= 0x1f;

	m_tcsr = data | (m_tcsr & 0xe0);
	m_pending_tcsr &= m_tcsr;
	check_irq2();
}

uint8_t Cpu::ch_r(bool se)
{
	if (!(m_pending_tcsr & TCSR_TOF) && se)
		m_tcsr &= ~TCSR_TOF;
	return uint8_t(m_counter >> 8);
}

uint8_t Cpu::cl_r()
{
	return uint8_t(m_counter);
}

void Cpu::ch_w(uint8_t data)
{
	m_latch09 = data; // 6301 only
	setLo16(m_counter, 0xfff8);
	setHi16(m_timer_over, hi16(m_counter));
	modified_counters();
}

void Cpu::cl_w(uint8_t data)
{
	setLo16(m_counter, uint16_t((m_latch09 << 8) | data));
	setHi16(m_timer_over, hi16(m_counter));
	modified_counters();
}

uint8_t Cpu::ocrh_r()
{
	return uint8_t(m_output_compare >> 8);
}

uint8_t Cpu::ocrl_r()
{
	return uint8_t(m_output_compare);
}

void Cpu::ocrh_w(uint8_t data)
{
	if (!(m_pending_tcsr & TCSR_OCF))
		m_tcsr &= ~TCSR_OCF;

	if (uint8_t(m_output_compare >> 8) != data) {
		m_output_compare = (m_output_compare & 0xffff00ffu) | (uint32_t(data) << 8);
		modified_counters();
	}
}

void Cpu::ocrl_w(uint8_t data)
{
	if (!(m_pending_tcsr & TCSR_OCF))
		m_tcsr &= ~TCSR_OCF;

	if (uint8_t(m_output_compare) != data) {
		m_output_compare = (m_output_compare & 0xffffff00u) | data;
		modified_counters();
	}
}

uint8_t Cpu::icrh_r(bool se)
{
	if (!(m_pending_tcsr & TCSR_ICF) && se)
		m_tcsr &= ~TCSR_ICF;
	return uint8_t(m_input_capture >> 8);
}

uint8_t Cpu::icrl_r()
{
	return uint8_t(m_input_capture);
}

uint8_t Cpu::sci_rmcr_r()
{
	return m_rmcr;
}

void Cpu::sci_rmcr_w(uint8_t data)
{
	set_rmcr(data);
}

uint8_t Cpu::sci_trcsr_r(bool se)
{
	if (se) {
		if (m_trcsr & M6801_TRCSR_TDRE)
			m_trcsr_read_tdre = 1;

		if (m_trcsr & M6801_TRCSR_ORFE)
			m_trcsr_read_orfe = 1;

		if (m_trcsr & M6801_TRCSR_RDRF)
			m_trcsr_read_rdrf = 1;
	}

	return m_trcsr;
}

void Cpu::sci_trcsr_w(uint8_t data)
{
	if ((data & M6801_TRCSR_TE) && !(m_trcsr & M6801_TRCSR_TE)) {
		m_txstate = M6801_TX_STATE_INIT;
		m_txbits = 0;
		m_tx = 1;
	}

	if ((data & M6801_TRCSR_RE) && !(m_trcsr & M6801_TRCSR_RE))
		m_rxbits = 0;

	m_trcsr = (m_trcsr & 0xe0) | (data & 0x1f);

	// port: an enable may have made a request pending; re-check before the next instruction
	if (m_inRun)
		m_abortSlice = true;
}

uint8_t Cpu::sci_rdr_r(bool se)
{
	if (se) {
		if (m_trcsr_read_orfe) {
			m_trcsr_read_orfe = 0;
			m_trcsr &= ~M6801_TRCSR_ORFE;
		}

		if (m_trcsr_read_rdrf) {
			m_trcsr_read_rdrf = 0;
			m_trcsr &= ~M6801_TRCSR_RDRF;
		}
	}

	return m_rdr;
}

void Cpu::sci_tdr_w(uint8_t data)
{
	if (m_trcsr_read_tdre) {
		m_trcsr_read_tdre = 0;
		m_trcsr &= ~M6801_TRCSR_TDRE;
	}
	m_tdr = data;
}

uint8_t Cpu::rcr_r()
{
	return m_ram_ctrl | 0x30; // hd6301x
}

void Cpu::rcr_w(uint8_t data)
{
	m_ram_ctrl = data;
	check_irq_lines(); // hd6301x
}

// ---------------------------------------------------------------------------------------------
// hd6301x registers

void Cpu::p2_ddr_2bit_w(uint8_t data)
{
	// HD6301X DDR2 is 2-bit (it is 8-bit again on HD6301Y)
	p2_ddr_w(uint8_t(((data & 0x02) ? 0xfe : 0x00) | (data & 0x01)));
}

// hd6301y_cpu_device::p5_data_r
uint8_t Cpu::p5_data_r()
{
	const uint8_t ddr = m_p5_ddr;
	if (ddr == 0xff)
		return m_p5_data;
	uint8_t data = m_bus.portRead(4);

	if (m_irq_state[IRQ1])
		data &= 0xfe;
	if (m_irq_state[IRQ2])
		data &= 0xfd;
	if (m_is3_state)
		data |= 0x10;

	return uint8_t((data & ~ddr) | (m_p5_data & ddr));
}

void Cpu::p5_ddr_w(uint8_t data)
{
	if (m_p5_ddr != data) {
		m_p5_ddr = data;
		m_bus.portWrite(4, uint8_t((m_p5_data & m_p5_ddr) | (m_p5_ddr ^ 0xff)), m_p5_ddr);
	}
}

void Cpu::p5_data_w(uint8_t data)
{
	m_p5_data = data;
	m_bus.portWrite(4, uint8_t((m_p5_data & m_p5_ddr) | (m_p5_ddr ^ 0xff)), m_p5_ddr);
}

void Cpu::clear_pending_isf()
{
	// IS flag is cleared when reading/writing P6 after reading P6 CSR
	if (m_pending_isf_clear) {
		m_p6csr &= 0x7f;
		m_pending_isf_clear = false;
	}
}

uint8_t Cpu::p6_csr_r(bool se)
{
	if (se)
		m_pending_isf_clear = true;
	return uint8_t(m_p6csr | 7);
}

void Cpu::p6_csr_w(uint8_t data)
{
	m_p6csr = uint8_t((m_p6csr & 0x80) | (data & 0x7f));
	check_irq2();
}

void Cpu::p6_ddr_w(uint8_t data)
{
	if (m_p6_ddr != data) {
		m_p6_ddr = data;
		m_bus.portWrite(5, uint8_t((m_p6_data & m_p6_ddr) | (m_p6_ddr ^ 0xff)), m_p6_ddr);
	}
}

uint8_t Cpu::p6_data_r()
{
	clear_pending_isf(); // HD6301Y
	const uint8_t ddr = m_p6_ddr;
	if (ddr == 0xff)
		return m_p6_data;
	return uint8_t((m_bus.portRead(5) & ~ddr) | (m_p6_data & ddr));
}

void Cpu::p6_data_w(uint8_t data)
{
	clear_pending_isf(); // HD6301Y
	m_p6_data = data;
	m_bus.portWrite(5, uint8_t((m_p6_data & m_p6_ddr) | (m_p6_ddr ^ 0xff)), m_p6_ddr);
}

uint8_t Cpu::tcsr2_r(bool se)
{
	if (se) {
		m_pending_tcsr &= ~(TCSR_ICF | TCSR_OCF);
		m_pending_tcsr2 = 0;
	}
	return uint8_t(m_tcsr2 | (m_tcsr & (TCSR_ICF | TCSR_OCF)) | 0x10);
}

void Cpu::tcsr2_w(uint8_t data)
{
	data &= TCSR2_OE1 | TCSR2_OE2 | TCSR2_OLVL2 | TCSR2_EOCI2;
	m_tcsr2 = uint8_t(data | (m_tcsr2 & TCSR2_OCF2));
	m_pending_tcsr2 &= m_tcsr2;
	check_irq2();
}

uint8_t Cpu::ocr2h_r()
{
	return uint8_t(m_output_compare2 >> 8);
}

uint8_t Cpu::ocr2l_r()
{
	return uint8_t(m_output_compare2);
}

void Cpu::ocr2h_w(uint8_t data)
{
	if (!(m_pending_tcsr2 & TCSR2_OCF2))
		m_tcsr2 &= ~TCSR2_OCF2;

	if (uint8_t(m_output_compare2 >> 8) != data) {
		m_output_compare2 = (m_output_compare2 & 0xffff00ffu) | (uint32_t(data) << 8);
		modified_counters();
	}
}

void Cpu::ocr2l_w(uint8_t data)
{
	if (!(m_pending_tcsr2 & TCSR2_OCF2))
		m_tcsr2 &= ~TCSR2_OCF2;

	if (uint8_t(m_output_compare2) != data) {
		m_output_compare2 = (m_output_compare2 & 0xffffff00u) | data;
		modified_counters();
	}
}

void Cpu::increment_t2cnt(int amount)
{
	// MAME steps the counter one count at a time; here it jumps to each match (the same matches, in
	// the same order: nothing a match does writes TCONR)
	while (amount > 0) {
		int steps = uint8_t(uint8_t(m_tconr + 1) - m_t2cnt); // counts until ++m_t2cnt == TCONR + 1
		if (steps == 0)
			steps = 256;
		if (amount < steps) {
			m_t2cnt = uint8_t(m_t2cnt + amount);
			return;
		}
		amount -= steps;
		{
			m_t2cnt = 0;

			if (m_tcsr3 & 0x08) {
				const bool level = (m_tcsr3 & 0x04) != 0;
				if (m_tout3 != level) {
					m_tout3 = level;
					m_port2_written = true;
					write_port2();
				}
			} else if (m_tcsr3 & 0x04) {
				m_tout3 = !m_tout3;
				m_port2_written = true;
				write_port2();
			}

			if ((m_rmcr & 0x20) && !m_use_ext_serclock)
				sci_clock_internal(32);

			m_tcsr3 |= 0x80;
			m_timer_next = 0; // HACK (MAME)
		}
	}
}

uint8_t Cpu::t2cnt_r()
{
	return m_t2cnt;
}

void Cpu::t2cnt_w(uint8_t data)
{
	m_t2cnt = data;
	m_t2cnt_written = true;
}

void Cpu::tconr_w(uint8_t data)
{
	m_tconr = data;
}

uint8_t Cpu::tcsr3_r()
{
	return m_tcsr3;
}

void Cpu::tcsr3_w(uint8_t data)
{
	const bool tout3_last_enable = (m_tcsr3 & 0x0c) != 0;

	// Bit 5 does not exist and Bit 7 can only be written with 0
	m_tcsr3 = uint8_t(data & (0x5f | (m_tcsr3 & 0x80)));

	if (m_tout3 && !(data & 0x10)) {
		m_tout3 = false;
		write_port2();
	} else if (tout3_last_enable ? (data & 0x0c) == 0 : (data & 0x0c) != 0) {
		m_port2_written = true;
		write_port2();
	}

	check_irq2();
}

// ---------------------------------------------------------------------------------------------
// state

void Cpu::save(State &s) const
{
	std::memset(&s, 0, sizeof(s));
	s.pc = m_pc; s.ppc = m_ppc; s.s = m_s; s.x = m_x; s.ea = m_ea;
	s.a = m_a; s.b = m_b; s.cc = m_cc;
	s.waiState = m_wai_state; s.nmiState = m_nmi_state; s.nmiPending = m_nmi_pending;
	std::memcpy(s.irqState, m_irq_state, sizeof(s.irqState));
	std::memcpy(s.ram, m_ram, sizeof(s.ram));
	std::memcpy(s.portDdr, m_port_ddr, 4);
	std::memcpy(s.portData, m_port_data, 4);
	std::memcpy(s.portDdrOverride, m_port_ddr_override, 4);
	s.p3csr = m_p3csr; s.tcsr = m_tcsr; s.pendingTcsr = m_pending_tcsr; s.ramCtrl = m_ram_ctrl;
	s.counter = m_counter; s.outputCompare = m_output_compare; s.timerOver = m_timer_over;
	s.timerNext = m_timer_next; s.inputCapture = m_input_capture;
	s.pendingIsfClear = m_pending_isf_clear; s.port3Latched = uint8_t(m_port3_latched);
	s.port2Written = m_port2_written;
	s.trcsr = m_trcsr; s.rmcr = m_rmcr; s.rdr = m_rdr; s.tdr = m_tdr; s.rsr = m_rsr; s.tshr = m_tshr;
	s.rxbits = m_rxbits; s.txbits = m_txbits; s.txstate = m_txstate;
	s.trcsrReadTdre = m_trcsr_read_tdre; s.trcsrReadOrfe = m_trcsr_read_orfe;
	s.trcsrReadRdrf = m_trcsr_read_rdrf; s.tx = m_tx; s.sciClocks = m_sci_clocks;
	s.useExtSerclock = m_use_ext_serclock; s.latch09 = m_latch09;
	s.is3State = uint8_t(m_is3_state); s.standby = m_standby;
	s.sciTimerOn = m_sciTimerOn; s.rxLine = m_rxLine; s.txByte = m_txByte;
	s.sciPeriod = m_sciPeriod; s.sciLeft = m_sciLeft; s.extClkAcc = m_extClkAcc;
	s.rxFrame = m_rxFrame; s.rxFrameBits = m_rxFrameBits; s.rxHead = m_rxHead; s.rxCount = m_rxCount;
	std::memcpy(s.rxQueue, m_rxQueue, sizeof(s.rxQueue));
	s.tcsr2 = m_tcsr2; s.pendingTcsr2 = m_pending_tcsr2; s.t2cnt = m_t2cnt; s.tconr = m_tconr;
	s.tcsr3 = m_tcsr3; s.tout3 = m_tout3; s.t2cntWritten = m_t2cnt_written;
	s.outputCompare2 = m_output_compare2; s.p6Ddr = m_p6_ddr; s.p6Data = m_p6_data;
	s.p5Ddr = m_p5_ddr; s.p5Data = m_p5_data; s.p6csr = m_p6csr; s.trcsr2 = m_trcsr2;
}

void Cpu::load(const State &s)
{
	m_pc = s.pc; m_ppc = s.ppc; m_s = s.s; m_x = s.x; m_ea = s.ea;
	m_a = s.a; m_b = s.b; m_cc = s.cc;
	m_wai_state = s.waiState; m_nmi_state = s.nmiState; m_nmi_pending = s.nmiPending;
	std::memcpy(m_irq_state, s.irqState, sizeof(m_irq_state));
	std::memcpy(m_ram, s.ram, sizeof(m_ram));
	std::memcpy(m_port_ddr, s.portDdr, 4);
	std::memcpy(m_port_data, s.portData, 4);
	std::memcpy(m_port_ddr_override, s.portDdrOverride, 4);
	m_p3csr = s.p3csr; m_tcsr = s.tcsr; m_pending_tcsr = s.pendingTcsr; m_ram_ctrl = s.ramCtrl;
	m_counter = s.counter; m_output_compare = s.outputCompare; m_timer_over = s.timerOver;
	m_timer_next = s.timerNext; m_input_capture = s.inputCapture;
	m_pending_isf_clear = s.pendingIsfClear != 0; m_port3_latched = s.port3Latched;
	m_port2_written = s.port2Written != 0;
	m_trcsr = s.trcsr; m_rmcr = s.rmcr; m_rdr = s.rdr; m_tdr = s.tdr; m_rsr = s.rsr; m_tshr = s.tshr;
	m_rxbits = s.rxbits; m_txbits = s.txbits; m_txstate = s.txstate;
	m_trcsr_read_tdre = s.trcsrReadTdre; m_trcsr_read_orfe = s.trcsrReadOrfe;
	m_trcsr_read_rdrf = s.trcsrReadRdrf; m_tx = s.tx; m_sci_clocks = s.sciClocks;
	m_use_ext_serclock = s.useExtSerclock != 0; m_latch09 = s.latch09;
	m_is3_state = s.is3State; m_standby = s.standby != 0;
	m_sciTimerOn = s.sciTimerOn != 0; m_rxLine = s.rxLine; m_txByte = s.txByte;
	m_sciPeriod = s.sciPeriod; m_sciLeft = s.sciLeft; m_extClkAcc = s.extClkAcc;
	m_rxFrame = s.rxFrame; m_rxFrameBits = s.rxFrameBits;
	m_rxHead = std::clamp(s.rxHead, 0, kRxQueueSize - 1);
	m_rxCount = std::clamp(s.rxCount, 0, kRxQueueSize);
	std::memcpy(m_rxQueue, s.rxQueue, sizeof(m_rxQueue));
	m_tcsr2 = s.tcsr2; m_pending_tcsr2 = s.pendingTcsr2; m_t2cnt = s.t2cnt; m_tconr = s.tconr;
	m_tcsr3 = s.tcsr3; m_tout3 = s.tout3 != 0; m_t2cnt_written = s.t2cntWritten != 0;
	m_output_compare2 = s.outputCompare2; m_p6_ddr = s.p6Ddr; m_p6_data = s.p6Data;
	m_p5_ddr = s.p5Ddr; m_p5_data = s.p5Data; m_p6csr = s.p6csr; m_trcsr2 = s.trcsr2;
	m_extPending = 0;
	m_sciBusy = false;
	m_abortSlice = false;
}

// ---------------------------------------------------------------------------------------------
// opcodes (6800ops.hxx)
//
// HNZVC
// ? = undefined, * = affected, - = unaffected, 0 = cleared, 1 = set, # = ccr directly affected
// by instruction, @ = special - carry set if bit 7 is set

/* HD63701 only */
void Cpu::trap()
{
	// illegal opcode (MAME logs it)
	m_trapCount++;
	PC--;
	take_trap();
}

/* $01 NOP */
void Cpu::nop()
{
}

/* $04 LSRD inherent -0*-* */
void Cpu::lsrd()
{
	uint16_t t;
	CLR_NZVC; t = getD(); CC |= (t & 0x0001);
	t >>= 1; SET_Z16(t);
	if (NXORC) SEV;
	setD(t);
}

/* $05 ASLD inherent ?**** */
void Cpu::asld()
{
	int r;
	uint16_t t;
	t = getD(); r = t << 1;
	CLR_NZVC; SET_FLAGS16(t, t, r);
	setD(uint16_t(r));
}

/* $06 TAP inherent ##### */
void Cpu::tap()
{
	CC = A;

	// TAP temporarily sets the I flag and blocks IRQ until the next opcode
	// (if the next opcode is TAP, IRQ is blocked again)
	execute_one();
	check_irq_lines();
}

/* $07 TPA inherent ----- */
void Cpu::tpa()
{
	A = CC;
}

/* $08 INX inherent --*-- */
void Cpu::inx()
{
	++X;
	CLR_Z; SET_Z16(X);
}

/* $09 DEX inherent --*-- */
void Cpu::dex()
{
	--X;
	CLR_Z; SET_Z16(X);
}

/* $0a CLV */
void Cpu::clv()
{
	CLV;
}

/* $0b SEV */
void Cpu::sev()
{
	SEV;
}

/* $0c CLC */
void Cpu::clc()
{
	CLC;
}

/* $0d SEC */
void Cpu::sec()
{
	SEC;
}

/* $0e CLI */
void Cpu::cli()
{
	const uint8_t i = CC & 0x10;
	CLI;

	// pending IRQ won't be triggered until next machine cycle
	if (i) execute_one();
	check_irq_lines();
}

/* $0f SEI */
void Cpu::sei()
{
	SEI;
}

/* $10 SBA inherent -**** */
void Cpu::sba()
{
	uint16_t t;
	t = A - B;
	CLR_NZVC; SET_FLAGS8(A, B, t);
	A = uint8_t(t);
}

/* $11 CBA inherent -**** */
void Cpu::cba()
{
	uint16_t t;
	t = A - B;
	CLR_NZVC; SET_FLAGS8(A, B, t);
}

/* $12 ILLEGAL */
void Cpu::undoc1()
{
	X += RM(S + 1);
}

/* $13 ILLEGAL */
void Cpu::undoc2()
{
	X += RM(S + 1);
}

/* $16 TAB inherent -**0- */
void Cpu::tab()
{
	B = A;
	CLR_NZV; SET_NZ8(B);
}

/* $17 TBA inherent -**0- */
void Cpu::tba()
{
	A = B;
	CLR_NZV; SET_NZ8(A);
}

/* $18 XGDX inherent ----- */ /* HD63701Y0 only */
void Cpu::xgdx()
{
	const uint16_t t = X;
	X = getD();
	setD(t);
}

/* $19 DAA inherent (A) -**0* */
void Cpu::daa()
{
	uint8_t msn, lsn;
	uint16_t t, cf = 0;
	msn = A & 0xf0; lsn = A & 0x0f;
	if (lsn > 0x09 || CC & 0x20) cf |= 0x06;
	if (msn > 0x80 && lsn > 0x09) cf |= 0x60;
	if (msn > 0x90 || CC & 0x01) cf |= 0x60;
	t = cf + A;
	CLR_NZV; // keep carry from previous operation
	SET_NZ8(uint8_t(t)); SET_C8(t);
	A = uint8_t(t);
}

/* $1a SLP */ /* HD63701Y0 only */
void Cpu::slp()
{
	// wait for next IRQ (same as waiting of WAI)
	m_wai_state |= M6800_SLP;

	check_irq_lines();
	if (m_wai_state & M6800_SLP)
		eat_cycles();
}

/* $1b ABA inherent ***** */
void Cpu::aba()
{
	uint16_t t;
	t = A + B;
	CLR_HNZVC; SET_FLAGS8(A, B, t); SET_H(A, B, t);
	A = uint8_t(t);
}

/* $20 BRA relative ----- */
void Cpu::bra()
{
	uint8_t t;
	BRANCH(1);
}

/* $21 BRN relative ----- */
void Cpu::brn()
{
	uint8_t t;
	BRANCH(0);
}

/* $22 BHI relative ----- */
void Cpu::bhi()
{
	uint8_t t;
	BRANCH(!(CC & 0x05));
}

/* $23 BLS relative ----- */
void Cpu::bls()
{
	uint8_t t;
	BRANCH(CC & 0x05);
}

/* $24 BCC relative ----- */
void Cpu::bcc()
{
	uint8_t t;
	BRANCH(!(CC & 0x01));
}

/* $25 BCS relative ----- */
void Cpu::bcs()
{
	uint8_t t;
	BRANCH(CC & 0x01);
}

/* $26 BNE relative ----- */
void Cpu::bne()
{
	uint8_t t;
	BRANCH(!(CC & 0x04));
}

/* $27 BEQ relative ----- */
void Cpu::beq()
{
	uint8_t t;
	BRANCH(CC & 0x04);
}

/* $28 BVC relative ----- */
void Cpu::bvc()
{
	uint8_t t;
	BRANCH(!(CC & 0x02));
}

/* $29 BVS relative ----- */
void Cpu::bvs()
{
	uint8_t t;
	BRANCH(CC & 0x02);
}

/* $2a BPL relative ----- */
void Cpu::bpl()
{
	uint8_t t;
	BRANCH(!(CC & 0x08));
}

/* $2b BMI relative ----- */
void Cpu::bmi()
{
	uint8_t t;
	BRANCH(CC & 0x08);
}

/* $2c BGE relative ----- */
void Cpu::bge()
{
	uint8_t t;
	BRANCH(!NXORV);
}

/* $2d BLT relative ----- */
void Cpu::blt()
{
	uint8_t t;
	BRANCH(NXORV);
}

/* $2e BGT relative ----- */
void Cpu::bgt()
{
	uint8_t t;
	BRANCH(!(NXORV || CC & 0x04));
}

/* $2f BLE relative ----- */
void Cpu::ble()
{
	uint8_t t;
	BRANCH(NXORV || CC & 0x04);
}

/* $30 TSX inherent ----- */
void Cpu::tsx()
{
	X = uint16_t(S + 1);
}

/* $31 INS inherent ----- */
void Cpu::ins()
{
	++S;
}

/* $32 PULA inherent ----- */
void Cpu::pula()
{
	A = pullbyte();
}

/* $33 PULB inherent ----- */
void Cpu::pulb()
{
	B = pullbyte();
}

/* $34 DES inherent ----- */
void Cpu::des()
{
	--S;
}

/* $35 TXS inherent ----- */
void Cpu::txs()
{
	S = uint16_t(X - 1);
}

/* $36 PSHA inherent ----- */
void Cpu::psha()
{
	pushbyte(A);
}

/* $37 PSHB inherent ----- */
void Cpu::pshb()
{
	pushbyte(B);
}

/* $38 PULX inherent ----- */
void Cpu::pulx()
{
	X = pullword();
}

/* $39 RTS inherent ----- */
void Cpu::rts()
{
	PC = pullword();
}

/* $3a ABX inherent ----- */
void Cpu::abx()
{
	X += B;
}

/* $3b RTI inherent ##### */
void Cpu::rti()
{
	CC = pullbyte();
	B = pullbyte();
	A = pullbyte();
	X = pullword();
	PC = pullword();

	check_irq_lines();
}

/* $3c PSHX inherent ----- */
void Cpu::pshx()
{
	pushword(X);
}

/* $3d MUL inherent --*-@ */
void Cpu::mul()
{
	uint16_t t;
	t = uint16_t(A * B);
	CLR_C;
	if (t & 0x80) SEC;
	setD(t);
}

/* $3e WAI inherent ----- */
void Cpu::wai()
{
	// WAI stacks the entire machine state on the hardware stack,
	// then waits for an interrupt.
	m_wai_state |= M6800_WAI;

	pushword(PC);
	pushword(X);
	pushbyte(A);
	pushbyte(B);
	pushbyte(CC);

	check_irq_lines();
	if (m_wai_state & M6800_WAI)
		eat_cycles();
}

/* $3f SWI absolute indirect ----- */
void Cpu::swi()
{
	pushword(PC);
	pushword(X);
	pushbyte(A);
	pushbyte(B);
	pushbyte(CC);

	SEI;
	PC = rm16(0xfffa);
}

/* $40 NEGA inherent ?**** */
void Cpu::nega()
{
	uint16_t r;
	r = uint16_t(-A);
	CLR_NZVC; SET_FLAGS8(0, A, r);
	A = uint8_t(r);
}

/* $43 COMA inherent -**01 */
void Cpu::coma()
{
	A = uint8_t(~A);
	CLR_NZV; SET_NZ8(A); SEC;
}

/* $44 LSRA inherent -0*-* */
void Cpu::lsra()
{
	CLR_NZVC; CC |= (A & 0x01);
	A >>= 1; SET_Z8(A);
	if (NXORC) SEV;
}

/* $46 RORA inherent -**-* */
void Cpu::rora()
{
	uint8_t r;
	r = uint8_t((CC & 0x01) << 7);
	CLR_NZVC; CC |= (A & 0x01);
	r |= A >> 1; SET_NZ8(r);
	if (NXORC) SEV;
	A = r;
}

/* $47 ASRA inherent ?**-* */
void Cpu::asra()
{
	CLR_NZVC; CC |= (A & 0x01);
	A >>= 1; A |= ((A & 0x40) << 1);
	SET_NZ8(A);
	if (NXORC) SEV;
}

/* $48 ASLA inherent ?**** */
void Cpu::asla()
{
	uint16_t r;
	r = uint16_t(A << 1);
	CLR_NZVC; SET_FLAGS8(A, A, r);
	A = uint8_t(r);
}

/* $49 ROLA inherent -**** */
void Cpu::rola()
{
	uint16_t t, r;
	t = A; r = CC & 0x01; r |= t << 1;
	CLR_NZVC; SET_FLAGS8(t, t, r);
	A = uint8_t(r);
}

/* $4a DECA inherent -***- */
void Cpu::deca()
{
	--A;
	CLR_NZV; SET_FLAGS8D(A);
}

/* $4c INCA inherent -***- */
void Cpu::inca()
{
	++A;
	CLR_NZV; SET_FLAGS8I(A);
}

/* $4d TSTA inherent -**0- */
void Cpu::tsta()
{
	CLR_NZVC; SET_NZ8(A);
}

/* $4f CLRA inherent -0100 */
void Cpu::clra()
{
	A = 0;
	CLR_NZVC; SEZ;
}

/* $50 NEGB inherent ?**** */
void Cpu::negb()
{
	uint16_t r;
	r = uint16_t(-B);
	CLR_NZVC; SET_FLAGS8(0, B, r);
	B = uint8_t(r);
}

/* $53 COMB inherent -**01 */
void Cpu::comb()
{
	B = uint8_t(~B);
	CLR_NZV; SET_NZ8(B); SEC;
}

/* $54 LSRB inherent -0*-* */
void Cpu::lsrb()
{
	CLR_NZVC; CC |= (B & 0x01);
	B >>= 1; SET_Z8(B);
	if (NXORC) SEV;
}

/* $56 RORB inherent -**-* */
void Cpu::rorb()
{
	uint8_t r;
	r = uint8_t((CC & 0x01) << 7);
	CLR_NZVC; CC |= (B & 0x01);
	r |= B >> 1; SET_NZ8(r);
	if (NXORC) SEV;
	B = r;
}

/* $57 ASRB inherent ?**-* */
void Cpu::asrb()
{
	CLR_NZVC; CC |= (B & 0x01);
	B >>= 1; B |= ((B & 0x40) << 1);
	SET_NZ8(B);
	if (NXORC) SEV;
}

/* $58 ASLB inherent ?**** */
void Cpu::aslb()
{
	uint16_t r;
	r = uint16_t(B << 1);
	CLR_NZVC; SET_FLAGS8(B, B, r);
	B = uint8_t(r);
}

/* $59 ROLB inherent -**** */
void Cpu::rolb()
{
	uint16_t t, r;
	t = B; r = CC & 0x01; r |= t << 1;
	CLR_NZVC; SET_FLAGS8(t, t, r);
	B = uint8_t(r);
}

/* $5a DECB inherent -***- */
void Cpu::decb()
{
	--B;
	CLR_NZV; SET_FLAGS8D(B);
}

/* $5c INCB inherent -***- */
void Cpu::incb()
{
	++B;
	CLR_NZV; SET_FLAGS8I(B);
}

/* $5d TSTB inherent -**0- */
void Cpu::tstb()
{
	CLR_NZVC; SET_NZ8(B);
}

/* $5f CLRB inherent -0100 */
void Cpu::clrb()
{
	B = 0;
	CLR_NZVC; SEZ;
}

/* $60 NEG indexed ?**** */
void Cpu::neg_ix()
{
	uint16_t r, t;
	IDXBYTE(t); r = uint16_t(-t);
	CLR_NZVC; SET_FLAGS8(0, t, r);
	WM(EAD, r);
}

/* $61 AIM --**0- */ /* HD63701Y0 only */
void Cpu::aim_ix()
{
	uint8_t t, r;
	IMMBYTE(t);
	IDXBYTE(r);
	r &= t;
	CLR_NZV; SET_NZ8(r);
	WM(EAD, r);
}

/* $62 OIM --**0- */ /* HD63701Y0 only */
void Cpu::oim_ix()
{
	uint8_t t, r;
	IMMBYTE(t);
	IDXBYTE(r);
	r |= t;
	CLR_NZV; SET_NZ8(r);
	WM(EAD, r);
}

/* $63 COM indexed -**01 */
void Cpu::com_ix()
{
	uint8_t t;
	IDXBYTE(t); t = uint8_t(~t);
	CLR_NZV; SET_NZ8(t); SEC;
	WM(EAD, t);
}

/* $64 LSR indexed -0*-* */
void Cpu::lsr_ix()
{
	uint8_t t;
	IDXBYTE(t); CLR_NZVC; CC |= (t & 0x01);
	t >>= 1; SET_Z8(t);
	if (NXORC) SEV;
	WM(EAD, t);
}

/* $65 EIM --**0- */ /* HD63701Y0 only */
void Cpu::eim_ix()
{
	uint8_t t, r;
	IMMBYTE(t);
	IDXBYTE(r);
	r ^= t;
	CLR_NZV; SET_NZ8(r);
	WM(EAD, r);
}

/* $66 ROR indexed -**-* */
void Cpu::ror_ix()
{
	uint8_t t, r;
	IDXBYTE(t); r = uint8_t((CC & 0x01) << 7);
	CLR_NZVC; CC |= (t & 0x01);
	r |= t >> 1; SET_NZ8(r);
	if (NXORC) SEV;
	WM(EAD, r);
}

/* $67 ASR indexed ?**-* */
void Cpu::asr_ix()
{
	uint8_t t;
	IDXBYTE(t); CLR_NZVC; CC |= (t & 0x01);
	t >>= 1; t |= ((t & 0x40) << 1);
	SET_NZ8(t);
	if (NXORC) SEV;
	WM(EAD, t);
}

/* $68 ASL indexed ?**** */
void Cpu::asl_ix()
{
	uint16_t t, r;
	IDXBYTE(t); r = uint16_t(t << 1);
	CLR_NZVC; SET_FLAGS8(t, t, r);
	WM(EAD, r);
}

/* $69 ROL indexed -**** */
void Cpu::rol_ix()
{
	uint16_t t, r;
	IDXBYTE(t); r = CC & 0x01; r |= t << 1;
	CLR_NZVC; SET_FLAGS8(t, t, r);
	WM(EAD, r);
}

/* $6a DEC indexed -***- */
void Cpu::dec_ix()
{
	uint8_t t;
	IDXBYTE(t); --t;
	CLR_NZV; SET_FLAGS8D(t);
	WM(EAD, t);
}

/* $6b TIM --**0- */ /* HD63701Y0 only */
void Cpu::tim_ix()
{
	uint8_t t, r;
	IMMBYTE(t);
	IDXBYTE(r);
	r &= t;
	CLR_NZV; SET_NZ8(r);
}

/* $6c INC indexed -***- */
void Cpu::inc_ix()
{
	uint8_t t;
	IDXBYTE(t); ++t;
	CLR_NZV; SET_FLAGS8I(t);
	WM(EAD, t);
}

/* $6d TST indexed -**0- */
void Cpu::tst_ix()
{
	uint8_t t;
	IDXBYTE(t); CLR_NZVC; SET_NZ8(t);
}

/* $6e JMP indexed ----- */
void Cpu::jmp_ix()
{
	INDEXED; PC = EA;
}

/* $6f CLR indexed -0100 */
void Cpu::clr_ix()
{
	INDEXED; RM(EAD); WM(EAD, 0);
	CLR_NZVC; SEZ;
}

/* $70 NEG extended ?**** */
void Cpu::neg_ex()
{
	uint16_t r, t;
	EXTBYTE(t); r = uint16_t(-t);
	CLR_NZVC; SET_FLAGS8(0, t, r);
	WM(EAD, r);
}

/* $71 AIM --**0- */ /* HD63701Y0 only */
void Cpu::aim_di()
{
	uint8_t t, r;
	IMMBYTE(t);
	DIRBYTE(r);
	r &= t;
	CLR_NZV; SET_NZ8(r);
	WM(EAD, r);
}

/* $72 OIM --**0- */ /* HD63701Y0 only */
void Cpu::oim_di()
{
	uint8_t t, r;
	IMMBYTE(t);
	DIRBYTE(r);
	r |= t;
	CLR_NZV; SET_NZ8(r);
	WM(EAD, r);
}

/* $73 COM extended -**01 */
void Cpu::com_ex()
{
	uint8_t t;
	EXTBYTE(t); t = uint8_t(~t);
	CLR_NZV; SET_NZ8(t); SEC;
	WM(EAD, t);
}

/* $74 LSR extended -0*-* */
void Cpu::lsr_ex()
{
	uint8_t t;
	EXTBYTE(t);
	CLR_NZVC;
	CC |= (t & 0x01);
	t >>= 1;
	SET_Z8(t);
	if (NXORC) SEV;
	WM(EAD, t);
}

/* $75 EIM --**0- */ /* HD63701Y0 only */
void Cpu::eim_di()
{
	uint8_t t, r;
	IMMBYTE(t);
	DIRBYTE(r);
	r ^= t;
	CLR_NZV; SET_NZ8(r);
	WM(EAD, r);
}

/* $76 ROR extended -**-* */
void Cpu::ror_ex()
{
	uint8_t t, r;
	EXTBYTE(t); r = uint8_t((CC & 0x01) << 7);
	CLR_NZVC; CC |= (t & 0x01);
	r |= t >> 1; SET_NZ8(r);
	if (NXORC) SEV;
	WM(EAD, r);
}

/* $77 ASR extended ?**-* */
void Cpu::asr_ex()
{
	uint8_t t;
	EXTBYTE(t); CLR_NZVC; CC |= (t & 0x01);
	t >>= 1; t |= ((t & 0x40) << 1);
	SET_NZ8(t);
	if (NXORC) SEV;
	WM(EAD, t);
}

/* $78 ASL extended ?**** */
void Cpu::asl_ex()
{
	uint16_t t, r;
	EXTBYTE(t); r = uint16_t(t << 1);
	CLR_NZVC; SET_FLAGS8(t, t, r);
	WM(EAD, r);
}

/* $79 ROL extended -**** */
void Cpu::rol_ex()
{
	uint16_t t, r;
	EXTBYTE(t); r = CC & 0x01; r |= t << 1;
	CLR_NZVC; SET_FLAGS8(t, t, r);
	WM(EAD, r);
}

/* $7a DEC extended -***- */
void Cpu::dec_ex()
{
	uint8_t t;
	EXTBYTE(t); --t;
	CLR_NZV; SET_FLAGS8D(t);
	WM(EAD, t);
}

/* $7b TIM --**0- */ /* HD63701Y0 only */
void Cpu::tim_di()
{
	uint8_t t, r;
	IMMBYTE(t);
	DIRBYTE(r);
	r &= t;
	CLR_NZV; SET_NZ8(r);
}

/* $7c INC extended -***- */
void Cpu::inc_ex()
{
	uint8_t t;
	EXTBYTE(t); ++t;
	CLR_NZV; SET_FLAGS8I(t);
	WM(EAD, t);
}

/* $7d TST extended -**0- */
void Cpu::tst_ex()
{
	uint8_t t;
	EXTBYTE(t); CLR_NZVC; SET_NZ8(t);
}

/* $7e JMP extended ----- */
void Cpu::jmp_ex()
{
	EXTENDED; PC = EA;
}

/* $7f CLR extended -0100 */
void Cpu::clr_ex()
{
	EXTENDED; RM(EAD); WM(EAD, 0);
	CLR_NZVC; SEZ;
}

/* $80 SUBA immediate ?**** */
void Cpu::suba_im()
{
	uint16_t t, r;
	IMMBYTE(t); r = uint16_t(A - t);
	CLR_NZVC; SET_FLAGS8(A, t, r);
	A = uint8_t(r);
}

/* $81 CMPA immediate ?**** */
void Cpu::cmpa_im()
{
	uint16_t t, r;
	IMMBYTE(t); r = uint16_t(A - t);
	CLR_NZVC; SET_FLAGS8(A, t, r);
}

/* $82 SBCA immediate ?**** */
void Cpu::sbca_im()
{
	uint16_t t, r;
	IMMBYTE(t); r = uint16_t(A - t - (CC & 0x01));
	CLR_NZVC; SET_FLAGS8(A, t, r);
	A = uint8_t(r);
}

/* $83 SUBD immediate -**** */
void Cpu::subd_im()
{
	uint32_t r, d, b;
	b = immword();
	d = getD();
	r = d - b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
	setD(uint16_t(r));
}

/* $84 ANDA immediate -**0- */
void Cpu::anda_im()
{
	uint8_t t;
	IMMBYTE(t); A &= t;
	CLR_NZV; SET_NZ8(A);
}

/* $85 BITA immediate -**0- */
void Cpu::bita_im()
{
	uint8_t t, r;
	IMMBYTE(t); r = A & t;
	CLR_NZV; SET_NZ8(r);
}

/* $86 LDA immediate -**0- */
void Cpu::lda_im()
{
	IMMBYTE(A);
	CLR_NZV; SET_NZ8(A);
}

/* $88 EORA immediate -**0- */
void Cpu::eora_im()
{
	uint8_t t;
	IMMBYTE(t); A ^= t;
	CLR_NZV; SET_NZ8(A);
}

/* $89 ADCA immediate ***** */
void Cpu::adca_im()
{
	uint16_t t, r;
	IMMBYTE(t); r = uint16_t(A + t + (CC & 0x01));
	CLR_HNZVC; SET_FLAGS8(A, t, r); SET_H(A, t, r);
	A = uint8_t(r);
}

/* $8a ORA immediate -**0- */
void Cpu::ora_im()
{
	uint8_t t;
	IMMBYTE(t); A |= t;
	CLR_NZV; SET_NZ8(A);
}

/* $8b ADDA immediate ***** */
void Cpu::adda_im()
{
	uint16_t t, r;
	IMMBYTE(t); r = uint16_t(A + t);
	CLR_HNZVC; SET_FLAGS8(A, t, r); SET_H(A, t, r);
	A = uint8_t(r);
}

/* $8c CPX immediate -**** (6803) */
void Cpu::cpx_im()
{
	uint32_t r, d, b;
	b = immword();
	d = X;
	r = d - b;
	CLR_NZVC; SET_FLAGS16(d, b, r);
}

/* $8d BSR ----- */
void Cpu::bsr()
{
	uint8_t t;
	IMMBYTE(t);
	pushword(PC);
	PC += SIGNED(t);
}

/* $8e LDS immediate -**0- */
void Cpu::lds_im()
{
	S = immword();
	CLR_NZV;
	SET_NZ16(S);
}

/* $90 SUBA direct ?**** */
void Cpu::suba_di()
{
	uint16_t t, r;
	DIRBYTE(t); r = uint16_t(A - t);
	CLR_NZVC; SET_FLAGS8(A, t, r);
	A = uint8_t(r);
}

/* $91 CMPA direct ?**** */
void Cpu::cmpa_di()
{
	uint16_t t, r;
	DIRBYTE(t); r = uint16_t(A - t);
	CLR_NZVC; SET_FLAGS8(A, t, r);
}

/* $92 SBCA direct ?**** */
void Cpu::sbca_di()
{
	uint16_t t, r;
	DIRBYTE(t); r = uint16_t(A - t - (CC & 0x01));
	CLR_NZVC; SET_FLAGS8(A, t, r);
	A = uint8_t(r);
}

/* $93 SUBD direct -**** */
void Cpu::subd_di()
{
	uint32_t r, d, b;
	DIRWORD(b);
	d = getD();
	r = d - b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
	setD(uint16_t(r));
}

/* $94 ANDA direct -**0- */
void Cpu::anda_di()
{
	uint8_t t;
	DIRBYTE(t); A &= t;
	CLR_NZV; SET_NZ8(A);
}

/* $95 BITA direct -**0- */
void Cpu::bita_di()
{
	uint8_t t, r;
	DIRBYTE(t); r = A & t;
	CLR_NZV; SET_NZ8(r);
}

/* $96 LDA direct -**0- */
void Cpu::lda_di()
{
	DIRBYTE(A);
	CLR_NZV;
	SET_NZ8(A);
}

/* $97 STA direct -**0- */
void Cpu::sta_di()
{
	CLR_NZV;
	SET_NZ8(A);
	DIRECT;
	WM(EAD, A);
}

/* $98 EORA direct -**0- */
void Cpu::eora_di()
{
	uint8_t t;
	DIRBYTE(t);
	A ^= t;
	CLR_NZV;
	SET_NZ8(A);
}

/* $99 ADCA direct ***** */
void Cpu::adca_di()
{
	uint16_t t, r;
	DIRBYTE(t);
	r = uint16_t(A + t + (CC & 0x01));
	CLR_HNZVC;
	SET_FLAGS8(A, t, r);
	SET_H(A, t, r);
	A = uint8_t(r);
}

/* $9a ORA direct -**0- */
void Cpu::ora_di()
{
	uint8_t t;
	DIRBYTE(t);
	A |= t;
	CLR_NZV;
	SET_NZ8(A);
}

/* $9b ADDA direct ***** */
void Cpu::adda_di()
{
	uint16_t t, r;
	DIRBYTE(t);
	r = uint16_t(A + t);
	CLR_HNZVC;
	SET_FLAGS8(A, t, r);
	SET_H(A, t, r);
	A = uint8_t(r);
}

/* $9c CPX direct -**** (6803) */
void Cpu::cpx_di()
{
	uint32_t r, d, b;
	DIRWORD(b);
	d = X;
	r = d - b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
}

/* $9d JSR direct ----- */
void Cpu::jsr_di()
{
	DIRECT;
	pushword(PC);
	PC = EA;
}

/* $9e LDS direct -**0- */
void Cpu::lds_di()
{
	DIRWORD(S);
	CLR_NZV;
	SET_NZ16(S);
}

/* $9f STS direct -**0- */
void Cpu::sts_di()
{
	CLR_NZV;
	SET_NZ16(S);
	DIRECT;
	wm16(EAD, S);
}

/* $a0 SUBA indexed ?**** */
void Cpu::suba_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(A - t);
	CLR_NZVC;
	SET_FLAGS8(A, t, r);
	A = uint8_t(r);
}

/* $a1 CMPA indexed ?**** */
void Cpu::cmpa_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(A - t);
	CLR_NZVC;
	SET_FLAGS8(A, t, r);
}

/* $a2 SBCA indexed ?**** */
void Cpu::sbca_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(A - t - (CC & 0x01));
	CLR_NZVC;
	SET_FLAGS8(A, t, r);
	A = uint8_t(r);
}

/* $a3 SUBD indexed -**** */
void Cpu::subd_ix()
{
	uint32_t r, d, b;
	IDXWORD(b);
	d = getD();
	r = d - b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
	setD(uint16_t(r));
}

/* $a4 ANDA indexed -**0- */
void Cpu::anda_ix()
{
	uint8_t t;
	IDXBYTE(t); A &= t;
	CLR_NZV;
	SET_NZ8(A);
}

/* $a5 BITA indexed -**0- */
void Cpu::bita_ix()
{
	uint8_t t, r;
	IDXBYTE(t); r = A & t;
	CLR_NZV;
	SET_NZ8(r);
}

/* $a6 LDA indexed -**0- */
void Cpu::lda_ix()
{
	IDXBYTE(A);
	CLR_NZV;
	SET_NZ8(A);
}

/* $a7 STA indexed -**0- */
void Cpu::sta_ix()
{
	CLR_NZV;
	SET_NZ8(A);
	INDEXED;
	WM(EAD, A);
}

/* $a8 EORA indexed -**0- */
void Cpu::eora_ix()
{
	uint8_t t;
	IDXBYTE(t);
	A ^= t;
	CLR_NZV;
	SET_NZ8(A);
}

/* $a9 ADCA indexed ***** */
void Cpu::adca_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(A + t + (CC & 0x01));
	CLR_HNZVC;
	SET_FLAGS8(A, t, r);
	SET_H(A, t, r);
	A = uint8_t(r);
}

/* $aa ORA indexed -**0- */
void Cpu::ora_ix()
{
	uint8_t t;
	IDXBYTE(t);
	A |= t;
	CLR_NZV;
	SET_NZ8(A);
}

/* $ab ADDA indexed ***** */
void Cpu::adda_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(A + t);
	CLR_HNZVC;
	SET_FLAGS8(A, t, r);
	SET_H(A, t, r);
	A = uint8_t(r);
}

/* $ac CPX indexed -**** (6803)*/
void Cpu::cpx_ix()
{
	uint32_t r, d, b;
	IDXWORD(b);
	d = X;
	r = d - b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
}

/* $ad JSR indexed ----- */
void Cpu::jsr_ix()
{
	INDEXED;
	pushword(PC);
	PC = EA;
}

/* $ae LDS indexed -**0- */
void Cpu::lds_ix()
{
	IDXWORD(S);
	CLR_NZV;
	SET_NZ16(S);
}

/* $af STS indexed -**0- */
void Cpu::sts_ix()
{
	CLR_NZV;
	SET_NZ16(S);
	INDEXED;
	wm16(EAD, S);
}

/* $b0 SUBA extended ?**** */
void Cpu::suba_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(A - t);
	CLR_NZVC;
	SET_FLAGS8(A, t, r);
	A = uint8_t(r);
}

/* $b1 CMPA extended ?**** */
void Cpu::cmpa_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(A - t);
	CLR_NZVC;
	SET_FLAGS8(A, t, r);
}

/* $b2 SBCA extended ?**** */
void Cpu::sbca_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(A - t - (CC & 0x01));
	CLR_NZVC;
	SET_FLAGS8(A, t, r);
	A = uint8_t(r);
}

/* $b3 SUBD extended -**** */
void Cpu::subd_ex()
{
	uint32_t r, d, b;
	EXTWORD(b);
	d = getD();
	r = d - b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
	setD(uint16_t(r));
}

/* $b4 ANDA extended -**0- */
void Cpu::anda_ex()
{
	uint8_t t;
	EXTBYTE(t);
	A &= t;
	CLR_NZV;
	SET_NZ8(A);
}

/* $b5 BITA extended -**0- */
void Cpu::bita_ex()
{
	uint8_t t, r;
	EXTBYTE(t);
	r = A & t;
	CLR_NZV;
	SET_NZ8(r);
}

/* $b6 LDA extended -**0- */
void Cpu::lda_ex()
{
	EXTBYTE(A);
	CLR_NZV;
	SET_NZ8(A);
}

/* $b7 STA extended -**0- */
void Cpu::sta_ex()
{
	CLR_NZV;
	SET_NZ8(A);
	EXTENDED;
	WM(EAD, A);
}

/* $b8 EORA extended -**0- */
void Cpu::eora_ex()
{
	uint8_t t;
	EXTBYTE(t);
	A ^= t;
	CLR_NZV;
	SET_NZ8(A);
}

/* $b9 ADCA extended ***** */
void Cpu::adca_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(A + t + (CC & 0x01));
	CLR_HNZVC;
	SET_FLAGS8(A, t, r);
	SET_H(A, t, r);
	A = uint8_t(r);
}

/* $ba ORA extended -**0- */
void Cpu::ora_ex()
{
	uint8_t t;
	EXTBYTE(t);
	A |= t;
	CLR_NZV;
	SET_NZ8(A);
}

/* $bb ADDA extended ***** */
void Cpu::adda_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(A + t);
	CLR_HNZVC;
	SET_FLAGS8(A, t, r);
	SET_H(A, t, r);
	A = uint8_t(r);
}

/* $bc CPX extended -**** (6803) */
void Cpu::cpx_ex()
{
	uint32_t r, d, b;
	EXTWORD(b);
	d = X;
	r = d - b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
}

/* $bd JSR extended ----- */
void Cpu::jsr_ex()
{
	EXTENDED;
	pushword(PC);
	PC = EA;
}

/* $be LDS extended -**0- */
void Cpu::lds_ex()
{
	EXTWORD(S);
	CLR_NZV;
	SET_NZ16(S);
}

/* $bf STS extended -**0- */
void Cpu::sts_ex()
{
	CLR_NZV;
	SET_NZ16(S);
	EXTENDED;
	wm16(EAD, S);
}

/* $c0 SUBB immediate ?**** */
void Cpu::subb_im()
{
	uint16_t t, r;
	IMMBYTE(t);
	r = uint16_t(B - t);
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
	B = uint8_t(r);
}

/* $c1 CMPB immediate ?**** */
void Cpu::cmpb_im()
{
	uint16_t t, r;
	IMMBYTE(t);
	r = uint16_t(B - t);
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
}

/* $c2 SBCB immediate ?**** */
void Cpu::sbcb_im()
{
	uint16_t t, r;
	IMMBYTE(t);
	r = uint16_t(B - t - (CC & 0x01));
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
	B = uint8_t(r);
}

/* $c3 ADDD immediate -**** */
void Cpu::addd_im()
{
	uint32_t r, d, b;
	b = immword();
	d = getD();
	r = d + b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
	setD(uint16_t(r));
}

/* $c4 ANDB immediate -**0- */
void Cpu::andb_im()
{
	uint8_t t;
	IMMBYTE(t);
	B &= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $c5 BITB immediate -**0- */
void Cpu::bitb_im()
{
	uint8_t t, r;
	IMMBYTE(t);
	r = B & t;
	CLR_NZV;
	SET_NZ8(r);
}

/* $c6 LDB immediate -**0- */
void Cpu::ldb_im()
{
	IMMBYTE(B);
	CLR_NZV;
	SET_NZ8(B);
}

/* $c8 EORB immediate -**0- */
void Cpu::eorb_im()
{
	uint8_t t;
	IMMBYTE(t);
	B ^= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $c9 ADCB immediate ***** */
void Cpu::adcb_im()
{
	uint16_t t, r;
	IMMBYTE(t);
	r = uint16_t(B + t + (CC & 0x01));
	CLR_HNZVC;
	SET_FLAGS8(B, t, r);
	SET_H(B, t, r);
	B = uint8_t(r);
}

/* $ca ORB immediate -**0- */
void Cpu::orb_im()
{
	uint8_t t;
	IMMBYTE(t);
	B |= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $cb ADDB immediate ***** */
void Cpu::addb_im()
{
	uint16_t t, r;
	IMMBYTE(t);
	r = uint16_t(B + t);
	CLR_HNZVC;
	SET_FLAGS8(B, t, r);
	SET_H(B, t, r);
	B = uint8_t(r);
}

/* $CC LDD immediate -**0- */
void Cpu::ldd_im()
{
	setD(immword());
	CLR_NZV;
	SET_NZ16(getD());
}

/* $ce LDX immediate -**0- */
void Cpu::ldx_im()
{
	X = immword();
	CLR_NZV;
	SET_NZ16(X);
}

/* $d0 SUBB direct ?**** */
void Cpu::subb_di()
{
	uint16_t t, r;
	DIRBYTE(t);
	r = uint16_t(B - t);
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
	B = uint8_t(r);
}

/* $d1 CMPB direct ?**** */
void Cpu::cmpb_di()
{
	uint16_t t, r;
	DIRBYTE(t);
	r = uint16_t(B - t);
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
}

/* $d2 SBCB direct ?**** */
void Cpu::sbcb_di()
{
	uint16_t t, r;
	DIRBYTE(t);
	r = uint16_t(B - t - (CC & 0x01));
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
	B = uint8_t(r);
}

/* $d3 ADDD direct -**** */
void Cpu::addd_di()
{
	uint32_t r, d, b;
	DIRWORD(b);
	d = getD();
	r = d + b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
	setD(uint16_t(r));
}

/* $d4 ANDB direct -**0- */
void Cpu::andb_di()
{
	uint8_t t;
	DIRBYTE(t);
	B &= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $d5 BITB direct -**0- */
void Cpu::bitb_di()
{
	uint8_t t, r;
	DIRBYTE(t);
	r = B & t;
	CLR_NZV;
	SET_NZ8(r);
}

/* $d6 LDB direct -**0- */
void Cpu::ldb_di()
{
	DIRBYTE(B);
	CLR_NZV;
	SET_NZ8(B);
}

/* $d7 STB direct -**0- */
void Cpu::stb_di()
{
	CLR_NZV;
	SET_NZ8(B);
	DIRECT;
	WM(EAD, B);
}

/* $d8 EORB direct -**0- */
void Cpu::eorb_di()
{
	uint8_t t;
	DIRBYTE(t);
	B ^= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $d9 ADCB direct ***** */
void Cpu::adcb_di()
{
	uint16_t t, r;
	DIRBYTE(t);
	r = uint16_t(B + t + (CC & 0x01));
	CLR_HNZVC;
	SET_FLAGS8(B, t, r);
	SET_H(B, t, r);
	B = uint8_t(r);
}

/* $da ORB direct -**0- */
void Cpu::orb_di()
{
	uint8_t t;
	DIRBYTE(t);
	B |= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $db ADDB direct ***** */
void Cpu::addb_di()
{
	uint16_t t, r;
	DIRBYTE(t);
	r = uint16_t(B + t);
	CLR_HNZVC;
	SET_FLAGS8(B, t, r);
	SET_H(B, t, r);
	B = uint8_t(r);
}

/* $dc LDD direct -**0- */
void Cpu::ldd_di()
{
	uint16_t w;
	DIRWORD(w);
	setD(w);
	CLR_NZV;
	SET_NZ16(getD());
}

/* $dd STD direct -**0- */
void Cpu::std_di()
{
	DIRECT;
	CLR_NZV;
	SET_NZ16(getD());
	wm16(EAD, getD());
}

/* $de LDX direct -**0- */
void Cpu::ldx_di()
{
	DIRWORD(X);
	CLR_NZV;
	SET_NZ16(X);
}

/* $dF STX direct -**0- */
void Cpu::stx_di()
{
	CLR_NZV;
	SET_NZ16(X);
	DIRECT;
	wm16(EAD, X);
}

/* $e0 SUBB indexed ?**** */
void Cpu::subb_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(B - t);
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
	B = uint8_t(r);
}

/* $e1 CMPB indexed ?**** */
void Cpu::cmpb_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(B - t);
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
}

/* $e2 SBCB indexed ?**** */
void Cpu::sbcb_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(B - t - (CC & 0x01));
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
	B = uint8_t(r);
}

/* $e3 ADDD indexed -**** */
void Cpu::addd_ix()
{
	uint32_t r, d, b;
	IDXWORD(b);
	d = getD();
	r = d + b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
	setD(uint16_t(r));
}

/* $e4 ANDB indexed -**0- */
void Cpu::andb_ix()
{
	uint8_t t;
	IDXBYTE(t);
	B &= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $e5 BITB indexed -**0- */
void Cpu::bitb_ix()
{
	uint8_t t, r;
	IDXBYTE(t);
	r = B & t;
	CLR_NZV;
	SET_NZ8(r);
}

/* $e6 LDB indexed -**0- */
void Cpu::ldb_ix()
{
	IDXBYTE(B);
	CLR_NZV;
	SET_NZ8(B);
}

/* $e7 STB indexed -**0- */
void Cpu::stb_ix()
{
	CLR_NZV;
	SET_NZ8(B);
	INDEXED;
	WM(EAD, B);
}

/* $e8 EORB indexed -**0- */
void Cpu::eorb_ix()
{
	uint8_t t;
	IDXBYTE(t);
	B ^= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $e9 ADCB indexed ***** */
void Cpu::adcb_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(B + t + (CC & 0x01));
	CLR_HNZVC;
	SET_FLAGS8(B, t, r);
	SET_H(B, t, r);
	B = uint8_t(r);
}

/* $ea ORB indexed -**0- */
void Cpu::orb_ix()
{
	uint8_t t;
	IDXBYTE(t);
	B |= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $eb ADDB indexed ***** */
void Cpu::addb_ix()
{
	uint16_t t, r;
	IDXBYTE(t);
	r = uint16_t(B + t);
	CLR_HNZVC;
	SET_FLAGS8(B, t, r);
	SET_H(B, t, r);
	B = uint8_t(r);
}

/* $ec LDD indexed -**0- */
void Cpu::ldd_ix()
{
	uint16_t w;
	IDXWORD(w);
	setD(w);
	CLR_NZV;
	SET_NZ16(getD());
}

/* $ed STD indexed -**0- */
void Cpu::std_ix()
{
	INDEXED;
	CLR_NZV;
	SET_NZ16(getD());
	wm16(EAD, getD());
}

/* $ee LDX indexed -**0- */
void Cpu::ldx_ix()
{
	IDXWORD(X);
	CLR_NZV;
	SET_NZ16(X);
}

/* $ef STX indexed -**0- */
void Cpu::stx_ix()
{
	CLR_NZV;
	SET_NZ16(X);
	INDEXED;
	wm16(EAD, X);
}

/* $f0 SUBB extended ?**** */
void Cpu::subb_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(B - t);
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
	B = uint8_t(r);
}

/* $f1 CMPB extended ?**** */
void Cpu::cmpb_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(B - t);
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
}

/* $f2 SBCB extended ?**** */
void Cpu::sbcb_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(B - t - (CC & 0x01));
	CLR_NZVC;
	SET_FLAGS8(B, t, r);
	B = uint8_t(r);
}

/* $f3 ADDD extended -**** */
void Cpu::addd_ex()
{
	uint32_t r, d, b;
	EXTWORD(b);
	d = getD();
	r = d + b;
	CLR_NZVC;
	SET_FLAGS16(d, b, r);
	setD(uint16_t(r));
}

/* $f4 ANDB extended -**0- */
void Cpu::andb_ex()
{
	uint8_t t;
	EXTBYTE(t);
	B &= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $f5 BITB extended -**0- */
void Cpu::bitb_ex()
{
	uint8_t t, r;
	EXTBYTE(t);
	r = B & t;
	CLR_NZV;
	SET_NZ8(r);
}

/* $f6 LDB extended -**0- */
void Cpu::ldb_ex()
{
	EXTBYTE(B);
	CLR_NZV;
	SET_NZ8(B);
}

/* $f7 STB extended -**0- */
void Cpu::stb_ex()
{
	CLR_NZV;
	SET_NZ8(B);
	EXTENDED;
	WM(EAD, B);
}

/* $f8 EORB extended -**0- */
void Cpu::eorb_ex()
{
	uint8_t t;
	EXTBYTE(t);
	B ^= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $f9 ADCB extended ***** */
void Cpu::adcb_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(B + t + (CC & 0x01));
	CLR_HNZVC;
	SET_FLAGS8(B, t, r);
	SET_H(B, t, r);
	B = uint8_t(r);
}

/* $fa ORB extended -**0- */
void Cpu::orb_ex()
{
	uint8_t t;
	EXTBYTE(t);
	B |= t;
	CLR_NZV;
	SET_NZ8(B);
}

/* $fb ADDB extended ***** */
void Cpu::addb_ex()
{
	uint16_t t, r;
	EXTBYTE(t);
	r = uint16_t(B + t);
	CLR_HNZVC;
	SET_FLAGS8(B, t, r);
	SET_H(B, t, r);
	B = uint8_t(r);
}

/* $fc LDD extended -**0- */
void Cpu::ldd_ex()
{
	uint16_t w;
	EXTWORD(w);
	setD(w);
	CLR_NZV;
	SET_NZ16(getD());
}

/* $fd STD extended -**0- */
void Cpu::std_ex()
{
	EXTENDED;
	CLR_NZV;
	SET_NZ16(getD());
	wm16(EAD, getD());
}

/* $fe LDX extended -**0- */
void Cpu::ldx_ex()
{
	EXTWORD(X);
	CLR_NZV;
	SET_NZ16(X);
}

/* $ff STX extended -**0- */
void Cpu::stx_ex()
{
	CLR_NZV;
	SET_NZ16(X);
	EXTENDED;
	wm16(EAD, X);
}

} // namespace ry30::hd6303y
