#include "Voice.hpp"
#include "ParamInfo.hpp"

#include "Fast.hpp"

#include <cmath>

namespace odyssey {

namespace {

/// The CA3080's input scaling, worked out from the board rather than chosen.
///
/// The pad in front of it is 3.3k / (1M + 3.3k), so a full-scale signal of about
/// 5 V reaches the pair as some 16 mV, against the 2Vt = 51.7 mV that sets the
/// width of the tanh. Our samples are normalised to +-1 for that same 5 V, which
/// leaves the argument as x * 5 / (304 * 0.0517) = x * 0.318. Small signals pass
/// at unity; it is the loud ones that round over.
/// The VCF control mixer's input resistors, as a weight.
///
/// On board C-II the keyboard and the envelope reach the cutoff summing amp
/// through 100K while the sample & hold reaches it through 33K, against an
/// 88.7K feedback - so at the same slider position the sample & hold has about
/// three times their authority over the cutoff. That belongs to the mixer, not
/// to the slider, which is why it is here and not in the depth.
constexpr float shCutoffWeight = 100.0f / 33.0f;

constexpr float otaDrive = 0.318f;
constexpr float otaNorm = 1.0f / otaDrive;

float noteToHz(float note) {
    return 440.0f * fast::semitones(note - 69.0f);
}

float whiteNoise(unsigned& seed) {
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<int>(seed >> 9)) / 4194304.0f - 1.0f;
}

float pinkNoise(unsigned& seed, float* s) {
    float w = whiteNoise(seed);
    s[0] = 0.99765f * s[0] + w * 0.0990460f;
    s[1] = 0.96300f * s[1] + w * 0.2965164f;
    s[2] = 0.57000f * s[2] + w * 1.0526913f;
    return (s[0] + s[1] + s[2] + w * 0.1848f) * 0.2f;
}

int idx(ModSrc s) { return static_cast<int>(s); }
int idx(ModDst d) { return static_cast<int>(d); }

}  // namespace

void Voice::init(float fsHz, std::uint8_t chan) {
    fs = fsHz;
    o1.init(fs);
    o2.init(fs);
    osub.init(fs);
    egAdsr.init(fs);
    egAr.init(fs);
    lfo.init(fs);
    filt.init(fs);
    drv.init(fs);
    isActive = false;
    held.fill(0);
    heldCount = 0;
    note = 60;
    vel = 0;
    baseHz1 = baseHz2 = noteToHz(60.0f);
    wheel = 0.0f;
    bend = 0.0f;
    noiseSeed = 0x2545f491u ^ (chan * 2654435761u);
    pinkState[0] = pinkState[1] = pinkState[2] = 0.0f;
    patchData = Patch{};
    patchData.midiChan = chan;
    patchData.vco2.tune = 0.07f;        // a touch of default detune
}

void Voice::assignPitches() {
    if (heldCount == 0) return;           // nothing held: keep the last pitch for the release

    if (patchData.duo) {
        // The Odyssey's rule: the lowest key drives VCO1, the highest VCO2. One
        // key held drives both, so a detuned patch still sounds as voiced.
        std::uint8_t lowest = held[0], highest = held[0];
        for (int i = 1; i < heldCount; i++) {
            if (held[static_cast<std::size_t>(i)] < lowest) lowest = held[static_cast<std::size_t>(i)];
            if (held[static_cast<std::size_t>(i)] > highest) highest = held[static_cast<std::size_t>(i)];
        }
        baseHz1 = noteToHz(static_cast<float>(lowest));
        baseHz2 = noteToHz(static_cast<float>(highest));
        note = lowest;                    // the filter tracks the bass key
    } else {
        // monophonic, last-note priority
        const std::uint8_t newest = held[static_cast<std::size_t>(heldCount - 1)];
        baseHz1 = baseHz2 = noteToHz(static_cast<float>(newest));
        note = newest;
    }
}

void Voice::noteOn(std::uint8_t noteIn, std::uint8_t velIn) {
    kbdEdge = true;   // a key went down: the S&H's KBD clock samples at the next control block
    int at = -1;
    for (int i = 0; i < heldCount; i++)
        if (held[static_cast<std::size_t>(i)] == noteIn) at = i;
    if (at < 0) {
        if (heldCount < heldMax) {
            held[static_cast<std::size_t>(heldCount++)] = noteIn;
        } else {
            // more keys than we track: drop the oldest, keep press order
            for (int i = 1; i < heldMax; i++)
                held[static_cast<std::size_t>(i - 1)] = held[static_cast<std::size_t>(i)];
            held[heldMax - 1] = noteIn;
        }
    }
    vel = velIn;
    assignPitches();
    isActive = true;
    egAdsr.gate(true);
    egAr.gate(true);
}

void Voice::noteOff(std::uint8_t noteIn) {
    if (!isActive) return;
    int at = -1;
    for (int i = 0; i < heldCount; i++)
        if (held[static_cast<std::size_t>(i)] == noteIn) at = i;
    if (at < 0) return;                   // not one of ours
    for (int i = at + 1; i < heldCount; i++)
        held[static_cast<std::size_t>(i - 1)] = held[static_cast<std::size_t>(i)];
    heldCount--;

    if (heldCount > 0) {
        assignPitches();                  // legato onto what is still down
        return;
    }
    egAdsr.gate(false);
    egAr.gate(false);
    // isActive clears when the amp envelope idles (checked in render).
}

void Voice::retrigger() {
    if (!isActive) return;
    egAdsr.gate(true);
    egAr.gate(true);
}

Voice::Controls Voice::updateControls(float clockPhase, bool shMidiEdge, int samples, Env& ampEnv) {
    Patch& p = patchData;
    Controls c;

    // The envelope driving the VCA is ticked per sample by the caller; keep the
    // other one in step here, since it is only read as a modulation source.
    (&ampEnv == &egAdsr ? egAr : egAdsr).advance(samples);

    // --- modulation sources -------------------------------------------------
    float src[static_cast<int>(ModSrc::count)];
    src[idx(ModSrc::adsr)] = egAdsr.value();
    src[idx(ModSrc::ar)]   = egAr.value();
    // synced, one cycle lasts the division's pulses of the MIDI clock, read off its position
    const float lfoVal = (p.lfo.sync == LfoSync::midi)
                           ? lfo.advanceSynced(clockPhase / static_cast<float>(divisionPulses[p.lfo.div % divisionCount]), p.lfo.wave)
                           : lfo.advance(p.lfo.rateHz, samples, p.lfo.wave);
    src[idx(ModSrc::lfo)]   = lfoVal;
    src[idx(ModSrc::lfoSq)] = lfo.phase() < 0.5f ? 1.0f : -1.0f;
    src[idx(ModSrc::kbd)]   = (static_cast<float>(note) - 60.0f) / 36.0f;
    src[idx(ModSrc::velo)]  = static_cast<float>(vel) / 127.0f;
    src[idx(ModSrc::wheel)] = wheel;
    // The S&H mixer: VCO1 (its saw or its square) and the noise generator, as on the
    // Odyssey's panel, and the SOURCE switch's modulation source. An LFO set to the S&H wave
    // has nothing of its own to give, so as a source it is read as a triangle.
    const float sourceValue = (p.sh.source == ModSrc::lfo && p.lfo.wave == LfoWave::sampleHold)
                                ? 4.0f * std::fabs(lfo.phase() - 0.5f) - 1.0f
                                : src[idx(p.sh.source)];
    const float vco1Value = p.sh.vco1Square ? o1.pulseOut() : o1.sawOut();
    const float noiseValue = p.noisePink ? pinkNoise(shNoiseSeed, shPink) : whiteNoise(shNoiseSeed);
    const float shInSrc = p.sh.modLevel * sourceValue + p.sh.vco1Level * vco1Value + p.sh.noiseLevel * noiseValue;
    const bool lfoWrapped = lfo.phase() < lfo.prevPhase();
    const bool edge = p.sh.clock == ShClock::midi ? shMidiEdge : p.sh.clock == ShClock::kbd ? kbdEdge : lfoWrapped;
    kbdEdge = false;
    // The lag runs at the control rate, which is plenty for a slew measured in
    // tens of milliseconds and up.
    const float lagSeconds = p.sh.lag * p.sh.lag * 0.5f;   // 0 to half a second
    const float controlRate = fs / static_cast<float>(controlBlock);
    const float lagCoef = lagSeconds < 1e-4f
                            ? 1.0f
                            : 1.0f - fast::exp(-1.0f / (lagSeconds * controlRate));
    src[idx(ModSrc::sh)] = lfo.sampleHold(shInSrc, edge, lagCoef);
    if (p.lfo.wave == LfoWave::sampleHold)   // the LFO's S&H wave: the held value, stepping at the LFO's rate
        src[idx(ModSrc::lfo)] = src[idx(ModSrc::sh)];
    lastLfo = src[idx(ModSrc::lfo)];
    lastSh = src[idx(ModSrc::sh)];

    // --- sum the mod matrix per destination --------------------------------
    float dst[static_cast<int>(ModDst::count)] = {0};
    for (const ModSlot& m : p.mods) {
        if (m.depth == 0.0f) continue;
        float amount = m.depth * src[idx(m.src)];
        if (m.dst == ModDst::cutoff && m.src == ModSrc::sh) amount *= shCutoffWeight;
        dst[idx(m.dst)] += amount;
    }

    // --- pitch --------------------------------------------------------------
    const float semi1 = bend + p.vco1.tune + p.vco1.octave * 12.0f + dst[idx(ModDst::vco1Pitch)] * 12.0f;
    const float semi2 = bend + p.vco2.tune + p.vco2.octave * 12.0f + dst[idx(ModDst::vco2Pitch)] * 12.0f;
    float hz1 = baseHz1 * fast::semitones(semi1);
    float hz2 = baseHz2 * fast::semitones(semi2);
    if (p.vco2.lfoMode) hz2 *= 0.01f;
    const float subHz = hz1 * fast::exp2(static_cast<float>(p.sub.octave));

    const float invFs = 1.0f / fs;
    c.inc1 = hz1 * invFs;
    c.inc2 = hz2 * invFs;
    c.incSub = subHz * invFs;
    c.pw1 = p.vco1.pw + dst[idx(ModDst::vco1Pwm)] * 0.45f;
    c.pw2 = p.vco2.pw + dst[idx(ModDst::vco2Pwm)] * 0.45f;
    c.vcaDepth = dst[idx(ModDst::vca)];
    c.lfoPitchMode = p.vco2.lfoMode;

    // --- filter -------------------------------------------------------------
    const float kbdTrk = fast::semitones(p.filter.kbdTrack * (static_cast<float>(note) - 60.0f));
    const float cutoff = p.filter.cutoff * kbdTrk * fast::exp2(dst[idx(ModDst::cutoff)] * 4.0f);
    filt.setCoeffs(cutoff, p.filter.reso, p.filter.hpf, p.filter.type);
    return c;
}

void Voice::renderBlock(float* out, int frames, float clockPhase, bool shMidiEdge) {
    Patch& p = patchData;
    if (!isActive) {
        for (int i = 0; i < frames; i++) out[i] = 0.0f;
        return;
    }

    // the envelope rates only change when the patch does, so they are set once
    // per block rather than per sample
    egAdsr.configure(p.adsr);
    egAr.configure(p.ar);
    Env& ampEnv = p.vcaAdsr ? egAdsr : egAr;

    for (int base = 0; base < frames; base += controlBlock) {
        const int n = frames - base < controlBlock ? frames - base : controlBlock;
        const Controls c = updateControls(clockPhase, shMidiEdge && base == 0, n, ampEnv);
        shMidiEdge = false;

        for (int i = 0; i < n; i++) {
            const float amp = ampEnv.tick() * (1.0f + c.vcaDepth);

            const float s1 = o1.render(c.inc1, p.vco1.wave, p.vco1.mix, c.pw1);
            const float s2 = o2.render(c.inc2, p.vco2.wave, p.vco2.mix, c.pw2);
            if (p.vco2.sync) o2.syncFrom(o1);
            const float ssub = osub.square(c.incSub);
            const float nz = p.noisePink ? pinkNoise(noiseSeed, pinkState) : whiteNoise(noiseSeed);

            // The ring modulator is the two VCOs' square outputs through a CMOS
            // gate, not a multiplier across the selected waveforms. XOR of two
            // logic levels is the product of two +-1 squares, so that is what this
            // is - and it is why the Odyssey's ring mod is clangorous rather than
            // smooth, and why it works the same whatever the waveform switches say.
            const float ring = o1.pulseOut() * o2.pulseOut();

            const float mixed = s1 * p.mixVco1 + s2 * p.mixVco2 + ssub * p.sub.level
                              + nz * p.noiseLevel + ring * p.ringLevel;

            // The VCA is a CA3080 operational transconductance amplifier, and its
            // output current is Iabc * tanh(Vd / 2Vt): the control sets the gain,
            // while the audio goes through the long-tailed pair's tanh on the way
            // in. So the shaping happens before the gain, not after it - a quiet
            // note is shaped the same as a loud one, because the input stage sees
            // the filter's output whatever the envelope is doing.
            //
            // On the board the input is padded hard before the OTA (a 1M series
            // into a 3.3k shunt), which keeps a single oscillator near the linear
            // part of the curve. It only starts to bite when the mixer is carrying
            // several sources at once - which is exactly when an Odyssey stops
            // getting louder and starts getting thick.
            const float v = fast::tanh(filt.process(mixed) * otaDrive) * otaNorm;
            out[base + i] = drv.process(v * (amp > 0.0f ? amp : 0.0f), p.drive);
        }
    }

    // the voice frees itself once the envelope driving the VCA has idled
    if (ampEnv.stage() == EnvStage::idle) isActive = false;
}

}  // namespace odyssey
