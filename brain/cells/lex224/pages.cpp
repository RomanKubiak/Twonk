/// @file pages.cpp
/// @brief Writes pages.lua, each program's pages of faders and their names, out of rom/lex224xl.bank. Run by
///        hand should the bank change: g++ -std=c++20 -w -include cmath -Iupstream -I../runtime
///        -I../../include pages.cpp -o /tmp/pages && /tmp/pages rom/lex224xl.bank > pages.lua
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "Describe.hpp"
#include "native-hall/desktop/runtime.hpp"

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    std::ifstream file(argv[1], std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
    const auto bank = std::make_unique<cineol::xl::Bank>();
    if (!cineol::xl::read_bank(bytes.data(), bytes.size(), *bank)) return 1;
    std::puts("-- Written by pages.cpp. The remote's pages: for each program, each page's six faders: the value, the\n"
              "-- name it has there, the highest it goes; false where the page has none.\n"
              "local original = {\n"
              "  { { \"lf\", \"BASS\", 255 }, { \"mid\", \"MID\", 255 }, { \"xover\", \"CROSSOVER\", 255 }, { \"treble\", \"TREBLE DECAY\", 255 }, { \"depth\", \"DEPTH\", 255 }, { \"predelay\", \"PREDELAY\", 128 } },\n"
              "  { { \"diffusion\", \"DIFFUSION\", 255 }, { \"mod.rate\", \"MOD RATE\" }, { \"mod.depth\", \"MOD DEPTH\" }, { \"response\", \"RESPONSE\" }, false, false },\n"
              "}\n"
              "local pages = { original, original, original, original, original, original,");
    for (unsigned g = 0; g < bank->programs.size(); ++g) {
        const auto& data = bank->programs[g];
        std::printf("  {   -- %s\n", lex::programNames[lex::originals + static_cast<int>(g)]);
        for (unsigned p = 0; p < data.page_count; ++p) {
            std::printf("    { ");
            for (unsigned slot = 0; slot < 6; ++slot) {
                const unsigned cell = data.pages[p].cells[slot];
                const char* id = nullptr;
                for (const lex::Fader& f : lex::faders)
                    if (f.cell == static_cast<int>(cell)) id = f.id;
                if (!id || !data.control_active(cell, cineol::xl::Graph(g))) {
                    std::printf("false%s", slot < 5 ? ", " : "");
                    continue;
                }
                std::string name;   // one blank at a time, and the outputs' bracket as a colon
                for (const char* c = data.pages[p].names[slot].data(); *c; ++c) {
                    if (*c == ' ' && (name.empty() || name.back() == ' ')) continue;
                    name += *c == ')' ? ':' : *c;
                }
                while (!name.empty() && (name.back() == ' ' || name.back() == ':')) name.pop_back();
                std::printf("{ \"%s\", \"%s\", %u }%s", id, name.c_str(), data.control_maximum(p, slot, data.controls.factory), slot < 5 ? ", " : "");
            }
            std::puts(" },");
        }
        std::puts("  },");
    }
    std::puts("}\nlocal names224 = {");
    for (const char* name : lex::programNames) std::printf("  \"%s\",\n", name);
    std::puts("}");
}
