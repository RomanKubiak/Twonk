// MidiDecoder: lines for the common messages, and the (N)RPN line once all four have come in.
#include "MIDI/MidiMonitor.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

std::vector<std::string> feed(MidiDecoder& d, std::vector<unsigned char> m, const std::string& src = "kbd")
{
    return d.feed(src, m.data(), m.size());
}

}  // namespace

int main()
{
    MidiDecoder d;
    auto l = feed(d, {0x91, 60, 100});
    check(l.size() == 1 && has(l[0], "NOTE ON") && has(l[0], "91 3C 64") && has(l[0], "ch 2") && has(l[0], "note  60 C4") && has(l[0], "vel 100"), "note on");
    l = feed(d, {0x90, 69, 0});
    check(has(l[0], "NOTE OFF") && has(l[0], "A4"), "note on with velocity 0 is an end");
    l = feed(d, {0xB0, 7, 90});
    check(has(l[0], "CC") && has(l[0], "Volume") && has(l[0], "= 90"), "controller with its name");
    l = feed(d, {0xE0, 0x00, 0x40});
    check(has(l[0], "BEND") && has(l[0], "+0"), "bend centre");
    l = feed(d, {0xC0, 5});
    check(has(l[0], "PROGRAM") && has(l[0], "program 5"), "program change");

    // NRPN 16:12 = 127 as the prophet's panel sends it: 99, 98, 38, 6 - the line after the fourth
    check(feed(d, {0xB0, 99, 16}).size() == 1, "NRPN MSB alone");
    check(feed(d, {0xB0, 98, 12}).size() == 1, "NRPN LSB alone");
    check(feed(d, {0xB0, 38, 0}).size() == 1, "data LSB alone");
    l = feed(d, {0xB0, 6, 127});
    check(l.size() == 2 && has(l[1], "= NRPN") && has(l[1], "number 2060 (16:12)") && has(l[1], "value 16256 (127:0)"), "NRPN decoded after all four");
    // the number stays selected: a new value needs both data bytes again
    check(feed(d, {0xB0, 6, 1}).size() == 1, "one data byte is not enough");
    l = feed(d, {0xB0, 38, 2});
    check(l.size() == 2 && has(l[1], "value 130 (1:2)"), "second value for the same number");
    // another source or channel has its own state
    check(feed(d, {0xB1, 6, 1}).size() == 1 && feed(d, {0xB0, 6, 1}, "other").size() == 1, "state per source and channel");

    // RPN 0 (bend range) = 12 semitones
    feed(d, {0xB2, 101, 0});
    feed(d, {0xB2, 100, 0});
    feed(d, {0xB2, 6, 12});
    l = feed(d, {0xB2, 38, 0});
    check(l.size() == 2 && has(l[1], "= RPN") && has(l[1], "pitch bend range") && has(l[1], "value 1536 (12:0)"), "RPN decoded");

    l = feed(d, {0xF0, 0x01, 0x0A, 0x64, 0xF7});
    check(has(l[0], "SYSEX") && has(l[0], "5 bytes") && has(l[0], "maker 01"), "SysEx");
    check(has(feed(d, {0xFA})[0], "START"), "start");
    check(MidiDecoder::noteName(0) == "C-1" && MidiDecoder::noteName(127) == "G9", "note names");

    if (failures) return EXIT_FAILURE;
    std::printf("all passed\n");
    return 0;
}
