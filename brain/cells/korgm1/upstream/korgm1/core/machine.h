// The Korg M1 as a whole, without JUCE: the board (the OS on the V50, the TG, the VDFs, the MDE)
// at its 31.25 kHz rate, resampled to the host's; MIDI in paced as the serial port takes it; the
// panel's switches; the battery RAM. Used by the plugin and the tools.
#ifndef LEMUS_KORGM1_MACHINE_H
#define LEMUS_KORGM1_MACHINE_H

#pragma once

#include "board.h"
#include "dac.h"
#include "resampler.h"

#include <memory>
#include <vector>

namespace korgm1 {

constexpr double kOutputRate = 31250.0;
constexpr double kDacRate = 62500.0;   // the DAC board's output as modelled (dac.h)

class Machine
{
public:
	// os: 128 KB (IC32/IC23 interleaved); pcm: 2 M words; tables: the 64 KB IC30/IC26/IC20 image
	Machine(std::vector<uint8_t> os, std::vector<int16_t> pcm, std::vector<uint8_t> tables);

	// power on and run the OS until its Program screen is up (about 2.4 s of the unit's time)
	void boot();
	void prepare(double hostRate);
	// n host samples of outputs 1/2, and of outputs 3/4 when they're given (the rear's two mono
	// jacks; resampled only while asked for, so outputs 1/2 are the same either way)
	void process(float *left, float *right, int n, float *out3 = nullptr, float *out4 = nullptr);
	// MIDI IN, paced into the serial input at 31,250 baud from a fixed queue (a whole factory
	// dump fits; nothing allocates on the audio thread); a byte past a full queue is dropped
	void midiIn(uint8_t b)
	{
		if (m_midiCount < kMidiQueue)
		{
			m_midi[(m_midiHead + m_midiCount) & (kMidiQueue - 1)] = b;
			++m_midiCount;
		}
	}
	// MIDI OUT from the last process(): each byte with the host sample (of that call) it left on,
	// valid until the next call (two buffers swapped, so neither gives its memory back)
	const std::vector<std::pair<int, uint8_t>> &takeMidiOut()
	{
		m_midiOutTaken.clear();
		m_midiOutTaken.swap(m_midiOut);
		return m_midiOutTaken;
	}
	Board &board() { return m_board; }
	// Board::setModel, and the converter's turns with it
	void setModel(int model);
	const Hd44780 &lcd() const { return m_board.lcd(); }
	double latencySamples() const;
	// The whole board (CPU, chips, LCD, RAM) for a session, and a unit carrying on from it without a
	// boot; false if the state is not one this version wrote.
	std::vector<uint8_t> saveState() { return m_board.saveState(); }
	bool restore(const std::vector<uint8_t> &state)
	{
		m_board.powerOn();
		return m_board.loadState(state);
	}
	void setVolume(float v) { m_volume = v; }
	// Sleep: once every voice is silent and the outputs have stayed under -120 dB for 100 ms with
	// the MDE's memory under -120 dB too, the sound chips stop and the outputs are exact zeros
	// (after the resampler's few samples); the V50 runs on. setIdleSleep(false) for the tools.
	bool asleep() const { return m_board.asleep(); }
	void setIdleSleep(bool on) { m_idleSleep = on; if (!on) m_board.setAsleep(false); }

private:
	void step();   // one 31.25 kHz sample

	Board m_board;
	std::unique_ptr<Resampler> m_rsL, m_rsR, m_rs3, m_rs4;
	DacBoard m_dac[4];
	std::vector<float> m_outL, m_outR, m_out3, m_out4;
	bool m_extra = false;
	std::vector<std::pair<int, uint8_t>> m_midiOut, m_midiOutTaken;
	int m_blockN = 0;
	static constexpr size_t kMidiQueue = size_t(1) << 18;
	std::vector<uint8_t> m_midi = std::vector<uint8_t>(kMidiQueue);
	size_t m_midiHead = 0, m_midiCount = 0;
	int m_midiPhase = 0;
	double m_hostRate = 48000;
	float m_volume = 1.0f;
	bool m_idleSleep = true;
	int m_quiet = 0;
};

} // namespace korgm1

#endif
