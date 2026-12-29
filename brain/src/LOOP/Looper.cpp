#include "Looper.hpp"

#include <algorithm>
#include <cmath>

/// @file Looper.cpp
/// @brief The tapes, the racks and the cassette: see Looper.hpp.

const char* Looper::sourceName(int s)
{
    static constexpr const char* names[] = {"INPUT", "INPUT L", "INPUT R", "OUTPUT"};
    return s >= 0 && s < static_cast<int>(Source::count) ? names[s] : "?";
}

void Looper::Loop::computePeaks()
{
    const std::size_t n = (frames() + peakFrames - 1) / peakFrames;
    peaks.assign(n, 0.0f);
    for (std::size_t i = 0; i < frames(); ++i) {
        const float v = std::max(std::fabs(left[i]), std::fabs(right[i]));
        float& p = peaks[i / peakFrames];
        p = std::max(p, v);
    }
}

void Looper::Tape::prepare(std::size_t frames)
{
    left.assign(frames, 0.0f);
    right.assign(frames, 0.0f);
    peaks.assign(frames / peakFrames, 0.0f);
    peakHold = 0.0f;
}

void Looper::Tape::put(std::uint64_t at, float l, float r, bool peakDone)
{
    const std::size_t k = static_cast<std::size_t>(at % left.size());
    left[k] = l;
    right[k] = r;
    peakHold = std::max(peakHold, std::max(std::fabs(l), std::fabs(r)));
    if (peakDone) {
        peaks[static_cast<std::size_t>((at / peakFrames) % peaks.size())] = peakHold;
        peakHold = 0.0f;
    }
}

void Looper::prepare(unsigned int rate)
{
    if (rate == 0 || rate == sampleRate)
        return;
    sampleRate = rate;
    scratchLeft.assign(8192, 0.0f);
    scratchRight.assign(8192, 0.0f);
    const std::size_t frames = static_cast<std::size_t>(rate) * ringSeconds;
    inputTape.prepare(frames);
    outputTape.prepare(frames);
    dryTape.prepare(frames);
    written.store(0);
}

void Looper::capture(const float* inLeft, const float* inRight, const float* dryLeft, const float* dryRight, const float* mix, unsigned int frames,
                     unsigned int channels)
{
    if (inputTape.left.empty())
        return;
    std::uint64_t at = written.load(std::memory_order_relaxed);
    const Source s = static_cast<Source>(source.load(std::memory_order_relaxed));
    const unsigned int right = channels > 1 ? 1 : 0;
    for (unsigned int i = 0; i < frames; ++i, ++at) {
        const float inL = inLeft ? inLeft[i] : 0.0f, inR = inRight ? inRight[i] : 0.0f;
        const float dL = dryLeft ? dryLeft[i] : inL, dR = dryRight ? dryRight[i] : inR;
        const bool peakDone = (at + 1) % peakFrames == 0;
        switch (s) {
            case Source::inputLeft: inputTape.put(at, inL, inL, peakDone), dryTape.put(at, dL, dL, peakDone); break;
            case Source::inputRight: inputTape.put(at, inR, inR, peakDone), dryTape.put(at, dR, dR, peakDone); break;
            default: inputTape.put(at, inL, inR, peakDone), dryTape.put(at, dL, dR, peakDone); break;   // the output source still keeps the input
        }
        outputTape.put(at, mix ? mix[i * channels] : 0.0f, mix ? mix[i * channels + right] : 0.0f, peakDone);
    }
    written.store(at, std::memory_order_release);
}

namespace {

/// @brief The tape's own presets: from a fresh one to one left on a dashboard all summer.
constexpr Looper::TapePreset tapePresets[Looper::tapePresetCount] = {
    {"FRESH C60", 0.15f, 0.15f, 0.15f, 0.40f, 0.10f, 0.00f},
    {"HOME C90", 0.35f, 0.30f, 0.40f, 0.35f, 0.25f, 0.10f},
    {"WALKMAN", 0.70f, 0.60f, 0.50f, 0.30f, 0.30f, 0.30f},
    {"WORN OUT", 0.90f, 0.80f, 0.90f, 0.60f, 0.60f, 0.70f},
};

inline float tapeNoise(std::uint32_t& state)   ///< white, -1..1
{
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<std::int32_t>(state)) * (1.0f / 2147483648.0f);
}

/// @brief tanh-like saturation, unity slope at 0.
/// @param x the sample. @param k the drive.
inline float softSat(float x, float k)
{
    const float y = k * x;
    const float a = std::fabs(y);
    const float t = y * (27.0f + y * y) / (27.0f + 9.0f * y * y);   // tanh, Pade, to |y| ~ 3
    return (a < 3.0f ? t : (y > 0.0f ? 1.0f : -1.0f)) / k;
}

/// @brief RBJ biquad: peaking (gainDb != 0) or low-pass (q only), into five coefficients.
void biquad(float* c, double rate, double hz, double q, double gainDb, bool peak)
{
    const double w = 2.0 * 3.14159265358979 * hz / rate, cw = std::cos(w), sw = std::sin(w), alpha = sw / (2.0 * q);
    double b0, b1, b2, a0, a1, a2;
    if (peak) {
        const double A = std::pow(10.0, gainDb / 40.0);
        b0 = 1 + alpha * A, b1 = -2 * cw, b2 = 1 - alpha * A, a0 = 1 + alpha / A, a1 = -2 * cw, a2 = 1 - alpha / A;
    } else {
        b0 = (1 - cw) / 2, b1 = 1 - cw, b2 = (1 - cw) / 2, a0 = 1 + alpha, a1 = -2 * cw, a2 = 1 - alpha;
    }
    c[0] = static_cast<float>(b0 / a0), c[1] = static_cast<float>(b1 / a0), c[2] = static_cast<float>(b2 / a0);
    c[3] = static_cast<float>(a1 / a0), c[4] = static_cast<float>(a2 / a0);
}

/// @brief One sample through a biquad, transposed direct form II.
/// @param c coefficients b0 b1 b2 a1 a2 (normalised). @param z its two state values. @param x the input.
inline float runBiquad(const float* c, float* z, float x)
{
    const float y = c[0] * x + z[0];
    z[0] = c[1] * x - c[3] * y + z[1];
    z[1] = c[2] * x - c[4] * y;
    return y;
}

/// @brief Cubic Hermite interpolation of a looping buffer.
/// @param v the samples. @param n how many of them loop. @param pos the position, in samples.
inline float hermite(const std::vector<float>& v, std::size_t n, double pos)
{
    const std::size_t i1 = static_cast<std::size_t>(pos) % n;
    const std::size_t i0 = (i1 + n - 1) % n, i2 = (i1 + 1) % n, i3 = (i1 + 2) % n;
    const float t = static_cast<float>(pos - std::floor(pos));
    const float y0 = v[i0], y1 = v[i1], y2 = v[i2], y3 = v[i3];
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

/// @brief One cassette loop, @p frames of it added to @p left / @p right. The read point
///        wanders around where the transport says it is - wow, flutter and drift, each with
///        no lasting offset, so the loop stays on the bar - and the tape's sound goes over it.
void renderCassette(Looper::Loop& loop, float* left, float* right, unsigned int frames, double beat, double perFrame, unsigned int rate, bool on)
{
    const double period = loop.period > 0.0 ? loop.period : loop.beats;
    Looper::TapeSettings& set = *loop.tape;
    Looper::TapeState& st = loop.tapeState;
    const double fs = static_cast<double>(rate);
    const std::size_t n = loop.frames();
    const double length = static_cast<double>(n);
    const float wow = set.wow.load(std::memory_order_relaxed), flutter = set.flutter.load(std::memory_order_relaxed);
    const float age = set.age.load(std::memory_order_relaxed), sat = set.saturation.load(std::memory_order_relaxed);
    const float hiss = set.hiss.load(std::memory_order_relaxed), drops = set.dropouts.load(std::memory_order_relaxed);
    if (st.coefAge != age || st.coefRate != rate) {   // the head bump and the treble loss for this age
        biquad(st.coef, fs, 95.0, 0.9, 1.5 + 2.5 * age, true);
        biquad(st.coef + 5, fs, 16000.0 * std::pow(0.3, static_cast<double>(age)), 0.6, 0.0, false);
        st.coefAge = age;
        st.coefRate = rate;
    }
    // how far the read point swings, in frames, for a pitch waver of `dev` at `hz`: dev * fs / (2 pi hz)
    constexpr double twoPi = 6.283185307179586;
    const double wowHz = 0.55, flutHz = 9.3, flut2Hz = 13.7;
    const double wowAmp = 0.006 * wow * fs / (twoPi * wowHz);
    const double flutAmp = 0.0015 * flutter * fs / (twoPi * flutHz);
    const double flut2Amp = 0.5 * flutAmp * flutHz / flut2Hz;
    const double wR = twoPi * wowHz / fs, fR = twoPi * flutHz / fs, f2R = twoPi * flut2Hz / fs;
    const double wc = std::cos(wR), ws = std::sin(wR), fc = std::cos(fR), fsn = std::sin(fR), f2c = std::cos(f2R), f2s = std::sin(f2R);
    const double driftAmp = 0.002 * wow * fs / (twoPi * 0.15);
    const float k = 1.0f + 4.0f * sat, asym = 0.12f * sat;
    const float hissLevel = 0.012f * hiss * hiss;
    const float darkCoef = static_cast<float>(1.0 - std::exp(-twoPi * 2000.0 / fs));
    // the motor brings it up in 0.35 s and the brake stops it in 0.6 s, both evenly
    constexpr double upSeconds = 0.35, downSeconds = 0.6;
    const double up = 1.0 / (upSeconds * fs), down = 1.0 / (downSeconds * fs);
    // a start from rest falls behind by half its wind-up (it averages half speed through it):
    // begun that far ahead, it lands exactly on the beat
    if (on && st.speed <= 0.0) st.lag = -0.5 * upSeconds * fs;
    for (unsigned int i = 0; i < frames; ++i) {
        // the tape's speed: up when playing, down to a stop when paused; behind while slow
        if (on) st.speed = std::min(1.0, st.speed + up);
        else st.speed = std::max(0.0, st.speed - down);
        st.lag += 1.0 - st.speed;
        if (!on && st.speed <= 0.0) {   // stopped
            st.speed = 0.0;
            st.lag = 0.0;
            break;
        }
        // wow, flutter, drift: the phasors turn, the walk wanders back towards 0
        const double w = st.wowC * wc - st.wowS * ws;
        st.wowS = st.wowS * wc + st.wowC * ws, st.wowC = w;
        const double f1 = st.flutC * fc - st.flutS * fsn;
        st.flutS = st.flutS * fc + st.flutC * fsn, st.flutC = f1;
        const double f2 = st.flut2C * f2c - st.flut2S * f2s;
        st.flut2S = st.flut2S * f2c + st.flut2C * f2s, st.flut2C = f2;
        st.driftV += 0.00002 * static_cast<double>(tapeNoise(st.noise)) - 0.00004 * st.drift - 0.0005 * st.driftV;
        st.drift += st.driftV;
        const double wander = wowAmp * st.wowS + flutAmp * st.flutS + flut2Amp * st.flut2S + driftAmp * std::clamp(st.drift, -1.0, 1.0);
        // where the transport says the loop is (within its slice's window), less the tape's lag and wander
        double local = std::fmod(beat + perFrame * static_cast<double>(i), period);
        if (local < 0.0) local += period;
        local -= loop.start;
        constexpr double hair = 1e-7;   // as in render: where two slices meet only one sounds
        if (local < 0.0) local = loop.period > 0.0 && local > -hair ? 0.0 : local + period;
        const bool inside = loop.period > 0.0 ? local < loop.beats - hair : local < loop.beats;
        double pos = local / loop.beats * length - st.lag - wander;
        pos = std::fmod(pos, length);
        if (pos < 0.0) pos += length;
        float l = inside ? hermite(loop.left, n, pos) : 0.0f, r = inside ? hermite(loop.right, n, pos) : 0.0f;
        // dropouts: now and then the level and the treble go, for a moment
        if (st.dropLeft > 0) {
            if (--st.dropLeft == 0) st.dropTarget = 1.0f;
        } else if (drops > 0.0f && (tapeNoise(st.noise) * 0.5f + 0.5f) < drops * 0.6f / static_cast<float>(fs)) {
            st.dropLeft = static_cast<int>((0.04f + 0.16f * (tapeNoise(st.noise) * 0.5f + 0.5f)) * static_cast<float>(fs));
            st.dropTarget = 1.0f - drops * (0.3f + 0.4f * (tapeNoise(st.noise) * 0.5f + 0.5f));
        }
        st.dropEnv += 0.004f * (st.dropTarget - st.dropEnv);
        // the tape: driven into its curve (a little lopsided), the hiss under it, the head bump,
        // the treble it no longer holds, and a dropout's dullness
        const float h = hissLevel * tapeNoise(st.noise);
        l = softSat(l + asym * l * l, k) + h;
        r = softSat(r + asym * r * r, k) + h;
        l = runBiquad(st.coef + 5, st.lpL, runBiquad(st.coef, st.bumpL, l));
        r = runBiquad(st.coef + 5, st.lpR, runBiquad(st.coef, st.bumpR, r));
        st.darkL += darkCoef * (l - st.darkL);
        st.darkR += darkCoef * (r - st.darkR);
        const float dull = 1.0f - st.dropEnv;
        l = (l + (st.darkL - l) * std::min(1.0f, dull * 2.0f)) * st.dropEnv;
        r = (r + (st.darkR - r) * std::min(1.0f, dull * 2.0f)) * st.dropEnv;
        // winding down, it fades as it slows, as a tape stopped by hand does
        const float g = st.speed >= 0.25 ? 1.0f : static_cast<float>(st.speed / 0.25);
        left[i] += l * g;
        right[i] += r * g;
        if (st.speed >= 1.0 && std::fabs(st.lag) > 0.5)   // anything left behind (PLAY while still winding down), taken back at 1 %
            st.lag -= std::copysign(std::min(std::fabs(st.lag), 0.01), st.lag);
    }
    // the phasors drift off the unit circle over time: put them back
    const auto norm = [](double& c, double& s) { const double m = 1.0 / std::sqrt(c * c + s * s); c *= m, s *= m; };
    norm(st.wowC, st.wowS), norm(st.flutC, st.flutS), norm(st.flut2C, st.flut2S);
    set.shownSpeed.store(static_cast<float>(st.speed), std::memory_order_relaxed);
}

}  // namespace

const Looper::TapePreset& Looper::tapePreset(int index) { return tapePresets[std::clamp(index, 0, tapePresetCount - 1)]; }

void Looper::applyPreset(TapeSettings& t, int index)
{
    const TapePreset& p = tapePreset(index);
    t.wow.store(p.wow), t.flutter.store(p.flutter), t.age.store(p.age);
    t.saturation.store(p.saturation), t.hiss.store(p.hiss), t.dropouts.store(p.dropouts);
}

void Looper::TapeSettings::copyFrom(const TapeSettings& o)
{
    mode.store(o.mode.load()), wow.store(o.wow.load()), flutter.store(o.flutter.load()), age.store(o.age.load());
    varispeed.store(o.varispeed.load());
    saturation.store(o.saturation.load()), hiss.store(o.hiss.load()), dropouts.store(o.dropouts.load());
}

bool Looper::render(int rack, float* left, float* right, unsigned int frames)
{
    std::fill(left, left + frames, 0.0f);
    std::fill(right, right + frames, 0.0f);
    if (!clockRunning || rack < 0 || rack >= maxRacks || sampleRate == 0)
        return false;
    std::unique_lock<std::mutex> guard(lock, std::try_to_lock);
    if (!guard.owns_lock())
        return false;   // an edit is swapping a loop in: a block of silence rather than a wait
    bool any = false;
    const double perFrame = bpm / 60.0 / static_cast<double>(sampleRate);
    for (const LoopPtr& loop : racks[static_cast<std::size_t>(rack)]) {
        if (loop->frames() < 4 || loop->beats <= 0.0)
            continue;
        // PITCH (the MT4X's varispeed): the loop's own beat runs at the speed asked; a change
        // carries on from where the loop is, and a restarted transport puts it back on the bar
        TapeState& vs = loop->tapeState;
        const double speed = 1.0 + std::clamp(static_cast<double>(loop->tape ? loop->tape->varispeed.load(std::memory_order_relaxed) : 0.0f), -0.1, 0.1);
        if (beat < vs.vsLastBeat - 0.5)
            vs.vsOffset = 0.0, vs.vsSpeed = speed;
        if (speed != vs.vsSpeed) {
            vs.vsOffset += beat * (vs.vsSpeed - speed);
            vs.vsSpeed = speed;
        }
        vs.vsLastBeat = beat;
        const double loopBeat = beat * speed + vs.vsOffset, loopPerFrame = perFrame * speed;
        // PLAY waits for its division; one left over from before the transport went back starts now
        if (loop->startBeat - beat > 17.0) loop->startBeat = -1e9;
        const bool waitingBlock = loop->startBeat > beat + perFrame * static_cast<double>(frames);
        const bool playing = loop->playing && !waitingBlock;
        // through its insert (the editor's effect, heard live): rendered apart, processed, added
        const bool viaInsert = loop->insert && frames <= scratchLeft.size();
        float* outL = left;
        float* outR = right;
        if (viaInsert) {
            std::fill_n(scratchLeft.data(), frames, 0.0f);
            std::fill_n(scratchRight.data(), frames, 0.0f);
            outL = scratchLeft.data();
            outR = scratchRight.data();
        }
        const auto through = [&] {
            if (!viaInsert) return;
            loop->insert->process(outL, outR, frames);
            for (unsigned int i = 0; i < frames; ++i) left[i] += outL[i], right[i] += outR[i];
        };
        if (loop->cassette()) {   // off the tape: it winds down after PAUSE, so it can sound while paused
            if (!playing && loop->tapeState.speed <= 0.0)
                continue;
            any = true;
            renderCassette(*loop, outL, outR, frames, loopBeat, loopPerFrame, sampleRate, playing);
            through();
            continue;
        }
        if (!loop->playing || waitingBlock)
            continue;
        loop->tapeState.speed = 0.0;   // switched back to digital: a cassette starts from rest again
        any = true;
        const double length = static_cast<double>(loop->frames());
        const double period = loop->period > 0.0 ? loop->period : loop->beats;
        for (unsigned int i = 0; i < frames; ++i) {
            // where in its period the transport's beat falls (before a start lands it is still
            // below 0), and whether that is inside the loop's window - all of it, unless a slice
            double local = std::fmod(loopBeat + loopPerFrame * static_cast<double>(i), period);
            if (local < 0.0) local += period;
            local -= loop->start;
            if (loop->period > 0.0) {
                // a slice: rounding must not let two neighbours both claim the sample where they
                // meet, so a hair before the end belongs to the next slice, a hair below 0 to this one
                constexpr double hair = 1e-7;
                if (local < 0.0) local = local > -hair ? 0.0 : local + period;
                if (local >= loop->beats - hair) continue;
            } else {
                if (local < 0.0) local += period;
                if (local >= loop->beats) continue;
            }
            if (beat + perFrame * static_cast<double>(i) < loop->startBeat) continue;   // not its division yet
            const double pos = std::min(local / loop->beats * length, length - 1e-6);
            const std::size_t a = static_cast<std::size_t>(pos);
            // a whole loop's last sample leads round to its first; a slice's goes nowhere (the next slice carries on)
            const std::size_t b = a + 1 < loop->frames() ? a + 1 : (loop->period > 0.0 ? a : 0);
            const float t = static_cast<float>(pos - static_cast<double>(a));
            outL[i] += loop->left[a] + (loop->left[b] - loop->left[a]) * t;
            outR[i] += loop->right[a] + (loop->right[b] - loop->right[a]) * t;
        }
        through();
    }
    return any;
}

void Looper::endBlock(unsigned int frames, std::uint64_t blockStart)
{
    if (line) {   // the transport's beat at the next block's start, from its line
        const TransportLine::Snapshot ln = line->read();
        clockRunning = ln.running;
        if (!ln.running)
            return;
        bpm = ln.bpm;
        beat = ln.tickAt(static_cast<std::int64_t>(blockStart + frames)) / TransportLine::ppqn;
        anchorFrame.store(written.load(std::memory_order_relaxed));
        beatAnchor.store(beat);
        beatShown.store(std::max(0.0, beat), std::memory_order_relaxed);
        return;
    }
    const bool want = wantRunning.load(std::memory_order_relaxed);
    if (want && !clockRunning) {   // the transport started: beat 0 is now
        clockRunning = true;
        beat = 0.0;
        bpm = wantBpm.load(std::memory_order_relaxed);
        anchorFrame.store(written.load(std::memory_order_relaxed));
        beatAnchor.store(0.0);
        beatShown.store(0.0, std::memory_order_relaxed);
        return;
    }
    if (!want) {
        clockRunning = false;
        return;
    }
    beat += bpm / 60.0 / static_cast<double>(sampleRate > 0 ? sampleRate : 48000) * static_cast<double>(frames);
    const double newBpm = wantBpm.load(std::memory_order_relaxed);
    if (newBpm != bpm) {   // a tempo change: the beat-to-frame line is drawn again from here
        bpm = newBpm;
        anchorFrame.store(written.load(std::memory_order_relaxed));
        beatAnchor.store(beat);
    }
    beatShown.store(beat, std::memory_order_relaxed);
}

void Looper::setTransport(bool runningNow, double bpmNow)
{
    wantRunning.store(runningNow, std::memory_order_relaxed);
    wantBpm.store(std::max(20.0, bpmNow), std::memory_order_relaxed);
}

void Looper::trace(double beats, int points, std::vector<float>& out, double& beatOffset) const
{
    out.assign(static_cast<std::size_t>(std::max(0, points)), 0.0f);
    beatOffset = 0.0;
    const Tape& tape = tapeFor(currentSource() == Source::output);
    if (tape.peaks.empty() || points <= 0 || sampleRate == 0)
        return;
    const double bpmNow = wantBpm.load(std::memory_order_relaxed);
    const double framesPerBeat = 60.0 / bpmNow * static_cast<double>(sampleRate);
    const std::uint64_t end = written.load(std::memory_order_acquire);
    const double span = std::min(beats * framesPerBeat, static_cast<double>(tape.left.size()) - static_cast<double>(peakFrames));
    if (running()) {   // where the last beat fell, so the grid lines up with the trace
        const double beatAtEnd = beatAnchor.load() + static_cast<double>(end - anchorFrame.load()) / framesPerBeat;
        beatOffset = beatAtEnd - std::floor(beatAtEnd);
    }
    const double startFrame = static_cast<double>(end) - span;
    for (int p = 0; p < points; ++p) {
        const double f0 = startFrame + span * static_cast<double>(p) / static_cast<double>(points);
        const double f1 = startFrame + span * static_cast<double>(p + 1) / static_cast<double>(points);
        float m = 0.0f;
        for (double f = f0; f < f1 || f == f0; f += peakFrames) {
            if (f < 0.0) continue;
            const std::uint64_t k = static_cast<std::uint64_t>(f) / peakFrames;
            m = std::max(m, tape.peaks[static_cast<std::size_t>(k % tape.peaks.size())]);
            if (f1 - f0 < peakFrames) break;
        }
        out[static_cast<std::size_t>(p)] = m;
    }
}

bool Looper::grab(double beats, double unit, bool fromOutput, bool dry)
{
    const bool output = fromOutput || currentSource() == Source::output;
    const Tape& tape = dry && !output ? dryTape : tapeFor(output);
    if (tape.left.empty() || sampleRate == 0 || beats <= 0.0)
        return false;
    const double framesPerBeat = 60.0 / wantBpm.load(std::memory_order_relaxed) * static_cast<double>(sampleRate);
    const std::uint64_t end = written.load(std::memory_order_acquire);
    double last = static_cast<double>(end);
    if (running() && unit > 0.0) {   // back to the last whole unit, so the loop starts and ends on the grid
        const double beatAtEnd = beatAnchor.load() + static_cast<double>(end - anchorFrame.load()) / framesPerBeat;
        const double boundary = std::floor(beatAtEnd / unit) * unit;
        last = static_cast<double>(end) - (beatAtEnd - boundary) * framesPerBeat;
    }
    const double length = beats * framesPerBeat;
    if (length >= static_cast<double>(tape.left.size()) || last - length < 0.0)
        return false;   // longer than the ring holds, or than has been heard yet
    auto loop = std::make_shared<Loop>();
    const std::size_t n = static_cast<std::size_t>(std::lround(length));
    loop->left.resize(n);
    loop->right.resize(n);
    const std::uint64_t first = static_cast<std::uint64_t>(std::llround(last - length));
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t k = static_cast<std::size_t>((first + i) % tape.left.size());
        loop->left[i] = tape.left[k];
        loop->right[i] = tape.right[k];
    }
    loop->beats = beats;
    loop->computePeaks();
    pendingLoop = loop;
    return true;
}

int Looper::add(int rack, LoopPtr loop)
{
    if (rack < 0 || rack >= maxRacks || !loop) return -1;
    std::lock_guard<std::mutex> guard(lock);
    if (!active[static_cast<std::size_t>(rack)]) return -1;
    auto& list = racks[static_cast<std::size_t>(rack)];
    list.push_back(std::move(loop));
    return static_cast<int>(list.size()) - 1;
}

int Looper::commit(int rack)
{
    if (!pendingLoop || !rackActive(rack))
        return -1;
    const std::lock_guard<std::mutex> guard(lock);
    auto& list = racks[static_cast<std::size_t>(rack)];
    pendingLoop->name = "LOOP " + std::to_string(list.size() + 1);
    list.push_back(pendingLoop);
    pendingLoop.reset();
    return static_cast<int>(list.size()) - 1;
}

int Looper::rackCount() const
{
    return static_cast<int>(std::count(active.begin(), active.end(), true));
}

int Looper::addRack()
{
    const std::lock_guard<std::mutex> guard(lock);
    for (int r = 0; r < maxRacks; ++r)
        if (!active[static_cast<std::size_t>(r)]) {
            active[static_cast<std::size_t>(r)] = true;
            racks[static_cast<std::size_t>(r)].clear();
            return r;
        }
    return -1;
}

void Looper::removeRack(int rack)
{
    if (rack < 0 || rack >= maxRacks)
        return;
    const std::lock_guard<std::mutex> guard(lock);
    active[static_cast<std::size_t>(rack)] = false;
    racks[static_cast<std::size_t>(rack)].clear();
}

std::vector<Looper::LoopPtr> Looper::loops(int rack) const
{
    if (!rackActive(rack))
        return {};
    const std::lock_guard<std::mutex> guard(lock);
    return racks[static_cast<std::size_t>(rack)];
}

void Looper::setPlaying(int rack, int loop, bool on, double quantum)
{
    if (!rackActive(rack))
        return;
    // the next division of the transport, when it runs: the loop waits for it, in time
    const double now = beatNow();
    const double at = on && quantum > 0.0 && running() ? std::ceil(now / quantum - 1e-6) * quantum : -1e9;
    const std::lock_guard<std::mutex> guard(lock);
    auto& list = racks[static_cast<std::size_t>(rack)];
    if (loop >= 0 && loop < static_cast<int>(list.size())) {
        list[static_cast<std::size_t>(loop)]->playing = on;
        list[static_cast<std::size_t>(loop)]->startBeat = at;
    }
}

bool Looper::waiting(int rack, int loop) const
{
    if (!rackActive(rack))
        return false;
    const std::lock_guard<std::mutex> guard(lock);
    const auto& list = racks[static_cast<std::size_t>(rack)];
    return loop >= 0 && loop < static_cast<int>(list.size()) && list[static_cast<std::size_t>(loop)]->playing &&
           list[static_cast<std::size_t>(loop)]->startBeat > beatNow();
}

void Looper::setInsert(const LoopPtr& only, std::shared_ptr<LoopInsert> insert)
{
    // under the lock: the audio thread uses an insert only while it holds it, so the one taken
    // away here goes (on this thread) after it is done with it
    const std::lock_guard<std::mutex> guard(lock);
    for (auto& list : racks)
        for (LoopPtr& l : list)
            l->insert = l == only ? insert : nullptr;
}

void Looper::removeLoop(int rack, int loop)
{
    if (!rackActive(rack))
        return;
    const std::lock_guard<std::mutex> guard(lock);
    auto& list = racks[static_cast<std::size_t>(rack)];
    if (loop >= 0 && loop < static_cast<int>(list.size()))
        list.erase(list.begin() + loop);
}

void Looper::replaceLoop(int rack, int loop, LoopPtr edited, bool insertAfter)
{
    if (!rackActive(rack) || !edited)
        return;
    const std::lock_guard<std::mutex> guard(lock);
    auto& list = racks[static_cast<std::size_t>(rack)];
    if (loop < 0 || loop >= static_cast<int>(list.size()))
        return;
    if (insertAfter)
        list.insert(list.begin() + loop + 1, std::move(edited));
    else
        list[static_cast<std::size_t>(loop)] = std::move(edited);
}

Looper::LoopPtr Looper::renderTape(const Loop& source, unsigned int rate)
{
    auto work = std::make_shared<Loop>(source);   // a copy with a tape of its own, running from the start
    work->tape = std::make_shared<TapeSettings>();
    if (source.tape) work->tape->copyFrom(*source.tape);
    work->tape->mode.store(static_cast<int>(Playback::cassette));
    work->tapeState = TapeState{};
    work->tapeState.speed = 1.0;
    work->period = 0.0, work->start = 0.0;   // a slice: all of it, not its window in the loop
    const std::size_t n = source.frames();
    auto out = std::make_shared<Loop>();
    out->name = source.name + " TAPE";
    out->beats = source.beats;
    if (n < 4 || source.beats <= 0.0 || rate == 0) return out;
    // at its PITCH, as it plays: the loop takes 1 / speed as long, and its beats run that much faster
    const double speed = 1.0 + std::clamp(static_cast<double>(source.tape ? source.tape->varispeed.load() : 0.0f), -0.1, 0.1);
    const double perFrame = source.beats / static_cast<double>(n) * speed;
    const std::size_t frames = static_cast<std::size_t>(std::llround(static_cast<double>(n) / speed));
    std::vector<float> l(frames + 256, 0.0f), r(frames + 256, 0.0f);
    double beat = 0.0;
    for (int pass = 0; pass < 2; ++pass)   // the first warms the tape up; the second is kept
        for (std::size_t at = 0; at < frames; at += 256) {
            const unsigned int block = static_cast<unsigned int>(std::min<std::size_t>(256, frames - at));
            std::fill_n(l.data() + at, block, 0.0f);
            std::fill_n(r.data() + at, block, 0.0f);
            renderCassette(*work, l.data() + at, r.data() + at, block, beat, perFrame, rate, true);
            beat += perFrame * block;
        }
    l.resize(frames), r.resize(frames);
    out->left = std::move(l);
    out->right = std::move(r);
    out->tape->mode.store(static_cast<int>(Playback::digital));   // played as recorded: the tape is in it now
    out->computePeaks();
    return out;
}
