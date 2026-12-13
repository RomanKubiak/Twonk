/// @file main.cpp
/// @brief The XIAO MIDI Synthesizer (SAM2695, with a XIAO ESP32-S3 or ESP32-C3) as a MIDI device
///        for the core: the board's side of Engine (Engine.hpp) - USB, the UART to the chip, flash,
///        the four buttons.
///
/// With the S3 (TWONK_USB_MIDI) the board is a class-compliant USB MIDI device, "XIAO Synth"
/// (cafe:4007, by twonk): no driver, no bridge. SysEx F0 7D 58 7E F7 restarts it into the ROM's
/// USB download mode for esptool (build.sh flash-on does that), since its USB is no longer a serial
/// port. Its own LED is the link's heartbeat (Heartbeat).
///
/// The C3 has no USB MIDI (its USB is a fixed serial/JTAG unit), so the core reaches it as a serial
/// port: limbs/xiaosynth/bridge/xiao-midi-bridge on the Pi joins it to an ALSA MIDI port, both ways.
///
/// Either way, what arrives goes through the engine to the SAM2695's MIDI IN (XIAO D6, the UART's
/// TX) at 31250 baud; what the engine reports (identity, dumps, button presses) goes back to USB.
///
/// Buttons (D0-D3, pulled up on the board): A panic, B a test note while held, C / D program down /
/// up on the channel last played.
#include <Arduino.h>
#include <LittleFS.h>

#include <cstring>

#include "Engine.hpp"

#if TWONK_USB_MIDI
#include <USB.h>
#include <USBMIDI.h>
#include "esp32-hal-tinyusb.h"
#include "tusb.h"
#include "UsbMidi.hpp"
#endif

namespace {

#if TWONK_USB_MIDI
USBMIDI midi("XIAO Synth");

/// @brief Packets for the host, waiting for room in TinyUSB's FIFO (a dump is ~1-2 KB of SysEx).
class HostOut {
public:
    std::size_t room() const { return (capacity - count) * 3; }   // MIDI bytes, at worst 3 a packet
    void put(std::uint8_t b)
    {
        writer.feed(b, [this](const std::uint8_t* p) {
            if (count == capacity) return;
            std::memcpy(ring[(head + count) % capacity], p, 4);
            ++count;
        });
    }
    /// @brief As much as TinyUSB takes now.
    void flush()
    {
        if (!tud_mounted()) {
            count = 0;    // nobody listening: what was for them is gone
            return;
        }
        while (count) {
            midiEventPacket_t p;
            std::memcpy(&p, ring[head], 4);
            if (!midi.writePacket(&p)) break;
            head = (head + 1) % capacity;
            --count;
        }
    }

private:
    static constexpr std::size_t capacity = 1024;
    std::uint8_t ring[capacity][4];
    std::size_t head = 0, count = 0;
    xiao::PacketWriter writer;
};
HostOut hostOut;

/// @brief The S3's own LED (GPIO21, lit when low) as the USB link's heartbeat: a 40 ms blink every
///        second while the core has the device configured, 4 a second while it has not; MIDI from
///        the core lights it for 15 ms over that.
class Heartbeat {
public:
    void begin()
    {
        pinMode(LED_BUILTIN, OUTPUT);
        digitalWrite(LED_BUILTIN, HIGH);
    }
    void activity() { busyUntil = millis() + 15; }
    void poll()
    {
        const std::uint32_t t = millis();
        const std::uint32_t period = tud_mounted() ? 1000 : 250;
        const bool on = t % period < 40 || static_cast<std::int32_t>(busyUntil - t) > 0;
        if (on != lit) {
            lit = on;
            digitalWrite(LED_BUILTIN, on ? LOW : HIGH);
        }
    }

private:
    std::uint32_t busyUntil = 0;
    bool lit = false;
};
Heartbeat heartbeat;
#endif

constexpr int midiTx = D6;   ///< SYS_MIDI: to the SAM2695 (1 k in series) and the blue LED
constexpr int midiRx = D7;   ///< not wired to anything on the board
constexpr int buttons[4] = {D0, D1, D2, D3};   ///< A, B, C, D

/// @brief The engine's view of the board.
class Board : public xiao::Io {
public:
    std::size_t chipRoom() override { return static_cast<std::size_t>(Serial0.availableForWrite()); }
    void toChip(const std::uint8_t* bytes, std::size_t n) override { Serial0.write(bytes, n); }
#if TWONK_USB_MIDI
    std::size_t hostRoom() override { return hostOut.room(); }
    void toHost(const std::uint8_t* bytes, std::size_t n) override
    {
        for (std::size_t i = 0; i < n; ++i) hostOut.put(bytes[i]);
    }
    void toLoader() override
    {
        Serial0.flush();
        usb_persist_restart(RESTART_BOOTLOADER);
    }
#else
    std::size_t hostRoom() override { return static_cast<std::size_t>(Serial.availableForWrite()); }
    void toHost(const std::uint8_t* bytes, std::size_t n) override { Serial.write(bytes, n); }
#endif
    bool save(int slot, const std::uint8_t* bytes, std::size_t n) override
    {
        if (!mounted) return false;
        // to a new file, then over the old one: a power cut mid-write leaves the last good state
        File f = LittleFS.open("/new.bin", "w");
        if (!f) return false;
        const bool ok = f.write(bytes, n) == n;
        f.close();
        return ok && LittleFS.rename("/new.bin", path(slot));
    }
    std::size_t load(int slot, std::uint8_t* bytes, std::size_t capacity) override
    {
        if (!mounted || !LittleFS.exists(path(slot))) return 0;
        File f = LittleFS.open(path(slot), "r");
        if (!f) return 0;
        const std::size_t n = f.read(bytes, capacity);
        f.close();
        return n;
    }
    std::uint32_t now() override { return millis(); }

    bool mounted = false;

private:
    static const char* path(int slot)
    {
        static char name[16] = "/slot0.bin";
        if (slot < 0) return "/state.bin";
        name[5] = static_cast<char>('0' + (slot & 7));
        return name;
    }
};

Board board;
xiao::Engine engine(board);

/// @brief A button, debounced: reports presses and releases.
struct Button {
    int pin = 0;
    bool down = false;
    std::uint32_t since = 0;
    /// @return +1 pressed, -1 released, 0 nothing new
    int poll()
    {
        const bool now = digitalRead(pin) == LOW;
        if (now == down || millis() - since < 20) return 0;
        down = now;
        since = millis();
        return down ? 1 : -1;
    }
};
Button keys[4];

}  // namespace

void setup()
{
    for (int i = 0; i < 4; ++i) {
        pinMode(buttons[i], INPUT_PULLUP);
        keys[i].pin = buttons[i];
    }
    Serial0.setTxBufferSize(256);   // small: messages wait in the engine, where they can be merged
    Serial0.begin(31250, SERIAL_8N1, midiRx, midiTx);
#if TWONK_USB_MIDI
    USB.VID(0xCAFE);
    USB.PID(0x4007);                // twonk's: odyssey 4005, prophet 4006
    USB.manufacturerName("twonk");
    USB.productName("XIAO Synth");
    midi.begin();
    USB.begin();
    heartbeat.begin();
#else
    Serial.setRxBufferSize(4096);
    Serial.setTxBufferSize(2048);
    Serial.setTxTimeoutMs(0);       // with nobody reading, writes are dropped rather than waited on
    Serial.begin(115200);           // USB: the rate means nothing
#endif
    board.mounted = LittleFS.begin(true);   // formats the data partition the first time
    delay(60);                      // the chip needs ~50 ms after its reset before MIDI
    engine.begin();                 // the sound as it was left
}

void loop()
{
#if TWONK_USB_MIDI
    midiEventPacket_t p;
    while (engine.wantsInput() && midi.readPacket(&p)) {
        const std::uint8_t bytes[3] = {p.byte1, p.byte2, p.byte3};
        const int n = xiao::packetLength(p.header);
        if (n > 0) engine.fromHost(bytes, static_cast<std::size_t>(n));
        heartbeat.activity();
    }
#else
    static std::uint8_t buf[64];
    while (engine.wantsInput() && Serial.available() > 0) {
        const int got = Serial.read(buf, sizeof buf);
        if (got <= 0) break;
        engine.fromHost(buf, static_cast<std::size_t>(got));
    }
#endif
    switch (keys[0].poll()) {
    case 1: engine.panic(); break;
    default: break;
    }
    switch (keys[1].poll()) {
    case 1: engine.audition(true); break;
    case -1: engine.audition(false); break;
    default: break;
    }
    if (keys[2].poll() == 1) engine.stepProgram(-1);
    if (keys[3].poll() == 1) engine.stepProgram(+1);
    engine.poll();
#if TWONK_USB_MIDI
    hostOut.flush();
    heartbeat.poll();
#endif
}
