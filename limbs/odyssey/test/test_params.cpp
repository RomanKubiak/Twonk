// The host labels and scales controls from ParamInfo.hpp, while the firmware
// scales the same ids in Engine::applyParam. If the two disagree the UI shows a
// number the board is not using, and nothing would complain. So every entry is
// checked by driving the real engine and reading the patch back.
#include "Engine.hpp"
#include "ParamInfo.hpp"

#include <cmath>
#include <cstdio>
#include <functional>
#include <map>

using namespace odyssey;

std::uint32_t fakeUs = 0;
static int fails = 0;
static void ck(const char* what, bool ok) {
    if (!ok) { std::printf("%-56s FAIL\n", what); fails++; }
}

int main() {
    Engine e;
    e.init();
    float l[audioBlock], r[audioBlock];
    auto settle = [&] { e.renderBlock(l, r); };          // drains the command queue

    // How to read each parameter back out of the engine.
    const std::map<Param, std::function<float()>> read = {
        {Param::vco1Tune, [&] { return e.voicePatch(0).vco1.tune; }},
        {Param::vco1Oct,  [&] { return static_cast<float>(e.voicePatch(0).vco1.octave); }},
        {Param::vco1Wave, [&] { return static_cast<float>(e.voicePatch(0).vco1.wave); }},
        {Param::vco1Mix,  [&] { return e.voicePatch(0).vco1.mix; }},
        {Param::vco1Pw,   [&] { return e.voicePatch(0).vco1.pw; }},
        {Param::vco2Tune, [&] { return e.voicePatch(0).vco2.tune; }},
        {Param::vco2Oct,  [&] { return static_cast<float>(e.voicePatch(0).vco2.octave); }},
        {Param::vco2Wave, [&] { return static_cast<float>(e.voicePatch(0).vco2.wave); }},
        {Param::vco2Mix,  [&] { return e.voicePatch(0).vco2.mix; }},
        {Param::vco2Pw,   [&] { return e.voicePatch(0).vco2.pw; }},
        {Param::vco2Sync, [&] { return e.voicePatch(0).vco2.sync ? 1.0f : 0.0f; }},
        {Param::vco2Lfo,  [&] { return e.voicePatch(0).vco2.lfoMode ? 1.0f : 0.0f; }},
        {Param::subOct,   [&] { return e.voicePatch(0).sub.octave == -2 ? 1.0f : 0.0f; }},
        {Param::subLevel, [&] { return e.voicePatch(0).sub.level; }},
        {Param::mixVco1,  [&] { return e.voicePatch(0).mixVco1; }},
        {Param::mixVco2,  [&] { return e.voicePatch(0).mixVco2; }},
        {Param::noise,    [&] { return e.voicePatch(0).noiseLevel; }},
        {Param::noisePink, [&] { return e.voicePatch(0).noisePink ? 1.0f : 0.0f; }},
        {Param::ring,     [&] { return e.voicePatch(0).ringLevel; }},
        {Param::cutoff,   [&] { return e.voicePatch(0).filter.cutoff; }},
        {Param::reso,     [&] { return e.voicePatch(0).filter.reso; }},
        {Param::kbdTrack, [&] { return e.voicePatch(0).filter.kbdTrack; }},
        {Param::hpf,      [&] { return e.voicePatch(0).filter.hpf; }},
        {Param::vcaAdsr,  [&] { return e.voicePatch(0).vcaAdsr ? 1.0f : 0.0f; }},
        {Param::duoMode,  [&] { return e.voicePatch(0).duo ? 1.0f : 0.0f; }},
        {Param::vcfType,  [&] { return static_cast<float>(e.voicePatch(0).filter.type); }},
        {Param::adsrA,    [&] { return e.voicePatch(0).adsr.attack; }},
        {Param::adsrD,    [&] { return e.voicePatch(0).adsr.decay; }},
        {Param::adsrS,    [&] { return e.voicePatch(0).adsr.sustain; }},
        {Param::adsrR,    [&] { return e.voicePatch(0).adsr.release; }},
        {Param::arA,      [&] { return e.voicePatch(0).ar.attack; }},
        {Param::arR,      [&] { return e.voicePatch(0).ar.release; }},
        {Param::lfoRate,  [&] { return e.voicePatch(0).lfo.rateHz; }},
        {Param::lfoSync,  [&] { return static_cast<float>(e.voicePatch(0).lfo.sync); }},
        {Param::lfoDiv,   [&] { return static_cast<float>(e.voicePatch(0).lfo.div); }},
        {Param::lfoWave,  [&] { return static_cast<float>(e.voicePatch(0).lfo.wave); }},
        {Param::shSrc,    [&] { return static_cast<float>(e.voicePatch(0).sh.source); }},
        {Param::shClk,    [&] { return static_cast<float>(e.voicePatch(0).sh.clock); }},
        {Param::shDiv,    [&] { return static_cast<float>(e.voicePatch(0).sh.div); }},
        {Param::shLag,    [&] { return e.voicePatch(0).sh.lag; }},
        {Param::retrigMode, [&] { return static_cast<float>(e.voicePatch(0).retrig.mode); }},
        {Param::retrigDiv,  [&] { return static_cast<float>(e.voicePatch(0).retrig.div); }},
        {Param::shVco1,     [&] { return e.voicePatch(0).sh.vco1Level; }},
        {Param::shVco1Sqr,  [&] { return e.voicePatch(0).sh.vco1Square ? 1.0f : 0.0f; }},
        {Param::shNoise,    [&] { return e.voicePatch(0).sh.noiseLevel; }},
        {Param::shMod,      [&] { return e.voicePatch(0).sh.modLevel; }},
        {Param::lfoDivision,    [&] { return static_cast<float>(e.voicePatch(0).lfo.div); }},
        {Param::shDivision,     [&] { return static_cast<float>(e.voicePatch(0).sh.div); }},
        {Param::retrigDivision, [&] { return static_cast<float>(e.voicePatch(0).retrig.div); }},
        {Param::driveModel, [&] { return static_cast<float>(e.voicePatch(0).drive.model); }},
        {Param::driveAmt,   [&] { return e.voicePatch(0).drive.drive; }},
        {Param::driveTone,  [&] { return e.voicePatch(0).drive.tone; }},
        {Param::driveLevel, [&] { return e.voicePatch(0).drive.level; }},
        {Param::outRoute,   [&] { return static_cast<float>(e.voicePatch(0).out.route); }},
        {Param::outLevel,   [&] { return e.voicePatch(0).out.level; }},
        {Param::outPan,     [&] { return e.voicePatch(0).out.pan; }},
        {Param::sendChorus, [&] { return e.voicePatch(0).out.chorusSend; }},
        {Param::sendDelay,  [&] { return e.voicePatch(0).out.delaySend; }},
        {Param::chorusRate,  [&] { return e.chorusUnit().rate(); }},
        {Param::chorusDepth, [&] { return e.chorusUnit().depthAmount(); }},
        {Param::chorusMix,   [&] { return e.chorusUnit().wet(); }},
        {Param::delayTime,   [&] { return e.delayUnit().delayTimeSeconds(); }},
        {Param::delayFb,     [&] { return e.delayUnit().feedbackAmount(); }},
        {Param::delayMix,    [&] { return e.delayReturnLevel(); }},
        {Param::delayStereo, [&] { return e.delayUnit().isStereo() ? 1.0f : 0.0f; }},
        {Param::delayPingpong, [&] { return e.delayUnit().isPingpong() ? 1.0f : 0.0f; }},
        {Param::master,      [&] { return e.masterLevel(); }},
    };

    ck("every table entry has a way to read it back", read.size() == paramInfoCount);

    // --- the table's defaults must be what a fresh board actually holds -----
    // The host starts from these, so if they drift from Patch's own defaults its
    // idea of the patch is wrong before anything is even touched.
    for (std::size_t i = 0; i < paramInfoCount; i++) {
        const ParamInfo& info = paramInfoTable[i];
        const auto it = read.find(info.id);
        if (it == read.end()) continue;
        const float got = it->second();
        const float span = info.kind == ParamKind::continuous ? info.max - info.min : 1.0f;
        const float tol = std::fabs(span) / 65535.0f * 4.0f + 1e-6f;   // a few quanta
        // an old DIV's default is read through the map onto the 17-step table
        const int d = static_cast<int>(info.def + 0.5f);
        const float def = info.id == Param::lfoDiv ? static_cast<float>(legacyLfoDivision(d))
                        : (info.id == Param::shDiv || info.id == Param::retrigDiv) ? static_cast<float>(legacyDivision(d))
                                                                                  : info.def;
        if (std::fabs(got - def) > tol) {
            std::printf("%-20s default: engine %.5f, table says %.5f   FAIL\n",
                        info.label, got, info.def);
            fails++;
        }
    }

    // and the default must survive the trip to the board and back
    for (std::size_t i = 0; i < paramInfoCount; i++) {
        const ParamInfo& info = paramInfoTable[i];
        const float back = paramToValue(info, paramFromValue(info, info.def));
        const float span = info.kind == ParamKind::continuous ? info.max - info.min : 1.0f;
        const float tol = std::fabs(span) / 65535.0f * 4.0f + 1e-6f;
        if (std::fabs(back - info.def) > tol) {
            std::printf("%-20s default round trip: %.5f -> %.5f   FAIL\n",
                        info.label, info.def, back);
            fails++;
        }
    }

    int checked = 0, choices = 0;
    for (std::size_t i = 0; i < paramInfoCount; i++) {
        const ParamInfo& info = paramInfoTable[i];
        const auto it = read.find(info.id);
        if (it == read.end()) {
            std::printf("%-56s FAIL  (no reader)\n", info.label);
            fails++;
            continue;
        }
        const bool global = static_cast<std::uint16_t>(info.id) >= static_cast<std::uint16_t>(Param::chorusRate);
        const std::uint8_t voice = global ? globalVoice : 0;
        const auto id = static_cast<std::uint16_t>(info.id);

        if (info.kind == ParamKind::continuous) {
            // The firmware's minimum delay is a block, so it clamps; skip its low rail.
            const bool clampsLow = info.id == Param::delayTime;

            e.setParam(voice, id, 0);
            settle();
            const float low = it->second();
            if (!clampsLow && std::fabs(low - info.min) > std::fabs(info.min) * 1e-3f + 1e-4f) {
                std::printf("%-20s low  rail: engine %.5f, table says %.5f   FAIL\n",
                            info.label, low, info.min);
                fails++;
            }

            e.setParam(voice, id, 65535);
            settle();
            const float high = it->second();
            if (std::fabs(high - info.max) > std::fabs(info.max) * 1e-3f + 1e-4f) {
                std::printf("%-20s high rail: engine %.5f, table says %.5f   FAIL\n",
                            info.label, high, info.max);
                fails++;
            }

            // and the midpoint, which catches a range that is right at the rails
            // but scaled differently in between (logarithmic, say)
            e.setParam(voice, id, 32767);
            settle();
            const float mid = it->second();
            const float wantMid = paramToValue(info, 32767);
            if (std::fabs(mid - wantMid) > std::fabs(wantMid) * 2e-3f + 1e-4f) {
                std::printf("%-20s midpoint: engine %.5f, table says %.5f   FAIL\n",
                            info.label, mid, wantMid);
                fails++;
            }
            checked++;
        } else {
            // every option must be reachable, and land on the one asked for
            const int count = static_cast<int>(info.max) + 1;
            for (int band = 0; band < count; band++) {
                const std::uint16_t raw = paramFromValue(info, static_cast<float>(band));
                e.setParam(voice, id, raw);
                settle();
                const float got = it->second();
                // the old six-way DIVs land on the 17-step table, where their timing put them
                const int want = info.id == Param::lfoDiv ? legacyLfoDivision(band)
                               : (info.id == Param::shDiv || info.id == Param::retrigDiv) ? legacyDivision(band)
                                                                                         : band;
                if (static_cast<int>(got + 0.5f) != want) {
                    std::printf("%-20s option %d came back as %.0f   FAIL\n",
                                info.label, band, got);
                    fails++;
                }
                if (info.options == nullptr || info.options[band] == nullptr) {
                    std::printf("%-20s option %d has no name   FAIL\n", info.label, band);
                    fails++;
                }
            }
            choices++;
        }
    }

    // The octave switches are continuous on the wire but whole numbers on the board, and
    // the wire drops two bits: +1 used to arrive as 0.9999 and be cut to 0, so only the
    // rails (which the loop above checks) worked. Every position, through the real message.
    for (const Param oct : {Param::vco1Oct, Param::vco2Oct}) {
        const ParamInfo& info = *paramInfo(oct);
        for (int want = -2; want <= 2; want++) {
            std::uint8_t msg[sysexSetLength];
            sysexSet(msg, 0, static_cast<std::uint16_t>(oct), paramFromValue(info, static_cast<float>(want)));
            LinkSet set;
            sysexParse(msg, sizeof msg, set);
            e.setParam(set.voice, set.param, set.value);
            settle();
            const float got = read.at(oct)();
            if (static_cast<int>(got) != want) {
                std::printf("%-20s octave %+d came back as %.0f   FAIL\n", info.label, want, got);
                fails++;
            }
        }
    }

    std::printf("checked %d continuous ranges (3 points each) and %d option lists\n",
                checked, choices);
    std::printf("%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
