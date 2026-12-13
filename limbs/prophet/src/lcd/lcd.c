#include "lcd.h"

#include "board.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "hardware/spi.h"
#include "pico/time.h"

#define STRIP 8                         // lines per DMA transfer
static uint16_t strip[2][LCD_W * STRIP];
static int dma_ch;

static void cmd(uint8_t c) {
    gpio_put(PIN_LCD_DC, 0);
    gpio_put(PIN_LCD_CS, 0);
    spi_write_blocking(LCD_SPI, &c, 1);
    gpio_put(PIN_LCD_CS, 1);
}

static void data(const uint8_t *d, int n) {
    gpio_put(PIN_LCD_DC, 1);
    gpio_put(PIN_LCD_CS, 0);
    spi_write_blocking(LCD_SPI, d, (size_t)n);
    gpio_put(PIN_LCD_CS, 1);
}

static void cmd_data(uint8_t c, const uint8_t *d, int n) {
    cmd(c);
    if (n)
        data(d, n);
}

#define D(...) (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__})

static void panel_init(void) {
    // Sequence from Waveshare's BSP for this panel (bsp_st7789.c), landscape.
    cmd(0x11);                                       // sleep out
    sleep_ms(120);
    cmd_data(0x36, D(0x60));                         // MADCTL: MV|MX = landscape, rotation 1
    cmd_data(0x3A, D(0x05));                         // 16-bit RGB565
    // RAMCTRL: the vendor uses 0xE8 (little-endian pixels, it sends bytes from
    // a uint16 buffer); we stream 16-bit SPI words MSB first -> normal order.
    cmd_data(0xB0, D(0x00, 0xF0));
    cmd_data(0xB2, D(0x0C, 0x0C, 0x00, 0x33, 0x33));
    cmd_data(0xB7, D(0x75));
    cmd_data(0xBB, D(0x1A));
    cmd_data(0xC0, D(0x2C));
    cmd_data(0xC2, D(0x01, 0xFF));
    cmd_data(0xC3, D(0x13));
    cmd_data(0xC4, D(0x20));
    cmd_data(0xC6, D(0x0F));
    cmd_data(0xD0, D(0xA4, 0xA1));
    cmd_data(0xD6, D(0xA1));
    cmd_data(0xE0, D(0xD0, 0x0D, 0x14, 0x0D, 0x0D, 0x09, 0x38, 0x44, 0x4E, 0x3A, 0x17, 0x18, 0x2F, 0x30));
    cmd_data(0xE1, D(0xD0, 0x09, 0x0F, 0x08, 0x07, 0x14, 0x37, 0x44, 0x4D, 0x38, 0x15, 0x16, 0x2C, 0x2E));
    cmd(0x21);                                       // inversion on (IPS)
    cmd(0x29);                                       // display on
}

void lcd_init(void) {
    // clk_peri follows clk_sys (444 MHz): the nearest even divider below 62.5 MHz, the
    // ST7789's write limit, is 8 -> 55.5 MHz
    spi_init(LCD_SPI, 62500000);
    spi_set_format(LCD_SPI, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(PIN_LCD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_LCD_MOSI, GPIO_FUNC_SPI);
    const uint pins[] = {PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RST};
    for (int i = 0; i < 3; i++) {
        gpio_init(pins[i]);
        gpio_set_dir(pins[i], GPIO_OUT);
        gpio_put(pins[i], 1);
    }
    gpio_put(PIN_LCD_RST, 0);
    sleep_ms(20);
    gpio_put(PIN_LCD_RST, 1);
    sleep_ms(120);
    panel_init();

    dma_ch = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(dma_ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
    channel_config_set_dreq(&c, spi_get_dreq(LCD_SPI, true));
    dma_channel_configure(dma_ch, &c, &spi_get_hw(LCD_SPI)->dr, NULL, 0, false);

    uint slice = pwm_gpio_to_slice_num(PIN_LCD_BL);
    pwm_config pc = pwm_get_default_config();
    pwm_config_set_wrap(&pc, 255);
    pwm_config_set_clkdiv(&pc, 64.0f);               // ~9 kHz, no visible flicker
    pwm_init(slice, &pc, true);
    gpio_set_function(PIN_LCD_BL, GPIO_FUNC_PWM);
    lcd_backlight(200);
}

void lcd_backlight(uint8_t level) { pwm_set_gpio_level(PIN_LCD_BL, level); }

static void window_rows(int y0, int y1) {
    cmd_data(0x2A, D(0, 0, (LCD_W - 1) >> 8, (LCD_W - 1) & 0xff));
    cmd_data(0x2B, D((uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)((y1 - 1) >> 8), (uint8_t)(y1 - 1)));
    cmd(0x2C);
}

void lcd_push(const uint8_t *fb, const uint16_t *pal) { lcd_push_rows(fb, pal, 0, LCD_H); }

void lcd_push_rows(const uint8_t *fb, const uint16_t *pal, int y0, int y1) {
    if (y1 <= y0)
        return;
    window_rows(y0, y1);
    spi_set_format(LCD_SPI, 16, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_put(PIN_LCD_DC, 1);
    gpio_put(PIN_LCD_CS, 0);
    int b = 0;
    for (int y = y0; y < y1; y += STRIP) {
        uint16_t *s = strip[b];
        const uint8_t *src = fb + y * LCD_W;
        for (int i = 0; i < LCD_W * STRIP; i++)      // convert while the last strip sends
            s[i] = pal[src[i]];
        dma_channel_wait_for_finish_blocking(dma_ch);
        dma_channel_transfer_from_buffer_now(dma_ch, s, LCD_W * STRIP);
        b ^= 1;
    }
    dma_channel_wait_for_finish_blocking(dma_ch);
    while (spi_is_busy(LCD_SPI))
        tight_loop_contents();
    gpio_put(PIN_LCD_CS, 1);
    spi_set_format(LCD_SPI, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
}
