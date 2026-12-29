// The Ensoniq ESQ-1, the whole machine, running its own OS from the user's ROMs.
//
// After MAME's esq1 driver (R. Belmont, O. Galibert, F. Sanches; BSD-3-Clause), its ES5503
// "DOC" (R. Belmont, BSD-3-Clause), filter stage and 2x40 display; the 6809 is Valavan
// Manohararajah's core from vecx (GPL-3). The SCN2681 DUART is a small one written here,
// enough for what the OS asks of it: its timer, MIDI on channel A, the panel on channel B and
// the output port that banks the ROM.
//
// Timing: everything is counted in the 8 MHz master clock. The CPU runs at 2 MHz (4 master
// clocks a cycle), the DOC services one oscillator every 8, and a full scan of the enabled
// oscillators makes one 8-voice frame, which goes through the CEM3379 filters to stereo.
#include "ChipCommon.hpp"

extern "C" {
#include "e6809.h"
}

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <mutex>

/// @file ChipEsq1.cpp
/// @brief The Ensoniq ESQ-1, the whole machine; and the folders the machines use.

namespace chip {

namespace {
std::string romDir = "roms", dataDir = ".";
}
void setFolders(const std::string& roms, const std::string& data)
{
    romDir = roms;
    dataDir = data;
}
const std::string& romFolder() { return romDir; }
const std::string& dataFolder() { return dataDir; }

namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s32 = std::int32_t;

constexpr double masterClock = 8000000.0;

// =============================================================================================
// ES5503 DOC (MAME's es5503.cpp 3.1, without the device framework)
// =============================================================================================
class Doc {
public:
    static constexpr int channels = 8;
    const u8* rom = nullptr;   ///< 128 KB of wave memory
    bool irq = false;
    u8 adc = 0;
    s32 frame[channels] = {};  ///< the last full scan
    bool frameReady = false;

    Doc()
    {
        const auto conduct = [](double vol) { return std::pow(VOL_WIDTH * std::log1p(std::exp((vol - VOL_KNEE) / VOL_WIDTH)), VOL_POWER); };
        const double scale = (1.0 + VOL_LEAK) / conduct(255.0);
        volume[0] = 0;
        for (int v = 1; v < 256; v++) volume[v] = static_cast<s32>(std::lround(((conduct(v) * scale) - VOL_LEAK) * (255 << VOL_SHIFT)));
    }
    void reset(u64 now)
    {
        for (Osc& o : osc) drift(o), o.refresh = 0;
        slot = (now >> 3) + 1;
        oscsEnabled = 1;
        irqActive = false;
        presentSlot = 0;
        scan = IDLE_SCAN;
        idle = 1;
        scanOff = true;
        driftSlots = u64(masterClock / 8) * 3 / 2;
        std::fill(std::begin(mix), std::end(mix), 0);
        irq = false;
    }
    int enabled() const { return oscsEnabled; }
    void runTo(u64 clock)
    {
        const u64 target = clock >> 3;
        while (slot <= target) runSlot();
    }
    u8 read(u32 offset, u64 now)
    {
        runTo(now);
        if (offset < 0xe0) {
            const int o = offset & 0x1f;
            checkDrift(o);
            Osc& s = osc[o];
            switch (offset & 0xe0) {
            case 0: return s.freq & 0xff;
            case 0x20: return s.freq >> 8;
            case 0x40: return s.vol;
            case 0x60: return s.data;
            case 0x80: return (s.wavetblpointer >> 8) & 0xff;
            case 0xa0: return s.control;
            case 0xc0: return static_cast<u8>(0x80 | ((s.wavetblpointer & 0x10000) ? 0x40 : 0) | (s.wavetblsize << 3) | s.resolution);
            }
        }
        switch (offset) {
        case 0xe0: {
            u8 r = static_cast<u8>((rege0 << 1) | 0x41);
            if (irqActive) {
                if (presentSlot != slot - 1) {
                    osc[rege0].irqpend = 0;
                    irqActive = false;
                    irq = false;
                }
            } else {
                r |= 0x80;
            }
            return r;
        }
        case 0xe1: return static_cast<u8>(((oscsEnabled - 1) << 1) | 0xc1);
        case 0xe2: return adc;
        }
        return 0xff;
    }
    void write(u32 offset, u8 data, u64 now)
    {
        runTo(now);
        if (offset < 0xe0) {
            const int o = offset & 0x1f;
            checkDrift(o);
            Osc& s = osc[o];
            s.refresh = slot;
            switch (offset & 0xe0) {
            case 0: s.freq = static_cast<u16>((s.freq & 0xff00) | data); break;
            case 0x20: s.freq = static_cast<u16>((s.freq & 0x00ff) | (data << 8)); break;
            case 0x40: s.vol = data; break;
            case 0x80: s.wavetblpointer = (s.wavetblpointer & 0x10000) | (u32(data) << 8); break;
            case 0xa0: s.irqpend = 0, s.control = data; break;
            case 0xc0:
                s.wavetblpointer = (data & 0x40) ? (s.wavetblpointer | 0x10000) : (s.wavetblpointer & 0xffff);
                s.wavetblsize = (data >> 3) & 7;
                s.resolution = data & 7;
                break;
            }
        } else if (offset == 0xe1) {
            oscsEnabled = ((data >> 1) & 0x1f) + 1;
            idle = 0;
            scanOff = false;
        }
    }

private:
    static constexpr double VOL_KNEE = 22.1, VOL_WIDTH = 2.77, VOL_POWER = 1.104, VOL_LEAK = 0.0042;
    static constexpr int VOL_SHIFT = 8, IDLE_SCAN = 21;
    enum { MODE_FREE, MODE_ONESHOT, MODE_SYNCAM, MODE_SWAP };
    struct Osc {
        u16 freq = 0;
        u8 control = 0, vol = 0, data = 0;
        u32 wavetblpointer = 0;
        u8 wavetblsize = 0, resolution = 0;
        u32 accumulator = 0;
        u8 irqpend = 0, prevhalt = 0;
        u64 refresh = 0;
    };
    static constexpr u32 wavemasks[8] = {0x1ff00, 0x1fe00, 0x1fc00, 0x1f800, 0x1f000, 0x1e000, 0x1c000, 0x18000};
    static constexpr u32 accmasks[8] = {0xff, 0x1ff, 0x3ff, 0x7ff, 0xfff, 0x1fff, 0x3fff, 0x7fff};

    static void drift(Osc& o)
    {
        o.freq = 0xffff, o.control = 0xff, o.vol = 0xff, o.data = 0xff, o.wavetblpointer = 0x1ff00;
        o.wavetblsize = 7, o.resolution = 7, o.accumulator = 0xffffff, o.irqpend = 1, o.prevhalt = 1;
    }
    void checkDrift(int o)
    {
        if ((slot - osc[o].refresh) > driftSlots) drift(osc[o]), osc[o].refresh = slot;
    }
    void visit(int onum)
    {
        checkDrift(onum);
        Osc& o = osc[onum];
        Osc& partner = osc[onum ^ 1];
        const bool even = !(onum & 1);
        const bool wasHalted = o.control & 1;
        const int mode = (o.control >> 1) & 3;
        const int resshift = 9 + o.resolution - o.wavetblsize;
        const u32 top = 1U << (17 + o.resolution);
        const u32 wtptr = o.wavetblpointer & wavemasks[o.wavetblsize];
        const bool partnerSwapped = (partner.control & 1) && (((partner.control >> 1) & 3) == MODE_SWAP);
        o.refresh = slot;
        if (o.prevhalt && (mode & 1)) o.accumulator = 0;
        o.prevhalt = wasHalted;
        bus = rom[(wtptr + ((o.accumulator >> resshift) & accmasks[o.wavetblsize])) & 0x1ffff];
        if (bus != 0) o.data = bus;
        bool ended = false;
        if (!wasHalted) {
            if (bus != 0) {
                const s32 data = static_cast<std::int8_t>(bus ^ 0x80);
                const int chan = (o.control >> 4) & (channels - 1);
                if (mode == MODE_SYNCAM && !even) {
                    if (onum < 31 && !(osc[onum + 1].control & 1)) osc[onum + 1].vol = bus;
                } else {
                    mix[chan] += data * volume[o.vol] * ((onum == oscsEnabled - 1) ? 3 : 1);
                }
            }
            o.accumulator = (o.accumulator & (top - 1)) + o.freq;
            if (bus == 0) {
                o.control |= 1;
                ended = true;
            } else if (o.accumulator >= top) {
                o.accumulator &= top - 1;
                ended = true;
                switch (mode) {
                case MODE_ONESHOT:
                    if (!even || !partnerSwapped) o.control |= 1;
                    break;
                case MODE_SYNCAM:
                    if (even) o.accumulator = 0, partner.accumulator = 0;
                    break;
                case MODE_SWAP: o.control |= 1; break;
                }
            }
        } else {
            ended = bus == 0;
            if (even && partnerSwapped && bus != 0) o.control &= ~1;
        }
        if (ended) {
            if (o.control & 0x08) o.irqpend = 1;
            if (even && mode == MODE_SWAP && (o.control & 1)) partner.control &= ~1;
        }
        if (o.irqpend && !irqActive) {
            rege0 = static_cast<u8>(onum);
            irqActive = true;
            presentSlot = slot;
            irq = true;
        }
    }
    void endRound()
    {
        std::copy_n(mix, channels, frame);
        std::fill_n(mix, channels, 0);
        frameReady = true;
    }
    void runSlot()
    {
        if (scanOff) {
        } else if (idle == 2) {
            idle = 0;
            scan = 0;
            endRound();
            visit(scan);
        } else if (idle == 1) {
            idle = 2;
            scan = IDLE_SCAN + 1;
        } else if (scan == oscsEnabled - 1) {
            idle = 1;
            scan = IDLE_SCAN;
        } else {
            scan = (scan + 1) & 0x1f;
            if (scan == 0) endRound();
            visit(scan);
        }
        slot++;
    }

    Osc osc[32];
    int oscsEnabled = 1;
    u8 rege0 = 0;
    bool irqActive = false;
    u64 presentSlot = 0, slot = 0, driftSlots = 0;
    u8 scan = IDLE_SCAN, idle = 1;
    bool scanOff = true;
    u8 bus = 0;
    s32 volume[256];
    s32 mix[channels] = {};
};

// =============================================================================================
// SCN2681 DUART: two serial channels without the bit timing, the counter/timer, the ports
// =============================================================================================
class Duart {
public:
    struct Channel {
        u8 mr1 = 0, mr2 = 0;
        int mrPtr = 0;
        bool rxOn = false, txOn = false, overrun = false;
        u8 fifo[3] = {};
        int count = 0;
        bool holdFull = false, shiftBusy = false;
        u8 hold = 0, shift = 0;
        u64 shiftEnd = 0;
        u64 charTicks = 2560;   ///< master clocks a character takes
        bool txReady() const { return !holdFull; }
        u8 status() const
        {
            return static_cast<u8>((count > 0) | ((count == 3) << 1) | ((txOn && txReady()) << 2) | ((!holdFull && !shiftBusy) << 3) | (overrun << 4));
        }
        bool push(u8 b)
        {
            if (count >= 3) return overrun = true, false;
            fifo[count++] = b;
            return true;
        }
    };
    Channel a, b;
    u8 imr = 0, isrCounter = 0, acr = 0, opr = 0, opcr = 0;
    u16 ctr = 0;
    bool timerOn = false, half = false;
    u64 timerEnd = 0;
    // what the machine wires to it
    std::function<void(int, u8)> sent;        ///< a character left channel 0 (A) or 1 (B)
    std::function<void(u8)> outport;          ///< the output pins changed (they are ~OPR)

    void reset()
    {
        a = Channel{}, b = Channel{};
        a.charTicks = 2560;        // MIDI, 31250 baud
        b.charTicks = 1408;        // the panel, 62500 baud, 8N2
        imr = isrCounter = acr = opr = opcr = 0;
        ctr = 0;
        timerOn = half = false;
    }
    u8 isr() const
    {
        return static_cast<u8>(((a.txOn && a.txReady()) << 0) | ((((a.mr1 & 0x40) ? a.count == 3 : a.count > 0)) << 1) | (isrCounter << 3) |
                               ((b.txOn && b.txReady()) << 4) | ((((b.mr1 & 0x40) ? b.count == 3 : b.count > 0)) << 5));
    }
    bool irq() const { return (isr() & imr) != 0; }
    /// @brief The counter's input clock, in master clocks per count.
    double ticksPerCount() const
    {
        const double duart = 4000000.0;   // 8 MHz / 2
        const int src = (acr >> 4) & 3;
        if (acr & 0x40) return masterClock / (src == 3 ? duart / 16 : duart);
        if (src == 3) return masterClock / (duart / 16);
        if (src == 1 || src == 2) return masterClock / 31250.0;
        return masterClock / duart;
    }
    void startTimer(u64 now, u16 count)
    {
        timerOn = true;
        timerEnd = now + static_cast<u64>(std::max<u16>(count, 1) * ticksPerCount());
    }
    /// @brief Move on to @p now: characters sent, the counter.
    void run(u64 now)
    {
        for (Channel* c : {&a, &b}) {
            if (c->shiftBusy && now >= c->shiftEnd) {
                if (sent) sent(c == &a ? 0 : 1, c->shift);
                if (c->holdFull) {
                    c->shift = c->hold;
                    c->holdFull = false;
                    c->shiftEnd = now + c->charTicks;
                } else {
                    c->shiftBusy = false;
                }
            }
        }
        while (timerOn && now >= timerEnd) {
            if (acr & 0x40) {
                half = !half;
                if (!half) isrCounter = 1;
                timerEnd += static_cast<u64>(std::max<u16>(ctr, 1) * ticksPerCount());
            } else {
                isrCounter = 1;
                timerEnd += static_cast<u64>(0xffff * ticksPerCount());
            }
        }
    }
    u8 read(int offset, u64 now)
    {
        run(now);
        switch (offset & 0xf) {
        case 0x0: return readMr(a);
        case 0x1: return a.status();
        case 0x3: return pop(a);
        case 0x4: return 0;   // IPCR
        case 0x5: return isr();
        case 0x6:
        case 0x7: {
            const u64 left = timerOn && timerEnd > now ? static_cast<u64>((timerEnd - now) / ticksPerCount()) : 0;
            return static_cast<u8>((offset & 0xf) == 6 ? left >> 8 : left & 0xff);
        }
        case 0x8: return readMr(b);
        case 0x9: return b.status();
        case 0xa: return 0x61;
        case 0xb: return pop(b);
        case 0xd: return 0x80;   // inputs: no tape, no cartridges
        case 0xe:                // start counter
            if (acr & 0x40) half = false;
            startTimer(now, ctr);
            return 0xff;
        case 0xf:                // stop counter
            if (!(acr & 0x40)) timerOn = false;
            isrCounter = 0;
            return 0xff;
        }
        return 0xff;
    }
    void write(int offset, u8 data, u64 now)
    {
        run(now);
        static const bool debug = std::getenv("TWONK_DUART_DEBUG") != nullptr;
        if (debug && ((offset & 0xf) == 4 || (offset & 0xf) == 5 || (offset & 0xf) == 6 || (offset & 0xf) == 7))
            std::fprintf(stderr, "duart w %x = %02x at %.4f s\n", offset & 0xf, data, now / masterClock);
        switch (offset & 0xf) {
        case 0x0: writeMr(a, data); break;
        case 0x2: command(a, data); break;
        case 0x3: transmit(a, data, now); break;
        case 0x4: {
            const u8 old = acr;
            acr = data;
            if ((old ^ data) & 0x40) {
                if (data & 0x40) half = false, startTimer(now, ctr);
                else timerOn = false;
            }
            break;
        }
        case 0x5: imr = data; break;
        case 0x6: ctr = static_cast<u16>((ctr & 0x00ff) | (data << 8)); break;
        case 0x7: ctr = static_cast<u16>((ctr & 0xff00) | data); break;
        case 0x8: writeMr(b, data); break;
        case 0xa: command(b, data); break;
        case 0xb: transmit(b, data, now); break;
        case 0xd: opcr = data; break;
        case 0xe: opr |= data; if (outport) outport(static_cast<u8>(opr ^ 0xff)); break;
        case 0xf: opr &= ~data; if (outport) outport(static_cast<u8>(opr ^ 0xff)); break;
        default: break;   // CSR: the baud rates are fixed here
        }
    }
    /// @brief The next time something happens on its own (a character done, the counter).
    u64 nextEvent() const
    {
        u64 t = ~u64(0);
        if (a.shiftBusy) t = std::min(t, a.shiftEnd);
        if (b.shiftBusy) t = std::min(t, b.shiftEnd);
        if (timerOn) t = std::min(t, timerEnd);
        return t;
    }

private:
    static u8 readMr(Channel& c)
    {
        const u8 r = c.mrPtr ? c.mr2 : c.mr1;
        c.mrPtr = 1;
        return r;
    }
    static void writeMr(Channel& c, u8 d)
    {
        (c.mrPtr ? c.mr2 : c.mr1) = d;
        c.mrPtr = 1;
    }
    static u8 pop(Channel& c)
    {
        if (c.count == 0) return 0;
        const u8 v = c.fifo[0];
        c.fifo[0] = c.fifo[1], c.fifo[1] = c.fifo[2];
        c.count--;
        return v;
    }
    static void command(Channel& c, u8 d)
    {
        if (d & 0x01) c.rxOn = true;
        if (d & 0x02) c.rxOn = false;
        if (d & 0x04) c.txOn = true;
        if (d & 0x08) c.txOn = false;
        switch ((d >> 4) & 7) {
        case 1: c.mrPtr = 0; break;
        case 2: c.rxOn = false, c.count = 0, c.overrun = false; break;
        case 3: c.txOn = false, c.holdFull = c.shiftBusy = false; break;
        case 4: c.overrun = false; break;
        default: break;
        }
    }
    static void transmit(Channel& c, u8 d, u64 now)
    {
        if (!c.txOn) return;
        if (!c.shiftBusy) {
            c.shift = d;
            c.shiftBusy = true;
            c.shiftEnd = now + c.charTicks;
        } else {
            c.hold = d;
            c.holdFull = true;
        }
    }
};

// =============================================================================================
// the 2x40 display (MAME's esq2x40, the commands the ESQ-1 uses)
// =============================================================================================
struct Display {
    char text[2][40];
    bool under[2][40] = {};
    int x = 0, y = 0, savedX = 0, savedY = 0;
    u8 last = 0;
    bool underlining = false;
    Display() { clear(); }
    void clear()
    {
        std::memset(text, ' ', sizeof text);
        std::memset(under, 0, sizeof under);
    }
    void right()
    {
        if (++x >= 40) x = 0, y = (y + 1) & 1;
    }
    void put(u8 d)
    {
        if (last == 0xfa) {   // underline d characters at the cursor
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 40; i++) under[j][i] = (j == y && i >= x && i < x + d);
            last = 0;
            return;
        }
        if (last == 0xff) {   // a light, and its state: not shown
            last = 0;
            return;
        }
        last = d;
        if (d >= 0x80 && d < 0xd0) {
            y = (d & 0x7f) >= 40 ? 1 : 0;
            x = (d & 0x7f) % 40;
        } else if (d >= 0xd0) {
            switch (d) {
            case 0xd1: case 0xe8: underlining = false; break;
            case 0xd2: case 0xd3: underlining = true; break;
            case 0xd4: right(); break;
            case 0xd5: if (--x < 0) x = 39, y = (y + 1) & 1; break;
            case 0xd6: case 0xfd: clear(); break;
            case 0xd9: under[y][x] = true; break;
            case 0xdb: under[y][x] = false; break;
            case 0xf5: savedX = x, savedY = y, underlining = false; break;
            case 0xf6: x = savedX, y = savedY; break;
            default: break;
            }
        } else if (d >= 0x20 && d <= 0x5f) {
            text[y][x] = static_cast<char>(d);
            under[y][x] = underlining;
            right();
        }
    }
};

// =============================================================================================
// the CEM3379 filter, VCA and pan of each voice (MAME's esq1_filters)
// =============================================================================================
struct Filter {
    u8 vca = 0, vpan = 0, vq = 0, vfc = 0;
    double amp = 0, lamp = 0, ramp = 0;
    double a[5]{}, b[5]{};
    double x[4]{}, y[4]{};
    void recalc(double fs)
    {
        const double vf = -150.4 + (83.6 + 150.4) * vfc / 255;
        const double r = 4.0 * vq / 255;
        const double g = std::min(6060 * std::exp(vf / 28.5), 0.9 * 3.141592653589793 * fs);   // below Nyquist
        const double zc = g / std::tan(g / 2 / fs);
        const double gzc = zc / g, gzc2 = gzc * gzc, gzc3 = gzc2 * gzc, gzc4 = gzc3 * gzc, r1 = 1 + r;
        a[0] = r1, a[1] = 4 * r1, a[2] = 6 * r1, a[3] = 4 * r1, a[4] = r1;
        b[0] = r1 + 4 * gzc + 6 * gzc2 + 4 * gzc3 + gzc4;
        b[1] = 4 * (r1 + 2 * gzc - 2 * gzc3 - gzc4);
        b[2] = 6 * (r1 - 2 * gzc2 + gzc4);
        b[3] = 4 * (r1 - 2 * gzc + 2 * gzc3 - gzc4);
        b[4] = r1 - 4 * gzc + 6 * gzc2 - 4 * gzc3 + gzc4;
        const double v = vca * (5.0 / 255.0);
        amp = v < 0.2 ? std::pow(10, -5 + 20 * v) : v * 0.1875 + 0.0625;
        // the pan: MAME's curve from 0 to 2.5 V (-100 dB .. -6 dB), mirrored above the centre
        // (MAME takes 2.5 - v there, a negative voltage, which silences the left channel as
        // soon as the pan is right of centre)
        const double vp = vpan * (5.0 / 255.0);
        const auto curve = [](double v) { return v < 1 ? std::pow(10, -5 + 3.5 * v) : v * 0.312 - 0.280; };
        if (vp <= 2.5) lamp = curve(vp), ramp = 1 - lamp;
        else ramp = curve(5.0 - vp), lamp = 1 - ramp;
    }
    double run(double in)
    {
        const double out = (in * a[0] + x[0] * a[1] + x[1] * a[2] + x[2] * a[3] + x[3] * a[4] - y[0] * b[1] - y[1] * b[2] - y[2] * b[3] - y[3] * b[4]) / b[0];
        x[3] = x[2], x[2] = x[1], x[1] = x[0], x[0] = in;
        y[3] = y[2], y[2] = y[1], y[1] = y[0], y[0] = out;
        return std::isfinite(out) ? out : (std::fill(std::begin(y), std::end(y), 0.0), 0.0);
    }
};

// =============================================================================================
// the machine
// =============================================================================================
const char* const osNames[] = {"3.5", "2.2", "2.0", "1.7"};
const char* const osFiles[4][2] = {{"3p5lo.bin", "3p5hi.bin"}, {"2p2lo.bin", "2p2hi.bin"}, {"2p0lo.bin", "2p0hi.bin"}, {"1p7lo.bin", "1p7hi.bin"}};
enum EsqP { esqOs, esqProgram, esqParamCount };

const std::vector<ParamSpec>& esqSpecs()
{
    static const std::vector<ParamSpec> s = {{"os", "OS ROM", "MACHINE", 0, 3, 0, osNames}, {"program", "PROGRAM", "MACHINE", 1, 40, 1}};
    return s;
}

class Esq1;
Esq1* running = nullptr;   // the 6809 core is one, with global state: one ESQ-1 at a time

class Esq1 : public Chip {
public:
    Esq1() : v(defaults(esqSpecs()))
    {
        std::lock_guard<std::mutex> guard(ownerLock());
        if (running) {
            message("ONLY ONE ESQ-1 CAN RUN AT A TIME");
            return;
        }
        if (!loadRoms()) return;
        loadMemory();
        std::copy_n(ram.begin() + programBase, programSnapshot.size(), programSnapshot.begin());
        running = this;
        owner = true;
        doc.rom = wave.data();
        duart.sent = [this](int chan, u8 d) { if (chan == 1) fromMachine(d); };
        duart.outport = [this](u8 d) { output(d); };
        boot();
    }
    ~Esq1() override
    {
        if (!owner) return;
        saveMemory();
        std::lock_guard<std::mutex> guard(ownerLock());
        running = nullptr;
    }
    int voices() const override { return 8; }
    void setRate(double r) override
    {
        rate = r;
        rs.configure(docRate(), r);
    }
    void setParam(int index, int value) override
    {
        if (index < 0 || index >= esqParamCount) return;
        const int before = v[static_cast<std::size_t>(index)];
        v[static_cast<std::size_t>(index)] = value;
        if (!owner || before == value) return;
        if (index == esqOs) {
            osSelected = value;
            rebootPending = true;
        } else if (index == esqProgram) {   // MIDI program change: banks of 10 in its INT memory
            midi.push_back(0xc0);
            midi.push_back(static_cast<u8>(std::clamp(value - 1, 0, 39)));
        }
    }
    void noteOn(int voice, int note, int velocity) override
    {
        if (voice < 0 || voice >= 8 || !owner) return;
        notes[static_cast<std::size_t>(voice)] = note;
        midi.push_back(0x90);
        midi.push_back(static_cast<u8>(std::clamp(note, 0, 127)));
        midi.push_back(static_cast<u8>(std::clamp(velocity, 1, 127)));
    }
    void noteOff(int voice) override
    {
        if (voice < 0 || voice >= 8 || !owner || notes[static_cast<std::size_t>(voice)] < 0) return;
        midi.push_back(0x80);
        midi.push_back(static_cast<u8>(notes[static_cast<std::size_t>(voice)]));
        midi.push_back(0x40);
        notes[static_cast<std::size_t>(voice)] = -1;
    }
    void render(float* left, float* right, unsigned int frames) override
    {
        if (!owner) {
            std::fill(left, left + frames, 0.0f);
            std::fill(right, right + frames, 0.0f);
            return;
        }
        if (rebootPending) {
            rebootPending = false;
            std::copy(osRoms[static_cast<std::size_t>(osSelected)].begin(), osRoms[static_cast<std::size_t>(osSelected)].end(), osrom.begin());
            boot();
        }
        takeButtons();
        rs.run(left, right, frames, [this](float& l, float& r) { frame(l, r); });
    }
    bool panelText(PanelText& out) const override
    {
        std::lock_guard<std::mutex> guard(textLock);
        out = shown;
        return true;
    }
    void panelAnalog(int which, float value) override
    {
        if (which >= 0 && which < 3) analogIn[static_cast<std::size_t>(which)].store(static_cast<u8>(std::clamp(value, 0.0f, 1.0f) * 255.0f));
    }
    bool programs(std::vector<unsigned char>& out) const override
    {
        if (!owner) return false;
        std::lock_guard<std::mutex> guard(textLock);
        out.assign(programSnapshot.begin(), programSnapshot.end());
        return true;
    }
    void writePrograms(int first, const std::vector<unsigned char>& data, int select) override
    {
        std::lock_guard<std::mutex> guard(buttonLock);
        pendingWrites.push_back({first, data, select});
    }
    void sendMidi(const std::vector<unsigned char>& bytes) override
    {
        std::lock_guard<std::mutex> guard(buttonLock);
        incoming.insert(incoming.end(), bytes.begin(), bytes.end());
    }
    void panelButton(int code, bool down) override
    {
        std::lock_guard<std::mutex> guard(buttonLock);
        if (buttons.size() < 64) buttons.push_back({code, down});
    }

private:
    static std::mutex& ownerLock()
    {
        static std::mutex m;
        return m;
    }
    void message(const char* text)
    {
        std::lock_guard<std::mutex> guard(textLock);
        std::snprintf(shown.text[0], 41, "%-40.40s", text);
        std::snprintf(shown.text[1], 41, "%-40.40s", ("ROMS: " + romFolder() + "/esq1").c_str());
    }
    static bool readFile(const std::string& path, u8* to, std::size_t size)
    {
        std::ifstream f(path, std::ios::binary);
        return f && f.read(reinterpret_cast<char*>(to), static_cast<std::streamsize>(size)).gcount() == static_cast<std::streamsize>(size);
    }
    bool loadRoms()
    {
        const std::string dir = romFolder() + "/esq1/";
        wave.fill(0);
        if (!readFile(dir + "esq1wavlo.bin", wave.data(), 0x8000) || !readFile(dir + "esq1wavhi.bin", wave.data() + 0x8000, 0x8000)) {
            message("ESQ-1 WAVE ROMS MISSING");
            return false;
        }
        bool any = false;
        for (int i = 0; i < 4; ++i) {
            osRoms[static_cast<std::size_t>(i)].assign(0x10000, 0xff);
            const bool ok = readFile(dir + osFiles[i][0], osRoms[static_cast<std::size_t>(i)].data(), 0x8000) &&
                            readFile(dir + osFiles[i][1], osRoms[static_cast<std::size_t>(i)].data() + 0x8000, 0x8000);
            if (!ok) osRoms[static_cast<std::size_t>(i)].clear();
            any = any || ok;
        }
        if (!any) {
            message("ESQ-1 OS ROMS MISSING");
            return false;
        }
        osSelected = 0;
        while (osRoms[static_cast<std::size_t>(osSelected)].empty()) ++osSelected;
        std::copy(osRoms[static_cast<std::size_t>(osSelected)].begin(), osRoms[static_cast<std::size_t>(osSelected)].end(), osrom.begin());
        return true;
    }
    std::string memoryFile() const { return dataFolder() + "/esq1.nvram"; }
    /// @brief Its battery-backed memory: the 40 programs and the sequencer, kept between runs.
    void loadMemory()
    {
        std::ifstream f(memoryFile(), std::ios::binary);
        if (f) f.read(reinterpret_cast<char*>(ram.data()), ram.size()), f.read(reinterpret_cast<char*>(seqram.data()), seqram.size());
    }
    void saveMemory() const
    {
        std::ofstream f(memoryFile(), std::ios::binary);
        if (f) f.write(reinterpret_cast<const char*>(ram.data()), ram.size()), f.write(reinterpret_cast<const char*>(seqram.data()), seqram.size());
    }
    void boot()
    {
        clock = 0;
        bank = 0;
        adcTarget = 0;
        duart.reset();
        doc.reset(clock);
        for (Filter& f : filters) f = Filter{}, f.recalc(docRate());
        display = Display{};
        panelOut.clear();
        midi.clear();
        notes.fill(-1);
        lastMidi = lastPanel = 0;
        expectCalibration = false;
        e6809_read8 = [](unsigned a) -> unsigned char { return running->read(static_cast<u16>(a)); };
        e6809_write8 = [](unsigned a, unsigned char d) { running->write(static_cast<u16>(a), d); };
        e6809_reset();
        filterRate = docRate();
        rs.configure(filterRate, rate > 0 ? rate : 48000.0);
    }
    double docRate() const { return masterClock / 8.0 / (doc.enabled() + 2); }

    u8 read(u16 a)
    {
        if (a < 0x2000) return ram[a];
        if (a < 0x4000) return 0;   // no cartridge
        if (a < 0x6000) return seqram[a - 0x4000];
        if (a < 0x6400) return doc.read(a - 0x6000, clock);
        if (a < 0x6410) return duart.read(a - 0x6400, clock);
        if (a < 0x7000) return 0;
        if (a < 0x8000) return osrom[bank * 0x1000 + (a - 0x7000)];
        return osrom[a];
    }
    void write(u16 a, u8 d)
    {
        if (a < 0x2000) ram[a] = d;
        else if (a >= 0x4000 && a < 0x6000) seqram[a - 0x4000] = d;
        else if (a >= 0x6000 && a < 0x6400) doc.write(a - 0x6000, d, clock);
        else if (a >= 0x6400 && a < 0x6410) duart.write(a - 0x6400, d, clock);
        else if (a >= 0x6800 && a < 0x6900) analog(a - 0x6800, d);
    }
    void analog(int offset, u8 d)
    {
        Filter& f = filters[offset & 7];
        if (!(offset & 8)) f.vfc = d;
        if (!(offset & 16)) f.vq = d;
        if (!(offset & 32)) f.vpan = d;
        if (!(offset & 64)) f.vca = d;
        f.recalc(filterRate);
    }
    /// @brief The DUART's output pins: the ROM bank at 0x7000 and what the DOC's A/D reads.
    void output(u8 d)
    {
        bank = adcTarget = (d >> 1) & 7;
        // what the A/D reads: 0 the data slider, 2 the pitch wheel, 3 the mod wheel (the rest: nothing)
        static constexpr int source[8] = {0, -1, 1, 2, -1, -1, -1, -1};
        doc.adc = source[adcTarget] < 0 ? 0 : analogIn[static_cast<std::size_t>(source[adcTarget])].load(std::memory_order_relaxed);
    }
    /// @brief A character from the machine to its panel: the display's, or a question to answer.
    void fromMachine(u8 d)
    {
        if (expectCalibration) {
            expectCalibration = false;
            if (d == 0xfd) panelOut.push_back(0xff);   // "calibration OK"
            return;
        }
        if (d == 0xfb) {
            expectCalibration = true;
            return;
        }
        display.put(d);
        displayDirty = true;
    }
    void takeButtons()
    {
        std::lock_guard<std::mutex> guard(buttonLock);
        midi.insert(midi.end(), incoming.begin(), incoming.end());
        incoming.clear();
        // programs written into the battery memory, where the INT bank lives, then the one
        // to play selected again by a program change, so its edit buffer is loaded from it
        for (const Write& w : pendingWrites) {
            const std::size_t at = programBase + static_cast<std::size_t>(std::clamp(w.first, 0, 39)) * programBytes;
            const std::size_t n = std::min(w.data.size(), ram.size() - at);
            std::copy_n(w.data.begin(), n, ram.begin() + static_cast<std::ptrdiff_t>(at));
            if (w.select >= 0) {
                midi.push_back(0xc0);
                midi.push_back(static_cast<u8>(std::clamp(w.select, 0, 39)));
            }
        }
        if (!pendingWrites.empty()) {   // what the screen shows follows at once
            std::lock_guard<std::mutex> shown(textLock);
            std::copy_n(ram.begin() + programBase, programSnapshot.size(), programSnapshot.begin());
        }
        pendingWrites.clear();
        for (const auto& [code, down] : buttons) {
            panelOut.push_back(static_cast<u8>(down ? (code | 0x80) : (code & 0x7f)));
            panelOut.push_back(0x00);
        }
        buttons.clear();
    }
    /// @brief One frame of the DOC's rate: the machine run for its time, the voices filtered.
    void frame(float& l, float& r)
    {
        const u64 target = clock + static_cast<u64>(8 * (doc.enabled() + 2));
        u64 next = duart.nextEvent();
        while (clock < target) {
            const bool line = duart.irq() || doc.irq;
            clock += e6809_sstep(line, line) * 4u;
            doc.runTo(clock);
            if (clock >= next) {
                duart.run(clock);
                next = duart.nextEvent();
            }
        }
        duart.run(clock);
        // serial input at its own pace: MIDI to channel A, the panel's keys to B
        if (!midi.empty() && clock - lastMidi >= duart.a.charTicks && duart.a.count < 3) {
            duart.a.push(midi.front());
            midi.pop_front();
            lastMidi = clock;
        }
        if (!panelOut.empty() && clock - lastPanel >= duart.b.charTicks && duart.b.count < 3) {
            duart.b.push(panelOut.front());
            panelOut.pop_front();
            lastPanel = clock;
        }
        if (docRate() != filterRate) {   // the OS changed how many oscillators run
            filterRate = docRate();
            for (Filter& f : filters) f.recalc(filterRate);
            rs.configure(filterRate, rate > 0 ? rate : 48000.0);
        }
        if (doc.frameReady) {
            doc.frameReady = false;
            double sl = 0, sr = 0;
            for (int c = 0; c < 8; ++c) {
                const double y = filters[c].run(doc.frame[c] / double((32768 * 8) << 8)) * filters[c].amp;
                sl += y * filters[c].lamp;
                sr += y * filters[c].ramp;
            }
            lastL = static_cast<float>(std::clamp(sl * 2.0, -1.0, 1.0));
            lastR = static_cast<float>(std::clamp(sr * 2.0, -1.0, 1.0));
        }
        l = lastL;
        r = lastR;
        // the display (when it changed) and the programs (now and then), for the screen
        ++sinceShown;
        if ((displayDirty && sinceShown > 256) || sinceShown > 8192) {
            displayDirty = false;
            sinceShown = 0;
            std::lock_guard<std::mutex> guard(textLock);
            std::copy_n(ram.begin() + programBase, programSnapshot.size(), programSnapshot.begin());
            for (int j = 0; j < 2; ++j) {
                std::memcpy(shown.text[j], display.text[j], 40);
                shown.text[j][40] = 0;
                std::memcpy(shown.underline[j], display.under[j], sizeof shown.underline[j]);
            }
        }
    }

    std::vector<int> v;
    bool owner = false;
    std::array<std::vector<u8>, 4> osRoms;
    std::array<u8, 0x10000> osrom{};
    std::array<u8, 0x20000> wave{};
    std::array<u8, 0x2000> ram{}, seqram{};
    Doc doc;
    Duart duart;
    Display display;
    std::array<Filter, 8> filters{};
    double filterRate = 29411.0, rate = 0.0;
    Resampler rs;
    u64 clock = 0, lastMidi = 0, lastPanel = 0;
    int bank = 0, adcTarget = 0, osSelected = 0;
    bool rebootPending = false, expectCalibration = false, displayDirty = false;
    int sinceShown = 0;
    std::deque<u8> midi, panelOut;
    std::array<int, 8> notes{};
    float lastL = 0, lastR = 0;
    mutable std::mutex textLock;
    PanelText shown;
    std::array<std::atomic<u8>, 3> analogIn{{255, 127, 0}};   ///< data slider, pitch wheel, mod wheel
    std::mutex buttonLock;
    std::vector<std::pair<int, bool>> buttons;
    std::vector<unsigned char> incoming;   ///< raw MIDI from the screen, for the MIDI in
    struct Write {
        int first;
        std::vector<unsigned char> data;
        int select;
    };
    std::vector<Write> pendingWrites;
    static constexpr std::size_t programBase = 0x1010, programBytes = 102;   ///< the INT bank in the battery RAM (OS 3.5)
    std::array<u8, 40 * 102> programSnapshot{};
};

}  // namespace

const std::vector<ParamSpec>& esq1Params() { return esqSpecs(); }
const std::vector<Preset>& esq1Presets()
{
    static const std::vector<Preset> p = {{"OS 3.5", {}}, {"OS 2.2", {{"os", 1}}}};
    return p;
}
std::unique_ptr<Chip> makeEsq1() { return std::make_unique<Esq1>(); }

}  // namespace chip
