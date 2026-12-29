/// @file main.cpp
/// @brief resonator: the RESONATOR insert - Mutable Instruments Rings (upstream/rings, MIT) played as
///        stevelittlefish/unracked-vst's Resonator plays it (upstream/resonator.cpp, GPL-3.0-or-later),
///        as a cell. GPL-3.0-or-later, as OPENRIG and the geonkick drums: README.md.
///
/// What the plugin does is kept: Rings in blocks of 24 frames at 48 kHz (converted at other rates),
/// the knobs read once a block through the firmware's low-pass filters, FREQUENCY in semitones with
/// hysteresis, the noise gate, the IN jack's AUTO, MIDI notes queued 10 ms apart as strums, the codec's
/// clip, STEREO and VOLUME. Left out: the CV jacks and the attenuverters (the mod matrix moves the knobs
/// instead) and the panel's tuning marks. Added for an insert: MIX (the dry delayed to meet the wet),
/// STRUM on the beat, and STRIKE, a strum by hand.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

#include "runtime/Cell.hpp"

#include "rings/dsp/part.h"
#include "rings/dsp/string_synth_part.h"
#include "rings/dsp/strummer.h"

#include "mb_arena.h"
#include "mb_fifo.h"
#include "mb_resample.h"
#include "mb_safe.h"

namespace {

enum ParamId {
    pFrequency, pStructure, pBrightness, pDamping, pPosition,
    pModel, pPolyphony, pEgg, pInput, pGain, pStereo, pVolume, pMix,
    pMidiPitch, pMidiStrum, pEvery, pStrike, paramCount
};
enum MeterId { mIn, mOut, mStrum, mPatched, mPitch, meterCount };

constexpr double ringsRate = 48000.0;
constexpr int block = 24;                                   // rings::kMaxBlockSize
constexpr int reverbWords = 32768;
constexpr float noiseGate = 0.00003f;                      // rings.cc
constexpr int autoHoldBlocks = static_cast<int>(2.0 * ringsRate / block);
constexpr int strumGapBlocks = static_cast<int>(0.01 * ringsRate / block) + 1;
constexpr int queueSize = 16;
constexpr float bendRange = 2.0f;
constexpr int maxFrames = 4096;                             // the longest block the core sends, and more
/// STRUM's grid, in beats; 0 for none.
constexpr double everyBeats[] = {0.0, 4.0, 2.0, 1.0, 0.5, 0.25};
constexpr int everyCount = static_cast<int>(sizeof everyBeats / sizeof everyBeats[0]);

/// The models' short names: the three on the button, then the bonus three; with EGG on, the string
/// synth's effects in the same places.
constexpr const char* models[] = {"MODAL", "SYMPATHETIC", "STRING", "FM", "SYMP. QUANT.", "STRING+VERB"};
constexpr const char* effects[] = {"FORMANT", "CHORUS", "REVERB", "FORMANT 2", "ENSEMBLE", "REVERB 2"};

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "resonator");
    d.instances = 1;
    cell::setCategory(d, "resonator");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::setMidi(d, cell::midiNote | cell::midiPitchBend | cell::midiControl, 0);
    const auto knob = [&d](const char* id, const char* label, const char* group, float def = 0.5f) { cell::addParam(d, id, label, group, 0.0f, 1.0f, def); };
    knob("frequency", "FREQUENCY", "RESONATOR");
    knob("structure", "STRUCTURE", "RESONATOR");
    knob("brightness", "BRIGHTNESS", "RESONATOR");
    knob("damping", "DAMPING", "RESONATOR");
    knob("position", "POSITION", "RESONATOR");
    cell::addOption(d, "model", "MODEL", "RESONATOR", {models[0], models[1], models[2], models[3], models[4], models[5]}, 0);
    cell::addOption(d, "polyphony", "POLYPHONY", "RESONATOR", {"1", "2", "3", "4"}, 0, cell::radio);
    cell::addOption(d, "egg", "STRING SYNTH", "RESONATOR", {}, 0, cell::toggle);
    cell::addOption(d, "input", "IN", "IN", {"AUTO", "AUDIO", "EXCITER"}, 0, cell::radio);
    cell::addParam(d, "gain", "IN GAIN", "IN", -24.0f, 12.0f, 0.0f);
    knob("stereo", "STEREO", "OUT", 1.0f);
    knob("volume", "VOLUME", "OUT", 1.0f);
    knob("mix", "MIX", "OUT", 1.0f);
    cell::addOption(d, "midi.pitch", "MIDI PITCH", "PLAY", {}, 0, cell::toggle);
    cell::addOption(d, "midi.strum", "MIDI STRUM", "PLAY", {}, 0, cell::toggle);
    cell::addOption(d, "every", "STRUM", "PLAY", {"OFF", "BAR", "1/2", "1/4", "1/8", "1/16"}, 0, cell::radio);
    cell::addOption(d, "strike", "STRIKE", "PLAY", {}, 0, cell::button);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "strum", cell::level);     // 1: it strummed since the last reading
    cell::addMeter(d, "patched", cell::level);   // 1: the input excites it
    cell::addMeter(d, "pitch", cell::level);     // the note it plays, as a MIDI number
}

class Unit final : public cell::Processor {
public:
    Unit()
    {
        for (int i = 0; i < paramCount; ++i) v[i] = 0.0f;
        v[pFrequency] = v[pStructure] = v[pBrightness] = v[pDamping] = v[pPosition] = 0.5f;
        v[pStereo] = v[pVolume] = v[pMix] = 1.0f;
        // the arena hands out zeroed memory, as the hardware's globals
        mb_arena_init(&dspArena, sizeof(rings::Part) + sizeof(rings::StringSynthPart) + sizeof(rings::Strummer) + reverbWords * 2 + 1024);
        std::uint16_t* reverb = MB_ARENA_NEW(&dspArena, std::uint16_t, reverbWords);
        part = new (mb_arena_alloc(&dspArena, sizeof(rings::Part))) rings::Part();
        synth = new (mb_arena_alloc(&dspArena, sizeof(rings::StringSynthPart))) rings::StringSynthPart();
        strummer = new (mb_arena_alloc(&dspArena, sizeof(rings::Strummer))) rings::Strummer();
        reverbMemory = reverb;
        start();
        mb_arena_init(&ioArena, 0);
    }
    ~Unit() override
    {
        part->~Part();
        synth->~StringSynthPart();
        strummer->~Strummer();
        mb_arena_free(&dspArena);
        mb_arena_free(&ioArena);
    }

    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
        step = ringsRate / rate;
        resample = std::fabs(rate - ringsRate) > 0.5;
        const int midCap = static_cast<int>(maxFrames * step) + 64;
        mb_arena_free(&ioArena);
        mb_arena_init(&ioArena, (4 << 20) + 16 * (maxFrames * 2 + midCap + 8192) * sizeof(float));
        if (resample) {
            mb_resampler_init(&down, &ioArena, rate, ringsRate, maxFrames);
            mb_resampler_init(&up, &ioArena, ringsRate, rate, block);
        }
        for (int c = 0; c < 2; ++c) {
            mid[c] = MB_ARENA_NEW(&ioArena, float, midCap);
            input[c] = MB_ARENA_NEW(&ioArena, float, maxFrames);
        }
        this->midCap = midCap;
        hostCap = static_cast<int>(block / step) + 16;
        for (int c = 0; c < 2; ++c) host[c] = MB_ARENA_NEW(&ioArena, float, hostCap);
        const int inCap = midCap + 4096, outCap = maxFrames * 2 + 4096;
        inFifo = {{MB_ARENA_NEW(&ioArena, float, inCap), MB_ARENA_NEW(&ioArena, float, inCap)}, 0, inCap};
        outFifo = {{MB_ARENA_NEW(&ioArena, float, outCap), MB_ARENA_NEW(&ioArena, float, outCap)}, 0, outCap};
        latency = static_cast<int>(std::ceil(block / step)) + 2;
        if (resample) latency += static_cast<int>(std::ceil(mb_resampler_latency(&down) / step)) + static_cast<int>(std::ceil(mb_resampler_latency(&up)));
        dryCap = latency + maxFrames + 1;
        for (int c = 0; c < 2; ++c) dry[c] = MB_ARENA_NEW(&ioArena, float, dryCap);
        reset();
    }

    void reset() override
    {
        start();
        if (resample) mb_resampler_reset(&down), mb_resampler_reset(&up);
        inFifo.len = 0;
        outFifo.len = latency;
        for (int c = 0; c < 2; ++c) std::memset(outFifo.ch[c], 0, sizeof(float) * static_cast<std::size_t>(latency));
        for (int c = 0; c < 2; ++c) std::memset(dry[c], 0, sizeof(float) * static_cast<std::size_t>(dryCap));
        dryAt = 0;
        inputGain = std::pow(10.0f, v[pGain] / 20.0f);
        queueLength = 0;
        lastSlot = -1;
    }

    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < paramCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        const bool down = v[pStrike] > 0.5f;
        if (down && !striking) strike = true;   // STRIKE strums once as it goes down
        striking = down;
    }

    void process(const cell::Io& io) override
    {
        const unsigned int frames = std::min<unsigned int>(io.frames, maxFrames);
        if (!part || !inFifo.ch[0]) {
            for (unsigned int c = 0; c < 2; ++c) std::copy(io.in[c], io.in[c] + io.frames, io.out[c]);
            return;
        }
        settings();
        for (unsigned int e = 0; e < io.midiCount; ++e) midi(io.midi[e].bytes);
        if (strike) push(key), strike = false;
        transportStrum(io.transport, frames);

        // IN GAIN, glided over the block; both channels summed, as the jack is mono
        const float gainTo = std::pow(10.0f, v[pGain] / 20.0f);
        const float gainStep = (gainTo - inputGain) / static_cast<float>(frames ? frames : 1);
        for (unsigned int i = 0; i < frames; ++i) {
            inputGain += gainStep;
            const float l = mb_clean(io.in[0][i]), r = mb_clean(io.in[1][i]);
            in = std::max(in, std::max(std::fabs(l), std::fabs(r)));
            input[0][i] = input[1][i] = 0.5f * (l + r) * inputGain;
            dry[0][dryAt] = l, dry[1][dryAt] = r;   // what MIX gives back, as late as the wet
            dryAt = dryAt + 1 == dryCap ? 0 : dryAt + 1;
        }
        inputGain = gainTo;
        if (resample) {
            const float* from[2] = {input[0], input[1]};
            const int n = mb_resampler_process(&down, from, static_cast<int>(frames), mid, midCap);
            mb_fifo_push(&inFifo, mid, n);
        } else {
            mb_fifo_push(&inFifo, input, static_cast<int>(frames));
        }
        while (inFifo.len >= block) {
            render(inFifo.ch[0]);
            mb_fifo_pop(&inFifo, nullptr, block);
        }
        const int have = std::min(static_cast<int>(frames), outFifo.len);
        mb_fifo_pop(&outFifo, io.out, have);
        for (int c = 0; c < 2; ++c) std::fill(io.out[c] + have, io.out[c] + frames, 0.0f);
        bool bad = false;
        for (int c = 0; c < 2; ++c) bad = mb_clean_block(io.out[c], static_cast<int>(frames)) || bad;
        if (bad) start();   // a NaN would stay in its filters for good

        const float wet = std::clamp(v[pMix], 0.0f, 1.0f);
        int from = dryAt - static_cast<int>(frames) - latency;
        while (from < 0) from += dryCap;
        for (unsigned int i = 0; i < frames; ++i) {
            const int k = (from + static_cast<int>(i)) % dryCap;
            for (int c = 0; c < 2; ++c) io.out[c][i] = dry[c][k] + (io.out[c][i] - dry[c][k]) * wet;
            out = std::max(out, std::max(std::fabs(io.out[0][i]), std::fabs(io.out[1][i])));
        }
        for (unsigned int c = 0; c < 2; ++c)
            for (unsigned int i = frames; i < io.frames; ++i) io.out[c][i] = io.in[c][i];
    }

    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = in, m[mOut] = out;
        m[mStrum] = strummed ? 1.0f : 0.0f;
        m[mPatched] = patched ? 1.0f : 0.0f;
        m[mPitch] = pitch;
        in = out = 0.0f;
        strummed = false;
    }

    void paramText(int index, float value, char* text, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        switch (index) {
        case pFrequency: {
            const int st = static_cast<int>(std::lround(value * 60.0f)) - 30;
            std::snprintf(text, size, st == 0 ? "0 ST" : "%+d ST", st);
            return;
        }
        case pModel: {
            const int m = std::clamp(static_cast<int>(std::lround(value)), 0, 5);
            std::snprintf(text, size, "%s", v[pEgg] > 0.5f ? effects[m] : models[m]);
            return;
        }
        case pGain: std::snprintf(text, size, "%+.1f dB", x); return;
        case pVolume: {
            const double g = x * x;
            if (g < 1e-4) std::snprintf(text, size, "OFF");
            else std::snprintf(text, size, "%+.1f dB", 20.0 * std::log10(g));
            return;
        }
        case pPolyphony:
        case pEgg:
        case pInput:
        case pMidiPitch:
        case pMidiStrum:
        case pEvery:
        case pStrike: cell::Processor::paramText(index, value, text, size); return;
        default: std::snprintf(text, size, "%.0f%%", x * 100.0); return;
        }
    }

private:
    /// @brief A fresh module: its parts as at power-on, the controls' filters on the knobs.
    void start()
    {
        part->~Part();
        synth->~StringSynthPart();
        strummer->~Strummer();
        std::memset(static_cast<void*>(reverbMemory), 0, reverbWords * 2);
        // on zeroed memory, as the hardware's globals and the plugin's arena give them
        std::memset(static_cast<void*>(part), 0, sizeof(rings::Part));
        std::memset(static_cast<void*>(synth), 0, sizeof(rings::StringSynthPart));
        std::memset(static_cast<void*>(strummer), 0, sizeof(rings::Strummer));
        part = new (part) rings::Part();
        synth = new (synth) rings::StringSynthPart();
        strummer = new (strummer) rings::Strummer();
        strummer->Init(0.01f, rings::kSampleRate / rings::kMaxBlockSize);
        part->Init(reverbMemory);
        synth->Init(reverbMemory);
        polyphony = -1;
        settings();
        for (int i = 0; i < 5; ++i) smooth[i] = v[pFrequency + i];
        transposed = std::floor(v[pFrequency] * 60.0f + 0.5f);
        chord = 0;
        level = 0.0f;
        hold = 0;
        sinceStrum = 1000;
        outGain = v[pVolume] * v[pVolume];
    }

    void settings()
    {
        const int poly = std::clamp(static_cast<int>(std::lround(v[pPolyphony])) + 1, 1, 4);
        const int model = std::clamp(static_cast<int>(std::lround(v[pModel])), 0, 5);
        if (poly != polyphony) {
            part->set_polyphony(poly);
            synth->set_polyphony(poly);
            polyphony = poly;
        }
        part->set_model(static_cast<rings::ResonatorModel>(model));
        synth->set_fx(static_cast<rings::FxType>(model));
    }

    void push(int note)
    {
        if (queueLength < queueSize) queue[queueLength++] = note;
    }

    void midi(const std::uint8_t* b)
    {
        const std::uint8_t status = b[0] & 0xF0;
        const bool pitched = v[pMidiPitch] > 0.5f, strums = v[pMidiStrum] > 0.5f;
        if (!pitched && !strums) return;
        if (status == 0x90 && b[2] > 0) {
            if (strums) push(pitched ? b[1] : key);
            else key = b[1];   // the note alone: Rings strums on a change of note
        } else if (status == 0xE0 && pitched) {
            bend = static_cast<float>((b[2] << 7 | b[1]) - 8192) / 8192.0f * bendRange;
        } else if (status == 0xB0 && (b[1] == 120 || b[1] == 123)) {
            queueLength = 0;
        }
    }

    /// @brief STRUM: a strum where the block crosses a line of its grid, the transport running.
    void transportStrum(const cell::Transport& t, unsigned int frames)
    {
        const int every = std::clamp(static_cast<int>(std::lround(v[pEvery])), 0, everyCount - 1);
        if (every == 0 || !(t.flags & cell::transportRunning)) {
            lastSlot = -1;
            return;
        }
        const double grid = everyBeats[every] * (every == 1 ? std::max(1u, t.beatsPerBar) / 4.0 : 1.0);
        const double end = t.beat + t.beatsPerFrame * frames;
        const long long first = static_cast<long long>(std::floor(t.beat / grid + 1e-9));
        const long long last = static_cast<long long>(std::floor(end / grid - 1e-9));
        const bool on = t.beat - static_cast<double>(first) * grid < 1e-9;   // the block begins on a line
        if ((on && first != lastSlot) || last > first) push(key);
        lastSlot = last;
    }

    /// @brief The knobs as the module reads them: each low-passed (cv_scaler.cc's coefficients).
    void controls(rings::Patch& patch, rings::PerformanceState& ps)
    {
        for (int i = 0; i < 5; ++i) smooth[i] += 0.01f * (v[pFrequency + i] - smooth[i]);
        patch.structure = std::clamp(smooth[1], 0.0f, 0.9995f);
        patch.brightness = std::clamp(smooth[2], 0.0f, 1.0f);
        patch.damping = std::clamp(smooth[3], 0.0f, 1.0f);
        patch.position = std::clamp(smooth[4], 0.0f, 1.0f);
        ps.fm = 0.0f;
        // FREQUENCY: semitone steps with hysteresis; noon is the note itself
        const float transpose = 60.0f * smooth[0];
        const float hysteresis = transpose - transposed > 0.0f ? -0.3f : 0.3f;
        transposed = static_cast<float>(static_cast<int>(transpose + hysteresis + 0.5f));
        ps.tonic = 12.0f + transposed;
        ps.note = static_cast<float>(key) + bend - 42.0f;
        ps.note = std::clamp(ps.note, 0.0f - ps.tonic, 120.0f - ps.tonic);   // Rings' table has no bounds check
        float c = v[pStructure] * static_cast<float>(rings::kNumChords - 1);
        const float ch = c - static_cast<float>(chord) > 0.0f ? -0.1f : 0.1f;
        chord = std::clamp(static_cast<int>(c + ch + 0.5f), 0, rings::kNumChords - 1);
        ps.chord = chord;
        pitch = ps.tonic + ps.note;   // as a MIDI number (Rings counts as MIDI does): noon with no note is C4, 60
    }

    void render(const float* raw)
    {
        rings::Patch patch;
        rings::PerformanceState ps;
        ps.strum = false;
        const bool pitched = v[pMidiPitch] > 0.5f, strums = v[pMidiStrum] > 0.5f;
        if (!pitched) key = 60, bend = 0.0f;
        ++sinceStrum;
        bool queued = false;
        if (queueLength > 0 && sinceStrum >= strumGapBlocks) {
            if (pitched) key = queue[0];
            for (int i = 1; i < queueLength; ++i) queue[i - 1] = queue[i];
            --queueLength;
            queued = true;
            sinceStrum = 0;
        }
        controls(patch, ps);

        // the noise gate, and AUTO's ear
        float x[block];
        bool signal = false;
        for (int i = 0; i < block; ++i) {
            const float s = raw[i];
            const float error = s * s - level;
            level += error * (error > 0.0f ? 0.1f : 0.0001f);
            x[i] = s * (level <= noiseGate ? level / noiseGate : 1.0f);
            signal = signal || level > noiseGate;
        }
        hold = signal ? autoHoldBlocks : std::max(0, hold - 1);
        const int mode = std::clamp(static_cast<int>(std::lround(v[pInput])), 0, 2);
        patched = mode == 1 || (mode == 0 && hold > 0);
        if (!patched) std::fill(x, x + block, 0.0f);

        // strums: queued ones (MIDI, STRUM, STRIKE); with none of those set it finds its own
        const bool own = !strums && v[pEvery] < 0.5f;
        ps.internal_strum = own && !queued;
        ps.internal_exciter = !patched;
        ps.internal_note = !pitched;
        ps.strum = queued;

        float o[block], a[block];
        if (v[pEgg] > 0.5f) {
            strummer->Process(nullptr, block, &ps);
            synth->Process(ps, patch, raw, o, a, block);
        } else {
            strummer->Process(x, block, &ps);
            part->Process(ps, patch, x, o, a, block);
        }
        strummed = strummed || ps.strum;

        // ODD and EVEN to the two sides, by STEREO; VOLUME with an audio taper
        const float spread = 1.0f - std::clamp(v[pStereo], 0.0f, 1.0f);
        const float gain = v[pVolume] * v[pVolume];
        float l[block], r[block];
        for (int i = 0; i < block; ++i) {
            const float g = outGain + (gain - outGain) * static_cast<float>(i + 1) / static_cast<float>(block);
            const float so = std::clamp(o[i], -1.0f, 1.0f), sa = std::clamp(a[i], -1.0f, 1.0f);   // the codec clips
            l[i] = (so + sa * spread) * g;
            r[i] = (sa + so * spread) * g;
        }
        outGain = gain;
        float* made[2] = {l, r};
        float** to = made;
        int n = block;
        if (resample) {
            n = mb_resampler_process(&up, made, block, host, hostCap);
            to = host;
        }
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) {
                to[c][i] = std::clamp(to[c][i], -1.0f, 1.0f);
                if (std::fabs(to[c][i]) < 1e-20f) to[c][i] = 0.0f;
            }
        mb_fifo_push(&outFifo, to, n);
    }

    float v[paramCount];
    bool striking = false, strike = false;

    rings::Part* part = nullptr;
    rings::StringSynthPart* synth = nullptr;
    rings::Strummer* strummer = nullptr;
    std::uint16_t* reverbMemory = nullptr;
    mb_arena dspArena{}, ioArena{};

    int polyphony = -1;
    float smooth[5] = {};
    float transposed = 30.0f;
    int chord = 0;
    float level = 0.0f;
    int hold = 0;
    int key = 60;
    float bend = 0.0f;
    int queue[queueSize] = {};
    int queueLength = 0;
    int sinceStrum = 1000;
    long long lastSlot = -1;
    float outGain = 1.0f, inputGain = 1.0f;

    double rate = 48000.0, step = 1.0;
    bool resample = false;
    mb_resampler down{}, up{};
    float* input[2] = {};
    float* mid[2] = {};
    int midCap = 0;
    float* host[2] = {};
    int hostCap = 0;
    mb_fifo inFifo{{nullptr, nullptr}, 0, 0}, outFifo{{nullptr, nullptr}, 0, 0};
    int latency = 0;
    float* dry[2] = {};
    int dryCap = 1, dryAt = 0;

    float in = 0.0f, out = 0.0f, pitch = 60.0f;
    bool strummed = false, patched = false;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
