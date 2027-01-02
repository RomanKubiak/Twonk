// What the programs share: the eight knobs on A0-A7, MIDI on the serial pin (31250 baud, D0), notes as phase steps.
#pragma once
#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include <stdint.h>

typedef __uint24 phase_t;

// --- the knobs: one after the other, a little each time it is called ---
static uint8_t knob[8];
static inline void knobsOn(void)
{
    ADMUX = _BV(REFS0) | _BV(ADLAR);
    ADCSRA = _BV(ADEN) | _BV(ADSC) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
}
static inline void knobs(void)
{
    if (ADCSRA & _BV(ADSC)) return;
    knob[ADMUX & 7] = ADCH;
    ADMUX = _BV(REFS0) | _BV(ADLAR) | ((ADMUX + 1) & 7);
    ADCSRA |= _BV(ADSC);
}

// --- MIDI ---
static void noteOn(uint8_t note, uint8_t velocity);
static void noteOff(uint8_t note);
static int8_t bend;   // -64 .. 63
static inline void midiOn(void) { UBRR0 = F_CPU / 16 / 31250 - 1, UCSR0B = _BV(RXEN0); }
static inline void midi(void)
{
    static uint8_t status, first, have;
    if (!(UCSR0A & _BV(RXC0))) return;
    const uint8_t b = UDR0;
    if (b >= 0xF8) return;
    if (b & 0x80) { status = b, have = 0; return; }
    if (!have) { first = b, have = 1; return; }
    have = 0;
    switch (status & 0xF0) {
    case 0x90: if (b) { noteOn(first, b); break; }   // fall through
    case 0x80: noteOff(first); break;
    case 0xE0: bend = (int8_t)(b - 64); break;
    case 0xB0: if (first == 123 || first == 120) for (uint8_t n = 0; n < 128; ++n) noteOff(n); break;
    default: break;
    }
}

// --- notes: 2^24 is a whole turn. C8 to B8 at 31250 samples a second ---
static const uint32_t topOctave[13] PROGMEM = {2247338, 2380971, 2522550, 2672547, 2831463, 2999829, 3178207, 3367191, 3567413, 3779541, 4004283, 4242388, 4494676};
static inline phase_t stepOf(uint8_t note)
{
    uint8_t octave = 0;
    while (note >= 12) note -= 12, ++octave;
    uint32_t s = pgm_read_dword(&topOctave[note]);
    if (octave > 9) octave = 9;
    return (phase_t)(s >> (9 - octave));
}
// ... with the bend, two semitones either way, and @p cents128 of a 128th of 4 semitones
static inline phase_t bent(phase_t s, int8_t by) { return s + (phase_t)(((int32_t)(s >> 4) * by) >> 5); }

// --- a sine, near enough: a parabola for each half ---
static inline int8_t sineAt(uint8_t i)
{
    const uint8_t x = i & 127;
    const uint8_t y = (uint8_t)(((uint16_t)x * (128 - x)) >> 5);   // 0 .. 128
    const int8_t v = y > 127 ? 127 : (int8_t)y;
    return i & 128 ? (int8_t)-v : v;
}

static uint16_t lfsr = 0xACE1;
static inline uint8_t noise(void)
{
    const uint8_t low = lfsr & 1;
    lfsr >>= 1;
    if (low) lfsr ^= 0xB400;
    return (uint8_t)lfsr;
}
