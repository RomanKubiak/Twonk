// GRAINS: two triangles that start again and again, dying each time; how often is the note. 8-bit PWM on D3 (timer 2), 31.25 kHz.
// A0 NOTE, while nobody plays  A1 GRAIN 1  A2 ITS DECAY  A3 GRAIN 2  A4 ITS DECAY  A5 FOLD  A6 WOBBLE
#include "board.h"

static volatile phase_t sync = 60000;
static volatile uint16_t step1 = 900, step2 = 1500;
static volatile uint8_t die1 = 4, die2 = 4, fold, loud = 255;
static volatile uint8_t ticks;

ISR(TIMER1_COMPA_vect)
{
    static phase_t s;
    static uint16_t p1, p2, a1, a2;
    static uint8_t turn;
    const uint8_t was = s >> 16;
    s += sync;
    if ((uint8_t)(s >> 16) < was) p1 = p2 = 0, a1 = a2 = 0x7FFF;
    p1 += step1, p2 += step2;
    uint8_t x = p1 >> 8, y = p2 >> 8;
    if (x & 128) x = ~x;
    if (y & 128) y = ~y;
    int16_t m = ((int8_t)(x - 64) * (uint8_t)(a1 >> 7)) >> 1;
    m += ((int8_t)(y - 64) * (uint8_t)(a2 >> 7)) >> 1;
    int8_t o = (int8_t)(m >> 8);                    // -64 .. 63
    o = (int8_t)(o * 2);
    if (fold) o = (int8_t)(o + ((o * (int16_t)fold) >> 5));   // over the edge and back in from the other
    OCR2B = (uint8_t)(128 + ((o * (int16_t)loud) >> 8));
    if ((turn = (turn + 1) & 3) == 0) a1 -= (a1 >> 8) * die1 >> 2, a2 -= (a2 >> 8) * die2 >> 2;
    ++ticks;
}

static uint8_t now, down, played;
static void noteOn(uint8_t n, uint8_t v) { (void)v, now = n, down = 1, played = 1; }
static void noteOff(uint8_t n) { if (n == now) down = 0; }

static const uint8_t scale[24] PROGMEM = {24, 27, 29, 31, 34, 36, 39, 41, 43, 46, 48, 51, 53, 55, 58, 60, 63, 65, 67, 70, 72, 75, 77, 79};

int main(void)
{
    knobsOn(), midiOn();
    DDRD = _BV(3), DDRB = _BV(5);
    TCCR2A = _BV(COM2B1) | _BV(WGM21) | _BV(WGM20), TCCR2B = _BV(CS20), OCR2B = 128;
    TCCR1B = _BV(WGM12) | _BV(CS10), OCR1A = 511, TIMSK1 = _BV(OCIE1A);
    sei();
    uint8_t was = 0, wob = 0, level = 255;
    for (;;) {
        midi(), knobs();
        if ((uint8_t)(ticks - was) < 64) continue;
        was += 64, wob += 3;
        const uint8_t n = played ? now : pgm_read_byte(&scale[((uint16_t)knob[0] * 24) >> 8]);
        const phase_t s = bent(stepOf(n), bend);
        const int16_t w = (sineAt(wob) * (int16_t)knob[6]) >> 7;
        const uint16_t one = 200 + (uint16_t)knob[1] * 24 + w, two = 200 + (uint16_t)knob[3] * 32 - w;
        level = !played || down ? 255 : level > 3 ? level - 3 : 0;
        cli();
        sync = s, step1 = one, step2 = two, die1 = 1 + (knob[2] >> 2), die2 = 1 + (knob[4] >> 2), fold = knob[5] >> 1, loud = level;
        sei();
        PORTB = down ? _BV(5) : 0;
    }
}
