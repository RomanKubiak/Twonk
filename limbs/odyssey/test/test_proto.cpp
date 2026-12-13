// The SysEx wire format: both sides use these two functions, so a round trip
// through them is the whole contract.
#include "Proto.hpp"
#include <cstdio>
#include <initializer_list>
using namespace odyssey;

static int fails = 0;
static void ck(const char* what, bool ok) {
    std::printf("%-54s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

int main() {
    std::uint8_t buf[sysexSetLength];

    // --- every byte must be legal MIDI ---------------------------------------
    bool legal = true;
    for (std::uint16_t p = 0; p < 0x200; p++) {
        for (std::uint32_t v = 0; v <= 65535; v += 257) {
            sysexSet(buf, 3, p, static_cast<std::uint16_t>(v));
            if (buf[0] != 0xF0 || buf[8] != 0xF7) legal = false;
            for (int i = 1; i < 8; i++)
                if (buf[i] & 0x80) legal = false;   // data bytes are 7-bit
        }
    }
    ck("every field stays inside 7 bits", legal);

    // --- the voice and parameter id survive exactly --------------------------
    bool ids = true;
    for (std::uint8_t voice = 0; voice < voiceCount; voice++) {
        for (std::uint16_t p : {std::uint16_t{0}, std::uint16_t{1}, std::uint16_t{46}, std::uint16_t{47}, std::uint16_t{0x100}, std::uint16_t{0x108}}) {
            sysexSet(buf, voice, p, 0);
            LinkSet got;
            if (!sysexParse(buf, sizeof buf, got)) ids = false;
            else if (got.voice != voice || got.param != p) ids = false;
        }
    }
    ck("voice and parameter id round-trip exactly", ids);

    sysexSet(buf, globalVoice, static_cast<std::uint16_t>(Param::master), 0);
    LinkSet g;
    ck("globalVoice round-trips", sysexParse(buf, sizeof buf, g) && g.voice == globalVoice);

    // --- the value keeps 14 bits and still reaches both rails ---------------
    sysexSet(buf, 0, 0, 0);
    LinkSet lo;
    sysexParse(buf, sizeof buf, lo);
    ck("zero stays zero", lo.value == 0);

    sysexSet(buf, 0, 0, 65535);
    LinkSet hi;
    sysexParse(buf, sizeof buf, hi);
    std::printf("   (full scale came back as %u)\n", hi.value);
    ck("full scale reaches full scale", hi.value == 65535);

    int worst = 0;
    for (std::uint32_t v = 0; v <= 65535; v++) {
        sysexSet(buf, 0, 0, static_cast<std::uint16_t>(v));
        LinkSet got;
        sysexParse(buf, sizeof buf, got);
        const int err = static_cast<int>(got.value) - static_cast<int>(v);
        if (err > worst) worst = err;
        if (-err > worst) worst = -err;
    }
    std::printf("   (worst value error %d of 65535, = %.3f%%)\n", worst, worst * 100.0 / 65535.0);
    ck("value error is within the transmitted 14 bits", worst <= 4);

    // --- malformed messages are rejected, not misread ------------------------
    sysexSet(buf, 0, 0, 0);
    LinkSet junk;
    ck("a short message is rejected", !sysexParse(buf, sysexSetLength - 1, junk));
    std::uint8_t bad[sysexSetLength];
    for (std::size_t i = 0; i < sysexSetLength; i++) bad[i] = buf[i];
    bad[1] = 0x7E;
    ck("another manufacturer id is rejected", !sysexParse(bad, sizeof bad, junk));
    for (std::size_t i = 0; i < sysexSetLength; i++) bad[i] = buf[i];
    bad[2] = 0x02;
    ck("an unknown command is rejected", !sysexParse(bad, sizeof bad, junk));
    for (std::size_t i = 0; i < sysexSetLength; i++) bad[i] = buf[i];
    bad[8] = 0x00;
    ck("a missing end byte is rejected", !sysexParse(bad, sizeof bad, junk));
    for (std::size_t i = 0; i < sysexSetLength; i++) bad[i] = buf[i];
    bad[5] = 0x80;
    ck("a data byte with the high bit set is rejected", !sysexParse(bad, sizeof bad, junk));

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
