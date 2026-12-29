// The RY30: the digital board (core/board.h) frame by frame at 48 kHz, the audio path after the
// tone generator (core/analog.h) at four times that, brought to the host's rate by core/resampler.h,
// the outputs' hiss on top (core/hiss.h). Its outputs: OUTPUT L/MONO and R, INDIVIDUAL OUT 1 and 2.
#pragma once

#include "analog.h"
#include "board.h"
#include "hiss.h"
#include "resampler.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace ry30 {

class Machine {
public:
	static constexpr int kOutputs = Analog::kOutputs; // OUTPUT L, R, INDIVIDUAL OUT 1, 2

	// rom: the program EPROM (128 KB, empty: none); wave: XJ293A0 then XJ294B0 (2 x 1 MB).
	Machine(std::vector<uint8_t> rom, std::vector<uint8_t> wave);
	void prepare(double hostRate);

	// POWER (rear): on is a power-on (the CPU from reset, the battery-backed SRAM kept); off silences
	// the unit (the board stops, the LCD goes dark).
	void powerOn();
	void powerOff();
	bool powered() const { return m_powered; }

	// n host-rate samples of the four outputs, each where non-null; volts / kVoltsFullScale. The
	// stereo pair is after VOLUME, the individual outputs aren't.
	void render(float *const out[kOutputs], int n);
	// n frames at the frame rate, before the resampler and with no hiss (tools): out[k] holds n * 4
	// values, the analog stage's own rate (192 kHz).
	void renderNative(float *const out[kOutputs], int frames);

	Board &board() { return *m_board; }
	const Board &board() const { return *m_board; }
	Analog &analog() { return m_analog; }
	void setVolume(double position) { m_analog.setVolume(position); }
	// Tools only: the hiss off, for checks that compare the board sample for sample or wait for it to
	// settle exactly. The plugin always hisses.
	void setHiss(bool on) { m_hissOn = on; }

	// Idle: no channel sounding for 100 ms and every output settled: the analog stage is skipped and
	// the outputs carry the hiss alone. The CPU keeps running (the LCD, the keys, the sequencer).
	bool asleep() const { return m_asleep; }
	void wake();

	// The whole unit as it stands (core/board.h saveState), and back: a session reopens it exactly.
	std::vector<uint8_t> saveState() const;
	void saveState(std::vector<uint8_t> &into) const;
	bool loadState(const std::vector<uint8_t> &state);
	static size_t stateSize();
	// A unit as it leaves the factory: the memory initialized by the firmware's own ALL CLEAR (POWER
	// on holding 6 and STOP/CONTINUE, then YES: docs/firmware.md), its preset voices, pad banks and
	// patterns in place. About 6 s of the unit's time; its state (saveState).
	static std::vector<uint8_t> factoryState(const std::vector<uint8_t> &rom, const std::vector<uint8_t> &wave);
	// The SRAM alone (patterns, songs, voices, settings): what a state from another build keeps.
	bool loadRam(const std::vector<uint8_t> &ram);

	double rate() const { return m_rate; }
	double latencySamples() const { return m_resampler.latencyOut(); }

	// The level standard (0 VU = -18 dBFS): the factory kit's bass drum (pad L, Kik Dry2, note 1 at
	// velocity 127) peaks at -6 dBFS with VOLUME at its default, 8. No rated output level is printed
	// for the RY30. The toms are hotter: Tom Dry4 (note 37) peaks near 0 dBFS.
	static constexpr double kVoltsFullScale = 0.3063;
	static constexpr double kFrameRate = Tg::kRate;
	static constexpr double kNativeRate = kFrameRate * kAnalogOversample;
	// The outputs' hiss, volts RMS over 20 kHz (core/hiss.h).
	static constexpr double kHissRms = 30e-6;

private:
	void runFrame();

	std::unique_ptr<Board> m_board;
	Analog m_analog;
	Resampler m_resampler;
	Hiss m_hiss;
	double m_rate = 48000;
	bool m_powered = true, m_asleep = false, m_hissOn = true;
	int m_quietFrames = 0;
	uint32_t m_lastKeyOns = 0;
	float m_steps[kAnalogOversample][kOutputs]{};
	int m_stepRead = kAnalogOversample; // steps of m_steps not yet pushed
	std::array<float, kOutputs> m_outFrame{};
	std::array<bool, kOutputs> m_want{true, true, true, true};
};

} // namespace ry30
