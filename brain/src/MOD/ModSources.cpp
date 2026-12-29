#include "ModSources.hpp"

#include "TRANSPORT/Clock.hpp"
#include "CORE/Parameters.hpp"
#include "DRUMS/Sequencer.hpp"
#include "TRANSPORT/Transport.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

/// @file ModSources.cpp
/// @brief Signal computation and the parameter half of the modulation-source catalog.

namespace {

constexpr float pulseDecay = 0.88f;   ///< Per-frame decay of the beat/bar pulses.
constexpr float floorDb = -54.0f;     ///< Level that maps to 0; 0 dBFS maps to 1.

/// @brief Linear level to [0, 1] on a dB scale, so quiet and loud passages both move the visual.
float levelToUnit(float linear)
{
    const float db = 20.0f * std::log10(std::max(linear, 1e-6f));
    return std::clamp((db - floorDb) / -floorDb, 0.0f, 1.0f);
}

/// @brief Envelope follower: fast attack, slower release, so audio drives look musical not jittery.
float follow(float current, float target)
{
    const float rate = target > current ? 0.6f : 0.15f;
    return current + (target - current) * rate;
}

std::string upper(std::string s)
{
    for (char& c : s)
        c = c == '.' || c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

int ModSources::addSignal(std::string key, std::string label, std::string group)
{
    if (std::find(groupList.begin(), groupList.end(), group) == groupList.end())
        groupList.push_back(group);
    list.push_back(ModSource{std::move(key), std::move(label), std::move(group), nullptr, true});
    signal.push_back(0.0f);
    return static_cast<int>(list.size()) - 1;
}

void ModSources::build(Parameters& params, int tracks)
{
    list.clear();
    signal.clear();
    groupList.clear();

    beatRamp = addSignal("clock.beat", "BEAT RAMP", "CLOCK");
    beatSine = addSignal("clock.beatsine", "BEAT SINE", "CLOCK");
    barRamp = addSignal("clock.bar", "BAR RAMP", "CLOCK");
    beatPulse = addSignal("clock.pulse", "BEAT PULSE", "CLOCK");
    barPulse = addSignal("clock.barpulse", "BAR PULSE", "CLOCK");
    playing = addSignal("clock.playing", "PLAYING", "CLOCK");

    level = addSignal("audio.level", "LEVEL", "AUDIO");
    peak = addSignal("audio.peak", "PEAK", "AUDIO");
    low = addSignal("audio.low", "BASS", "AUDIO");
    mid = addSignal("audio.mid", "MID", "AUDIO");
    high = addSignal("audio.high", "TREBLE", "AUDIO");

    anyHit = addSignal("seq.hit", "ANY HIT", "SEQUENCER");
    barStep = addSignal("seq.step", "BAR STEP", "SEQUENCER");
    trackCount = tracks;
    trackHit0 = static_cast<int>(list.size());
    for (int t = 0; t < tracks; ++t)
        addSignal("seq.trk." + std::to_string(t) + ".hit", "TRK " + std::to_string(t + 1) + " HIT", "SEQUENCER");
    trackPos0 = static_cast<int>(list.size());
    for (int t = 0; t < tracks; ++t)
        addSignal("seq.trk." + std::to_string(t) + ".pos", "TRK " + std::to_string(t + 1) + " POS", "SEQUENCER");
    // the 303s' patterns, as their MIDI out would play them
    tb303First = static_cast<int>(list.size());
    for (int v = 0; v < tb303Voices; ++v) {
        const std::string k = "303." + std::to_string(v + 1) + ".", name = "303-" + std::to_string(v + 1) + " ";
        addSignal(k + "note", name + "NOTE", "303");
        addSignal(k + "gate", name + "GATE", "303");
        addSignal(k + "accent", name + "ACCENT", "303");
        addSignal(k + "slide", name + "SLIDE", "303");
    }

    // the visualizer's touch screen (the C2's), as it plays the XY pad too
    touchX = addSignal("touch.x", "TOUCH X", "TOUCH");
    touchY = addSignal("touch.y", "TOUCH Y", "TOUCH");
    touchDown = addSignal("touch.down", "TOUCH DOWN", "TOUCH");
    signal[static_cast<std::size_t>(touchX)] = signal[static_cast<std::size_t>(touchY)] = 0.5f;

    // Parameters, in the folders the registry lists them in
    addParams(params, 0);
}

void ModSources::addParams(Parameters& params, int from)
{
    for (int i = std::max(0, from); i < params.count(); ++i) {
        Parameter& param = params.at(i);
        const std::string& id = param.id();
        if (id.rfind("video.", 0) == 0)
            continue;
        // the folder, two levels deep at most ("CTRLR/EVOLVER 1/OSCILLATORS" -> "CTRLR / EVOLVER 1")
        const std::string path = params.groupOf(param);
        std::string group;
        std::size_t at = 0;
        for (int level = 0; level < 2 && at < path.size(); ++level) {
            const std::size_t slash = std::min(path.find('/', at), path.size());
            group += (group.empty() ? "" : " / ") + path.substr(at, slash - at);
            at = slash + 1;
        }
        std::string label;
        if (!param.group().empty()) {
            label = upper(param.label());
        } else {   // the id after its family: "track.3.sample.cutoff" -> "SAMPLE CUTOFF"
            std::string rest = id.substr(id.find('.') == std::string::npos ? 0 : id.find('.') + 1);
            const std::size_t dot2 = rest.find('.');
            if (dot2 != std::string::npos && dot2 > 0 &&
                std::all_of(rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(dot2), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); }))
                rest = rest.substr(dot2 + 1);
            label = upper(rest);
        }
        if (std::find(groupList.begin(), groupList.end(), group) == groupList.end())
            groupList.push_back(group);
        list.push_back(ModSource{id, label, group, &param, true});
        signal.push_back(0.0f);
    }
}

void ModSources::setControllers(const std::vector<ModSource>& controls)
{
    for (const int i : controllerAt) list[static_cast<std::size_t>(i)].there = false;
    controllerAt.clear();
    for (const ModSource& c : controls) {
        const auto it = std::find_if(list.begin(), list.end(), [&](const ModSource& s) { return !s.param && s.key == c.key; });
        const int i = it != list.end() ? static_cast<int>(it - list.begin()) : addSignal(c.key, c.label, c.group);
        list[static_cast<std::size_t>(i)].there = true;
        controllerAt.push_back(i);
    }
}

void ModSources::setController(std::size_t i, float value)
{
    if (i < controllerAt.size()) signal[static_cast<std::size_t>(controllerAt[i])] = std::clamp(value, 0.0f, 1.0f);
}

void ModSources::setTouch(float x, float y, bool down)
{
    if (touchX < 0)
        return;
    if (down) {   // a lifted finger leaves X and Y where it was
        signal[static_cast<std::size_t>(touchX)] = std::clamp(x, 0.0f, 1.0f);
        signal[static_cast<std::size_t>(touchY)] = std::clamp(y, 0.0f, 1.0f);
    }
    signal[static_cast<std::size_t>(touchDown)] = down ? 1.0f : 0.0f;
}

void ModSources::setTb303(int voice, int note, bool gate, bool accent, bool slide)
{
    if (tb303First < 0 || voice < 0 || voice >= tb303Voices)
        return;
    const std::size_t at = static_cast<std::size_t>(tb303First + voice * 4);
    if (note >= 0)   // the note holds through a rest, as a CV out would
        signal[at] = std::clamp((static_cast<float>(note) - 24.0f) / 60.0f, 0.0f, 1.0f);
    signal[at + 1] = gate ? 1.0f : 0.0f;
    signal[at + 2] = accent ? 1.0f : 0.0f;
    signal[at + 3] = slide ? 1.0f : 0.0f;
}

void ModSources::update(const Transport& transport, const Sequencer& sequencer, float hit,
                        const std::vector<float>& trackEnv, const Engine::AudioLevels& audio)
{
    if (list.empty())
        return;
    constexpr float twoPi = 6.28318530718f;
    const std::int64_t tick = transport.tick();
    const bool running = transport.isPlaying();
    const std::int64_t ticksPerBar = static_cast<std::int64_t>(Clock::ppqn) * Sequencer::beatsPerBar;
    const float beatPhase = static_cast<float>(tick % Clock::ppqn) / Clock::ppqn;
    const float barPhase = static_cast<float>(tick % ticksPerBar) / static_cast<float>(ticksPerBar);

    signal[beatRamp] = beatPhase;
    signal[beatSine] = 0.5f + 0.5f * std::sin(twoPi * beatPhase);
    signal[barRamp] = barPhase;
    signal[playing] = running ? 1.0f : 0.0f;

    const std::int64_t beat = running ? tick / Clock::ppqn : -1;
    const std::int64_t bar = running ? tick / ticksPerBar : -1;
    signal[beatPulse] = beat >= 0 && beat != lastBeat ? 1.0f : signal[beatPulse] * pulseDecay;
    signal[barPulse] = bar >= 0 && bar != lastBar ? 1.0f : signal[barPulse] * pulseDecay;
    lastBeat = beat;
    lastBar = bar;

    signal[level] = follow(signal[level], levelToUnit(audio.rms));
    signal[peak] = follow(signal[peak], levelToUnit(audio.peak));
    signal[low] = follow(signal[low], levelToUnit(audio.low));
    signal[mid] = follow(signal[mid], levelToUnit(audio.mid));
    signal[high] = follow(signal[high], levelToUnit(audio.high));

    signal[anyHit] = std::clamp(hit, 0.0f, 1.0f);
    const std::int64_t stepsPerBar = Sequencer::stepsPerBeat * Sequencer::beatsPerBar;
    const std::int64_t globalStep = sequencer.globalStep();
    signal[barStep] = globalStep < 0 ? 0.0f
                                     : static_cast<float>(globalStep % stepsPerBar) / static_cast<float>(stepsPerBar - 1);

    const std::vector<Track>& tracks = sequencer.tracks();
    for (int t = 0; t < trackCount; ++t) {
        const std::size_t ti = static_cast<std::size_t>(t);
        signal[trackHit0 + t] = ti < trackEnv.size() ? std::clamp(trackEnv[ti], 0.0f, 1.0f) : 0.0f;
        float pos = 0.0f;
        if (ti < tracks.size() && tracks[ti].position() >= 0 && tracks[ti].length() > 1)
            pos = static_cast<float>(tracks[ti].position()) / static_cast<float>(tracks[ti].length() - 1);
        signal[trackPos0 + t] = pos;
    }
}

float ModSources::value(int i) const
{
    if (i < 0 || i >= count())
        return 0.0f;
    const ModSource& source = list[static_cast<std::size_t>(i)];
    return source.param ? std::clamp(source.param->normalized(), 0.0f, 1.0f) : signal[static_cast<std::size_t>(i)];
}

bool ModSources::listed(int i) const
{
    if (i < 0 || i >= count())
        return false;
    const Parameter* p = list[static_cast<std::size_t>(i)].param;
    return p ? !p->retired() : list[static_cast<std::size_t>(i)].there;
}

int ModSources::find(const std::string& key) const
{
    int retired = -1;   // a parameter retired and made again differently is listed twice: the live one first
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].key == key) {
            if (listed(static_cast<int>(i)))
                return static_cast<int>(i);
            if (retired < 0)
                retired = static_cast<int>(i);
        }
    return retired;
}

