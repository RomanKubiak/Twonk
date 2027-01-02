// POLY 4: four voices of two oscillators each, out of one table in RAM that A0 bends. 9-bit PWM on D9, 31.25 kHz.
// A0 WAVE  A1 DETUNE  A2 ATTACK  A3 DECAY  A4 SUSTAIN  A5 RELEASE  A6 VIBRATO  A7 OCTAVE of the second
#include "board.h"

static int8_t wave[256];
static volatile phase_t inc[8];
static phase_t ph[8];
static volatile uint8_t loud[4];
static volatile uint8_t ticks;

ISR(TIMER1_OVF_vect)   // the first oscillators in one turn, the second in the next: 15.6 kHz each, and the sum is always whole
{
    static uint8_t turn;
    static int16_t other;
    int16_t s = 0;
#define VOICE(k, v) ph[k] += inc[k]; s += (int8_t)((wave[(uint8_t)(ph[k] >> 16)] * loud[v]) >> 8);
    if (turn ^= 1) { VOICE(0, 0) VOICE(1, 1) VOICE(2, 2) VOICE(3, 3) }
    else { VOICE(4, 0) VOICE(5, 1) VOICE(6, 2) VOICE(7, 3) }
    int16_t o = (s + other) >> 1;   // one voice is a quarter of the swing: four at their loudest just touch the ends
    if (o > 255) o = 255;
    if (o < -255) o = -255;
    OCR1A = 256 + o;
    other = s;
    ++ticks;
}

static uint8_t note[4], stage[4], age[4];   // stage: 0 off, 1 up, 2 down to the sustain, 3 let go
static uint16_t level[4];

static void noteOn(uint8_t n, uint8_t v)
{
    (void)v;
    uint8_t to = 0, oldest = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        if (note[i] == n && stage[i]) { to = i; break; }
        const uint8_t a = stage[i] == 0 ? 255 : stage[i] == 3 ? 128 + (age[i] >> 1) : age[i] >> 1;
        if (a >= oldest) oldest = a, to = i;
    }
    for (uint8_t i = 0; i < 4; ++i) if (age[i] < 255) ++age[i];
    note[to] = n, stage[to] = 1, age[to] = 0;
}
static void noteOff(uint8_t n)
{
    for (uint8_t i = 0; i < 4; ++i) if (note[i] == n && stage[i]) stage[i] = 3;
}

static int8_t shape(uint8_t kind, uint8_t i)
{
    switch (kind) {
    case 0: return sineAt(i);
    case 1: return (int8_t)((sineAt(i) >> 1) + (sineAt(i * 2) >> 2) + (sineAt(i * 3) >> 3));
    case 2: return (int8_t)(i - 128);                    // saw
    case 3: return i < 128 ? 110 : -110;
    default: return i < 32 ? 120 : -40;                  // pulse
    }
}

int main(void)
{
    knobsOn(), midiOn();
    DDRB = _BV(1) | _BV(5);
    TCCR1A = _BV(COM1A1) | _BV(WGM11), TCCR1B = _BV(WGM12) | _BV(CS10), TIMSK1 = _BV(TOIE1);
    OCR1A = 256;
    sei();
    uint8_t at = 0, was = 0, wob = 0, slow = 0;
    for (;;) {
        midi(), knobs();
        const uint8_t k = knob[0], kind = k >> 6, in = (uint8_t)(k << 2);   // from one shape to the next
        const int8_t a = shape(kind, at), b = shape(kind + 1, at);
        wave[at] = (int8_t)(a + (((b - a) * (int16_t)in) >> 8));
        ++at;
        if ((uint8_t)(ticks - was) < 32) continue;   // a thousand times a second
        was += 32;
        for (uint8_t i = 0; i < 4; ++i) {
            uint16_t l = level[i];
            if (stage[i] == 1) {
                const uint16_t up = 65535u / (1 + (((uint16_t)knob[2] * knob[2]) >> 5));
                if (l > 65535u - up) l = 65535u, stage[i] = 2;
                else l += up;
            } else {
                const uint16_t to = stage[i] == 2 ? (uint16_t)knob[4] << 8 : 0;
                const uint8_t how = 255 - (stage[i] == 2 ? knob[3] : knob[5]);
                if (l > to) l -= (uint16_t)(((uint32_t)(l - to) * (1 + (((uint16_t)how * how) >> 7))) >> 15) + 1;
                if (stage[i] == 3 && l < 256) l = 0, stage[i] = 0;
            }
            level[i] = l, loud[i] = l >> 8;
        }
        const uint8_t i = slow++ & 3;   // the pitches, one voice at a time
        if (i == 0) wob += 9;
        const phase_t s = bent(stepOf(note[i]), (int8_t)(bend + ((sineAt(wob) * (int16_t)knob[6]) >> 11)));
        const phase_t two = knob[7] < 85 ? s : knob[7] < 170 ? s * 2 : s + (s >> 1);
        cli();
        inc[i] = s * 2, inc[i + 4] = two * 2 + (phase_t)(((uint32_t)(s >> 4) * knob[1]) >> 10);
        sei();
        PORTB = (PORTB & ~_BV(5)) | (stage[0] | stage[1] | stage[2] | stage[3] ? _BV(5) : 0);   // the board's lamp
    }
}
