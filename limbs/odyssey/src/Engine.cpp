#include <cmath>

#include "Engine.hpp"
#include "ParamInfo.hpp"

#include <cstring>

#include "Fast.hpp"
#include "Proto.hpp"
#include "pico/time.h"

namespace odyssey {

namespace {


float f01(std::uint16_t v) { return static_cast<float>(v) / 65535.0f; }
float frange(std::uint16_t v, float lo, float hi) { return lo + f01(v) * (hi - lo); }

/// The octave switch, -2..+2, rounded rather than truncated: the wire drops two bits,
/// so +1 arrives as 0.9999 and a cast toward zero made it 0 - only -2, 0 and +2 worked.
std::int8_t octaveOf(std::uint16_t v) {
    return static_cast<std::int8_t>(std::lround(frange(v, -2.0f, 2.0f)));
}

/// @brief Exponential scaling, for the parameters measured in Hz or seconds.
///
/// Equal travel gives an equal ratio, so the control has the same resolution at
/// 50 Hz as at 5 kHz. Must agree with ParamCurve::exponential in ParamInfo.hpp,
/// which is what the host scales by; test_params drives the firmware and checks
/// the two against each other.
float flog(std::uint16_t v, float lo, float hi) {
    return lo * std::pow(hi / lo, f01(v));
}

// --- output gain staging ----------------------------------------------------
//
// A voice can leave the VCA well above full scale: the mixer sums five sources
// at unity into the filter, and the OTA's ceiling is 1/0.318, so one voice with
// everything up measures a peak of 1.75 and three of them reach 5. Against a
// hard clamp at 1.0 that made the master control behave as a switch - below the
// point where the bus fits it worked, and above it every setting produced the
// same clipped square, because clamping a signal that is already over the rail
// gives the same rail back however much gain preceded it. The same went for a
// voice's own level.
//
// So the bus gets headroom, and what catches the rest is a soft limiter rather
// than a clamp. The difference that matters is not the sound of it: it is that
// a limiter's output keeps moving with its input, so turning anything down is
// always audible.

/// Leaves a typical three-voice patch near -6 dBFS with master wide open, and
/// keeps the loud ones inside what the limiter can round off gracefully.
constexpr float outputTrim = 0.5f;

/// Transparent below the knee, asymptotic to 1.0 above it.
constexpr float limitKnee = 0.75f;
float softLimit(float x) {
    const float a = x < 0.0f ? -x : x;
    if (a <= limitKnee) return x;
    const float y = limitKnee + (1.0f - limitKnee) * fast::tanh((a - limitKnee) / (1.0f - limitKnee));
    return x < 0.0f ? -y : y;
}

std::uint16_t raw(Param p) { return static_cast<std::uint16_t>(p); }

/// @brief Default CC -> parameter map (the editor / bulk link use ids directly).
/// @return the mapped @ref Param, or Param::count for an unmapped CC.
Param ccToParam(std::uint8_t cc) {
    switch (cc) {
        case 74: return Param::cutoff;
        case 71: return Param::reso;
        case 73: return Param::adsrA;
        case 72: return Param::adsrR;
        case 75: return Param::adsrD;
        case 70: return Param::vco1Pw;
        case 76: return Param::lfoRate;
        case 77: return Param::driveAmt;
        case 91: return Param::sendDelay;
        case 93: return Param::sendChorus;
        default: return Param::count;
    }
}

}  // namespace

void Engine::init() {
    for (int i = 0; i < voiceCount; i++)
        voices[i].init(static_cast<float>(sampleRate), static_cast<std::uint8_t>(i));
    chorus.init(static_cast<float>(sampleRate));
    bbd.init(static_cast<float>(sampleRate), 1.5f);     // up to 1.5 s in PSRAM
    bbd.set(0.3f, 0.35f, true, false);
    clockPulse = 0;
    pulseFrac = 0.0f;
    clockInc = 0.0f;
}

// --- core 0: post only -------------------------------------------------------
// These run on the USB core. They do no work on the voices at all: the event is
// copied into the queue and applied by the audio core in drain(). Note that the
// channel fan-out happens there too, so core 0 never even reads a patch.

void Engine::post(const Command& cmd) {
    if (!commands.push(cmd)) dropped++;
}

void Engine::noteOn(std::uint8_t chan, std::uint8_t note, std::uint8_t vel) {
    post({CmdKind::noteOn, chan, note, vel});
}

void Engine::noteOff(std::uint8_t chan, std::uint8_t note) {
    post({CmdKind::noteOff, chan, note, 0});
}

void Engine::pitchBend(std::uint8_t chan, std::int16_t bend) {
    post({CmdKind::bend, chan, 0, static_cast<std::uint32_t>(bend + 8192)});
}

void Engine::setTestTone(float amplitude) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &amplitude, sizeof bits);
    post({CmdKind::testTone, 0, 0, bits});
}

void Engine::clockTick() {
    post({CmdKind::clockTick, 0, 0, time_us_32()});
}

void Engine::clockStart() { post({CmdKind::clockStart, 0, 0, 0}); }
void Engine::clockStop()  { post({CmdKind::clockStop, 0, 0, 0}); }

void Engine::setParam(std::uint8_t voice, std::uint16_t param, std::uint16_t value) {
    post({CmdKind::param, voice, param, value});
}

void Engine::controlChange(std::uint8_t chan, std::uint8_t cc, std::uint8_t val) {
    post({CmdKind::cc, chan, cc, val});
}

// --- core 1: apply -----------------------------------------------------------

void Engine::drain() {
    Command cmd;
    while (commands.pop(cmd)) apply(cmd);
}

void Engine::apply(const Command& cmd) {
    switch (cmd.kind) {
        case CmdKind::noteOn:
            applyNoteOn(cmd.a, static_cast<std::uint8_t>(cmd.b), static_cast<std::uint8_t>(cmd.c));
            break;
        case CmdKind::noteOff:
            applyNoteOff(cmd.a, static_cast<std::uint8_t>(cmd.b));
            break;
        case CmdKind::bend:
            applyBend(cmd.a, static_cast<std::int16_t>(static_cast<std::int32_t>(cmd.c) - 8192));
            break;
        case CmdKind::cc:
            applyCc(cmd.a, static_cast<std::uint8_t>(cmd.b), static_cast<std::uint8_t>(cmd.c));
            break;
        case CmdKind::param:
            applyParam(cmd.a, cmd.b, static_cast<std::uint16_t>(cmd.c));
            break;
        case CmdKind::clockTick:
            applyClockTick(cmd.c);
            break;
        case CmdKind::clockStart:
            clockRunning = true;
            clockPulses = 0;
            clockPulse = 0;
            pulseFrac = 0.0f;
            havePulse = false;
            break;
        case CmdKind::clockStop:
            clockRunning = false;
            break;
        case CmdKind::testTone:
            std::memcpy(&testTone, &cmd.c, sizeof testTone);
            break;
    }
}

void Engine::applyNoteOn(std::uint8_t chan, std::uint8_t note, std::uint8_t vel) {
    if (vel == 0) { applyNoteOff(chan, note); return; }
    for (Voice& v : voices)
        if (v.midiChan() == chan) v.noteOn(note, vel);
}

void Engine::applyNoteOff(std::uint8_t chan, std::uint8_t note) {
    for (Voice& v : voices)
        if (v.midiChan() == chan) v.noteOff(note);
}

void Engine::applyBend(std::uint8_t chan, std::int16_t bend) {
    float semis = static_cast<float>(bend) / 8192.0f * 2.0f;    // +/-2 semitones
    for (Voice& v : voices)
        if (v.midiChan() == chan) v.setBend(semis);
}

void Engine::applyCc(std::uint8_t chan, std::uint8_t cc, std::uint8_t val) {
    if (cc == 1) {                      // mod wheel
        float w = static_cast<float>(val) / 127.0f;
        for (Voice& v : voices)
            if (v.midiChan() == chan) v.setWheel(w);
        return;
    }
    Param pid = ccToParam(cc);
    if (pid == Param::count) return;
    auto v16 = static_cast<std::uint16_t>(val * 516);           // 127 -> ~65532
    for (int i = 0; i < voiceCount; i++)
        if (voices[i].midiChan() == chan) applyParam(static_cast<std::uint8_t>(i), raw(pid), v16);
}

void Engine::setGlobal(std::uint16_t param, std::uint16_t value) {
    switch (static_cast<Param>(param)) {
        case Param::chorusRate:  chorus.set(flog(value, 0.05f, 8.0f), chorus.depthAmount(), chorus.wet()); break;
        case Param::chorusDepth: chorus.set(chorus.rate(), f01(value), chorus.wet()); break;
        case Param::chorusMix:   chorus.set(chorus.rate(), chorus.depthAmount(), f01(value)); break;
        case Param::delayTime:   bbd.set(flog(value, 0.01f, 1.4f), bbd.feedbackAmount(), bbd.isStereo(), bbd.isPingpong()); break;
        case Param::delayFb:     bbd.set(bbd.delayTimeSeconds(), frange(value, 0.0f, 1.1f), bbd.isStereo(), bbd.isPingpong()); break;
        case Param::delayMix:    delayReturn = f01(value); break;
        case Param::delayStereo: bbd.set(bbd.delayTimeSeconds(), bbd.feedbackAmount(), value > 32767, bbd.isPingpong()); break;
        case Param::delayPingpong: bbd.set(bbd.delayTimeSeconds(), bbd.feedbackAmount(), bbd.isStereo(), value > 32767); break;
        case Param::master:      master = f01(value); break;
        default: break;
    }
}

void Engine::applyParam(std::uint8_t voice, std::uint16_t param, std::uint16_t value) {
    if (voice == globalVoice || param >= raw(Param::chorusRate)) { setGlobal(param, value); return; }
    if (voice >= voiceCount) return;
    Patch& p = voices[voice].patch();

    if (param >= raw(Param::modBase) && param < raw(Param::modEnd)) {
        int slot = (param - raw(Param::modBase)) / 3;
        int field = (param - raw(Param::modBase)) % 3;
        if (slot < modSlots) {
            if (field == 0) p.mods[slot].src = static_cast<ModSrc>(choiceOf(value, static_cast<int>(ModSrc::count)));
            else if (field == 1) p.mods[slot].dst = static_cast<ModDst>(choiceOf(value, static_cast<int>(ModDst::count)));
            else p.mods[slot].depth = frange(value, -1.0f, 1.0f);
        }
        return;
    }

    switch (static_cast<Param>(param)) {
        case Param::vco1Tune: p.vco1.tune = frange(value, -12.0f, 12.0f); break;
        case Param::vco1Oct:  p.vco1.octave = octaveOf(value); break;
        case Param::vco1Wave: p.vco1.wave = static_cast<OscWave>(choiceOf(value, 4)); break;
        case Param::vco1Mix:  p.vco1.mix = f01(value); break;
        case Param::vco1Pw:   p.vco1.pw = frange(value, 0.05f, 0.95f); break;
        case Param::vco2Tune: p.vco2.tune = frange(value, -12.0f, 12.0f); break;
        case Param::vco2Oct:  p.vco2.octave = octaveOf(value); break;
        case Param::vco2Wave: p.vco2.wave = static_cast<OscWave>(choiceOf(value, 4)); break;
        case Param::vco2Mix:  p.vco2.mix = f01(value); break;
        case Param::vco2Pw:   p.vco2.pw = frange(value, 0.05f, 0.95f); break;
        case Param::vco2Sync: p.vco2.sync = value > 32767; break;
        case Param::vco2Lfo:  p.vco2.lfoMode = value > 32767; break;
        case Param::subOct:   p.sub.octave = value > 32767 ? -2 : -1; break;
        case Param::subLevel: p.sub.level = f01(value); break;
        case Param::mixVco1:  p.mixVco1 = f01(value); break;
        case Param::mixVco2:  p.mixVco2 = f01(value); break;
        case Param::noise:    p.noiseLevel = f01(value); break;
        case Param::noisePink:p.noisePink = value > 32767; break;
        case Param::ring:     p.ringLevel = f01(value); break;
        case Param::cutoff:   p.filter.cutoff = flog(value, 20.0f, 18000.0f); break;
        case Param::reso:     p.filter.reso = f01(value); break;
        case Param::kbdTrack: p.filter.kbdTrack = f01(value); break;
        case Param::hpf:      p.filter.hpf = frange(value, 0.0f, 2000.0f); break;
        case Param::vcaAdsr:  p.vcaAdsr = value > 32767; break;
        case Param::duoMode:  p.duo = value > 32767; break;
        case Param::vcfType:  p.filter.type = static_cast<VcfType>(choiceOf(value, 3)); break;
        case Param::adsrA:    p.adsr.attack = flog(value, 0.001f, 4.0f); break;
        case Param::adsrD:    p.adsr.decay = flog(value, 0.001f, 4.0f); break;
        case Param::adsrS:    p.adsr.sustain = f01(value); break;
        case Param::adsrR:    p.adsr.release = flog(value, 0.001f, 6.0f); break;
        case Param::arA:      p.ar.attack = flog(value, 0.001f, 4.0f); break;
        case Param::arR:      p.ar.release = flog(value, 0.001f, 6.0f); break;
        case Param::lfoRate:  p.lfo.rateHz = flog(value, 0.02f, 40.0f); break;
        case Param::lfoSync:  p.lfo.sync = value > 32767 ? LfoSync::midi : LfoSync::free; break;
        case Param::lfoDiv:   p.lfo.div = static_cast<std::uint8_t>(legacyLfoDivision(choiceOf(value, 6))); break;   // an old session's
        case Param::lfoDivision: p.lfo.div = static_cast<std::uint8_t>(choiceOf(value, divisionCount)); break;
        case Param::lfoWave:  p.lfo.wave = static_cast<LfoWave>(choiceOf(value, 5)); break;
        case Param::shSrc:    p.sh.source = static_cast<ModSrc>(choiceOf(value, static_cast<int>(ModSrc::count))); break;
        case Param::shClk:    p.sh.clock = static_cast<ShClock>(choiceOf(value, 3)); break;
        case Param::shDiv:    p.sh.div = static_cast<std::uint8_t>(legacyDivision(choiceOf(value, 6))); break;
        case Param::shDivision: p.sh.div = static_cast<std::uint8_t>(choiceOf(value, divisionCount)); break;
        case Param::shVco1:   p.sh.vco1Level = f01(value); break;
        case Param::shVco1Sqr: p.sh.vco1Square = choiceOf(value, 2) == 1; break;
        case Param::shNoise:  p.sh.noiseLevel = f01(value); break;
        case Param::shMod:    p.sh.modLevel = f01(value); break;
        case Param::shLag:    p.sh.lag = f01(value); break;
        case Param::retrigMode: p.retrig.mode = value > 32767 ? RetrigMode::midi : RetrigMode::note; break;
        case Param::retrigDiv:  p.retrig.div = static_cast<std::uint8_t>(legacyDivision(choiceOf(value, 6))); break;
        case Param::retrigDivision: p.retrig.div = static_cast<std::uint8_t>(choiceOf(value, divisionCount)); break;
        case Param::driveModel: p.drive.model = static_cast<DriveModel>(choiceOf(value, 7)); break;
        case Param::driveAmt:   p.drive.drive = f01(value); break;
        case Param::driveTone:  p.drive.tone = f01(value); break;
        case Param::driveLevel: p.drive.level = f01(value); break;
        case Param::outRoute:   p.out.route = static_cast<OutRoute>(choiceOf(value, 3)); break;
        case Param::outLevel:   p.out.level = f01(value); break;
        case Param::outPan:     p.out.pan = frange(value, -1.0f, 1.0f); break;
        case Param::sendChorus: p.out.chorusSend = f01(value); break;
        case Param::sendDelay:  p.out.delaySend = f01(value); break;
        default: break;
    }
}

void Engine::applyClockTick(std::uint32_t atUs) {
    // The pulse is applied on a block boundary, so the interval is taken from
    // the timestamp core 0 recorded on arrival rather than from a sample count.
    // USB MIDI delivers in 1 ms frames and can hand over several pulses at once,
    // so an implausible interval is ignored and the rest is lightly smoothed.
    if (havePulse) {
        const std::uint32_t dt = atUs - lastPulseUs;            // wraps correctly
        if (dt >= 1000 && dt <= 1000000) {                      // about 2.5..2500 BPM
            const float samples = static_cast<float>(dt) * 1e-6f * static_cast<float>(sampleRate);
            const float inc = 1.0f / (24.0f * samples);
            clockInc = clockInc > 0.0f ? clockInc + 0.25f * (inc - clockInc) : inc;
        }
    }
    lastPulseUs = atUs;
    havePulse = true;
    clockPulses++;
    // the clock's position: the pulse it is on (within a cycle every division fits), and the
    // way to the next one, filled in sample by sample at the measured rate
    clockPulse = (clockPulse + 1) % divisionCycle;
    pulseFrac = 0.0f;
    for (int i = 0; i < voiceCount; i++) {
        const Patch& p = voices[i].patch();
        if (p.retrig.mode == RetrigMode::midi && (clockPulses % divisionPulses[p.retrig.div % divisionCount]) == 0)
            retrigPending[i] = true;
        if (p.sh.clock == ShClock::midi && (clockPulses % divisionPulses[p.sh.div % divisionCount]) == 0)
            shPending[i] = true;
    }
}

void Engine::renderBlock(float* left, float* right) {
    const std::uint32_t t0 = time_us_32();

    drain();        // everything core 0 posted since the last block

    std::array<bool, voiceCount> shEdge{};
    for (int i = 0; i < voiceCount; i++) {
        if (retrigPending[i]) { voices[i].retrigger(); retrigPending[i] = false; }
        shEdge[i] = shPending[i];
        shPending[i] = false;
    }

    // One stage at a time across the whole block, rather than every stage for
    // every sample: each stage keeps its own state and coefficients hot, and
    // the per-stage cost can be measured (see loadPercent / stageLoad).
    for (int n = 0; n < audioBlock; n++) {
        busL[n] = busR[n] = busChorus[n] = busDelay[n] = 0.0f;
        if (clockRunning) {   // a pulse's way along, never past the next one (it resets it)
            pulseFrac += clockInc * 24.0f;
            if (pulseFrac > 0.999f) pulseFrac = 0.999f;
        }
        clockAt[n] = static_cast<float>(clockPulse) + pulseFrac;   // in pulses, 0 .. divisionCycle
    }

    std::uint32_t actives = 0;
    for (int i = 0; i < voiceCount; i++) {
        if (!voices[i].active()) continue;
        actives++;
        voices[i].renderBlock(voiceBuf.data(), audioBlock, clockAt[0], shEdge[i]);
        const Mixer::Gains g = Mixer::gainsFor(voices[i].patch().out);
        for (int n = 0; n < audioBlock; n++) {
            const float s = voiceBuf[n];
            busL[n] += s * g.left;
            busR[n] += s * g.right;
            busChorus[n] += s * g.chorus;
            busDelay[n] += s * g.delay;
        }
    }
    const std::uint32_t t1 = time_us_32();

    // Both global effects are skipped while nothing is being sent to them and
    // their lines have emptied - which is the default, since the per-voice
    // sends start at zero. Together they are a quarter of the CPU otherwise.
    bool chorusSend = false, delaySend = false;
    for (int n = 0; n < audioBlock; n++) {
        chorusSend = chorusSend || busChorus[n] != 0.0f;
        delaySend = delaySend || busDelay[n] != 0.0f;
    }

    if (chorusSend || !chorus.idle())
        chorus.processBlock(busChorus.data(), busL.data(), busR.data(), audioBlock);
    const std::uint32_t t2 = time_us_32();

    if (delaySend || !bbd.idle()) {
        for (int n = 0; n < audioBlock; n++) delayR[n] = busDelay[n];
        bbd.processBlock(busDelay.data(), delayR.data(), audioBlock);   // fully wet
        for (int n = 0; n < audioBlock; n++) {
            busL[n] += busDelay[n] * delayReturn;
            busR[n] += delayR[n] * delayReturn;
        }
    }
    const std::uint32_t t3 = time_us_32();

    if (testTone > 0.0f) {      // a known signal instead of the synth
        const float step = 1000.0f / static_cast<float>(sampleRate);
        for (int n = 0; n < audioBlock; n++) {
            busL[n] = busR[n] = fast::sinTurns(tonePhase) * testTone;
            tonePhase += step;
            if (tonePhase >= 1.0f) tonePhase -= 1.0f;
        }
    }

    float blockPeak = 0.0f;
    for (int n = 0; n < audioBlock; n++) {
        left[n] = clampUnit(softLimit(busL[n] * master * outputTrim));
        right[n] = clampUnit(softLimit(busR[n] * master * outputTrim));
        const float a = left[n] < 0.0f ? -left[n] : left[n];
        const float b = right[n] < 0.0f ? -right[n] : right[n];
        if (a > blockPeak) blockPeak = a;
        if (b > blockPeak) blockPeak = b;
    }
    peak = blockPeak;

    // percent of real time: a block lasts audioBlock/sampleRate seconds
    auto pct = [](std::uint32_t us) {
        return static_cast<std::uint32_t>(static_cast<std::uint64_t>(us) * sampleRate /
                                          (audioBlock * 10000u));
    };
    load = pct(t3 - t0);
    voiceLoad = pct(t1 - t0);
    chorusLoad = pct(t2 - t1);
    delayLoad = pct(t3 - t2);
    activeCount = actives;
    blocks++;
}

}  // namespace odyssey
