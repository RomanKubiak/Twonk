#include "preload.h"

#include "board.h"

#include <algorithm>

namespace korgm1 {

namespace {

constexpr int kByte = kCpuClock / 3125;   // 320 us, one MIDI byte
constexpr size_t kMidiFilter = 0x1447;    // GLOBAL's MIDI FILTERING: bit 3 is EXCL
constexpr uint8_t kExcl = 0x08;
constexpr size_t kPrograms = 0xc820, kProgramBytes = 100 * 143;
constexpr size_t kDumpPrograms = 0x33cd;  // after the dump's global data, drum kits and combinations

// F0 42 3n 19 50 ...: Korg, channel n, M1, All Data dump. The data after the first eight bytes comes
// in groups of eight: a byte of the next seven bytes' top bits (bit 0 for the first), then the seven
// bytes' low seven bits.
std::vector<uint8_t> dumpData(const uint8_t *syx, size_t size)
{
	if (size < 0x8000 || syx[0] != 0xf0 || syx[1] != 0x42 || (syx[2] & 0xf0) != 0x30 || syx[3] != 0x19 || syx[4] != 0x50)
		return {};
	std::vector<uint8_t> data;
	data.reserve(size);
	for (size_t i = 8; i + 1 < size; i += 8)
	{
		const uint8_t msb = syx[i];
		for (size_t j = 1; j < 8 && i + j < size && syx[i + j] != 0xf7; j++)
			data.push_back(uint8_t(syx[i + j] | (((msb >> (j - 1)) & 1) << 7)));
	}
	return data;
}

} // namespace

std::vector<uint8_t> factoryRam(const std::vector<uint8_t> &os, const uint8_t *syx, size_t size)
{
	const auto data = dumpData(syx, size);
	if (data.size() < kDumpPrograms + kProgramBytes)
		return {};
	Board b(os);
	b.powerOn();
	for (int i = 0; i < int(2.6 * 3125); i++)   // the start-up (Machine::boot)
		b.run(kByte);
	b.ram()[kMidiFilter] |= kExcl;
	for (size_t i = 0; i < size;)
	{
		if (!b.cpu().scu.rx_busy())
		{
			b.midiIn(syx[i++]);
		}
		b.run(kByte);
	}
	for (int i = 0; i < 3125 / 2; i++)   // the OS finishes with it
		b.run(kByte);
	b.ram()[kMidiFilter] &= uint8_t(~kExcl);
	if (!std::equal(data.begin() + kDumpPrograms, data.begin() + kDumpPrograms + kProgramBytes, b.ram().begin() + kPrograms))
		return {};   // the OS didn't take it
	return {b.ram().begin(), b.ram().end()};
}

} // namespace korgm1
