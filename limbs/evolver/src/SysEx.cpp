#include "SysEx.hpp"

#include "Params.hpp"

namespace evolver {

std::size_t pack(const std::uint8_t* in, std::size_t count, std::uint8_t* out) {
    std::size_t written = 0;
    for (std::size_t base = 0; base < count; base += 7) {
        const std::size_t run = count - base < 7 ? count - base : 7;
        std::uint8_t msbits = 0;
        for (std::size_t i = 0; i < run; i++)
            if (in[base + i] & 0x80) msbits = static_cast<std::uint8_t>(msbits | (1u << i));
        out[written++] = msbits;
        for (std::size_t i = 0; i < run; i++)
            out[written++] = static_cast<std::uint8_t>(in[base + i] & 0x7F);
    }
    return written;
}

std::size_t unpack(const std::uint8_t* in, std::size_t count, std::uint8_t* out) {
    std::size_t written = 0;
    std::size_t at = 0;
    while (at < count) {
        const std::uint8_t msbits = in[at++];
        if (msbits & 0x80) return 0;            // a status byte where data belongs
        const std::size_t run = count - at < 7 ? count - at : 7;
        for (std::size_t i = 0; i < run; i++) {
            const std::uint8_t low = in[at + i];
            if (low & 0x80) return 0;
            out[written++] = static_cast<std::uint8_t>(low | ((msbits >> i) & 1u) << 7);
        }
        at += run;
    }
    return written;
}

bool parseProgramDump(const std::uint8_t* msg, std::size_t len, std::uint8_t* program,
                      std::uint8_t* bank, std::uint8_t* slot) {
    if (len < 6 || msg[0] != sysexStart || msg[len - 1] != sysexEnd) return false;
    if (msg[1] != dsiId || msg[2] != evolverId || msg[3] != fileVersion) return false;

    std::size_t at = 5;
    const auto kind = static_cast<SysExKind>(msg[4]);
    if (kind == SysExKind::programData) {
        if (len < 8) return false;
        if (bank) *bank = msg[5];
        if (slot) *slot = msg[6];
        at = 7;
    } else if (kind != SysExKind::editBufferData) {
        return false;
    }

    const std::size_t payload = len - 1 - at;   // everything up to the EOX
    if (payload != packedLength(programByteCount)) return false;
    return unpack(msg + at, payload, program) == programByteCount;
}

bool parseWaveshapeDump(const std::uint8_t* msg, std::size_t len, std::int16_t* words, std::uint8_t* number) {
    if (len != waveshapeMessageLength || msg[0] != sysexStart || msg[len - 1] != sysexEnd) return false;
    if (msg[1] != dsiId || msg[2] != evolverId || msg[3] != fileVersion) return false;
    if (static_cast<SysExKind>(msg[4]) != SysExKind::waveshapeData || msg[5] > 127) return false;
    std::uint8_t bytes[waveshapeByteCount + 8];
    if (unpack(msg + 6, packedLength(waveshapeByteCount), bytes) != waveshapeByteCount) return false;
    for (std::size_t i = 0; i < waveshapeByteCount / 2; i++)
        words[i] = static_cast<std::int16_t>(static_cast<std::uint16_t>(bytes[2 * i] | (bytes[2 * i + 1] << 8)));
    if (number) *number = msg[5];
    return true;
}

std::size_t buildWaveshapeRequest(std::uint8_t number, std::uint8_t* out) {
    const std::uint8_t msg[waveshapeRequestLength] = {sysexStart, dsiId, evolverId, fileVersion,
                                                      static_cast<std::uint8_t>(SysExKind::requestWaveshape),
                                                      static_cast<std::uint8_t>(number & 0x7F), sysexEnd};
    for (std::size_t i = 0; i < waveshapeRequestLength; i++) out[i] = msg[i];
    return waveshapeRequestLength;
}

std::size_t buildEditBufferDump(const std::uint8_t* program, std::uint8_t* out) {
    std::size_t at = 0;
    out[at++] = sysexStart;
    out[at++] = dsiId;
    out[at++] = evolverId;
    out[at++] = fileVersion;
    out[at++] = static_cast<std::uint8_t>(SysExKind::editBufferData);
    at += pack(program, programByteCount, out + at);
    out[at++] = sysexEnd;
    return at;
}

std::size_t buildProgramDump(std::uint8_t bank, std::uint8_t slot, const std::uint8_t* program, std::uint8_t* out) {
    std::size_t at = 0;
    out[at++] = sysexStart;
    out[at++] = dsiId;
    out[at++] = evolverId;
    out[at++] = fileVersion;
    out[at++] = static_cast<std::uint8_t>(SysExKind::programData);
    out[at++] = static_cast<std::uint8_t>(bank & 0x03);
    out[at++] = static_cast<std::uint8_t>(slot & 0x7F);
    at += pack(program, programByteCount, out + at);
    out[at++] = sysexEnd;
    return at;
}

}  // namespace evolver
