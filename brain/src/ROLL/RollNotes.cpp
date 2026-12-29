#include "RollNotes.hpp"

#include "AUDIO/Engine.hpp"
#include "LOOP/LoopFiles.hpp"
#include "MIDI/MidiHub.hpp"
#include "NoteSampler.hpp"
#include "CORE/Parameters.hpp"
#include "SAMPLER/SamplePacks.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

/// @file RollNotes.cpp
/// @brief The piano roll's notes, events and sounds sent out.

namespace {
constexpr std::uint64_t previewKey = ~std::uint64_t{0};
using Bytes = std::vector<unsigned char>;
}  // namespace

int RollNotes::destination(int voice) const
{
    const Parameter* dest = params.find("synth.v" + std::to_string(voice + 1) + ".midi.dest");
    return dest ? dest->intValue() : MidiHub::oddy;
}

namespace {
/// Where a voice's notes go: the hub's destination and the channel from 0.
std::pair<int, int> routeOf(const Parameters& params, int voice, int destination)
{
    const Parameter* channel = params.find("synth.v" + std::to_string(voice + 1) + ".midi.channel");
    return {destination, destination == MidiHub::oddy ? voice : std::clamp(channel ? channel->intValue() : 1, 1, 16) - 1};
}
}  // namespace

void RollNotes::on(int voice, int note, int velocity, std::uint64_t frame)
{
    const auto to = routeOf(params, voice, destination(voice));
    if (to.first == MidiHub::off) return;
    routes[{voice, note}] = to;
    hub.send(to.first, Bytes{static_cast<unsigned char>(0x90 | to.second), static_cast<unsigned char>(note), static_cast<unsigned char>(std::clamp(velocity, 1, 127))}, delay(frame));
}

void RollNotes::off(int voice, int note, std::uint64_t frame)
{
    const auto it = routes.find({voice, note});   // where its start went
    if (it == routes.end()) return;
    hub.send(it->second.first, Bytes{static_cast<unsigned char>(0x80 | it->second.second), static_cast<unsigned char>(note), 0}, delay(frame));
    routes.erase(it);
}

void RollNotes::midi(int voice, const std::string& what, float value, std::uint64_t frame)
{
    const auto to = routeOf(params, voice, destination(voice));
    if (to.first == MidiHub::off) return;
    const auto channel = static_cast<unsigned char>(to.second);
    if (what == "midi:bend") {
        const int v = std::clamp(static_cast<int>(std::lround(value * 16384.0f)), 0, 16383);
        hub.send(to.first, Bytes{static_cast<unsigned char>(0xE0 | channel), static_cast<unsigned char>(v & 0x7F), static_cast<unsigned char>(v >> 7)}, delay(frame));
        return;
    }
    const auto v = static_cast<unsigned char>(std::clamp(static_cast<int>(std::lround(value * 127.0f)), 0, 127));
    if (what == "midi:pressure") hub.send(to.first, Bytes{static_cast<unsigned char>(0xD0 | channel), v}, delay(frame));
    else if (what.rfind("midi:cc", 0) == 0)
        hub.send(to.first, Bytes{static_cast<unsigned char>(0xB0 | channel), static_cast<unsigned char>(std::clamp(std::atoi(what.c_str() + 7), 0, 127)), v}, delay(frame));
}

void RollNotes::begin(int voice, const SynthPattern::Note& note, std::uint64_t key, std::uint64_t frame)
{
    for (const SynthPattern::Event& e : note.events) {
        if (e.target.rfind("midi:", 0) != 0) {
            links.hold(key, e.target, e.value, frame);
            continue;
        }
        midi(voice, e.target, e.value, frame > 48 ? frame - 24 : frame);   // just before its note
        if (e.target == "midi:bend" || e.target == "midi:pressure") rests.push_back({key, std::to_string(voice) + e.target});
    }
    const SynthPattern::Sound& s = note.sound;
    if (!s.on()) return;
    if (s.mode == SynthPattern::Sound::toggle) {   // running: this one stops it
        const auto it = std::find_if(toggled.begin(), toggled.end(), [&](const Toggled& t) { return t.voice == voice && t.sound.same(s); });
        if (it != toggled.end()) {
            const bool ran = engine.noteSampler().playing(it->key);
            engine.noteSampler().stop(it->key, frame);
            toggled.erase(it);
            if (ran) return;
        }
    }
    if (startSound(s, note.pitch, note.velocity, key, frame) && s.mode == SynthPattern::Sound::toggle) toggled.push_back({voice, s, key});
}

void RollNotes::end(int voice, std::uint64_t key, std::uint64_t frame)
{
    links.letGo(key, frame);
    for (std::size_t i = 0; i < rests.size();) {
        if (rests[i].key != key) { ++i; continue; }
        const std::string what = rests[i].what.substr(1);
        rests.erase(rests.begin() + static_cast<std::ptrdiff_t>(i));
        midi(voice, what, what == "midi:bend" ? 0.5f : 0.0f, frame);
    }
    if (std::none_of(toggled.begin(), toggled.end(), [&](const Toggled& t) { return t.key == key; })) engine.noteSampler().stop(key, frame);
}

bool RollNotes::startSound(const SynthPattern::Sound& s, int pitch, int velocity, std::uint64_t key, std::uint64_t frame)
{
    const Looper::LoopPtr sound = audio(s);
    const unsigned rate = engine.sampleRate();
    if (!sound || sound->frames() < 4 || rate == 0) return false;
    NoteSampler::Start v;
    v.left = sound->left.data(), v.right = sound->right.data();
    v.frames = static_cast<std::uint32_t>(sound->frames());
    v.key = key, v.frame = frame;
    v.from = static_cast<std::uint32_t>(std::clamp(s.start, 0.0f, 0.999f) * static_cast<float>(sound->frames()));
    if (s.source == SynthPattern::Sound::loop && s.sync && sound->beats > 0.0)
        v.rate = static_cast<double>(sound->frames()) / (sound->beats * 60.0 / std::max(1.0, engine.looper().tempo()) * rate);
    v.rate *= std::pow(2.0, (s.tune + (s.keys ? pitch - 60 : 0)) / 12.0);
    v.gain = s.level * static_cast<float>(velocity) / 127.0f;
    v.attack = s.attack, v.decay = s.decay, v.sustain = s.sustain, v.release = s.release;
    v.rack = std::clamp(s.rack, 0, NoteSampler::racks - 1);
    v.around = s.around && s.mode != SynthPattern::Sound::oneShot;
    engine.noteSampler().start(v, sound);
    // one played to its end has nobody to let it go
    if (s.mode == SynthPattern::Sound::oneShot && frame > 0)
        engine.noteSampler().stop(key, frame + static_cast<std::uint64_t>(std::max(1.0, (v.frames - v.from) / v.rate - s.release * rate)));
    return true;
}

void RollNotes::preview(const SynthPattern::Sound& s, int pitch, int velocity, bool down)
{
    engine.noteSampler().stop(previewKey, 0);
    if (!down) return;
    SynthPattern::Sound once = s;
    if (once.mode == SynthPattern::Sound::toggle) once.mode = SynthPattern::Sound::gate;
    startSound(once, pitch, velocity, previewKey, 0);
}

Looper::LoopPtr RollNotes::audio(const SynthPattern::Sound& s)
{
    if (s.source == SynthPattern::Sound::loop) {   // by its place and name; moved in its rack, by its name alone
        const std::vector<Looper::LoopPtr> all = engine.looper().loops(s.rack);
        if (s.index >= 0 && s.index < static_cast<int>(all.size()) && all[static_cast<std::size_t>(s.index)]->name == s.name) return all[static_cast<std::size_t>(s.index)];
        for (const Looper::LoopPtr& l : all)
            if (l->name == s.name) return l;
        return nullptr;
    }
    if (s.source != SynthPattern::Sound::pack) return nullptr;
    const unsigned rate = engine.sampleRate() ? engine.sampleRate() : 48000;
    if (rate != samplesRate) samples.clear(), samplesRate = rate;
    const std::string which = s.bank + "/" + s.name;
    auto file = files.find(which);
    if (file == files.end()) {
        const int m = packs.findMachine(s.bank);
        if (m < 0) return nullptr;
        file = files.emplace(which, packs.sampleOf(m, packs.findSound(m, s.name))).first;
    }
    const auto it = samples.find(file->second);
    if (it != samples.end()) return it->second;
    auto sound = std::make_shared<Looper::Loop>();
    std::string error;
    if (file->second.empty() || !loopfiles::readWav(file->second, rate, sound->left, sound->right, error)) sound = nullptr;
    else sound->name = s.name, sound->computePeaks();
    samples[file->second] = sound;
    return sound;
}

void RollNotes::frame(const SynthPlayer& player)
{
    engine.noteSampler().poll();
    links.run(engine.framesRendered() + engine.sampleRate() / 100);   // a hair before it is made: the frame loop is no finer
    unsigned used = 0;
    for (int v = 0; v < SynthPlayer::voiceCount; ++v)
        for (const SynthPattern::Note& n : player.pattern(v).notes())
            if (n.sound.on()) {
                used |= 1u << std::clamp(n.sound.rack, 0, NoteSampler::racks - 1);
                audio(n.sound);   // read now, not when it is to sound
            }
    engine.noteSampler().used = used;
    for (std::size_t i = 0; i < toggled.size();) {   // its notes are gone, or their voice is muted: nothing would stop it
        const Toggled& t = toggled[i];
        const auto& notes = player.pattern(t.voice).notes();
        if (!player.muted(t.voice) && std::any_of(notes.begin(), notes.end(), [&](const SynthPattern::Note& n) { return n.sound.same(t.sound); })) { ++i; continue; }
        engine.noteSampler().stop(t.key, 0);
        toggled.erase(toggled.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

void RollNotes::stopped()
{
    engine.noteSampler().stopAll();
    links.clear();
    toggled.clear();
}
