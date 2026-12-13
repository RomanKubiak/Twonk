// Waveshare RP2350-Touch-LCD-2.8: RP2350A, 16 MB flash, ST7789T3 240x320 SPI LCD,
// CST328 touch, PCM5101A I2S DAC + APA2068 stereo amp, QMI8658, PCF85063, TF.
// Pin map from the vendor schematic (RP2350-Touch-LCD-2.8-Schematic.pdf); the
// application's own pin names are in src/board.h.
// (prophet copy: the pico_board_cmake_set lines dropped, which its SDK does not know;
// CMakeLists.txt sets the platform, and the defines below the rest)

#ifndef _BOARDS_WAVESHARE_RP2350_TOUCH_LCD_2_8_H
#define _BOARDS_WAVESHARE_RP2350_TOUCH_LCD_2_8_H


#define WAVESHARE_RP2350_TOUCH_LCD_2_8
#define PICO_RP2350A 1

#ifndef PICO_DEFAULT_UART
#define PICO_DEFAULT_UART 0
#endif
#ifndef PICO_DEFAULT_UART_TX_PIN
#define PICO_DEFAULT_UART_TX_PIN 0
#endif
#ifndef PICO_DEFAULT_UART_RX_PIN
#define PICO_DEFAULT_UART_RX_PIN 1
#endif
#ifndef PICO_DEFAULT_I2C
#define PICO_DEFAULT_I2C 1
#endif
#ifndef PICO_DEFAULT_I2C_SDA_PIN
#define PICO_DEFAULT_I2C_SDA_PIN 6
#endif
#ifndef PICO_DEFAULT_I2C_SCL_PIN
#define PICO_DEFAULT_I2C_SCL_PIN 7
#endif

#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1
#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

#ifndef PICO_RP2350_A2_SUPPORTED
#define PICO_RP2350_A2_SUPPORTED 1
#endif

#endif
