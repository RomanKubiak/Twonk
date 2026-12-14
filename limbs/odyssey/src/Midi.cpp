#include "Midi.hpp"

#include <cstdint>

#include "Engine.hpp"
#include "Fast.hpp"
#include "Proto.hpp"
#include "tusb.h"

namespace odyssey {

void Midi::sysexByte(std::uint8_t byte) {
    if (byte == sysexStart) {               // a new message, even mid-message
        sysexHave = 0;
        inSysex = true;
    } else if (!inSysex) {
        return;
    }
    if (sysexHave < sizeof sysex) {
        sysex[sysexHave++] = byte;
    } else if (byte != sysexEnd) {
        inSysex = false;                    // longer than anything we know: drop it
        return;
    }
    if (byte != sysexEnd) return;

    inSysex = false;
    LinkSet set;
    if (sysexParse(sysex, sysexHave, set)) engine->setParam(set.voice, set.param, set.value);
}

void Midi::task() {
    std::uint8_t pkt[4];
    while (tud_midi_available() && tud_midi_packet_read(pkt)) {
        // The USB-MIDI code index tells SysEx fragments from ordinary messages;
        // a message can be split across packets, so it is fed in byte by byte.
        const std::uint8_t cin = pkt[0] & 0x0F;
        if (cin >= 0x4 && cin <= 0x7) {
            static constexpr std::size_t sysexBytes[] = {0, 0, 0, 0, 3, 1, 2, 3};
            const std::size_t n = sysexBytes[cin];
            for (std::size_t i = 0; i < n; i++) sysexByte(pkt[1 + i]);
            continue;
        }
        std::uint8_t status = pkt[1];
        std::uint8_t d1 = pkt[2];
        std::uint8_t d2 = pkt[3];
        std::uint8_t chan = status & 0x0F;
        switch (status & 0xF0) {
            case 0x90: engine->noteOn(chan, d1, d2); break;
            case 0x80: engine->noteOff(chan, d1); break;
            case 0xB0:
                if (chan == statusChannel && d1 == ccDelayTime)
                    engine->setParam(globalVoice, static_cast<std::uint16_t>(Param::delayTime),
                                     static_cast<std::uint16_t>(d2 * 516));
                else if (chan == statusChannel && d1 == ccTestTone)
                    // 0 off, else 1..127 as decibels: 127 = full scale, 1 = -75 dBFS,
                    // wide enough to find a level an over-sensitive input can take
                    engine->setTestTone(d2 == 0 ? 0.0f
                                                : fast::exp2((static_cast<float>(d2) - 127.0f) *
                                                             (0.6f / 6.0205999f)));
                else
                    engine->controlChange(chan, d1, d2);
                break;
            case 0xE0: engine->pitchBend(chan, static_cast<std::int16_t>(((d2 << 7) | d1) - 8192)); break;
            case 0xF0:
                switch (status) {
                    case 0xF8: engine->clockTick(); break;   // timing clock
                    case 0xFA: engine->clockStart(); break;  // start
                    case 0xFB: engine->clockStart(); break;  // continue
                    case 0xFC: engine->clockStop(); break;   // stop
                    default: break;
                }
                break;
            default: break;
        }
    }
}

void Midi::sendStatus(unsigned loadPercent, unsigned activeVoices, unsigned psramMb) {
    if (!tud_midi_mounted()) return;
    auto cc = [](unsigned number, unsigned value) {
        std::uint8_t msg[3] = {static_cast<std::uint8_t>(0xB0 | statusChannel),
                               static_cast<std::uint8_t>(number),
                               static_cast<std::uint8_t>(value > 127 ? 127 : value)};
        tud_midi_stream_write(0, msg, sizeof msg);
    };
    cc(ccLoad, loadPercent);
    cc(ccVoices, activeVoices);
    cc(ccPsram, psramMb);
}

void Midi::sendStageLoad(unsigned voicePercent, unsigned chorusPercent, unsigned delayPercent,
                         unsigned halfClockMhz, unsigned blocksPer100ms) {
    if (!tud_midi_mounted()) return;
    auto cc = [](unsigned number, unsigned value) {
        std::uint8_t msg[3] = {static_cast<std::uint8_t>(0xB0 | statusChannel),
                               static_cast<std::uint8_t>(number),
                               static_cast<std::uint8_t>(value > 127 ? 127 : value)};
        tud_midi_stream_write(0, msg, sizeof msg);
    };
    cc(ccClock, halfClockMhz);
    cc(ccVoiceLoad, voicePercent);
    cc(ccChorusLoad, chorusPercent);
    cc(ccDelayLoad, delayPercent);
    cc(ccBlockRate, blocksPer100ms);
}

void Midi::sendPins(unsigned mask) {
    if (!tud_midi_mounted()) return;
    std::uint8_t msg[3] = {static_cast<std::uint8_t>(0xB0 | statusChannel), ccPins,
                           static_cast<std::uint8_t>(mask & 0x7f)};
    tud_midi_stream_write(0, msg, sizeof msg);
}

void Midi::sendPeak(float peak) {
    if (!tud_midi_mounted()) return;
    const auto v = static_cast<unsigned>(peak * 127.0f + 0.5f);
    std::uint8_t msg[3] = {static_cast<std::uint8_t>(0xB0 | statusChannel), ccPeak,
                           static_cast<std::uint8_t>(v > 127 ? 127 : v)};
    tud_midi_stream_write(0, msg, sizeof msg);
}

}  // namespace odyssey
