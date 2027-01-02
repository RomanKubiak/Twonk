// ONE BIT: no timer, no converter, a pin that is high or low. Four notes as thin pulses, one pin for all, as the beepers of 1984
// did it. D8, looked after 50000 times a second.
// A0 WIDTH  A1 THINNING  A2 ITS OWN TUNE, from OFF  A3 TEMPO  A4 DETUNE
#include "board.h"

static volatile uint16_t inc[4];
static volatile uint8_t width[4];
static volatile uint8_t ticks;

ISR(TIMER1_COMPA_vect)
{
    static uint16_t ph[4];
    uint8_t high = 0;
#define VOICE(k) ph[k] += inc[k]; if ((uint8_t)(ph[k] >> 8) < width[k]) high = 1;
    VOICE(0) VOICE(1) VOICE(2) VOICE(3)
    PORTB = high;
    ++ticks;
}

static uint8_t note[4], on[4], next;
static uint16_t level[4];
static void noteOn(uint8_t n, uint8_t v)
{
    (void)v;
    uint8_t i = next;
    for (uint8_t k = 0; k < 4; ++k) if (!on[k] && level[k] < 2000) { i = k; break; }
    next = (i + 1) & 3;
    note[i] = n, on[i] = 1, level[i] = 65535u;
}
static void noteOff(uint8_t n) { for (uint8_t k = 0; k < 4; ++k) if (note[k] == n) on[k] = 0; }

static const uint8_t tunes[4][16] PROGMEM = {
    {36, 60, 63, 67, 36, 72, 67, 63, 32, 60, 63, 68, 34, 62, 65, 70}, {45, 57, 69, 57, 72, 57, 69, 57, 43, 55, 67, 55, 71, 55, 67, 55},
    {38, 74, 0, 74, 38, 72, 0, 69, 41, 77, 0, 77, 36, 76, 0, 72}, {33, 33, 69, 33, 33, 72, 33, 76, 29, 29, 69, 29, 31, 71, 31, 74}};

int main(void)
{
    knobsOn(), midiOn();
    DDRB = _BV(0);
    TCCR1B = _BV(WGM12) | _BV(CS10), OCR1A = 319, TIMSK1 = _BV(OCIE1A);
    sei();
    uint8_t was = 0, step = 0;
    uint16_t count = 0;
    for (;;) {
        midi(), knobs();
        if ((uint8_t)(ticks - was) < 50) continue;
        was += 50;
        for (uint8_t i = 0; i < 4; ++i) {
            level[i] -= (uint16_t)(((uint32_t)level[i] * (on[i] ? 1 + (knob[1] >> 2) : 300)) >> 14) + (level[i] ? 1 : 0);
            uint32_t s = (uint32_t)stepOf(note[i]) * 5 >> 11;   // 31250 / 50000 of it, in sixteen bits
            s += (s * knob[4] * i) >> 14;
            const uint8_t w = level[i] < 600 ? 0 : 1 + (uint8_t)(((uint32_t)level[i] * (2 + (knob[0] >> 2))) >> 16);
            cli(); inc[i] = (uint16_t)s, width[i] = w; sei();
        }
        const uint8_t w = (uint8_t)(((uint16_t)knob[2] * 5) >> 8);
        if (w && ++count >= (uint16_t)(300 - knob[3])) {
            count = 0;
            for (uint8_t k = 0; k < 4; ++k) on[k] = 0;
            const uint8_t n = pgm_read_byte(&tunes[w - 1][step]);
            step = (step + 1) & 15;
            if (n) noteOn(n, 100);
        }
    }
}
