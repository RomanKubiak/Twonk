#include "touch.h"

#include "board.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "pico/time.h"

// Registers (16-bit addresses), as in Waveshare's bsp_cst328.
#define REG_TOUCH1     0xD000          // id/state, XH, YH, XL|YL, pressure
#define REG_FLAG_NUM   0xD005          // low nibble = number of points
#define REG_MODE_INFO  0xD101
#define REG_MODE_NORM  0xD109
#define REG_IC_INFO    0xD1F4          // check code 0xCACA at offset 10..11

static volatile bool irq_seen;
static bool present;
static int last_x, last_y;
static absolute_time_t last_report;

static int reg_write(uint16_t reg) {
    uint8_t b[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
    return i2c_write_timeout_us(I2C_PORT, TP_ADDR, b, 2, false, 2000);
}

static int reg_read(uint16_t reg, uint8_t *d, int n) {
    uint8_t b[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
    if (i2c_write_timeout_us(I2C_PORT, TP_ADDR, b, 2, true, 2000) != 2)
        return -1;
    return i2c_read_timeout_us(I2C_PORT, TP_ADDR, d, (size_t)n, false, 4000);
}

static void tp_irq(uint gpio, uint32_t events) {
    (void)gpio, (void)events;
    irq_seen = true;
}

void touch_init(void) {
    i2c_init(I2C_PORT, 400 * 1000);
    gpio_set_function(PIN_I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_I2C_SDA);
    gpio_pull_up(PIN_I2C_SCL);

    gpio_init(PIN_TP_RST);
    gpio_set_dir(PIN_TP_RST, GPIO_OUT);
    gpio_put(PIN_TP_RST, 0);
    sleep_ms(10);
    gpio_put(PIN_TP_RST, 1);
    sleep_ms(60);

    uint8_t info[12] = {0};
    reg_write(REG_MODE_INFO);
    present = reg_read(REG_IC_INFO, info, sizeof info) == (int)sizeof info &&
              info[10] == 0xCA && info[11] == 0xCA;
    reg_write(REG_MODE_NORM);

    gpio_init(PIN_TP_INT);
    gpio_set_dir(PIN_TP_INT, GPIO_IN);
    gpio_pull_up(PIN_TP_INT);
    // Must run on the core that polls (GPIO IRQs are per core): core 1.
    gpio_set_irq_enabled_with_callback(PIN_TP_INT, GPIO_IRQ_EDGE_FALL, true, tp_irq);
    last_report = from_us_since_boot(0);            // "long ago": not touched
}

bool touch_present(void) { return present; }

bool touch_read(int *x, int *y) {
    if (irq_seen) {
        irq_seen = false;
        uint8_t n = 0, d[5];
        if (reg_read(REG_FLAG_NUM, &n, 1) == 1 && (n & 0x0f) && reg_read(REG_TOUCH1, d, 5) == 5 &&
            (d[0] & 0x0f) == 0x06) {                      // 0x06 = finger down
            int px = d[1] << 4 | d[3] >> 4;               // portrait, 0..239
            int py = d[2] << 4 | (d[3] & 0x0f);           // portrait, 0..319
            last_x = py;                                  // rotation 1 (MADCTL 0x60)
            last_y = 239 - px;
            last_report = get_absolute_time();
        }
    }
    if (absolute_time_diff_us(last_report, get_absolute_time()) > TOUCH_UP_MS * 1000)
        return false;
    *x = last_x < 0 ? 0 : last_x > 319 ? 319 : last_x;
    *y = last_y < 0 ? 0 : last_y > 239 ? 239 : last_y;
    return true;
}
