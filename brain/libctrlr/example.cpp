// The smallest user of libctrlr: list the parameters of a device file and the MIDI that sets
// each to its default. Build against the shared library:
//     c++ -std=c++17 example.cpp $(pkg-config --cflags --libs ctrlr)
// or the static one (define CTRLR_STATIC; Lua is inside libctrlr.a):
//     c++ -std=c++17 -DCTRLR_STATIC example.cpp -I include libctrlr.a -ldl
#include <ctrlr/ctrlr.hpp>

#include <cstdio>

int main(int argc, char** argv)
{
    if (argc < 2) { std::fprintf(stderr, "usage: %s device.json\n", argv[0]); return 2; }
    std::string error;
    auto device = ctrlr::load(argv[1], error);
    if (!device) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    std::printf("%s %s (%zu parameters)\n", device->manufacturer.c_str(), device->name.c_str(), device->params.size());
    for (std::size_t i = 0; i < device->params.size(); ++i) {
        const ctrlr::Param& p = device->params[i];
        std::vector<std::vector<unsigned char>> out;
        if (!device->messages(static_cast<int>(i), p.def, device->channel, out, &error)) continue;
        std::printf("%-24s", p.id.c_str());
        for (const auto& m : out) { for (unsigned char b : m) std::printf(" %02X", b); std::printf(" |"); }
        std::printf("\n");
    }
    return 0;
}
