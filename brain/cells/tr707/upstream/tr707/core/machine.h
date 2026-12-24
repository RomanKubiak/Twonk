// The TR-707: the board (core/board.h) slot by slot, the voicing board's analog side (core/voices.h)
// at the slot rate (200 kHz), brought to the host's rate by core/resampler.h. Outputs: L, R (MIX
// OUT, R also the MONO), then the ten individual outs (BASS .. RIDE).
#pragma once

#include "board.h"
#include "resampler.h"
#include "voices.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace tr707 {

constexpr int kOutputs = 2 + kChannelCount;

class Machine {
public:
	// program: the 27128 (16 KB, empty: none); voices: IC34 then IC35; crash, ride: IC19, IC22.
	Machine(std::vector<uint8_t> program, std::vector<uint8_t> voices, std::vector<uint8_t> crash, std::vector<uint8_t> ride);
	void prepare(double hostRate);

	// POWER: on is a power-on (the CPU from reset, the battery-backed RAM and the cartridge kept);
	// off silences the unit (the board stops, the LCD goes dark).
	void powerOn();
	void powerOff();
	bool powered() const { return m_powered; }

	// n host-rate samples of the outputs (L, R, then the ten individual outs), each where non-null;
	// volts / kVoltsFullScale.
	void render(float *const out[kOutputs], int n);
	// n slots at the slot rate, before the resampler (tools).
	void renderNative(float *const out[kOutputs], int slots);

	// MIDI IN: bytes into the firmware's serial line; without the program ROM (voice mode), note-ons
	// on any channel trigger the voices directly, on the firmware's own note map (docs/firmware.md).
	void midiIn(uint8_t byte);

	// Twonk's: the trigger line a note plays (kTrig..., also its channel's counter), -1 none.
	static int triggerOf(uint8_t note);

	Board &board() { return *m_board; }
	const Board &board() const { return *m_board; }
	Voices &voices() { return m_voices; }
	const Voices &voices() const { return m_voices; }

	// The MB63H114's resonator against its nominal 1.6 MHz (a unit's own): the drums' pitch and length.
	void setMacClockRatio(double ratio);
	double macClockRatio() const { return m_macRatio; }

	// Idle: no trigger for 100 ms and every output settled: the analog side and the resampler are
	// skipped and the outputs are exact zeros. The CPU keeps running (the LCD, the keys, the
	// sequencer, MIDI).
	bool asleep() const { return m_asleep; }
	void wake();

	// The whole unit as it stands (the board, the analog side's capacitors), and back.
	std::vector<uint8_t> saveState() const;
	void saveState(std::vector<uint8_t> &into) const;
	bool loadState(const std::vector<uint8_t> &state);
	// A unit as it leaves the factory: the firmware's own factory load (TRACK and GROUP A held
	// while POWER goes on: the preset patterns and tracks copied from its ROM into the RAM), then a
	// plain power-on, and OMNI switched on with its keys (the firmware's own start is channel 10,
	// OMNI off). Its state (saveState).
	static std::vector<uint8_t> factoryState(const std::vector<uint8_t> &program, const std::vector<uint8_t> &voices,
	                                         const std::vector<uint8_t> &crash, const std::vector<uint8_t> &ride);
	// The RAM alone (patterns, tracks, settings): what a state from another build keeps.
	bool loadRam(const std::vector<uint8_t> &ram);

	double rate() const { return m_rate; }
	double latencySamples() const { return m_resampler.latencyOut(); }
	double slotRate() const { return kSlotRate * m_macRatio; }

	// The level standard (RULES.md, 0 VU = -18 dBFS): the loudest voice of the default kit (BD2,
	// velocity 100, LEVEL and VOLUME at their defaults) peaks at -6 dBFS: 4.67 V at the MIX OUT.
	static constexpr double kVoltsFullScale = 9.3;

private:
	void runSlot(float frame[kOutputs]);

	std::unique_ptr<Board> m_board;
	Voices m_voices;
	Resampler m_resampler;
	double m_rate = 48000, m_macRatio = 1.0;
	double m_slotsPerSample = kSlotRate / 48000, m_slotAcc = 0;
	bool m_powered = true, m_asleep = false;
	int m_quietSlots = 0;
	std::array<float, kOutputs> m_outFrame{};
	std::array<bool, kOutputs> m_want{};
	Slot m_slot{};

	// voice mode: the MIDI parser and the trigger pulse
	uint8_t m_midiStatus = 0, m_midiData[2]{}, m_midiCount = 0;
	int m_pulseSlots = 0;
	uint16_t m_pulseTriggers = 0x3ff;
	uint8_t m_select = 0x20;
	void voiceNote(uint8_t note, uint8_t velocity);
};

} // namespace tr707
