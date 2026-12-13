// CST328 capacitive touch (I2C1, 0x1A), first touch point, landscape coords.
// Polled from core 1: the INT line pulses low for every report while touched;
// no report for TOUCH_UP_MS means the finger was lifted.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TOUCH_UP_MS 60

void touch_init(void);                       // also initialises the I2C bus
// true while touched; x 0..319, y 0..239 (landscape, same as the LCD).
bool touch_read(int *x, int *y);
bool touch_present(void);                    // controller answered at init

#ifdef __cplusplus
}
#endif
