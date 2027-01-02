#include "AvrCore.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

/// @file AvrCore.cpp
/// @brief The ATmega328P: see AvrCore.hpp. Names of registers and bits as in its data sheet.

namespace avr {

// --- the sound of steps ----------------------------------------------------------------------------------------
Steps::Steps()
{
    constexpr double pi = 3.14159265358979323846, cut = 0.90;   // of the half of the rate
    for (int p = 0; p <= phases; ++p) {
        double sum = 0.0;
        std::array<double, taps> h{};
        for (int k = 0; k < taps; ++k) {
            const double x = k - (taps / 2 - 1) - static_cast<double>(p) / phases, w = x / (taps / 2);
            const double window = std::fabs(w) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos(pi * w) + 0.08 * std::cos(2 * pi * w);
            h[static_cast<std::size_t>(k)] = window * (std::fabs(x) < 1e-9 ? cut : std::sin(pi * cut * x) / (pi * x));
            sum += h[static_cast<std::size_t>(k)];
        }
        for (std::size_t k = 0; k < taps; ++k) shape[static_cast<std::size_t>(p)][k] = static_cast<float>(h[k] / sum);
    }
}

void Steps::clear()
{
    for (auto& side : ahead) side.fill(0.0f);
    level = {};
}

void Steps::add(double at, float l, float r)
{
    at = std::clamp(at, 0.0, static_cast<double>(room) - 0.001);
    const int n = static_cast<int>(at);
    const float place = static_cast<float>(at - n) * phases;
    const int p = static_cast<int>(place);
    const float t = place - static_cast<float>(p);
    const float* a = shape[static_cast<std::size_t>(p)].data();
    const float* b = shape[static_cast<std::size_t>(p) + 1].data();
    float* x = ahead[0].data() + n;
    float* y = ahead[1].data() + n;
    if (l == r) {
        for (int k = 0; k < taps; ++k) {
            const float h = (a[k] + (b[k] - a[k]) * t) * l;
            x[k] += h, y[k] += h;
        }
        return;
    }
    for (int k = 0; k < taps; ++k) {
        const float h = a[k] + (b[k] - a[k]) * t;
        x[k] += h * l, y[k] += h * r;
    }
}

void Steps::take(float* left, float* right, int n)
{
    for (std::size_t c = 0; c < 2; ++c) {
        float* to = c ? right : left;
        auto& x = ahead[c];
        float s = level[c];
        for (int i = 0; i < n; ++i) to[i] = s += x[static_cast<std::size_t>(i)];
        level[c] = s;
        std::memmove(x.data(), x.data() + n, (x.size() - static_cast<std::size_t>(n)) * sizeof(float));
        std::fill(x.end() - n, x.end(), 0.0f);
    }
}

// --- the program ---------------------------------------------------------------------------------------------
std::vector<std::uint8_t> image(const std::uint8_t* file, std::size_t size, std::string& why, bool hexOnly)
{
    why.clear();
    std::size_t at = 0;
    while (at < size && (file[at] == ' ' || file[at] == '\r' || file[at] == '\n' || file[at] == '\t')) ++at;
    if (at == size) { why = "AN EMPTY FILE"; return {}; }
    if (file[at] != ':') {   // no HEX: an image, when it can be one
        if (size >= 4 && std::memcmp(file, "\x7f" "ELF", 4) == 0) { why = "AN ELF: MAKE A .HEX OF IT"; return {}; }
        if (hexOnly) { why = "NO HEX FILE"; return {}; }
        if (size > Core::flashBytes) { why = "OVER 32 KB"; return {}; }
        return std::vector<std::uint8_t>(file, file + size);
    }
    std::vector<std::uint8_t> out;
    std::uint32_t base = 0;
    const auto digit = [](std::uint8_t c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (int line = 1; at < size; ++line) {
        char say[40];
        std::snprintf(say, sizeof say, "LINE %d IS NO HEX", line);
        while (at < size && (file[at] == '\r' || file[at] == '\n' || file[at] == ' ')) ++at;
        if (at == size) break;
        std::array<std::uint8_t, 260> b{};
        std::size_t n = 0;
        if (file[at++] != ':') { why = say; return {}; }
        while (at + 1 < size && digit(file[at]) >= 0 && digit(file[at + 1]) >= 0 && n < b.size()) b[n++] = static_cast<std::uint8_t>(digit(file[at]) << 4 | digit(file[at + 1])), at += 2;
        std::uint8_t sum = 0;
        for (std::size_t k = 0; k < n; ++k) sum = static_cast<std::uint8_t>(sum + b[k]);
        if (n < 5 || n != b[0] + std::size_t{5}) { why = say; return {}; }
        if (sum != 0) { std::snprintf(say, sizeof say, "LINE %d: WRONG SUM", line); why = say; return {}; }
        const std::uint32_t address = base + (static_cast<std::uint32_t>(b[1]) << 8 | b[2]);
        if (b[3] == 1) break;
        if (b[3] == 2 && b[0] == 2) base = (static_cast<std::uint32_t>(b[4]) << 8 | b[5]) << 4;
        else if (b[3] == 4 && b[0] == 2) base = (static_cast<std::uint32_t>(b[4]) << 8 | b[5]) << 16;
        else if (b[3] == 0) {
            if (address + b[0] > Core::flashBytes) { why = "OVER 32 KB"; return {}; }
            if (out.size() < address + b[0]) out.resize(address + b[0], 0xFF);
            std::copy_n(b.begin() + 4, b[0], out.begin() + static_cast<std::ptrdiff_t>(address));
        }
    }
    if (out.empty()) why = "NO PROGRAM IN IT";
    return out;
}

namespace {
enum What : std::uint8_t {
    oNOP, oMOVW, oMULS, oMULSU, oFMUL, oFMULS, oFMULSU, oCPC, oSBC, oADD, oCPSE, oCP, oSUB, oADC, oAND, oEOR, oOR, oMOV, oCPI, oSBCI, oSUBI, oORI, oANDI,
    oLDD, oSTD, oLDS, oSTS, oLDZP, oLDZM, oLPM, oLPMP, oLPM0, oLDYP, oLDYM, oLDX, oLDXP, oLDXM, oPOP, oSTZP, oSTZM, oSTYP, oSTYM, oSTX, oSTXP, oSTXM, oPUSH,
    oCOM, oNEG, oSWAP, oINC, oASR, oLSR, oROR, oDEC, oBSET, oBCLR, oRET, oRETI, oSLEEP, oWDR, oIJMP, oICALL, oJMP, oCALL, oADIW, oSBIW,
    oCBI, oSBIC, oSBI, oSBIS, oMUL, oIN, oOUT, oRJMP, oRCALL, oLDI, oBRBS, oBRBC, oBLD, oBST, oSBRC, oSBRS, oWRAP
};
constexpr unsigned words = Core::flashBytes / 2;
}  // namespace

Core::Core() : m(std::make_unique<std::uint8_t[]>(65536)), flash(flashBytes, 0xFF), code(words + 2)
{
    for (int i = 0; i < 3; ++i) timers[static_cast<std::size_t>(i)].index = i;
    timers[1].max = 65535;
    outside.fill(-1);
    eeprom.fill(0xFF);
    decode();
    reset();
}

void Core::load(const std::uint8_t* from, std::size_t bytes)
{
    std::fill(flash.begin(), flash.end(), std::uint8_t{0xFF});
    std::copy_n(from, std::min<std::size_t>(bytes, flashBytes), flash.begin());
    std::memset(m.get(), 0, 65536);
    eeprom.fill(0xFF);
    decode();
    reset();
}

void Core::decode()
{
    const auto word = [this](unsigned at) { return static_cast<unsigned>(flash[(at % words) * 2] | flash[(at % words) * 2 + 1] << 8); };
    for (unsigned at = 0; at < words; ++at) {
        const unsigned w = word(at);
        Op o{oNOP, static_cast<std::uint8_t>(w >> 4 & 31), static_cast<std::uint8_t>((w & 15) | (w >> 5 & 16)), 1, 0};
        const auto immediate = [&](What what) { o.what = what, o.d = static_cast<std::uint8_t>(16 + (w >> 4 & 15)), o.k = static_cast<std::uint16_t>((w >> 4 & 0xF0) | (w & 15)); };
        const auto to = [&](What what, int by) { o.what = what, o.k = static_cast<std::uint16_t>((static_cast<int>(at) + 1 + by + static_cast<int>(words)) % static_cast<int>(words)); };
        switch (w >> 12) {
        case 0:
            switch (w >> 8 & 15) {
            case 0: break;
            case 1: o.what = oMOVW, o.d = static_cast<std::uint8_t>((w >> 4 & 15) * 2), o.r = static_cast<std::uint8_t>((w & 15) * 2); break;
            case 2: o.what = oMULS, o.d = static_cast<std::uint8_t>(16 + (w >> 4 & 15)), o.r = static_cast<std::uint8_t>(16 + (w & 15)); break;
            case 3:
                o.d = static_cast<std::uint8_t>(16 + (w >> 4 & 7)), o.r = static_cast<std::uint8_t>(16 + (w & 7));
                o.what = (w & 0x80) ? ((w & 8) ? oFMULSU : oFMULS) : ((w & 8) ? oFMUL : oMULSU);
                break;
            default: o.what = (w >> 10) == 1 ? oCPC : (w >> 10) == 2 ? oSBC : oADD; break;
            }
            break;
        case 1: { static constexpr What of[] = {oCPSE, oCP, oSUB, oADC}; o.what = of[w >> 10 & 3]; break; }
        case 2: { static constexpr What of[] = {oAND, oEOR, oOR, oMOV}; o.what = of[w >> 10 & 3]; break; }
        case 3: immediate(oCPI); break;
        case 4: immediate(oSBCI); break;
        case 5: immediate(oSUBI); break;
        case 6: immediate(oORI); break;
        case 7: immediate(oANDI); break;
        case 8:
        case 10:
            o.what = (w & 0x200) ? oSTD : oLDD;
            o.r = (w & 8) ? 28 : 30;
            o.k = static_cast<std::uint16_t>((w & 7) | (w >> 7 & 0x18) | (w >> 8 & 0x20));
            break;
        case 9:
            switch (w >> 9 & 7) {
            case 0: {
                static constexpr What of[] = {oLDS, oLDZP, oLDZM, oNOP, oLPM, oLPMP, oLPM, oLPMP, oNOP, oLDYP, oLDYM, oNOP, oLDX, oLDXP, oLDXM, oPOP};
                o.what = of[w & 15];
                if (o.what == oLDS) o.len = 2, o.k = static_cast<std::uint16_t>(word(at + 1));
                break;
            }
            case 1: {
                static constexpr What of[] = {oSTS, oSTZP, oSTZM, oNOP, oNOP, oNOP, oNOP, oNOP, oNOP, oSTYP, oSTYM, oNOP, oSTX, oSTXP, oSTXM, oPUSH};
                o.what = of[w & 15];
                if (o.what == oSTS) o.len = 2, o.k = static_cast<std::uint16_t>(word(at + 1));
                break;
            }
            case 2:
                switch (w & 15) {
                case 0: o.what = oCOM; break;
                case 1: o.what = oNEG; break;
                case 2: o.what = oSWAP; break;
                case 3: o.what = oINC; break;
                case 5: o.what = oASR; break;
                case 6: o.what = oLSR; break;
                case 7: o.what = oROR; break;
                case 10: o.what = oDEC; break;
                case 8:
                    if (!(w & 0x100)) o.what = (w & 0x80) ? oBCLR : oBSET, o.d = static_cast<std::uint8_t>(w >> 4 & 7);
                    else {
                        static constexpr What of[] = {oRET, oRETI, oNOP, oNOP, oNOP, oNOP, oNOP, oNOP, oSLEEP, oNOP, oWDR, oNOP, oLPM0, oLPM0, oNOP, oNOP};
                        o.what = of[w >> 4 & 15];
                    }
                    break;
                case 9:
                    if (w == 0x9409) o.what = oIJMP;
                    else if (w == 0x9509) o.what = oICALL;
                    break;
                case 12: case 13: o.what = oJMP, o.len = 2, o.k = static_cast<std::uint16_t>(word(at + 1) % words); break;
                case 14: case 15: o.what = oCALL, o.len = 2, o.k = static_cast<std::uint16_t>(word(at + 1) % words); break;
                default: break;
                }
                break;
            case 3:
                o.what = (w & 0x100) ? oSBIW : oADIW;
                o.d = static_cast<std::uint8_t>(24 + (w >> 4 & 3) * 2), o.k = static_cast<std::uint16_t>((w & 15) | (w >> 2 & 0x30));
                break;
            case 4:
            case 5: {
                static constexpr What of[] = {oCBI, oSBIC, oSBI, oSBIS};
                o.what = of[w >> 8 & 3];
                o.d = static_cast<std::uint8_t>(32 + (w >> 3 & 31)), o.r = static_cast<std::uint8_t>(1u << (w & 7));
                break;
            }
            default: o.what = oMUL; break;
            }
            break;
        case 11: o.what = (w & 0x800) ? oOUT : oIN, o.k = static_cast<std::uint16_t>(32 + ((w & 15) | (w >> 5 & 0x30))); break;
        case 12: to(oRJMP, static_cast<int>((w & 0xFFF) ^ 0x800) - 0x800); break;
        case 13: to(oRCALL, static_cast<int>((w & 0xFFF) ^ 0x800) - 0x800); break;
        case 14: immediate(oLDI); break;
        default:
            if (!(w & 0x800)) to((w & 0x400) ? oBRBC : oBRBS, static_cast<int>((w >> 3 & 127) ^ 64) - 64), o.d = static_cast<std::uint8_t>(w & 7);
            else if (!(w & 8)) {
                static constexpr What of[] = {oBLD, oBST, oSBRC, oSBRS};
                o.what = of[w >> 9 & 3], o.r = static_cast<std::uint8_t>(1u << (w & 7));
            }
            break;
        }
        code[at] = o;
    }
    for (unsigned at = 0; at < words; ++at)   // a skip knows how long what it skips is
        if (const std::uint8_t w = code[at].what; w == oCPSE || w == oSBIC || w == oSBIS || w == oSBRC || w == oSBRS) code[at].k = code[(at + 1) % words].len;
    code[words] = code[words + 1] = Op{oWRAP, 0, 0, 1, 0};
}

void Core::reset()
{
    limit = 0;
    pcNow = 0, sp = ramEnd;
    setSreg(0);
    oneMore = asleep = false;
    std::memset(m.get() + 32, 0, ramStart - 32);
    for (Timer& t : timers) {
        const int index = t.index;
        const std::uint16_t max = t.max;
        t = Timer{};
        t.index = index, t.max = max;
    }
    temp = pcFlags = intFlags = 0;
    port = ddr = {};
    for (int s = 0; s < pins; ++s) emit(s, 0.0f, cycle);
    adcsra = adcsrb = admux = admuxHeld = 0, adc = 0, adcAt = never, adcWarm = false;
    ucsra = 0x20, ucsrb = 0, ucsrc = 6, ubrr = 0;
    rxHead = rxTail = 0, fifoFill = 0, rxAt = txAt = never, txWaits = false;
    spcr = spsr = spdr = 0, spiAt = never, spiCount = 0;
    twcr = 0, twsr = 0xF8, twdr = 0xFF, twbr = 0, twiAt = never, twiState = twiBytes = 0;
    eear = 0, eecr = eedr = 0;
    wdt = 0, dogAt = never;
}

std::uint8_t Core::sreg() const
{
    const unsigned n = fN >> 7, v = fV >> 7;
    return static_cast<std::uint8_t>((fC & 1u) | (fZ == 0 ? 2u : 0u) | n << 2 | v << 3 | (n ^ v) << 4 | (fH >> 4 & 1u) << 5 | (fT ? 64u : 0u) | (fI ? 128u : 0u));
}

void Core::setSreg(std::uint8_t v)
{
    fC = v & 1, fZ = (v & 2) ? 0 : 1, fN = (v & 4) ? 0x80 : 0, fV = (v & 8) ? 0x80 : 0, fH = (v & 32) ? 0x10 : 0, fT = v & 64, fI = v & 128;
}

// --- the instructions ----------------------------------------------------------------------------------------
void Core::step()
{
    limit = cycle + 1;
    execute();
}

void Core::execute()
{
    // what every instruction touches is kept in the processor's own registers, and put back around a port
    std::uint8_t* const r = m.get();
    const Op* const first = code.data();
    const Op* p = first + pcNow;
    std::uint64_t now = cycle;
    std::uint8_t C = fC, Z = fZ, N = fN, V = fV, H = fH;
    std::uint16_t s = sp;
#define OUT_OF_HAND (cycle = now, fC = C, fZ = Z, fN = N, fV = V, fH = H, sp = s, pcNow = static_cast<unsigned>(p - first))
#define BACK_IN_HAND (C = fC, Z = fZ, N = fN, V = fV, H = fH, s = sp)
    const auto pair = [r](int at) { return static_cast<std::uint16_t>(r[at] | r[at + 1] << 8); };
    const auto setPair = [r](int at, unsigned v) { r[at] = static_cast<std::uint8_t>(v), r[at + 1] = static_cast<std::uint8_t>(v >> 8); };
    const auto get = [&](std::uint16_t at) -> std::uint8_t {
        if (at >= ramStart || at < 32) return r[at];
        OUT_OF_HAND;
        return read(at);
    };
    const auto put = [&](std::uint16_t at, std::uint8_t v) {
        if (at >= ramStart || at < 32) { r[at] = v; return; }
        OUT_OF_HAND;
        write(at, v);
        BACK_IN_HAND;
    };
    const auto add = [&](unsigned a, unsigned b, unsigned c) {
        const unsigned x = a + b + c;
        C = static_cast<std::uint8_t>(x >> 8), H = static_cast<std::uint8_t>(a ^ b ^ x), V = static_cast<std::uint8_t>((a ^ x) & (b ^ x)), Z = N = static_cast<std::uint8_t>(x);
        return static_cast<std::uint8_t>(x);
    };
    const auto sub = [&](unsigned a, unsigned b) {
        const unsigned x = a - b;
        C = static_cast<std::uint8_t>(x >> 8 & 1), H = static_cast<std::uint8_t>(a ^ b ^ x), V = static_cast<std::uint8_t>((a ^ b) & (a ^ x)), Z = N = static_cast<std::uint8_t>(x);
        return static_cast<std::uint8_t>(x);
    };
    const auto subC = [&](unsigned a, unsigned b) {   // Z only goes away
        const unsigned x = a - b - C;
        C = static_cast<std::uint8_t>(x >> 8 & 1), H = static_cast<std::uint8_t>(a ^ b ^ x), V = static_cast<std::uint8_t>((a ^ b) & (a ^ x)), N = static_cast<std::uint8_t>(x);
        Z = static_cast<std::uint8_t>(Z | N);
        return static_cast<std::uint8_t>(x);
    };
    const auto logic = [&](unsigned x) { V = 0, Z = N = static_cast<std::uint8_t>(x); return static_cast<std::uint8_t>(x); };
    const auto shifted = [&](unsigned a, unsigned x) { C = a & 1, Z = N = static_cast<std::uint8_t>(x), V = static_cast<std::uint8_t>(N ^ C << 7); return static_cast<std::uint8_t>(x); };
    const auto product = [&](unsigned x) { setPair(0, x & 0xFFFF), C = x >> 15 & 1, Z = (x & 0xFFFF) != 0; };
    const auto fraction = [&](unsigned x) { C = x >> 15 & 1, x = x << 1 & 0xFFFF, setPair(0, x), Z = x != 0; };
    const auto flag = [&](int b) -> bool {
        switch (b) {
        case 0: return C != 0;
        case 1: return Z == 0;
        case 2: return (N & 0x80) != 0;
        case 3: return (V & 0x80) != 0;
        case 4: return ((N ^ V) & 0x80) != 0;
        case 5: return (H & 0x10) != 0;
        case 6: return fT != 0;
        default: return fI != 0;
        }
    };
    const auto skip = [&](const Op& o, bool yes) { if (yes) p += o.k, now += o.k; };
    const auto pushPc = [&] { const unsigned back = static_cast<unsigned>(p - first) % words; r[s--] = static_cast<std::uint8_t>(back), r[s--] = static_cast<std::uint8_t>(back >> 8); };
    const auto popPc = [&] { const unsigned high = r[++s]; p = first + ((high << 8 | r[static_cast<std::uint16_t>(s + 1)]) % words), ++s; };

    // one jump for every instruction rather than one for all: the processor guesses each from what came before it
    static const void* const places[] = {&&oNOP_, &&oMOVW_, &&oMULS_, &&oMULSU_, &&oFMUL_, &&oFMULS_, &&oFMULSU_, &&oCPC_, &&oSBC_, &&oADD_, &&oCPSE_, &&oCP_, &&oSUB_, &&oADC_, &&oAND_, &&oEOR_, &&oOR_, &&oMOV_, &&oCPI_, &&oSBCI_, &&oSUBI_, &&oORI_, &&oANDI_, &&oLDD_, &&oSTD_, &&oLDS_, &&oSTS_, &&oLDZP_, &&oLDZM_, &&oLPM_, &&oLPMP_, &&oLPM0_, &&oLDYP_, &&oLDYM_, &&oLDX_, &&oLDXP_, &&oLDXM_, &&oPOP_, &&oSTZP_, &&oSTZM_, &&oSTYP_, &&oSTYM_, &&oSTX_, &&oSTXP_, &&oSTXM_, &&oPUSH_, &&oCOM_, &&oNEG_, &&oSWAP_, &&oINC_, &&oASR_, &&oLSR_, &&oROR_, &&oDEC_, &&oBSET_, &&oBCLR_, &&oRET_, &&oRETI_, &&oSLEEP_, &&oWDR_, &&oIJMP_, &&oICALL_, &&oJMP_, &&oCALL_, &&oADIW_, &&oSBIW_, &&oCBI_, &&oSBIC_, &&oSBI_, &&oSBIS_, &&oMUL_, &&oIN_, &&oOUT_, &&oRJMP_, &&oRCALL_, &&oLDI_, &&oBRBS_, &&oBRBC_, &&oBLD_, &&oBST_, &&oSBRC_, &&oSBRS_, &&oWRAP_};
    const Op* o;
#define NEXT do { if (now >= limit) goto out; o = p; p += o->len; ++now; goto *places[o->what]; } while (false)
    NEXT;
        oNOP_: NEXT;
        oWRAP_: p = first, --now; NEXT;
        oMOVW_: r[o->d] = r[o->r], r[o->d + 1] = r[o->r + 1]; NEXT;
        oMOV_: r[o->d] = r[o->r]; NEXT;
        oLDI_: r[o->d] = static_cast<std::uint8_t>(o->k); NEXT;
        oADD_: r[o->d] = add(r[o->d], r[o->r], 0); NEXT;
        oADC_: r[o->d] = add(r[o->d], r[o->r], C); NEXT;
        oSUB_: r[o->d] = sub(r[o->d], r[o->r]); NEXT;
        oSUBI_: r[o->d] = sub(r[o->d], o->k); NEXT;
        oCP_: sub(r[o->d], r[o->r]); NEXT;
        oCPI_: sub(r[o->d], o->k); NEXT;
        oSBC_: r[o->d] = subC(r[o->d], r[o->r]); NEXT;
        oSBCI_: r[o->d] = subC(r[o->d], o->k); NEXT;
        oCPC_: subC(r[o->d], r[o->r]); NEXT;
        oAND_: r[o->d] = logic(r[o->d] & r[o->r]); NEXT;
        oANDI_: r[o->d] = logic(r[o->d] & o->k); NEXT;
        oOR_: r[o->d] = logic(r[o->d] | r[o->r]); NEXT;
        oORI_: r[o->d] = logic(r[o->d] | o->k); NEXT;
        oEOR_: r[o->d] = logic(r[o->d] ^ r[o->r]); NEXT;
        oCOM_: r[o->d] = logic(static_cast<std::uint8_t>(~r[o->d])), C = 1; NEXT;
        oNEG_: r[o->d] = sub(0, r[o->d]); NEXT;
        oSWAP_: r[o->d] = static_cast<std::uint8_t>(r[o->d] << 4 | r[o->d] >> 4); NEXT;
        oINC_: { const std::uint8_t x = ++r[o->d]; Z = N = x, V = x == 0x80 ? 0x80 : 0; NEXT; }
        oDEC_: { const std::uint8_t x = --r[o->d]; Z = N = x, V = x == 0x7F ? 0x80 : 0; NEXT; }
        oLSR_: { const unsigned a = r[o->d]; r[o->d] = shifted(a, a >> 1); NEXT; }
        oASR_: { const unsigned a = r[o->d]; r[o->d] = shifted(a, a >> 1 | (a & 0x80)); NEXT; }
        oROR_: { const unsigned a = r[o->d]; r[o->d] = shifted(a, a >> 1 | static_cast<unsigned>(C) << 7); NEXT; }
        oADIW_: {
            const unsigned a = pair(o->d), x = (a + o->k) & 0xFFFF;
            setPair(o->d, x), ++now;
            N = static_cast<std::uint8_t>(x >> 8), V = static_cast<std::uint8_t>((~a & x) >> 8), C = static_cast<std::uint8_t>((a & ~x) >> 15 & 1), Z = x != 0;
            NEXT;
        }
        oSBIW_: {
            const unsigned a = pair(o->d), x = (a - o->k) & 0xFFFF;
            setPair(o->d, x), ++now;
            N = static_cast<std::uint8_t>(x >> 8), V = static_cast<std::uint8_t>((a & ~x) >> 8), C = static_cast<std::uint8_t>((x & ~a) >> 15 & 1), Z = x != 0;
            NEXT;
        }
        oMUL_: product(static_cast<unsigned>(r[o->d]) * r[o->r]), ++now; NEXT;
        oMULS_: product(static_cast<unsigned>(static_cast<std::int8_t>(r[o->d]) * static_cast<std::int8_t>(r[o->r]))), ++now; NEXT;
        oMULSU_: product(static_cast<unsigned>(static_cast<std::int8_t>(r[o->d]) * static_cast<int>(r[o->r]))), ++now; NEXT;
        oFMUL_: fraction(static_cast<unsigned>(r[o->d]) * r[o->r]), ++now; NEXT;
        oFMULS_: fraction(static_cast<unsigned>(static_cast<std::int8_t>(r[o->d]) * static_cast<std::int8_t>(r[o->r]))), ++now; NEXT;
        oFMULSU_: fraction(static_cast<unsigned>(static_cast<std::int8_t>(r[o->d]) * static_cast<int>(r[o->r]))), ++now; NEXT;
        // the memory. A port is used at the instruction's last cycle
        oLDD_: ++now; r[o->d] = get(static_cast<std::uint16_t>(pair(o->r) + o->k)); NEXT;
        oSTD_: ++now; put(static_cast<std::uint16_t>(pair(o->r) + o->k), r[o->d]); NEXT;
        oLDS_: ++now; r[o->d] = get(o->k); NEXT;
        oSTS_: ++now; put(o->k, r[o->d]); NEXT;
        oLDX_: ++now; r[o->d] = get(pair(26)); NEXT;
        oLDXP_: { ++now; const std::uint16_t a = pair(26); setPair(26, a + 1u); r[o->d] = get(a); NEXT; }
        oLDXM_: { ++now; const std::uint16_t a = static_cast<std::uint16_t>(pair(26) - 1); setPair(26, a); r[o->d] = get(a); NEXT; }
        oLDYP_: { ++now; const std::uint16_t a = pair(28); setPair(28, a + 1u); r[o->d] = get(a); NEXT; }
        oLDYM_: { ++now; const std::uint16_t a = static_cast<std::uint16_t>(pair(28) - 1); setPair(28, a); r[o->d] = get(a); NEXT; }
        oLDZP_: { ++now; const std::uint16_t a = pair(30); setPair(30, a + 1u); r[o->d] = get(a); NEXT; }
        oLDZM_: { ++now; const std::uint16_t a = static_cast<std::uint16_t>(pair(30) - 1); setPair(30, a); r[o->d] = get(a); NEXT; }
        oSTX_: ++now; put(pair(26), r[o->d]); NEXT;
        oSTXP_: { ++now; const std::uint16_t a = pair(26); const std::uint8_t v = r[o->d]; setPair(26, a + 1u); put(a, v); NEXT; }
        oSTXM_: { ++now; const std::uint16_t a = static_cast<std::uint16_t>(pair(26) - 1); const std::uint8_t v = r[o->d]; setPair(26, a); put(a, v); NEXT; }
        oSTYP_: { ++now; const std::uint16_t a = pair(28); const std::uint8_t v = r[o->d]; setPair(28, a + 1u); put(a, v); NEXT; }
        oSTYM_: { ++now; const std::uint16_t a = static_cast<std::uint16_t>(pair(28) - 1); const std::uint8_t v = r[o->d]; setPair(28, a); put(a, v); NEXT; }
        oSTZP_: { ++now; const std::uint16_t a = pair(30); const std::uint8_t v = r[o->d]; setPair(30, a + 1u); put(a, v); NEXT; }
        oSTZM_: { ++now; const std::uint16_t a = static_cast<std::uint16_t>(pair(30) - 1); const std::uint8_t v = r[o->d]; setPair(30, a); put(a, v); NEXT; }
        oLPM_: now += 2, r[o->d] = flash[pair(30) % flashBytes]; NEXT;
        oLPM0_: now += 2, r[0] = flash[pair(30) % flashBytes]; NEXT;
        oLPMP_: { now += 2; const std::uint16_t a = pair(30); setPair(30, a + 1u); r[o->d] = flash[a % flashBytes]; NEXT; }
        oPUSH_: ++now, r[s--] = r[o->d]; NEXT;
        oPOP_: ++now, r[o->d] = r[++s]; NEXT;
        oIN_: r[o->d] = get(o->k); NEXT;
        oOUT_: put(o->k, r[o->d]); NEXT;
        oSBI_:
        oCBI_: {
            ++now;
            OUT_OF_HAND;
            const bool one = o->what == oSBI;
            const bool alone = o->d == 0x23 || o->d == 0x26 || o->d == 0x29 || (o->d >= 0x35 && o->d <= 0x37) || (o->d >= 0x3B && o->d <= 0x3C);   // PINx and the flags: only this bit is written
            if (!alone) write(o->d, static_cast<std::uint8_t>(one ? read(o->d) | o->r : read(o->d) & ~o->r));
            else if (one) write(o->d, o->r);
            BACK_IN_HAND;
            NEXT;
        }
        oSBIC_: skip(*o, (get(o->d) & o->r) == 0); NEXT;
        oSBIS_: skip(*o, (get(o->d) & o->r) != 0); NEXT;
        oSBRC_: skip(*o, (r[o->d] & o->r) == 0); NEXT;
        oSBRS_: skip(*o, (r[o->d] & o->r) != 0); NEXT;
        oCPSE_: skip(*o, r[o->d] == r[o->r]); NEXT;
        oBST_: fT = (r[o->d] & o->r) != 0; NEXT;
        oBLD_: r[o->d] = static_cast<std::uint8_t>(fT ? r[o->d] | o->r : r[o->d] & ~o->r); NEXT;
        oBRBS_: if (flag(o->d)) p = first + o->k, ++now; NEXT;
        oBRBC_: if (!flag(o->d)) p = first + o->k, ++now; NEXT;
        oRJMP_: p = first + o->k, ++now; NEXT;
        oJMP_: p = first + o->k, now += 2; NEXT;
        oIJMP_: p = first + pair(30) % words, ++now; NEXT;
        oRCALL_: pushPc(), p = first + o->k, now += 2; NEXT;
        oCALL_: pushPc(), p = first + o->k, now += 3; NEXT;
        oICALL_: pushPc(), p = first + pair(30) % words, now += 2; NEXT;
        oRET_: popPc(), now += 3; NEXT;
        oRETI_: popPc(), now += 3, fI = 128, oneMore = true, limit = 0; NEXT;
        oBSET_:
        oBCLR_: {
            const bool one = o->what == oBSET;
            switch (o->d) {
            case 0: C = one; break;
            case 1: Z = !one; break;
            case 2: N = one ? 0x80 : 0; break;
            case 3: V = one ? 0x80 : 0; break;
            case 4: V = static_cast<std::uint8_t>(one ? ~N : N); break;   // S is N and V: no program sets it alone
            case 5: H = one ? 0x10 : 0; break;
            case 6: fT = one; break;
            default: if (one && !fI) oneMore = true, limit = 0; fI = one ? 128 : 0; break;
            }
            NEXT;
        }
        oSLEEP_: if (r[0x53] & 1) asleep = true, limit = 0; NEXT;
        oWDR_: if (dogAt != never) dogAt = now + dogTime(); NEXT;
out:
#undef NEXT
    OUT_OF_HAND;
    pcNow %= words;
#undef OUT_OF_HAND
#undef BACK_IN_HAND
}

// --- time ---------------------------------------------------------------------------------------------------
void Core::run(std::uint64_t until)
{
    while (cycle < until) {
        settle();
        if (const int v = fI && !oneMore ? pending() : 0) {
            asleep = false;
            interrupt(v);
        } else if (asleep) {
            if (!fI) { cycle = until; continue; }   // nothing can wake it but the watchdog's reset
            cycle = std::max(cycle + 1, std::min(until, next()));
            continue;
        }
        limit = std::exchange(oneMore, false) ? cycle + 1 : std::min(until, next());
        if (limit <= cycle) limit = cycle + 1;
        execute();
    }
    for (Timer& t : timers) advance(t, cycle);
    if (spiAt <= cycle) settle();
}

void Core::settle()
{
    for (Timer& t : timers)
        if (wants(t)) advance(t, cycle);
    if (adcAt <= cycle) adcDone();
    while (txAt <= cycle) {
        if (const unsigned at = saidHead % said.size(); saidHead - saidTail < said.size()) said[at] = static_cast<char>(txNow), ++saidHead;
        if (txWaits) txWaits = false, txNow = txNext, ucsra |= 0x20, txAt += byteTime();
        else ucsra |= 0x40, txAt = never;
    }
    if (rxAt <= cycle) {
        rxAt = never;
        if (fifoFill < 2 && rxTail != rxHead) fifo[static_cast<std::size_t>(fifoFill++)] = rx[rxTail++ % rx.size()];
        if (fifoFill < 2 && rxTail != rxHead) rxAt = cycle + byteTime();
    }
    if (spiAt <= cycle) {
        const std::uint64_t at = spiAt;
        spiAt = never, spsr |= 0x80;
        spiByte(spdr, at);
        spdr = 0;
    }
    if (twiAt <= cycle) twiStep();
    if (dogAt <= cycle) {
        dogAt = cycle + dogTime();
        if (wdt & 0x40) wdt |= 0x80;
        else if (wdt & 8) ++resets, reset();
    }
}

std::uint64_t Core::next() const
{
    std::uint64_t n = std::min({adcAt, txAt, rxAt, twiAt, dogAt});
    if (spcr & 0x80) n = std::min(n, spiAt);
    for (const Timer& t : timers) n = std::min(n, due(t));
    return n;
}

int Core::pending() const
{
    if (const unsigned f = intFlags & m[0x3D]) return f & 1 ? 1 : 2;
    if (const unsigned f = pcFlags & m[0x68]) return f & 1 ? 3 : f & 2 ? 4 : 5;
    if ((wdt & 0xC0) == 0xC0) return 6;
    if (const unsigned f = timers[2].flags & timers[2].mask & 7) return f & 2 ? 7 : f & 4 ? 8 : 9;
    if (const unsigned f = timers[1].flags & timers[1].mask & 0x27) return f & 0x20 ? 10 : f & 2 ? 11 : f & 4 ? 12 : 13;
    if (const unsigned f = timers[0].flags & timers[0].mask & 7) return f & 2 ? 14 : f & 4 ? 15 : 16;
    if ((spcr & 0x80) && (spsr & 0x80)) return 17;
    if ((ucsrb & 0x80) && fifoFill > 0) return 18;
    if ((ucsrb & 0x20) && (ucsra & 0x20)) return 19;
    if ((ucsrb & 0x40) && (ucsra & 0x40)) return 20;
    if ((adcsra & 0x18) == 0x18) return 21;
    if (eecr & 8) return 22;
    if ((twcr & 0x81) == 0x81) return 24;
    return 0;
}

void Core::interrupt(int vector)
{
    switch (vector) {   // taking it clears its flag, but for those a register clears
    case 1: intFlags &= static_cast<std::uint8_t>(~1); break;
    case 2: intFlags &= static_cast<std::uint8_t>(~2); break;
    case 3: case 4: case 5: pcFlags &= static_cast<std::uint8_t>(~(1 << (vector - 3))); break;
    case 6: wdt &= 0x7F; if (wdt & 8) wdt &= static_cast<std::uint8_t>(~0x40); break;
    case 7: timers[2].flags &= static_cast<std::uint8_t>(~2); break;
    case 8: timers[2].flags &= static_cast<std::uint8_t>(~4); break;
    case 9: timers[2].flags &= static_cast<std::uint8_t>(~1); break;
    case 10: timers[1].flags &= static_cast<std::uint8_t>(~0x20); break;
    case 11: timers[1].flags &= static_cast<std::uint8_t>(~2); break;
    case 12: timers[1].flags &= static_cast<std::uint8_t>(~4); break;
    case 13: timers[1].flags &= static_cast<std::uint8_t>(~1); break;
    case 14: timers[0].flags &= static_cast<std::uint8_t>(~2); break;
    case 15: timers[0].flags &= static_cast<std::uint8_t>(~4); break;
    case 16: timers[0].flags &= static_cast<std::uint8_t>(~1); break;
    case 17: spsr &= 0x7F; break;
    case 20: ucsra &= static_cast<std::uint8_t>(~0x40); break;
    case 21: adcsra &= static_cast<std::uint8_t>(~0x10); break;
    default: break;
    }
    m[sp--] = static_cast<std::uint8_t>(pcNow);
    m[sp--] = static_cast<std::uint8_t>(pcNow >> 8);
    fI = 0;
    pcNow = static_cast<unsigned>(vector) * 2;
    cycle += 4;
}

// --- the timers ----------------------------------------------------------------------------------------------
namespace {
constexpr int timerPins[3][2] = {{d6, d5}, {d9, d10}, {d11, d3}};
constexpr std::uint64_t far = ~std::uint64_t{0} >> 1;
}

void Core::setTimer(Timer& t)
{
    static constexpr int slow[8] = {-1, 0, 3, 6, 8, 10, -1, -1}, async[8] = {-1, 0, 3, 5, 6, 7, 8, 10};
    const int s = t.index == 2 ? async[t.b & 7] : slow[t.b & 7];
    t.running = s >= 0;
    if (s >= 0) t.shift = static_cast<std::uint8_t>(s), t.tick = cycle >> s;
    t.atBottom = false;
    if (t.index == 1) {
        struct Mode { int top; bool pwm, dual, atBottom, toggles; };
        static constexpr Mode modes[16] = {{0, false, false, false, false}, {255, true, true, false, false}, {511, true, true, false, false}, {1023, true, true, false, false},
                                           {1, false, false, false, false}, {255, true, false, false, false}, {511, true, false, false, false}, {1023, true, false, false, false},
                                           {2, true, true, true, false}, {1, true, true, true, true}, {2, true, true, false, false}, {1, true, true, false, true},
                                           {2, false, false, false, false}, {0, false, false, false, false}, {2, true, false, false, true}, {1, true, false, false, true}};
        const Mode& q = modes[(t.a & 3) | (t.b >> 1 & 12)];
        t.top = q.top, t.pwm = q.pwm, t.dual = q.dual, t.atBottom = q.atBottom, t.toggles = q.toggles;
    } else {
        const int mode = (t.a & 3) | (t.b >> 1 & 4);
        t.pwm = mode == 1 || mode == 3 || mode == 5 || mode == 7;
        t.dual = mode == 1 || mode == 5;
        t.top = mode == 2 || mode == 5 || mode == 7 ? 1 : 0;
        t.toggles = mode == 5 || mode == 7;
    }
    if (!t.dual) t.down = false;
    if (!t.pwm) latch(t);
    for (int ch = 0; ch < 2; ++ch) refresh(timerPins[t.index][ch], cycle);
}

void Core::timerFlag(Timer& t, std::uint8_t bits)
{
    const std::uint8_t fresh = static_cast<std::uint8_t>(bits & ~t.flags);
    t.flags |= bits;
    if ((adcsra & 0xA0) == 0xA0 && adcAt == never) {   // the converter may wait for it
        const int source = adcsrb & 7;
        if ((t.index == 0 && ((source == 3 && (fresh & 2)) || (source == 4 && (fresh & 1)))) || (t.index == 1 && ((source == 5 && (fresh & 4)) || (source == 6 && (fresh & 1)))))
            startAdc(false);
    }
}

std::uint8_t Core::wants(const Timer& t) const
{
    std::uint8_t w = t.mask;
    if ((adcsra & 0xA0) == 0xA0) {
        const int source = adcsrb & 7;
        if (t.index == 0) w |= source == 3 ? 2 : source == 4 ? 1 : 0;
        else if (t.index == 1) w |= source == 5 ? 4 : source == 6 ? 1 : 0;
    }
    return w;
}

void Core::match(Timer& t, int ch, std::uint64_t when)
{
    timerFlag(t, static_cast<std::uint8_t>(ch ? 4 : 2));
    const int com = t.com(ch);
    const std::size_t c = static_cast<std::size_t>(ch);
    if (com == 0) return;
    if (com == 1) {
        if (t.pwm && !(ch == 0 && t.toggles)) return;
        t.out[c] = !t.out[c];
    } else t.out[c] = (com == 3) != (t.dual && t.down);   // clear on a match, or set; the way down the other
    refresh(timerPins[t.index][ch], when);
}

void Core::bottom(Timer& t, std::uint64_t when)   // a single slope begins again
{
    for (int ch = 0; ch < 2; ++ch)
        if (const int com = t.com(ch); com >= 2) t.out[static_cast<std::size_t>(ch)] = com == 2, refresh(timerPins[t.index][ch], when);
}

void Core::advance(Timer& t, std::uint64_t to)
{
    if (!t.running) return;
    const std::uint64_t last = to >> t.shift;
    while (t.tick < last) {
        const std::uint64_t left = last - t.tick;
        const unsigned c = t.count, top = t.limit(), A = t.live[0], B = t.live[1];
        if (!t.dual) {
            const unsigned end = c <= top ? top : t.max, wrap = end - c + 1;
            const unsigned toA = A >= c && A <= end ? A - c + 1 : wrap + 1, toB = B >= c && B <= end ? B - c + 1 : wrap + 1;
            const unsigned d = std::min({wrap, toA, toB});
            if (d > left) { t.count = static_cast<std::uint16_t>(c + left), t.tick = last; return; }
            t.tick += d;
            const std::uint64_t when = t.tick << t.shift;
            t.count = static_cast<std::uint16_t>(c + d);
            if (d == toA) match(t, 0, when);
            if (d == toB) match(t, 1, when);
            if (d == wrap) {
                t.count = 0;
                if (t.pwm) latch(t), bottom(t, when), timerFlag(t, 1);
                else if (end == t.max) timerFlag(t, 1);
                if (t.top == 2) timerFlag(t, 0x20);
            }
        } else {
            const unsigned T = std::max(top, 1u);
            if (!t.down && c >= T) { t.down = true; if (!t.atBottom) latch(t); continue; }
            const unsigned none = 0x20000, turn = t.down ? c : T - c;
            const auto away = [&](unsigned x) { return t.down ? (x <= c && x > 0 ? c - x + 1 : none) : (x >= c && x < T ? x - c + 1 : none); };
            const unsigned toA = away(A), toB = away(B), d = std::min({turn, toA, toB});
            if (d > left) { t.count = static_cast<std::uint16_t>(t.down ? c - left : c + left), t.tick = last; return; }
            t.tick += d;
            const std::uint64_t when = t.tick << t.shift;
            t.count = static_cast<std::uint16_t>(t.down ? c - d : c + d);
            if (d == toA) match(t, 0, when);
            if (d == toB) match(t, 1, when);
            if (d == turn) {
                if (t.down) {
                    t.down = false, timerFlag(t, 1);
                    if (t.atBottom) latch(t);
                } else {
                    t.down = true;
                    if (!t.atBottom) latch(t);
                    if (t.top == 2) timerFlag(t, 0x20);
                }
            }
        }
    }
}

std::uint64_t Core::due(const Timer& t) const   // the next moment something wanted may happen; looked at again there
{
    const std::uint8_t w = static_cast<std::uint8_t>(wants(t) & ~(t.flags & t.mask));
    if (!t.running || !w) return never;
    const unsigned c = t.count, top = t.limit(), A = t.live[0], B = t.live[1];
    unsigned d;
    if (!t.dual) {
        const unsigned end = c <= top ? top : t.max;
        d = end - c + 1;
        if ((w & 2) && A >= c && A <= end) d = std::min(d, A - c + 1);
        if ((w & 4) && B >= c && B <= end) d = std::min(d, B - c + 1);
    } else {
        const unsigned T = std::max(top, 1u);
        if (!t.down && c >= T) d = 1;
        else {
            d = t.down ? c : T - c;
            for (int ch = 0; ch < 2; ++ch)
                if (const unsigned x = ch ? B : A; w & (ch ? 4 : 2)) {
                    if (t.down ? x <= c && x > 0 : x >= c && x < T) d = std::min(d, (t.down ? c - x : x - c) + 1);
                }
        }
        d = std::max(d, 1u);
    }
    return (t.tick + d) << t.shift;
}

// --- the pins --------------------------------------------------------------------------------------------------
void Core::wire(const std::array<float, sources>& left, const std::array<float, sources>& right)
{
    float l = 0.0f, r = 0.0f;
    for (std::size_t s = 0; s < sources; ++s) l += (left[s] - heardL[s]) * level[s], r += (right[s] - heardR[s]) * level[s];
    heardL = left, heardR = right;
    if (l != 0.0f || r != 0.0f) sound.add(zeroAt + static_cast<double>(cycle - zero) * per, l, r);
}

void Core::emit(int source, float to, std::uint64_t when)
{
    const std::size_t s = static_cast<std::size_t>(source);
    const float d = to - level[s];
    if (d == 0.0f) return;
    level[s] = to;
    if (heardL[s] != 0.0f || heardR[s] != 0.0f) sound.add(zeroAt + static_cast<double>(static_cast<std::int64_t>(when - zero)) * per, d * heardL[s], d * heardR[s]);
}

bool Core::pulses(int pin) const
{
    for (const Timer& t : timers)
        for (int ch = 0; ch < 2; ++ch)
            if (timerPins[t.index][ch] == pin) return t.com(ch) >= 2 || (t.com(ch) == 1 && (!t.pwm || (ch == 0 && t.toggles)));
    return false;
}

void Core::refresh(int pin, std::uint64_t when)
{
    const std::size_t p = portOf(pin);
    bool high = false;
    if (ddr[p] >> bitOf(pin) & 1) {
        high = port[p] >> bitOf(pin) & 1;
        for (const Timer& t : timers)
            for (int ch = 0; ch < 2; ++ch)
                if (timerPins[t.index][ch] == pin && (t.com(ch) >= 2 || (t.com(ch) == 1 && (!t.pwm || (ch == 0 && t.toggles))))) high = t.out[static_cast<std::size_t>(ch)];
    }
    emit(pin, high ? 1.0f : 0.0f, when);
}

float Core::shown(int pin) const
{
    const std::size_t p = portOf(pin);
    if (!(ddr[p] >> bitOf(pin) & 1)) return (pinsRead(p) >> bitOf(pin) & 1) ? 1.0f : 0.0f;
    for (const Timer& t : timers)
        for (int ch = 0; ch < 2; ++ch)
            if (timerPins[t.index][ch] == pin && t.com(ch) >= 2 && t.pwm) {
                const float v = static_cast<float>(t.ocr[static_cast<std::size_t>(ch)]) / static_cast<float>(std::max(t.limit(), 1u));
                return std::clamp(t.com(ch) == 3 ? 1.0f - v : v, 0.0f, 1.0f);
            }
    return level[static_cast<std::size_t>(pin)];
}

std::uint8_t Core::pinsRead(std::size_t p) const
{
    std::uint8_t v = 0;
    for (int b = 0; b < 8; ++b) {
        const int pin = pinAt(p, b);
        if (pin < 0) continue;
        const bool out = ddr[p] >> b & 1;
        const int o = outside[static_cast<std::size_t>(pin)];
        if (out ? level[static_cast<std::size_t>(pin)] > 0.5f : o >= 0 ? o == 1 : (port[p] >> b & 1)) v |= static_cast<std::uint8_t>(1 << b);
    }
    return v;
}

void Core::hold(int pin, int to)
{
    std::int8_t& o = outside[static_cast<std::size_t>(pin)];
    if (o == to) return;
    const std::size_t p = portOf(pin);
    const std::uint8_t before = pinsRead(p);
    o = static_cast<std::int8_t>(to);
    const std::uint8_t after = pinsRead(p);
    if (before == after) return;
    if (m[0x6B + p] & (before ^ after)) pcFlags |= static_cast<std::uint8_t>(1 << p);
    if (pin == 2 || pin == 3) {
        const int sense = m[0x69] >> (pin == 2 ? 0 : 2) & 3;
        const bool high = after >> pin & 1;
        if (sense == 1 || (sense == 3 && high) || ((sense == 2 || sense == 0) && !high)) intFlags |= static_cast<std::uint8_t>(pin == 2 ? 1 : 2);
    }
}

void Core::analog(int channel, int value) { volts[static_cast<std::size_t>(channel & 7)] = static_cast<std::uint16_t>(std::clamp(value, 0, 1023)); }

// --- the converter ---------------------------------------------------------------------------------------------
void Core::startAdc(bool)
{
    const int by = std::max(adcsra & 7, 1);
    admuxHeld = admux;
    adcAt = cycle + (std::uint64_t{adcWarm ? 13u : 25u} << by);
    adcWarm = true;
    adcsra |= 0x40;
}

void Core::adcDone()
{
    const int channel = admuxHeld & 15;
    unsigned v = channel < 8 ? volts[static_cast<std::size_t>(channel)] : channel == 8 ? 352 : channel == 14 ? 225 : 0;   // its warmth; 1.1 V of 5
    if ((admuxHeld >> 6) == 3 && channel < 8) v = std::min(1023u, v * 50 / 11);   // against 1.1 V
    adc = static_cast<std::uint16_t>((admuxHeld & 0x20) ? v << 6 : v);
    adcAt = never;
    adcsra = static_cast<std::uint8_t>((adcsra & ~0x40) | 0x10);
    if ((adcsra & 0xA0) == 0xA0 && (adcsrb & 7) == 0) startAdc(false);
}

// --- the serial ports --------------------------------------------------------------------------------------------
bool Core::serialIn(std::uint8_t byte)
{
    if (!listens() || rxHead - rxTail >= rx.size()) return false;
    rx[rxHead++ % rx.size()] = byte;
    if (rxAt == never && fifoFill < 2) rxAt = cycle + byteTime();
    return true;
}

unsigned Core::serialOut(char* to, unsigned most)
{
    unsigned n = 0;
    while (n < most && saidTail != saidHead) to[n++] = said[saidTail++ % said.size()];
    return n;
}

void Core::spiByte(std::uint8_t b, std::uint64_t when)   // an MCP4901 .. MCP4922: 16 bits, from its select line's fall on
{
    if (spiCount++ % 2 == 0) { spiFirst = b; return; }
    const unsigned w = static_cast<unsigned>(spiFirst) << 8 | b;
    const int to = w & 0x8000 ? spiB : spiA;
    const float v = w & 0x1000 ? std::min(1.0f, static_cast<float>(w & 0xFFF) / 4095.0f * (w & 0x2000 ? 1.0f : 2.0f)) : 0.0f;
    ++moves[static_cast<std::size_t>(to)];
    emit(to, v, when);
}

void Core::twiStep()
{
    twiAt = never;
    if (twcr & 0x20) twsr = static_cast<std::uint8_t>((twsr & 3) | (twiState == 0 ? 0x08 : 0x10)), twiState = 1;
    else if (twiState == 1) {
        const bool here = (twdr >> 1 & 0x78) == 0x60 && !(twdr & 1);   // an MCP4725, whichever address it has
        twiState = here ? 2 : 3, twiBytes = 0, twiFull = false;
        twsr = static_cast<std::uint8_t>((twsr & 3) | (here ? 0x18 : (twdr & 1) ? 0x48 : 0x20));
    } else {
        if (twiState == 2) twiData(twdr);
        twsr = static_cast<std::uint8_t>((twsr & 3) | (twiState == 2 ? 0x28 : 0x30));
    }
    twcr |= 0x80;
}

void Core::twiData(std::uint8_t b)
{
    const int k = twiBytes++;
    if (k == 0 && (b & 0xC0)) { twiFull = true; return; }   // a command, then values of two bytes
    unsigned v;
    if (twiFull) {
        if (k % 2 == 1) { twiFirst = b; return; }
        v = static_cast<unsigned>(twiFirst) << 4 | b >> 4;
    } else {
        if (k % 2 == 0) { twiFirst = b; return; }
        v = static_cast<unsigned>(twiFirst & 15) << 8 | b;
    }
    const float to = static_cast<float>(v & 0xFFF) / 4095.0f;
    ++moves[i2c];
    emit(i2c, to, cycle);
}

// --- the registers ----------------------------------------------------------------------------------------------
std::uint8_t Core::read(std::uint16_t at)
{
    const auto low = [this](unsigned v) { temp = static_cast<std::uint8_t>(v >> 8); return static_cast<std::uint8_t>(v); };
    const auto timer = [this](std::size_t i) -> Timer& { advance(timers[i], cycle); return timers[i]; };
    switch (at) {
    case 0x23: case 0x26: case 0x29: {
        for (Timer& t : timers) if (t.a & 0xF0) advance(t, cycle);
        return pinsRead(static_cast<std::size_t>(at - 0x23) / 3);
    }
    case 0x24: case 0x27: case 0x2A: return ddr[static_cast<std::size_t>(at - 0x24) / 3];
    case 0x25: case 0x28: case 0x2B: return port[static_cast<std::size_t>(at - 0x25) / 3];
    case 0x35: case 0x36: case 0x37: return timer(static_cast<std::size_t>(at - 0x35)).flags;
    case 0x3B: return pcFlags;
    case 0x3C: return intFlags;
    case 0x3F: return static_cast<std::uint8_t>(eecr & 0xF9);
    case 0x40: return eedr;
    case 0x41: return static_cast<std::uint8_t>(eear);
    case 0x42: return static_cast<std::uint8_t>(eear >> 8);
    case 0x44: case 0xB0: return timers[at == 0xB0 ? 2 : 0].a;
    case 0x45: case 0xB1: return timers[at == 0xB1 ? 2 : 0].b;
    case 0x46: case 0xB2: return static_cast<std::uint8_t>(timer(at == 0xB2 ? 2 : 0).count);
    case 0x47: case 0xB3: return static_cast<std::uint8_t>(timers[at == 0xB3 ? 2 : 0].ocr[0]);
    case 0x48: case 0xB4: return static_cast<std::uint8_t>(timers[at == 0xB4 ? 2 : 0].ocr[1]);
    case 0x4C: return spcr;
    case 0x4D: if (spiAt <= cycle) settle(); return spsr;
    case 0x4E: if (spiAt <= cycle) settle(); spsr &= 0x7F; return spdr;
    case 0x5D: return static_cast<std::uint8_t>(sp);
    case 0x5E: return static_cast<std::uint8_t>(sp >> 8);
    case 0x5F: return sreg();
    case 0x60: return wdt;
    case 0x6E: case 0x6F: case 0x70: return timers[static_cast<std::size_t>(at - 0x6E)].mask;
    case 0x78: if (adcAt <= cycle) adcDone(); return static_cast<std::uint8_t>(adc);
    case 0x79: return static_cast<std::uint8_t>(adc >> 8);
    case 0x7A: if (adcAt <= cycle) adcDone(); return adcsra;
    case 0x7B: return adcsrb;
    case 0x7C: return admux;
    case 0x80: return timers[1].a;
    case 0x81: return timers[1].b;
    case 0x84: return low(timer(1).count);
    case 0x85: case 0x87: return temp;
    case 0x86: return low(timers[1].icr);
    case 0x88: return static_cast<std::uint8_t>(timers[1].ocr[0]);
    case 0x89: return static_cast<std::uint8_t>(timers[1].ocr[0] >> 8);
    case 0x8A: return static_cast<std::uint8_t>(timers[1].ocr[1]);
    case 0x8B: return static_cast<std::uint8_t>(timers[1].ocr[1] >> 8);
    case 0xB8: return twbr;
    case 0xB9: if (twiAt <= cycle) twiStep(); return twsr;
    case 0xBB: return twdr;
    case 0xBC: if (twiAt <= cycle) twiStep(); return twcr;
    case 0xC0: if (std::min(rxAt, txAt) <= cycle) settle(); return static_cast<std::uint8_t>((ucsra & 0x7F) | (fifoFill > 0 ? 0x80 : 0));
    case 0xC1: return ucsrb;
    case 0xC2: return ucsrc;
    case 0xC4: return static_cast<std::uint8_t>(ubrr);
    case 0xC5: return static_cast<std::uint8_t>(ubrr >> 8);
    case 0xC6: {
        const std::uint8_t v = fifo[0];
        if (fifoFill > 0) fifo[0] = fifo[1], --fifoFill;
        if (rxAt == never && rxTail != rxHead) rxAt = cycle + byteTime(), limit = 0;
        return v;
    }
    default: return m[at];
    }
}

void Core::write(std::uint16_t at, std::uint8_t v)
{
    const auto timer = [this](std::size_t i) -> Timer& { advance(timers[i], cycle); return timers[i]; };
    const auto compare = [&](std::size_t i, std::size_t ch, std::uint16_t to) {
        Timer& t = timer(i);
        if (t.ocr[ch] != to) ++moves[static_cast<std::size_t>(timerPins[i][ch])];
        t.ocr[ch] = to;
        if (!t.pwm || !t.running) t.live[ch] = to, limit = 0;   // else at the next slope
    };
    switch (at) {
    case 0x23: case 0x26: case 0x29: write(static_cast<std::uint16_t>(at + 2), static_cast<std::uint8_t>(port[static_cast<std::size_t>(at - 0x23) / 3] ^ v)); return;
    case 0x24: case 0x27: case 0x2A:
    case 0x25: case 0x28: case 0x2B: {
        const std::size_t p = static_cast<std::size_t>(at - 0x23) / 3;
        std::uint8_t& to = (at - 0x23) % 3 == 1 ? ddr[p] : port[p];
        const unsigned changed = to ^ v, fell = to & ~v & ddr[p];
        if (!changed) return;
        for (Timer& t : timers) if (t.a & 0xF0) advance(t, cycle);
        to = v;
        for (int b = 0; b < 8; ++b)
            if (changed >> b & 1)
                if (const int pin = pinAt(p, b); pin >= 0) {
                    const float was = level[static_cast<std::size_t>(pin)];
                    refresh(pin, cycle);
                    if (level[static_cast<std::size_t>(pin)] != was) ++moves[static_cast<std::size_t>(pin)];
                }
        if (fell) spiCount = 0;   // it may be the converter's select line, whichever pin that is
        return;
    }
    case 0x35: case 0x36: case 0x37: { Timer& t = timer(static_cast<std::size_t>(at - 0x35)); t.flags &= static_cast<std::uint8_t>(~v); limit = 0; return; }
    case 0x3B: pcFlags &= static_cast<std::uint8_t>(~v); return;
    case 0x3C: intFlags &= static_cast<std::uint8_t>(~v); return;
    case 0x3F:
        if (v & 1) eedr = eeprom[eear & 1023];
        if ((v & 2) && (eecr & 4)) {
            const int how = v >> 4 & 3;
            std::uint8_t& e = eeprom[eear & 1023];
            e = how == 1 ? 0xFF : how == 2 ? static_cast<std::uint8_t>(e & eedr) : eedr;
        }
        eecr = v & 0x3C;
        limit = 0;
        return;
    case 0x40: eedr = v; return;
    case 0x41: eear = static_cast<std::uint16_t>((eear & 0xFF00) | v); return;
    case 0x42: eear = static_cast<std::uint16_t>((eear & 0xFF) | (v & 3) << 8); return;
    case 0x44: case 0xB0: { Timer& t = timer(at == 0xB0 ? 2 : 0); if (t.a != v) t.a = v, setTimer(t); limit = 0; return; }
    case 0x45: case 0xB1: { Timer& t = timer(at == 0xB1 ? 2 : 0); if (t.b != (v & 15)) t.b = v & 15, setTimer(t); limit = 0; return; }
    case 0x46: case 0xB2: timer(at == 0xB2 ? 2 : 0).count = v; limit = 0; return;
    case 0x47: case 0xB3: compare(at == 0xB3 ? 2 : 0, 0, v); return;
    case 0x48: case 0xB4: compare(at == 0xB4 ? 2 : 0, 1, v); return;
    case 0x4C: spcr = v; limit = 0; return;
    case 0x4D: spsr = static_cast<std::uint8_t>((spsr & 0xC0) | (v & 1)); return;
    case 0x4E:
        if (!(spcr & 0x40)) return;
        if (spiAt <= cycle) settle();
        if (spiAt != never) { spsr |= 0x40; return; }   // one is still on its way: lost, as in the chip
        spdr = v, spsr &= 0x3F;
        { static constexpr unsigned slow[4] = {4, 16, 64, 128}; spiAt = cycle + 8 * slow[spcr & 3] / ((spsr & 1) ? 2 : 1); }
        limit = 0;
        return;
    case 0x5D: sp = static_cast<std::uint16_t>((sp & 0xFF00) | v); return;
    case 0x5E: sp = static_cast<std::uint16_t>((sp & 0xFF) | v << 8); return;
    case 0x5F: { const bool was = fI != 0; setSreg(v); if (fI && !was) oneMore = true, limit = 0; return; }
    case 0x60:
        wdt = static_cast<std::uint8_t>((v & 0x6F) | (wdt & 0x80 & ~v));
        dogAt = wdt & 0x48 ? cycle + dogTime() : never;
        limit = 0;
        return;
    case 0x6E: case 0x6F: case 0x70: timer(static_cast<std::size_t>(at - 0x6E)).mask = v & 0x27; limit = 0; return;
    case 0x7A: {
        const bool start = (v & 0xC0) == 0xC0 && adcAt == never;
        adcsra = static_cast<std::uint8_t>((v & 0xAF) | (adcsra & 0x10 & ~v) | (adcAt != never ? 0x40 : 0));
        if (!(v & 0x80)) adcAt = never, adcWarm = false, adcsra &= static_cast<std::uint8_t>(~0x40);
        else if (start) startAdc(true);
        limit = 0;
        return;
    }
    case 0x7B: adcsrb = v; limit = 0; return;
    case 0x7C: admux = v; return;
    case 0x80: { Timer& t = timer(1); if (t.a != v) t.a = v, setTimer(t); limit = 0; return; }
    case 0x81: { Timer& t = timer(1); if (t.b != v) t.b = v, setTimer(t); limit = 0; return; }
    case 0x85: case 0x87: case 0x89: case 0x8B: temp = v; return;
    case 0x84: timer(1).count = static_cast<std::uint16_t>(temp << 8 | v); limit = 0; return;
    case 0x86: timer(1).icr = static_cast<std::uint16_t>(temp << 8 | v); limit = 0; return;
    case 0x88: compare(1, 0, static_cast<std::uint16_t>(temp << 8 | v)); return;
    case 0x8A: compare(1, 1, static_cast<std::uint16_t>(temp << 8 | v)); return;
    case 0xB8: twbr = v; return;
    case 0xB9: twsr = static_cast<std::uint8_t>((twsr & 0xF8) | (v & 3)); return;
    case 0xBB: twdr = v; return;
    case 0xBC:
        twcr = static_cast<std::uint8_t>((v & 0x65) | (twcr & 0x80 & ~v));
        if (!(v & 4)) twiAt = never, twiState = 0;
        else if (v & 0x80) {   // on with it
            if (v & 0x10) twiState = 0, twsr |= 0xF8, twiAt = never;   // STOP
            const std::uint64_t bit = 16 + 2 * std::uint64_t{twbr} * (std::uint64_t{1} << (2 * (twsr & 3)));
            if (v & 0x20) twiAt = cycle + bit;
            else if (!(v & 0x10)) twiAt = cycle + 9 * bit;
        }
        limit = 0;
        return;
    case 0xC0: ucsra = static_cast<std::uint8_t>((ucsra & 0x7C & ~(v & 0x40)) | (v & 3)); return;
    case 0xC1: ucsrb = v; if (!(v & 0x10)) fifoFill = 0, rxTail = rxHead, rxAt = never; limit = 0; return;
    case 0xC2: ucsrc = v; return;
    case 0xC4: ubrr = static_cast<std::uint16_t>((ubrr & 0xF00) | v); return;
    case 0xC5: ubrr = static_cast<std::uint16_t>((ubrr & 0xFF) | (v & 15) << 8); return;
    case 0xC6:
        if (!(ucsrb & 8)) return;
        if (txAt <= cycle) settle();
        if (txAt == never) txNow = v, txAt = cycle + byteTime();
        else if (!txWaits) txNext = v, txWaits = true, ucsra &= static_cast<std::uint8_t>(~0x20);
        ucsra &= static_cast<std::uint8_t>(~0x40);
        limit = 0;
        return;
    default: m[at] = v; if (at == 0x3D || at == 0x68) limit = 0; return;
    }
}

}  // namespace avr
