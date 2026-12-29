// The DRUMSYNTH models as cells (src/DRUMS/RACKATTACK, blast, geonkick, weirddrums) through the core's
// DrumSynth: ATTACK and BLAST sample for sample what the core made of them when it played them
// itself, every model silent before its hit's frame and sounding from it, a model's cell only up
// while its voice is in use, and a model switched away from ringing out in its cell.
#include "DRUMS/ACOUSTICDRUM/AcousticDrum.hpp"
#include "DRUMS/BLAST/BlastDrum.hpp"
#include "DRUMS/DrumModels.hpp"
#include "DRUMS/DrumPresets.hpp"
#include "DRUMS/DrumSynth.hpp"
#include "dsp/CowbellEngine.h"
#include "DRUMS/RACKATTACK/RackDrum.hpp"
#include "CELLS/SynthCell.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace {

int failures = 0;
void ck(const char* who, const char* what, bool ok)
{
    std::printf("%-10s %-56s %s\n", who, what, ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}

constexpr unsigned int frames = 256, rate = 48000, hitFrame = 100;

cell::Transport at(unsigned block)
{
    cell::Transport t{};
    t.beatsPerFrame = 120.0 / 60.0 / rate;
    t.beat = t.beatsPerFrame * frames * block;
    t.tempo = 120.0;
    t.frame = static_cast<std::uint64_t>(frames) * block;
    t.flags = cell::transportRunning;
    return t;
}

/// Polls every cell, blocks running as the engine runs them (a cell that is off learns it has gone
/// quiet from one), until voice @p v's cell of model @p m is up (or not, @p up false).
bool waitFor(DrumSynth& d, int v, int m, bool up)
{
    InstrumentCell* c = d.cells()[static_cast<std::size_t>(v * DrumSynth::modelCount + m)];
    std::vector<float> out(frames * 2);
    for (int i = 0; i < 8000; ++i) {
        for (InstrumentCell* each : d.cells()) each->poll(rate);
        d.begin(frames, at(0));
        d.end(out.data(), frames, 2, CellHost::nowNs() + 1000000000);
        const bool live = c->cell() && c->cell()->live();
        if (live == up) {
            for (InstrumentCell* each : d.cells()) each->poll(rate);   // the stand-in takes a live host on its next poll
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

/// Plays @p blocks blocks, the hit at @ref hitFrame of the second, into left and right.
void play(DrumSynth& d, int voice, int blocks, std::vector<float>& left, std::vector<float>& right, bool strike = true)
{
    std::vector<float> out(frames * 2);
    left.assign(static_cast<std::size_t>(blocks) * frames, 0.0f);
    right = left;
    for (int b = 0; b < blocks; ++b) {
        if (b == 1 && strike) {
            DrumSynth::Hit hit;
            hit.level = 1.0f;   // on a 14-bit step (cell/Drum.hpp), so the comparisons below can be exact
            hit.gate = rate / 8;
            d.hit(voice, hit, hitFrame);
        }
        std::fill(out.begin(), out.end(), 0.0f);
        d.begin(frames, at(static_cast<unsigned>(b)));
        d.end(out.data(), frames, 2, CellHost::nowNs() + 1000000000);
        for (unsigned int f = 0; f < frames; ++f) {
            left[b * frames + f] = out[f * 2];
            right[b * frames + f] = out[f * 2 + 1];
        }
    }
}

float peak(const std::vector<float>& x, std::size_t from, std::size_t to)
{
    float p = 0.0f;
    for (std::size_t i = from; i < to && i < x.size(); ++i) p = std::max(p, std::fabs(x[i]));
    return p;
}

bool finite(const std::vector<float>& x)
{
    return std::all_of(x.begin(), x.end(), [](float v) { return std::isfinite(v); });
}

int presetOf(int model)
{
    for (int i = 0; i < DrumPresets::count(); ++i)
        if (static_cast<int>(DrumPresets::at(i).values[DrumSynth::model] + 0.5f) == model) return i;
    return -1;
}

void load(DrumSynth& d, int voice, int preset)
{
    for (int p = 0; p < DrumSynth::paramCount; ++p) d.setParam(voice, p, DrumPresets::at(preset).values[static_cast<std::size_t>(p)]);
}

}  // namespace

int main()
{
    setenv("TWONK_CELLS", "./drumcells", 1);
    constexpr int blocks = 40;
    DrumSynth d;
    std::vector<float> left, right;

    // --- ATTACK: the cell against RackDrum run here, as the core used to ---
    {
        const int preset = presetOf(DrumSynth::modelAttack);
        load(d, 0, preset);
        d.setVoiceActive(0, true);
        ck("attack", "the cell comes up while the voice is in use", waitFor(d, 0, DrumSynth::modelAttack, true));
        play(d, 0, blocks, left, right);
        const DrumPreset& p = DrumPresets::at(preset);
        const RackDrum::Settings s = rackSettingsFrom([&p](int which) { return p.values[static_cast<std::size_t>(which)]; });
        RackDrum ref;
        ref.setSampleRate(rate);
        std::vector<float> l(static_cast<std::size_t>(blocks) * frames, 0.0f), r(l.size(), 0.0f);
        for (int b = 0; b < blocks; ++b) {
            if (!ref.sounding() && b != 1) continue;   // the core made a block only when the voice sounded or was hit in it
            ref.setTempo(120.0f);
            ref.update(s);
            unsigned int from = 0;
            if (b == 1) {
                ref.process(l.data() + b * frames, r.data() + b * frames, hitFrame);
                ref.hit(s, RackDrum::Hit{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, rate / 8});
                from = hitFrame;
            }
            ref.process(l.data() + b * frames + from, r.data() + b * frames + from, frames - from);
        }
        float worst = 0.0f;
        for (std::size_t i = 0; i < l.size(); ++i) worst = std::max({worst, std::fabs(l[i] - left[i]), std::fabs(r[i] - right[i])});
        std::printf("           %s: peak %.3f, largest difference %g\n", p.name.c_str(), static_cast<double>(peak(left, 0, left.size())), static_cast<double>(worst));
        ck("attack", "silent before the hit's frame", peak(left, 0, frames + hitFrame) == 0.0f && peak(right, 0, frames + hitFrame) == 0.0f);
        ck("attack", "sounding from it", peak(left, frames + hitFrame, frames + hitFrame + 64) > 0.0f);
        ck("attack", "sample for sample the core's own", worst < 1e-6f);
    }
    // --- the model switched: ATTACK rings out in its cell, which stops; BLAST's comes up ---
    {
        const int preset = presetOf(DrumSynth::modelBlast);
        load(d, 0, preset);
        ck("attack", "the ATTACK one rings out, then stops", waitFor(d, 0, DrumSynth::modelAttack, false));
        ck("blast", "the BLAST cell comes up for the voice", waitFor(d, 0, DrumSynth::modelBlast, true));
        play(d, 0, blocks, left, right);
        const DrumPreset& p = DrumPresets::at(preset);
        const BlastDrum::Settings s = blastSettingsFrom([&p](int which) { return p.values[static_cast<std::size_t>(which)]; });
        BlastDrum ref;
        ref.setSampleRate(rate);
        std::vector<float> mono(static_cast<std::size_t>(blocks) * frames, 0.0f);
        for (int b = 1; b < blocks; ++b) {
            if (!ref.sounding() && b != 1) continue;
            ref.update(s);
            unsigned int from = 0;
            if (b == 1) {
                ref.process(mono.data() + b * frames, hitFrame);
                ref.hit(s, BlastDrum::Hit{1.0f, 0.0f, 0.0f, 0.0f, rate / 8});
                from = hitFrame;
            }
            ref.process(mono.data() + b * frames + from, frames - from);
        }
        float worst = 0.0f;
        for (std::size_t i = 0; i < mono.size(); ++i) worst = std::max({worst, std::fabs(mono[i] - left[i]), std::fabs(mono[i] - right[i])});
        std::printf("           %s: peak %.3f, largest difference %g\n", p.name.c_str(), static_cast<double>(peak(left, 0, left.size())), static_cast<double>(worst));
        ck("blast", "silent before the hit's frame", peak(left, 0, frames + hitFrame) == 0.0f);
        ck("blast", "sounding from it", peak(left, frames + hitFrame, left.size()) > 0.0f);
        ck("blast", "sample for sample the core's own", worst < 1e-6f);
    }
    // --- a parameter lock: as if set to it, for as long as it holds ---
    {
        const int first = DrumSynth::firstParam(DrumSynth::modelBlast), count = DrumSynth::controlCount(DrumSynth::modelBlast);
        const auto& set = DrumPresets::at(presetOf(DrumSynth::modelBlast)).values;
        const auto energy = [&] {
            play(d, 0, blocks, left, right);
            double e = 0.0;
            for (const float x : left) e += static_cast<double>(x) * static_cast<double>(x);
            play(d, 0, 4 * blocks, left, right, false);   // it rings out
            return e;
        };
        const double plain = energy();
        int found = 0;
        for (int p = first; p < first + count && found < 3; ++p) {
            const float at = set[static_cast<std::size_t>(p)];
            const float other = at > (DrumSynth::info(p).min + DrumSynth::info(p).max) * 0.5f ? DrumSynth::info(p).min : DrumSynth::info(p).max;
            d.setParam(0, p, other);
            const double moved = energy();
            d.setParam(0, p, at);
            if (std::fabs(std::log(moved + 1e-9) - std::log(plain)) < 0.7) continue;   // one that makes little difference
            ++found;
            d.lock(0, p, other, hitFrame, static_cast<std::uint32_t>(3 * blocks) * frames);
            const double locked = energy();
            d.lock(0, p, other, 0, 1);   // over before the hit
            const double after = energy();
            std::printf("           %-10s plain %.2f, set %.2f, locked %.2f, after %.2f\n", DrumSynth::info(p).id, plain, moved, locked, after);
            ck("lock", "a hit under it is as if it were set", std::fabs(std::log(locked + 1e-9) - std::log(moved + 1e-9)) < 0.2);
            ck("lock", "it lets go by itself", std::fabs(std::log(after) - std::log(plain)) < 0.2);
        }
        ck("lock", "values that make a difference were tried", found > 0);
    }
    // --- GEONKICK, WEIRDDRUMS and BELL, at their defaults ---
    for (int model : {DrumSynth::modelGeonkick, DrumSynth::modelWeirdDrums, DrumSynth::modelBell, DrumSynth::modelMesh, DrumSynth::modelAcoustic}) {
        const char* who = model == DrumSynth::modelGeonkick ? "geonkick" : model == DrumSynth::modelBell ? "bell" : model == DrumSynth::modelMesh ? "mesh" : model == DrumSynth::modelAcoustic ? "acoustic" : "weirddrums";
        const int voice = model == DrumSynth::modelGeonkick ? 2 : model == DrumSynth::modelBell ? 4 : model == DrumSynth::modelMesh ? 5 : model == DrumSynth::modelAcoustic ? 6 : 3;
        for (int p = 0; p < DrumSynth::paramCount; ++p) d.setParam(voice, p, DrumSynth::info(p).def);
        d.setParam(voice, DrumSynth::model, static_cast<float>(model));
        d.setVoiceActive(voice, true);
        ck(who, "the cell comes up", waitFor(d, voice, model, true));
        play(d, voice, blocks * 2, left, right);   // geonkick synthesises in the background: give it time
        if (model == DrumSynth::modelGeonkick) {   // ... so once more, its hit made by now
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            play(d, voice, blocks * 2, left, right);
        }
        const float before = peak(left, 0, frames + hitFrame), after = peak(left, frames + hitFrame, left.size());
        std::printf("           peak after the hit %.3f\n", static_cast<double>(after));
        ck(who, "silent before the hit's frame", before == 0.0f);
        ck(who, "sounding from it, finite", after > 0.01f && finite(left) && finite(right));
        ck(who, "a hit lasts (it is no click)", peak(left, frames * 4, left.size()) > 0.0f);
        d.setVoiceActive(voice, false);
        ck(who, "stops once its track is out of use", waitFor(d, voice, model, false));
    }
    // --- GEONKICK's factory presets (tools/geonkick_presets.py): each one sounds, and its shape
    // (the envelopes the cell loads by gk.preset) is heard: without it the same knobs differ ---
    {
        const int voice = 2;
        d.setVoiceActive(voice, true);
        ck("geonkick", "the cell comes up again", waitFor(d, voice, DrumSynth::modelGeonkick, true));
        const auto hear = [&](const DrumPreset& p, float shape) {
            for (int q = 0; q < DrumSynth::paramCount; ++q) d.setParam(voice, q, p.values[static_cast<std::size_t>(q)]);
            d.setParam(voice, DrumSynth::gkFirst + 15, shape);
            play(d, voice, 2, left, right);   // the values reach the cell; it synthesises in the background
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            play(d, voice, blocks * 2, left, right);
        };
        int presets = 0, sounding = 0, shaped = 0, tested = 0;
        for (int i = 0; i < DrumPresets::count(); ++i) {
            const DrumPreset& p = DrumPresets::at(i);
            if (static_cast<int>(p.values[DrumSynth::model]) != DrumSynth::modelGeonkick) continue;
            ++presets;
            const float shape = p.values[static_cast<std::size_t>(DrumSynth::gkFirst + 15)];
            hear(p, shape);
            const float after = peak(left, frames + hitFrame, left.size());
            const bool ok = after > 0.001f && finite(left) && finite(right);
            if (ok) ++sounding;
            else std::printf("           %s / %s: peak %g%s\n", p.group.c_str(), p.name.c_str(), static_cast<double>(after),
                             finite(left) ? "" : ", not finite");
            if (presets % 10 == 1) {   // every tenth: the same knobs without the shape sound otherwise
                const std::vector<float> with = left;
                hear(p, 0.0f);
                float diff = 0.0f;
                for (std::size_t s = 0; s < with.size(); ++s) diff = std::max(diff, std::fabs(with[s] - left[s]));
                ++tested;
                if (diff > 0.01f) ++shaped;
                else std::printf("           %s / %s: the same without its shape\n", p.group.c_str(), p.name.c_str());
            }
        }
        std::printf("           %d presets, %d sounding, %d of %d sound otherwise without their shape\n", presets, sounding,
                    shaped, tested);
        ck("geonkick", "the factory presets are there", presets == 102);
        ck("geonkick", "every one sounds, finite", sounding == presets);
        ck("geonkick", "their shapes are loaded", shaped == tested);
        d.setVoiceActive(voice, false);
        ck("geonkick", "stops again once out of use", waitFor(d, voice, DrumSynth::modelGeonkick, false));
    }
    d.setVoiceActive(0, false);
    ck("blast", "stops once its track is out of use", waitFor(d, 0, DrumSynth::modelBlast, false));

    std::printf(failures == 0 ? "test_drum_cells: all passed\n" : "test_drum_cells: %d failed\n", failures);
    // --- BELL's presets: the cell, through the core, is Nijimon Bell's engine alone, sample for sample ---
    {
        const int voice = 4;
        d.setParam(voice, DrumSynth::model, static_cast<float>(DrumSynth::modelBell));
        d.setVoiceActive(voice, true);
        ck("bell", "the cell comes up again", waitFor(d, voice, DrumSynth::modelBell, true));
        int compared = 0;
        for (int i = 0; i < DrumPresets::count(); ++i) {
            const DrumPreset& p = DrumPresets::at(i);
            if (static_cast<int>(p.values[DrumSynth::model] + 0.5f) != DrumSynth::modelBell) continue;
            load(d, voice, i);
            std::vector<float> left, right;
            {   // the last one rings out first (a hit can last 0.55 s)
                std::vector<float> out(frames * 2);
                for (unsigned b = 0; b < 140; ++b) {
                    d.begin(frames, at(b));
                    d.end(out.data(), frames, 2, CellHost::nowNs() + 1000000000);
                }
            }
            play(d, voice, blocks, left, right);
            nb::CowbellEngine engine;
            engine.prepare(rate);
            nb::ParameterValues v;
            v.bite = p.values[DrumSynth::nbBite];
            v.decay = p.values[DrumSynth::nbDecay];
            v.tone = p.values[DrumSynth::nbTone];
            v.drive = p.values[DrumSynth::nbDrive];
            v.gain = p.values[DrumSynth::nbGain];
            engine.setParameters(v);
            std::vector<float> l(left.size()), r(left.size());
            const std::size_t at = frames + hitFrame;
            engine.render(l.data(), r.data(), static_cast<int>(at));
            engine.noteOn(60 + static_cast<int>(std::lround(p.values[DrumSynth::nbTune])), 1.0f);
            engine.render(l.data() + at, r.data() + at, static_cast<int>(l.size() - at));
            float worst = 0.0f;
            for (std::size_t f = 0; f < l.size(); ++f) worst = std::max({worst, std::fabs(l[f] - left[f]), std::fabs(r[f] - right[f])});
            std::printf("           %s: peak %.3f, largest difference %g\n", p.name.c_str(), static_cast<double>(peak(left, 0, left.size())),
                        static_cast<double>(worst));
            ck("bell", "sample for sample Nijimon Bell's own", worst == 0.0f && peak(left, at, left.size()) > 0.05f);
            ++compared;
        }
        ck("bell", "its ten presets", compared == 10);
        d.setVoiceActive(voice, false);
    }
    // --- MESH's presets: each sounds, finite, below full scale's +6 dB ---
    {
        const int voice = 5;
        d.setParam(voice, DrumSynth::model, static_cast<float>(DrumSynth::modelMesh));
        d.setVoiceActive(voice, true);
        ck("mesh", "the cell comes up again", waitFor(d, voice, DrumSynth::modelMesh, true));
        int heard = 0, good = 0;
        for (int i = 0; i < DrumPresets::count(); ++i) {
            const DrumPreset& p = DrumPresets::at(i);
            if (static_cast<int>(p.values[DrumSynth::model] + 0.5f) != DrumSynth::modelMesh) continue;
            load(d, voice, i);
            std::vector<float> left, right;
            play(d, voice, blocks, left, right);
            const float after = peak(left, frames + hitFrame, left.size());
            const bool ok = after > 0.02f && after < 2.0f && finite(left) && finite(right);   // the last may still ring before it
            std::printf("           %s: peak %.3f%s\n", p.name.c_str(), static_cast<double>(after), ok ? "" : "  <- wrong");
            ++heard;
            if (ok) ++good;
        }
        ck("mesh", "its seventeen presets", heard == 17);
        ck("mesh", "every one sounds, finite, in range", good == heard);
        d.setVoiceActive(voice, false);
    }
    // --- ACOUSTIC: every preset sounds, finite, in range; a soft hit is quieter and duller than a hard
    // one; no two hits are the same; SHELL and WIRES at nothing leave silence ---
    {
        const int voice = 6;
        DrumSynth d;   // its own: MESH's BOWED PLATE may still be sounding in the other
        d.setParam(voice, DrumSynth::model, static_cast<float>(DrumSynth::modelAcoustic));
        d.setVoiceActive(voice, true);
        ck("acoustic", "the cell comes up again", waitFor(d, voice, DrumSynth::modelAcoustic, true));
        int heard = 0, good = 0;
        for (int i = 0; i < DrumPresets::count(); ++i) {
            const DrumPreset& p = DrumPresets::at(i);
            if (static_cast<int>(p.values[DrumSynth::model] + 0.5f) != DrumSynth::modelAcoustic) continue;
            load(d, voice, i);
            play(d, voice, blocks, left, right);
            const float after = peak(left, frames + hitFrame, left.size());
            const bool ok = after > 0.1f && after < 2.0f && finite(left) && finite(right);
            std::printf("           %s: peak %.3f%s\n", p.name.c_str(), static_cast<double>(after), ok ? "" : "  <- wrong");
            ++heard;
            if (ok) ++good;
        }
        ck("acoustic", "its twenty-six presets", heard == 26);
        ck("acoustic", "every one sounds, finite, in range", good == heard);

        const auto ac = [](AcousticDrum::Control which) { return DrumSynth::acFirst + which; };
        load(d, voice, presetOf(DrumSynth::modelAcoustic) + 1);   // the snare
        play(d, voice, blocks * 4, left, right);
        const std::vector<float> first = left;
        play(d, voice, blocks * 4, left, right);
        ck("acoustic", "no two hits alike", first != left);
        d.setParam(voice, ac(AcousticDrum::shell), 0.0f);
        d.setParam(voice, ac(AcousticDrum::wires), 0.0f);
        d.setParam(voice, ac(AcousticDrum::stroke), 0.0f);
        play(d, voice, blocks * 4, left, right);                  // what still rang
        play(d, voice, blocks * 4, left, right);
        ck("acoustic", "silent with nothing of it turned up", peak(left, 0, left.size()) < 1e-3f);
        d.setVoiceActive(voice, false);

        // the engine alone: strength, decay, and an end
        AcousticDrum drum;
        drum.prepare(rate);
        bool louder = true, brighter = true, ends = true, longer = true;
        for (int k = 0; k < acoustic::drumCount; ++k) {
            const auto strike = [&](float strength, float decay, int& lasted) {
                drum.silence();
                drum.set(AcousticDrum::drum, static_cast<float>(k));
                drum.set(AcousticDrum::human, 0.0f);
                drum.set(AcousticDrum::decay, decay);
                drum.set(AcousticDrum::wiresDecay, decay);
                cell::DrumHit h;
                h.level = strength;
                drum.hit(h);
                std::vector<float> l(rate / 5), r(rate / 5), more(frames), other(frames);
                lasted = drum.render(l.data(), r.data(), rate / 5) ? 1 : 0;
                while (lasted < 20000 && drum.render(more.data(), other.data(), frames)) ++lasted;
                return l;
            };
            // how fast it moves against how much: its brightness, near enough
            const auto brightness = [](const std::vector<float>& s) {
                double moves = 0.0, power = 1e-20;
                for (std::size_t i = 1; i < s.size(); ++i) moves += (s[i] - s[i - 1]) * (s[i] - s[i - 1]), power += s[i] * s[i];
                return moves / power;
            };
            int soft = 0, hard = 0, brief = 0;
            const std::vector<float> a = strike(0.3f, 0.5f, soft), b = strike(1.0f, 0.5f, hard);
            strike(1.0f, 0.25f, brief);
            louder = louder && peak(b, 0, b.size()) > 2.0f * peak(a, 0, a.size());
            const bool stick = k == 3 || k == 4;   // SIDESTICK, RIMSHOT: wood on the rim, as bright however hard (so recorded)
            if (k < acoustic::firstCymbal && !stick) brighter = brighter && brightness(b) > brightness(a);
            ends = ends && hard < 20000;
            longer = longer && hard > brief;
            std::printf("           %s: brightness %.4f soft, %.4f hard; rings %.2f s, with less DECAY %.2f s\n", acoustic::drums[k].name,
                        brightness(a), brightness(b), 0.2 + hard * double(frames) / rate, 0.2 + brief * double(frames) / rate);
        }
        ck("acoustic", "a hard hit is louder than a soft one, every drum", louder);
        ck("acoustic", "and brighter, the kick, the snares and the toms", brighter);
        ck("acoustic", "every drum rings out", ends);
        ck("acoustic", "sooner with less DECAY", longer);
    }
    return failures == 0 ? 0 : 1;
}
