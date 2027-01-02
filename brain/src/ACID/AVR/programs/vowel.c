// CHIP CHOIR: a voice as three sines that start anew with each beat of the throat, each at a place of the mouth. 9-bit PWM on D9,
// 31.25 kHz.
// A0 A-E-I-O-U  A1 HOW BIG A MOUTH  A2 VIBRATO  A3 BREATH  A4 GLIDE  A5 TENSE  A6 ATTACK
#include "board.h"

static int8_t sine[256];
static volatile phase_t inc;
static volatile uint16_t step[3];
static volatile uint8_t loud, breath, tense = 3;
static const uint8_t strong[3] = {127, 90, 60};
static volatile uint8_t ticks;

ISR(TIMER1_OVF_vect)
{
    static phase_t ph;
    static uint16_t f[3];
    static uint16_t a;
    const uint8_t was = ph >> 16;
    ph += inc;
    if ((uint8_t)(ph >> 16) < was) f[0] = f[1] = f[2] = 0, a = 0xFFFF;
    a -= (a >> 8) * tense >> 1;
    const uint8_t env = a >> 8;
    int16_t s = 0;
    f[0] += step[0], s += (sine[f[0] >> 8] * strong[0]) >> 7;
    f[1] += step[1], s += (sine[f[1] >> 8] * strong[1]) >> 7;
    f[2] += step[2], s += (sine[f[2] >> 8] * strong[2]) >> 7;
    s = (s >> 1) + ((int8_t)((int8_t)noise() * breath >> 8));
    if (s > 127) s = 127;
    if (s < -127) s = -127;
    s = (int8_t)s * env >> 8;
    OCR1A = 256 + (((int8_t)s * loud) >> 7);
    ++ticks;
}

static uint8_t held[8], count;
static void noteOn(uint8_t n, uint8_t v)
{
    (void)v;
    noteOff(n);
    if (count == 8) { for (uint8_t i = 1; i < 8; ++i) held[i - 1] = held[i]; --count; }
    held[count++] = n;
}
static void noteOff(uint8_t n)
{
    uint8_t k = 0;
    for (uint8_t i = 0; i < count; ++i) if (held[i] != n) held[k++] = held[i];
    count = k;
}

static const uint16_t mouths[6][3] PROGMEM = {{730, 1090, 2440}, {530, 1840, 2480}, {290, 2250, 3000}, {500, 850, 2410}, {310, 870, 2240}, {310, 870, 2240}};

int main(void)
{
    for (uint16_t i = 0; i < 256; ++i) sine[i] = sineAt((uint8_t)i);
    knobsOn(), midiOn();
    DDRB = _BV(1) | _BV(5);
    TCCR1A = _BV(COM1A1) | _BV(WGM11), TCCR1B = _BV(WGM12) | _BV(CS10), TIMSK1 = _BV(TOIE1);
    OCR1A = 256;
    sei();
    uint8_t was = 0, wob = 0;
    uint16_t amp = 0;
    uint32_t pitch = 0, to = 0;
    for (;;) {
        midi(), knobs();
        if ((uint8_t)(ticks - was) < 64) continue;
        was += 64, wob += 3;
        if (count) to = bent(stepOf(held[count - 1]), (int8_t)(bend + ((sineAt(wob) * (int16_t)knob[2]) >> 11)));
        if (amp < 256 || knob[4] < 4) pitch = to;
        else pitch += (((int32_t)to - (int32_t)pitch) * (int16_t)(260 - knob[4])) >> 11;
        if (count) { const uint16_t up = 65535u / (1 + (knob[6] >> 1)); amp = amp > 65535u - up ? 65535u : amp + up; }
        else amp -= (amp >> 5) + (amp > 0);
        const uint16_t where = (uint16_t)knob[0] * 4;   // from one vowel to the next
        const uint8_t v = where >> 8, in = (uint8_t)where;
        uint16_t f[3];
        for (uint8_t i = 0; i < 3; ++i) {
            const uint16_t a = pgm_read_word(&mouths[v][i]), b = pgm_read_word(&mouths[v + 1][i]);
            const uint32_t hz = a + (((int32_t)((int16_t)b - (int16_t)a) * in) >> 8);
            f[i] = (uint16_t)((hz * (400 + (uint16_t)knob[1] * 2)) >> 8);   // 65536 / 31250 is 2.1: 537 of 256ths, in the knob's middle
        }
        cli();
        inc = (phase_t)pitch, step[0] = f[0], step[1] = f[1], step[2] = f[2], loud = amp >> 8, breath = knob[3] >> 1, tense = 1 + (knob[5] >> 4);
        sei();
        PORTB = (PORTB & ~_BV(5)) | (count ? _BV(5) : 0);
    }
}
