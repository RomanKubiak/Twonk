#pragma once
// A Motorola 6809, for the PPG Wave's own operating system. Written from the
// processor's data sheet; every documented instruction, with its cycles. What
// it reads and writes goes to a Bus with read(address) and write(address, value).

#include <cstdint>

namespace ppg
{
    template <class Bus>
    class Mc6809
    {
    public:
        explicit Mc6809(Bus& b) : bus(b) {}

        uint16_t x = 0, y = 0, u = 0, s = 0, pc = 0;
        uint8_t a = 0, b = 0, dp = 0, cc = 0x50;
        bool irqLine = false, firqLine = false, nmiEdge = false;
        uint32_t illegal = 0; // instructions met that the 6809 has not got

        void reset()
        {
            dp = 0;
            cc = FF | FI;
            waiting = syncing = nmiEdge = nmiArmed = false;
            illegal = 0;
            pc = read16(0xfffe);
        }

        // One instruction (or an interrupt taken, or a wait): the cycles it took.
        int step()
        {
            cycles = 0;
            if (nmiEdge && nmiArmed) { nmiEdge = false; interrupt(0xfffc, true, FI | FF); return cycles; }
            if (firqLine && !(cc & FF)) { interrupt(0xfff6, false, FI | FF); return cycles; }
            if (irqLine && !(cc & FI)) { interrupt(0xfff8, true, FI); return cycles; }
            if (syncing && (firqLine || irqLine)) syncing = false;
            if (waiting || syncing) return 2;
            execute();
            return cycles;
        }

    private:
        enum : uint8_t { FC = 1, FV = 2, FZ = 4, FN = 8, FI = 16, FH = 32, FF = 64, FE = 128 };

        Bus& bus;
        int cycles = 0;
        bool waiting = false, syncing = false, nmiArmed = false;

        uint8_t read(uint16_t at) { return bus.read(at); }
        void write(uint16_t at, uint8_t v) { bus.write(at, v); }
        uint16_t read16(uint16_t at)
        {
            const uint8_t h = read(at);
            return (uint16_t) (h << 8 | read((uint16_t) (at + 1)));
        }
        void write16(uint16_t at, uint16_t v)
        {
            write(at, (uint8_t) (v >> 8));
            write((uint16_t) (at + 1), (uint8_t) v);
        }
        uint8_t fetch() { return read(pc++); }
        uint16_t fetch16() { const uint16_t v = read16(pc); pc += 2; return v; }

        uint16_t d() const { return (uint16_t) (a << 8 | b); }
        void setD(uint16_t v) { a = (uint8_t) (v >> 8); b = (uint8_t) v; }

        void flag(uint8_t f, bool on) { cc = on ? cc | f : cc & (uint8_t) ~f; }
        void nz8(uint8_t v) { flag(FN, v & 0x80); flag(FZ, v == 0); }
        void nz16(uint16_t v) { flag(FN, v & 0x8000); flag(FZ, v == 0); }
        void logic8(uint8_t v) { nz8(v); flag(FV, false); }
        void logic16(uint16_t v) { nz16(v); flag(FV, false); }

        void push8(uint16_t& sp, uint8_t v) { write(--sp, v); }
        void push16(uint16_t& sp, uint16_t v) { push8(sp, (uint8_t) v); push8(sp, (uint8_t) (v >> 8)); }
        uint8_t pull8(uint16_t& sp) { return read(sp++); }
        uint16_t pull16(uint16_t& sp) { const uint16_t v = read16(sp); sp += 2; return v; }

        void pushMany(uint16_t& sp, uint16_t other, uint8_t m)
        {
            if (m & 0x80) { push16(sp, pc); cycles += 2; }
            if (m & 0x40) { push16(sp, other); cycles += 2; }
            if (m & 0x20) { push16(sp, y); cycles += 2; }
            if (m & 0x10) { push16(sp, x); cycles += 2; }
            if (m & 0x08) { push8(sp, dp); ++cycles; }
            if (m & 0x04) { push8(sp, b); ++cycles; }
            if (m & 0x02) { push8(sp, a); ++cycles; }
            if (m & 0x01) { push8(sp, cc); ++cycles; }
        }
        void pullMany(uint16_t& sp, uint16_t& other, uint8_t m)
        {
            if (m & 0x01) { cc = pull8(sp); ++cycles; }
            if (m & 0x02) { a = pull8(sp); ++cycles; }
            if (m & 0x04) { b = pull8(sp); ++cycles; }
            if (m & 0x08) { dp = pull8(sp); ++cycles; }
            if (m & 0x10) { x = pull16(sp); cycles += 2; }
            if (m & 0x20) { y = pull16(sp); cycles += 2; }
            if (m & 0x40) { other = pull16(sp); cycles += 2; }
            if (m & 0x80) { pc = pull16(sp); cycles += 2; }
        }

        void interrupt(uint16_t vector, bool entire, uint8_t mask)
        {
            syncing = false;
            if (!waiting)
            {
                flag(FE, entire);
                pushMany(s, u, entire ? 0xff : 0x81);
            }
            waiting = false;
            cc |= mask;
            pc = read16(vector);
            cycles += 7;
        }

        uint16_t& indexRegister(int n) { return n == 0 ? x : n == 1 ? y : n == 2 ? u : s; }

        uint16_t indexed()
        {
            const uint8_t post = fetch();
            uint16_t& r = indexRegister(post >> 5 & 3);
            if (!(post & 0x80))
            {
                cycles += 1;
                return (uint16_t) (r + ((post & 0x10) ? (int) (post & 0x1f) - 32 : (int) (post & 0x1f)));
            }
            uint16_t at = 0;
            switch (post & 0x0f)
            {
                case 0x0: at = r; r += 1; cycles += 2; break;
                case 0x1: at = r; r += 2; cycles += 3; break;
                case 0x2: r -= 1; at = r; cycles += 2; break;
                case 0x3: r -= 2; at = r; cycles += 3; break;
                case 0x4: at = r; break;
                case 0x5: at = (uint16_t) (r + (int8_t) b); cycles += 1; break;
                case 0x6: at = (uint16_t) (r + (int8_t) a); cycles += 1; break;
                case 0x8: at = (uint16_t) ((int8_t) fetch() + r); cycles += 1; break;
                case 0x9: at = (uint16_t) (fetch16() + r); cycles += 4; break;
                case 0xb: at = (uint16_t) (r + d()); cycles += 4; break;
                case 0xc: { const int8_t o = (int8_t) fetch(); at = (uint16_t) (pc + o); cycles += 1; break; }
                case 0xd: { const uint16_t o = fetch16(); at = (uint16_t) (pc + o); cycles += 5; break; }
                case 0xf: at = fetch16(); cycles += 2; break;
                default: ++illegal; break;
            }
            if (post & 0x10) { at = read16(at); cycles += 3; }
            return at;
        }

        uint8_t add8(uint8_t l, uint8_t r, int carry)
        {
            const int t = l + r + carry;
            flag(FH, (l ^ r ^ t) & 0x10);
            flag(FC, t & 0x100);
            flag(FV, (l ^ t) & (r ^ t) & 0x80);
            nz8((uint8_t) t);
            return (uint8_t) t;
        }
        uint8_t sub8(uint8_t l, uint8_t r, int carry)
        {
            const int t = l - r - carry;
            flag(FC, t & 0x100);
            flag(FV, (l ^ r) & (l ^ t) & 0x80);
            nz8((uint8_t) t);
            return (uint8_t) t;
        }
        uint16_t add16(uint16_t l, uint16_t r)
        {
            const uint32_t t = (uint32_t) l + r;
            flag(FC, t & 0x10000);
            flag(FV, (l ^ t) & (r ^ t) & 0x8000);
            nz16((uint16_t) t);
            return (uint16_t) t;
        }
        uint16_t sub16(uint16_t l, uint16_t r)
        {
            const uint32_t t = (uint32_t) l - r;
            flag(FC, t & 0x10000);
            flag(FV, (l ^ r) & (l ^ t) & 0x8000);
            nz16((uint16_t) t);
            return (uint16_t) t;
        }

        // The sixteen operations on one byte of a register or of memory.
        uint8_t modify(int op, uint8_t v, bool& store)
        {
            store = true;
            uint8_t r = v;
            switch (op)
            {
                case 0x0: r = sub8(0, v, 0); break;                                                            // NEG
                case 0x3: r = (uint8_t) ~v; logic8(r); flag(FC, true); break;                                  // COM
                case 0x4: r = v >> 1; flag(FC, v & 1); nz8(r); break;                                          // LSR
                case 0x6: r = (uint8_t) (v >> 1 | (cc & FC) << 7); flag(FC, v & 1); nz8(r); break;             // ROR
                case 0x7: r = (uint8_t) (v >> 1 | (v & 0x80)); flag(FC, v & 1); nz8(r); break;                 // ASR
                case 0x8: r = (uint8_t) (v << 1); flag(FC, v & 0x80); flag(FV, (v ^ r) & 0x80); nz8(r); break; // ASL
                case 0x9: r = (uint8_t) (v << 1 | (cc & FC)); flag(FC, v & 0x80); flag(FV, (v ^ r) & 0x80); nz8(r); break; // ROL
                case 0xa: r = (uint8_t) (v - 1); flag(FV, v == 0x80); nz8(r); break;                           // DEC
                case 0xc: r = (uint8_t) (v + 1); flag(FV, v == 0x7f); nz8(r); break;                           // INC
                case 0xd: logic8(v); store = false; break;                                                     // TST
                case 0xf: r = 0; logic8(0); flag(FC, false); break;                                            // CLR
                default: ++illegal; store = false; break;
            }
            return r;
        }

        bool condition(int c) const
        {
            const bool n = cc & FN, z = cc & FZ, v = cc & FV, carry = cc & FC;
            bool t = true;
            switch (c >> 1)
            {
                case 0: t = true; break;
                case 1: t = !(carry || z); break;
                case 2: t = !carry; break;
                case 3: t = !z; break;
                case 4: t = !v; break;
                case 5: t = !n; break;
                case 6: t = n == v; break;
                case 7: t = !z && n == v; break;
            }
            return (c & 1) ? !t : t;
        }

        uint16_t registerOf(int n) const
        {
            switch (n)
            {
                case 0: return d();
                case 1: return x;
                case 2: return y;
                case 3: return u;
                case 4: return s;
                case 5: return pc;
                case 8: return (uint16_t) (0xff00 | a);
                case 9: return (uint16_t) (0xff00 | b);
                case 10: return (uint16_t) (0xff00 | cc);
                case 11: return (uint16_t) (0xff00 | dp);
                default: return 0xffff;
            }
        }
        void setRegister(int n, uint16_t v)
        {
            switch (n)
            {
                case 0: setD(v); break;
                case 1: x = v; break;
                case 2: y = v; break;
                case 3: u = v; break;
                case 4: s = v; nmiArmed = true; break;
                case 5: pc = v; break;
                case 8: a = (uint8_t) v; break;
                case 9: b = (uint8_t) v; break;
                case 10: cc = (uint8_t) v; break;
                case 11: dp = (uint8_t) v; break;
                default: break;
            }
        }

        void decimalAdjust()
        {
            uint8_t fix = 0;
            const uint8_t lo = a & 0x0f, hi = a & 0xf0;
            if (lo > 9 || (cc & FH)) fix |= 0x06;
            if (hi > 0x90 || (cc & FC) || (hi > 0x80 && lo > 9)) fix |= 0x60;
            const int t = a + fix;
            flag(FC, (cc & FC) || (t & 0x100));
            a = (uint8_t) t;
            nz8(a);
        }

        // Where an operand of the upper half of the code page is: 1 direct, 2 indexed, 3 extended.
        uint16_t address(int mode)
        {
            if (mode == 1) return (uint16_t) (dp << 8 | fetch());
            if (mode == 2) return indexed();
            return fetch16();
        }

        void accumulator(uint8_t op)
        {
            static constexpr uint8_t time8[4] = { 2, 4, 4, 5 };
            const int mode = op >> 4 & 3, what = op & 0x0f;
            uint8_t& r = (op & 0x40) ? b : a;
            const bool second = op & 0x40;
            const bool wide = what == 0x3 || what >= 0xc;
            if (!wide)
            {
                cycles += time8[mode];
                if (what == 0x7)
                {
                    if (mode == 0) { ++illegal; return; }
                    const uint16_t at = address(mode);
                    logic8(r);
                    write(at, r);
                    return;
                }
                const uint8_t v = mode == 0 ? fetch() : read(address(mode));
                switch (what)
                {
                    case 0x0: r = sub8(r, v, 0); break;
                    case 0x1: sub8(r, v, 0); break;
                    case 0x2: r = sub8(r, v, cc & FC); break;
                    case 0x4: r &= v; logic8(r); break;
                    case 0x5: logic8(r & v); break;
                    case 0x6: r = v; logic8(r); break;
                    case 0x8: r ^= v; logic8(r); break;
                    case 0x9: r = add8(r, v, cc & FC); break;
                    case 0xa: r |= v; logic8(r); break;
                    case 0xb: r = add8(r, v, 0); break;
                }
                return;
            }
            if (what == 0xd && !second) // JSR, or BSR
            {
                if (mode == 0)
                {
                    const int8_t o = (int8_t) fetch();
                    push16(s, pc);
                    pc = (uint16_t) (pc + o);
                    cycles += 7;
                    return;
                }
                const uint16_t at = address(mode);
                push16(s, pc);
                pc = at;
                cycles += mode == 3 ? 8 : 7;
                return;
            }
            const bool store = what == 0xd || what == 0xf;
            if (store)
            {
                if (mode == 0) { ++illegal; return; }
                const uint16_t at = address(mode);
                const uint16_t v = what == 0xd ? d() : second ? u : x;
                logic16(v);
                write16(at, v);
                cycles += mode == 3 ? 6 : 5;
                return;
            }
            const uint16_t v = mode == 0 ? fetch16() : read16(address(mode));
            if (what == 0x3) { setD(second ? add16(d(), v) : sub16(d(), v)); cycles += mode == 0 ? 4 : mode == 3 ? 7 : 6; }
            else if (what == 0xc && !second) { sub16(x, v); cycles += mode == 0 ? 4 : mode == 3 ? 7 : 6; }
            else
            {
                logic16(v);
                if (what == 0xc) setD(v);
                else if (second) u = v;
                else x = v;
                cycles += mode == 0 ? 3 : mode == 3 ? 6 : 5;
            }
        }

        // The codes behind the prefixes 10 and 11.
        void prefixed(bool eleven)
        {
            uint8_t op = fetch();
            while (op == 0x10 || op == 0x11) { eleven = op == 0x11; op = fetch(); ++cycles; }
            if (!eleven && op >= 0x21 && op <= 0x2f)
            {
                const uint16_t o = fetch16();
                cycles += 5;
                if (condition(op & 0x0f)) { pc = (uint16_t) (pc + o); ++cycles; }
                return;
            }
            if (op == 0x3f) // SWI2 and SWI3
            {
                cycles += 1;
                interrupt(eleven ? 0xfff2 : 0xfff4, true, 0);
                return;
            }
            const int mode = op >> 4 & 3, what = op & 0x0f;
            if (op < 0x80 || !(what == 0x3 || what == 0xc || what == 0xe || what == 0xf)) { ++illegal; return; }
            const bool second = op & 0x40;
            if (what == 0xf)
            {
                if (mode == 0 || eleven) { ++illegal; return; }
                const uint16_t at = address(mode);
                const uint16_t v = second ? s : y;
                logic16(v);
                write16(at, v);
                cycles += mode == 3 ? 7 : 6;
                return;
            }
            const uint16_t v = mode == 0 ? fetch16() : read16(address(mode));
            if (what == 0xe)
            {
                if (eleven) { ++illegal; return; }
                logic16(v);
                if (second) { s = v; nmiArmed = true; }
                else y = v;
                cycles += mode == 0 ? 4 : mode == 3 ? 7 : 6;
                return;
            }
            if (second) { ++illegal; return; }
            sub16(what == 0x3 ? (eleven ? u : d()) : (eleven ? s : y), v);
            cycles += mode == 0 ? 5 : mode == 3 ? 8 : 7;
        }

        void execute()
        {
            const uint8_t op = fetch();
            if (op >= 0x80) { accumulator(op); return; }
            const int high = op >> 4, low = op & 0x0f;
            bool store = false;
            switch (high)
            {
                case 0x0:
                case 0x6:
                case 0x7:
                {
                    const uint16_t at = address(high == 0 ? 1 : high == 6 ? 2 : 3);
                    if (low == 0xe) { pc = at; cycles += high == 7 ? 4 : 3; return; }
                    const uint8_t r = modify(low, read(at), store);
                    if (store) write(at, r);
                    cycles += high == 7 ? 7 : 6;
                    return;
                }
                case 0x4: { const uint8_t r = modify(low, a, store); if (store) a = r; cycles += 2; return; }
                case 0x5: { const uint8_t r = modify(low, b, store); if (store) b = r; cycles += 2; return; }
                case 0x2:
                {
                    const int8_t o = (int8_t) fetch();
                    if (condition(low)) pc = (uint16_t) (pc + o);
                    cycles += 3;
                    return;
                }
                default: break;
            }
            switch (op)
            {
                case 0x10: prefixed(false); return;
                case 0x11: prefixed(true); return;
                case 0x12: cycles += 2; return;
                case 0x13: syncing = true; cycles += 4; return;
                case 0x16: { const uint16_t o = fetch16(); pc = (uint16_t) (pc + o); cycles += 5; return; }
                case 0x17: { const uint16_t o = fetch16(); push16(s, pc); pc = (uint16_t) (pc + o); cycles += 9; return; }
                case 0x19: decimalAdjust(); cycles += 2; return;
                case 0x1a: cc |= fetch(); cycles += 3; return;
                case 0x1c: cc &= fetch(); cycles += 3; return;
                case 0x1d: a = (b & 0x80) ? 0xff : 0; nz16(d()); cycles += 2; return;
                case 0x1e:
                {
                    const uint8_t p = fetch();
                    const uint16_t l = registerOf(p >> 4), r = registerOf(p & 15);
                    setRegister(p >> 4, r);
                    setRegister(p & 15, l);
                    cycles += 8;
                    return;
                }
                case 0x1f: { const uint8_t p = fetch(); setRegister(p & 15, registerOf(p >> 4)); cycles += 6; return; }
                case 0x30: cycles += 4; x = indexed(); flag(FZ, x == 0); return;
                case 0x31: cycles += 4; y = indexed(); flag(FZ, y == 0); return;
                case 0x32: cycles += 4; s = indexed(); nmiArmed = true; return;
                case 0x33: cycles += 4; u = indexed(); return;
                case 0x34: cycles += 5; pushMany(s, u, fetch()); return;
                case 0x35: { cycles += 5; const uint8_t m = fetch(); pullMany(s, u, m); return; }
                case 0x36: cycles += 5; pushMany(u, s, fetch()); return;
                case 0x37: { cycles += 5; const uint8_t m = fetch(); pullMany(u, s, m); return; }
                case 0x39: pc = pull16(s); cycles += 5; return;
                case 0x3a: x = (uint16_t) (x + b); cycles += 3; return;
                case 0x3b:
                    cycles += 3;
                    cc = pull8(s);
                    ++cycles;
                    pullMany(s, u, (cc & FE) ? 0xfe : 0x80);
                    return;
                case 0x3c: cc &= fetch(); cc |= FE; cycles += 8; pushMany(s, u, 0xff); waiting = true; return;
                case 0x3d:
                {
                    const uint16_t p = (uint16_t) (a * b);
                    setD(p);
                    flag(FZ, p == 0);
                    flag(FC, p & 0x80);
                    cycles += 11;
                    return;
                }
                case 0x3f: interrupt(0xfffa, true, FI | FF); return;
                default: ++illegal; cycles += 2; return;
            }
        }
    };
}
