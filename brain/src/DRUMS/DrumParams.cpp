#include "DrumSynth.hpp"
#include "cell/AcousticDrums.hpp"

#include "RACKATTACK/RackDrum.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>

/// @file DrumParams.cpp
/// @brief What the drum models' parameters are: their ranges, defaults, curves and texts.
///
/// Apart from DrumSynth.cpp so that the drum cells (src/DRUMS/BLAST, src/DRUMS/RACKATTACK) map a value
/// through exactly the curves the core does. Two copies of this would drift, and a BLAST sound
/// that came out differently from a cell than from the core would be a bug nobody could hear the
/// cause of. Nothing here holds state: it is the description, not the voices.

namespace {


using Info = DrumSynth::ParamInfo;
using Curve = DrumSynth::Curve;
using Display = RackDrum::Display;

const std::vector<std::string> models{"ATTACK", "BLAST", "GEONKICK", "WEIRD", "BELL", "MESH", "ACOUSTIC"};
const std::vector<std::string> blastInstruments{"BD", "SD", "TOM", "HAT", "CYM"};
const std::vector<std::string> oplWaves{"SINE", "HALF", "ABS", "QUART", "ALT", "CAMEL", "SQR", "LSAW"};
/// The OPL MULT register's sixteen values, the repeats included: the chip has them.
const std::vector<std::string> oplMults{"x0.5", "x1", "x2", "x3", "x4", "x5", "x6", "x7",
                                        "x8", "x9", "x10", "x10", "x12", "x12", "x15", "x15"};
const std::vector<std::string> lfoShapes{"SIN", "TRI", "SAW+", "SAW-", "SQR", "PLS", "EXP+", "EXP-", "RND", "SMTH"};
const std::vector<std::string> drillOptions{"OFF", "x2", "x3", "x4", "x6", "x8"};

// the RackAttack's choices, in its order
const std::vector<std::string> raShapes{"TRI", "SINE", "SQR", "SAW", "S&H", "NOISE", "HH CL", "HH OP", "CRASH"};
const std::vector<std::string> raStarts{"PEAK+", "PEAK-", "ZERO", "FREE"};
const std::vector<std::string> raSources{"ENV 1", "ENV 2", "LFO 1", "LFO 2"};
const std::vector<std::string> raControls{"VEL", "WHEEL", "PRESS", "BREATH", "FOOT", "KEY"};
const std::vector<std::string> raFilters{"BYPASS", "LP", "BP", "HP", "NOTCH", "SHELF", "BELL", "S&H"};
const std::vector<std::string> raLfoShapes{"SINE", "TRI", "SQR", "SAW", "RND", "S&H"};
const std::vector<std::string> raSyncs{"OFF", "KEY", "8 BAR", "4 BAR", "2 BAR", "1 BAR",
                                       "1/2.", "1/1T", "1/2", "1/4.", "1/2T", "1/4", "1/8.", "1/4T", "1/8",
                                       "1/16.", "1/8T", "1/16", "1/32.", "1/16T", "1/32", "1/64.", "1/32T", "1/64", "1/64T"};
const std::vector<std::string> offOn{"OFF", "ON"};

// GEONKICK's and WEIRDDRUMS' choices, in their order
const std::vector<std::string> gkFilters{"LP", "HP", "BP"};
const std::vector<std::string> gkWaves{"SINE", "SQR", "TRI", "SAW", "WHITE", "PINK", "BROWN", "SAMPLE"};
const std::vector<std::string> gkDistortions{"HARD", "TANH", "ATAN", "EXP", "POLY", "LOG", "FOLD", "HALF", "FULL", "OLD"};
const std::vector<std::string> gkPlayback{"FULL", "NOTE OFF", "CUT"};
const std::vector<std::string> wdWaves{"SINE", "SAW", "SQR"};
const std::vector<std::string> wdFilters{"LP", "BP", "HP"};
// MESH's (src/DRUMS/MESHDRUM, cell/MeshBodies.hpp)
const std::vector<std::string> pmExciters{"STICK", "MALLET", "HAND", "BRUSH", "BOW"};
const std::vector<std::string> pmBodies{"MEMBRANE", "TOM", "BAR", "MARIMBA", "PLATE", "BELL", "BOWL", "BLOCK"};
// ACOUSTIC's drums (src/DRUMS/ACOUSTICDRUM), by their names
const std::vector<std::string> acDrums = [] {
    std::vector<std::string> names;
    for (const acoustic::Drum& d : acoustic::drums) names.emplace_back(d.name);
    return names;
}();

Info plainReal(const char* id, const char* label, float def)
{
    return Info{id, label, ParamKind::real, 0.0f, 1.0f, def, Curve::plain, 0.0f, 0.0f, {}};
}

Info curved(const char* id, const char* label, float def, Curve curve, float low, float high)
{
    return Info{id, label, ParamKind::real, 0.0f, 1.0f, def, curve, low, high, {}};
}

Info bipolar(const char* id, const char* label, Curve curve, float range)
{
    return Info{id, label, ParamKind::real, -1.0f, 1.0f, 0.0f, curve, 0.0f, range, {}};
}

Info choice(const char* id, const char* label, const std::vector<std::string>& options, float def = 0.0f)
{
    return Info{id, label, ParamKind::option, 0.0f, static_cast<float>(options.size() - 1), def, Curve::plain, 0.0f, 0.0f, options};
}

Info whole(const char* id, const char* label, float max, float def, Curve curve = Curve::plain)
{
    return Info{id, label, ParamKind::integer, 0.0f, max, def, curve, 0.0f, 0.0f, {}};
}

/// @brief A RackAttack value, 0..127 unless said, shown as @p display.
Info rack(const char* id, const char* label, float def, Display display, float max = 127.0f, float min = 0.0f)
{
    return Info{id, label, ParamKind::integer, min, max, def, Curve::rack, static_cast<float>(display), 0.0f, {}};
}

/// @brief A RackAttack bipolar amount: 0..127, 64 is none.
Info amount(const char* id, const char* label)
{
    return rack(id, label, 64.0f, Display::bipolar);
}

/// @brief The parameters, in @ref DrumSynth::Param order.
/// @brief Keeps a made-up id or label for good (ParamInfo holds the pointer).
const char* kept(std::string text)
{
    static std::deque<std::string> store;
    store.push_back(std::move(text));
    return store.back().c_str();
}

/// @brief A frequency knob from @p low to @p high Hz that starts at @p hz.
Info hz(const char* id, const char* label, float hz, float low, float high)
{
    return curved(id, label, std::log(hz / low) / std::log(high / low), Curve::frequency, low, high);
}

/// @brief A knob over @p low .. @p high on a log scale (a factor, a drive) that starts at @p at.
Info ranged(const char* id, const char* label, float at, float low, float high)
{
    return curved(id, label, std::log(at / low) / std::log(high / low), Curve::ratio, low, high);
}

/// @brief A plain value from 0 to @p max (an amplitude that goes past 1) that starts at @p def.
Info linear(const char* id, const char* label, float def, float max)
{
    return Info{id, label, ParamKind::real, 0.0f, max, def, Curve::plain, 0.0f, 0.0f, {}};
}

/// @brief A time knob up to @p high seconds that starts at @p seconds.
Info secs(const char* id, const char* label, float seconds, float high)
{
    return curved(id, label, std::cbrt(seconds / high), Curve::seconds, 0.0f, high);
}

/// @brief GEONKICK's rows, in src/DRUMS/GEONKICK's order: sixteen global places, four for each of the
///        three layers, sixteen for each of the nine oscillators. The places a run does not use are
///        rows too, so that a control's number in the cell is its row here less @ref DrumSynth::gkFirst.
void geonkickRows(std::vector<Info>& t)
{
    const float cutoff = 1262.0f;   // where geonkick's own filters start
    // ranges as upstream's own knobs have them (its general, filter and distortion views)
    const Info globals[] = {
        secs("gk.length", "LENGTH", 0.3f, 4.0f),
        linear("gk.amp", "AMP", 0.8f, 4.0f),
        linear("gk.limiter", "LIMIT", 0.9f, 4.0f),
        choice("gk.flt.on", "FILTER", offOn),
        choice("gk.flt.type", "TYPE", gkFilters),
        hz("gk.flt.cut", "CUTOFF", cutoff, 20.0f, 20000.0f),
        ranged("gk.flt.q", "Q", 1.0f, 1.0f, 1000.0f),
        choice("gk.dist.on", "DIST", offOn),
        ranged("gk.dist.drive", "DRIVE", 1.0f, 1.0f, 63.0f),
        plainReal("gk.dist.in", "IN", 1.0f),
        ranged("gk.dist.out", "OUT", 1.0f, 0.01f, 10.0f),
        choice("gk.playback", "PLAY", gkPlayback),
        plainReal("gk.hum.vel", "HUM VEL", 0.0f),
        plainReal("gk.hum.time", "HUM TIME", 0.0f),
        choice("gk.dist.type", "TYPE", gkDistortions, 1.0f),
        whole("gk.preset", "PRESET", 1023.0f, 0.0f),   // the preset whose envelopes the cell loads (src/DRUMS/GEONKICK/Shapes.inc)
    };
    for (const Info& g : globals) t.push_back(g);
    // one layer and one oscillator sound to begin with, so a track that has just picked GEONKICK is not silent
    for (int l = 1; l <= 3; ++l) {
        const std::string k = "gk.l" + std::to_string(l) + ".";
        t.push_back(choice(kept(k + "on"), "ON", offOn, l == 1 ? 1.0f : 0.0f));
        t.push_back(plainReal(kept(k + "amp"), "AMP", 0.8f));
        t.push_back(plainReal(kept(k + "r2"), "", 0.0f));
        t.push_back(plainReal(kept(k + "r3"), "", 0.0f));
    }
    for (int o = 1; o <= 9; ++o) {
        const std::string k = "gk.o" + std::to_string(o) + ".";
        t.push_back(choice(kept(k + "on"), "ON", offOn, o == 1 ? 1.0f : 0.0f));
        t.push_back(choice(kept(k + "wave"), "WAVE", gkWaves));
        t.push_back(linear(kept(k + "amp"), "AMP", 0.8f, 4.0f));
        t.push_back(hz(kept(k + "freq"), "FREQ", 40.0f, 20.0f, 20000.0f));
        t.push_back(plainReal(kept(k + "phase"), "PHASE", 0.0f));
        Info pitch = bipolar(kept(k + "pitch"), "PITCH", Curve::semitones, 48.0f);
        t.push_back(pitch);
        t.push_back(plainReal(kept(k + "noise"), "DENSITY", 0.5f));
        t.push_back(choice(kept(k + "flt.on"), "FILTER", offOn));
        t.push_back(choice(kept(k + "flt.type"), "TYPE", gkFilters));
        t.push_back(hz(kept(k + "flt.cut"), "CUTOFF", cutoff, 20.0f, 20000.0f));
        t.push_back(ranged(kept(k + "flt.q"), "Q", 1.0f, 1.0f, 1000.0f));
        t.push_back(choice(kept(k + "dist.on"), "DIST", offOn));
        t.push_back(ranged(kept(k + "dist.drive"), "DRIVE", 1.0f, 1.0f, 63.0f));
        t.push_back(choice(kept(k + "fm"), "FM", offOn));   // frequency-modulates the next oscillator up
        for (int r = 14; r < 16; ++r) t.push_back(plainReal(kept(k + "r" + std::to_string(r)), "", 0.0f));
    }
}

/// @brief WEIRDDRUMS' rows, in src/DRUMS/WEIRDDRUMS' order; the defaults are a kick (a 60 Hz sine
///        swept down, a touch of noise, a little drive), so a track that picks it is not silent.
void weirdDrumsRows(std::vector<Info>& t)
{
    t.push_back(secs("wd.osc.attack", "ATTACK", 0.0001f, 1.0f));
    t.push_back(secs("wd.osc.decay", "DECAY", 0.5f, 2.0f));
    t.push_back(hz("wd.osc.freq", "FREQ", 60.0f, 20.0f, 20000.0f));
    t.push_back(choice("wd.osc.wave", "WAVE", wdWaves));
    t.push_back(plainReal("wd.pitch.amount", "P ENV", 0.15f));
    t.push_back(secs("wd.pitch.rate", "P RATE", 0.05f, 1.0f));
    t.push_back(plainReal("wd.lfo.amount", "LFO", 0.0f));
    t.push_back(hz("wd.lfo.rate", "L RATE", 0.1f, 0.1f, 80.0f));
    t.push_back(choice("wd.noise.type", "TYPE", wdFilters));
    t.push_back(hz("wd.noise.cutoff", "CUTOFF", 9000.0f, 20.0f, 18000.0f));
    t.push_back(plainReal("wd.noise.reso", "RESO", 0.2f));
    t.push_back(secs("wd.noise.attack", "N ATT", 0.0001f, 1.0f));
    t.push_back(secs("wd.noise.decay", "N DEC", 0.04f, 2.0f));
    t.push_back(plainReal("wd.mix", "MIX", 0.2f));
    t.push_back(plainReal("wd.distort", "DRIVE", 0.1f));
    t.push_back(plainReal("wd.level", "LEVEL", 0.9f));
}

const std::vector<Info>& paramTable()
{
    static const std::vector<Info> table = [] {
    std::vector<Info> table{
        // ATTACK - the defaults are the RackAttack's initial sound
        choice("ra.o1.shape", "SHAPE", raShapes, 1.0f),
        rack("ra.o1.pitch", "PITCH", 90.0f, Display::pitch),
        rack("ra.o1.fine", "DETUNE", 0.0f, Display::fine),
        choice("ra.o1.start", "START", raStarts),
        amount("ra.o1.pmod", "P MOD"),
        amount("ra.o1.pctl", "P CTRL"),
        choice("ra.o1.psrc", "P SRC", raSources),
        choice("ra.o1.pcsrc", "CTRL SRC", raControls),
        rack("ra.fm", "FM", 0.0f, Display::fm),
        amount("ra.fm.mod", "FM MOD"),
        amount("ra.fm.ctl", "FM CTRL"),
        choice("ra.fm.src", "FM SRC", raSources),
        choice("ra.fm.csrc", "CTRL SRC", raControls),
        choice("ra.o2.shape", "SHAPE", raShapes, 1.0f),
        rack("ra.o2.pitch", "PITCH", 90.0f, Display::pitch),
        rack("ra.o2.fine", "DETUNE", 0.0f, Display::fine),
        choice("ra.o2.start", "START", raStarts),
        amount("ra.o2.pmod", "P MOD"),
        amount("ra.o2.pctl", "P CTRL"),
        choice("ra.o2.psrc", "P SRC", raSources),
        choice("ra.o2.pcsrc", "CTRL SRC", raControls),
        rack("ra.mix1", "OSC 1", 100.0f, Display::percent),
        rack("ra.mix2", "OSC 2", 0.0f, Display::percent),
        rack("ra.ring", "RING", 0.0f, Display::percent),
        amount("ra.o2.mod", "O2 MOD"),
        amount("ra.o2.ctl", "O2 CTRL"),
        choice("ra.o2.src", "O2 SRC", raSources),
        choice("ra.o2.csrc", "CTRL SRC", raControls),
        rack("ra.crack.mix", "CRACK", 0.0f, Display::percent),
        rack("ra.crack.speed", "SPEED", 64.0f, Display::crackSpeed),
        rack("ra.crack.len", "LENGTH", 3.0f, Display::crackLength, static_cast<float>(RackDrum::crackInfinite)),
        choice("ra.f.type", "TYPE", raFilters, 1.0f),
        rack("ra.f.cutoff", "CUTOFF", 127.0f, Display::cutoff),
        rack("ra.f.reso", "RESO", 0.0f, Display::number),
        rack("ra.f.drive", "DRIVE", 0.0f, Display::drive),
        rack("ra.f.key", "KEYTRK", 64.0f, Display::keytrack),
        amount("ra.f.mod1", "MOD 1"),
        amount("ra.f.ctl1", "CTRL 1"),
        choice("ra.f.src1", "SRC 1", raSources),
        choice("ra.f.csrc1", "CTRL SRC", raControls),
        amount("ra.f.mod2", "MOD 2"),
        amount("ra.f.ctl2", "CTRL 2"),
        choice("ra.f.src2", "SRC 2", raSources, 2.0f),
        choice("ra.f.csrc2", "CTRL SRC", raControls),
        rack("ra.vol", "VOLUME", 100.0f, Display::number),
        amount("ra.vol.mod", "VOL MOD"),
        choice("ra.vol.src", "VOL SRC", raSources, 1.0f),
        rack("ra.pan", "PAN", 64.0f, Display::pan),
        amount("ra.pan.mod", "PAN MOD"),
        amount("ra.pan.ctl", "PAN CTRL"),
        choice("ra.pan.src", "PAN SRC", raSources, 3.0f),
        choice("ra.pan.csrc", "CTRL SRC", raControls),
        rack("ra.e1.a", "ATTACK", 0.0f, Display::attack),
        rack("ra.e1.d", "DECAY", 40.0f, Display::time),
        rack("ra.e1.s", "SUSTAIN", 0.0f, Display::percent),
        rack("ra.e1.r", "RELEASE", 0.0f, Display::release),
        rack("ra.e1.shape", "SHAPE", 0.0f, Display::percent),
        rack("ra.e2.a", "ATTACK", 0.0f, Display::attack),
        rack("ra.e2.d", "DECAY", 80.0f, Display::time),
        rack("ra.e2.s", "SUSTAIN", 0.0f, Display::percent),
        rack("ra.e2.r", "RELEASE", 0.0f, Display::release),
        rack("ra.e2.shape", "SHAPE", 0.0f, Display::percent),
        rack("ra.l1.speed", "SPEED", 32.0f, Display::lfoSpeed),
        choice("ra.l1.shape", "SHAPE", raLfoShapes, 1.0f),
        choice("ra.l1.sync", "SYNC", raSyncs),
        choice("ra.l1.once", "ONE SHOT", offOn),
        rack("ra.l2.speed", "SPEED", 32.0f, Display::lfoSpeed),
        choice("ra.l2.shape", "SHAPE", raLfoShapes),
        choice("ra.l2.sync", "SYNC", raSyncs),
        amount("ra.l2.mod", "SPD MOD"),
        choice("ra.l2.csrc", "CTRL SRC", raControls),
        rack("ra.transpose", "TRANSP", 0.0f, Display::semitones, 48.0f, -48.0f),
        choice("model", "MODEL", models),
        choice("blast.inst", "INSTR", blastInstruments),
        whole("blast.level", "LEVEL", 63.0f, 63.0f),
        choice("blast.wave", "WAVE", oplWaves),
        choice("blast.mult", "MULT", oplMults, 1.0f),
        curved("blast.tune", "TUNE", 0.537f, Curve::frequency, 2.0f, 6000.0f),   // 147 Hz; the device's drums: 2.1..48.5 Hz
        Info{"blast.fall", "FALL", ParamKind::real, -1.0f, 1.0f, 0.6f, Curve::plain, 0.0f, 0.0f, {}},  // below 0: a rise
        whole("blast.attack", "ATTACK", 14.0f, 0.0f),
        whole("blast.decay", "DECAY", 15.0f, 9.0f, Curve::openSteps),
        whole("blast.mod.level", "LEVEL", 63.0f, 36.0f),
        choice("blast.mod.wave", "WAVE", oplWaves),
        choice("blast.mod.mult", "MULT", oplMults, 1.0f),
        curved("blast.mod.tune", "TUNE 2", 0.715f, Curve::frequency, 2.0f, 6000.0f),  // 612 Hz
        Info{"blast.mod.fall", "MULT FALL", ParamKind::real, -1.0f, 1.0f, 0.0f, Curve::plain, 0.0f, 0.0f, {}},
        whole("blast.mod.attack", "ATTACK", 14.0f, 0.0f),
        whole("blast.mod.decay", "DECAY", 15.0f, 10.0f, Curve::openSteps),
        whole("blast.feedback", "FEEDBACK", 7.0f, 4.0f),
        bipolar("blast.bend", "BEND", Curve::semitones, 24.0f),
        curved("blast.trem.rate", "RATE", 0.6f, Curve::frequency, 0.1f, 40.0f),
        plainReal("blast.trem.depth", "DEPTH", 0.0f),
        choice("blast.trem.shape", "SHAPE", lfoShapes),
        curved("blast.vib.rate", "RATE", 0.6f, Curve::frequency, 0.1f, 40.0f),
        plainReal("blast.vib.depth", "DEPTH", 0.0f),
        choice("blast.vib.shape", "SHAPE", lfoShapes),
        choice("blast.drill", "DRILL", drillOptions),
        curved("blast.freeze", "FREEZE", 0.0f, Curve::seconds, 0.0f, 2.0f),
        plainReal("blast.wiggle", "WIGGLE", 0.0f),
    };
    geonkickRows(table);
    weirdDrumsRows(table);
    // BELL: Nijimon Bell's knobs at its first preset (MIDNIGHT FART), and TUNE in semitones from its C4
    table.push_back(plainReal("nb.bite", "BITE", 0.32f));
    table.push_back(plainReal("nb.decay", "DECAY", 0.24f));
    table.push_back(plainReal("nb.tone", "TONE", 0.34f));
    table.push_back(plainReal("nb.drive", "DRIVE", 0.38f));
    table.push_back(plainReal("nb.gain", "GAIN", 0.76f));
    table.push_back(Info{"nb.tune", "TUNE", ParamKind::integer, -24.0f, 24.0f, 0.0f, Curve::plain, 0.0f, 0.0f, {}});
    // MESH: a tom struck with a stick, a little of the mesh under it (MeshDrum::defaults)
    table.push_back(choice("pm.exciter", "EXCITER", pmExciters));
    table.push_back(plainReal("pm.hard", "HARD", 0.55f));
    table.push_back(plainReal("pm.pos", "POSITION", 0.3f));
    table.push_back(plainReal("pm.pressure", "PRESSURE", 0.5f));
    table.push_back(secs("pm.attack", "ATTACK", 0.05f, 1.0f));
    table.push_back(choice("pm.body", "BODY", pmBodies, 1.0f));
    table.push_back(hz("pm.freq", "FREQ", 110.0f, 20.0f, 2000.0f));
    table.push_back(secs("pm.decay", "DECAY", 0.7f, 8.0f));
    table.push_back(plainReal("pm.damp", "DAMP", 0.45f));
    table.push_back(plainReal("pm.spread", "SPREAD", 0.5f));
    table.push_back(plainReal("pm.bend", "BEND", 0.15f));
    table.push_back(plainReal("pm.mesh", "MESH", 0.25f));
    table.push_back(plainReal("pm.size", "SIZE", 0.45f));
    table.push_back(secs("pm.mdecay", "M DECAY", 0.6f, 6.0f));
    table.push_back(hz("pm.tone", "M TONE", 6000.0f, 200.0f, 18000.0f));
    table.push_back(plainReal("pm.nonlin", "NONLIN", 0.0f));
    table.push_back(plainReal("pm.tomesh", "TO MESH", 0.15f));
    table.push_back(plainReal("pm.tobody", "TO BODY", 0.0f));
    table.push_back(plainReal("pm.drive", "DRIVE", 0.1f));
    table.push_back(plainReal("pm.level", "LEVEL", 0.8f));
    table.push_back(Info{"pm.tune", "TUNE", ParamKind::integer, -24.0f, 24.0f, 0.0f, Curve::plain, 0.0f, 0.0f, {}});
    // ACOUSTIC: the snare as it was recorded; half way leaves a control's part of the drum alone (AcousticDrum::defaults)
    table.push_back(choice("ac.drum", "DRUM", acDrums, 1.0f));
    table.push_back(plainReal("ac.hard", "HARD", 0.5f));
    table.push_back(plainReal("ac.pos", "POSITION", 0.5f));
    table.push_back(plainReal("ac.stroke", "STROKE", 0.5f));
    table.push_back(plainReal("ac.bend", "BEND", 0.5f));
    table.push_back(Info{"ac.tune", "TUNE", ParamKind::integer, -24.0f, 24.0f, 0.0f, Curve::plain, 0.0f, 0.0f, {}});
    table.push_back(plainReal("ac.size", "SIZE", 0.5f));
    table.push_back(plainReal("ac.shell", "SHELL", 0.5f));
    table.push_back(plainReal("ac.decay", "DECAY", 0.5f));
    table.push_back(plainReal("ac.damp", "DAMP", 0.0f));
    table.push_back(plainReal("ac.wires", "WIRES", 0.5f));
    table.push_back(plainReal("ac.wdecay", "W DECAY", 0.5f));
    table.push_back(plainReal("ac.rattle", "RATTLE", 0.0f));
    table.push_back(plainReal("ac.human", "HUMAN", 0.3f));
    table.push_back(plainReal("ac.width", "WIDTH", 0.3f));
    table.push_back(plainReal("ac.drive", "DRIVE", 0.0f));
    table.push_back(plainReal("ac.level", "LEVEL", 0.8f));
    if (static_cast<int>(table.size()) != DrumSynth::paramCount) {   // a row missing or extra: every index after it is wrong
        std::fprintf(stderr, "DrumSynth: %zu parameter rows for %d parameters\n", table.size(), static_cast<int>(DrumSynth::paramCount));
        std::abort();
    }
    return table;
    }();
    return table;
}

/// @brief What @p value of parameter @p info controls, in Hz, seconds, a ratio, semitones or octaves.
float physicalValue(const Info& info, float value)
{
    switch (info.curve) {
    case Curve::frequency:
    case Curve::ratio:
        return info.low * std::pow(info.high / info.low, value);
    case Curve::seconds:
    case Curve::openSeconds:
        return value * value * value * info.high;
    case Curve::semitones:
    case Curve::octaves:
        return value * info.high;
    case Curve::openSteps:
    case Curve::plain:
    case Curve::rack:
        break;
    }
    return value;
}

}  // namespace

const char* DrumSynth::cellProgram(int model)
{
    static const char* const programs[modelCount] = {"rackattack", "blast", "geonkick", "weirddrums", "nijimonbell", "meshdrum", "acousticdrum"};
    return programs[std::clamp(model, 0, modelCount - 1)];
}

int DrumSynth::firstParam(int model)
{
    static const int first[modelCount] = {raO1Shape, bbInstrument, gkFirst, wdFirst, nbBite, pmFirst, acFirst};
    return first[std::clamp(model, 0, modelCount - 1)];
}

int DrumSynth::controlCount(int model)
{
    static const int count[modelCount] = {raTranspose - raO1Shape + 1, bbWiggle - bbInstrument + 1, geonkickControls, weirdDrumsControls, bellControls, meshControls, acousticControls};
    return count[std::clamp(model, 0, modelCount - 1)];
}

int DrumSynth::modelOf(int param)
{
    for (int m = 0; m < modelCount; ++m)
        if (param >= firstParam(m) && param < firstParam(m) + controlCount(m)) return m;
    return -1;
}

float DrumSynth::cellValue(int param, float value)
{
    const int m = modelOf(param);
    if (m != modelGeonkick && m != modelWeirdDrums) return value;
    const ParamInfo& p = info(param);
    switch (p.curve) {
    case Curve::frequency:
    case Curve::ratio:
    case Curve::seconds:
    case Curve::openSeconds:
    case Curve::semitones:
    case Curve::octaves:
        return physical(param, value);
    default:
        return value;
    }
}

const DrumSynth::ParamInfo& DrumSynth::info(int param)
{
    return paramTable()[static_cast<std::size_t>(std::clamp(param, 0, paramCount - 1))];
}

float DrumSynth::physical(int param, float value)
{
    return physicalValue(info(param), value);
}

float DrumSynth::valueFor(int param, float physical)
{
    const ParamInfo& p = info(param);
    switch (p.curve) {
    case Curve::frequency:
    case Curve::ratio:
        return std::clamp(std::log(physical / p.low) / std::log(p.high / p.low), 0.0f, 1.0f);
    case Curve::seconds:
    case Curve::openSeconds:
        return std::clamp(std::cbrt(physical / p.high), 0.0f, 1.0f);
    case Curve::semitones:
    case Curve::octaves:
        return std::clamp(physical / p.high, -1.0f, 1.0f);
    case Curve::openSteps:
    case Curve::plain:
    case Curve::rack:
        break;
    }
    return physical;
}

void DrumSynth::valueText(int param, float value, char* out, std::size_t size)
{
    const ParamInfo& p = info(param);
    const float x = physicalValue(p, value);
    const double shown = static_cast<double>(x);
    switch (p.curve) {
    case Curve::frequency:
        if (x >= 1000.0f)
            std::snprintf(out, size, "%.1fk", shown / 1000.0);
        else if (x < 100.0f)
            std::snprintf(out, size, "%.1fHz", shown);
        else
            std::snprintf(out, size, "%.0fHz", shown);
        return;
    case Curve::ratio:
        std::snprintf(out, size, "x%.2f", shown);
        return;
    case Curve::openSeconds:
        if (value >= 0.995f) {
            std::snprintf(out, size, "OPEN");
            return;
        }
        [[fallthrough]];
    case Curve::seconds:
        if (param == bbFreeze && value <= 0.0f) {
            std::snprintf(out, size, "OFF");
            return;
        }
        if (x >= 1.0f)
            std::snprintf(out, size, "%.2fs", shown);
        else
            std::snprintf(out, size, "%.0fms", shown * 1000.0);
        return;
    case Curve::semitones:
        std::snprintf(out, size, "%+.0fst", shown);
        return;
    case Curve::octaves:
        std::snprintf(out, size, "%+.1foc", shown);
        return;
    case Curve::rack:
        if (p.kind != ParamKind::option) {
            RackDrum::valueText(static_cast<RackDrum::Display>(static_cast<int>(p.low)), value, out, size);
            return;
        }
        break;
    case Curve::openSteps:
        if (value >= p.max - 0.5f) {
            std::snprintf(out, size, "OPEN");
            return;
        }
        break;
    case Curve::plain:
        break;
    }
    if (p.kind == ParamKind::option && !p.options.empty()) {
        const int choice = std::clamp(static_cast<int>(value + 0.5f), 0, static_cast<int>(p.options.size()) - 1);
        std::snprintf(out, size, "%s", p.options[static_cast<std::size_t>(choice)].c_str());
        return;
    }
    if (p.kind == ParamKind::real && p.min < 0.0f)
        std::snprintf(out, size, "%+.0f%%", static_cast<double>(value) * 100.0);  // the falls: below 0 a rise
    else if (p.kind == ParamKind::real && p.max > 1.0f)
        std::snprintf(out, size, "%.2f", static_cast<double>(value));   // an amplitude that goes past 1
    else if (p.kind == ParamKind::real)
        std::snprintf(out, size, "%.0f%%", (value - p.min) / (p.max - p.min) * 100.0);
    else
        std::snprintf(out, size, "%.0f", static_cast<double>(value));
}
