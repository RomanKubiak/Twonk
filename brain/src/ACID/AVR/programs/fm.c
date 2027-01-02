// FM 14 BIT: one sine turns another, and two pins make one fine output: D9 the coarse half, D10 the fine one (a 3.9 k and a 499 k
// resistor, as Mozzi's HIFI mode has them). Timer 1 at 62.5 kHz; the samples by timer 2, 31.25 kHz.
// A0 RATIO  A1 DEPTH  A2 ITS DECAY  A3 FEEDBACK  A4 DECAY  A5 SUSTAIN  A6 FINE RATIO  A7 GLIDE
#include "board.h"

static int8_t sine[256];
static volatile phase_t incC, incM;
static volatile uint8_t depth, loud, back;
static volatile uint8_t ticks;

ISR(TIMER2_COMPA_vect)
{
    static phase_t c, m;
    static int8_t last;
    m += incM, c += incC;
    last = sine[(uint8_t)((uint8_t)(m >> 16) + (uint8_t)((last * back) >> 7))];
    const int16_t by = last * depth;                          // a turn and a bit, either way
    const int8_t x = sine[(uint8_t)((uint8_t)(c >> 16) + (uint8_t)(by >> 7))];
    const uint16_t out = (uint16_t)(x * loud + 0x8000) >> 1;  // 15 bits
    OCR1A = out >> 7, OCR1B = out & 127;
    ++ticks;
}

static uint8_t held[8], count, fresh, hard;
static void noteOn(uint8_t n, uint8_t v)
{
    noteOff(n);
    if (count == 8) { for (uint8_t i = 1; i < 8; ++i) held[i - 1] = held[i]; --count; }
    held[count++] = n, fresh = 1, hard = v;
}
static void noteOff(uint8_t n)
{
    uint8_t k = 0;
    for (uint8_t i = 0; i < count; ++i) if (held[i] != n) held[k++] = held[i];
    count = k;
}
static const uint8_t ratios[16] PROGMEM = {4, 8, 12, 16, 20, 24, 28, 32, 40, 44, 48, 56, 60, 72, 88, 112};   // eighths

int main(void)
{
    for (uint16_t i = 0; i < 256; ++i) sine[i] = sineAt((uint8_t)i);
    knobsOn(), midiOn();
    DDRB = _BV(1) | _BV(2) | _BV(5);
    TCCR1A = _BV(COM1A1) | _BV(COM1B1) | _BV(WGM10), TCCR1B = _BV(WGM12) | _BV(CS10);
    TCCR2A = _BV(WGM21), TCCR2B = _BV(CS21), OCR2A = 63, TIMSK2 = _BV(OCIE2A);
    sei();
    uint8_t was = 0;
    uint16_t a = 0, d = 0;
    uint32_t pitch = 0, to = 0;
    for (;;) {
        midi(), knobs();
        if ((uint8_t)(ticks - was) < 32) continue;
        was += 32;
        if (fresh) {
            fresh = 0;
            d = 65535u;
            a = 65535u;
        }
        const uint16_t floor = count ? (uint16_t)knob[5] << 8 : 0;
        const uint8_t fast = count ? (uint8_t)(255 - knob[4]) : 200;
        if (a > floor) a -= (uint16_t)(((uint32_t)(a - floor) * (2 + (((uint16_t)fast * fast) >> 8))) >> 14) + 1;
        d -= (uint16_t)(((uint32_t)d * (2 + ((uint8_t)(255 - knob[2]) >> 1))) >> 14);
        if (count) to = bent(stepOf(held[count - 1]), bend);
        if (knob[7] < 4 || pitch == 0) pitch = to;
        else pitch += (((int32_t)to - (int32_t)pitch) * (int16_t)(260 - knob[7])) >> 12;
        const uint32_t m = ((pitch * pgm_read_byte(&ratios[knob[0] >> 4])) >> 3) + ((pitch >> 8) * (knob[6] >> 1) >> 2);
        const uint8_t deep = (uint8_t)(((uint32_t)(d >> 8) * knob[1] * (128 + hard)) >> 16);
        static uint8_t smooth;
        const uint8_t aim = a >> 8;
        smooth = aim > smooth ? (aim - smooth > 48 ? smooth + 48 : aim) : smooth - aim > 24 ? smooth - 24 : aim;   // no click
        cli();
        incC = (phase_t)pitch, incM = (phase_t)m, depth = deep, back = knob[3] >> 2, loud = smooth;
        sei();
        PORTB = (PORTB & ~_BV(5)) | (count ? _BV(5) : 0);
    }
}
