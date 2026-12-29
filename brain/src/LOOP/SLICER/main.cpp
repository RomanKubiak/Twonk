#include "runtime/Cell.hpp"
#include "cell/Instrument.hpp"
#include "cell/Slicer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

/// @file slicer/main.cpp
/// @brief The SLICER cell: a sample cut into slices, played from the keys (cell/Slicer.hpp).
///
/// After INTERSECT by tucktuckg00se (GPL-3.0): its way of working - slices on keys, the sample's
/// settings unless a slice locks its own, choke groups, loop and ping-pong, one-shot, a filter
/// with its envelope - written again small for the brain: repitch only (no stretch engines), a
/// voice a cubic read, an ADSR and a state-variable filter.

namespace {

using namespace cell;

constexpr float pi = 3.14159265358979f;

/// @brief A linear-in-time attack, exponential decay and release ADSR.
struct Adsr {
    enum Stage { idle, attack, decay, sustain, release } stage = idle;
    float level = 0.0f, a = 0.0f, d = 0.0f, s = 1.0f, r = 0.0f;
    void set(float rate, float att, float dec, float sus, float rel)
    {
        a = 1.0f / std::max(1.0f, att * rate);
        d = 1.0f - std::exp(-4.6f / std::max(1.0f, dec * rate));   // to 1 % in the decay's time
        s = sus;
        r = 1.0f - std::exp(-4.6f / std::max(1.0f, rel * rate));
    }
    void gate(bool on) { stage = on ? attack : (stage == idle ? idle : release); }
    float next()
    {
        switch (stage) {
        case attack:
            level += a;
            if (level >= 1.0f) level = 1.0f, stage = decay;
            break;
        case decay:
            level += (s - level) * d;
            if (std::fabs(level - s) < 1e-4f) level = s, stage = sustain;
            break;
        case sustain: level = s; break;
        case release:
            level -= level * r;
            if (level < 1e-4f) level = 0.0f, stage = idle;
            break;
        case idle: level = 0.0f; break;
        }
        return level;
    }
};

/// @brief A Cytomic state-variable filter, one channel.
struct Svf {
    float ic1 = 0.0f, ic2 = 0.0f;
    void clear() { ic1 = ic2 = 0.0f; }
    float run(float x, float g, float k, int mode)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return mode == 1 ? v2 : mode == 2 ? x - k * v1 - v2 : v1 * k;
    }
};

struct Voice {
    bool active = false;
    int note = -1, slice = -1;   // slice -1: the whole sample (AUDITION)
    double pos = 0.0, speed = 1.0;
    int dir = 1;
    std::uint32_t start = 0, end = 0;   // the slice's frames
    int loop = 0;
    bool oneShot = false, released = false;
    int choke = 0;
    float gainL = 1.0f, gainR = 1.0f;
    float fade = 1.0f, fadeStep = 0.0f;   // a choked voice fades out in 5 ms
    Adsr amp, fenv;
    int filter = 0;
    float cutoff = 8000.0f, reso = 0.0f, drive = 0.0f, envAmount = 0.0f, keyTrack = 0.0f;
    Svf fl, fr;
    std::uint64_t age = 0;
};

class Slicer final : public Processor {
public:
    void prepare(float sampleRate) override
    {
        rate = sampleRate;
        reset();
    }
    void reset() override
    {
        for (Voice& v : voices) v = Voice{};
    }
    void setParams(const float*, int) override {}

    void process(const Io& io) override
    {
        float* outL = io.out[0];
        float* outR = io.out[1];
        std::fill_n(outL, io.frames, 0.0f);
        std::fill_n(outR, io.frames, 0.0f);
        auto* port = static_cast<SlicerPort*>(io.extra);
        if (!port) return;
        takeKit(*port);
        const auto control = [&io](int c) { return io.controls[c].load(std::memory_order_relaxed); };
        const bool on = control(ctlOn) >= 0.5f;
        bend = control(ctlBend);
        tempo = io.transport.tempo > 0.0 ? static_cast<float>(io.transport.tempo) : 120.0f;

        // AUDITION: counted presses, the first block's are not pressed again
        const float aud = control(slAudition), stop = control(slAuditionStop);
        if (!first) {
            if (aud != auditions) audition(true);
            if (stop != stops) audition(false);
        }
        auditions = aud, stops = stop, first = false;

        for (unsigned int i = 0; i < io.midiCount; ++i) {
            const std::uint8_t* m = io.midi[i].bytes;
            if ((m[0] & 0xF0) == 0x90 && m[2] > 0) {
                if (on) noteOn(m[1], m[2]);
            } else if ((m[0] & 0xE0) == 0x80) {
                noteOff(m[1]);
            } else if ((m[0] & 0xF0) == 0xB0 && (m[1] == 120 || m[1] == 123)) {
                for (Voice& v : voices) release(v);
            }
        }

        bool sounding = false;
        if (has) {
            const float* sl = port->bank[kit.bank][0];
            const float* sr = port->bank[kit.bank][1];
            for (Voice& v : voices)
                if (v.active) {
                    render(v, sl, sr, outL, outR, io.frames);
                    sounding = sounding || v.active;
                }
        }
        // what the screen shows
        for (int k = 0; k < slicerVoices; ++k) {
            const Voice& v = voices[static_cast<std::size_t>(k)];
            const bool shown = v.active && v.slice >= 0 && kit.frames > 0;
            port->voiceAt[k].store(shown ? static_cast<float>(v.pos / kit.frames) : -1.0f, std::memory_order_relaxed);
            port->voiceSlice[k].store(shown ? v.slice : -1, std::memory_order_relaxed);
        }
        float at = -1.0f;
        for (const Voice& v : voices)
            if (v.active && v.slice < 0 && kit.frames > 0) at = static_cast<float>(v.pos / kit.frames);
        port->auditionAt.store(at, std::memory_order_relaxed);
        io.states[stSounding].store(sounding || on ? 1.0f : 0.0f, std::memory_order_relaxed);
    }

private:
    /// @brief The kit, when the core has written a new one whole.
    void takeKit(SlicerPort& port)
    {
        const std::uint32_t seq = port.kitSeq.load(std::memory_order_acquire);
        if (seq == taken || (seq & 1u)) return;
        std::memcpy(static_cast<void*>(&next), static_cast<const void*>(&port.kit), sizeof(Kit));
        std::atomic_thread_fence(std::memory_order_acquire);
        if (port.kitSeq.load(std::memory_order_relaxed) != seq) return;   // written meanwhile: the next block
        const bool newSample = !has || next.bank != kit.bank || next.frames != kit.frames;
        if (newSample)
            for (Voice& v : voices) v.active = false;   // what they read is gone
        kit = next;
        kit.sliceCount = std::min<std::uint32_t>(kit.sliceCount, maxSlices);
        kit.frames = std::min(kit.frames, slicerBankFrames);
        for (std::uint32_t s = 0; s < kit.sliceCount; ++s) {   // never past the sample
            KitSlice& k = kit.slice[s];
            k.end = std::min(k.end, kit.frames);
            k.start = std::min(k.start, k.end);
        }
        has = kit.frames > 0;
        taken = seq;
        port.reading.store(has ? kit.bank + 1 : 0, std::memory_order_release);
        port.kitTaken.store(seq, std::memory_order_release);
    }

    Voice& freeVoice()
    {
        Voice* best = &voices[0];
        for (Voice& v : voices) {
            if (!v.active) return v;
            if (v.age < best->age) best = &v;
        }
        return *best;   // the oldest, taken over
    }

    void audition(bool start)
    {
        for (Voice& v : voices)
            if (v.active && v.slice < 0) release(v, true);
        if (!start || !has) return;
        Voice& v = freeVoice();
        v = Voice{};
        v.active = true;
        v.slice = -1;
        v.note = -1;
        v.start = 0, v.end = kit.frames;
        v.pos = 0.0;
        v.speed = static_cast<double>(kit.rate) / rate;
        v.oneShot = true;
        v.amp.set(rate, 0.002f, 1.0f, 1.0f, 0.01f);
        v.amp.gate(true);
        v.fenv.set(rate, 0.0f, 0.3f, 0.0f, 0.3f);
        v.age = ++clock;
    }

    void noteOn(int note, int velocity)
    {
        if (!has || kit.sliceCount == 0) return;
        int s = -1;
        float transpose = 0.0f;
        if (kit.keyMode == keysChromatic) {
            s = std::clamp(kit.chromaticSlice, 0, static_cast<int>(kit.sliceCount) - 1);
            transpose = static_cast<float>(note - kit.baseNote);
        } else {
            s = note - kit.baseNote;
            if (s < 0 || s >= static_cast<int>(kit.sliceCount)) return;
        }
        const KitSlice& sl = kit.slice[s];
        if (sl.end <= sl.start + 1) return;
        const auto val = [&](int f) { return sliceValue(kit, s, f); };
        const int choke = static_cast<int>(val(sfChoke) + 0.5f);
        for (Voice& v : voices) {   // the same key again, or another of its choke group: cut
            if (!v.active || v.slice < 0) continue;
            if (v.note == note || (choke > 0 && v.choke == choke)) release(v, true);
        }
        Voice& v = freeVoice();
        v = Voice{};
        v.active = true;
        v.note = note;
        v.slice = s;
        v.start = sl.start, v.end = sl.end;
        v.loop = static_cast<int>(val(sfLoop) + 0.5f);
        v.oneShot = val(sfOneShot) >= 0.5f && v.loop == 0;   // a loop plays while the key is held
        v.choke = choke;
        v.dir = val(sfReverse) >= 0.5f ? -1 : 1;
        v.pos = v.dir > 0 ? static_cast<double>(sl.start) : static_cast<double>(sl.end - 1);
        double speed = static_cast<double>(kit.rate) / rate * std::pow(2.0, (val(sfPitch) + transpose + val(sfFine) / 100.0f) / 12.0f);
        if (val(sfSync) >= 0.5f && kit.beats > 0.0f && kit.frames > 0) {   // the sample's tempo onto the transport's
            const double own = kit.beats * 60.0 * kit.rate / kit.frames;
            speed *= tempo / own;
        }
        v.speed = speed;
        const float vel = 1.0f - kit.velocity + kit.velocity * static_cast<float>(velocity) / 127.0f;
        const float g = kit.gain * vel * std::pow(10.0f, val(sfVolume) / 20.0f);
        const float pan = std::clamp(val(sfPan), -1.0f, 1.0f);
        v.gainL = g * std::cos((pan + 1.0f) * pi / 4.0f) * 1.41421356f;
        v.gainR = g * std::sin((pan + 1.0f) * pi / 4.0f) * 1.41421356f;
        v.amp.set(rate, val(sfAttack), val(sfDecay), val(sfSustain), val(sfRelease));
        v.amp.gate(true);
        v.filter = static_cast<int>(val(sfFilter) + 0.5f);
        v.cutoff = val(sfCutoff) * std::pow(2.0f, val(sfKeyTrack) * transpose / 12.0f);
        v.reso = val(sfReso);
        v.drive = val(sfDrive);
        v.envAmount = val(sfEnvAmount);
        v.fenv.set(rate, 0.0005f, val(sfEnvDecay), 0.0f, val(sfEnvDecay));
        v.fenv.gate(true);
        v.age = ++clock;
    }

    void noteOff(int note)
    {
        for (Voice& v : voices)
            if (v.active && v.note == note && v.slice >= 0 && !v.oneShot) release(v);
    }

    void release(Voice& v, bool fast = false)
    {
        if (!v.active) return;
        if (fast) {   // choked: out in 5 ms
            v.fadeStep = 1.0f / std::max(1.0f, 0.005f * rate);
            return;
        }
        v.released = true;
        v.amp.gate(false);
        v.fenv.gate(false);
    }

    static float cubic(const float* x, std::uint32_t frames, double at)
    {
        const std::int64_t i = static_cast<std::int64_t>(std::floor(at));
        const float t = static_cast<float>(at - static_cast<double>(i));
        const auto s = [&](std::int64_t k) { return k >= 0 && k < static_cast<std::int64_t>(frames) ? x[k] : 0.0f; };
        const float y0 = s(i - 1), y1 = s(i), y2 = s(i + 1), y3 = s(i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    void render(Voice& v, const float* sl, const float* sr, float* outL, float* outR, unsigned int frames)
    {
        const double lo = v.start, hi = v.end;
        const double len = hi - lo;
        const double edge = std::min(64.0, len * 0.25);   // frames faded at a one-shot's end: no click
        const double speed = v.slice >= 0 ? v.speed * std::pow(2.0, bend * 2.0 / 12.0) : v.speed;
        for (unsigned int n = 0; n < frames; ++n) {
            if (!v.active) break;
            float l = cubic(sl, kit.frames, v.pos), r = cubic(sr, kit.frames, v.pos);
            // near a non-looping end: fade
            if (v.loop == 0) {
                const double left = v.dir > 0 ? hi - v.pos : v.pos - lo;
                if (left < edge) {
                    const float f = static_cast<float>(std::max(0.0, left / edge));
                    l *= f, r *= f;
                }
            }
            if (v.filter > 0) {
                const float env = v.fenv.next();
                const float hz = std::clamp(v.cutoff * std::exp2((v.envAmount * env) / 12.0f), 20.0f, rate * 0.45f);
                const float g = std::tan(pi * hz / rate), k = 2.0f - 1.98f * v.reso;
                if (v.drive > 0.0f) {
                    const float dg = 1.0f + 8.0f * v.drive;
                    l = std::tanh(l * dg) / std::sqrt(dg), r = std::tanh(r * dg) / std::sqrt(dg);
                }
                const int mode = v.filter == 1 ? 1 : v.filter == 2 ? 2 : 3;
                l = v.fl.run(l, g, k, mode == 3 ? 0 : mode);
                r = v.fr.run(r, g, k, mode == 3 ? 0 : mode);
            }
            const float a = v.amp.next() * v.fade;
            outL[n] += l * a * v.gainL;
            outR[n] += r * a * v.gainR;
            if (v.fadeStep > 0.0f) {
                v.fade -= v.fadeStep;
                if (v.fade <= 0.0f) v.active = false;
            }
            if (v.amp.stage == Adsr::idle) v.active = false;
            // on
            v.pos += speed * v.dir;
            if (v.dir > 0 && v.pos >= hi) {
                if (v.loop == 1) v.pos -= len;
                else if (v.loop == 2) v.pos = hi - (v.pos - hi) - 1.0, v.dir = -1;
                else v.active = false;
            } else if (v.dir < 0 && v.pos < lo) {
                if (v.loop == 1) v.pos += len;
                else if (v.loop == 2) v.pos = lo + (lo - v.pos), v.dir = 1;
                else v.active = false;
            }
            v.pos = std::clamp(v.pos, lo, std::max(lo, hi - 1e-6));
        }
    }

    float rate = 48000.0f;
    Kit kit{}, next{};
    bool has = false;
    std::uint32_t taken = 0xFFFFFFFFu;
    Voice voices[slicerVoices];
    std::uint64_t clock = 0;
    float bend = 0.0f, tempo = 120.0f;
    bool first = true;
    float auditions = 0.0f, stops = 0.0f;
};

void describe(Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "slicer");
    d.instances = 1;
    setCategory(d, "sampler");
    setAudio(d, 0, 2, 0, 1);
    setMidi(d, midiNote | midiControl, 0);
    d.controls = slControlCount;   // AUDITION; the kit comes in the shared memory, not the panel block
}

std::unique_ptr<Processor> make(int) { return std::make_unique<Slicer>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
