// BYTEBEATS: twelve lines of arithmetic on a counter. 8-bit PWM on D6 (timer 0), the counter's own rate from timer 1.
// A0 WHICH  A1 RATE, 4 to 24 kHz  A2 P  A3 Q  A4 BITS LEFT OUT.  D2 held low: t stands still. D4 low: from the start
#include "board.h"

static volatile uint32_t t;
static volatile uint8_t which, p, q, mask = 255;
static void noteOn(uint8_t n, uint8_t v) { (void)n, (void)v; }
static void noteOff(uint8_t n) { (void)n; }

static uint8_t formula(uint32_t t)
{
    const uint16_t s = (uint16_t)t;
    switch (which) {
    case 0: return (uint8_t)(s * (uint8_t)(42 & (t >> 10)));
    case 1: return (uint8_t)(s * ((t >> 12 | t >> 8) & 63 & t >> 4));
    case 2: return (uint8_t)((s * 5 & t >> 7) | (s * 3 & t >> 10));
    case 3: return (uint8_t)(s * ((t >> 9 | t >> 13) & 15) & (p | 1));
    case 4: return (uint8_t)(s & t >> 8);
    case 5: return (uint8_t)(((s * (uint8_t)((t >> 12) & 7)) & 128) | ((s << 1) & (t >> 6) & 63));
    case 6: return (uint8_t)((t >> 6 | t | t >> (t >> 16 & 15)) * 10 + ((t >> 11) & 7));
    case 7: return (uint8_t)(s * ((s >> 5 | t >> 8) & (p >> 3)));
    case 8: return (uint8_t)((s * (uint8_t)("36364689"[t >> 13 & 7] & 15)) / 12 & 128) + (uint8_t)((((((t >> 12) ^ ((t >> 12) - 2)) % 11) * s) >> 2 | t >> 13) & 127);
    case 9: return (uint8_t)(s ^ (s * (1 + (t >> 11 & 3))) ^ (s >> (q >> 6)) * 3);
    case 10: return (uint8_t)((s * 9 & t >> 4) | (s * 5 & t >> 7) | (s * 3 & t >> 10)) - 1;
    default: return (uint8_t)((s >> (p >> 5)) * (s >> (3 + (q >> 6)) | t >> 9));
    }
}

ISR(TIMER1_COMPA_vect)
{
    if (!(PIND & _BV(2))) return;
    OCR0A = formula(t++) & mask;
}

int main(void)
{
    knobsOn(), midiOn();
    DDRD = _BV(6), PORTD = _BV(2) | _BV(4);
    TCCR0A = _BV(COM0A1) | _BV(WGM01) | _BV(WGM00), TCCR0B = _BV(CS00);
    TCCR1B = _BV(WGM12) | _BV(CS10), OCR1A = 2000, TIMSK1 = _BV(OCIE1A);
    sei();
    for (;;) {
        midi(), knobs();
        which = (uint8_t)(((uint16_t)knob[0] * 12) >> 8), p = knob[2], q = knob[3], mask = (uint8_t)(255 << (knob[4] >> 5));
        const uint16_t to = 4000 - (uint16_t)knob[1] * 13;
        cli(); OCR1A = to; if (TCNT1 > to) TCNT1 = 0; sei();
        if (!(PIND & _BV(4))) { cli(); t = 0; sei(); }
    }
}
