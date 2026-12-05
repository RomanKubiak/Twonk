#include "UserPrograms.hpp"

#include "Params.hpp"

#include <LittleFS.h>

#include <cstdio>

namespace evolver {

namespace {

/// The filesystem's share of the program flash: the four banks are some 99 KB, and LittleFS
/// wants room to copy on write. The firmware is under 0.5 MB of the 2 MB.
constexpr std::uint32_t fsBytes = 256u * 1024u;
constexpr std::size_t recordBytes = 1 + programByteCount;   ///< presence, then the program
constexpr std::uint8_t presentMark = 0xA5;

LittleFS_Program fs;

void bankPath(int bank, char* out, std::size_t size) { std::snprintf(out, size, "/bank%d.bin", bank + 1); }

bool valid(int bank, int slot) { return bank >= 0 && bank < UserPrograms::banks && slot >= 0 && slot < UserPrograms::slots; }

}  // namespace

bool UserPrograms::begin() {
    mounted = fs.begin(fsBytes);   // formats an unformatted area
    if (!mounted) return false;
    for (int b = 0; b < banks; b++) {
        char path[16];
        bankPath(b, path, sizeof path);
        File f = fs.open(path, FILE_READ);
        if (!f) continue;
        for (int s = 0; s < slots; s++) {
            if (!f.seek(static_cast<std::uint32_t>(s) * recordBytes)) break;
            const int mark = f.read();
            present[b][s] = mark == presentMark;
        }
        f.close();
    }
    return true;
}

bool UserPrograms::read(int bank, int slot, std::uint8_t* out) {
    if (!mounted || !valid(bank, slot) || !present[bank][slot]) return false;
    char path[16];
    bankPath(bank, path, sizeof path);
    File f = fs.open(path, FILE_READ);
    if (!f) return false;
    const bool ok = f.seek(static_cast<std::uint32_t>(slot) * recordBytes + 1) &&
                    f.read(out, programByteCount) == static_cast<int>(programByteCount);
    f.close();
    return ok;
}

bool UserPrograms::write(int bank, int slot, const std::uint8_t* program) {
    if (!mounted || !valid(bank, slot)) return false;
    char path[16];
    bankPath(bank, path, sizeof path);
    File f = fs.open(path, FILE_WRITE_BEGIN);   // read-write from the start, made if missing
    if (!f) return false;
    // a new file is grown to every slot at once, all absent, so a record lands where it belongs
    const std::uint32_t whole = static_cast<std::uint32_t>(slots) * recordBytes;
    if (f.size() < whole) {
        f.seek(f.size());
        static const std::uint8_t zeros[64] = {};
        for (std::uint32_t n = f.size(); n < whole;) {
            const std::uint32_t chunk = whole - n < sizeof zeros ? whole - n : sizeof zeros;
            if (f.write(zeros, chunk) != chunk) { f.close(); return false; }
            n += chunk;
        }
    }
    std::uint8_t record[recordBytes];
    record[0] = presentMark;
    for (std::size_t i = 0; i < programByteCount; i++) record[1 + i] = program[i];
    const bool ok = f.seek(static_cast<std::uint32_t>(slot) * recordBytes) && f.write(record, recordBytes) == recordBytes;
    f.close();
    if (ok) present[bank][slot] = true;
    return ok;
}

int UserPrograms::count() const {
    int n = 0;
    for (const auto& bank : present)
        for (bool p : bank) n += p ? 1 : 0;
    return n;
}

}  // namespace evolver
