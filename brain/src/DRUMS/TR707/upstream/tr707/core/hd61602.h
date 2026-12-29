// license:BSD-3-Clause
// copyright-holders:m1macrophage (MAME src/devices/video/hd61602.cpp), standalone port for the TR-707
//
// Hitachi HD61602 LCD driver: 51 segment outputs, 4 commons, a display RAM of 4 x 51 bits written
// two bytes at a time. MAME's model: the display modes (static, 1/2, 1/3, 1/4) decide how a byte
// write maps to RAM bits; the drive mode only multiplexes the commons, which a panel drawing the RAM
// doesn't need (an LCD shows every common's segments at once). Not emulated, as in MAME: the
// oscillator, SB, SYNC, READY.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace tr707 {

class Hd61602 {
public:
	static constexpr int kCom = 4;
	static constexpr int kSeg = 51;

	enum Mode : uint8_t { kStatic = 0, kHalf = 1, kThird = 2, kQuarter = 3 };

	void reset()
	{
		count = 0;
		data = 0;
		ram = {};
		blank = false;
		displayMode = kStatic;
		driveMode = kStatic;
	}

	// /CS with /RE low: the byte counter back to the first byte.
	void resetCounterStrobe() { count = 0; }

	void write(uint8_t d)
	{
		// 1-byte nop command
		if (count == 0 && (d & 0xc0) == 0xc0)
			return;

		data = uint16_t((data << 8) | d);
		count = uint8_t((count + 1) & 1);
		if (count != 0) // waiting for the next byte
			return;

		switch ((data >> 14) & 3) {
		case 0: { // a display RAM byte by logical address (the mapping depends on the display mode)
			int segCount = 8, maxAddress = 6, comCount = 1;
			bool skipSeg0Com2 = false;
			switch (displayMode) {
			case kHalf: segCount = 4; maxAddress = 12; comCount = 2; break;
			case kThird: segCount = 3; maxAddress = 16; comCount = 3; skipSeg0Com2 = true; break;
			case kQuarter: segCount = 2; maxAddress = 25; comCount = 4; break;
			default: break;
			}
			// MAME takes the commons of the drive mode here; the firmware sets both modes alike.
			comCount = comsFor(driveMode);
			const int address = (data >> 8) & 0x1f;
			if (address <= maxAddress) {
				const int startSeg = address * segCount;
				int bit = 7;
				for (int s = 0; s < segCount; ++s)
					for (int com = 0; com < comCount; ++com)
						if (!(skipSeg0Com2 && s == 0 && com == 2))
							setBit(com, startSeg + s, (data >> bit--) & 1);
			}
			break;
		}
		case 1: // one bit by COM and SEG
			setBit((data >> 8) & 3, data & 0x3f, (data >> 13) & 1);
			break;
		case 2: // mode
			if (((data >> 12) & 1) == 0) {
				displayMode = uint8_t(data & 3);
				blank = ((data >> 2) & 1) != 0;
				driveMode = uint8_t((data >> 8) & 3);
			}
			break;
		default: break;
		}
	}

	// What a segment shows (blanking included).
	bool lit(int com, int seg) const
	{
		if (blank || com < 0 || com >= comsFor(driveMode) || seg < 0 || seg >= kSeg)
			return false;
		return ((ram[size_t(com)] >> seg) & 1) != 0;
	}

	// State (saved with the board).
	uint8_t count = 0;
	uint16_t data = 0;
	std::array<uint64_t, kCom> ram{};
	bool blank = false;
	uint8_t displayMode = kStatic, driveMode = kStatic;

private:
	static int comsFor(uint8_t mode) { return mode == kHalf ? 2 : mode == kThird ? 3 : mode == kQuarter ? 4 : 1; }
	void setBit(int com, int seg, int bit)
	{
		if (com >= kCom || seg >= kSeg)
			return;
		const uint64_t m = uint64_t(1) << seg;
		ram[size_t(com)] = bit ? (ram[size_t(com)] | m) : (ram[size_t(com)] & ~m);
	}
};

} // namespace tr707
