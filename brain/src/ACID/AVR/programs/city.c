// R-2R CITY: a whole port is the output, eight pins into a ladder of resistors (D0 the smallest step, D7 the largest), so it has no
// serial pin left: the pitch comes as a voltage on A7, five octaves to five volts, the gate on D8. Timer 1, 31.25 kHz.
// A0 RATE OF B  A1 RATE OF C  A2 HOW THEY MEET  A3 DICE  A4 DARK  A5 DECAY  A7 PITCH OF A
#include "board.h"

static volatile phase_t incA = 50000, incB = 30000, incC = 900;
static volatile uint8_t how, dice, dark = 255, loud = 255;
static volatile uint8_t ticks;
static void noteOn(uint8_t n, uint8_t v) { (void)n, (void)v; }
static void noteOff(uint8_t n) { (void)n; }

ISR(TIMER1_COMPA_vect)
{
    static phase_t a, b, c;
    static uint8_t rung, held;
    static int16_t low;
    const uint8_t was = b >> 16;
    a += incA, b += incB, c += incC;
    const uint8_t x = a >> 16, y = b >> 16, z = c >> 16;
    if (y < was) {   // B clocks a register that A, or the dice, feeds: its three last bits are a voltage
        const uint8_t in = (noise() < dice) ? (uint8_t)lfsr >> 7 : x >> 7;
        rung = (uint8_t)(rung << 1 | in), held = (uint8_t)(rung << 5);
    }
    int16_t o;
    switch (how) {
    case 0: o = (int16_t)(x >> 1) + (y >> 2) + (z >> 2); break;
    case 1: o = x ^ y; break;
    case 2: o = x & (y | z); break;
    case 3: o = (x & 128 ? 180 : 20) ^ held; break;
    case 4: o = (uint8_t)((x * (uint16_t)(held | 31)) >> 8) + (z >> 3); break;
    case 5: o = (uint8_t)(x + y) & (uint8_t)~z; break;
    case 6: o = x < (uint8_t)(held + (z >> 2)) ? 230 : 10; break;
    default: o = (uint8_t)(x * (rung | 1)); break;
    }
    low += ((o - (low >> 6)) * (int16_t)dark) >> 2;
    const int16_t s = (low >> 6) - 128;
    PORTD = (uint8_t)(128 + ((s * (int16_t)loud) >> 8));
    ++ticks;
}

int main(void)
{
    DDRD = 255, PORTD = 128;
    DDRB = _BV(5), PORTB = _BV(0);
    knobsOn();
    TCCR1B = _BV(WGM12) | _BV(CS10), OCR1A = 511, TIMSK1 = _BV(OCIE1A);
    sei();
    uint8_t was = 0;
    uint16_t env = 65535u;
    for (;;) {
        // A7 with all its ten bits: seventeen to the semitone
        static uint16_t volts;
        if (!(ADCSRA & _BV(ADSC)) && (ADMUX & 7) == 7) volts = ADCW >> 6;
        knobs();
        if ((uint8_t)(ticks - was) < 32) continue;
        was += 32;
        const uint16_t n = (uint16_t)(((uint32_t)volts * 240 + 512) >> 10);   // quarter semitones
        const phase_t s = stepOf(24 + (n >> 2)), t = stepOf(25 + (n >> 2));
        if (PINB & _BV(0)) env = 65535u;
        else env -= (uint16_t)(((uint32_t)env * (1 + ((uint8_t)(255 - knob[5]) >> 1))) >> 13);
        const phase_t b = (phase_t)((uint32_t)(64 + (knob[0] & 63)) << (knob[0] >> 6) * 2) * 24, c = (phase_t)((uint32_t)(64 + (knob[1] & 63)) << (knob[1] >> 6) * 2);
        cli();
        incA = s + (phase_t)(((uint32_t)(t - s) * (n & 3)) >> 2), incB = b, incC = c;
        how = knob[2] >> 5, dice = knob[3], dark = 65 - (knob[4] >> 2), loud = env >> 8;
        sei();
        PORTB = _BV(0) | (env > 30000 ? _BV(5) : 0);
    }
}
