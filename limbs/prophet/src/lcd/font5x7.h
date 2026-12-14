#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Classic 5x7 ASCII font, 0x20..0x7e, column-major, bit 0 = top row.
const uint8_t *font5x7_glyph(char c);

#ifdef __cplusplus
}
#endif
