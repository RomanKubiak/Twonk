// Writes ctrlr6/oddy/oddy.json: the odyssey board as a CTRLR device - its parameters, its
// front panel (the ODDY page as it was: two rows of modules, sliders with switches under
// them), its LIGHT and DARK looks and its factory presets.
//
// Built from the firmware's own tables (ParamInfo.hpp, Proto.hpp) and the presets
// (SynthPresets.cpp), so the ranges, the wire values and the sounds cannot drift from the
// board. Run it again whenever those change:
//
//   g++ -std=c++17 -Iinclude -I../limbs/odyssey/include -Ithird_party/json tools/oddy_ctrlr.cpp
//       src/CTRLR/SynthPatches.cpp src/CTRLR/SynthPresets.cpp -o /tmp/oddy_ctrlr && /tmp/oddy_ctrlr ctrlr6/oddy/oddy.json
//
// test_ctrlr checks every message the file builds against odyssey::sysexSet.

#include "ParamInfo.hpp"
#include "CTRLR/SynthPatches.hpp"
#include "CTRLR/SynthPresets.hpp"
#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using odyssey::Param;
using json = nlohmann::ordered_json;

namespace {

struct Name {
    Param param;
    const char* id;
    const char* group;   // its folder in the core, and its name's prefix
};

// every parameter the panel edits; the old DIVs (lfoDiv, shDiv, retrigDiv) are left out:
// the divisions on the 17-step table replace them
const Name names[] = {
    {Param::vco1Tune, "vco1_tune", "VCO 1"}, {Param::vco1Oct, "vco1_oct", "VCO 1"}, {Param::vco1Wave, "vco1_wave", "VCO 1"},
    {Param::vco1Mix, "vco1_mix", "VCO 1"}, {Param::vco1Pw, "vco1_pw", "VCO 1"},
    {Param::vco2Tune, "vco2_tune", "VCO 2"}, {Param::vco2Oct, "vco2_oct", "VCO 2"}, {Param::vco2Wave, "vco2_wave", "VCO 2"},
    {Param::vco2Mix, "vco2_mix", "VCO 2"}, {Param::vco2Pw, "vco2_pw", "VCO 2"}, {Param::vco2Sync, "vco2_sync", "VCO 2"},
    {Param::vco2Lfo, "vco2_lfo", "VCO 2"},
    {Param::subOct, "sub_oct", "MIXER"}, {Param::subLevel, "sub_level", "MIXER"}, {Param::mixVco1, "mix_vco1", "MIXER"},
    {Param::mixVco2, "mix_vco2", "MIXER"}, {Param::noise, "noise", "NOISE"}, {Param::noisePink, "noise_colour", "NOISE"},
    {Param::ring, "ring", "MIXER"},
    {Param::cutoff, "cutoff", "VCF"}, {Param::reso, "reso", "VCF"}, {Param::kbdTrack, "kbd_track", "VCF"}, {Param::hpf, "hpf", "HPF"},
    {Param::vcaAdsr, "vca_mode", "VCA"}, {Param::duoMode, "voice_mode", "VCA"}, {Param::vcfType, "vcf_type", "VCF"},
    {Param::adsrA, "adsr_attack", "ADSR"}, {Param::adsrD, "adsr_decay", "ADSR"}, {Param::adsrS, "adsr_sustain", "ADSR"},
    {Param::adsrR, "adsr_release", "ADSR"}, {Param::arA, "ar_attack", "AR"}, {Param::arR, "ar_release", "AR"},
    {Param::lfoRate, "lfo_rate", "LFO"}, {Param::lfoSync, "lfo_sync", "LFO"}, {Param::lfoWave, "lfo_wave", "LFO"},
    {Param::shSrc, "sh_source", "S&H"}, {Param::shClk, "sh_clock", "S&H"}, {Param::shLag, "sh_lag", "S&H"},
    {Param::retrigMode, "retrig_mode", "RETRIG"},
    {Param::shVco1, "sh_vco1", "S&H"}, {Param::shVco1Sqr, "sh_vco1_wave", "S&H"}, {Param::shNoise, "sh_noise", "S&H"},
    {Param::shMod, "sh_mod", "S&H"}, {Param::lfoDivision, "lfo_division", "LFO"}, {Param::shDivision, "sh_division", "S&H"},
    {Param::retrigDivision, "retrig_division", "RETRIG"},
    {Param::driveModel, "drive_model", "DRIVE"}, {Param::driveAmt, "drive", "DRIVE"}, {Param::driveTone, "drive_tone", "DRIVE"},
    {Param::driveLevel, "drive_level", "DRIVE"},
    {Param::outRoute, "out_route", "OUTPUT"}, {Param::outLevel, "out_level", "OUTPUT"}, {Param::outPan, "out_pan", "OUTPUT"},
    {Param::sendChorus, "send_chorus", "OUTPUT"}, {Param::sendDelay, "send_delay", "OUTPUT"},
    {Param::chorusRate, "chorus_rate", "CHORUS"}, {Param::chorusDepth, "chorus_depth", "CHORUS"}, {Param::chorusMix, "chorus_mix", "CHORUS"},
    {Param::delayTime, "delay_time", "DELAY"}, {Param::delayFb, "delay_feedback", "DELAY"}, {Param::delayMix, "delay_mix", "DELAY"},
    {Param::delayStereo, "delay_stereo", "DELAY"}, {Param::delayPingpong, "delay_pingpong", "DELAY"}, {Param::master, "master", "OUTPUT"},
};

std::string idOf(Param p)
{
    if (odyssey::isModParam(p)) {
        const int offset = static_cast<int>(p) - static_cast<int>(Param::modBase);
        static const char* fields[] = {"src", "dst", "depth"};
        return "mod" + std::to_string(offset / 3 + 1) + "_" + fields[offset % 3];
    }
    for (const Name& n : names)
        if (n.param == p) return n.id;
    std::fprintf(stderr, "no id for parameter %d\n", static_cast<int>(p));
    std::exit(1);
}

bool isGlobal(Param p) { return static_cast<int>(p) >= 0x100; }

/// The ctrlr value a wire value is: 14 bits of a continuous one, the option of the others.
int ctrlrValue(const odyssey::ParamInfo& info, std::uint16_t raw)
{
    if (info.kind == odyssey::ParamKind::continuous) return raw >> 2;
    if (info.kind == odyssey::ParamKind::toggle) return raw > 32767 ? 1 : 0;
    return odyssey::choiceOf(raw, static_cast<int>(info.max) + 1);
}

std::string number(float v)
{
    char t[32];
    std::snprintf(t, sizeof t, "%g", static_cast<double>(v));
    return t;
}

json paramJson(Param p, const odyssey::ParamInfo& info, const std::string& name, const std::string& group, std::uint16_t def)
{
    json q;
    q["id"] = idOf(p);
    q["name"] = name;
    q["type"] = "sysex";
    q["number"] = static_cast<int>(p);
    const bool global = isGlobal(p);
    const std::string g = global ? "true" : "false";
    if (info.kind == odyssey::ParamKind::continuous) {   // 14 bits, as the wire carries them
        q["min"] = 0;
        q["max"] = 16383;
        q["default"] = def >> 2;
        q["sysex"] = {"F0", "7D", "01", global ? "7F" : "ch", "pph", "ppl", "v7h", "v7l", "F7"};
        q["display"] = "return cont(value, " + number(info.min) + ", " + number(info.max) + ", " +
                       (info.curve == odyssey::ParamCurve::exponential ? "true" : "false") + ", '" + info.unit + "')";
    } else {
        const int count = static_cast<int>(info.max) + 1;
        q["min"] = 0;
        q["max"] = count - 1;
        q["default"] = ctrlrValue(info, def);
        std::vector<std::string> options;
        for (int i = 0; i < count; ++i) options.push_back(info.options && info.options[i] ? info.options[i] : std::to_string(i));
        q["options"] = options;
        q["script"] = info.kind == odyssey::ParamKind::toggle ? "return toggle(value, channel, number, " + g + ")"
                                                              : "return choice(value, channel, number, " + std::to_string(count) + ", " + g + ")";
    }
    q["group"] = group;
    return q;
}

// ---- the panel, as SynthView drew it -------------------------------------------------

struct Column {
    const char* caption;
    Param slider;          // Param::count: a switch alone
    bool bipolar;
    Param toggle;          // Param::count: no switch
    const char* swCaption;
    const char* cap;
    const char* id = "";   // for the hooks: a slider bound or dimmed by what its switch says
};

constexpr Param none = Param::count;
constexpr Param fmDepth(int slot) { return odyssey::modDepthParam(slot); }
constexpr Param fmSrc(int slot) { return odyssey::modSrcParam(slot); }

struct Module {
    const char* title;
    const char* shortTitle;
    std::vector<Column> columns;
};

const Module noiseM{"NOISE GENERATOR", "NOISE", {{"NOISE", Param::noise, false, Param::noisePink, "COLOUR", "grey"}}};
const Module vco1M{"VOLTAGE CONTROLLED OSCILLATOR 1", "VCO 1", {
    {"OCT", Param::vco1Oct, true, none, nullptr, "blue"}, {"TUNE", Param::vco1Tune, true, none, nullptr, "blue"},
    {"SAW/PLS", Param::vco1Mix, false, Param::vco1Wave, "WAVE", "blue"}, {"PW", Param::vco1Pw, false, none, nullptr, "blue"},
    {"FM", fmDepth(0), true, fmSrc(0), "SRC", "salmon"}, {"PWM", fmDepth(1), true, fmSrc(1), "SRC", "salmon"}}};
const Module vco2M{"VOLTAGE CONTROLLED OSCILLATOR 2", "VCO 2", {
    {"OCT", Param::vco2Oct, true, none, nullptr, "teal"}, {"TUNE", Param::vco2Tune, true, none, nullptr, "teal"},
    {"SAW/PLS", Param::vco2Mix, false, Param::vco2Wave, "WAVE", "teal"}, {"PW", Param::vco2Pw, false, none, nullptr, "teal"},
    {"FM", fmDepth(2), true, fmSrc(2), "SRC", "salmon"}, {"PWM", fmDepth(3), true, fmSrc(3), "SRC", "salmon"},
    {nullptr, none, false, Param::vco2Sync, "SYNC", "teal"}, {nullptr, none, false, Param::vco2Lfo, "LF", "teal"}}};
const Module lfoM{"LOW FREQUENCY OSCILLATOR", "LFO", {
    {"RATE", Param::lfoRate, false, Param::lfoWave, "WAVE", "salmon", "lfo_rate"},
    {nullptr, none, false, Param::lfoSync, "SYNC", "salmon"},
    {"RATE MOD", fmDepth(6), true, fmSrc(6), "SRC", "salmon"}}};
const Module shM{"SAMPLE / HOLD", "S/H", {
    {"VCO 1", Param::shVco1, false, Param::shVco1Sqr, "WAVE", "blue"}, {"NOISE", Param::shNoise, false, none, nullptr, "grey"},
    {"MOD", Param::shMod, false, Param::shSrc, "SOURCE", "salmon"}, {"OUTPUT LAG", Param::shLag, false, none, nullptr, "yellow"},
    {"RATE", Param::shDivision, false, Param::shClk, "CLOCK", "yellow", "sh_rate"}}};
const Module retrigM{"RETRIGGER", "RETRIG", {{"RATE", Param::retrigDivision, false, Param::retrigMode, "MODE", "yellow", "rt_rate"}}};
const Module mixM{"AUDIO MIXER", "MIXER", {
    {"VCO 1", Param::mixVco1, false, none, nullptr, "blue"}, {"VCO 2", Param::mixVco2, false, none, nullptr, "teal"},
    {"SUB", Param::subLevel, false, Param::subOct, "OCT", "blue"}, {"NOISE", Param::noise, false, none, nullptr, "grey"},
    {"RING", Param::ring, false, none, nullptr, "grey"}}};
const Module vcfM{"VOLTAGE CONTROLLED FILTER", "VCF", {
    {"CUTOFF", Param::cutoff, false, Param::vcfType, "TYPE", "grey"}, {"RESO", Param::reso, false, none, nullptr, "grey"},
    {"KBD", Param::kbdTrack, false, none, nullptr, "grey"}, {"FM", fmDepth(4), true, fmSrc(4), "SRC", "salmon"}}};
const Module hpfM{"HIGH PASS FILTER", "HPF", {{"HPF", Param::hpf, false, none, nullptr, "grey"}}};
const Module driveM{"DRIVE", "DRIVE", {
    {"DRIVE", Param::driveAmt, false, Param::driveModel, "MODEL", "red"}, {"TONE", Param::driveTone, false, none, nullptr, "grey"},
    {"LEVEL", Param::driveLevel, false, none, nullptr, "red"}}};
const Module vcaM{"VOLTAGE CONTROLLED AMPLIFIER", "VCA", {
    {"VCA MOD", fmDepth(5), true, fmSrc(5), "SRC", "salmon"}, {nullptr, none, false, Param::vcaAdsr, "VCA", "red"},
    {nullptr, none, false, Param::duoMode, "VOICE", "red"}}};
const Module arM{"AR ENVELOPE GENERATOR", "AR ENV", {
    {"ATTACK", Param::arA, false, none, nullptr, "red"}, {"RELEASE", Param::arR, false, none, nullptr, "red"}}};
const Module adsrM{"ADSR ENVELOPE GENERATOR", "ADSR", {
    {"ATTACK", Param::adsrA, false, none, nullptr, "red"}, {"DECAY", Param::adsrD, false, none, nullptr, "red"},
    {"SUSTAIN", Param::adsrS, false, none, nullptr, "red"}, {"RELEASE", Param::adsrR, false, none, nullptr, "red"}}};
const Module chorusM{"CHORUS", "CHORUS", {
    {"RATE", Param::chorusRate, false, none, nullptr, "salmon"}, {"DEPTH", Param::chorusDepth, false, none, nullptr, "salmon"},
    {"MIX", Param::chorusMix, false, none, nullptr, "salmon"}}};
const Module delayM{"BBD DELAY", "DELAY", {
    {"TIME", Param::delayTime, false, none, nullptr, "yellow"}, {"FB", Param::delayFb, false, none, nullptr, "yellow"},
    {"MIX", Param::delayMix, false, none, nullptr, "yellow"}, {nullptr, none, false, Param::delayStereo, "ST", "yellow"},
    {nullptr, none, false, Param::delayPingpong, "PP", "yellow"}}};
const Module outM{"OUTPUT", "OUT", {
    {"LEVEL", Param::outLevel, false, Param::outRoute, "ROUTE", "red"}, {"PAN", Param::outPan, true, none, nullptr, "red"},
    {"CHORUS", Param::sendChorus, false, none, nullptr, "salmon"}, {"DELAY", Param::sendDelay, false, none, nullptr, "yellow"},
    {"MASTER", Param::master, false, none, nullptr, "red"}}};

json panelElements(float designW, float designH)
{
    const std::vector<const Module*> rows[2] = {{&noiseM, &vco1M, &vco2M, &lfoM, &shM, &retrigM, &mixM},
                                                {&vcfM, &hpfM, &driveM, &vcaM, &arM, &adsrM, &chorusM, &delayM, &outM}};
    const float pad = 10, gap = 14, rowGap = 16, titleH = 22, swH = 76, capH = 13;
    const float rowH = (designH - 2 * pad - rowGap) * 0.5f;
    float colW = 64;
    for (const auto& row : rows) {
        int columns = 0;
        for (const Module* m : row) columns += static_cast<int>(m->columns.size());
        colW = std::min(colW, (designW - 2 * pad - static_cast<float>(row.size() - 1) * gap) / static_cast<float>(columns));
    }
    const auto r1 = [](float v) { return std::round(v * 10.0f) / 10.0f; };
    json out = json::array();
    for (int r = 0; r < 2; ++r) {
        float used = static_cast<float>(rows[r].size() - 1) * gap;
        for (const Module* m : rows[r]) used += colW * static_cast<float>(m->columns.size());
        float x = (designW - used) * 0.5f;
        const float y = pad + static_cast<float>(r) * (rowH + rowGap);
        for (std::size_t mi = 0; mi < rows[r].size(); ++mi) {
            const Module& m = *rows[r][mi];
            const float w = colW * static_cast<float>(m.columns.size());
            const bool fits = std::strlen(m.title) * 6.6f + 12.0f <= w - 8.0f;   // a rough width at size 11
            out.push_back({{"type", "title"}, {"rect", {r1(x + 4), r1(y), r1(w - 8), titleH}}, {"text", fits ? m.title : m.shortTitle}, {"size", 11}});
            const float top = y + titleH + 6, colH = rowH - titleH - 6;
            for (std::size_t c = 0; c < m.columns.size(); ++c) {
                const Column& col = m.columns[c];
                const float cx = x + static_cast<float>(c) * colW;
                float swY = top + colH - swH;
                if (col.slider != none) {
                    const float sliderH = colH - capH - swH - 2;
                    json s = {{"type", "slider"}, {"rect", {r1(cx), r1(top), r1(colW), r1(sliderH + capH + 2)}}, {"param", idOf(col.slider)},
                              {"cap", col.cap}};
                    if (col.bipolar) s["bipolar"] = true;
                    if (col.caption) s["label"] = col.caption;
                    if (*col.id) s["id"] = col.id;
                    out.push_back(s);
                    swY = top + sliderH + 2 + capH + 2;
                }
                if (col.toggle != none) {
                    json s = {{"type", "switch"}, {"rect", {r1(cx), r1(swY), r1(colW), swH}}, {"param", idOf(col.toggle)}};
                    if (col.swCaption) s["label"] = col.swCaption;
                    out.push_back(s);
                }
            }
            x += w;
            if (mi + 1 < rows[r].size())   // the line between modules
                out.push_back({{"type", "line"}, {"rect", {r1(x + gap * 0.5f), r1(y), 0, r1(rowH)}}});
            x += gap;
        }
    }
    out.push_back({{"type", "line"}, {"rect", {pad, r1(pad + rowH + rowGap * 0.5f), designW - 2 * pad, 0}}});
    return out;
}

const char* lib = R"(-- the board's SysEx: F0 7D 01 voice param(14) value(14) F7 - a global's voice is 7F
function msg(voice, number, v14)
  return {0xF0, 0x7D, 0x01, voice & 0x7F, (number >> 7) & 0x7F, number & 0x7F, (v14 >> 7) & 0x7F, v14 & 0x7F, 0xF7}
end
-- an option aims at the middle of its band of the 16-bit range, as paramFromValue does
function choice(value, channel, number, count, global)
  local raw = math.floor((value + 0.5) / count * 65535)
  return msg(global and 0x7F or channel, number, raw >> 2)
end
function toggle(value, channel, number, global)
  return msg(global and 0x7F or channel, number, value >= 1 and 16383 or 0)
end
-- a continuous value in its own units, as the ODDY page showed it
function cont(v, lo, hi, exp, unit)
  local t = v / 16383
  local x = exp and lo * (hi / lo) ^ t or lo + t * (hi - lo)
  local span = math.abs(hi - lo)
  local fmt = span >= 1000 and '%.0f' or (span >= 20 and '%.1f' or '%.2f')
  return string.format(fmt, x) .. unit
end
-- a time that follows the MIDI clock: the LFO's slider picks a note value, and the S&H and
-- retrigger rates are greyed out while their clock is not MIDI
function syncLfo(v) ui.bind('lfo_rate', v == 1 and 'lfo_division' or 'lfo_rate') end
function dimSh(v) ui.dim('sh_rate', v ~= 2) end
function dimRt(v) ui.dim('rt_rate', v ~= 1) end)";

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <out.json>\n", argv[0]);
        return 2;
    }
    SynthPatches patches;   // the defaults a freshly booted board holds
    json params = json::array();
    std::vector<std::pair<Param, const odyssey::ParamInfo*>> all;
    for (const Name& n : names) {
        const odyssey::ParamInfo* info = odyssey::paramInfo(n.param);
        if (!info) return std::fprintf(stderr, "no info for %s\n", n.id), 1;
        std::string label = info->label;
        const std::string g = n.group;
        const std::string name = label.rfind(g, 0) == 0 ? label : g + " " + label;
        params.push_back(paramJson(n.param, *info, name, (isGlobal(n.param) ? "FX/" : "VOICE/") + g, patches.raw(0, n.param)));
        all.push_back({n.param, info});
    }
    static const char* slotNames[] = {"VCO1 FM", "VCO1 PWM", "VCO2 FM", "VCO2 PWM", "VCF FM", "VCA MOD", "LFO RATE MOD", "SPARE"};
    for (int slot = 0; slot < odyssey::modSlots; ++slot)
        for (int f = 0; f < 3; ++f) {
            const Param p = static_cast<Param>(static_cast<int>(Param::modBase) + slot * 3 + f);
            const odyssey::ParamInfo* info = odyssey::paramInfo(p);
            static const char* fields[] = {"SRC", "DST", "DEPTH"};
            params.push_back(paramJson(p, *info, std::string(slotNames[slot]) + " " + fields[f], "VOICE/MOD SLOTS", patches.raw(0, p)));
            all.push_back({p, info});
        }

    // the presets: a voice's whole sound; the shared effects are left as they are
    json presets = json::array();
    for (std::size_t i = 0; i < synthPresetCount(); ++i) {
        SynthPatches one;
        applySynthPreset(one, 0, i);
        json values = json::object();
        for (const auto& [p, info] : all)
            if (!isGlobal(p)) values[idOf(p)] = ctrlrValue(*info, one.raw(0, p));
        presets.push_back({{"name", synthPresets()[i].name}, {"about", synthPresets()[i].blurb}, {"whole", false}, {"values", values}});
    }

    const float designW = 1900, designH = 880;
    json j;
    j["format"] = "ctrlr6";
    j["version"] = 1;
    j["device"] = {{"id", "oddy"}, {"name", "Oddy"}, {"manufacturer", "twonk"}, {"model", "odyssey board - one instance per voice"},
                   {"channel", 1}, {"channelPerInstance", true}, {"programs", 0}, {"port", "oddy"}};
    j["midi"] = {{"parameters", params}};
    j["ui"] = {{"targets", json::array({{{"name", "desktop"}, {"width", 1920}, {"height", 1080}, {"capabilities", {"mouse", "touch"}}}})},
               {"resources", {{"icon", "icon.svg"}}},
               {"pages", json::array({{{"name", "PANEL"}, {"layout", "absolute"}, {"design", {designW, designH}},
                                       {"elements", panelElements(designW, designH)}}})}};
    j["looks"] = json::array({
        {{"name", "LIGHT"}, {"background", "#e6e5e0"},
         {"theme", {{"print", "#171717"}, {"dim", "#5a5a5a"}, {"edge", "#181818"}, {"rule", "#181818"}}},
         {"ink", "#171717"}, {"panelBackground", "#e6e5e0"}, {"accent", "#d66e32"}},
        {{"name", "DARK"}, {"background", "#221f1f"}, {"texture", "speckle"},
         {"theme", {{"print", "#e8e3de"}, {"dim", "#a09890"}, {"edge", "#d66e32"}, {"rule", "#d66e32"}, {"titleFill", "#d66e32"}, {"titleInk", "#faf5ee"}}},
         {"ink", "#e8e3de"}, {"panelBackground", "#221f1f"}, {"accent", "#d66e32"}},
    });
    j["hooks"] = {{"lib", lib},
                  {"onLoad", "syncLfo(param.get('lfo_sync'))\ndimSh(param.get('sh_clock'))\ndimRt(param.get('retrig_mode'))"},
                  {"onParam", {{"lfo_sync", "syncLfo(value)"}, {"sh_clock", "dimSh(value)"}, {"retrig_mode", "dimRt(value)"}}}};
    j["presets"] = presets;
    std::ofstream f(argv[1], std::ios::binary);
    f << j.dump(2) << "\n";
    std::printf("%s: %zu parameters, %zu presets\n", argv[1], params.size(), presets.size());
    return f ? 0 : 1;
}

// SynthPatches links against the board's link; nothing here sends
void OdysseyLink::sendPatch(int, const std::uint16_t*, std::size_t) {}
void OdysseyLink::setParam(int, odyssey::Param, std::uint16_t) {}
bool OdysseyLink::isOpen() const { return false; }
