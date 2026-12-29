// The pickers' lists: which parameters are of something in use (InUse), and the path each is found by (ParamPath).

#include "CORE/InUse.hpp"
#include "CORE/ParamPath.hpp"
#include "CORE/Parameters.hpp"

#include <cstdio>
#include <set>
#include <string>

static int fails = 0;
static void ck(const std::string& what, bool ok)
{
    std::printf("%-74s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static Parameter& add(Parameters& params, const char* id, const char* label, float def = 0.0f, float min = 0.0f, float max = 1.0f)
{
    return params.add(id, label, ParamKind::real, min, max, 0.01f, def, ParamRole::none, 0);
}

int main()
{
    using Places = std::vector<std::string>;
    ck("a track's value sits in the track", InUse::placesOf("track.12.sample.cutoff") == Places{"track.12"});
    ck("an insert's in the track and its slot", InUse::placesOf("track.3.fx2.riot.bite") == Places{"track.3", "track.3.fx2"});
    ck("an EQ's in the track and the EQ", InUse::placesOf("track.3.eq.p1") == Places{"track.3", "track.3.eq"});
    ck("but its switch in the track alone", InUse::placesOf("track.3.eq.on") == Places{"track.3"});
    ck("a cell's value called eq is no strip's EQ", InUse::placesOf("poly.1.jd.eq.low.gain") == Places{"poly.1"});
    ck("an LFO's", InUse::placesOf("mod.env.2.s3.level") == Places{"mod.env.2"});
    ck("a drum machine's strip", InUse::placesOf("tr707.bass.fx1.type") == Places{"tr707", "tr707.bass.fx1"} || InUse::placesOf("tr707.bass.fx1.type") == Places{"tr707", "tr707.fx1"});
    ck("a picture's route amount", InUse::placesOf("video.param.2.mod.1") == Places{"video", "video.param.2", "video.param.2.mod.1"});

    Parameters params;
    add(params, "track.0.level", "Level", 0, -60, 6);
    Parameter& send = add(params, "track.0.send.a", "Send");
    Parameter& type = add(params, "track.0.fx1.type", "FX", 0, 0, 30);
    add(params, "track.0.fx1.riot.bite", "BITE");
    Parameter& eq = add(params, "track.0.eq.on", "EQ");
    add(params, "track.0.eq.p1", "Low", 0.5f);
    add(params, "track.7.level", "Level", 0, -60, 6);
    Parameter& other = add(params, "track.7.send.b", "Send");
    add(params, "bus.a.level", "Level", 0, -60, 6);
    add(params, "bus.b.level", "Level", 0, -60, 6);
    Parameter& busFx = add(params, "bus.c.fx1.type", "FX", 0, 0, 30);
    add(params, "bus.c.level", "Level", 0, -60, 6);
    add(params, "tb303.1.look", "Look").set(1.0f);
    Parameter& cutoff = add(params, "tb303.2.cutoff", "Cutoff", 0.5f);
    const auto query = [](const std::string& place, const InUse& self) {
        if (place.rfind("track.", 0) == 0) return place == "track.0";
        return place.rfind("tb303.", 0) != 0 || self.touched(place);
    };
    const auto has = [&](const char* id) { return InUse(params, query).has(*params.find(id)); };
    ck("a track that is there is offered, one that is not is not", has("track.0.level") && !has("track.7.level"));
    ck("nor an insert slot with nothing in it", !has("track.0.fx1.riot.bite"));
    type.set(3.0f);
    ck("until there is an effect in", has("track.0.fx1.riot.bite"));
    ck("an EQ that is off: its switch only", has("track.0.eq.on") && !has("track.0.eq.p1"));
    eq.set(1.0f);
    ck("switched on, its values", has("track.0.eq.p1"));
    ck("a bus nothing is sent to is not in use", !has("bus.a.level"));
    send.set(0.5f);
    ck("one that is sent to is", has("bus.a.level"));
    other.set(0.5f);
    ck("a send of a track that is not there does not count", !has("bus.b.level"));
    ck("a bus with an effect in it is", !has("bus.c.level"));
    busFx.set(4.0f);
    ck("  once it has it", has("bus.c.level"));
    cutoff.set(0.7f);
    ck("a 303 set to something is in use; its panel's look is no use of it", has("tb303.2.cutoff") && !InUse(params, query).touched("tb303.1"));
    params.retire("track.0.level");
    ck("what has been taken away is not", !InUse(params, query).has(params.at(0)));

    // --- the paths ---
    parampath::Names names;
    names.strip = [](int t) { return "TRK " + std::to_string(t + 1) + " BD"; };
    names.track = names.strip;
    names.place = [](const std::string& place) -> std::string { return place == "track.3.fx1" ? "GLITCH" : place == "wasp.2" ? "WASP 2" : place == "poly.1" ? "JD-990" : ""; };
    Parameters all;
    const auto path = [&](const char* id, const char* label, const char* section = "", const char* group = "") {
        Parameter& p = add(all, id, label);
        p.setSection(section);
        p.setGroup(group);
        return parampath::text(parampath::of(p, names));
    };
    const auto is = [&](const std::string& got, const std::string& want) { ck(want, got == want); if (got != want) std::printf("   got %s\n", got.c_str()); };
    is(path("track.3.fx1.glitch.mix", "Mix"), "MIXER > TRK 4 BD > FX1 GLITCH > MIX");
    is(path("track.3.pan", "Pan"), "MIXER > TRK 4 BD > CHANNEL > PAN");
    is(path("track.3.send.b", "Send"), "MIXER > TRK 4 BD > SENDS > SEND B");
    is(path("track.3.eq.p1", "Low"), "MIXER > TRK 4 BD > EQ > LOW");
    is(path("track.3.sample.cutoff", "Cutoff"), "DRUMS > TRK 4 BD > SOUND > CUTOFF");
    is(path("track.8.synth.ra.o2.shape", "Shape"), "DRUMS > TRK 9 BD > SOUND > OSC 2 > SHAPE");
    is(path("wasp.2.cutoff", "Cutoff"), "ACID > WASP 2 > CUTOFF");
    is(path("tb303.1.step.5.accent", "Accent"), "ACID > 303-1 > STEPS > STEP 5 > ACCENT");
    is(path("poly.1.jd.cut", "Cutoff", "Tone 1"), "POLY > JD-990 > TONE 1 > CUTOFF");
    is(path("bus.a.fx2.type", "FX"), "MIXER > BUS A > FX2 > FX");
    is(path("master.level", "Level"), "MIXER > MASTER > CHANNEL > LEVEL");
    is(path("mod.env.2.s3.time", "Time"), "MOD > ENV 2 > STAGE 3 > TIME");
    is(path("mod.lfo.1.rate", "Rate"), "MOD > LFO 1 > RATE");
    is(path("ctrlr.evolver_1.x", "Cutoff", "", "CTRLR/EVOLVER 1/FILTER"), "CTRLR > EVOLVER 1 > FILTER > CUTOFF");
    is(path("tr707.t7.trim", "Trim"), "DRUMS > TR-707 > TRIM");
    is(path("tr707.bass.level", "Level").substr(0, 5), "MIXER");
    is(path("e99.md.3.freq", "Freq", "VCO"), "99\xE2\x82\xAC > VCO > FREQ");

    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
