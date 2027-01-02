// The insert effects' presets (InsertPresets): the ones the RESONATOR, COMB and SHER cells carry,
// read from their programs without starting them, name only values their cells have; the user's are
// kept, replaced, deleted and read back; every insert type is filed in a category.
#include "CELLS/CellHost.hpp"
#include "CELLS/CellRack.hpp"
#include "MIXER/Effects.hpp"
#include "MIXER/InsertPresets.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <string>
#include <thread>

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 10; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return done();
}

std::string locate(const std::string& program) { return "./" + program + "_test"; }

}  // namespace

int main()
{
    // the text form
    const auto parsed = InsertPresets::parse("# a note\npreset Bell One\nfreq 440\n  mix 0.5\r\nbad\npreset Two\neffect comb\npreset Other\n");
    CHECK(parsed.size() == 2);
    CHECK(parsed.size() == 2 && parsed[0].name == "Bell One" && parsed[0].values.size() == 2 && parsed[0].values[1].first == "mix");
    CHECK(parsed.size() == 2 && parsed[1].values.empty());

    // every type in a category
    for (int t = 1; t < fx::typeCount; ++t) {
        const int c = InsertPresets::categoryOf(t);
        CHECK(c >= 0 && c < InsertPresets::categoryCount());
    }
    CHECK(InsertPresets::categoryOf(fx::comb) == InsertPresets::categoryOf(fx::resonator));
    CHECK(std::string(InsertPresets::categoryName(InsertPresets::categoryOf(fx::external))) == "UTILITY");

    // the cells' own: as many as their files have, each value one their cell knows
    const std::string file = "./insert-presets-test.conf";
    { std::ofstream clear(file); }
    InsertPresets library(locate);
    library.load(file);
    struct Expect { int type; const char* program; std::size_t count; };
    for (const Expect& e : {Expect{fx::resonator, "resonator", 13}, Expect{fx::comb, "comb", 11}, Expect{fx::ladder, "filter", 17}, Expect{fx::glitch, "glitch", 14}, Expect{fx::openrig, "openrig", 12}, Expect{fx::delay, "delay", 41}, Expect{fx::riot, "riot", 26}, Expect{fx::endless, "endless", 20}, Expect{fx::choruz, "choruz", 23}, Expect{fx::tube2k2drive, "tube2k2drive", 16}, Expect{fx::dingdong, "dingdong", 17}, Expect{fx::fcomp, "fcomp", 89}, Expect{fx::pulteq, "pulteq", 19}, Expect{fx::openfilter, "openfilter", 26}, Expect{fx::sher, "sher", 96},
                          Expect{fx::spring, "spring", 10}, Expect{fx::bbd, "bbd", 13},
                          Expect{fx::ps101, "ps101", 13}, Expect{fx::metasonix, "metasonix", 17},
                          Expect{fx::comp3630, "comp3630", 12}, Expect{fx::bbe362, "bbe362", 9}, Expect{fx::quadraverb, "quadraverb", 97},
                          Expect{fx::jd990, "jd990", 202}, Expect{fx::lex224, "lex224", 42}}) {
        if ((e.type == fx::quadraverb || e.type == fx::jd990 || e.type == fx::lex224) && !std::ifstream(locate(e.program))) {
            std::printf("%s: not built, its ROM is not here\n", e.program);
            continue;
        }
        const auto& list = library.of(e.type);
        std::printf("%s: %zu presets\n", e.program, list.size());
        CHECK(list.size() == e.count);
        CellHost host(e.program, locate(e.program), 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        int unknown = 0;
        for (const auto& p : list)
            for (const auto& [id, v] : p.values)
                if (host.paramIndex(id) < 0) {
                    if (++unknown < 5) std::printf("  %s: %s has no %s\n", e.program, p.name.c_str(), id.c_str());
                }
        CHECK(unknown == 0);
    }
    CHECK(library.of(fx::external).empty());  // no cell

    // the user's: after the cell's, A to Z, replaced by name, kept in the file
    CHECK(library.save(fx::comb, "  zebra ", {{"freq", 300.0f}}));
    CHECK(library.save(fx::comb, "Apple", {{"freq", 200.0f}, {"mix", 0.25f}}));
    CHECK(library.save(fx::comb, "ZEBRA", {{"freq", 900.0f}}));   // the same name
    CHECK(!library.save(fx::comb, "   ", {}));
    CHECK(!library.save(fx::external, "Desk", {}));
    {
        const auto& list = library.of(fx::comb);
        CHECK(list.size() == 13);
        CHECK(list.size() == 13 && list[11].name == "Apple" && list[11].mine && list[12].name == "ZEBRA" && list[12].values[0].second == 900.0f);
        CHECK(!list.empty() && !list[0].mine);
    }
    InsertPresets again(locate);
    again.load(file);
    CHECK(again.of(fx::comb).size() == 13);
    CHECK(again.of(fx::comb).size() == 13 && again.of(fx::comb)[11].values.size() == 2 && again.of(fx::comb)[11].values[1].second == 0.25f);
    CHECK(again.of(fx::resonator).size() == 13);   // the comb's are not the resonator's
    {   // a synth's, which is no insert type: by its program, beside the others in the file
        const unsigned int before = again.version();
        CHECK(again.keep("valve", " warm ", {{"cutoff", 700.0f}}) && again.keep("valve", "Air", {}) && !again.keep("valve", " ", {}) && again.version() != before);
        InsertPresets third(locate);
        third.load(file);
        const auto list = third.kept("valve");
        CHECK(list.size() == 2 && list[0].name == "Air" && list[1].name == "warm" && list[1].values.size() == 1 && third.kept("nothing").empty());
        CHECK(third.of(fx::comb).size() == 13);
        again.drop("valve", "Air");
        CHECK(again.kept("valve").size() == 1);
    }
    again.remove(fx::comb, "Apple");
    InsertPresets third(locate);
    third.load(file);
    CHECK(third.of(fx::comb).size() == 12);
    CHECK(third.of(fx::comb).size() == 12 && third.of(fx::comb)[11].name == "ZEBRA");

    // a missing file: none of the user's
    InsertPresets fresh(locate);
    fresh.load("./no-such-dir/insert-presets.conf");
    CHECK(fresh.of(fx::comb).size() == 11);

    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
