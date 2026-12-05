/// @file
/// @brief Hardware check for the two Rev D audio boards, without the Evolver or the float library.
///
/// Built as its own environment (`pio run -e teensy40_check`): the stock Teensy Audio library
/// (16-bit) plays a different tone on each of the four outputs - board 1 left 220 Hz, right
/// 330 Hz; board 2 left 440 Hz, right 550 Hz - through the same pins as the firmware (data out
/// 7 and 32, MCLK 23, BCLK 21, LRCLK 20). Recorded on the interface, a tone where it should be
/// says the board and its wiring work; silence with the codec answering says the data does not
/// reach it. Once a second the serial port prints each codec's registers as read back over I2C.
#include <Arduino.h>
#include <Audio.h>
#include <Wire.h>

#include <cstdint>

namespace {

AudioSynthWaveformSine tones[4];
AudioInputI2SQuad audioIn;     // the receiver runs the shared clocks the transmitter syncs to
AudioOutputI2SQuad audioOut;
AudioConnection c0(tones[0], 0, audioOut, 0);
AudioConnection c1(tones[1], 0, audioOut, 1);
AudioConnection c2(tones[2], 0, audioOut, 2);
AudioConnection c3(tones[3], 0, audioOut, 3);
AudioControlSGTL5000 codecs[2];
bool codecOk[2] = {};
constexpr std::uint8_t address[2] = {0x0A, 0x2A};
constexpr float frequency[4] = {220.0f, 330.0f, 440.0f, 550.0f};

/// A 16-bit register of the codec at @p device, or -1 when it does not answer.
long readRegister(std::uint8_t device, std::uint16_t reg)
{
    Wire.beginTransmission(device);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    if (Wire.endTransmission(false) != 0) return -1;
    if (Wire.requestFrom(device, static_cast<std::uint8_t>(2)) < 2) return -1;
    const long hi = Wire.read();
    return (hi << 8) | Wire.read();
}

struct Register {
    std::uint16_t reg;
    const char* name;
};
constexpr Register registers[] = {
    {0x0000, "CHIP_ID"},     {0x0002, "DIG_POWER"},   {0x0004, "CLK_CTRL"},  {0x0006, "I2S_CTRL"},
    {0x000A, "SSS_CTRL"},    {0x000E, "ADCDAC_CTRL"}, {0x0010, "DAC_VOL"},   {0x0022, "ANA_HP_CTRL"},
    {0x0024, "ANA_CTRL"},    {0x002C, "LINE_OUT_CTRL"}, {0x002E, "LINE_OUT_VOL"}, {0x0030, "ANA_POWER"},
    {0x0032, "PLL_CTRL"},    {0x0036, "ANA_STATUS"},
};

}  // namespace

void setup()
{
    Serial.begin(115200);
    AudioMemory(20);
    for (int t = 0; t < 4; t++) {
        tones[t].frequency(frequency[t]);
        tones[t].amplitude(0.5f);
    }
    Wire.begin();
    codecs[1].setAddress(HIGH);
    for (int c = 0; c < 2; c++) {
        codecOk[c] = codecs[c].enable();
        if (!codecOk[c]) continue;
        codecs[c].inputSelect(AUDIO_INPUT_LINEIN);
        codecs[c].lineOutLevel(29);
        codecs[c].volume(0.75f);
    }
}

void loop()
{
    static elapsedMillis since;
    if (since < 1000) return;
    since = 0;
    Serial.printf("check: tones 220/330 Hz on board 1, 440/550 Hz on board 2  cpu %.1f%%  blocks %d\n",
                  static_cast<double>(AudioProcessorUsage()), AudioMemoryUsageMax());
    for (int c = 0; c < 2; c++) {
        Serial.printf("  codec %d (0x%02X) enable %s:", c + 1, address[c], codecOk[c] ? "ok" : "FAILED");
        for (const Register& r : registers) {
            const long v = readRegister(address[c], r.reg);
            if (v < 0) Serial.printf(" %s=--", r.name);
            else Serial.printf(" %s=%04lX", r.name, v);
        }
        Serial.println();
    }
}
