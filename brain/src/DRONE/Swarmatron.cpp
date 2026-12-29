#include "Swarmatron.hpp"

#include <algorithm>
#include <cmath>

/// @file Swarmatron.cpp
/// @brief The SWARM: its oscillators, filter and envelope (Swarmatron.hpp).

namespace {
constexpr float twoPi = 6.28318530718f;

/// @brief PolyBLEP: the step's correction near a discontinuity, @p t the phase, @p dt the step.
inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

/// @brief An envelope stage's time for a knob: 1 ms to 10 s, exponential.
inline float stageSeconds(float k) { return 0.001f * std::pow(10000.0f, std::clamp(k, 0.0f, 1.0f)); }

/// @brief The cluster presets' spreads, semitones between neighbouring voices.
constexpr float presetSpread[4] = {4.0f, 7.0f, 9.0f, 12.0f};   // major thirds, fifths, major sixths, octaves
}  // namespace

const char* Swarmatron::knobName(int k)
{
    static const char* names[knobCount] = {"V", "+/-", "C", "R", "F", "Q", "F/SW", "N", "D", "F", "A", "D", "S", "R", "R"};
    return k >= 0 && k < knobCount ? names[k] : "";
}

const char* Swarmatron::knobKey(int k)
{
    static const char* keys[knobCount] = {"volume", "track", "cluster", "swarmrange", "ffloor", "q", "fsw", "env", "drive",
                                          "pfloor", "attack", "decay", "sustain", "release", "prange"};
    return k >= 0 && k < knobCount ? keys[k] : "";
}

Swarmatron::Swarmatron()
{
    static constexpr float start[knobCount] = {0.7f, 0.5f, 0.0f, 0.5f, 0.3f, 0.2f, 0.45f, 0.65f, 0.1f,
                                               0.3f, 0.3f, 0.5f, 0.8f, 0.55f, 0.5f};
    for (int k = 0; k < knobCount; ++k) knobs[static_cast<std::size_t>(k)].store(start[k]);
    // each voice a little apart, as the hardware's are: the choral effect at unison
    static constexpr float trims[voiceCount] = {-0.24f, 0.16f, -0.08f, 0.28f, -0.2f, 0.04f, 0.2f, -0.12f};
    for (int v = 0; v < voiceCount; ++v) {
        voiceOn[static_cast<std::size_t>(v)].store(true);
        trim[static_cast<std::size_t>(v)].store(trims[v]);
        phase[static_cast<std::size_t>(v)] = static_cast<double>(v) * 0.137;
    }
}

void Swarmatron::prepare(unsigned int sampleRate)
{
    rate = static_cast<float>(sampleRate ? sampleRate : 48000);
    st.fill(0.0f);
    env = 0.0f;
    stage = idle;
}

float Swarmatron::random()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed) / 2147483648.0f - 1.0f;
}

void Swarmatron::noteEvent(int note, int velocity)
{
    if (velocity > 0) {
        if (depth < static_cast<int>(stack.size())) stack[static_cast<std::size_t>(depth++)] = note;
        midiNote.store(note, std::memory_order_relaxed);
        midiPitch.store(true, std::memory_order_relaxed);
        return;
    }
    int w = 0;
    for (int i = 0; i < depth; ++i)
        if (stack[static_cast<std::size_t>(i)] != note) stack[static_cast<std::size_t>(w++)] = stack[static_cast<std::size_t>(i)];
    depth = w;
    midiNote.store(depth > 0 ? stack[static_cast<std::size_t>(depth - 1)] : -1, std::memory_order_relaxed);
}

bool Swarmatron::render(float* left, float* right, unsigned int frames)
{
    const bool running = on.load(std::memory_order_relaxed);
    // --- the trigger: A and B choose between the ribbon and the external one (MIDI) -------------
    const bool ribbon = pitchDown.load(std::memory_order_relaxed);
    const bool external = midiNote.load(std::memory_order_relaxed) >= 0;
    if (ribbon && !ribbonWas) midiPitch.store(false, std::memory_order_relaxed);   // the ribbon touched: its pitch again
    ribbonWas = ribbon;
    const bool a = trigA.load(std::memory_order_relaxed), b = trigB.load(std::memory_order_relaxed);
    const bool gate = running && (!a && !b ? ribbon : a && !b ? (ribbon || external) : !a && b ? (ribbon && external) : external);
    if (gate && !gateWas) stage = attackStage;   // retriggered from where it is
    if (!gate && gateWas && stage != idle) stage = releaseStage;
    gateWas = gate;
    if (stage == idle && env <= 0.0f) {
        envShown.store(0.0f, std::memory_order_relaxed);
        return false;
    }

    // --- the pitch: the ribbon from the floor up its range, or the note played ---------------
    const float k15 = knob(pitchRange), kFloor = knob(pitchFloor);
    const float floorHz = std::pow(2.0f, kFloor * 14.0f);         // about 1 Hz .. 16 kHz
    float centre = heldCentre;
    if (midiPitch.load(std::memory_order_relaxed)) {
        const int n = midiNote.load(std::memory_order_relaxed);
        if (n >= 0) centre = 440.0f * std::exp2((static_cast<float>(n) - 69.0f) / 12.0f);
    } else if (ribbon || stage == idle) {
        centre = floorHz * std::exp2(std::clamp(pitchRibbon.load(std::memory_order_relaxed), 0.0f, 1.0f) * k15 * 10.0f);
    }
    centre = std::clamp(centre, 0.5f, 20000.0f);
    heldCentre = centre;   // held through the release

    // --- the envelope's settings and where the filter and the spread want to be -------------
    const float aT = stageSeconds(knob(attack)), dT = stageSeconds(knob(decay)), rT = stageSeconds(knob(release));
    const float sus = knob(sustain);
    const float attackCoef = 1.0f - std::exp(-1.0f / (aT * rate));   // per sample, not per sample worked out
    const float decayCoef = 1.0f - std::exp(-2.3f / (dT * rate));
    const float releaseCoef = 1.0f - std::exp(-2.3f / (rT * rate));
    const float envDepth = (knob(envAmount) - 0.5f) * 2.0f;               // N: -1 .. +1
    const float track = tracking.load(std::memory_order_relaxed) ? (knob(trackAmount) - 0.5f) * 2.0f : 0.0f;
    const float pitchOct = std::log2(centre / 130.81f) / 10.0f;           // the pitch against C3, in tenths of the range
    const bool crossed = cross.load(std::memory_order_relaxed);
    const float swarmPos = swarmRibbon.load(std::memory_order_relaxed);
    const float fsw = knob(filterSwarm);
    const float range = knob(swarmRange);
    const float clusterK = knob(cluster);

    // the spread between neighbouring voices: the cluster preset, or the swarm control x RANGE
    float spreadCtl = crossed ? fsw : swarmPos;   // X down: the F/SW knob spreads them
    float spread;
    const int preset = clusterK < 0.12f ? -1 : std::min(3, static_cast<int>((clusterK - 0.12f) / 0.22f));
    // the cutoff control: F/SW over the floor, or (X down) the swarm ribbon
    float cutCtl = crossed ? swarmPos : fsw;
    const float floorF = 20.0f * std::pow(2.0f, knob(filterFloor) * 8.0f);   // 20 Hz .. 5 kHz
    const float q = knob(resonance), driveK = knob(drive);
    const float k = 4.3f * q;                                               // to self-oscillation
    const float driveGain = 1.0f + driveK * driveK * 24.0f;
    const float vol = knob(volume);
    const float level = interrupt.load(std::memory_order_relaxed) ? 0.0f : vol * vol;

    std::array<float, voiceCount> inc{};
    std::array<bool, voiceCount> live{};
    int liveCount = 0;
    const bool sines = sine.load(std::memory_order_relaxed);

    const unsigned int control = 32;   // the controls move every 32 samples
    float shownSpread = 0.0f;
    for (unsigned int base = 0; base < frames; base += control) {
        const unsigned int n = std::min(control, frames - base);
        // the envelope, advanced over this run (its value at the start drives the controls)
        const float e = env;
        // the spread and the cutoff with the envelope and the tracking where X sends them
        float sCtl = spreadCtl, cCtl = cutCtl;
        if (crossed) sCtl += envDepth * e + track * pitchOct;
        else cCtl += envDepth * e + track * pitchOct;
        spread = preset >= 0 ? presetSpread[preset] : std::clamp(sCtl, 0.0f, 1.0f) * range * 18.0f;   // up to 126 semitones across
        shownSpread = spread;
        const float cut = std::clamp(floorF * std::exp2(std::clamp(cCtl, -1.0f, 1.2f) * 10.0f), floorF, rate * 0.45f);
        liveCount = 0;
        for (int v = 0; v < voiceCount; ++v) {
            const auto i = static_cast<std::size_t>(v);
            live[i] = voiceOn[i].load(std::memory_order_relaxed);
            if (!live[i]) continue;
            ++liveCount;
            // a slow wander of a cent or two, as analogue oscillators drift
            if (random() > 0.995f) driftTo[i] = random() * 1.5f;
            drift[i] += (driftTo[i] - drift[i]) * 0.002f;
            const float cents = trimCents(trim[i].load(std::memory_order_relaxed)) + drift[i];
            const float semis = (static_cast<float>(v) - 3.5f) * spread + cents * 0.01f;
            inc[i] = std::min(0.45f, centre * std::exp2(semis / 12.0f) / rate);
        }
        const float norm = liveCount > 0 ? 1.6f / std::sqrt(static_cast<float>(liveCount) * 2.0f) : 0.0f;
        // the filter's coefficient (one-pole TPT), smoothed toward this run's cutoff
        for (unsigned int s = 0; s < n; ++s) {
            // envelope
            switch (stage) {
            case attackStage:   // toward a little over the top, so it gets there in its time
                env += (1.2f - env) * attackCoef;
                if (env >= 1.0f) {
                    env = 1.0f;
                    stage = decayStage;
                }
                break;
            case decayStage:
                env += (sus - env) * decayCoef;
                if (std::fabs(env - sus) < 1e-4f) stage = sustainStage;
                break;
            case sustainStage:
                env = sus;
                break;
            case releaseStage:
                env -= env * releaseCoef;
                if (env < 1e-5f) {
                    env = 0.0f;
                    stage = idle;
                }
                break;
            case idle:
                break;
            }
            // the voices
            float sum = 0.0f;
            for (int v = 0; v < voiceCount; ++v) {
                const auto i = static_cast<std::size_t>(v);
                if (!live[i]) continue;
                double& ph = phase[i];
                ph += inc[i];
                if (ph >= 1.0) ph -= 1.0;
                const float t = static_cast<float>(ph);
                sum += sines ? std::sin(twoPi * t) : (2.0f * t - 1.0f - blep(t, inc[i]));
            }
            sum *= norm;
            // the ladder: driven, its feedback saturated, four TPT one-poles
            cutSmooth += (cut - cutSmooth) * 0.002f;
            const float g = std::tan(3.14159265f * std::min(cutSmooth, rate * 0.45f) / rate);
            const float G = g / (1.0f + g);
            const float x = std::tanh(sum * driveGain) / (driveGain > 1.0f ? std::sqrt(std::min(driveGain, 4.0f)) : 1.0f);
            const float fb = std::tanh(ladderOut * k);   // the last sample's output, saturated, fed back
            float y = x - fb + 1e-9f * random();
            for (auto& z : st) {
                const float vIn = (y - z) * G;
                const float out = vIn + z;
                z = out + vIn;
                y = out;
            }
            ladderOut = y;
            levelSmooth += (level - levelSmooth) * 0.001f;
            const float outSample = y * (1.0f + q * 1.5f) * env * levelSmooth;
            left[base + s] = outSample;
            right[base + s] = outSample;
        }
    }
    envShown.store(env, std::memory_order_relaxed);
    centreShown.store(centre, std::memory_order_relaxed);
    spreadSemis.store(shownSpread, std::memory_order_relaxed);
    cutoffHz.store(cutSmooth, std::memory_order_relaxed);
    return true;
}
