// 320x240 8-bit palette framebuffer + drawing, shown with lcd_push().
#pragma once
#include <stdint.h>

#include "lcd.h"

#ifdef __cplusplus
extern "C" {
#endif

extern uint8_t gfx_fb[LCD_H][LCD_W];
extern uint16_t gfx_pal[256];

// Palette indices (UI colours); 64..127 = waterfall ramp (dark -> hot).
enum {
    C_BG, C_PANEL, C_GRID, C_TEXT, C_DIM, C_ACCENT, C_LEFT, C_RIGHT,
    C_WARN, C_RED, C_KEY, C_KEYDOWN, C_SEL, C_WHITE, C_OK,
    C_RAMP = 64, C_RAMP_N = 64,
};

void gfx_init(void);
void gfx_fill(int x, int y, int w, int h, uint8_t c);
void gfx_rect(int x, int y, int w, int h, uint8_t c);       // outline
void gfx_hline(int x, int y, int w, uint8_t c);
void gfx_vline(int x, int y0, int y1, uint8_t c);
// 5x7 font in 6x8 cells, scaled by s (1 or 2). Returns the x after the text.
int gfx_text(int x, int y, const char *t, uint8_t fg, int s);
int gfx_text_w(const char *t, int s);
void gfx_text_center(int x, int y, int w, const char *t, uint8_t fg, int s);

#ifdef __cplusplus
}
#endif
