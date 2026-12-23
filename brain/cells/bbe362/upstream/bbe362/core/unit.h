// The BBE 362: two channels of the XR-1071 (core/xr1071.h) run at twice the host's rate, with what
// the two share: PROCESS (one DEF pin), the FUNCTION switch (one bypass pin, 16, through R1 and C8),
// the supply; and each channel's CLIP LED circuit (sheet 2).
//
//   host in -> volts at the input jack (0 dBFS, a sine's peak, = +8 dBu by default) -> 2 x the rate
//   -> the channel -> volts at the output jack -> back to the host's scale
#pragma once

#include "bbe362/core/oversampler.h"
#include "bbe362/core/xr1071.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace bbe362 {

// 0 dBFS, a sine's peak, at the jacks: +8 dBu, so the 362's nominal -10 dBu comes in at -18 dBFS
// (RULES.md, the level standard: an effect's nominal input at -18 dBFS).
constexpr double kDefaultLevelDbu = 8;
inline double dbuToPeakVolts(double dbu) { return 0.7745966692414834 * 1.4142135623730951 * std::pow(10.0, dbu / 20); }

struct Controls {
	double lo = 0.5;      // LO CONTOUR, rotation 0-1
	double process = 0.5; // PROCESS, rotation 0-1
	bool in = true;       // FUNCTION pressed in: the BBE path; out: bypass
	bool operator==(const Controls &o) const { return lo == o.lo && process == o.process && in == o.in; }
	bool operator!=(const Controls &o) const { return !(*this == o); }
};

// Pin 16 (BBE): C8 2.2 uF to ground, charged through R1 100k from V+ when FUNCTION is out, pulled
// down by the chip's 72 uA sink. The switches cross where the pin passes kBypassThreshold: the data
// sheet's largest Rs, (VCC - VEE) / 72 uA, leaves the pin at VEE, so the threshold sits just over
// VEE (two diode drops assumed; waits on data: the delay on a recording where the LED shows the press).
constexpr double kC8 = 2.2e-6, kR1 = 100e3, kSink = 72e-6;
constexpr double kBypassThreshold = -kRail + 1.4;
constexpr double kBypassWidth = 0.05; // the switches' crossfade, a differential pair's (volts)

// The supply: the 7812 and 7912 off their 2200 uF reservoirs. Off, they hold for about 0.15 s (the
// chip's 15 mA and the LEDs' draw out of 2200 uF until the regulators drop out), then the rails fall;
// on, they come up within a few mains cycles.
constexpr double kHoldS = 0.15, kFallS = 0.08, kRiseS = 0.03;

class Unit {
public:
	static constexpr int kChannels = 2;

	// The host's rate; the chip runs at oversample times it.
	void prepare(double hostRate, int oversample = 2);
	// 0 dBFS at the jacks, in and out (the tools' --level).
	void setLevelDbu(double dbu) { m_vfs = dbuToPeakVolts(dbu); }
	// INPUT: a gain in front of the unit, the output not made up for it, gliding over about 10 ms
	// (the RAT's). prepare() lands on it.
	void setInputGainDb(double db) { m_inTarget = std::pow(10.0, db / 20); }
	void setControls(const Controls &c);
	const Controls &controls() const { return m_controls; }
	void setCalibration(const Calibration &c);
	// Each channel's own hiss: base, base + 1.
	void setSeed(uint64_t base);
	// For tools only: no hiss.
	void setHiss(bool on);

	// Warm and settled with no signal: pin 16 where FUNCTION holds it, the detectors fallen.
	void reset();

	// n samples of `channels` (1 or 2) in the host's scale, in place.
	void process(float *const *io, int channels, int n);
	// Asleep (the inputs silent and settled): the hiss alone, from a channel at the host's rate; the
	// detectors fall and pin 16 and the LEDs go on moving. Writes n samples to each channel.
	void idle(float *const *out, int channels, int n);
	// Nothing left that the hiss doesn't cover: the detectors under their floor, pin 16 at rest and
	// the CLIP LEDs dark.
	bool restful(int channels) const;

	// POWER. prepare() starts on and warm (a plugin load isn't a power-on); setOff() makes it off at
	// once (a session that loads with POWER off). Off: the rails hold, then fall; on: they rise, C8
	// starts discharged (the switches in bypass until the pin falls past the threshold).
	void powerOn();
	void powerOff();
	void setOff();
	bool on() const { return m_power; }
	// The rails, 0 (none) to 1: off and fallen is 0 exactly.
	double rails() const { return m_rails; }
	bool dead() const { return !m_power && m_rails == 0; }

	// The panel's lamps: the CLIP LEDs' brightness (0-1), FUNCTION's bi-colour LED.
	double clipLed(int ch) const { return m_clipLed[size_t(ch & 1)]; }
	double pin16() const { return m_v16; }
	double bypassMix() const { return m_mix; }
	const Channel &channel(int ch) const { return m_ch[size_t(ch & 1)]; }
	double hostRate() const { return m_hostRate; }

private:
	void stepShared();
	void stepClip(int ch, double pin15Peak);
	void applyControls();

	std::array<Channel, kChannels> m_ch, m_idle;
	std::array<Oversampler, kChannels> m_os;
	Controls m_controls;
	Calibration m_cal;
	double m_hostRate = 48000, m_dt = 1.0 / 48000, m_vfs = dbuToPeakVolts(kDefaultLevelDbu), m_inGain = 1, m_inTarget = 1;
	int m_factor = 2;
	// pin 16 and the switches
	double m_v16 = -kRail, m_mix = 0;
	// the supply
	bool m_power = true;
	double m_rails = 1, m_offFor = 0;
	// the CLIP circuits: C33's volts (Q1's base) and the LED's brightness
	std::array<double, kChannels> m_vb{}, m_clipLed{};
};

} // namespace bbe362
