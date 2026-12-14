#include "gfx.h"

#include <string.h>

#include "font5x7.h"

uint8_t gfx_fb[LCD_H][LCD_W];
uint16_t gfx_pal[256];

static uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
}

void gfx_init(void) {
    static const uint8_t ui[][3] = {
        [C_BG] = {0, 0, 0},          [C_PANEL] = {38, 46, 64},   [C_GRID] = {70, 84, 110},
        [C_TEXT] = {255, 255, 255},  [C_DIM] = {190, 200, 214},  [C_ACCENT] = {80, 230, 240},
        [C_LEFT] = {126, 231, 135},  [C_RIGHT] = {255, 123, 213}, [C_WARN] = {255, 166, 87},
        [C_RED] = {255, 95, 86},     [C_KEY] = {52, 62, 86},     [C_KEYDOWN] = {80, 230, 240},
        [C_SEL] = {47, 129, 247},    [C_WHITE] = {255, 255, 255}, [C_OK] = {63, 185, 80},
    };
    for (unsigned i = 0; i < sizeof ui / sizeof ui[0]; i++)
        gfx_pal[i] = rgb(ui[i][0], ui[i][1], ui[i][2]);
    // Waterfall ramp: black -> deep blue -> cyan -> yellow -> white.
    for (int i = 0; i < C_RAMP_N; i++) {
        float f = (float)i / (C_RAMP_N - 1);
        float r = f < 0.5f ? 0 : (f - 0.5f) * 2, g = f < 0.25f ? 0 : f < 0.75f ? (f - 0.25f) * 2 : 1;
        float b = f < 0.5f ? f * 2 : 1 - (f - 0.5f) * 1.2f;
        if (f > 0.9f)
            r = g = b = 1;
        gfx_pal[C_RAMP + i] = rgb((uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255));
    }
    memset(gfx_fb, C_BG, sizeof gfx_fb);
}

void gfx_fill(int x, int y, int w, int h, uint8_t c) {
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > LCD_W)
        w = LCD_W - x;
    if (y + h > LCD_H)
        h = LCD_H - y;
    if (w <= 0 || h <= 0)
        return;
    for (int j = y; j < y + h; j++)
        memset(&gfx_fb[j][x], c, (size_t)w);
}

void gfx_hline(int x, int y, int w, uint8_t c) { gfx_fill(x, y, w, 1, c); }

void gfx_vline(int x, int y0, int y1, uint8_t c) {
    if (y0 > y1) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    gfx_fill(x, y0, 1, y1 - y0 + 1, c);
}

void gfx_rect(int x, int y, int w, int h, uint8_t c) {
    gfx_hline(x, y, w, c);
    gfx_hline(x, y + h - 1, w, c);
    gfx_vline(x, y, y + h - 1, c);
    gfx_vline(x + w - 1, y, y + h - 1, c);
}

int gfx_text(int x, int y, const char *t, uint8_t fg, int s) {
    for (; *t; t++, x += 6 * s) {
        const uint8_t *g = font5x7_glyph(*t);
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 7; j++)
                if (g[i] >> j & 1)
                    gfx_fill(x + i * s, y + j * s, s, s, fg);
    }
    return x;
}

int gfx_text_w(const char *t, int s) { return (int)strlen(t) * 6 * s - s; }

void gfx_text_center(int x, int y, int w, const char *t, uint8_t fg, int s) {
    gfx_text(x + (w - gfx_text_w(t, s)) / 2, y, t, fg, s);
}
