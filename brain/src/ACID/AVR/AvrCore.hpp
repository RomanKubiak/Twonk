#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/// @file AvrCore.hpp
/// @brief An ATmega328P (the chip of an Arduino Uno or Nano) in software, quick enough to be played: its instructions, timers, pins,
///        converter and serial ports, with what its pins do turned into sound.

namespace avr {

/// @brief A sound made of steps, each at its exact moment between two samples, with nothing over the half of the rate in it: a
///        62.5 kHz pulse wave leaves only its average behind, as behind a resistor and a capacitor, and no whistle.
class Steps {
public:
    static constexpr int taps = 24, phases = 64, room = 256;   ///< samples a step is spread over; its places between two; samples at once, at most
    Steps();
    void clear();
    /// @brief The left level moves by @p l and the right by @p r, @p at samples from the last @ref take on (0 .. room - 1).
    void add(double at, float l, float r);
    /// @brief The next @p n samples; the steps have to be in by then. Late by half of @ref taps.
    void take(float* left, float* right, int n);

private:
    std::array<std::array<float, taps>, phases + 1> shape{};   ///< a step's impulse, by its place between two samples
    std::array<std::array<float, room + taps + 1>, 2> ahead{};
    std::array<float, 2> level{};
};

/// @brief Where the sound comes from: the pins by their Arduino numbers, then the two converters.
enum Source : int { d0 = 0, d3 = 3, d5 = 5, d6 = 6, d8 = 8, d9 = 9, d10 = 10, d11 = 11, d13 = 13, a0 = 14, pins = 20, spiA = pins, spiB, i2c, sources };

/// @brief The chip. Everything happens in @ref run, on one thread; nothing in it waits or allocates.
///
/// - Instructions are decoded once, at @ref load, and take the cycles of the data sheet.
/// - Timers are not counted tick by tick: they are brought up to date when somebody looks, when an interrupt is due and at the end
///   of a run, and the edges they made meanwhile are put at their own times.
/// - Not there: the bootloader's self-programming, input capture, the analogue comparator, external clocks, the slave sides of SPI and
///   TWI, the fuses. Sleep is always the light one.
class Core {
public:
    static constexpr unsigned flashBytes = 32768, ramStart = 0x100, ramEnd = 0x8FF;
    static constexpr std::uint64_t never = ~std::uint64_t{0};

    Core();
    /// @brief A program from address 0 on (what is over @ref flashBytes is left out), and @ref reset.
    void load(const std::uint8_t* image, std::size_t bytes);
    void reset();   ///< as its button. The RAM keeps what it has
    /// @brief Run until cycle @p until, give or take an instruction.
    void run(std::uint64_t until);
    std::uint64_t now() const { return cycle; }   ///< cycles ever: a reset does not start them over

    // --- what is wired to it ---
    /// @brief How much of each @ref Source is heard, left and right; 1 is its whole swing.
    void wire(const std::array<float, sources>& left, const std::array<float, sources>& right);
    /// @brief The sound's clock for what comes: cycle @ref now is @p offset samples after the last Steps::take, a cycle is @p perCycle.
    void timeIs(double offset, double perCycle) { zero = cycle, zeroAt = offset, per = perCycle; }
    Steps sound;
    void analog(int channel, int value);      ///< A0 .. A7: 0 .. 1023
    /// @brief What holds digital pin @p pin (0 .. 19) from outside: -1 nothing (then its pull-up, or low), 0 or 1.
    void hold(int pin, int level);
    bool serialIn(std::uint8_t byte);         ///< a byte for RX, sent as fast as the program listens. @return false: 256 wait already, or it does not listen
    void serialClear() { rxTail = rxHead; }   ///< forget what waits
    bool listens() const { return (ucsrb & 0x10) != 0; }   ///< its serial receiver is on
    unsigned serialOut(char* to, unsigned most);   ///< what it wrote to TX since the last time
    void flip(unsigned where, unsigned bit) { m[ramStart + where % (ramEnd + 1 - ramStart)] ^= static_cast<std::uint8_t>(1u << (bit & 7)); }   ///< a bit of its RAM turned over

    // --- what it does ---
    const std::uint8_t* ram() const { return m.get() + ramStart; }   ///< 2048 bytes
    unsigned pc() const { return pcNow; }     ///< in words
    unsigned stack() const { return sp; }
    bool isOutput(int pin) const { return (ddr[portOf(pin)] >> bitOf(pin) & 1) != 0; }
    float shown(int pin) const;               ///< how bright a lamp on a pin would be, 0..1
    bool pulses(int pin) const;               ///< a timer drives it
    std::array<std::uint32_t, sources> moves{};   ///< how often a pin's level or a pulse width was set to something else; how often a converter took a value, the same one too
    std::uint32_t resets = 0;                 ///< by its watchdog

    /// @brief For the tests: the registers and flags as they stand. @{
    std::uint8_t reg(int r) const { return m[static_cast<std::size_t>(r)]; }
    void setReg(int r, std::uint8_t v) { m[static_cast<std::size_t>(r)] = v; }
    std::uint8_t sreg() const;
    void setSreg(std::uint8_t v);
    void setPc(unsigned p) { pcNow = p; }
    std::uint8_t peek(unsigned address) { return read(static_cast<std::uint16_t>(address)); }
    void poke(unsigned address, std::uint8_t v) { write(static_cast<std::uint16_t>(address), v); }
    void step();   ///< one instruction, no interrupts
    /// @}

private:
    struct Op { std::uint8_t what, d, r, len; std::uint16_t k; };
    struct Timer {
        int index = 0;
        std::uint16_t max = 255, count = 0, icr = 0;
        std::array<std::uint16_t, 2> ocr{}, live{};   ///< as written; as compared with
        std::uint8_t a = 0, b = 0, mask = 0, flags = 0, shift = 0;
        bool running = false, dual = false, pwm = false, down = false, atBottom = false, toggles = false;
        int top = 0;                                  ///< 0: @ref max; 1: OCRA; 2: ICR; else itself
        std::uint64_t tick = 0;                       ///< counted up to here
        std::array<bool, 2> out{};
        unsigned limit() const { return top == 0 ? max : top == 1 ? live[0] : top == 2 ? icr : static_cast<unsigned>(top); }
        int com(int ch) const { return ch == 0 ? a >> 6 & 3 : a >> 4 & 3; }
    };
    static constexpr std::size_t portOf(int pin) { return pin < 8 ? 2 : pin < 14 ? 0 : 1; }   ///< B, C, D
    static constexpr int bitOf(int pin) { return pin < 8 ? pin : pin < 14 ? pin - 8 : pin - 14; }
    static constexpr int pinAt(std::size_t port, int bit) { return port == 2 ? bit : port == 0 ? (bit < 6 ? 8 + bit : -1) : bit < 6 ? 14 + bit : -1; }
    void decode();
    void execute();
    std::uint8_t read(std::uint16_t address);
    void write(std::uint16_t address, std::uint8_t v);
    void emit(int source, float level, std::uint64_t when);
    void refresh(int pin, std::uint64_t when);
    void setTimer(Timer& t);
    void advance(Timer& t, std::uint64_t to);
    void match(Timer& t, int ch, std::uint64_t when);
    void bottom(Timer& t, std::uint64_t when);
    void latch(Timer& t) { t.live = t.ocr; }
    std::uint64_t due(const Timer& t) const;
    std::uint8_t wants(const Timer& t) const;
    void settle();
    std::uint64_t next() const;
    int pending() const;
    void interrupt(int vector);
    void startAdc(bool first);
    void adcDone();
    void timerFlag(Timer& t, std::uint8_t bits);
    std::uint8_t pinsRead(std::size_t port) const;
    void spiByte(std::uint8_t b, std::uint64_t when);
    void twiStep();
    void twiData(std::uint8_t b);
    std::uint64_t byteTime() const { return std::uint64_t{(ucsra & 2) ? 8u : 16u} * ((ubrr & 0xFFFu) + 1u) * 10u; }
    std::uint64_t dogTime() const { return std::uint64_t{262144} << ((wdt & 7) | (wdt >> 2 & 8)); }

    std::unique_ptr<std::uint8_t[]> m;        ///< the data space: registers, ports, RAM; 64 KB so that no address is outside
    std::vector<std::uint8_t> flash;
    std::vector<Op> code;
    std::uint64_t cycle = 0, limit = 0;
    unsigned pcNow = 0;
    std::uint16_t sp = ramEnd;
    // the flags, kept as what they are made of: only a look at SREG puts them together
    std::uint8_t fC = 0, fZ = 1, fN = 0, fV = 0, fH = 0, fT = 0, fI = 0;
    bool oneMore = false, asleep = false;

    std::array<std::uint8_t, 3> port{}, ddr{};
    std::array<std::int8_t, 20> outside{};
    std::array<Timer, 3> timers;
    std::uint8_t temp = 0;
    std::uint8_t pcFlags = 0, intFlags = 0;
    std::array<float, sources> level{}, heardL{}, heardR{};
    std::uint64_t zero = 0;
    double zeroAt = 0.0, per = 0.0;

    std::array<std::uint16_t, 8> volts{};
    std::uint8_t adcsra = 0, adcsrb = 0, admux = 0, admuxHeld = 0;
    std::uint16_t adc = 0;
    std::uint64_t adcAt = never;
    bool adcWarm = false;

    std::uint8_t ucsra = 0x20, ucsrb = 0, ucsrc = 6;
    std::uint16_t ubrr = 0;
    std::array<std::uint8_t, 256> rx{};
    unsigned rxHead = 0, rxTail = 0;
    std::array<std::uint8_t, 2> fifo{};
    int fifoFill = 0;
    std::uint64_t rxAt = never, txAt = never;
    std::uint8_t txNow = 0, txNext = 0;
    bool txWaits = false;
    std::array<char, 256> said{};
    unsigned saidHead = 0, saidTail = 0;

    std::uint8_t spcr = 0, spsr = 0, spdr = 0;
    std::uint64_t spiAt = never;
    int spiCount = 0;
    std::uint8_t spiFirst = 0;

    std::uint8_t twcr = 0, twsr = 0xF8, twdr = 0xFF, twbr = 0;
    std::uint64_t twiAt = never;
    int twiState = 0, twiBytes = 0;           ///< 0 free, 1 started, 2 the converter listens, 3 nobody does
    bool twiFull = false;                     ///< the long form: three bytes a value
    std::uint8_t twiFirst = 0;

    std::array<std::uint8_t, 1024> eeprom{};
    std::uint16_t eear = 0;
    std::uint8_t eecr = 0, eedr = 0;
    std::uint8_t wdt = 0;
    std::uint64_t dogAt = never;
};

/// @brief Intel HEX text, or a plain image, as the bytes from address 0 on. Empty when it is neither; @p why then says so.
std::vector<std::uint8_t> image(const std::uint8_t* file, std::size_t size, std::string& why, bool hexOnly = false);

}  // namespace avr
