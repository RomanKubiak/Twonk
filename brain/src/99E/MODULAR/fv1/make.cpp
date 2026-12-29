// The programs built in, as they are written into programs.inc: generate.sh runs this.
#define SPIN_NO_BUILT_IN
#include "Programs.hpp"

#include <algorithm>

namespace {
/// What the display has room for, where a source says more.
constexpr const char* shorter[][2] = {{"MOVEMENT RATE", "RATE"}, {"CHORUS DEPTH", "DEPTH"}, {"METALLIC FEEDBACK", "FEEDBACK"}, {"REGENERATIVE", "FEEDBACK"}, {"FALLING", "PITCH"}, {"LIVE INPUT", "HOLD"},
    {"SLOW DETUNE", "DRIFT"}, {"RESONANT LENGTH", "LENGTH"}, {"MATERIAL", "BRIGHTNESS"}, {"REVERSE-GRAIN", "SPEED"}, {"UNSTABLE RESONANT", "FEEDBACK"}, {"ALIAS-CLOCK", "ALIAS CLOCK"}};
}  // namespace

int main(int argc, char** argv)
{
    std::puts("// Made of programs/*.spn by generate.sh.\n#pragma once\nnamespace spin {\nstruct BuiltIn {\n    const char* name;\n    const char* pots[3];\n    std::uint32_t image[128];\n};\ninline constexpr BuiltIn builtInPrograms[] = {");
    for (int i = 1; i < argc; ++i) {
        std::ifstream f(argv[i]);
        const std::string source((std::istreambuf_iterator<char>(f)), {});
        const std::string file = std::filesystem::path(argv[i]).stem().string();
        try {
            const auto made = fv1::spinasm::compile(spin::spinReals(source));
            const spin::Image image = spin::imageOf(made.image.data());
            if (!spin::runs(image)) throw std::runtime_error("not a program");
            auto pots = spin::potsOf(source);
            for (std::string& p : pots)
                for (const auto& s : shorter)
                    if (p == s[0]) p = s[1];
            std::printf("    {\"%s\", {\"%s\", \"%s\", \"%s\"}, {", spin::capitals(file.substr(3), 23).c_str(), pots[0].c_str(), pots[1].c_str(), pots[2].c_str());
            for (std::uint32_t w : image) std::printf("0x%xu,", w);
            std::puts("}},");
            std::fprintf(stderr, "%-24s %3u instructions  %s | %s | %s\n", file.c_str(), made.instruction_count, pots[0].c_str(), pots[1].c_str(), pots[2].c_str());
        } catch (const fv1::spinasm::CompileError& e) {
            std::fprintf(stderr, "%s:%u: %s\n", argv[i], e.line(), e.what());
            return 1;
        }
    }
    std::puts("};\n}  // namespace spin");
}
