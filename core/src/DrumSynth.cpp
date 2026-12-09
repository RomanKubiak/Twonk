#include "DrumSynth.hpp"

#include "BlastDrum.hpp"
#include "ChannelMixer.hpp"
#include "RackDrum.hpp"
#include "Sequencer.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>

/// @file DrumSynth.cpp
/// @brief Drum voices: a Waldorf RackAttack sound (ATTACK, see RackDrum.cpp) or an OPL3 rhythm
///        instrument (BLAST, see BlastDrum.cpp).

namespace {

using Info = DrumSynth::ParamInfo;
using Curve = DrumSynth::Curve;
using Display = RackDrum::Display;

const std::vector<std::string> models{"ATTACK", "BLAST"};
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
const std::vector<Info>& paramTable()
{
    static const std::vector<Info> table{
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

/// @brief One voice's parameters and the hits waiting for its next block.
struct Voice {
    static constexpr std::size_t maxHitsPerBlock = 32;

    /// @brief A hit waiting for its frame in the current block.
    struct Queued {
        DrumSynth::Hit hit;
        unsigned int frame = 0;
    };

    std::array<std::atomic<float>, DrumSynth::paramCount> params;
    std::array<Queued, maxHitsPerBlock> queued;
    std::size_t queuedCount = 0;

    Voice()
    {
        const std::vector<Info>& table = paramTable();
        for (std::size_t p = 0; p < params.size(); ++p)
            params[p].store(table[p].def, std::memory_order_relaxed);
    }

    float param(int which) const { return params[static_cast<std::size_t>(which)].load(std::memory_order_relaxed); }
    int option(int which) const { return static_cast<int>(std::lround(param(which))); }
    float physical(int which) const { return physicalValue(paramTable()[static_cast<std::size_t>(which)], param(which)); }

    /// @brief The ATTACK model's settings, from the parameters.
    RackDrum::Settings rackSettings() const
    {
        using S = DrumSynth;
        RackDrum::Settings s;
        for (int o = 0; o < 2; ++o) {
            const int base = o == 0 ? S::raO1Shape : S::raO2Shape;
            RackDrum::Osc& osc = s.osc[o];
            const int fine = o == 0 ? S::raO1Fine : S::raO2Fine;
            osc.shape = option(base);
            osc.pitch = option(base + 1);
            osc.fine = option(fine);
            osc.start = option(fine + 1);
            osc.pitchMod = option(fine + 2);
            osc.pitchCtl = option(fine + 3);
            osc.pitchSource = option(fine + 4);
            osc.pitchControl = option(fine + 5);
        }
        s.fm = option(S::raFm);
        s.fmMod = option(S::raFmMod);
        s.fmCtl = option(S::raFmCtl);
        s.fmSource = option(S::raFmSrc);
        s.fmControl = option(S::raFmCtlSrc);
        s.mix1 = option(S::raMix1);
        s.mix2 = option(S::raMix2);
        s.ring = option(S::raRing);
        s.osc2Mod = option(S::raO2Mod);
        s.osc2Ctl = option(S::raO2Ctl);
        s.osc2Source = option(S::raO2Src);
        s.osc2Control = option(S::raO2CtlSrc);
        s.crackMix = option(S::raCrackMix);
        s.crackSpeed = option(S::raCrackSpeed);
        s.crackLength = option(S::raCrackLength);
        s.filterType = option(S::raFilterType);
        s.cutoff = option(S::raCutoff);
        s.reso = option(S::raReso);
        s.drive = option(S::raDrive);
        s.keytrack = option(S::raKeytrack);
        for (int m = 0; m < 2; ++m) {
            const int base = m == 0 ? S::raCut1Mod : S::raCut2Mod;
            s.cutMod[m] = option(base);
            s.cutCtl[m] = option(base + 1);
            s.cutSource[m] = option(base + 2);
            s.cutControl[m] = option(base + 3);
        }
        s.volume = option(S::raVolume);
        s.volMod = option(S::raVolMod);
        s.volSource = option(S::raVolSrc);
        s.pan = option(S::raPan);
        s.panMod = option(S::raPanMod);
        s.panCtl = option(S::raPanCtl);
        s.panSource = option(S::raPanSrc);
        s.panControl = option(S::raPanCtlSrc);
        for (int e = 0; e < 2; ++e) {
            const int base = e == 0 ? S::raE1Attack : S::raE2Attack;
            s.env[e].attack = option(base);
            s.env[e].decay = option(base + 1);
            s.env[e].sustain = option(base + 2);
            s.env[e].release = option(base + 3);
            s.env[e].shape = option(base + 4);
        }
        s.lfo[0].speed = option(S::raL1Speed);
        s.lfo[0].shape = option(S::raL1Shape);
        s.lfo[0].sync = option(S::raL1Sync);
        s.lfo1OneShot = option(S::raL1OneShot) != 0;
        s.lfo[1].speed = option(S::raL2Speed);
        s.lfo[1].shape = option(S::raL2Shape);
        s.lfo[1].sync = option(S::raL2Sync);
        s.lfo2Mod = option(S::raL2Mod);
        s.lfo2Control = option(S::raL2CtlSrc);
        s.transpose = option(S::raTranspose);
        return s;
    }

    /// @brief The BLAST model's settings, from the parameters.
    BlastDrum::Settings blastSettings() const
    {
        using S = DrumSynth;
        BlastDrum::Settings s;
        s.instrument = option(S::bbInstrument);
        s.level = option(S::bbLevel);
        s.wave = option(S::bbWave);
        s.mult = option(S::bbMult);
        s.tuneHz = physical(S::bbTune);
        s.fall = param(S::bbFall);
        s.attack = option(S::bbAttack);
        s.decay = option(S::bbDecay);
        s.modLevel = option(S::bbModLevel);
        s.modWave = option(S::bbModWave);
        s.modMult = option(S::bbModMult);
        s.modTuneHz = physical(S::bbModTune);
        s.modFall = param(S::bbModFall);
        s.modAttack = option(S::bbModAttack);
        s.modDecay = option(S::bbModDecay);
        s.feedback = option(S::bbFeedback);
        s.bend = physical(S::bbBend);
        s.tremRate = physical(S::bbTremRate);
        s.tremDepth = param(S::bbTremDepth);
        s.tremShape = option(S::bbTremShape);
        s.vibRate = physical(S::bbVibRate);
        s.vibDepth = param(S::bbVibDepth);
        s.vibShape = option(S::bbVibShape);
        s.drill = option(S::bbDrill);
        s.freezeSeconds = physical(S::bbFreeze);
        s.wiggle = param(S::bbWiggle);
        return s;
    }
};

}  // namespace

/// @brief The voices and their render scratch.
struct DrumSynth::Impl {
    static constexpr std::size_t scratchFrames = 8192;
    std::array<Voice, voiceCount> voices;
    std::array<RackDrum, voiceCount> racks;    ///< Each voice's ATTACK model.
    std::array<BlastDrum, voiceCount> blasts;  ///< Each voice's BLAST model, its own chip.
    std::vector<float> blastOut = std::vector<float>(scratchFrames);
    std::vector<float> left = std::vector<float>(scratchFrames);
    std::vector<float> right = std::vector<float>(scratchFrames);
    ChannelMixer* mixer = nullptr;  ///< Where the voices go (not owned), or nullptr.
    std::atomic<float> tempo{120.0f};  ///< For the synced LFOs.
};

DrumSynth::DrumSynth() : impl(std::make_unique<Impl>()) {}

DrumSynth::~DrumSynth() = default;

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
    else if (p.kind == ParamKind::real)
        std::snprintf(out, size, "%.0f%%", (value - p.min) / (p.max - p.min) * 100.0);
    else
        std::snprintf(out, size, "%.0f", static_cast<double>(value));
}

void DrumSynth::setSampleRate(unsigned int rate)
{
    if (rate == 0)
        return;
    for (RackDrum& rack : impl->racks)
        rack.setSampleRate(rate);
    for (BlastDrum& blast : impl->blasts)
        blast.setSampleRate(rate);
}

void DrumSynth::setTempo(float bpm)
{
    impl->tempo.store(bpm, std::memory_order_relaxed);
}

void DrumSynth::setParam(int voice, int param, float value)
{
    if (voice >= 0 && voice < voiceCount && param >= 0 && param < paramCount)
        impl->voices[static_cast<std::size_t>(voice)].params[static_cast<std::size_t>(param)].store(value, std::memory_order_relaxed);
}

void DrumSynth::hit(int voice, const Hit& hit, unsigned int frame)
{
    if (voice < 0 || voice >= voiceCount)
        return;
    Voice& v = impl->voices[static_cast<std::size_t>(voice)];
    if (v.queuedCount < v.queued.size())
        v.queued[v.queuedCount++] = Voice::Queued{hit, frame};
}

void DrumSynth::setMixer(ChannelMixer* mixer)
{
    impl->mixer = mixer;
}

void DrumSynth::render(float* output, unsigned int frameCount, unsigned int channels)
{
    if (frameCount == 0)
        return;
    if (impl->left.size() < frameCount) {
        impl->blastOut.resize(frameCount);
        impl->left.resize(frameCount);
        impl->right.resize(frameCount);
    }
    const float tempo = impl->tempo.load(std::memory_order_relaxed);

    for (std::size_t index = 0; index < impl->voices.size(); ++index) {
        Voice& voice = impl->voices[index];
        RackDrum& rack = impl->racks[index];
        BlastDrum& blast = impl->blasts[index];
        const int track = Sequencer::trackOf(Sequencer::Kind::drumSynth, static_cast<int>(index));
        // the hits go to the model chosen now; a sound of the other one rings on under them
        const bool blastModel = voice.option(model) == modelBlast;
        const bool hits = voice.queuedCount > 0;
        const bool rackBusy = rack.sounding() || (hits && !blastModel);
        const bool blastBusy = blast.sounding() || (hits && blastModel);
        if (!rackBusy && !blastBusy && impl->mixer && impl->mixer->restsWhenSilent(track)) {
            voice.queuedCount = 0;
            continue;  // silent, and nothing downstream would change: no need to make a block of zeros
        }
        float* left = impl->left.data();
        float* right = impl->right.data();
        std::fill(left, left + frameCount, 0.0f);
        std::fill(right, right + frameCount, 0.0f);
        if (rackBusy) {
            const RackDrum::Settings settings = voice.rackSettings();
            rack.setTempo(tempo);
            rack.update(settings);
            unsigned int position = 0;
            for (std::size_t h = 0; h < voice.queuedCount && !blastModel; ++h) {
                const unsigned int frame = std::min(voice.queued[h].frame, frameCount);
                if (frame > position) {
                    rack.process(left + position, right + position, frame - position);
                    position = frame;
                }
                const Hit& from = voice.queued[h].hit;
                rack.hit(settings, RackDrum::Hit{from.level, from.pitch, from.cutoff, from.reso, from.decay, from.gate});
            }
            rack.process(left + position, right + position, frameCount - position);
        }
        if (blastBusy) {
            const BlastDrum::Settings settings = voice.blastSettings();
            blast.update(settings);
            float* out = impl->blastOut.data();
            unsigned int position = 0;
            for (std::size_t h = 0; h < voice.queuedCount && blastModel; ++h) {
                const unsigned int frame = std::min(voice.queued[h].frame, frameCount);
                if (frame > position) {
                    blast.process(out + position, frame - position);
                    position = frame;
                }
                const Hit& from = voice.queued[h].hit;
                blast.hit(settings, BlastDrum::Hit{from.level, from.pitch, from.cutoff, from.decay, from.gate});
            }
            blast.process(out + position, frameCount - position);
            for (unsigned int frame = 0; frame < frameCount; ++frame) {
                left[frame] += out[frame];
                right[frame] += out[frame];
            }
        }
        voice.queuedCount = 0;

        if (impl->mixer) {
            impl->mixer->addTrack(track, left, right, frameCount, output, channels);
            continue;
        }
        for (unsigned int frame = 0; frame < frameCount; ++frame) {
            float* out = output + static_cast<std::size_t>(frame) * channels;
            out[0] += left[frame];
            if (channels > 1)
                out[1] += right[frame];
        }
    }
}
