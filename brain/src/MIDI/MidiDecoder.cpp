#include "MidiMonitor.hpp"

#include <cstdarg>
#include <cstdio>

/// @file MidiDecoder.cpp
/// @brief MIDI messages in words, (N)RPNs put together.

// ---- decoding ---------------------------------------------------------------------------------

std::string MidiDecoder::noteName(int note)
{
    static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(names[note % 12]) + std::to_string(note / 12 - 1);
}

const char* MidiDecoder::controllerName(int n)
{
    switch (n) {
    case 0: return "Bank MSB";
    case 1: return "Mod wheel";
    case 2: return "Breath";
    case 4: return "Foot";
    case 5: return "Portamento time";
    case 6: return "Data entry MSB";
    case 7: return "Volume";
    case 8: return "Balance";
    case 10: return "Pan";
    case 11: return "Expression";
    case 32: return "Bank LSB";
    case 38: return "Data entry LSB";
    case 64: return "Sustain";
    case 65: return "Portamento";
    case 66: return "Sostenuto";
    case 67: return "Soft";
    case 71: return "Resonance";
    case 74: return "Cutoff";
    case 96: return "Data +1";
    case 97: return "Data -1";
    case 98: return "NRPN LSB";
    case 99: return "NRPN MSB";
    case 100: return "RPN LSB";
    case 101: return "RPN MSB";
    case 120: return "All sound off";
    case 121: return "Reset controllers";
    case 122: return "Local control";
    case 123: return "All notes off";
    case 124: return "Omni off";
    case 125: return "Omni on";
    case 126: return "Mono";
    case 127: return "Poly";
    default: return "";
    }
}

std::string MidiDecoder::hex(const unsigned char* b, std::size_t n, std::size_t max)
{
    std::string out;
    char t[4];
    for (std::size_t i = 0; i < n && i < max; ++i) {
        std::snprintf(t, sizeof t, "%02X", b[i]);
        if (!out.empty()) out += ' ';
        out += t;
    }
    if (n > max) out += " ..";
    return out;
}

namespace {

std::string format(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char* fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return buf;
}

const char* rpnName(int number)
{
    switch (number) {
    case 0: return "pitch bend range";
    case 1: return "fine tuning";
    case 2: return "coarse tuning";
    case 5: return "modulation depth range";
    case 16383: return "null (deselect)";
    default: return "";
    }
}

}  // namespace

std::vector<std::string> MidiDecoder::feed(const std::string& source, const unsigned char* b, std::size_t n)
{
    std::vector<std::string> out;
    if (n == 0) return out;
    const std::string h = hex(b, n);
    const int status = b[0];
    const auto line = [&](const char* type, const std::string& details) {
        out.push_back(format("%-9s %-8s  %s", type, h.c_str(), details.c_str()));
    };
    if (status < 0x80) {
        line("DATA?", "no status byte");
        return out;
    }
    if (status < 0xf0) {
        const int ch = (status & 15) + 1, kind = status & 0xf0;
        const int d1 = n > 1 ? b[1] : 0, d2 = n > 2 ? b[2] : 0;
        switch (kind) {
        case 0x80: line("NOTE OFF", format("ch %-2d note %3d %-4s vel %d", ch, d1, noteName(d1).c_str(), d2)); break;
        case 0x90:
            line(d2 ? "NOTE ON" : "NOTE OFF", format("ch %-2d note %3d %-4s vel %d%s", ch, d1, noteName(d1).c_str(), d2, d2 ? "" : " (on, vel 0)"));
            break;
        case 0xa0: line("POLY AT", format("ch %-2d note %3d %-4s pressure %d", ch, d1, noteName(d1).c_str(), d2)); break;
        case 0xb0: {
            const char* name = controllerName(d1);
            line("CC", format("ch %-2d cc %3d %s%s= %d", ch, d1, name, *name ? " " : "", d2));
            // (N)RPN: a number by 99/98 or 101/100, a value by 6 and 38
            Param& p = params[{source, ch}];
            switch (d1) {
            case 99: p.msb = d2; p.rpn = false; p.dataMsb = p.dataLsb = -1; break;
            case 98: p.lsb = d2; p.rpn = false; p.dataMsb = p.dataLsb = -1; break;
            case 101: p.msb = d2; p.rpn = true; p.dataMsb = p.dataLsb = -1; break;
            case 100: p.lsb = d2; p.rpn = true; p.dataMsb = p.dataLsb = -1; break;
            case 6: p.dataMsb = d2; break;
            case 38: p.dataLsb = d2; break;
            default: break;
            }
            if ((d1 == 6 || d1 == 38) && p.msb >= 0 && p.lsb >= 0 && p.dataMsb >= 0 && p.dataLsb >= 0) {
                const int number = p.msb << 7 | p.lsb, value = p.dataMsb << 7 | p.dataLsb;
                std::string what = format("ch %-2d number %d (%d:%d)  value %d (%d:%d)", ch, number, p.msb, p.lsb, value, p.dataMsb, p.dataLsb);
                if (p.rpn && *rpnName(number)) what += std::string("  ") + rpnName(number);
                out.push_back(format("%-9s %-8s  %s", p.rpn ? "= RPN" : "= NRPN", "", what.c_str()));
                p.dataMsb = p.dataLsb = -1;   // the number stays selected
            }
            break;
        }
        case 0xc0: line("PROGRAM", format("ch %-2d program %d (%d from 1)", ch, d1, d1 + 1)); break;
        case 0xd0: line("PRESSURE", format("ch %-2d pressure %d", ch, d1)); break;
        case 0xe0: line("BEND", format("ch %-2d value %+d (%d)", ch, (d2 << 7 | d1) - 8192, d2 << 7 | d1)); break;
        }
        return out;
    }
    switch (status) {
    case 0xf0: {
        std::string who;
        if (n > 1) who = b[1] == 0x7e ? "universal non-real-time" : b[1] == 0x7f ? "universal real-time"
                         : b[1] == 0 && n > 3 ? format("maker 00 %02X %02X", b[2], b[3]) : format("maker %02X", b[1]);
        line("SYSEX", format("%zu bytes  %s", n, who.c_str()));
        break;
    }
    case 0xf1: line("MTC QF", format("piece %d value %d", n > 1 ? b[1] >> 4 : 0, n > 1 ? b[1] & 15 : 0)); break;
    case 0xf2: line("SONG POS", format("%d sixteenths", n > 2 ? (b[2] << 7 | b[1]) : 0)); break;
    case 0xf3: line("SONG SEL", format("song %d", n > 1 ? b[1] : 0)); break;
    case 0xf6: line("TUNE REQ", ""); break;
    case 0xf8: line("CLOCK", ""); break;
    case 0xfa: line("START", ""); break;
    case 0xfb: line("CONTINUE", ""); break;
    case 0xfc: line("STOP", ""); break;
    case 0xfe: line("SENSING", ""); break;
    case 0xff: line("RESET", ""); break;
    default: line("SYSTEM", ""); break;
    }
    return out;
}

