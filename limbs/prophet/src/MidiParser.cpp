#include "MidiParser.hpp"

namespace prophet {

namespace {
/// Data bytes after a channel status (0x80-0xEF).
int dataBytes(std::uint8_t status) {
    switch (status & 0xF0) {
    case 0xC0:
    case 0xD0: return 1;
    default: return 2;
    }
}
}  // namespace

void MidiParser::feed(std::uint8_t byte) {
    if (byte >= 0xF8) {                     // realtime: anywhere, even inside SysEx
        sink.realtime(byte);
        return;
    }
    if (byte == 0xF0) {
        inSysEx = true;
        sysExOverflow = false;
        sysExLength = 0;
        sysExBuffer[sysExLength++] = byte;
        status = 0;
        return;
    }
    if (inSysEx) {
        if (byte == 0xF7) {
            inSysEx = false;
            if (sysExOverflow) { ++dropped; return; }
            sysExBuffer[sysExLength++] = byte;
            sink.sysEx(sysExBuffer, sysExLength);
            return;
        }
        if (byte & 0x80) {                  // a status byte ends it without F7: dropped
            inSysEx = false;
            ++dropped;
            // and is then taken as what it is
        } else {
            if (sysExLength + 1 < sysExMax) sysExBuffer[sysExLength++] = byte;
            else sysExOverflow = true;
            return;
        }
    }
    if (byte & 0x80) {
        if (byte >= 0xF0) {                 // system common: clears running status, not used
            status = 0;
            return;
        }
        status = byte;
        count = 0;
        return;
    }
    if (status == 0) return;                // data without a status
    data[count++] = byte;
    if (count < dataBytes(status)) return;
    count = 0;                              // running status: the next data starts again
    dispatch();
}

void MidiParser::dispatch() {
    const std::uint8_t ch = status & 0x0F;
    switch (status & 0xF0) {
    case 0x80: sink.noteOff(ch, data[0]); break;
    case 0x90:
        if (data[1] == 0) sink.noteOff(ch, data[0]);
        else sink.noteOn(ch, data[0], data[1]);
        break;
    case 0xA0: break;                       // polyphonic pressure: the VS has none
    case 0xB0: sink.controlChange(ch, data[0], data[1]); break;
    case 0xC0: sink.programChange(ch, data[0]); break;
    case 0xD0: sink.pressure(ch, data[0]); break;
    case 0xE0:
        sink.pitchBend(ch, static_cast<std::int16_t>(((data[1] << 7) | data[0]) - 8192));
        break;
    default: break;
    }
}

}  // namespace prophet
