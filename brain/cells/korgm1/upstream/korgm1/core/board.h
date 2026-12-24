// Korg M1 main board (KLM-1266) as the OS sees it: the V50, 64 KB battery RAM, the 128 KB OS at
// 0xE0000, and the I/O map of the service manual (p. 19):
//   0x0100-0x02FF VDF I, 0x0300-0x04FF VDF II, 0x0500 MDE, 0x0800 SCAN, 0x0900 ADC,
//   0x0A00 PIO (CXD1095: panel switches, LEDs, the LCD), 0x1000 TG.
// The custom chips are logged and modelled in their own files as they are decoded.
#ifndef LEMUS_KORGM1_BOARD_H
#define LEMUS_KORGM1_BOARD_H

#pragma once

#include "mde.h"
#include "tg.h"
#include "vdf.h"
#include "v50.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace korgm1 {

constexpr uint32_t kCpuClock = 8'000'000;   // 32 MHz crystal / 2 into the V50, which halves it

// The LCD controller (40 x 2), as far as the OS uses it.
struct Hd44780
{
	uint8_t ddram[128]{};
	uint8_t cgram[64]{};
	int addr = 0;
	bool cgMode = false, incr = true, displayOn = false;
	void write(bool rs, uint8_t v);
	uint8_t read(bool rs);
	std::string text(int line) const;   // printable: custom characters as '#'
	void serialize(StateIo &io) { io.all(ddram, cgram, addr, cgMode, incr, displayOn); }
};

class Board : private nec_bus
{
public:
	explicit Board(std::vector<uint8_t> os);   // 128 KB, the two EPROMs interleaved

	void powerOn();
	// run the CPU for `cycles` clocks
	void run(int cycles);

	V50 &cpu() { return m_cpu; }
	ToneGenerator &tg_chip() { return m_tg; }
	// pcm (2 M words) and the 64 KB TG II / VDF table ROM (IC30 = IC26 = IC20)
	void setSoundRoms(std::vector<int16_t> pcm, std::vector<uint8_t> tables);
	// one 31.25 kHz output sample: the CPU for 256 clocks, then the voices (before the VDFs)
	void sample(std::array<int32_t, ToneGenerator::kVoices> &voices);
	// one 31.25 kHz output sample through the whole chain: TG, VDF I, VDF II, pan, MDE; out[0..1]
	// is the stereo pair (outputs 1/2), out[2..3] outputs 3/4
	void sampleOut(float out[4]);
	// Asleep, the sound chips stop (outputs exact zeros; the TG's addresses still move) while the
	// V50 runs on; the first voice with any amplitude wakes them, before that sample.
	// The DAC board's MUTE (port 0x80E bit 0, 1 = muted): a JFET in series with each output after its
	// filters (KLM-1261 F1-F4, gate from Q1 through 470 k: it switches in about 30 us). The OS
	// mutes from power-on until the first program's effects are loaded, and for the ~65 ms of each
	// effect-program upload.
	bool muted() const { return m_mute; }
	// For the measuring tools: outputs 1/2 take buses A/B through the router's x4, the effects
	// left out (what the M1 plays with both effects switched off).
	void setDry(bool on) { m_dry = on; }
	void setAsleep(bool on) { m_asleep = on; }
	// The sound a session was saved with: 1 is 0.1.0 and 0.1.1's (the VDF's old filter, bus A level
	// with bus B), 2 the one since. Not in the board's state: the session says it.
	void setModel(int model) { m_model = model; }
	int model() const { return m_model; }
	bool asleep() const { return m_asleep; }
	bool voicesSilent() const;
	float effectPeak() const { return m_mde.peak(); }
	// The panel's lamps as the OS multiplexes them on PIO port C: the low nibble picks a row (E, 5
	// or 3), the high nibble lights its four lamps; the last pattern per row.
	uint8_t lampRow(int row) const { return m_lampRows[size_t(row & 15)]; }
	// a row's lamps lit at any moment since the last call: START/STOP flashes for 31 ms a beat, less
	// than the view's 33 ms between looks
	uint8_t takeLampsLit(int row) { return uint8_t(std::exchange(m_lampsLit[size_t(row & 15)], uint8_t(0)) | lampRow(row)); }
	// the whole board as it is now (core/stateio.h); load returns false on a blob of another shape
	std::vector<uint8_t> saveState();
	bool loadState(const std::vector<uint8_t> &state);
	// one MIDI byte arriving at the serial input (the caller paces bytes at 320 us)
	void midiIn(uint8_t b) { m_cpu.scu.receive_byte(b); }
	// MIDI OUT: the bytes the serial port has sent since the last call, valid until the next one
	// (two buffers swapped, so neither gives its memory back)
	const std::vector<uint8_t> &takeMidiOut()
	{
		m_midiOutTaken.clear();
		m_midiOutTaken.swap(m_midiOut);
		return m_midiOutTaken;
	}
	const Hd44780 &lcd() const { return m_lcd; }
	std::vector<uint8_t> &ram() { return m_ram; }

	// I/O log for decoding: called for every access to the custom chips' ranges
	std::function<void(bool write, uint16_t port, uint16_t value, bool word)> on_io;

	// panel switch matrix as the PIO reads it: 8 rows of 6 bits, active low (port B)
	std::array<uint8_t, 8> switches{ { 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f } };
	// ADC inputs (joystick, aftertouch, value slider, battery ...), 0-255
	std::array<uint8_t, 8> adc{ { 0x80, 0x80, 0, 0, 0, 0, 0xc0, 0 } };

	// raw chip register images, for decoding
	std::array<uint16_t, 0x200> tg{};
	std::array<uint16_t, 0x400> vdf{};
	std::array<uint8_t, 8> mde_port{};
	std::array<std::array<uint8_t, 6>, 128> mde_prog{};

private:
	u8 read_byte(offs_t a) override;
	void write_byte(offs_t a, u8 v) override;
	u16 read_word(offs_t a) override;
	void write_word(offs_t a, u16 v) override;
	u8 io_read_byte(offs_t a) override;
	void io_write_byte(offs_t a, u8 v) override;
	u16 io_read_word(offs_t a) override;
	void io_write_word(offs_t a, u16 v) override;
	u8 irq_ack() override { return 0xff; }

	uint8_t pio_read(int offset);
	void pio_write(int offset, uint8_t v);
	void lcd_port_e(uint8_t v);

	std::vector<uint8_t> m_ram, m_os;
	V50 m_cpu;
	ToneGenerator m_tg;
	Vdf m_vdf1, m_vdf2;
	Mde m_mde;
	int m_model = 2;
	float m_busA = 0;   // bus A's last sample: the MDE takes it a frame late (board.cpp, finish)
	bool m_asleep = false;
	bool m_mute = true;
	bool m_dry = false;
	void finish(const std::array<int32_t, ToneGenerator::kVoices> &v, float out[4]);
	std::vector<uint8_t> m_tables;
	Hd44780 m_lcd;
	uint8_t m_pio_latch[5]{}, m_pio_dir[5]{ 0xff, 0xff, 0xff, 0xff, 0xff };
	uint8_t m_lcd_e = 0, m_lcd_rd = 0;
	std::array<uint8_t, 16> m_lampRows{};
	std::array<uint8_t, 16> m_lampsLit{};   // for the panel only (takeLampsLit): not in the state
	std::vector<uint8_t> m_midiOut, m_midiOutTaken;
	uint8_t m_adc_sel = 0;
};

} // namespace korgm1

#endif
