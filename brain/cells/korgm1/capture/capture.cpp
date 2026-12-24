/// @file capture.cpp
/// @brief Runs at build time, on the machine that builds: the M1's own OS takes in Korg's dump of the factory
///        sounds, as the unit did over MIDI, and what its battery RAM then holds is written down. It is 19 s of the
///        unit's time: too long to wait for each time the cell starts.
///
///     capture m1_ic32.bin m1_ic23.bin M1preld.syx ram.bin
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

#include "korgm1/core/preload.h"
#include "korgm1/core/romset.h"

int main(int argc, char** argv)
{
    if (argc != 5) return std::fprintf(stderr, "capture m1_ic32.bin m1_ic23.bin M1preld.syx ram.bin\n"), 2;
    const auto load = [](const char* path) {
        std::ifstream f(path, std::ios::binary);
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
    };
    const auto even = load(argv[1]), odd = load(argv[2]), dump = load(argv[3]);
    if (even.size() != 0x10000 || odd.size() != 0x10000) return std::fprintf(stderr, "korgm1: the OS is not two times 64 KB\n"), 1;
    const auto ram = korgm1::factoryRam(korgm1::joinOs(even.data(), odd.data()), dump.data(), dump.size());
    if (ram.size() != 0x10000) return std::fprintf(stderr, "korgm1: the OS did not take the factory sounds in\n"), 1;
    std::ofstream out(argv[4], std::ios::binary);
    out.write(reinterpret_cast<const char*>(ram.data()), static_cast<std::streamsize>(ram.size()));
    return out ? 0 : 1;
}
