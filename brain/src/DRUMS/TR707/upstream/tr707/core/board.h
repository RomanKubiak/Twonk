// The TR-707's digital side (CPU board and the voicing board's digital half): the HD6303X with its
// program ROM, the two battery-backed 6116s, the M-64C cartridge slot, the HD61602 LCD, the LED and
// key matrices, the tempo oscillator and the ACCENT slider's timing ADC, DIN sync, tape sync, the
// START/STOP jack, RIM TRIG OUT, MIDI; and the MB63H114 multiple address counter (IC30) with the
// sample ROMs, the trigger, accent and voice-select latches and the cymbals' counters. No JUCE.
//
// Memory map (MAME roland_tr707.cpp, from the service notes; docs/firmware.md):
//   0000-07FF  nothing (the HD6303X's own registers and RAM at 0000-00FF), reads 0
//   0800       key matrix read (rows selected by P60-P63)
//   1000-1FFF  LCD: a write is a data byte, a read strobes the byte counter back
//   2000-2FFF  RAM (IC14, IC15: 2 x 2 KB, battery backed)
//   3000-3FFF  cartridge (two 4 KB banks, the bank from the trigger latch's A10)
//   4000       LED columns (40H174 IC301), D0-D5
//   5000       ACCENT CV latch (IC31), D0-D5 into the RA5 ladder
//   6000-6FFF  trigger latches (IC27/IC28): the address lines A0-A9 are the 10 triggers (low =
//              trigger), A10/A11 the cartridge's bank and LED; a read latches too (data bus 0)
//   7000       voice select latch (IC32): bass/snare variation, rim/cow, hcp/tamb, hat closed
//   8000-BFFF  program ROM (27128), mirrored at C000-FFFF
// Ports: P20 TIN (the selected tempo clock), P21 DIN SYNC clock out, P22 the ACCENT ADC's flip-flop
// clock, P23/P24 MIDI, P25 TAPE SYNC OUT, P26 DIN SYNC continue out, P27 DIN SYNC start out;
// P50 ground, P51 IRQ2 (the ACCENT ADC), P52/P53 pulled up, P54 cartridge sense (low = in),
// P55/P56 DIN SYNC continue/start in, P57 START/STOP jack; P60-P63 key/LED rows (low = on),
// P64-P66 tempo source (internal, DIN SYNC, TAPE SYNC), P67 RIM TRIG OUT (inverted).
#pragma once

#include "hd6303x.h"
#include "hd61602.h"

#include <array>
#include <cstdint>
#include <deque>
#include <vector>

namespace tr707 {

constexpr double kCpuCrystal = 4e6;   // X1: E = 1 MHz
constexpr double kECycleHz = kCpuCrystal / 4;
constexpr double kMacClock = 1.6e6;   // the MB63H114's ceramic resonator (CSA1.6MK)
constexpr double kSlotRate = kMacClock / 8; // one counter output per 5 us: 200 kHz
constexpr size_t kProgramSize = 0x4000;
constexpr size_t kVoiceRomSize = 0x10000;  // IC34 then IC35
constexpr size_t kCymbalRomSize = 0x8000;  // IC19 (crash), IC22 (ride)
constexpr size_t kRamSize = 0x1000;        // IC15 then IC14
constexpr size_t kCartSize = 0x2000;       // M-64C: two 4 KB banks

// The keys as the matrix wires them: key = row * 8 + bit (MAME's KEY0-KEY3).
enum Key : int {
	kPad1, kPad2, kPad3, kPad4, kPad5, kPad6, kPad7, kPad8,
	kPad9, kPad10, kPad11, kPad12, kPad13, kPad14, kPad15, kPad16,
	kStart, kStopCont, kEnter, kShift, kPatternClear, kScale, kLastStep, kInstSelect,
	kTempo, kTrack, kPattern, kShuffle, kGroupA, kGroupB, kGroupC, kGroupD,
	kKeyCount
};

// The LED matrix: row (P60-P63) * 6 + column (D0-D5 of IC301).
enum Led : int {
	kLed1, kLed2, kLed3, kLed4, kLedScale1, kLedScale2,
	kLed5, kLed6, kLed7, kLed8, kLedScale3, kLedScale4,
	kLed9, kLed10, kLed11, kLed12, kLedGroupA, kLedGroupB,
	kLed13, kLed14, kLed15, kLed16, kLedGroupC, kLedGroupD,
	kLedCount
};

// The 10 trigger lines (A0-A9 of the trigger latch, low = trigger).
enum Trigger : int {
	kTrigBass, kTrigSnare, kTrigLowTom, kTrigMidTom, kTrigHiTom, kTrigHiHat, kTrigRim, kTrigClap,
	kTrigCrash, kTrigRide, kTriggerCount
};

// One slot of the voicing board's digital half: what reaches the analog side every 5 us.
struct Slot {
	uint8_t dacVoice;     // the multiplexed voice whose sample is on the DAC this slot (0-7)
	uint8_t dacData;      // the 8-bit code on the DAC (IC36's output)
	uint8_t cymbal[2];    // the cymbal DACs' 6-bit codes (crash, ride)
	uint16_t triggers;    // the trigger latch, A0-A9 (low = trigger)
	uint8_t accent;       // the ACCENT CV latch, 6 bits
	uint8_t voiceSelect;  // the voice select latch
};

class Board : private hd6303x::Bus {
public:
	// program: the 27128 (16 KB) or empty (voice mode: the voicing board alone, played by MIDI
	// through triggerVoice); voices: IC34 then IC35; crash, ride: IC19, IC22.
	Board(std::vector<uint8_t> program, std::vector<uint8_t> voices, std::vector<uint8_t> crash, std::vector<uint8_t> ride);
	Board(const Board &) = delete;
	Board &operator=(const Board &) = delete;

	bool hasProgram() const { return m_hasProgram; }

	// The POWER switch on: the CPU from reset, RAM and cartridge as their batteries kept them.
	void powerOn();
	// One slot: the CPU's share of E cycles (to the slot's end), then the address counter's step.
	void runSlot(Slot &out);
	// The CPU alone for `slots` slots (tools: boots), the voicing board stepping too, its output dropped.
	void runSlots(int slots);

	// The MB63H114's clock against its nominal 1.6 MHz (a unit's resonator, 0.995-1.005 within
	// its tolerance): the drums' pitch and length.
	void setMacClockRatio(double ratio);
	// Twonk's: the clock of one address counter (the eight voices', then crash and ride) against the
	// rest, from its next step on: a step's own pitch. 1 is the unit's, to the bit.
	void setCounterRate(int counter, double rate) { m_counterRate[size_t(counter)] = rate; }

	std::array<uint8_t, kRamSize> &ram() { return m_ram; }
	const std::array<uint8_t, kRamSize> &ram() const { return m_ram; }
	const Hd61602 &lcd() const { return m_lcd; }
	bool ledLit(int led) const;
	// The cartridge LED: 0 off, 1 red, 2 green, 3 both.
	int cartLed() const { return m_cartLed; }
	hd6303x::Cpu &cpu() { return m_cpu; }
	uint8_t program(uint16_t a) const { return m_program.empty() ? 0xff : m_program[a & 0x3fff]; }
	// TM-1/2/3 as the service notes adjust them (tools/service/check.py solves them): TEMPO at
	// FAST reads 250 (TM-1 a little past the 249/250 edge at 0.3359, where the reading flickers),
	// ACCENT's MIN and MAX on the 1/2 and 15/16 edges of the test mode's reading.
	static constexpr double kTm1Default = 0.3375, kTm2Default = 0.6631, kTm3Default = 0.3486;
	uint64_t cycle() const { return m_cycle; }
	// Every address counter at its end (the eight voices' at 1FFF, the cymbals' stopped): the DACs
	// hold still until the next trigger.
	bool soundIdle() const
	{
		for (uint16_t c : m_counters)
			if (c < 0x1fff)
				return false;
		return m_cymCounter[0] >= 0x8000 && m_cymCounter[1] >= 0x8000;
	}

	// The panel.
	void setKey(int key, bool down);
	bool key(int key) const;
	// TEMPO (VR301, 1M C taper) and ACCENT (VR201, 50k B): 0 = left/bottom .. 1.
	void setTempo(double position);
	void setAccent(double position);
	double tempo() const { return m_tempoPos; }
	// The tempo the oscillator clocks the sequencer at (24 clocks per quarter note) for a TEMPO
	// position and TM-1, in BPM; and the position for a tempo. The LCD's TEMPO window shows the
	// firmware's own measurement of it, an integer 0-1 % above (38 at SLOW, 166 mid, 250 at FAST).
	static double tempoBpm(double position, double tm1 = kTm1Default);
	static double tempoPosition(double bpm, double tm1 = kTm1Default);
	double accent() const { return m_accentPos; }
	// The trimmers (service): TM-1 tempo, TM-2/TM-3 the ACCENT ADC; 0-1 of their travel.
	void setTrimmers(double tm1, double tm2, double tm3);

	// Rear jacks.
	void setStartStopJack(bool closed);          // START/STOP (DP-2): pressed
	void setDinSyncIn(bool connected, bool start, bool clock, bool cont);
	void setTapeSyncIn(bool level);
	bool tapeSyncOut() const { return (m_p2Out & 0x20) != 0; }
	bool rimTrigOut() const { return (m_p6Out & 0x80) == 0; }
	// What the SYNC socket carries out (when it isn't an input): start, clock, continue.
	bool dinStartOut() const { return m_dinOut[0]; }
	bool dinClockOut() const { return m_dinOut[1]; }
	bool dinContinueOut() const { return m_dinOut[2]; }

	// The M-64C: in the slot or not; its RAM (kept with the state, as its battery keeps it).
	void setCartridge(bool inserted) { m_cartIn = inserted; }
	bool cartridge() const { return m_cartIn; }
	std::array<uint8_t, kCartSize> &cart() { return m_cart; }

	// MIDI in, as bytes on the serial line at 31,250 baud; out, as the SCI sends them. A byte goes
	// on the line only once the firmware has read the last (RULES.md, the 909's lost notes).
	void midiIn(uint8_t byte) { m_midiIn.push_back(byte); }
	bool midiInIdle() const { return m_midiIn.empty() && m_cpu.serialRxPending() == 0; }
	std::vector<uint8_t> takeMidiOut();
	bool midiLoop = false;

	// Voice mode (no program ROM): the trigger, accent and select latches set directly.
	void setLatches(uint16_t triggers, uint8_t accent, uint8_t voiceSelect);

	// Tools: every write to 4000-7FFF (address, data, cycle) since the last call.
	struct IoWrite {
		uint16_t addr;
		uint8_t data;
		uint64_t cycle;
		uint16_t pc;
	};
	bool logIo = false;
	std::vector<IoWrite> takeIoLog();

	// The whole board as it stands, and back.
	void saveState(std::vector<uint8_t> &into) const;
	bool loadState(const uint8_t *data, size_t size);

private:
	// hd6303x::Bus
	uint8_t read(uint16_t addr) override;
	void write(uint16_t addr, uint8_t data) override;
	uint8_t peek(uint16_t addr) override;
	uint8_t portRead(int port) override;
	void portWrite(int port, uint8_t data, uint8_t ddr) override;
	void serialTx(uint8_t data) override;

	uint8_t keyScan() const;
	void trigger(uint16_t offset);
	void updateTin();
	void tempoTick();
	void tempoPeriodChanged(bool capReset);
	void accentAdcUpdate();
	void macStep(Slot &out);
	void runCpuTo(uint64_t target);
	void dinStartOutChanged(bool startHigh);

	std::vector<uint8_t> m_program, m_voices, m_crash, m_ride;
	bool m_hasProgram = false;
	std::deque<uint8_t> m_midiIn;
	std::vector<uint8_t> m_midiOut;
	std::vector<IoWrite> m_ioLog;

	// --- state (saveState) -----------------------------------------------------------------
	hd6303x::Cpu m_cpu;
	Hd61602 m_lcd;
	std::array<uint8_t, kRamSize> m_ram{};
	std::array<uint8_t, kCartSize> m_cart{};
	bool m_cartIn = false;
	uint8_t m_cartBank = 0;
	int m_cartLed = 0;
	uint64_t m_cycle = 0;        // E cycles since power-on
	double m_cycleFrac = 0;      // E cycles owed to the next slot (fraction)
	double m_cyclesPerSlot = kECycleHz / kSlotRate;

	std::array<uint8_t, 4> m_keyRows{}; // keys down, by row
	uint8_t m_ledCols = 0;              // IC301 D0-D5
	std::array<uint8_t, 4> m_ledLatch{}; // what each row last showed (the LEDs' persistence)
	uint8_t m_p2Out = 0xff, m_p6Out = 0xff;

	// latches
	uint16_t m_triggers = 0x3ff;
	uint8_t m_accentCode = 0, m_voiceSelect = 0;

	// MB63H114
	uint8_t m_macOut = 0;       // DCBA, 0-15
	uint8_t m_xck = 0, m_xst = 0xff;
	std::array<uint16_t, 8> m_counters{};
	uint8_t m_muxVoice = 0, m_muxSample = 0x80;
	// the cymbals' counters (TC4040 + TC4520: 15 bits and a stop bit) and DAC latches
	std::array<uint16_t, 2> m_cymCounter{0x8000, 0x8000};
	std::array<uint8_t, 2> m_cymLatch{};
	bool m_macC = false;
	std::array<double, 10> m_counterRate{1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, m_counterFrac{};

	// tempo oscillator (C10, R318, TM-1, VR301, IC3b, Q3) and its divide-by-two (IC4a)
	double m_tempoPos = 0.5, m_accentPos = 0.5;
	double m_tm1 = kTm1Default, m_tm2 = kTm2Default, m_tm3 = kTm3Default;
	double m_tempoPeriod = 0;      // E cycles
	double m_tempoNext = 0;        // E cycle of the next discharge-threshold crossing
	double m_tempoRestartAt = -1;  // the preset after a DIN start (C11/R5), -1 none
	bool m_tempoQ = false;         // IC4a Q (its /Q is the internal clock)
	uint8_t m_tempoSource = 0xff;  // P64-P66

	// ACCENT ADC (C15, R159, TM-2, TM-3, VR201, IC3e, IC4b)
	double m_accV = 5.0;           // C15 at m_accT
	double m_accT = 0;             // E cycle of m_accV
	double m_accTarget = 5.0;      // where C15 is heading (5 V charging, 0 V discharging)
	double m_accRc = 1e-3;         // its time constant now, seconds
	bool m_accQ = false;           // IC4b Q (low asserts IRQ2)
	double m_accClearAt = -1;      // the threshold crossing that clears IC4b (assert) / releases it
	bool m_accClearAssert = false;
	bool m_accClear = false;

	// sync and jacks
	bool m_dinConnected = false;
	std::array<bool, 3> m_dinIn{};  // start, clock, continue (as the socket's pins: high = active)
	std::array<bool, 3> m_dinOut{}; // what the board drives out
	bool m_tapeIn = true;
	bool m_startStopJack = false;
};

} // namespace tr707
