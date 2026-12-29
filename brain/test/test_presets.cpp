// The presets. They exist so that each feature of the engine can be reached in
// one tap, which only works if loading one really does replace everything the
// last one set - otherwise a preset sounds different depending on its
// predecessor, which is worse than having none.
#include "ParamInfo.hpp"
#include "CTRLR/SynthPatches.hpp"
#include "CTRLR/SynthPresets.hpp"

#include <cmath>
#include <cstdio>
#include <string>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-62s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/// @brief A voice's value for @p id, in the parameter's own units.
static float valueOf(const SynthPatches& p, int voice, odyssey::Param id)
{
    const odyssey::ParamInfo* info = odyssey::paramInfo(id);
    return info ? odyssey::paramToValue(*info, p.raw(voice, id)) : 0.0f;
}

int main()
{
    const std::size_t count = synthPresetCount();
    std::printf("%zu presets\n", count);
    ck("there are presets to load", count >= 6);

    // ---- each one is named, described and does something -------------------
    {
        bool named = true, described = true, nonEmpty = true;
        for (std::size_t i = 0; i < count; ++i) {
            const SynthPreset& s = synthPresets()[i];
            if (!s.name || !*s.name) named = false;
            if (!s.blurb || !*s.blurb) described = false;
            if (s.settingCount == 0) nonEmpty = false;
        }
        ck("every preset has a name", named);
        ck("every preset says what it is for", described);
        ck("every preset sets something", nonEmpty);
    }

    // ---- loading leaves nothing of the preset before it --------------------
    // Load every preset, then load the first again, and check it matches a
    // clean load of the first. This is the property that actually matters.
    {
        SynthPatches fresh;
        applySynthPreset(fresh, 0, 0);

        SynthPatches dirty;
        for (std::size_t i = count; i-- > 0;) applySynthPreset(dirty, 0, i);
        applySynthPreset(dirty, 0, 0);

        bool same = true;
        std::string firstBad;
        for (std::size_t i = 0; i < odyssey::paramInfoCount; ++i) {
            const odyssey::ParamInfo& info = odyssey::paramInfoTable[i];
            if (SynthPatches::isGlobal(info.id)) continue;
            if (fresh.raw(0, info.id) != dirty.raw(0, info.id)) {
                same = false;
                if (firstBad.empty()) firstBad = info.label;
            }
        }
        for (int m = 0; m < SynthPatches::modSlots * 3; ++m) {
            const auto id = static_cast<odyssey::Param>(
                static_cast<int>(odyssey::Param::modBase) + m);
            if (fresh.raw(0, id) != dirty.raw(0, id)) {
                same = false;
                if (firstBad.empty()) firstBad = "mod slot";
            }
        }
        if (!same) std::printf("  first parameter that differed: %s\n", firstBad.c_str());
        ck("a preset loads the same whatever was loaded before it", same);
    }

    // ---- a preset touches only its own voice -------------------------------
    {
        SynthPatches p;
        const std::uint16_t before = p.raw(1, odyssey::Param::cutoff);
        applySynthPreset(p, 0, 2);
        ck("loading into one voice leaves the others alone",
           p.raw(1, odyssey::Param::cutoff) == before);
    }

    // ---- globals are not a preset's business -------------------------------
    // Master and the effects are shared, so a preset that set them would change
    // the level of every other voice along with its own.
    {
        SynthPatches p;
        const std::uint16_t master = p.raw(0, odyssey::Param::master);
        const std::uint16_t chorus = p.raw(0, odyssey::Param::chorusMix);
        for (std::size_t i = 0; i < count; ++i) applySynthPreset(p, 0, i);
        ck("no preset moves the master or the shared effects",
           p.raw(0, odyssey::Param::master) == master &&
           p.raw(0, odyssey::Param::chorusMix) == chorus);
    }

    // ---- each preset really reaches the feature it claims -------------------
    {
        SynthPatches p;
        auto load = [&p](const char* name) {
            for (std::size_t i = 0; i < synthPresetCount(); ++i)
                if (std::string(synthPresets()[i].name) == name) {
                    applySynthPreset(p, 0, i);
                    return true;
                }
            return false;
        };

        ck("DUO RING loads", load("DUO RING"));
        ck("...and is duophonic with the ring modulator up",
           valueOf(p, 0, odyssey::Param::duoMode) >= 0.5f &&
           valueOf(p, 0, odyssey::Param::ring) > 0.5f);

        ck("PLUCK loads", load("PLUCK"));
        ck("...and is a pluck: fast attack, no sustain",
           valueOf(p, 0, odyssey::Param::adsrA) < 0.02f &&
           valueOf(p, 0, odyssey::Param::adsrS) < 0.05f);

        ck("PAD loads", load("PAD"));
        ck("...and is a pad: slow either end, sustained",
           valueOf(p, 0, odyssey::Param::adsrA) > 0.3f &&
           valueOf(p, 0, odyssey::Param::adsrR) > 1.0f &&
           valueOf(p, 0, odyssey::Param::adsrS) > 0.5f);

        ck("SYNC loads", load("SYNC"));
        ck("...and has VCO2 synced", valueOf(p, 0, odyssey::Param::vco2Sync) >= 0.5f);

        ck("FOLDER loads", load("FOLDER"));
        ck("...and runs the wavefolder",
           static_cast<int>(valueOf(p, 0, odyssey::Param::driveModel)) ==
               static_cast<int>(odyssey::DriveModel::fold) &&
           valueOf(p, 0, odyssey::Param::driveAmt) > 0.2f);

        ck("MUFF loads", load("MUFF"));
        ck("...and runs the Big Muff",
           static_cast<int>(valueOf(p, 0, odyssey::Param::driveModel)) ==
               static_cast<int>(odyssey::DriveModel::bigMuff));
    }

    // ---- every value a preset asks for survives the wire -------------------
    // Values are stored as 0..65535, so what comes back is what the board will
    // actually use. A cutoff that round-trips to something else would mean the
    // preset is not the patch it says it is.
    {
        bool faithful = true;
        std::string worstName;
        float worstErr = 0.0f;
        for (std::size_t i = 0; i < count; ++i) {
            SynthPatches p;
            applySynthPreset(p, 0, i);
            const SynthPreset& preset = synthPresets()[i];
            for (std::size_t s = 0; s < preset.settingCount; ++s) {
                const odyssey::ParamInfo* info = odyssey::paramInfo(preset.settings[s].id);
                if (!info || info->kind != odyssey::ParamKind::continuous) continue;
                const float want = preset.settings[s].value;
                const float got = valueOf(p, 0, preset.settings[s].id);
                const float span = info->max - info->min;
                const float err = std::fabs(got - want) / (span != 0.0f ? span : 1.0f);
                if (err > worstErr) { worstErr = err; worstName = info->label; }
                if (err > 0.001f) faithful = false;
            }
        }
        std::printf("worst round-trip error: %.4f%% of range (%s)\n",
                    worstErr * 100.0f, worstName.c_str());
        ck("every preset value survives the trip to wire values", faithful);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
