// CHAOS ON A WIRE: sums that never settle, sent one by one to an MCP4725 on the I2C pins (A4 SDA, A5 SCL, 400 kHz): no interrupt,
// no timer but for the pace. A note is how often it steps, four times a turn.
// A0 PACE, while nobody plays  A1 HOW WILD  A2 WHICH SUM  A3 SOFTNESS
#include "board.h"

static uint8_t now = 48, down, played;
static void noteOn(uint8_t n, uint8_t v) { (void)v, now = n, down = 1, played = 1; }
static void noteOff(uint8_t n) { if (n == now) down = 0; }

static void wire(uint8_t how) { TWCR = _BV(TWINT) | _BV(TWEN) | how; while (!(TWCR & _BV(TWINT))) ; }
static void value(uint16_t v)   // 0 .. 4095: the converter listens on, two bytes each
{
    TWDR = v >> 8, wire(0);
    TWDR = (uint8_t)v, wire(0);
}

int main(void)
{
    knobsOn(), midiOn();
    TWBR = 12;
    wire(_BV(TWSTA));
    TWDR = 0xC0, wire(0);
    TCCR1B = _BV(CS11);   // 2 MHz
    uint16_t x = 23000, y = 10000, last = 0, period = 4000, amp = 0;
    int16_t low = 0;
    for (;;) {
        midi();
        // not A4 and A5: they are the wire
        if (!(ADCSRA & _BV(ADSC))) { knob[ADMUX & 7] = ADCH; ADMUX = _BV(REFS0) | _BV(ADLAR) | ((ADMUX + 1) & 3); ADCSRA |= _BV(ADSC); }
        if (played) { const uint32_t s = stepOf(now) >> 4; period = (uint16_t)(268435UL * 4 / s); }   // 2^24 / 31250 * 2e6 / 4 / 16
        else period = 120 + (uint16_t)(255 - knob[0]) * 16;
        uint16_t v;
        const uint8_t r = knob[1];
        switch (knob[2] >> 6) {
        case 0: {   // the logistic one: r x (1 - x), r from 2.9 to 4
            const uint32_t t = ((uint32_t)x * (uint16_t)(65535u - x)) >> 16;
            x = (uint16_t)((t * (47513UL + (uint16_t)r * 70)) >> 14);
            v = x;
            break;
        }
        case 1:   // a tent
            x = x < 32768u ? (uint16_t)(((uint32_t)x * (260 + r)) >> 8) : (uint16_t)(((uint32_t)(65535u - x) * (260 + r)) >> 8);
            v = x;
            break;
        case 2: { // two that turn each other
            x += (uint16_t)(((int32_t)(int16_t)y * (64 + r)) >> 9), y -= (uint16_t)(((int32_t)(int16_t)x * (64 + r)) >> 9);
            v = (uint16_t)(x ^ (y >> (8 - (r >> 5)))) + 32768u;
            break;
        }
        default:  // a register that eats itself
            for (uint8_t k = 0; k < 2; ++k) x = (uint16_t)(x << 1 | ((x >> 15 ^ x >> (r >> 5) ^ x >> 9) & 1));
            if (!x) x = 1;
            v = x;
            break;
        }
        amp = !played || down ? 255 : amp > 2 ? amp - 1 - (amp >> 6) : 0;
        int16_t s = (int16_t)(v >> 4) - 2048;
        low += ((int32_t)(s - low) * (256 - knob[3])) >> 8;
        value((uint16_t)(2048 + (((int32_t)low * amp) >> 8)));
        while ((uint16_t)(TCNT1 - last) < period) ;
        last += period;
        if ((uint16_t)(TCNT1 - last) > period) last = TCNT1;
    }
}
