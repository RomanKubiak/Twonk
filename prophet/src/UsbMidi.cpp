#include "UsbMidi.hpp"

#include "tusb.h"
#include "vs_dump.h"

namespace prophet::usbmidi {

namespace {

constexpr std::size_t ringSize = 4096;   // a whole program dump (169 bytes) many times over
std::uint8_t ring[ringSize];
std::size_t ringHead = 0, ringTail = 0;  // head: next write, tail: next send

std::size_t used() { return (ringHead + ringSize - ringTail) % ringSize; }

}  // namespace

std::size_t room() { return ringSize - 1 - used(); }

void write(const std::uint8_t* data, std::size_t length) {
    if (length > room()) return;
    for (std::size_t i = 0; i < length; ++i) {
        ring[ringHead] = data[i];
        ringHead = (ringHead + 1) % ringSize;
    }
}

void task(MidiParser& parser) {
    // in: TinyUSB turns the 4-byte USB-MIDI events back into the byte stream, SysEx included
    std::uint8_t buf[64];
    while (tud_midi_available()) {
        const std::uint32_t n = tud_midi_stream_read(buf, sizeof buf);
        if (n == 0) break;
        parser.feed(buf, n);
    }
    // out: as much as the endpoint takes; with no host listening the ring just fills, and
    // writers see no room rather than blocking
    if (!tud_midi_mounted()) {
        ringTail = ringHead;
        return;
    }
    while (ringTail != ringHead) {
        const std::size_t run = ringHead > ringTail ? ringHead - ringTail : ringSize - ringTail;
        const std::uint32_t sent = tud_midi_stream_write(0, ring + ringTail, static_cast<std::uint32_t>(run));
        if (sent == 0) break;
        ringTail = (ringTail + sent) % ringSize;
    }
}

}  // namespace prophet::usbmidi

// upstream's dump code writes here (vs_dump.h)
std::size_t vs_sysex_room() { return prophet::usbmidi::room(); }
void vs_sysex_write(const std::uint8_t* data, std::size_t len) { prophet::usbmidi::write(data, len); }
