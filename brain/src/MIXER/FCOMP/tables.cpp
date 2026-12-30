/// @file tables.cpp
/// @brief Not part of the cell: writes models.lua (what each model calls its values, their steps and where they start)
///        and presets.txt (upstream's factory presets) from upstream's own tables. Run after an update of upstream/:
///        `make -C test fcomp_tables && cd src/MIXER/FCOMP && ../../../test/fcomp_tables`. test_fcomp checks both.

#include "Model.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using fcdsp::Pid;
using fcomp::own;

struct Set { Pid pid = fcdsp::kNoPid; float plain = 0.0f; };
struct Entry { const char *uuid, *mode, *name, *category, *notes; Set values[fcdsp::kNumModeParams]; };
constexpr float ratio(float r) { return 1.0f - 1.0f / r; }
const Entry entries[] = {
#include "upstream/factory/clean.inc"
#include "upstream/factory/bus-g.inc"
#include "upstream/factory/fet-76.inc"
#include "upstream/factory/opto-2a.inc"
#include "upstream/factory/mu-67.inc"
#include "upstream/factory/diode-609.inc"
#include "upstream/factory/bus-25.inc"
#include "upstream/factory/brickwall.inc"
#include "upstream/factory/octo.inc"
#include "upstream/factory/console-e.inc"
#include "upstream/factory/opto-3a.inc"
#include "upstream/factory/diode-54.inc"
#include "upstream/factory/mu-mastering.inc"
#include "upstream/factory/opto-tube-1b.inc"
};

const char* idOf(int i) { return fcdsp::kHostParams[static_cast<std::size_t>(i)].id; }
float knobOf(int i, float plain) { return fcdsp::toNorm(fcomp::pid(i), plain); }

bool shown(const fcdsp::ParamSpec& s) { return s.kind != fcdsp::Kind::notApplicable; }
bool turns(const fcdsp::ParamSpec& s) { return s.kind == fcdsp::Kind::continuous || s.kind == fcdsp::Kind::stepped || s.kind == fcdsp::Kind::hybrid; }

/// The model's own start: what upstream's "load Mode defaults" gives, for what @p stated leaves open.
fcdsp::RawParams start(int model, const Entry* stated)
{
    fcdsp::RawParams raw;
    raw.modeSlot = static_cast<std::uint8_t>(model);
    raw.budget = fcdsp::LookaheadBudget::ms20;
    std::array<bool, fcdsp::kNumModeParams> has{};
    for (std::size_t i = 0; i < raw.v.size(); ++i) raw.v[i] = fcdsp::kHostParams[i].def;
    if (stated)
        for (const Set& s : stated->values)
            if (fcdsp::idx(s.pid) < raw.v.size()) raw.v[fcdsp::idx(s.pid)] = s.plain, has[fcdsp::idx(s.pid)] = true;
    for (const Pid p : fcdsp::kResolveOrder) {
        if (has[fcdsp::idx(p)]) continue;
        fcdsp::ParamView view;
        fcdsp::resolveView(*fcomp::entryOf(model).desc, raw, view);
        if (const fcdsp::ParamSpec* s = view.spec[fcdsp::idx(p)]; s && turns(*s)) raw.v[fcdsp::idx(p)] = s->defaultPlain;
    }
    return raw;
}

void spec(std::FILE* f, int model, const fcdsp::RawParams& raw, int i, const fcdsp::ParamSpec& s)
{
    std::fprintf(f, "{");
    if (s.label) std::fprintf(f, " n = \"%s\",", fcomp::plainWords(s.label).c_str());
    if (!turns(s)) std::fprintf(f, " fixed = true,");
    else std::fprintf(f, " d = %.6g,", static_cast<double>(knobOf(i, s.defaultPlain)));
    if (s.kind == fcdsp::Kind::stepped) {
        std::fprintf(f, " s = {");
        for (const fcdsp::Step& t : s.steps) {
            const float knob = knobOf(i, t.plain);
            std::fprintf(f, " { %.6g, \"%s\", \"%s\" },", static_cast<double>(knob), fcomp::plainWords(t.label).c_str(), fcomp::wordsOf(model, raw, i, knob).c_str());
        }
        std::fprintf(f, " },");
    }
}

}  // namespace

int main()
{
    std::FILE* f = std::fopen("models.lua", "w");
    if (!f) return std::perror("models.lua"), 1;
    std::fprintf(f, "-- Written by tables.cpp from upstream's tables: not by hand. What each of FCOMP's models calls its values (n), where\n"
                    "-- they start (d, as the knob's 0..1), the steps of one that has them (s: the knob, its short name, its words), what is\n"
                    "-- fixed in the circuit; a value not named is not in that model. by, at: another spec while value `by` shows step at.\n"
                    "local MODELS = {\n");
    for (int m = 0; m < fcomp::models; ++m) {
        const fcdsp::ModeDescriptor& d = *fcomp::entryOf(m).desc;
        std::fprintf(f, "  { name = \"%s\", line = \"%s\", p = {\n", std::string(d.name).c_str(), fcomp::plainWords(d.topologyLine).c_str());
        const fcdsp::RawParams raw = start(m, nullptr);
        for (int i = 0; i < own; ++i) {
            const fcdsp::ParamEntry& e = d.params.e[static_cast<std::size_t>(i)];
            if (!shown(e.spec)) continue;
            std::fprintf(f, "    %s = ", idOf(i));
            spec(f, m, raw, i, e.spec);
            if (!e.variants.empty()) {
                std::fprintf(f, " by = \"%s\", at = {", idOf(static_cast<int>(fcdsp::idx(e.driver))));
                for (const fcdsp::Variant& v : e.variants) {
                    std::fprintf(f, " [%d] = ", v.driverStep + 1);
                    spec(f, m, raw, i, v.spec);
                    std::fprintf(f, " },");
                }
                std::fprintf(f, " },");
            }
            std::fprintf(f, " },\n");
        }
        std::fprintf(f, "  } },\n");
    }
    std::fprintf(f, "}\n");
    std::fclose(f);

    f = std::fopen("presets.txt", "w");
    if (!f) return std::perror("presets.txt"), 1;
    std::fprintf(f, "# FCOMP's own presets, for the effect list: FCompressor's factory presets (GPL-3.0), written by tables.cpp, not by hand.\n"
                    "# \"preset NAME\", then \"id value\"; a value not named is its default. A knob's value is its place, 0 to 1.\n");
    const auto write = [&](int m, const std::string& name, const Entry* e) {
        std::fprintf(f, "preset %s\nmode %d\n", name.c_str(), m);
        const fcdsp::RawParams raw = start(m, e);
        for (int i = 0; i < own; ++i) {
            const float plain = raw.v[static_cast<std::size_t>(i)], def = fcdsp::kHostParams[static_cast<std::size_t>(i)].def;
            if (plain != def) std::fprintf(f, "%s %.6g\n", idOf(i), static_cast<double>(knobOf(i, plain)));
        }
    };
    for (int m = 0; m < fcomp::models; ++m) {
        const fcdsp::ModeDescriptor& d = *fcomp::entryOf(m).desc;
        write(m, std::string(d.name), nullptr);
        for (const Entry& e : entries)
            if (d.key == e.mode) write(m, std::string(d.name) + " " + e.name, &e);
    }
    std::fclose(f);
    return 0;
}
