// Waveshare RP2350-Touch-LCD-2.8 pin map (vendor schematic, pin table).
// Free for expansion: GP0/GP1 (UART, J4/J5), GP28/GP29 (J4), I2C bus GP6/GP7 (J3/J4).
#pragma once

// Audio: PCM5101A I2S DAC -> APA2068 stereo amp -> J6 (L: VOLP/VOLN, R: VORP/VORN)
#define PIN_I2S_BCK   2
#define PIN_I2S_LRCK  3         // must be BCK + 1 (PIO side-set pair)
#define PIN_I2S_DIN   4

// I2C1 (touch, IMU, RTC; also on J3/J4)
#define I2C_PORT      i2c1
#define PIN_I2C_SDA   6
#define PIN_I2C_SCL   7

// LCD: ST7789T3 240x320, SPI1 mode 3
#define LCD_SPI       spi1
#define PIN_LCD_SCK   10
#define PIN_LCD_MOSI  11
#define PIN_LCD_CS    13
#define PIN_LCD_DC    14
#define PIN_LCD_RST   15
#define PIN_LCD_BL    16

// Touch: CST328 at 0x1A
#define PIN_TP_RST    17
#define PIN_TP_INT    18
#define TP_ADDR       0x1A

// Power: BAT_EN must be driven high to stay on when running from the battery.
#define PIN_BAT_KEY   25
#define PIN_BAT_EN    26
#define PIN_BAT_ADC   27        // ADC1, divider 200k/100k -> x3
