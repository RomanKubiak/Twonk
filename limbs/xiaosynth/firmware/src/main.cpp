// The XIAO MIDI Synthesizer as a MIDI device for the core.
//
// The ESP32-C3 has no USB MIDI (its USB is a fixed serial/JTAG unit), so the core reaches it as a
// serial port: bridge/xiao-midi-bridge on the Pi turns an ALSA MIDI port into bytes on that port,
// and this passes them on, unchanged, to the SAM2695's MIDI IN (XIAO D6, the UART's TX) at 31250
// baud. Everything the chip understands - notes, CC, NRPN, GS SysEx - goes straight through.
//
// Button A (D0) is a panic: all notes off and controllers reset on every channel.
#include <Arduino.h>

namespace {

constexpr int midiTx = D6;        // SYS_MIDI: to the SAM2695 (1 k in series) and the blue LED
constexpr int midiRx = D7;        // not wired to anything on the board
constexpr int panicButton = D0;   // button A, pulled up on the board

void allOff()
{
    for (uint8_t ch = 0; ch < 16; ++ch) {
        const uint8_t msgs[] = {static_cast<uint8_t>(0xB0 | ch), 123, 0,    // all notes off
                                static_cast<uint8_t>(0xB0 | ch), 121, 0};   // reset controllers
        Serial0.write(msgs, sizeof msgs);
    }
}

}  // namespace

void setup()
{
    pinMode(panicButton, INPUT_PULLUP);
    Serial0.setTxBufferSize(4096);   // a burst (SEND ALL, a SysEx) waits here, not on USB
    Serial0.begin(31250, SERIAL_8N1, midiRx, midiTx);
    Serial.setRxBufferSize(4096);
    Serial.begin(115200);            // USB: the rate means nothing
    delay(60);                       // the chip needs ~50 ms after its reset before MIDI
    allOff();                        // whatever the boot ROM's log played on the way up
}

void loop()
{
    static uint8_t buf[256];
    int n = Serial.available();
    while (n > 0) {
        const int got = Serial.read(buf, n > static_cast<int>(sizeof buf) ? sizeof buf : n);
        if (got <= 0) break;
        Serial0.write(buf, got);
        n -= got;
    }
    static uint32_t pressedAt = 0;
    static bool wasDown = false;
    const bool down = digitalRead(panicButton) == LOW;
    if (down && !wasDown && millis() - pressedAt > 200) {
        pressedAt = millis();
        allOff();
    }
    wasDown = down;
}
