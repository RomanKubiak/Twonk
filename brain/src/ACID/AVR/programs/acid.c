// ACID BOX: a saw or a square through a two-pole filter that screams, in whole numbers. 9-bit PWM on D9, 31.25 kHz.
// A0 CUTOFF  A1 RESONANCE  A2 ENVELOPE  A3 DECAY  A4 SAW-SQUARE  A5 GLIDE  A6 DRIVE  A7 SUB
#include "board.h"

static volatile phase_t inc;
static phase_t ph;
static volatile uint8_t f = 20, damp = 128, loud, square, sub, drive;
static volatile uint8_t ticks;

static inline int16_t times(int16_t a, uint8_t b) { return (int16_t)(((int32_t)a * b) >> 8); }

ISR(TIMER1_OVF_vect)
{
    static int16_t low, band;
    static uint8_t half;
    const uint8_t was = ph >> 16;
    ph += inc;
    const uint8_t p = ph >> 16;
    if (p < was) half ^= 1;
    int16_t x = square ? (p < 128 ? 90 : -90) : (int8_t)(p - 128);
    if (half) x += sub; else x -= sub;
    x = x * (16 + drive);                         // up to 48 times 217
    low += times(band, f);
    const int16_t high = (x >> 2) - low - times(band, damp);
    band += times(high, f);
    if (band > 9000) band = 9000;                 // it is a scream, not a crash
    if (band < -9000) band = -9000;
    int16_t y = times(low, loud) >> 4;
    if (y > 255) y = 255;
    if (y < -255) y = -255;
    OCR1A = 256 + y;
    ++ticks;
}

static uint8_t held[8], count;
static uint8_t fresh, accent;
static void noteOn(uint8_t n, uint8_t v)
{
    noteOff(n);
    if (count == 8) { for (uint8_t i = 1; i < 8; ++i) held[i - 1] = held[i]; --count; }
    if (count == 0) fresh = 1, accent = v > 110;
    held[count++] = n;
}
static void noteOff(uint8_t n)
{
    uint8_t k = 0;
    for (uint8_t i = 0; i < count; ++i) if (held[i] != n) held[k++] = held[i];
    count = k;
}

int main(void)
{
    knobsOn(), midiOn();
    DDRB = _BV(1) | _BV(5);
    TCCR1A = _BV(COM1A1) | _BV(WGM11), TCCR1B = _BV(WGM12) | _BV(CS10), TIMSK1 = _BV(TOIE1);
    OCR1A = 256;
    sei();
    uint8_t was = 0, amp = 0;
    uint16_t env = 0;
    uint32_t pitch = 200000, to = 200000;
    for (;;) {
        midi(), knobs();
        if ((uint8_t)(ticks - was) < 32) continue;
        was += 32;
        if (fresh) fresh = 0, env = 65535u;
        env -= (uint16_t)(((uint32_t)env * (2 + ((uint8_t)(255 - knob[3]) >> 1))) >> 13);
        if (count) to = bent(stepOf(held[count - 1]), bend);
        if (amp == 0 || knob[5] < 4) pitch = to;
        else pitch += (((int32_t)to - (int32_t)pitch) * (int16_t)(260 - knob[5])) >> 12;
        amp = count ? (amp > 215 ? 255 : amp + 40) : amp > 12 ? amp - 12 : 0;
        uint16_t c = knob[0] + (uint16_t)(((uint32_t)(env >> 8) * (accent ? 255 : knob[2])) >> 8);
        if (c > 245) c = 245;
        const uint8_t cut = (uint8_t)(((uint16_t)(32 + (c & 31)) << (c >> 5)) >> 5), q = knob[1];
        cli();
        inc = (phase_t)pitch, f = cut, damp = 255 - (q > 247 ? 247 : q), loud = amp, square = knob[4] > 127, sub = knob[7] >> 2, drive = knob[6] >> 3;
        sei();
        PORTB = (PORTB & ~_BV(5)) | (count ? _BV(5) : 0);
    }
}
