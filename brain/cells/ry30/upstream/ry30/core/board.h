// The RY30's main board (XI709), its digital side: the HD6303Y with the 1 Mbit program EPROM
// (XJ850A0) banked into 8000-BFFF, the 32 KB battery-backed SRAM, the HD44780 LCD (24 x 2), the key
// matrix with the pads' switches, the ADC0808 for the pads' piezo peak and the two sliders, the two
// LEDs, MIDI, and the tone generator (core/tg.h). No JUCE.
//
// From the firmware (docs/research.md, docs/firmware.md):
//   0000-7FFF  SRAM (the CPU's registers and internal RAM over 0000-013F), but
//   0200       key matrix rows (write, active low: bits 0-1 the pads, 2-5 the keys); columns read on
//              port 6 bits 0-6, active low. Port 5 bit 0 low: a fifth key row; bit 1 low: the
//              PARAMETER selector (bits 0-4)
//   0240-0247  the ADC0808: a write to 0240 + n starts channel n, a read of 0240 is the result
//              (0, 1: the sliders; 2: the pads' peak hold; 3: the test mode's)
//   0280/0281  the LCD: command/status, data
//   02C0-02FF  the tone generator
//   8000-BFFF  ROM, 16 KB bank: port 2 bits 2, 5, 7 drive ROM A14, A15, A16
//   C000-FFFF  ROM 1C000-1FFFF
// E clock 3.0 MHz: MIDI from timer 2 (TCONR 2, 31,250 baud), the sequencer from output compare 2
// with the tempo table's 2,500,000 / BPM (72 counts a beat, 24 a MIDI clock).
#pragma once

#include "hd6303y.h"
#include "tg.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ry30 {

// The CPU's E clock. The firmware's tempo is exact at 3.0 MHz (a 12 MHz part; MIDI at 31250 baud),
// but the measured unit runs 0.7096 % fast: both demo songs from the firmware play at 1/0.992954 of
// the nominal speed on the recording while the tone generator's pitch matches within a few cents,
// so the CPU has its own oscillator, a ceramic resonator's tolerance off (docs/improvements.md).
constexpr double kEClockNominal = 3.0e6;
constexpr double kEClock = kEClockNominal / 0.992954;
// E cycles a 48 kHz frame, 16.16 fixed point.
constexpr int32_t kFrameCyclesQ16 = int32_t(kEClock / 48000.0 * 65536.0 + 0.5);
constexpr size_t kProgramSize = 0x20000;
constexpr size_t kWaveSize = 0x200000;
constexpr size_t kRamSize = 0x8000;
constexpr int kLcdColumns = 24;

// The LCD's controller (24 x 2), as far as the firmware uses it.
struct Hd44780 {
	uint8_t ddram[128]{};
	uint8_t cgram[64]{};
	int addr = 0;
	bool cgMode = false, incr = true, displayOn = false, cursorOn = false, blinkOn = false;
	void write(bool rs, uint8_t v);
	uint8_t read(bool rs);
	void step();
	void reset();
	void line(int n, uint8_t out[kLcdColumns]) const;
	std::string text(int n) const; // printable, for logs: custom characters as '#'
	int cursor() const;            // 0-23 line 1, 24-47 line 2, -1 off
};

// The panel keys by their place in the matrix: key = row * 8 + column, rows 2-5 written to 0200,
// row 6 on port 5 bit 0. Found by pressing each switch on the firmware (tools/seq); 6:5, 6:6 and the
// eighth column are unused.
enum Key : int {
	kNum6 = 2 * 8, kNum5, kNum4, kVoiceEdit, kPadBank, kTempo, kStop,
	kNum9 = 3 * 8, kNum8, kNum7, kUtility, kSong, kPattern, kSense,
	kMinus = 4 * 8, kNum0, kPage, kEnter, kExit, kMacro, kStart,
	kNum3 = 5 * 8, kNum2, kNum1, kPagePlus, kPageMinus, kMacroRec, kClear,
	kRec = 6 * 8, kInc, kRight, kLeft, kDec,
	kKeyRows = 8,
	kKeyCount = 64,
};

// The pads by the firmware's numbering (Board::setPad): rows 0 and 1 of the matrix, column = pad % 6.
// The panel letters them A-L: the top row A TOM1 .. F PERC1 is pads 5 .. 0, the bottom row G BD ..
// L PERC2 is pads 11 .. 6.
enum Pad : int { kPadF, kPadE, kPadD, kPadC, kPadB, kPadA, kPadL, kPadK, kPadJ, kPadI, kPadH, kPadG, kPadCount };

// The firmware's running flag: RAM 0942, 1 while the sequencer plays or records (START, FA) and 0
// once stopped (STOP/CONTINUE, FC); found by comparing the RAM stopped, running and stopped again.
constexpr uint16_t kRunningAddr = 0x0942;

// The five positions of the PARAMETER selector, top to bottom (PITCH, DECAY, PAN, FILTER, BALANCE).
constexpr int kSelectorPositions = 5;

class Board : private hd6303y::Bus {
public:
	// rom: the program EPROM (128 KB); wave: XJ293A0 then XJ294B0 (2 MB). Empty rom: no firmware.
	Board(std::vector<uint8_t> rom, std::vector<uint8_t> wave);
	Board(const Board &) = delete;
	Board &operator=(const Board &) = delete;

	bool hasProgram() const { return m_hasProgram; }
	static std::string firmwareVersion(const std::vector<uint8_t> &rom); // "1.10" or empty

	// The POWER switch on: the CPU from reset, the SRAM as the battery kept it.
	void powerOn();
	// One 48 kHz frame: the CPU's E cycles (62.94), then the tone generator's frame.
	void runFrame(float out[Tg::kOutputs]);
	void runFrames(int frames); // tools: the same, output dropped

	std::array<uint8_t, kRamSize> &ram() { return m_ram; }
	const std::array<uint8_t, kRamSize> &ram() const { return m_ram; }
	const Hd44780 &lcd() const { return m_lcd; }
	hd6303y::Cpu &cpu() { return m_cpu; }
	Tg &tg() { return m_tg; }
	const Tg &tg() const { return m_tg; }
	uint8_t program(uint32_t a) const { return a < m_rom.size() ? m_rom[a] : 0xff; }
	int bank() const;

	// The panel.
	void setMatrix(int row, int column, bool closed);
	bool matrix(int row, int column) const { return (m_matrix[row & 7] >> (column & 7)) & 1; }
	void setKey(int key, bool down) { setMatrix(key >> 3, key & 7, down); }
	bool key(int key) const { return matrix(key >> 3, key & 7); }
	// A pad (0-11, the firmware's order): its switch, and the piezo's peak (velocity 0-1) that the
	// peak-hold gives the ADC.
	void setPad(int pad, bool down, double velocity = 1.0);
	bool pad(int pad) const;
	// The PARAMETER selector (0-4, kSelectorPositions).
	void setSelector(int position);
	int selector() const { return m_selector; }
	// The sliders as the ADC reads them, 0 bottom .. 1 top: DATA, and the control wheel (0.5 its
	// centre detent).
	void setData(double position) { m_adc[kAdcData] = position; }
	void setWheel(double position) { m_adc[kAdcWheel] = position; }
	double data() const { return m_adc[kAdcData]; }
	double wheel() const { return m_adc[kAdcWheel]; }
	// The rear's FOOT SW jack: the switch closed (the firmware takes it as START or STOP/CONTINUE).
	void setFootswitch(bool closed) { m_footswitch = closed; }
	// The LEDs (port 5, lit while high): 0 the beat LED by STOP/CONTINUE (bit 6), 1 SENSE's (bit 5).
	bool led(int n) const;
	uint8_t port5() const { return m_p5; }

	// MIDI in: queued, each byte put on the serial line once the firmware has read the last (a DAW
	// sends a step's notes back to back). Out: as the SCI sends them. No allocation.
	void midiIn(uint8_t byte);
	bool midiInIdle() const { return m_midiCount == 0 && m_cpu.serialRxPending() == 0; }
	int takeMidiOut(uint8_t *dst, int max);
	std::vector<uint8_t> takeMidiOut(); // tools

	// Tools: every write to the I/O page since the last call.
	struct IoWrite {
		uint16_t addr;
		uint8_t data;
		uint64_t cycle;
	};
	bool logIo = false;
	std::vector<IoWrite> takeIoLog();
	uint64_t cycles() const { return m_cycles; }

	// The whole board as it stands (CPU, SRAM, LCD, tone generator, panel), and back.
	void saveState(std::vector<uint8_t> &into) const;
	bool loadState(const uint8_t *data, size_t size);
	static size_t stateSize();
	// The SRAM inside a saved state (saveState), or null.
	static const uint8_t *ramIn(const std::vector<uint8_t> &state);

	// ADC channels as the firmware reads them. 3 is the backup battery: at power on the firmware
	// shows "Change Battery" for a second unless it reads 84-B2.
	static constexpr int kAdcData = 0, kAdcWheel = 1, kAdcPeak = 2, kAdcBattery = 3;

private:
	uint8_t read(uint16_t addr) override;
	void write(uint16_t addr, uint8_t data) override;
	uint8_t peek(uint16_t addr) override;
	uint8_t portRead(int port) override;
	void portWrite(int port, uint8_t data, uint8_t ddr) override;
	void serialTx(uint8_t data) override;

	uint8_t ioRead(uint16_t addr);
	void ioWrite(uint16_t addr, uint8_t data);
	uint8_t columns() const;

	std::vector<uint8_t> m_rom;
	std::vector<uint8_t> m_wave;
	bool m_hasProgram = false;
	static constexpr int kMidiQueue = 8192;
	// MIDI IN's bytes not yet on the line: a host hands over a whole SysEx at once, and the cable
	// then takes 3,125 bytes a second. An all-data bulk dump sends the 32 KB memory as two ASCII
	// nibbles a byte, so up to about 64 KB: the queue holds two.
	static constexpr int kMidiInQueue = 1 << 17;
	std::vector<uint8_t> m_midiQ = std::vector<uint8_t>(kMidiInQueue);
	int m_midiHead = 0, m_midiCount = 0;
	uint8_t m_midiOut[kMidiQueue]{};
	int m_midiOutHead = 0, m_midiOutCount = 0;
	std::vector<IoWrite> m_ioLog;

	// The board's state (saveState): plain data.
	hd6303y::Cpu m_cpu;
	Tg m_tg;
	std::array<uint8_t, kRamSize> m_ram{};
	Hd44780 m_lcd;
	uint8_t m_p2 = 0xff, m_p5 = 0xff;
	uint8_t m_rowLatch = 0xff;
	std::array<uint8_t, 8> m_matrix{};
	int m_selector = 0;
	bool m_footswitch = false;
	double m_adc[8] = {0.5, 0.5, 0, 3.0 / 5.0, 0, 0, 0, 0}; // a good 3 V cell on the 5 V reference (inference)
	uint8_t m_adcChannel = 0;
	int32_t m_cycleOwed = 0; // E cycles owed to the CPU, 16.16 fixed point
	uint64_t m_cycles = 0;
};

} // namespace ry30
