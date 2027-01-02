// PLUCK: three strings of memory, a noise going round in each. 12 bits into an MCP4921 on SPI (D10 selects it), 20 kHz.
// A0 DAMPING  A1 HARDNESS  A2 ITS OWN TUNE, from OFF  A3 TEMPO  A4 BODY
#include "board.h"

#define STRINGS 3
#define LONGEST 290   // 69 Hz; lower notes go up an octave
static int16_t line[STRINGS][LONGEST];
static volatile uint16_t length[STRINGS] = {100, 100, 100};
static volatile uint8_t part[STRINGS], keep = 250, body, going;
static volatile uint8_t ticks;

ISR(TIMER1_COMPA_vect)
{
    static uint16_t at[STRINGS], out = 2048;
    static int16_t box;
    PORTB &= ~_BV(2);                  // the sample of the last time, so that it leaves on the dot
    SPDR = 0x30 | (out >> 8);
    while (!(SPSR & _BV(SPIF))) ;
    SPDR = (uint8_t)out;
    int16_t sum = 0;
    for (uint8_t s = 0; s < STRINGS; ++s) {
        if (!(going & (1 << s))) continue;
        uint16_t i = at[s], n = i + 1;
        if (n >= length[s]) n = 0;
        int16_t* const l = line[s];
        const int16_t a = l[i], b = l[n];
        const int16_t y = a + (int16_t)(((int32_t)(b - a) * part[s]) >> 8);
        l[i] = (int16_t)(((int32_t)y * keep) >> 8) + (y >> 15 & 1);
        sum += y >> 2;
        at[s] = n;
    }
    box += (sum - box) >> 2;           // the wood
    int16_t y = ((sum - box) >> 2) + (int16_t)(((int32_t)box * (64 + body)) >> 9);
    if (y > 2047) y = 2047;
    if (y < -2047) y = -2047;
    out = 2048 + y;
    while (!(SPSR & _BV(SPIF))) ;
    PORTB |= _BV(2);
    ++ticks;
}

static uint8_t next, played;
static void noteOn(uint8_t n, uint8_t v)
{
    played = 1;
    while (n < 38) n += 12;
    const uint32_t s = stepOf(n);                                                       // at 31250; a turn in samples of 20 kHz, 8 more bits
    const uint32_t turn = ((uint32_t)(((uint64_t)20000 << 32) / 31250)) / s;
    uint16_t len = (uint16_t)(turn >> 8) + 1;            // what is read lies between two: part of the way to the next
    if (len >= LONGEST) len = LONGEST - 1;
    const uint8_t i = next;
    next = next == STRINGS - 1 ? 0 : next + 1;
    going &= ~(1 << i);
    const uint8_t soft = 7 - (knob[1] >> 5);
    int16_t x = 0;
    for (uint16_t k = 0; k < len; ++k) {
        for (uint8_t j = 0; j < 5; ++j) noise();
        const int16_t w = (int16_t)((int8_t)noise()) * v >> 1;
        x += (w - x) >> (soft >> 1);
        line[i][k] = x * 2;
    }
    cli(); length[i] = len, part[i] = 255 - (uint8_t)turn, going |= 1 << i; sei();
}
static void noteOff(uint8_t n) { (void)n; }

static const uint8_t tunes[4][16] PROGMEM = {
    {45, 57, 60, 64, 69, 64, 60, 57, 41, 53, 57, 60, 65, 60, 57, 53}, {50, 57, 62, 65, 69, 65, 62, 57, 48, 55, 60, 64, 67, 64, 60, 55},
    {40, 0, 52, 55, 0, 59, 64, 0, 43, 0, 55, 59, 0, 62, 67, 0}, {57, 0, 0, 64, 0, 0, 72, 71, 0, 67, 0, 64, 0, 60, 0, 0}};

int main(void)
{
    knobsOn(), midiOn();
    DDRB = _BV(2) | _BV(3) | _BV(5), PORTB = _BV(2);
    SPCR = _BV(SPE) | _BV(MSTR), SPSR = _BV(SPI2X);
    TCCR1B = _BV(WGM12) | _BV(CS10), OCR1A = 799, TIMSK1 = _BV(OCIE1A);
    sei();
    uint8_t was = 0, step = 0;
    uint16_t count = 0;
    for (;;) {
        midi(), knobs();
        keep = 255 - (uint8_t)(((uint16_t)knob[0] * knob[0]) >> 11), body = knob[4] >> 1;
        if ((uint8_t)(ticks - was) < 20) continue;
        was += 20;
        const uint8_t w = (uint8_t)(((uint16_t)knob[2] * 5) >> 8);
        if (w && ++count >= 520 - 2 * (uint16_t)knob[3] + (knob[3] >> 2)) {
            count = 0;
            const uint8_t n = pgm_read_byte(&tunes[w - 1][step]);
            step = (step + 1) & 15;
            if (n) noteOn(n, step & 3 ? 80 : 120);
        }
    }
}
