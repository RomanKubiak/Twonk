#pragma once

/// @file Synth.hpp
/// @brief Who plays Dexed's notes: sixteen of them, the keys, the pedal, MONO, UNISON, and the sound's way out. A note's
///        choice, its start and its end are Dexed's own (upstream's PluginProcessor.cpp); UNISON and the width are not.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>

#include "PluginFx.h"
#include "Voice.hpp"
#include "engine/EngineMkI.h"
#include "engine/EngineOpl.h"
#include "msfa/controllers.h"
#include "msfa/dx7note.h"
#include "msfa/exp2.h"
#include "msfa/fm_core.h"
#include "msfa/freqlut.h"
#include "msfa/lfo.h"
#include "msfa/pitchenv.h"
#include "msfa/porta.h"
#include "msfa/sin.h"

namespace dx {

/// @brief Equal temperament, A at 440 Hz (upstream's StandardTuning).
struct Tempered final : TuningState {
    std::int32_t midinote_to_logfreq(int note) override { return 50857777 + (1 << 24) / 12 * note; }
};

/// @brief Which operators are heard themselves. (FmCore::isCarrier also has those that join others in bending one.)
struct Routes : FmCore {
    static bool heard(int algorithm, int op) { return (algorithms[algorithm].ops[op] & 7) == OUT_BUS_ADD; }   ///< @p op from 0, OP 6
};

struct Setting {
    int engine = 0;                 ///< msfa's, MARK I, OPL
    int voices = 16, unison = 1;    ///< how many sound at once; how many of them a key takes
    bool mono = false;
    float detune = 0.0f, width = 0.0f;   ///< 0..1: UNISON's spread in tuning, and how far apart the notes stand
    float cutoff = 1.0f, reso = 0.0f;
    int glide = 0;                  ///< 0..99
    bool steps = false;             ///< glides by semitones
    float bend = 0.0f;              ///< the wheel and the tuning, in octaves
    FmMod wheel, touch, breath, foot;
    int wheelAt = 0, touchAt = 0, breathAt = 0, footAt = 0;   ///< 0..127
};

class Synth {
public:
    static constexpr int count = 16;
    static constexpr int block = N;   ///< upstream's: 64

    Synth()
    {
        Exp2::init(), Tanh::init(), Sin::init();
        const auto tuning = std::make_shared<Tempered>();
        for (Note& n : notes) n.dx = std::make_unique<Dx7Note>(tuning, nullptr);
        for (auto& s : spare) s = std::make_unique<Dx7Note>(tuning, nullptr);
        control.pitch_cc = 0x2000, control.pitch_range_up = control.pitch_range_dn = control.pitch_step = 0;
        control.core = &modern;
        prepare(48000.0f);
        set(Setting{});
    }
    void prepare(float sampleRate)
    {
        rate = sampleRate;
        Freqlut::init(static_cast<double>(rate)), Lfo::init(static_cast<double>(rate)), PitchEnv::init(static_cast<double>(rate));
        Env::init_sr(static_cast<double>(rate)), Porta::init_sr(static_cast<double>(rate));
        reset();
    }
    void reset()
    {
        for (PluginFx& f : filter) f.init(static_cast<int>(rate));
        for (Note& n : notes) stop(n);
        depth = 0, pedal = false, left = 0;
        lfo.reset(patch.data() + commonAt + cSpeed);
    }
    void set(const Setting& s)
    {
        const bool other = s.mono != now.mono || s.unison != now.unison;
        now = s;
        now.voices = std::clamp(s.voices, 1, count), now.unison = std::clamp(s.unison, 1, 4);
        if (other) allOff();
        control.core = s.engine == 1 ? static_cast<FmCore*>(&markI) : s.engine == 2 ? static_cast<FmCore*>(&opl) : &modern;
        control.wheel = s.wheel, control.at = s.touch, control.breath = s.breath, control.foot = s.foot;
        control.modwheel_cc = s.wheelAt, control.aftertouch_cc = s.touchAt, control.breath_cc = s.breathAt, control.foot_cc = s.footAt;
        control.masterTune = static_cast<int>(static_cast<float>(1 << 24) * s.bend);
        control.portamento_enable_cc = s.glide > 0, control.portamento_cc = s.glide * 127 / 99, control.portamento_gliss_cc = s.steps;
        control.refresh();
        for (PluginFx& f : filter) f.uiCutoff = s.cutoff, f.uiReso = s.reso;
        for (Note& n : notes)
            if (n.live) stand(n);
    }
    /// @brief The voice's values as they are now. @p another: a different voice, so what sounds ends as it was.
    void setPatch(const Voice& v, bool another)
    {
        if (v == patch && !another) return;
        if (another) {
            allOff();
            for (Note& n : notes) n.current = false;
        }
        patch = v;
        lfo.reset(patch.data() + commonAt + cSpeed);
        for (Note& n : notes)
            if (n.live && n.current) n.dx->update(patch.data(), n.key, n.velocity, 0);
    }
    void key(int note, int velocity)
    {
        note = shifted(note);
        const bool first = std::none_of(notes.begin(), notes.end(), [](const Note& n) { return n.down; }) && depth == 0;
        if (first) lfo.keydown();
        if (now.mono) return press(note, velocity);
        for (int u = 0; u < now.unison; ++u) start(note, velocity, u);
    }
    void release(int note)
    {
        note = shifted(note);
        if (now.mono) return lift(note);
        for (Note& n : notes)
            if (n.down && n.key == note) {
                n.down = false, n.held = pedal;
                if (!pedal) n.dx->keyup();
            }
    }
    void sustain(bool on)
    {
        pedal = on;
        if (on) return;
        for (Note& n : notes)
            if (n.held && !n.down) n.held = false, n.dx->keyup();
    }
    void allOff()
    {
        for (Note& n : notes)
            if (n.live && (n.down || n.held)) n.dx->keyup(), n.down = n.held = false;
        depth = 0, pedal = false;
    }
    void run(float* l, float* r, int frames)
    {
        for (int i = 0; i < frames;) {
            if (left == 0) make();
            const int n = std::min(frames - i, left);
            std::copy_n(ready[0].data() + block - left, n, l + i), std::copy_n(ready[1].data() + block - left, n, r + i);
            left -= n, i += n;
        }
        filter[0].process(l, frames), filter[1].process(r, frames);
    }
    bool anyDown() const { return depth > 0 || std::any_of(notes.begin(), notes.end(), [](const Note& n) { return n.live && (n.down || n.held); }); }
    int sounding() const { return static_cast<int>(std::count_if(notes.begin(), notes.end(), [](const Note& n) { return n.live; })); }
    /// @brief The last key's operators: how loud each is, 0..1 over 72 dB, and its envelope's step (4: over). OP 1 first.
    /// @return its key, -1 when none sounds
    int look(std::array<float, 6>& level, std::array<int, 6>& step) const
    {
        const Note& n = notes[static_cast<std::size_t>(last)];
        level.fill(0.0f), step.fill(4);
        if (!n.live) return -1;
        VoiceStatus s;
        n.dx->peekVoiceStatus(s);
        for (std::size_t op = 0; op < 6; ++op) {
            const double amp = static_cast<double>(s.amp[5 - op]) / static_cast<double>(1 << 26);
            level[op] = static_cast<float>(std::clamp(1.0 + std::log2(amp + 1e-9) / 12.0, 0.0, 1.0));
            step[op] = s.ampStep[5 - op];
        }
        return n.key;
    }

private:
    struct Note {
        std::unique_ptr<Dx7Note> dx;
        int key = -1, velocity = 0, member = 0;
        bool down = false, held = false, live = false;
        bool current = true;             ///< it plays the voice as it is now, not one before
        std::uint64_t since = 0;
        float side = 0.0f, l = 1.0f, r = 1.0f;
    };
    int shifted(int note) const { return std::clamp(note + patch[commonAt + cTranspose] - 24, 0, 127); }
    void stop(Note& n)
    {
        n.down = n.held = n.live = false;
        n.dx->oscSync();
    }
    /// @brief Where in the tuning and in the room it is.
    void stand(Note& n)
    {
        const float at = now.unison > 1 ? 2.0f * static_cast<float>(n.member) / static_cast<float>(now.unison - 1) - 1.0f : 0.0f;
        n.dx->noteBend = static_cast<int>(at * now.detune * now.detune * 50.0f / 1200.0f * static_cast<float>(1 << 24));
        const float x = std::clamp((now.unison > 1 ? at : n.side) * now.width, -1.0f, 1.0f), gain = 1.0f / std::sqrt(static_cast<float>(now.unison));
        n.l = gain * std::min(1.0f, 1.0f - x), n.r = gain * std::min(1.0f, 1.0f + x);
    }
    void begin(Note& n, int note, int velocity, int member)
    {
        n.key = note, n.velocity = velocity, n.member = member;
        n.down = n.live = n.current = true, n.held = false, n.since = ++presses;
        n.side = now.mono ? 0.0f : static_cast<float>((note * 5) % 12) / 5.5f - 1.0f;   // neighbours on the keys apart from each other
        n.dx->init(patch.data(), note, velocity, 0, &control);
        stand(n);
    }
    void start(int note, int velocity, int member)
    {
        // the best to take: one that is silent, then one let go, then one that had this key; of those alike the oldest
        int best = -1, score = -1;
        const int among = std::min(count, now.voices * now.unison);
        for (int i = 0; i < among; ++i) {
            const Note& n = notes[static_cast<std::size_t>(i)];
            const int s = (n.live && n.dx->isPlaying() ? 0 : 4) + (n.down ? 0 : 2) + (n.key == note ? 1 : 0);
            if (s > score || (s == score && n.since < notes[static_cast<std::size_t>(best)].since)) best = i, score = s;
        }
        Note& n = notes[static_cast<std::size_t>(best)];
        const bool stolen = n.live && n.dx->isPlaying();
        const bool sync = patch[commonAt + cKeySync] != 0;
        Dx7Note* from = notes[static_cast<std::size_t>(last)].key >= 0 ? notes[static_cast<std::size_t>(last)].dx.get() : nullptr;
        begin(n, note, velocity, member);
        if (sync && !stolen) n.dx->oscSync();
        if (control.portamento_enable_cc && from && from != n.dx.get()) n.dx->initPortamento(*from);
        if (!sync && now.unison == 1)   // the same key again: with its phases, or the two might cancel each other
            for (const Note& o : notes)
                if (&o != &n && o.live && o.key == note && o.dx->isPlaying()) { n.dx->transferPhase(*o.dx); break; }
        last = best;
    }
    // ---- MONO: the newest key sounds; one note for each of UNISON's
    struct Key {
        int note, velocity;
    };
    void press(int note, int velocity)
    {
        forget(note);
        if (depth == static_cast<int>(stack.size())) std::copy(stack.begin() + 1, stack.end(), stack.begin()), --depth;
        stack[static_cast<std::size_t>(depth++)] = {note, velocity};
        together({note, velocity}, depth > 1);
    }
    void lift(int note)
    {
        const bool top = depth > 0 && stack[static_cast<std::size_t>(depth - 1)].note == note;
        forget(note);
        if (!top) return;
        if (depth > 0) return together(stack[static_cast<std::size_t>(depth - 1)], true);
        for (Note& n : notes)
            if (n.down) {
                n.down = false, n.held = pedal;
                if (!pedal) n.dx->keyup();
            }
    }
    void forget(int note)
    {
        depth = static_cast<int>(std::remove_if(stack.begin(), stack.begin() + depth, [&](const Key& k) { return k.note == note; }) - stack.begin());
    }
    void together(Key k, bool tied)
    {
        for (int u = 0; u < now.unison; ++u) {
            Note& n = notes[static_cast<std::size_t>(u)];
            auto& other = spare[static_cast<std::size_t>(u)];
            std::swap(n.dx, other);
            const bool was = n.live && other->isPlaying();
            begin(n, k.note, k.velocity, u);
            if (was && tied) n.dx->transferState(*other);          // the envelopes go on
            else if (was) n.dx->transferSignal(*other);
            else if (patch[commonAt + cKeySync]) n.dx->oscSync();
            if (control.portamento_enable_cc && n.since > 1) n.dx->initPortamento(*other);
        }
        last = 0;
    }
    void make()
    {
        alignas(16) std::int32_t sum[block];
        for (auto& side : ready) side.fill(0.0f);
        const std::int32_t value = lfo.getsample(), delay = lfo.getdelay();
        for (Note& n : notes) {
            if (!n.live) continue;
            if (!n.down && !n.held && !n.dx->isPlaying()) { n.live = false; continue; }
            std::fill_n(sum, block, 0);
            n.dx->compute(sum, value, delay, &control);
            for (std::size_t i = 0; i < block; ++i) {
                const std::int32_t x = std::clamp(sum[i] >> 4, -(1 << 24), (1 << 24) - 1) >> 9;   // to the DX7's sixteen bits
                const float f = static_cast<float>(x) / 32768.0f;
                ready[0][i] += f * n.l, ready[1][i] += f * n.r;
            }
        }
        left = block;
    }

    FmCore modern;
    EngineMkI markI;
    EngineOpl opl;
    Controllers control{};
    Lfo lfo{};
    PluginFx filter[2];
    Voice patch = plain();
    Setting now;
    std::array<Note, count> notes;
    std::array<std::unique_ptr<Dx7Note>, 4> spare;
    std::array<Key, 16> stack{};
    std::array<std::array<float, block>, 2> ready{};
    float rate = 48000.0f;
    int depth = 0, last = 0, left = 0;
    std::uint64_t presses = 0;
    bool pedal = false;
};

}  // namespace dx
