/// @file Engine.cpp
/// @brief The XIAO MIDI Synthesizer firmware's engine: parser, shadow, layer and queue (Engine.hpp).
#include "Engine.hpp"

#include <cmath>
#include <cstring>
#include <initializer_list>

namespace xiao {

namespace {

int clamp7(int v) { return v < 0 ? 0 : (v > 127 ? 127 : v); }

/// @brief Data bytes a channel or system common status takes.
int dataBytes(std::uint8_t status)
{
    switch (status & 0xF0) {
    case 0xC0:
    case 0xD0: return 1;
    case 0xF0:
        return status == 0xF1 || status == 0xF3 ? 1 : (status == 0xF2 ? 2 : 0);
    default: return 2;
    }
}

/// @brief Whether a newer value of this controller may replace a waiting one: not bank select,
///        switches, data entry, parameter selection or channel mode messages, whose order matters.
bool coalescible(int cc)
{
    return !(cc == 0 || cc == 32 || cc == 6 || cc == 38 || (cc >= 64 && cc <= 69) || cc >= 96);
}

constexpr std::uint8_t fwDefaults[Engine::fwCount] = {Engine::modeOff, 15, 0, 8, 64, 127, 0, 60, 0};
constexpr std::uint8_t toneNrpns[] = {0x08, 0x09, 0x0A, 0x20, 0x21, 0x63, 0x64, 0x66};   ///< GS NRPN 01xxh tone edits

}  // namespace

Engine::Engine(Io& board) : io(board)
{
    clearChipState(true);
}

// ------------------------------------------------------------------------------------------
// state

void Engine::clearChipState(bool firmwareToo)
{
    for (auto& p : parts) {
        std::memset(p.cc, 0, sizeof p.cc);
        std::memset(p.ccSet, 0, sizeof p.ccSet);
        p.program = -1;
        p.bank = p.bankLsb = 0;
        p.bankSet = p.bankLsbSet = p.mono = p.monoSet = false;
        p.selValid = false;
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < paramCount; ++i)
        if (!firmwareToo && !params[i].rpn && params[i].msb == fwMsb) params[kept++] = params[i];
    paramCount = kept;
    gsCount = 0;
    masterSet = false;
    if (firmwareToo)
        for (auto& c : fw) std::memcpy(c, fwDefaults, sizeof fwDefaults);
    std::memset(partnerNote, -1, sizeof partnerNote);
}

void Engine::changed()
{
    dirty = true;
    lastChange = io.now();
}

void Engine::setCc(int ch, int cc, int v)
{
    Part& p = parts[ch];
    p.cc[cc] = static_cast<std::uint8_t>(v);
    p.ccSet[cc >> 3] |= static_cast<std::uint8_t>(1u << (cc & 7));
    changed();
}

void Engine::unsetCc(int ch, int cc) { parts[ch].ccSet[cc >> 3] &= static_cast<std::uint8_t>(~(1u << (cc & 7))); }

int Engine::storedCc(int ch, int cc) const
{
    const Part& p = parts[ch & 15];
    return (p.ccSet[cc >> 3] >> (cc & 7)) & 1 ? p.cc[cc] : -1;
}

int Engine::ccOr(int ch, int cc, int fallback) const
{
    const int v = storedCc(ch, cc);
    return v < 0 ? fallback : v;
}

Engine::ParamEntry* Engine::findParam(int ch, bool rpn, int msb, int lsb)
{
    for (std::size_t i = 0; i < paramCount; ++i) {
        ParamEntry& e = params[i];
        if (e.ch == ch && e.rpn == rpn && e.msb == msb && e.lsb == lsb) return &e;
    }
    return nullptr;
}

const Engine::ParamEntry* Engine::findParam(int ch, bool rpn, int msb, int lsb) const
{
    return const_cast<Engine*>(this)->findParam(ch, rpn, msb, lsb);
}

int Engine::storedParam(int ch, bool rpn, int msb, int lsb) const
{
    const ParamEntry* e = findParam(ch, rpn, msb, lsb);
    return e ? e->val : -1;
}

int Engine::paramOr(int ch, bool rpn, int msb, int lsb, int fallback) const
{
    const int v = storedParam(ch, rpn, msb, lsb);
    return v < 0 ? fallback : v;
}

void Engine::storeParam(int ch, bool rpn, int msb, int lsb, int v)
{
    if (ParamEntry* e = findParam(ch, rpn, msb, lsb)) {
        e->val = static_cast<std::uint8_t>(v);
    } else if (paramCount < maxParams) {
        params[paramCount++] = {static_cast<std::uint8_t>(ch), static_cast<std::uint8_t>(rpn), static_cast<std::uint8_t>(msb),
                                static_cast<std::uint8_t>(lsb), static_cast<std::uint8_t>(v)};
    } else {
        return;   // full: it still reaches the chip, it just is not kept
    }
    changed();
}

void Engine::storeGs(const std::uint8_t* m, std::size_t n)
{
    // F0 41 dev 42 12 a1 a2 a3 data... sum F7
    const std::size_t dn = n - 10;
    if (n < 11 || dn > sizeof gs[0].d) return;
    const int a1 = m[5], a2 = m[6], a3 = m[7];
    // the newest write of an address wins: drop what it overlaps, and keep the order of writing
    std::size_t kept = 0;
    for (std::size_t i = 0; i < gsCount; ++i) {
        const GsEntry& e = gs[i];
        const bool overlaps = e.a1 == a1 && e.a2 == a2 && e.a3 < a3 + static_cast<int>(dn) && a3 < e.a3 + e.n;
        if (!overlaps) gs[kept++] = e;
    }
    gsCount = kept;
    if (gsCount == maxGs) return;
    GsEntry& e = gs[gsCount++];
    e.dev = m[2];
    e.a1 = static_cast<std::uint8_t>(a1);
    e.a2 = static_cast<std::uint8_t>(a2);
    e.a3 = static_cast<std::uint8_t>(a3);
    e.n = static_cast<std::uint8_t>(dn);
    std::memcpy(e.d, m + 8, dn);
    changed();
}

// ------------------------------------------------------------------------------------------
// input

void Engine::fromHost(const std::uint8_t* bytes, std::size_t n)
{
    for (std::size_t i = 0; i < n; ++i) feed(bytes[i]);
}

bool Engine::wantsInput() const { return !replay.active && queueFree() >= 128 && poolSize - pUsed >= 2 * maxSysex + 64; }

void Engine::feed(std::uint8_t b)
{
    Parser& p = parser;
    if (b >= 0xF8) return;   // real time: clock, start, stop, sensing, reset - nothing the chip needs
    if (b == 0xF0) {
        p.inSysex = true;
        p.overflow = false;
        p.sysexLen = 0;
        p.sysex[p.sysexLen++] = b;
        p.status = 0;
        return;
    }
    if (b == 0xF7) {
        if (p.inSysex && !p.overflow && p.sysexLen < maxSysex) {
            p.sysex[p.sysexLen++] = b;
            message(p.sysex, p.sysexLen);
        }
        p.inSysex = false;
        return;
    }
    if (b & 0x80) {
        p.inSysex = false;   // a status inside SysEx ends it, unfinished: dropped
        p.status = b;
        p.have = 0;
        if (b == 0xF6) {     // tune request: nothing to wait for
            message(&b, 1);
            p.status = 0;
        }
        return;
    }
    if (p.inSysex) {
        if (p.sysexLen < maxSysex - 1) p.sysex[p.sysexLen++] = b;
        else p.overflow = true;
        return;
    }
    if (!p.status) return;   // data with no status: the boot ROM's log, a cable plugged in mid-message
    p.data[p.have++] = b;
    if (p.have < dataBytes(p.status)) return;
    const std::uint8_t m[3] = {p.status, p.data[0], p.data[1]};
    p.have = 0;
    const std::uint8_t status = p.status;
    if (status >= 0xF0) p.status = 0;   // no running status for system common
    message(m, 1 + static_cast<std::size_t>(dataBytes(status)));
}

void Engine::message(const std::uint8_t* m, std::size_t n)
{
    if (m[0] == 0xF0) sysex(m, n);
    else if (m[0] < 0xF0) channelMessage(m, n);
    else emit(m, n);   // system common: the chip ignores it, but it is not ours to drop
}

void Engine::channelMessage(const std::uint8_t* m, std::size_t n)
{
    const int st = m[0] & 0xF0, ch = m[0] & 0x0F;
    Part& p = parts[ch];
    switch (st) {
    case 0x90:
        if (m[2]) focusChannel = ch;
        break;
    case 0xC0:
        p.program = m[1];
        focusChannel = ch;
        changed();
        break;
    case 0xB0: {
        const int cc = m[1], v = m[2];
        switch (cc) {
        case 99:
        case 101:
            p.selMsb = static_cast<std::uint8_t>(v);
            p.selRpn = cc == 101;
            p.selValid = !(p.selRpn && p.selMsb == 127 && p.selLsb == 127);
            return;
        case 98:
        case 100:
            p.selLsb = static_cast<std::uint8_t>(v);
            p.selRpn = cc == 100;
            p.selValid = !(p.selRpn && p.selMsb == 127 && p.selLsb == 127);
            return;
        case 6:
            if (p.selValid) param(ch, p.selRpn, p.selMsb, p.selLsb, v, true);
            return;
        case 38:   // data entry LSB, increment, decrement: nothing the chip takes
        case 96:
        case 97: return;
        case 0:
            p.bank = static_cast<std::uint8_t>(v);
            p.bankSet = true;
            changed();
            break;
        case 32:
            p.bankLsb = static_cast<std::uint8_t>(v);
            p.bankLsbSet = true;
            changed();
            break;
        case 121:   // reset all controllers: what GM says it resets, and the selection
            unsetCc(ch, 1);
            unsetCc(ch, 11);
            p.selValid = false;
            changed();
            break;
        case 126:
        case 127:
            p.mono = cc == 126;
            p.monoSet = true;
            changed();
            break;
        case 64:   // pedals and the like are of the moment, not of the sound
        case 66:
        case 67:
        case 120:
        case 122:
        case 123:
        case 124:
        case 125: break;
        default: setCc(ch, cc, v); break;
        }
        break;
    }
    default: break;
    }
    route(m, n);
}

void Engine::param(int ch, bool rpn, int msb, int lsb, int v, bool store)
{
    if (!rpn && msb == fwMsb) {   // the firmware's own: never to the chip
        if (lsb >= fwCount) return;
        if (store) storeParam(ch, false, msb, lsb, v);
        routeFw(ch, lsb, v, false);
        return;
    }
    if (!rpn && msb == 0x37) {   // the chip's own (Dream): one for all channels
        if (lsb == 0x5F && v == 0x45) {   // 45h: "reset all" - the chip starts again
            emitParam(ch, false, msb, lsb, v);
            chipReset(false);
            return;
        }
        if (store) storeParam(0, false, msb, lsb, v);
        emitParam(ch, false, msb, lsb, v);
        return;
    }
    if (store) storeParam(ch, rpn, msb, lsb, v);
    routeParam(ch, rpn, msb, lsb, v);
}

void Engine::sysex(const std::uint8_t* m, std::size_t n)
{
    if (n >= 6 && m[1] == 0x7E && m[3] == 0x06 && m[4] == 0x01) {   // identity request
        const std::uint8_t reply[] = {0xF0, 0x7E, 0x7F, 0x06, 0x02, manufacturer, device, 0x00, 0x01, 0x00,
                                      version[0], version[1], version[2], version[3], 0xF7};
        if (io.hostRoom() >= sizeof reply) io.toHost(reply, sizeof reply);
        return;
    }
    if (n >= 6 && m[1] == 0x7E && m[3] == 0x09) {   // GM system on (or off): a reset
        emit(m, n);
        chipReset(false);
        return;
    }
    if (n == 8 && m[1] == 0x7F && m[3] == 0x04 && m[4] == 0x01) {   // master volume
        masterLsb = m[5];
        masterMsb = m[6];
        masterSet = true;
        changed();
        emit(m, n);
        return;
    }
    if (n >= 5 && m[1] == manufacturer && m[2] == device) {
        command(m, n);
        return;
    }
    if (n >= 11 && m[1] == 0x41 && m[3] == 0x42 && m[4] == 0x12) {   // Roland GS, DT1
        if (m[5] == 0x40 && m[6] == 0x00 && m[7] == 0x7F) {   // GS reset
            emit(m, n);
            chipReset(false);
            return;
        }
        storeGs(m, n);
    }
    emit(m, n);
}

void Engine::command(const std::uint8_t* m, std::size_t n)
{
    const int cmd = m[3];
    const int arg = n > 5 ? m[4] : 0;
    switch (cmd) {
    case cmdDump:
        dump = Cursor{};
        dump.active = true;
        dumpChannel = arg & 15;
        break;
    case cmdPlay: {
        if (n < 7) break;
        const auto stop = [this] {
            const std::uint8_t off[3] = {static_cast<std::uint8_t>(0x80 | playChannel), static_cast<std::uint8_t>(playNote), 64};
            route(off, 3);
            playChannel = -1;
        };
        if (playChannel >= 0) stop();
        playChannel = m[4] & 15;
        playNote = m[5] & 127;
        const std::uint8_t on[3] = {static_cast<std::uint8_t>(0x90 | playChannel), static_cast<std::uint8_t>(playNote), 100};
        route(on, 3);
        playOff = io.now() + playMs;
        break;
    }
    case cmdLoader: io.toLoader(); break;
    case cmdSlotInfo:
        ack(cmd, arg, arg < slots && io.load(arg, scratch, sizeof scratch) > 0);
        break;
    case cmdStore: {
        bool ok = false;
        if (arg < slots) {
            const std::size_t len = serialise(scratch, sizeof scratch);
            ok = len && io.save(arg, scratch, len);
        }
        ack(cmd, arg, ok);
        break;
    }
    case cmdRecall: {
        bool ok = false;
        if (arg < slots) {
            const std::size_t len = io.load(arg, scratch, sizeof scratch);
            if (len && parse(scratch, len, false)) {
                for (int ch = 0; ch < 16; ++ch) releasePartner(ch);
                resetChip();
                parse(scratch, len, true);
                replay = Cursor{};
                replay.active = true;
                changed();
                ok = true;
            }
        }
        ack(cmd, arg, ok);
        if (ok) {
            dump = Cursor{};
            dump.active = true;
        }
        break;
    }
    case cmdInit:
        for (int ch = 0; ch < 16; ++ch) releasePartner(ch);
        resetChip();
        clearChipState(true);
        changed();
        ack(cmd, 0, true);
        dump = Cursor{};
        dump.active = true;
        break;
    default: break;
    }
}

void Engine::resetChip()
{
    // NRPN 375Fh = 45h: the chip goes back to how it powers up, and is deaf for ~50 ms
    const std::uint8_t reset[3][3] = {{0xB0, 99, 0x37}, {0xB0, 98, 0x5F}, {0xB0, 6, 0x45}};
    for (const auto& r : reset) emit(r, 3);
    emitPause();
    replay.active = false;
}

void Engine::chipReset(bool firmwareToo)
{
    for (int ch = 0; ch < 16; ++ch) releasePartner(ch);
    clearChipState(firmwareToo);
    emitPause();
    replay.active = false;
    changed();
    for (int ch = 0; ch < 16; ++ch) syncPartner(ch);   // the firmware's layers outlive a reset
}

void Engine::ack(int cmd, int slot, bool ok)
{
    const std::uint8_t m[] = {0xF0, manufacturer, device, cmdAck, static_cast<std::uint8_t>(cmd), static_cast<std::uint8_t>(slot & 127),
                              static_cast<std::uint8_t>(ok ? 1 : 0), 0xF7};
    if (io.hostRoom() >= sizeof m) io.toHost(m, sizeof m);
}

// ------------------------------------------------------------------------------------------
// layer

int Engine::partnerOf(int ch) const
{
    if (fw[ch][fwMode] == modeOff) return -1;
    const int p = fw[ch][fwPartner] & 15;
    return p == ch ? -1 : p;
}

int Engine::curve(int ch, int v) const
{
    if (v <= 0) return 0;
    switch (fw[ch][fwVelocity]) {
    case 1: return clamp7(static_cast<int>(std::lround(std::sqrt(v / 127.0) * 127.0)));
    case 2: {
        const int h = (v * v + 63) / 127;
        return h < 1 ? 1 : h;
    }
    case 3: return 100;
    default: return v;
    }
}

void Engine::route(const std::uint8_t* m, std::size_t n)
{
    const int st = m[0] & 0xF0, ch = m[0] & 0x0F;
    const int pt = partnerOf(ch);
    const int mode = fw[ch][fwMode];
    if (st == 0x90 && m[2]) {
        const int note = m[1], v = curve(ch, m[2]);
        const bool main = mode != modeSplit || note >= fw[ch][fwSplit];
        const bool partner = pt >= 0 && (mode != modeSplit || !main);
        if (main) {
            const std::uint8_t on[3] = {static_cast<std::uint8_t>(0x90 | ch), static_cast<std::uint8_t>(note), static_cast<std::uint8_t>(v)};
            emit(on, 3);
        }
        if (partner) {
            const int pn = note + fw[ch][fwTranspose] - 64;
            if (pn >= 0 && pn <= 127) {
                const std::uint8_t on[3] = {static_cast<std::uint8_t>(0x90 | pt), static_cast<std::uint8_t>(pn), static_cast<std::uint8_t>(v)};
                emit(on, 3);
                partnerNote[ch][note] = static_cast<std::int8_t>(pn);
            }
        }
        return;
    }
    if (st == 0x80 || st == 0x90) {   // note off: to the channel always, and to wherever the partner played it
        emit(m, n);
        const int note = m[1];
        const int pn = partnerNote[ch][note];
        if (pn >= 0) {
            const int to = fw[ch][fwPartner] & 15;
            const std::uint8_t off[3] = {static_cast<std::uint8_t>(0x80 | to), static_cast<std::uint8_t>(pn), 64};
            emit(off, 3);
            partnerNote[ch][note] = -1;
        }
        return;
    }
    if (st == 0xB0) {
        const int cc = m[1], v = m[2];
        if (pt < 0) {
            emitCc(ch, cc, v);
            return;
        }
        switch (cc) {
        case 7:
            emitCc(ch, 7, v);
            emitCc(pt, 7, v * fw[ch][fwLevel] / 127);
            return;
        case 10:
            emitCc(ch, 10, clamp7(v - fw[ch][fwSpread]));
            emitCc(pt, 10, clamp7(v + fw[ch][fwSpread]));
            return;
        case 0:
        case 32:
            emitCc(ch, cc, v);
            if (mode == modeUnison) emitCc(pt, cc, v);
            return;
        case 1:
        case 5:
        case 11:
        case 64:
        case 65:
        case 66:
        case 67:
        case 91:
        case 93:
        case 120:
        case 121:
        case 123:
        case 126:
        case 127:
            emitCc(ch, cc, v);
            emitCc(pt, cc, v);
            return;
        default: emitCc(ch, cc, v); return;
        }
    }
    if (st == 0xC0) {
        emit(m, n);
        if (pt >= 0 && mode == modeUnison) {
            const std::uint8_t pc[2] = {static_cast<std::uint8_t>(0xC0 | pt), m[1]};
            emit(pc, 2);
        }
        return;
    }
    if (st == 0xE0) {
        emitBend(ch, m[1], m[2]);
        if (pt >= 0) emitBend(pt, m[1], m[2]);
        return;
    }
    if (st == 0xD0) {
        emitPressure(ch, m[1]);
        if (pt >= 0) emitPressure(pt, m[1]);
        return;
    }
    emit(m, n);   // poly pressure: the chip's own, on the channel only
}

void Engine::routeParam(int ch, bool rpn, int msb, int lsb, int v)
{
    const int pt = partnerOf(ch);
    if (pt < 0) {
        emitParam(ch, rpn, msb, lsb, v);
        return;
    }
    const int det = fw[ch][fwDetune];
    if (rpn && msb == 0 && lsb == 1) {   // fine tune: the two apart by the detune
        emitParam(ch, true, 0, 1, clamp7(v - det / 2));
        emitParam(pt, true, 0, 1, clamp7(v + det - det / 2));
    } else if (rpn && msb == 0 && (lsb == 0 || lsb == 2)) {   // bend range, coarse tune: both
        emitParam(ch, rpn, msb, lsb, v);
        emitParam(pt, rpn, msb, lsb, v);
    } else if (!rpn && msb == 0x01 && fw[ch][fwMode] == modeUnison) {   // tone edits: one sound, so both
        emitParam(ch, rpn, msb, lsb, v);
        emitParam(pt, rpn, msb, lsb, v);
    } else {
        emitParam(ch, rpn, msb, lsb, v);
    }
}

void Engine::routeFw(int ch, int which, int v, bool replaying)
{
    if (replaying) {   // the values are in place already: set the partner up once
        if (which == fwMode) syncPartner(ch);
        return;
    }
    const int old = fw[ch][which];
    if (old == v) return;
    const bool wasOn = partnerOf(ch) >= 0;
    if (which == fwMode || which == fwPartner || which == fwTranspose || which == fwSplit) releasePartner(ch);
    fw[ch][which] = static_cast<std::uint8_t>(v);
    const bool on = partnerOf(ch) >= 0;
    if (wasOn && !on) restoreMain(ch);
    if (on && which != fwVelocity) syncPartner(ch);
}

void Engine::releasePartner(int ch)
{
    const int to = fw[ch][fwPartner] & 15;
    for (int note = 0; note < 128; ++note) {
        const int pn = partnerNote[ch][note];
        if (pn < 0) continue;
        const std::uint8_t off[3] = {static_cast<std::uint8_t>(0x80 | to), static_cast<std::uint8_t>(pn), 64};
        emit(off, 3);
        partnerNote[ch][note] = -1;
    }
}

void Engine::restoreMain(int ch)
{
    emitParam(ch, true, 0, 1, paramOr(ch, true, 0, 1, 64));
    emitCc(ch, 10, ccOr(ch, 10, 64));
}

void Engine::syncPartner(int ch)
{
    const int pt = partnerOf(ch);
    if (pt < 0) return;
    const int mode = fw[ch][fwMode], det = fw[ch][fwDetune], spread = fw[ch][fwSpread];
    const int fine = paramOr(ch, true, 0, 1, 64), pan = ccOr(ch, 10, 64);
    const Part& p = parts[ch];
    // the channel itself: its half of the detune and of the spread
    emitParam(ch, true, 0, 1, clamp7(fine - det / 2));
    emitCc(ch, 10, clamp7(pan - spread));
    // the partner: its sound
    if (mode == modeUnison) {
        emitCc(pt, 0, p.bankSet ? p.bank : 0);
        emitCc(pt, 32, p.bankLsbSet ? p.bankLsb : 0);
    } else {
        emitCc(pt, 0, 0);
        emitCc(pt, 32, 0);
    }
    const std::uint8_t pc[2] = {static_cast<std::uint8_t>(0xC0 | pt),
                                static_cast<std::uint8_t>(mode == modeUnison ? (p.program < 0 ? 0 : p.program) : fw[ch][fwProgram])};
    emit(pc, 2);
    // ... and the channel's playing state
    emitCc(pt, 7, ccOr(ch, 7, 100) * fw[ch][fwLevel] / 127);
    emitCc(pt, 10, clamp7(pan + spread));
    static constexpr std::uint8_t copied[][2] = {{11, 127}, {1, 0}, {5, 0}, {65, 0}, {91, 40}, {93, 0}};
    for (const auto& c : copied) emitCc(pt, c[0], ccOr(ch, c[0], c[1]));
    emitCc(pt, p.mono ? 126 : 127, 0);
    emitParam(pt, true, 0, 0, paramOr(ch, true, 0, 0, 2));
    emitParam(pt, true, 0, 1, clamp7(fine + det - det / 2));
    emitParam(pt, true, 0, 2, paramOr(ch, true, 0, 2, 64));
    for (const std::uint8_t lsb : toneNrpns)   // unison: the same tone edits; else its sound as it is
        emitParam(pt, false, 0x01, lsb, mode == modeUnison ? paramOr(ch, false, 0x01, lsb, 64) : 64);
}

// ------------------------------------------------------------------------------------------
// buttons

void Engine::panic()
{
    for (int ch = 0; ch < 16; ++ch) {
        std::memset(partnerNote[ch], -1, sizeof partnerNote[ch]);
        emitCc(ch, 64, 0);
        emitCc(ch, 120, 0);
        emitCc(ch, 123, 0);
    }
    auditionNote = -1;
}

void Engine::audition(bool down)
{
    if (down && auditionNote < 0) {
        auditionNote = focusChannel;
        const std::uint8_t on[3] = {static_cast<std::uint8_t>(0x90 | auditionNote), 60, 100};
        route(on, 3);
    } else if (!down && auditionNote >= 0) {
        const std::uint8_t off[3] = {static_cast<std::uint8_t>(0x80 | auditionNote), 60, 64};
        route(off, 3);
        auditionNote = -1;
    }
}

void Engine::stepProgram(int step)
{
    Part& p = parts[focusChannel];
    p.program = static_cast<std::int16_t>(((p.program < 0 ? 0 : p.program) + step + 128) % 128);
    changed();
    const std::uint8_t pc[2] = {static_cast<std::uint8_t>(0xC0 | focusChannel), static_cast<std::uint8_t>(p.program)};
    route(pc, 2);
    if (io.hostRoom() >= 2) io.toHost(pc, 2);   // the panel follows
}

// ------------------------------------------------------------------------------------------
// queue

bool Engine::push(const Event& e)
{
    if (queueFree() == 0) {
        ++lost;
        return false;
    }
    queue[qTail] = e;
    qTail = (qTail + 1) % queueSize;
    return true;
}

/// @brief The newest waiting event like @p e (same kind and key), back to the last pause, or nullptr.
Engine::Event* Engine::waiting(const Event& e)
{
    std::size_t i = qTail;
    for (int look = 0; look < 64 && i != qHead; ++look) {
        i = (i + queueSize - 1) % queueSize;
        Event& w = queue[i];
        if (w.kind == Kind::pause) return nullptr;
        if (i == qHead && w.kind == Kind::raw && w.poolLen && sent) return nullptr;   // half sent
        if (w.kind != e.kind || w.ch != e.ch) continue;
        if (e.kind == Kind::cc && w.a != e.a) continue;
        if (e.kind == Kind::param && (w.a != e.a || w.b != e.b || w.c != e.c)) continue;
        return &w;
    }
    return nullptr;
}

void Engine::emit(const std::uint8_t* m, std::size_t n)
{
    Event e{};
    e.kind = Kind::raw;
    e.ch = static_cast<std::uint8_t>(m[0] & 0x0F);
    if (n <= 3) {
        e.len = static_cast<std::uint8_t>(n);
        std::memcpy(e.bytes, m, n);
        push(e);
        return;
    }
    if (n > poolSize - pUsed || queueFree() == 0) {
        ++lost;
        return;
    }
    e.poolAt = static_cast<std::uint16_t>(pTail);
    e.poolLen = static_cast<std::uint16_t>(n);
    for (std::size_t i = 0; i < n; ++i) pool[(pTail + i) % poolSize] = m[i];
    pTail = (pTail + n) % poolSize;
    pUsed += n;
    push(e);
}

void Engine::emitCc(int ch, int cc, int v)
{
    if (ch < 0) return;
    if (!coalescible(cc)) {
        const std::uint8_t m[3] = {static_cast<std::uint8_t>(0xB0 | ch), static_cast<std::uint8_t>(cc), static_cast<std::uint8_t>(v)};
        emit(m, 3);
        return;
    }
    Event e{};
    e.kind = Kind::cc;
    e.ch = static_cast<std::uint8_t>(ch);
    e.a = static_cast<std::uint8_t>(cc);
    e.b = static_cast<std::uint8_t>(v);
    if (Event* w = waiting(e)) w->b = e.b;
    else push(e);
}

void Engine::emitParam(int ch, bool rpn, int msb, int lsb, int v)
{
    if (ch < 0) return;
    Event e{};
    e.kind = Kind::param;
    e.ch = static_cast<std::uint8_t>(ch);
    e.a = static_cast<std::uint8_t>(rpn);
    e.b = static_cast<std::uint8_t>(msb);
    e.c = static_cast<std::uint8_t>(lsb);
    e.d = static_cast<std::uint8_t>(v);
    if (Event* w = waiting(e)) w->d = e.d;
    else push(e);
}

void Engine::emitBend(int ch, int lsb, int msb)
{
    Event e{};
    e.kind = Kind::bend;
    e.ch = static_cast<std::uint8_t>(ch);
    e.a = static_cast<std::uint8_t>(lsb);
    e.b = static_cast<std::uint8_t>(msb);
    if (Event* w = waiting(e)) w->a = e.a, w->b = e.b;
    else push(e);
}

void Engine::emitPressure(int ch, int v)
{
    Event e{};
    e.kind = Kind::pressure;
    e.ch = static_cast<std::uint8_t>(ch);
    e.a = static_cast<std::uint8_t>(v);
    if (Event* w = waiting(e)) w->a = e.a;
    else push(e);
}

void Engine::emitPause()
{
    Event e{};
    e.kind = Kind::pause;
    push(e);
}

bool Engine::drainOne()
{
    if (qHead == qTail) return false;
    if (holding) {
        if (static_cast<std::int32_t>(io.now() - holdUntil) < 0) return false;
        holding = false;
    }
    Event& e = queue[qHead];
    std::uint8_t buf[9];
    std::size_t len = 0;
    switch (e.kind) {
    case Kind::pause:
        holding = true;
        holdUntil = io.now() + resetHoldMs;
        for (auto& s : chipSel) s.valid = false;
        qHead = (qHead + 1) % queueSize;
        return true;
    case Kind::raw:
        if (e.poolLen) {   // SysEx, from the pool: as much as there is room for, the rest next time
            const std::size_t room = io.chipRoom();
            if (!room) return false;
            std::size_t left = e.poolLen - sent;
            const std::size_t at = (e.poolAt + sent) % poolSize;
            std::size_t n = left < room ? left : room;
            if (at + n > poolSize) n = poolSize - at;
            io.toChip(pool + at, n);
            sent += n;
            if (sent < e.poolLen) return true;
            pHead = (pHead + e.poolLen) % poolSize;
            pUsed -= e.poolLen;
            sent = 0;
            qHead = (qHead + 1) % queueSize;
            return true;
        }
        std::memcpy(buf, e.bytes, e.len);
        len = e.len;
        if (len == 3 && (buf[0] & 0xF0) == 0xB0 && ((buf[1] >= 98 && buf[1] <= 101) || buf[1] == 121))
            chipSel[buf[0] & 15].valid = false;   // its selection is not what we think now
        break;
    case Kind::cc:
        buf[0] = static_cast<std::uint8_t>(0xB0 | e.ch);
        buf[1] = e.a;
        buf[2] = e.b;
        len = 3;
        break;
    case Kind::bend:
        buf[0] = static_cast<std::uint8_t>(0xE0 | e.ch);
        buf[1] = e.a;
        buf[2] = e.b;
        len = 3;
        break;
    case Kind::pressure:
        buf[0] = static_cast<std::uint8_t>(0xD0 | e.ch);
        buf[1] = e.a;
        len = 2;
        break;
    case Kind::param: {
        ChipSel& s = chipSel[e.ch];
        const std::uint8_t st = static_cast<std::uint8_t>(0xB0 | e.ch);
        const bool rpn = e.a != 0;
        if (!(s.valid && s.rpn == rpn && s.msb == e.b && s.lsb == e.c)) {
            buf[len++] = st, buf[len++] = rpn ? 101 : 99, buf[len++] = e.b;
            buf[len++] = st, buf[len++] = rpn ? 100 : 98, buf[len++] = e.c;
        }
        buf[len++] = st, buf[len++] = 6, buf[len++] = e.d;
        if (io.chipRoom() < len) return false;
        s.valid = true, s.rpn = rpn, s.msb = e.b, s.lsb = e.c;
        io.toChip(buf, len);
        qHead = (qHead + 1) % queueSize;
        return true;
    }
    }
    if (io.chipRoom() < len) return false;
    io.toChip(buf, len);
    qHead = (qHead + 1) % queueSize;
    return true;
}

// ------------------------------------------------------------------------------------------
// walking the state

void Engine::fillParam(const ParamEntry& e, int ch, Item& it, bool forHost)
{
    if (!forHost) {
        it.isParam = true;
        it.ch = static_cast<std::uint8_t>(ch), it.rpn = e.rpn, it.msb = e.msb, it.lsb = e.lsb, it.val = e.val;
        return;
    }
    const std::uint8_t st = static_cast<std::uint8_t>(0xB0 | ch);
    const std::uint8_t m[9] = {st, static_cast<std::uint8_t>(e.rpn ? 101 : 99), e.msb, st, static_cast<std::uint8_t>(e.rpn ? 100 : 98), e.lsb, st, 6, e.val};
    std::memcpy(it.bytes, m, sizeof m);
    it.len = sizeof m;
}

bool Engine::next(Cursor& c, Item& it, bool forHost) const
{
    const auto bytes = [&it](std::initializer_list<int> b) {
        it.len = 0;
        for (const int v : b) it.bytes[it.len++] = static_cast<std::uint8_t>(v);
    };
    for (;;) {
        it = Item{};
        switch (c.stage) {
        case 0:   // the frame
            c.stage = 1, c.i = 0;
            if (forHost) {
                bytes({0xF0, manufacturer, device, cmdDumpBegin, 0xF7});
                return true;
            }
            continue;
        case 1:   // the firmware's controls, so the layers are in place before the sounds
            while (c.i < paramCount) {
                const ParamEntry& e = params[c.i++];
                if (!e.rpn && e.msb == fwMsb) {
                    fillParam(e, e.ch, it, forHost);
                    return true;
                }
            }
            c.stage = 2, c.i = 0;
            continue;
        case 2:   // GS SysEx, in the order written (part modes before the programs)
            if (c.i < gsCount) {
                const GsEntry& g = gs[c.i++];
                std::uint8_t* b = it.bytes;
                std::size_t n = 0;
                b[n++] = 0xF0, b[n++] = 0x41, b[n++] = g.dev, b[n++] = 0x42, b[n++] = 0x12;
                b[n++] = g.a1, b[n++] = g.a2, b[n++] = g.a3;
                int sum = g.a1 + g.a2 + g.a3;
                for (std::size_t k = 0; k < g.n; ++k) b[n++] = g.d[k], sum += g.d[k];
                b[n++] = static_cast<std::uint8_t>((128 - sum % 128) % 128);
                b[n++] = 0xF7;
                it.len = n;
                return true;
            }
            c.stage = 3;
            continue;
        case 3:
            c.stage = 4, c.i = 0, c.j = 0;
            if (masterSet) {
                bytes({0xF0, 0x7F, 0x7F, 0x04, 0x01, masterLsb, masterMsb, 0xF7});
                return true;
            }
            continue;
        case 4: {   // the chip's own NRPNs (one set for all channels): the effect switches first
            const int on = forHost ? dumpChannel : 0;
            while (c.i < paramCount) {
                const ParamEntry& e = params[c.i++];
                if (!e.rpn && e.msb == 0x37 && ((e.lsb == 0x5F) == (c.j == 0))) {
                    fillParam(e, on, it, forHost);
                    return true;
                }
            }
            if (c.j == 0) {
                c.j = 1, c.i = 0;
                continue;
            }
            c.stage = 5, c.i = 0, c.j = 0;
            continue;
        }
        case 5: {   // each channel: bank, program, mode, controllers, its RPNs and NRPNs
            if (c.i >= 16) {
                c.stage = 6;
                continue;
            }
            const int ch = static_cast<int>(c.i);
            const Part& p = parts[ch];
            const std::uint8_t st = static_cast<std::uint8_t>(0xB0 | ch);
            const std::size_t j = c.j++;
            if (j == 0) {
                if (p.bankSet) return bytes({st, 0, p.bank}), true;
                continue;
            }
            if (j == 1) {
                if (p.bankLsbSet) return bytes({st, 32, p.bankLsb}), true;
                continue;
            }
            if (j == 2) {
                if (p.program >= 0) return bytes({0xC0 | ch, p.program}), true;
                continue;
            }
            if (j == 3) {
                if (p.monoSet) return bytes({st, p.mono ? 126 : 127, 0}), true;
                continue;
            }
            if (j < 4 + 128) {
                const int cc = static_cast<int>(j - 4);
                if ((p.ccSet[cc >> 3] >> (cc & 7)) & 1) return bytes({st, cc, p.cc[cc]}), true;
                continue;
            }
            const std::size_t k = j - 132;
            if (k < paramCount) {
                const ParamEntry& e = params[k];
                if (e.ch == ch && !(!e.rpn && (e.msb == 0x37 || e.msb == fwMsb))) {
                    fillParam(e, ch, it, forHost);
                    return true;
                }
                continue;
            }
            if (k == paramCount && forHost) {
                bytes({0xF0, manufacturer, device, cmdPart, ch, p.bank, p.mono ? 1 : 0, ccOr(ch, 65, 0) >= 64 ? 1 : 0, 0xF7});
                return true;
            }
            if (k <= paramCount) continue;
            c.i++, c.j = 0;
            continue;
        }
        case 6:
            c.stage = 7;
            if (forHost) {
                bytes({0xF0, manufacturer, device, cmdDumpEnd, 0xF7});
                return true;
            }
            continue;
        default: return false;
        }
    }
}

void Engine::pumpReplay()
{
    Item it;
    while (replay.active && queueFree() > 64 && poolSize - pUsed > 2 * maxSysex) {
        if (!next(replay, it, false)) {
            replay.active = false;
            break;
        }
        if (it.isParam) {
            if (!it.rpn && it.msb == fwMsb) routeFw(it.ch, it.lsb, it.val, true);
            else if (!it.rpn && it.msb == 0x37) emitParam(it.ch, false, it.msb, it.lsb, it.val);
            else routeParam(it.ch, it.rpn != 0, it.msb, it.lsb, it.val);
        } else if (it.bytes[0] == 0xF0) {
            emit(it.bytes, it.len);
        } else {
            route(it.bytes, it.len);
        }
    }
}

void Engine::pumpDump()
{
    Item it;
    while (dump.active && io.hostRoom() >= sizeof it.bytes) {
        if (!next(dump, it, true)) {
            dump.active = false;
            break;
        }
        io.toHost(it.bytes, it.len);
    }
}

// ------------------------------------------------------------------------------------------
// the loop

void Engine::begin()
{
    panic();
    const std::size_t len = io.load(-1, scratch, sizeof scratch);
    if (len && parse(scratch, len, false)) {
        parse(scratch, len, true);
        replay = Cursor{};
        replay.active = true;
    }
}

void Engine::poll()
{
    if (playChannel >= 0 && static_cast<std::int32_t>(io.now() - playOff) >= 0) {
        const std::uint8_t off[3] = {static_cast<std::uint8_t>(0x80 | playChannel), static_cast<std::uint8_t>(playNote), 64};
        route(off, 3);
        playChannel = -1;
    }
    pumpReplay();
    pumpDump();
    while (drainOne()) {
    }
    if (dirty && qHead == qTail && !replay.active && io.now() - lastChange >= saveDelayMs) {
        const std::size_t len = serialise(scratch, sizeof scratch);
        if (len) io.save(-1, scratch, len);
        dirty = false;
    }
}

// ------------------------------------------------------------------------------------------
// saving

namespace {
constexpr std::uint8_t stateMagic[3] = {'X', 'S', 1};
}

std::size_t Engine::serialise(std::uint8_t* out, std::size_t capacity) const
{
    std::size_t n = 0;
    bool fits = true;
    const auto put = [&](int v) {
        if (n < capacity) out[n++] = static_cast<std::uint8_t>(v);
        else fits = false;
    };
    for (const std::uint8_t b : stateMagic) put(b);
    for (const Part& p : parts) {
        put((p.bankSet ? 1 : 0) | (p.bankLsbSet ? 2 : 0) | (p.monoSet ? 4 : 0) | (p.mono ? 8 : 0) | (p.program >= 0 ? 16 : 0));
        put(p.bank), put(p.bankLsb), put(p.program < 0 ? 0 : p.program);
        for (const std::uint8_t s : p.ccSet) put(s);
        for (int cc = 0; cc < 128; ++cc)
            if ((p.ccSet[cc >> 3] >> (cc & 7)) & 1) put(p.cc[cc]);
    }
    put(static_cast<int>(paramCount & 0xFF)), put(static_cast<int>(paramCount >> 8));
    for (std::size_t i = 0; i < paramCount; ++i) {
        const ParamEntry& e = params[i];
        put(e.ch), put(e.rpn), put(e.msb), put(e.lsb), put(e.val);
    }
    put(static_cast<int>(gsCount));
    for (std::size_t i = 0; i < gsCount; ++i) {
        const GsEntry& g = gs[i];
        put(g.dev), put(g.a1), put(g.a2), put(g.a3), put(g.n);
        for (std::size_t k = 0; k < g.n; ++k) put(g.d[k]);
    }
    put(masterSet ? 1 : 0), put(masterLsb), put(masterMsb);
    return fits ? n : 0;
}

bool Engine::deserialise(const std::uint8_t* bytes, std::size_t n)
{
    if (!parse(bytes, n, false)) return false;
    return parse(bytes, n, true);
}

bool Engine::parse(const std::uint8_t* in, std::size_t n, bool apply)
{
    std::size_t at = 0;
    bool ok = true;
    const auto get = [&]() -> int {
        if (at < n) return in[at++];
        ok = false;
        return 0;
    };
    for (const std::uint8_t b : stateMagic)
        if (get() != b) return false;
    if (apply) clearChipState(true);
    for (Part& p : parts) {
        const int flags = get(), bank = get(), bankLsb = get(), program = get();
        std::uint8_t set[16];
        for (auto& s : set) s = static_cast<std::uint8_t>(get());
        std::uint8_t values[128] = {};
        for (int cc = 0; cc < 128; ++cc)
            if ((set[cc >> 3] >> (cc & 7)) & 1) values[cc] = static_cast<std::uint8_t>(get() & 127);
        if (!ok) return false;
        if (!apply) continue;
        p.bankSet = flags & 1, p.bankLsbSet = flags & 2, p.monoSet = flags & 4, p.mono = flags & 8;
        p.program = static_cast<std::int16_t>(flags & 16 ? program & 127 : -1);
        p.bank = static_cast<std::uint8_t>(bank & 127), p.bankLsb = static_cast<std::uint8_t>(bankLsb & 127);
        std::memcpy(p.ccSet, set, sizeof set);
        std::memcpy(p.cc, values, sizeof values);
    }
    const std::size_t count = static_cast<std::size_t>(get()) | static_cast<std::size_t>(get()) << 8;
    if (count > maxParams) return false;
    for (std::size_t i = 0; i < count; ++i) {
        ParamEntry e{};
        e.ch = static_cast<std::uint8_t>(get() & 15), e.rpn = static_cast<std::uint8_t>(get() & 1);
        e.msb = static_cast<std::uint8_t>(get() & 127), e.lsb = static_cast<std::uint8_t>(get() & 127), e.val = static_cast<std::uint8_t>(get() & 127);
        if (!ok) return false;
        if (!apply) continue;
        params[paramCount++] = e;
        if (!e.rpn && e.msb == fwMsb && e.lsb < fwCount) fw[e.ch][e.lsb] = e.val;
    }
    const std::size_t gcount = static_cast<std::size_t>(get());
    if (gcount > maxGs) return false;
    for (std::size_t i = 0; i < gcount; ++i) {
        GsEntry g{};
        g.dev = static_cast<std::uint8_t>(get()), g.a1 = static_cast<std::uint8_t>(get()), g.a2 = static_cast<std::uint8_t>(get());
        g.a3 = static_cast<std::uint8_t>(get()), g.n = static_cast<std::uint8_t>(get());
        if (g.n > sizeof g.d) return false;
        for (std::size_t k = 0; k < g.n; ++k) g.d[k] = static_cast<std::uint8_t>(get() & 127);
        if (!ok) return false;
        if (apply) gs[gsCount++] = g;
    }
    const int mset = get(), mlsb = get(), mmsb = get();
    if (!ok || at != n) return false;
    if (apply) masterSet = mset != 0, masterLsb = static_cast<std::uint8_t>(mlsb & 127), masterMsb = static_cast<std::uint8_t>(mmsb & 127);
    return true;
}

}  // namespace xiao
