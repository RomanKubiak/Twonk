#include "Voice.hpp"

#include "Fast.hpp"

#include <cmath>

namespace odyssey {

namespace {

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
    note = 60;
    vel = 0;
    baseHz = noteToHz(60.0f);
    wheel = 0.0f;
    bend = 0.0f;
    noiseSeed = 0x2545f491u ^ (chan * 2654435761u);
    pinkState[0] = pinkState[1] = pinkState[2] = 0.0f;
    patchData = Patch{};
    patchData.midiChan = chan;
    patchData.vco2.tune = 0.07f;        // a touch of default detune
}

void Voice::noteOn(std::uint8_t noteIn, std::uint8_t velIn) {
    note = noteIn;
    vel = velIn;
    baseHz = noteToHz(static_cast<float>(noteIn));
    isActive = true;
    egAdsr.gate(true);
    egAr.gate(true);
}

void Voice::noteOff(std::uint8_t noteIn) {
    if (!isActive || noteIn != note) return;
    egAdsr.gate(false);
    egAr.gate(false);
    // isActive clears when the amp envelope idles (checked in render).
}

void Voice::retrigger() {
    if (!isActive) return;
    egAdsr.gate(true);
    egAr.gate(true);
}

float Voice::render(float clockPhase, bool shMidiEdge) {
    Patch& p = patchData;
    if (!isActive) return 0.0f;

    // --- modulation sources -------------------------------------------------
    float src[static_cast<int>(ModSrc::count)];
    src[idx(ModSrc::adsr)] = egAdsr.adsr(p.adsr);
    src[idx(ModSrc::ar)]   = egAr.ar(p.ar);
    float lfoVal = (p.lfo.sync == LfoSync::midi)
                     ? lfo.renderSynced(clockPhase * (p.lfo.div + 1), p.lfo.wave)
                     : lfo.render(p.lfo.rateHz, p.lfo.wave);
    src[idx(ModSrc::lfo)]   = lfoVal;
    src[idx(ModSrc::lfoSq)] = lfo.phase() < 0.5f ? 1.0f : -1.0f;
    src[idx(ModSrc::kbd)]   = (static_cast<float>(note) - 60.0f) / 36.0f;
    src[idx(ModSrc::velo)]  = static_cast<float>(vel) / 127.0f;
    src[idx(ModSrc::wheel)] = wheel;
    float shInSrc = src[idx(p.sh.source)];
    bool lfoWrapped = lfo.phase() < lfo.prevPhase();
    bool edge = (p.sh.clock == ShClock::midi) ? shMidiEdge : lfoWrapped;
    src[idx(ModSrc::sh)] = lfo.sampleHold(shInSrc, edge);

    // --- sum the mod matrix per destination --------------------------------
    float dst[static_cast<int>(ModDst::count)] = {0};
    for (const ModSlot& m : p.mods)
        if (m.depth != 0.0f)
            dst[idx(m.dst)] += m.depth * src[idx(m.src)];

    // --- oscillators --------------------------------------------------------
    float semi1 = bend + p.vco1.tune + p.vco1.octave * 12.0f + dst[idx(ModDst::vco1Pitch)] * 12.0f;
    float semi2 = bend + p.vco2.tune + p.vco2.octave * 12.0f + dst[idx(ModDst::vco2Pitch)] * 12.0f;
    float hz1 = baseHz * fast::semitones(semi1);
    float hz2 = baseHz * fast::semitones(semi2);
    if (p.vco2.lfoMode) hz2 *= 0.01f;

    float pw1 = p.vco1.pw + dst[idx(ModDst::vco1Pwm)] * 0.45f;
    float pw2 = p.vco2.pw + dst[idx(ModDst::vco2Pwm)] * 0.45f;

    float s1 = o1.render(hz1, p.vco1.wave, p.vco1.mix, pw1);
    float s2 = o2.render(hz2, p.vco2.wave, p.vco2.mix, pw2);
    if (p.vco2.sync) o2.syncFrom(o1);

    // sub: square paired to VCO1 (same pitch mod), -1 or -2 octaves
    float subHz = hz1 * fast::exp2(static_cast<float>(p.sub.octave));
    float ssub = osub.square(subHz);

    float nz = p.noisePink ? pinkNoise(noiseSeed, pinkState) : whiteNoise(noiseSeed);
    float ring = s1 * s2;

    // --- audio mixer into the filter ---------------------------------------
    float mixed = s1 * p.mixVco1 + s2 * p.mixVco2 + ssub * p.sub.level
                + nz * p.noiseLevel + ring * p.ringLevel;

    // --- filter -------------------------------------------------------------
    float kbdTrk = fast::semitones(p.filter.kbdTrack * (static_cast<float>(note) - 60.0f));
    float cutoff = p.filter.cutoff * kbdTrk * fast::exp2(dst[idx(ModDst::cutoff)] * 4.0f);
    float out = filt.process(mixed, cutoff, p.filter.reso, p.filter.hpf);

    // --- VCA ----------------------------------------------------------------
    float amp = p.vcaAdsr ? src[idx(ModSrc::adsr)] : src[idx(ModSrc::ar)];
    amp *= (1.0f + dst[idx(ModDst::vca)]);
    if (amp < 0.0f) amp = 0.0f;
    out *= amp;

    EnvStage ampStage = p.vcaAdsr ? egAdsr.stage() : egAr.stage();
    if (ampStage == EnvStage::idle) isActive = false;

    return drv.process(out, p.drive);
}

}  // namespace odyssey
