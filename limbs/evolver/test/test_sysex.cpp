// The packed MS-bit format, which every program that crosses MIDI goes through.
//
// The manual states two byte counts and does not explain them: 192 program
// bytes become 220 on the wire, and 256 waveshape bytes become 293. Those are
// the arithmetic that pins the format down - seven data bytes per packet
// behind one byte of stripped top bits, with a short packet at the end - so
// they are what this checks first.
#include "Params.hpp"
#include "SysEx.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace evolver;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

int main()
{
    // ---- the manual's own byte counts --------------------------------------
    std::printf("192 program bytes pack to %zu, 256 waveshape bytes to %zu\n",
                packedLength(192), packedLength(256));
    ck("192 bytes pack to the 220 the manual states", packedLength(192) == 220);
    ck("256 bytes pack to the 293 the manual states", packedLength(256) == 293);

    // ---- packing is reversible and stays inside seven bits -----------------
    {
        std::vector<std::uint8_t> plain(programByteCount);
        for (std::size_t i = 0; i < plain.size(); i++)
            plain[i] = static_cast<std::uint8_t>(i * 7 + (i % 3 ? 0x80 : 0));

        std::vector<std::uint8_t> packed(packedLength(plain.size()));
        const std::size_t wrote = pack(plain.data(), plain.size(), packed.data());
        ck("packing writes exactly the length it promises", wrote == packed.size());

        bool sevenBit = true;
        for (std::uint8_t b : packed) if (b & 0x80) sevenBit = false;
        ck("no packed byte sets the top bit", sevenBit);

        std::vector<std::uint8_t> back(plain.size() + 7);
        const std::size_t got = unpack(packed.data(), packed.size(), back.data());
        ck("unpacking returns the original length", got == plain.size());
        ck("unpacking returns the original bytes",
           std::memcmp(plain.data(), back.data(), plain.size()) == 0);
    }

    // ---- a round trip through a whole edit-buffer dump ---------------------
    {
        std::uint8_t program[programByteCount];
        for (std::size_t i = 0; i < programByteCount; i++)
            program[i] = static_cast<std::uint8_t>(i % 251);

        std::uint8_t message[editBufferMessageLength];
        const std::size_t len = buildEditBufferDump(program, message);
        ck("the dump starts with F0 and ends with F7",
           message[0] == sysexStart && message[len - 1] == sysexEnd);
        ck("the dump carries the DSI and Evolver ids",
           message[1] == dsiId && message[2] == evolverId);

        std::uint8_t back[programByteCount] = {};
        ck("the dump parses", parseProgramDump(message, len, back, nullptr, nullptr));
        ck("and gives back what went in",
           std::memcmp(program, back, programByteCount) == 0);
    }

    // ---- malformed input is refused rather than half-read ------------------
    {
        std::uint8_t program[programByteCount];
        std::uint8_t message[editBufferMessageLength];
        for (std::size_t i = 0; i < programByteCount; i++) program[i] = 1;
        const std::size_t len = buildEditBufferDump(program, message);

        std::uint8_t back[programByteCount] = {};
        message[2] = 0x21;      // somebody else's synth
        ck("a dump for another synth is refused",
           !parseProgramDump(message, len, back, nullptr, nullptr));
        message[2] = evolverId;
        ck("a truncated dump is refused",
           !parseProgramDump(message, len - 4, back, nullptr, nullptr));
    }

    // ---- the parameter ranges are the hardware's ---------------------------
    {
        ck("oscillator frequency spans ten octaves of semitones",
           rangeOf(Param::osc1Freq).max == 120);
        ck("filter frequency runs to 164", rangeOf(Param::filterFreq).max == 164);
        ck("delay time runs to 166, as v3.2a has it", rangeOf(Param::delay1Time).max == 166);
        ck("a bipolar amount runs 0 - 198", rangeOf(Param::filterEnvAmount).max == 198);
        ck("a centred fine tune is the middle of its range",
           unitOf(Param::osc1Fine, 50) > 0.49f && unitOf(Param::osc1Fine, 50) < 0.51f);
    }

    // ---- one parameter at a time, as a knob sends it -----------------------
    {
        std::uint8_t msg[parameterMessageLength];
        const std::size_t len = buildParameter(17, 198, msg);
        ck("a parameter message is nine bytes", len == 9 && msg[0] == sysexStart && msg[8] == sysexEnd);
        ck("its value travels as two nibbles", msg[6] == (198 & 0x0F) && msg[7] == (198 >> 4));
        int number = -1, value = -1;
        ck("it parses back to the same parameter and value",
           parseParameter(msg, len, number, value) == static_cast<int>(SysExKind::programParameter) && number == 17 &&
               value == 198);
        msg[2] = 0x21;
        ck("one for another synth is not ours", parseParameter(msg, len, number, value) == 0);
        const std::uint8_t request[] = {0xF0, 0x01, 0x20, 0x01, 0x06, 0xF7};
        ck("an edit buffer request is recognised", isEditBufferRequest(request, sizeof request));
    }

    // --- waveshape dumps: a request, and a dump read back word for word -----------------------
    {
        std::uint8_t req[waveshapeRequestLength];
        buildWaveshapeRequest(5, req);
        const std::uint8_t want[] = {0xF0, 0x01, 0x20, 0x01, 0x0B, 0x05, 0xF7};
        ck("Request Waveshape Dump 6 is F0 01 20 01 0B 05 F7", std::equal(req, req + 7, want));
        std::int16_t words[128];
        std::uint8_t bytes[waveshapeByteCount];
        for (int i = 0; i < 128; i++) {
            words[i] = static_cast<std::int16_t>((i - 64) * 31);   // 12-bit range, negatives included
            bytes[2 * i] = static_cast<std::uint8_t>(words[i] & 0xFF);
            bytes[2 * i + 1] = static_cast<std::uint8_t>((words[i] >> 8) & 0xFF);
        }
        std::uint8_t msg[waveshapeMessageLength];
        std::size_t at = 0;
        for (std::uint8_t b : {0xF0, 0x01, 0x20, 0x01, 0x0A, 0x05}) msg[at++] = b;
        at += pack(bytes, waveshapeByteCount, msg + at);
        msg[at++] = 0xF7;
        ck("a waveshape dump is 300 bytes", at == 300 && waveshapeMessageLength == 300);
        std::int16_t back[128] = {};
        std::uint8_t number = 0xFF;
        ck("a waveshape dump parses", parseWaveshapeDump(msg, at, back, &number) && number == 5);
        ck("its words come back LS byte first, signed", std::equal(words, words + 128, back));
        msg[4] = 0x02;
        ck("another kind is refused", !parseWaveshapeDump(msg, at, back, &number));
        ck("a short one is refused", !parseWaveshapeDump(msg, at - 1, back, &number));
    }

    // ---- Program Data: built with its bank and number, read back the same ------------------
    {
        std::uint8_t program[programByteCount];
        for (std::size_t i = 0; i < programByteCount; i++) program[i] = static_cast<std::uint8_t>(i * 7 + 3);
        std::uint8_t msg[programMessageLength];
        const std::size_t n = buildProgramDump(2, 99, program, msg);
        ck("a Program Data dump is 228 bytes (7 ahead, 220 packed, F7)", n == programMessageLength && n == 228);
        std::uint8_t back[programByteCount + 8] = {}, bank = 0xFF, slot = 0xFF;
        ck("it parses as a program dump of bank 3, program 100",
           parseProgramDump(msg, n, back, &bank, &slot) && bank == 2 && slot == 99);
        ck("...its 192 bytes intact", std::equal(program, program + programByteCount, back));
        const std::uint8_t request[] = {0xF0, 0x01, 0x20, 0x01, 0x05, 0x01, 0x10, 0xF7};
        ck("a Request Program Dump names bank 2, program 17",
           isProgramRequest(request, sizeof request, bank, slot) && bank == 1 && slot == 16);
        const std::uint8_t editRequest[] = {0xF0, 0x01, 0x20, 0x01, 0x06, 0xF7};
        ck("an edit-buffer request is not a program request", !isProgramRequest(editRequest, sizeof editRequest, bank, slot));
    }

    // ---- Main Parameter: what the Core's EVOLVER page sends for volume and transpose -----------
    {
        const std::uint8_t transpose[] = {0xF0, 0x01, 0x20, 0x01, 0x09, 0x03, 0x00, 0x03, 0xF7};   // 3 = 48
        int number = -1, value = -1;
        ck("Main Parameter 3 (Master Transpose) at 48 reads back",
           parseMainParameter(transpose, sizeof transpose, number, value) && number == 3 && value == 48);
        std::uint8_t program[parameterMessageLength];
        buildParameter(3, 48, program);
        ck("a Program Parameter is not a Main Parameter", !parseMainParameter(program, sizeof program, number, value));
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
