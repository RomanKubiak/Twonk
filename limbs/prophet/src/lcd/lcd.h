// ST7789T3 2.8" 240x320 over SPI1, used in landscape (320 x 240). From the mangler's
// rp2350lcd branch (rp2350/src/lcd.*), with partial pushes added.
// The picture is an 8-bit palette framebuffer (gfx.h); lcd_push() converts it
// to RGB565 in strips and streams it with DMA while converting the next strip.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LCD_W 320
#define LCD_H 240

void lcd_init(void);
void lcd_push(const uint8_t *fb, const uint16_t *palette);   // whole frame, blocking
// Lines y0..y1-1 only (y0, y1 multiples of 8), blocking.
void lcd_push_rows(const uint8_t *fb, const uint16_t *palette, int y0, int y1);
void lcd_backlight(uint8_t level);                           // 0..255

#ifdef __cplusplus
}
#endif
