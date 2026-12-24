// The M1's ROM chips put together as the board sees them, for the plugin and the tools alike.
#ifndef LEMUS_KORGM1_ROMSET_H
#define LEMUS_KORGM1_ROMSET_H

#pragma once

#include <cstdint>
#include <vector>

namespace korgm1 {

// The OS: IC32 holds the even bytes, IC23 the odd (64 KB each), 128 KB at 0xE0000.
inline std::vector<uint8_t> joinOs(const uint8_t *ic32, const uint8_t *ic23)
{
	std::vector<uint8_t> os(0x20000);
	for (size_t i = 0; i < 0x10000; i++)
	{
		os[2 * i] = ic32[i];
		os[2 * i + 1] = ic23[i];
	}
	return os;
}

// The PCM: IC36-39 hold the words' low bytes and IC40-43 the high bytes, 512 K words a pair, in
// that order (chips[0..7] = IC36..IC43).
inline std::vector<int16_t> joinPcm(const uint8_t *const chips[8])
{
	std::vector<int16_t> pcm(0x200000);
	for (size_t c = 0; c < 4; c++)
		for (size_t i = 0; i < 0x80000; i++)
			pcm[c * 0x80000 + i] = int16_t(chips[c][i] | (chips[c + 4][i] << 8));
	return pcm;
}

} // namespace korgm1

#endif
