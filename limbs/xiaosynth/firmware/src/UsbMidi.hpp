#pragma once
/// @file UsbMidi.hpp
/// @brief USB-MIDI 1.0 event packets (4 bytes: cable/CIN, then up to 3 MIDI bytes) to and from a
///        MIDI byte stream, for the boards whose USB is a MIDI device (the XIAO ESP32-S3). Free of
///        Arduino, so the host test covers it.

#include <cstdint>

namespace xiao {

/// @brief How many MIDI bytes a packet carries, from its code index number (the header's low nibble).
inline int packetLength(std::uint8_t header)
{
    switch (header & 0x0F) {
    case 0x5:   // single byte: SysEx ending with F7, or a one-byte system common
    case 0xF: return 1;
    case 0x2:   // two-byte system common
    case 0x6:   // SysEx ending with its second byte
    case 0xC:   // program change
    case 0xD: return 2;   // channel pressure
    case 0x3:
    case 0x4:
    case 0x7:
    case 0x8:
    case 0x9:
    case 0xA:
    case 0xB:
    case 0xE: return 3;
    default: return 0;    // 0, 1: reserved
    }
}

/// @brief Turns a MIDI byte stream (whole messages, as the engine writes them) into packets on cable 0.
class PacketWriter {
public:
    /// @brief One byte; @p out(const std::uint8_t packet[4]) is called for each packet it completes.
    template <class Out>
    void feed(std::uint8_t b, Out&& out)
    {
        if (b == 0xF0) {
            inSysex = true;
            n = 0;
            buf[n++] = b;
            return;
        }
        if (inSysex) {
            if (b == 0xF7) {
                buf[n++] = b;
                const std::uint8_t cin = n == 1 ? 0x5 : (n == 2 ? 0x6 : 0x7);
                emit(cin, out);
                inSysex = false;
                return;
            }
            if (b & 0x80) {   // a status inside SysEx: what was there is dropped
                inSysex = false;
                n = 0;
            } else {
                buf[n++] = b;
                if (n == 3) emit(0x4, out);   // start or continue
                return;
            }
        }
        if (b & 0x80) {
            if (b >= 0xF8) {   // real time: alone, at once
                const std::uint8_t p[4] = {0x0F, b, 0, 0};
                out(p);
                return;
            }
            status = b;
            n = 0;
            buf[n++] = b;
            need = b < 0xF0 ? ((b & 0xF0) == 0xC0 || (b & 0xF0) == 0xD0 ? 2 : 3) : (b == 0xF1 || b == 0xF3 ? 2 : (b == 0xF2 ? 3 : 1));
            if (need == 1) {
                emit(0x5, out);
                status = 0;
            }
            return;
        }
        if (!status) return;
        if (n == 0) buf[n++] = status;   // running status
        buf[n++] = b;
        if (n < need) return;
        const std::uint8_t cin = status < 0xF0 ? static_cast<std::uint8_t>(status >> 4) : (need == 2 ? 0x2 : 0x3);
        emit(cin, out);
        if (status >= 0xF0) status = 0;
    }

private:
    template <class Out>
    void emit(std::uint8_t cin, Out&& out)
    {
        const std::uint8_t p[4] = {cin, n > 0 ? buf[0] : std::uint8_t(0), n > 1 ? buf[1] : std::uint8_t(0), n > 2 ? buf[2] : std::uint8_t(0)};
        out(p);
        n = 0;
    }
    std::uint8_t buf[3] = {0, 0, 0};
    int n = 0, need = 0;
    std::uint8_t status = 0;
    bool inSysex = false;
};

}  // namespace xiao
