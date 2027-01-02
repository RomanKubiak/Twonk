// DRUM CHIP: four drums made of arithmetic, and patterns of its own. 8-bit PWM on D11 (timer 2), 31.25 kHz.
// A0 TUNE  A1 DECAY  A2 PATTERN, from OFF  A3 SNAP  A4 TEMPO, until clock pulses come in on D2  A5 CRUSH
// MIDI: 36 the kick, 38 and 40 the snare, 42 and 44 the hat, 46 the open hat, 39 the clap, others a tom at their pitch
#include "board.h"

static volatile uint16_t kickStep, kickAmp, snareAmp, hatAmp, tomStep, tomAmp;
static volatile uint16_t kickFall = 40, snareFall = 60, hatFall = 200, tomFall = 40, tomLow, kickLow = 90;
static volatile uint8_t ticks, crush = 255, snap = 128;

static inline uint16_t dies(uint16_t a, uint16_t by) { const uint16_t d = (uint16_t)(((uint32_t)a * by) >> 16) + 1; return a > d ? a - d : 0; }

ISR(TIMER1_COMPA_vect)
{
    static uint16_t k, s, t;
    static uint8_t hiss, turn;
    const uint8_t n = noise();
    int16_t out = 0;
    k += kickStep, out += (sineAt(k >> 8) * (uint8_t)(kickAmp >> 8)) >> 7;
    if (snareAmp) { s += 400; out += ((int8_t)(n ^ (snap & (uint8_t)(s >> 8))) * (uint8_t)(snareAmp >> 8)) >> 9; out += (sineAt(s >> 8) * (uint8_t)(snareAmp >> 9)) >> 8; }
    if (hatAmp) { const int8_t h = (int8_t)((n >> 1) - (hiss >> 1)); out += (h * (uint8_t)(hatAmp >> 8)) >> 8; }
    hiss = n;
    if (tomAmp) t += tomStep, out += (sineAt(t >> 8) * (uint8_t)(tomAmp >> 8)) >> 8;
    if (out > 127) out = 127;
    if (out < -127) out = -127;
    OCR2A = (uint8_t)(128 + out) & crush;
    switch (++turn & 7) {   // what falls, falls one after the other
    case 0: kickAmp = dies(kickAmp, kickFall); break;
    case 1: kickStep = kickStep > kickLow ? kickStep - (((kickStep - kickLow) >> 5) + 1) : kickLow; break;
    case 2: snareAmp = dies(snareAmp, snareFall); break;
    case 3: hatAmp = dies(hatAmp, hatFall); break;
    case 4: tomAmp = dies(tomAmp, tomFall); break;
    case 5: tomStep = tomStep > tomLow ? tomStep - ((tomStep >> 8) + 1) : tomLow; break;
    default: break;
    }
    ++ticks;
}

static void hit(uint8_t what, uint8_t v)
{
    const uint16_t a = (uint16_t)v << 9, d = 255 - knob[1];
    cli();
    if (what == 0) kickAmp = a, kickStep = 1400 + (uint16_t)knob[3] * 12, kickFall = 20 + d * 2, kickLow = 60 + (knob[0] >> 1);
    else if (what == 1) snareAmp = a, snareFall = 90 + d * 3, snap = knob[3];
    else if (what == 2) hatAmp = a, hatFall = 700 + d * 8;
    else hatAmp = a, hatFall = 60 + d;
    sei();
}
static void noteOn(uint8_t n, uint8_t v)
{
    switch (n) {
    case 35: case 36: hit(0, v); return;
    case 38: case 40: case 39: hit(1, v); return;
    case 42: case 44: hit(2, v); return;
    case 46: hit(3, v); return;
    default: break;
    }
    const uint16_t s = (uint16_t)(stepOf(n) >> 8);
    cli();
    tomLow = s, tomStep = s + (s >> 1), tomAmp = (uint16_t)v << 9, tomFall = 20 + (uint8_t)(255 - knob[1]);
    sei();
}
static void noteOff(uint8_t n) { (void)n; }

static const uint16_t patterns[7][3] PROGMEM = {   // kick, snare, hat: the first step is the highest bit
    {0x8888, 0x0808, 0x2222}, {0x8A20, 0x0808, 0xAAAA}, {0x9228, 0x0809, 0xFFFF}, {0x8880, 0x0848, 0xBBBB}, {0xA0A4, 0x0908, 0xEEEE}, {0x8146, 0x4812, 0xDADA}, {0xC8C2, 0x1248, 0x7777}};

static uint8_t step;
static void next(void)
{
    const uint8_t w = (uint8_t)(((uint16_t)knob[2] * 8) >> 8);
    if (w) {
        const uint16_t bit = 0x8000 >> step;
        if (pgm_read_word(&patterns[w - 1][0]) & bit) hit(0, 120);
        if (pgm_read_word(&patterns[w - 1][1]) & bit) hit(1, 110);
        if (pgm_read_word(&patterns[w - 1][2]) & bit) hit((step & 7) == 6 ? 3 : 2, step & 1 ? 50 : 80);
    }
    step = (step + 1) & 15;
}

int main(void)
{
    knobsOn(), midiOn();
    DDRB = _BV(3) | _BV(5), PORTD = _BV(2);
    TCCR2A = _BV(COM2A1) | _BV(WGM21) | _BV(WGM20), TCCR2B = _BV(CS20), OCR2A = 128;
    TCCR1B = _BV(WGM12) | _BV(CS10), OCR1A = 511, TIMSK1 = _BV(OCIE1A);
    sei();
    uint8_t was = 0, pin = 1;
    uint16_t since = 60000u, count = 0;
    for (;;) {
        midi(), knobs();
        const uint8_t high = (PIND & _BV(2)) != 0;
        if (high && !pin) {
            if (since > 2000) step = 0;   // after a rest: from the first step
            since = 0, next(), count = 0;
        }
        pin = high;
        crush = (uint8_t)(255 << (knob[5] >> 5));
        if ((uint8_t)(ticks - was) < 32) continue;
        was += 32;
        if (since < 60000u) ++since;
        if (since > 2000 && ++count >= (uint16_t)(400 - knob[4] - (knob[4] >> 2))) count = 0, next();
        PORTB = (PORTB & ~_BV(5)) | (kickAmp > 9000 ? _BV(5) : 0);
    }
}
