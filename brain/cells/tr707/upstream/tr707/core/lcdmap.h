// The TR-707's LCD (LP-191A-G) as the HD61602 drives it: which segment (COM, SEG) lights which
// mark. From MAME's roland_tr707.cpp (BSD-3-Clause, AJR and m1macrophage), checked on the panel
// with the firmware running (docs/firmware.md).
#pragma once

#include "hd61602.h"

#include <array>
#include <string>

namespace tr707 {

struct LcdMarks {
	// The 16 x 10 dot matrix: dots[step 0-15][row 0-9], rows from the top: cymbal, hi hat,
	// hcp/tamb, rim/cow, hi tom, mid tom, low tom, snare, bass, accent.
	bool dots[16][10]{};
	// The triangles left of the rows (same order as the rows: cymbal .. accent).
	bool triangles[10]{};
	// TRACK 1-4.
	bool track[4]{};
	// Words: TEMPO, MEASURE, TRACK PLAY, TRACK WRITE, PATTERN PLAY, STEP WRITE, TAP WRITE.
	bool text[7]{};
	// Three 7-segment digits, segments a-g in bits 0-6.
	uint8_t digits[3]{};
};

inline LcdMarks lcdMarks(const Hd61602 &lcd)
{
	LcdMarks m;
	for (int com = 0; com < 4; ++com) {
		for (int j = 0; j < 10; ++j) {
			m.dots[com][j] = lcd.lit(com, 2 * j);
			m.dots[com + 4][j] = lcd.lit(3 - com, 2 * j + 1);
			m.dots[com + 8][j] = lcd.lit(com, 2 * j + 20);
			m.dots[com + 12][j] = lcd.lit(3 - com, 2 * j + 21);
		}
		m.track[com] = lcd.lit(3 - com, 50);
	}
	// the triangles: cymbal, hi hat, hcp/tamb, rim/cow, hi tom, mid tom, low tom, snare, bass, accent
	static constexpr int kTri[10][2] = {{0, 48}, {1, 48}, {2, 48}, {3, 48}, {3, 47}, {2, 47}, {1, 47}, {0, 47}, {0, 46}, {1, 46}};
	for (int i = 0; i < 10; ++i)
		m.triangles[i] = lcd.lit(kTri[i][0], kTri[i][1]);
	static constexpr int kText[7][2] = {{0, 44}, {0, 40}, {3, 46}, {2, 46}, {3, 49}, {2, 49}, {1, 49}};
	for (int i = 0; i < 7; ++i)
		m.text[i] = lcd.lit(kText[i][0], kText[i][1]);
	static constexpr int kDigit[3][7][2] = {
		{{0, 45}, {1, 44}, {2, 44}, {3, 44}, {3, 45}, {1, 45}, {2, 45}},
		{{0, 43}, {1, 42}, {2, 42}, {3, 42}, {3, 43}, {1, 43}, {2, 43}},
		{{0, 41}, {1, 40}, {2, 40}, {3, 40}, {3, 41}, {1, 41}, {2, 41}},
	};
	for (int d = 0; d < 3; ++d)
		for (int s = 0; s < 7; ++s)
			if (lcd.lit(kDigit[d][s][0], kDigit[d][s][1]))
				m.digits[d] = uint8_t(m.digits[d] | (1 << s));
	return m;
}

// A 7-segment pattern as a character, for logs ('?' if it isn't a digit or a letter we know).
inline char sevenSegChar(uint8_t s)
{
	switch (s) {
	case 0x00: return ' ';
	case 0x3f: return '0';
	case 0x06: return '1';
	case 0x5b: return '2';
	case 0x4f: return '3';
	case 0x66: return '4';
	case 0x6d: return '5';
	case 0x7d: return '6';
	case 0x07: return '7';
	case 0x27: return '7';
	case 0x7f: return '8';
	case 0x6f: return '9';
	case 0x67: return '9';
	case 0x40: return '-';
	case 0x77: return 'A';
	case 0x7c: return 'b';
	case 0x39: return 'C';
	case 0x58: return 'c';
	case 0x5e: return 'd';
	case 0x79: return 'E';
	case 0x71: return 'F';
	case 0x76: return 'H';
	case 0x38: return 'L';
	case 0x54: return 'n';
	case 0x5c: return 'o';
	case 0x73: return 'P';
	case 0x50: return 'r';
	case 0x78: return 't';
	case 0x3e: return 'U';
	case 0x1c: return 'u';
	case 0x6e: return 'y';
	default: return '?';
	}
}

inline std::string lcdText(const LcdMarks &m)
{
	static const char *kWords[7] = {"TEMPO", "MEASURE", "TRACK-PLAY", "TRACK-WRITE", "PATTERN-PLAY", "STEP-WRITE", "TAP-WRITE"};
	std::string s = "[";
	for (int d = 0; d < 3; ++d)
		s += sevenSegChar(m.digits[d]);
	s += "]";
	for (int i = 0; i < 7; ++i)
		if (m.text[i])
			s += std::string(" ") + kWords[i];
	for (int i = 0; i < 4; ++i)
		if (m.track[i])
			s += " T" + std::to_string(i + 1);
	return s;
}

} // namespace tr707
