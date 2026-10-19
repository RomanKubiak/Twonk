#include <stdio.h>

#include "pico/stdlib.h"

int main(void) {
    stdio_init_all();

    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);

    printf("groovecan pico: flash %u MB\n", PICO_FLASH_SIZE_BYTES / (1024 * 1024));

    bool on = false;
    while (true) {
        gpio_put(PICO_DEFAULT_LED_PIN, on);
        on = !on;
        sleep_ms(500);
    }
}
