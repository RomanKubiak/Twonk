#include "Mixer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gmix {

namespace {
constexpr float twoPi = 6.28318530718f;
constexpr int compStep = 16;   ///< samples between the compressor's gain computations

void normalise(Biquad& q, float b0, float b1, float b2, float a0, float a1, float a2)
{
    q.b0 = b0 / a0; q.b1 = b1 / a0; q.b2 = b2 / a0; q.a1 = a1 / a0; q.a2 = a2 / a0;
}
float clampHz(float fs, float hz) { return std::min(hz, fs * 0.45f); }
}  // namespace

// --- Biquad (RBJ cookbook) -----------------------------------------------------------------

void Biquad::lowShelf(float fs, float hz, float db)
{
    const float A = std::pow(10.0f, db / 40.0f), w = twoPi * clampHz(fs, hz) / fs;
    const float c = std::cos(w), s = std::sin(w), alpha = s / 2.0f * std::sqrt(2.0f), k = 2.0f * std::sqrt(A) * alpha;
    normalise(*this, A * ((A + 1) - (A - 1) * c + k), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - k),
              (A + 1) + (A - 1) * c + k, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - k);
}

void Biquad::highShelf(float fs, float hz, float db)
{
    const float A = std::pow(10.0f, db / 40.0f), w = twoPi * clampHz(fs, hz) / fs;
    const float c = std::cos(w), s = std::sin(w), alpha = s / 2.0f * std::sqrt(2.0f), k = 2.0f * std::sqrt(A) * alpha;
    normalise(*this, A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k),
              (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k);
}

void Biquad::peak(float fs, float hz, float db, float q)
{
    const float A = std::pow(10.0f, db / 40.0f), w = twoPi * clampHz(fs, hz) / fs;
    const float c = std::cos(w), alpha = std::sin(w) / (2.0f * q);
    normalise(*this, 1 + alpha * A, -2 * c, 1 - alpha * A, 1 + alpha / A, -2 * c, 1 - alpha / A);
}

void Biquad::lowpass(float fs, float hz)
{
    const float w = twoPi * clampHz(fs, hz) / fs, c = std::cos(w), alpha = std::sin(w) / (2.0f * 0.7071f);
    normalise(*this, (1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha);
}

// --- Compressor ----------------------------------------------------------------------------

void Compressor::set(float fs, float thresholdDb, float ratioIn, float attackMs, float releaseMs, float makeupDb)
{
    threshold = thresholdDb;
    ratio = std::max(1.0f, ratioIn);
    makeup = std::pow(10.0f, makeupDb * 0.05f);
    // the gain is worked out every compStep samples, so the time constants count in those steps
    const float stepRate = fs / compStep;
    attack = 1.0f - std::exp(-1.0f / (stepRate * attackMs * 0.001f));
    release = 1.0f - std::exp(-1.0f / (stepRate * releaseMs * 0.001f));
}

float Compressor::gainFor(float level)
{
    const float db = 20.0f * std::log10(level + 1e-9f);
    const float over = db - threshold, slope = 1.0f / ratio - 1.0f;
    float target = 0.0f;   // the reduction wanted, dB
    if (over >= 3.0f) target = slope * over;
    else if (over > -3.0f) target = slope * (over + 3.0f) * (over + 3.0f) / 12.0f;   // 6 dB soft knee
    env += (target < env ? attack : release) * (target - env);
    return std::pow(10.0f, env * 0.05f) * makeup;
}

// --- Delay ---------------------------------------------------------------------------------

void Delay::init(float fsIn, float* left, float* right, std::size_t frames)
{
    fs = fsIn;
    lineL = left;
    lineR = right;
    length = (left && right) ? frames : 0;
    write = 0;
    readL = readR = targetL = targetR = 1.0f;
    feedback = 0.0f;
    pingPong = false;
    if (length) {
        std::memset(lineL, 0, length * sizeof(float));
        std::memset(lineR, 0, length * sizeof(float));
    }
    dampL.lowpass(fs, 6000.0f);
    dampR.lowpass(fs, 6000.0f);
}

void Delay::set(float timeLms, float timeRms, float fb, float dampHz, bool pp)
{
    const float longest = length > 4 ? static_cast<float>(length - 4) : 1.0f;
    targetL = std::clamp(timeLms * 0.001f * fs, 1.0f, longest);
    targetR = std::clamp(timeRms * 0.001f * fs, 1.0f, longest);
    feedback = fb;
    pingPong = pp;
    dampL.lowpass(fs, dampHz);
    dampR.lowpass(fs, dampHz);
}

float Delay::tap(const float* line, float d) const
{
    float at = static_cast<float>(write) - d;
    if (at < 0.0f) at += static_cast<float>(length);
    const std::size_t i = static_cast<std::size_t>(at);
    const float f = at - static_cast<float>(i);
    const std::size_t j = i + 1 >= length ? 0 : i + 1;
    return line[i] + f * (line[j] - line[i]);
}

void Delay::process(float inL, float inR, float& outL, float& outR)
{
    if (!length) { outL = outR = 0.0f; return; }
    // a time change glides (about 20 ms) rather than jumping: a tape's pitch bend, not a click
    readL += 0.001f * (targetL - readL);
    readR += 0.001f * (targetR - readR);
    outL = tap(lineL, readL);
    outR = tap(lineR, readR);
    const float backL = dampL.process(outL) * feedback, backR = dampR.process(outR) * feedback;
    float wl, wr;
    if (pingPong) { wl = (inL + inR) * 0.5f + backR; wr = backL; }   // in on the left, then across and back
    else { wl = inL + backL; wr = inR + backR; }
    lineL[write] = std::clamp(wl, -4.0f, 4.0f);
    lineR[write] = std::clamp(wr, -4.0f, 4.0f);
    write = write + 1 >= length ? 0 : write + 1;
}

// --- Reverb --------------------------------------------------------------------------------

namespace {
constexpr int baseLength[Reverb::lines] = {2473, 2767, 3217, 3557, 3907, 4127, 4639, 5101};   // primes, at 48 kHz
}

void Reverb::init(float fsIn)
{
    fs = fsIn;
    std::memset(mem, 0, sizeof mem);
    std::memset(pre, 0, sizeof pre);
    pos.fill(0);
    prePos = 0;
    set(0.8f, 2.5f, 7000.0f, 12.0f, 1.0f);
}

void Reverb::set(float size, float decaySeconds, float dampHz, float predelayMs, float w)
{
    for (int i = 0; i < lines; ++i) {
        length[i] = std::clamp(static_cast<int>(baseLength[i] * size * fs / 48000.0f), 64, maxLine);
        if (pos[i] >= length[i]) pos[i] = 0;
        // each pass round line i loses what makes 60 dB in decaySeconds
        gain[i] = std::pow(10.0f, -3.0f * static_cast<float>(length[i]) / (fs * std::max(0.05f, decaySeconds)));
        damp[i].lowpass(fs, dampHz);
    }
    predelay = std::clamp(static_cast<int>(predelayMs * 0.001f * fs), 0, maxPredelay - 1);
    width = w;
}

void Reverb::process(float inL, float inR, float& outL, float& outR)
{
    // predelay, on the mid signal and the side separately would be the same: both go through it
    float l = inL, r = inR;
    if (predelay > 0) {
        const float mid = pre[prePos];
        pre[prePos] = 0.5f * (inL + inR);
        prePos = prePos + 1 >= predelay ? 0 : prePos + 1;
        const float side = 0.5f * (inL - inR);
        l = mid + side;
        r = mid - side;
    }
    float o[lines];
    float sum = 0.0f;
    for (int i = 0; i < lines; ++i) { o[i] = mem[i][pos[i]]; sum += o[i]; }
    sum *= 2.0f / lines;   // Householder: x - 2/N * sum(x), lossless
    float evenSum = 0.0f, oddSum = 0.0f;
    for (int i = 0; i < lines; ++i) {
        const float v = damp[i].process(o[i] - sum) * gain[i] + ((i & 1) ? r : l) * 0.25f;
        mem[i][pos[i]] = v;
        pos[i] = pos[i] + 1 >= length[i] ? 0 : pos[i] + 1;
        if (i & 1) oddSum += o[i]; else evenSum += o[i];
    }
    const float wl = evenSum * 0.5f, wr = oddSum * 0.5f;
    const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * width;
    outL = mid + side;
    outR = mid - side;
}

// --- Mixer ---------------------------------------------------------------------------------

void Mixer::init(float fsIn, float* delayL, float* delayR, std::size_t delayFrames)
{
    fs = fsIn;
    delay.init(fs, delayL, delayR, delayFrames);
    reverb.init(fs);
    for (int ch = 0; ch < stripCount; ++ch) {
        for (int p = 0; p < inputParamCount; ++p)
            inRaw[ch][p] = static_cast<std::uint16_t>(toRaw(inputParams[p], stripDefault(ch, static_cast<std::uint8_t>(p))));
        channels[ch] = Channel{};
        refreshChannel(ch);
        Channel& c = channels[ch];
        c.gainNow = c.gain; c.panLNow = c.panL; c.panRNow = c.panR; c.sendNow = c.send;
    }
    for (int p = 0; p < delayParamCount; ++p) delayRaw[p] = static_cast<std::uint16_t>(toRaw(delayParams[p], delayParams[p].def));
    for (int p = 0; p < reverbParamCount; ++p) reverbRaw[p] = static_cast<std::uint16_t>(toRaw(reverbParams[p], reverbParams[p].def));
    for (int p = 0; p < masterParamCount; ++p) masterRaw[p] = static_cast<std::uint16_t>(toRaw(masterParams[p], masterParams[p].def));
    for (int o = 0; o < outputCount; ++o) {
        outRaw[o][outSource] = static_cast<std::uint16_t>(toRaw(outputParams[outSource], defaultSource[o]));
        outRaw[o][outGain] = static_cast<std::uint16_t>(toRaw(outputParams[outGain], outputParams[outGain].def));
        refreshBus(static_cast<std::uint8_t>(targetOutput + o));
    }
    refreshBus(targetDelay);
    refreshBus(targetReverb);
    refreshBus(targetMaster);
    for (auto& p : inPeak) p.store(0.0f);
    for (auto& p : outPeak) p.store(0.0f);
    head.store(0);
    tail.store(0);
}

bool Mixer::post(std::uint8_t target, std::uint8_t index, int rawValue)
{
    const std::uint32_t h = head.load(std::memory_order_relaxed);
    if (h - tail.load(std::memory_order_acquire) >= queueSize) return false;
    queue[h % queueSize] = Change{target, index, static_cast<std::uint16_t>(std::clamp(rawValue, 0, rawMax))};
    head.store(h + 1, std::memory_order_release);
    return true;
}

int Mixer::raw(std::uint8_t target, std::uint8_t index) const
{
    if (!spec(target, index)) return 0;
    if (target < targetInput + stripCount) return inRaw[target][index];
    if (target == targetDelay) return delayRaw[index];
    if (target == targetReverb) return reverbRaw[index];
    if (target == targetMaster) return masterRaw[index];
    return outRaw[target - targetOutput][index];
}

void Mixer::apply(std::uint8_t target, std::uint8_t index, int rawValue)
{
    if (!spec(target, index)) return;
    const auto v = static_cast<std::uint16_t>(std::clamp(rawValue, 0, rawMax));
    if (target < targetInput + stripCount) { inRaw[target][index] = v; refreshChannel(target); return; }
    if (target == targetDelay) delayRaw[index] = v;
    else if (target == targetReverb) reverbRaw[index] = v;
    else if (target == targetMaster) masterRaw[index] = v;
    else outRaw[target - targetOutput][index] = v;
    refreshBus(target);
}

void Mixer::refreshChannel(int ch)
{
    Channel& c = channels[ch];
    const auto& r = inRaw[ch];
    const auto val = [&](InputParam p) { return toValue(inputParams[p], r[p]); };
    c.gain = dbToGain(val(inGain));
    const float pan = val(inPan), angle = (pan + 1.0f) * 0.25f * 3.14159265f;   // constant power
    c.panL = std::cos(angle);
    c.panR = std::sin(angle);
    c.mute = val(inMute) > 0.5f;
    c.solo = val(inSolo) > 0.5f;
    c.invert = val(inInvert) > 0.5f;
    c.eqOn = val(inEqOn) > 0.5f;
    c.compOn = val(inCompOn) > 0.5f;
    c.pre = val(inSendsPre) > 0.5f;
    c.low.lowShelf(fs, val(inLowFreq), val(inLowGain));
    c.mid.peak(fs, val(inMidFreq), val(inMidGain), val(inMidQ));
    c.high.highShelf(fs, val(inHighFreq), val(inHighGain));
    c.comp.set(fs, val(inThreshold), val(inRatio), val(inAttack), val(inRelease), val(inMakeup));
    c.send = {dbToGain(val(inSendDelay)), dbToGain(val(inSendReverb)), dbToGain(val(inSendAux1)), dbToGain(val(inSendAux2))};
    anySolo = false;
    for (const Channel& k : channels) anySolo = anySolo || k.solo;
}

void Mixer::refreshBus(std::uint8_t target)
{
    if (target == targetDelay) {
        const auto v = [&](DelayParam p) { return toValue(delayParams[p], delayRaw[p]); };
        delay.set(v(dlTimeL), v(dlTimeR), v(dlFeedback), v(dlDamp), v(dlPingPong) > 0.5f);
        delayReturn = dbToGain(v(dlReturn));
        delayToReverb = dbToGain(v(dlToReverb));
    } else if (target == targetReverb) {
        const auto v = [&](ReverbParam p) { return toValue(reverbParams[p], reverbRaw[p]); };
        reverb.set(v(rvSize), v(rvDecay), v(rvDamp), v(rvPredelay), v(rvWidth));
        reverbReturn = dbToGain(v(rvReturn));
    } else if (target == targetMaster) {
        mainGain = dbToGain(toValue(masterParams[msGain], masterRaw[msGain]));
        aux1Gain = dbToGain(toValue(masterParams[msAux1], masterRaw[msAux1]));
        aux2Gain = dbToGain(toValue(masterParams[msAux2], masterRaw[msAux2]));
    } else if (target >= targetOutput && target < targetOutput + outputCount) {
        const int o = target - targetOutput;
        outSourceOf[o] = static_cast<std::uint8_t>(toValue(outputParams[outSource], outRaw[o][outSource]));
        outGainOf[o] = dbToGain(toValue(outputParams[outGain], outRaw[o][outGain]));
    }
}

void Mixer::process(const float* const* in, float* const* out, int frames)
{
    frames = std::clamp(frames, 0, maxBlock);
    // what the MIDI loop sent since the last block
    for (std::uint32_t t = tail.load(std::memory_order_relaxed); t != head.load(std::memory_order_acquire); ++t) {
        const Change& c = queue[t % queueSize];
        apply(c.target, c.index, c.raw);
        tail.store(t + 1, std::memory_order_release);
    }
    for (auto& b : bus) std::fill(b, b + frames, 0.0f);
    const float ramp = frames > 0 ? 1.0f / static_cast<float>(frames) : 0.0f;

    for (int ch = 0; ch < stripCount; ++ch) {
        Channel& c = channels[ch];
        const float* x = in[ch];
        float* d = direct[ch];
        float peak = 0.0f;
        // insert: invert, EQ, compressor
        for (int i = 0; i < frames; ++i) {
            const float a = std::fabs(x[i]);
            peak = a > peak ? a : peak;
            float v = c.invert ? -x[i] : x[i];
            if (c.eqOn) v = c.high.process(c.mid.process(c.low.process(v)));
            d[i] = v;
        }
        if (c.compOn) {
            for (int s = 0; s < frames; s += compStep) {
                const int n = std::min(compStep, frames - s);
                float level = 0.0f;
                for (int i = s; i < s + n; ++i) level = std::max(level, std::fabs(d[i]));
                const float g = c.comp.gainFor(level);
                for (int i = s; i < s + n; ++i) d[i] *= g;
            }
        } else {
            c.comp.env = 0.0f;
        }
        float prev = inPeak[ch].load(std::memory_order_relaxed);
        if (peak > prev) inPeak[ch].store(peak, std::memory_order_relaxed);

        // fader, pan, sends: each glides from where it was to where it is set over the block
        const bool audible = !c.mute && (!anySolo || c.solo);
        const float gainTo = audible ? c.gain : 0.0f;
        const float gStep = (gainTo - c.gainNow) * ramp, lStep = (c.panL - c.panLNow) * ramp, rStep = (c.panR - c.panRNow) * ramp;
        std::array<float, sendCount> sTo{}, sStep{};
        for (int s = 0; s < sendCount; ++s) {
            sTo[s] = c.pre ? (c.mute ? 0.0f : c.send[s]) : c.send[s] * gainTo;
            sStep[s] = (sTo[s] - c.sendNow[s]) * ramp;
        }
        float g = c.gainNow, pl = c.panLNow, pr = c.panRNow;
        std::array<float, sendCount> sn = c.sendNow;
        float* p = post_[ch];
        for (int i = 0; i < frames; ++i) {
            g += gStep; pl += lStep; pr += rStep;
            for (int s = 0; s < sendCount; ++s) sn[s] += sStep[s];
            const float v = d[i] * g;
            p[i] = v;
            bus[0][i] += v * pl;
            bus[1][i] += v * pr;
            bus[2][i] += d[i] * sn[2];                 // aux 1, mono
            bus[3][i] += d[i] * sn[3];                 // aux 2, mono
            bus[4][i] += d[i] * sn[0] * pl;            // delay in, panned
            bus[5][i] += d[i] * sn[0] * pr;
            bus[6][i] += d[i] * sn[1] * pl;            // reverb in, panned
            bus[7][i] += d[i] * sn[1] * pr;
        }
        c.gainNow = gainTo; c.panLNow = c.panL; c.panRNow = c.panR; c.sendNow = sTo;
    }

    // the effects, their returns into the main mix
    for (int i = 0; i < frames; ++i) {
        float dl, dr, rl, rr;
        delay.process(bus[4][i], bus[5][i], dl, dr);
        reverb.process(bus[6][i] + dl * delayToReverb, bus[7][i] + dr * delayToReverb, rl, rr);
        bus[4][i] = dl; bus[5][i] = dr; bus[6][i] = rl; bus[7][i] = rr;
        bus[0][i] = (bus[0][i] + dl * delayReturn + rl * reverbReturn) * mainGain;
        bus[1][i] = (bus[1][i] + dr * delayReturn + rr * reverbReturn) * mainGain;
        bus[2][i] *= aux1Gain;
        bus[3][i] *= aux2Gain;
    }

    // the outputs
    for (int o = 0; o < outputCount; ++o) {
        const int src = outSourceOf[o];
        const float* from = nullptr;
        if (src >= srcMainL && src <= srcReverbR) from = bus[src - srcMainL];
        else if (src >= srcRaw && src < srcRaw + stripCount) from = in[src - srcRaw];
        else if (src >= srcDirect && src < srcDirect + stripCount) from = direct[src - srcDirect];
        else if (src >= srcPost && src < srcPost + stripCount) from = post_[src - srcPost];
        float* y = out[o];
        float peak = 0.0f;
        if (!from) { std::fill(y, y + frames, 0.0f); }
        else {
            const float k = outGainOf[o];
            for (int i = 0; i < frames; ++i) {
                y[i] = from[i] * k;
                const float a = std::fabs(y[i]);
                peak = a > peak ? a : peak;
            }
        }
        if (peak > outPeak[o].load(std::memory_order_relaxed)) outPeak[o].store(peak, std::memory_order_relaxed);
    }
}

}  // namespace gmix
