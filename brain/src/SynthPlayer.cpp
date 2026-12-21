#include "SynthPlayer.hpp"

#include <algorithm>
#include <cmath>

namespace {
/// Walking more steps than this after a stall is pointless - just resync.
constexpr std::int64_t maxCatchUp = 64;
}  // namespace

SynthPlayer::SynthPlayer() = default;

SynthPattern& SynthPlayer::pattern(int voice)
{
    return patterns[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))];
}

const SynthPattern& SynthPlayer::pattern(int voice) const
{
    return patterns[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))];
}

int SynthPlayer::currentStep(int voice) const
{
    return voices[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))].step;
}

bool SynthPlayer::muted(int voice) const
{
    return voices[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))].mute;
}

void SynthPlayer::setMuted(int voice, bool mute)
{
    voices[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))].mute = mute;
}

void SynthPlayer::setPoly(int voice, bool on) { voices[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))].poly = on; }

bool SynthPlayer::poly(int voice) const { return voices[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))].poly; }

void SynthPlayer::setDiverted(int voice, bool on)
{
    VoiceState& v = voices[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))];
    v.divert = on;
}

bool SynthPlayer::diverted(int voice) const
{
    return voices[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))].divert;
}

int SynthPlayer::divertedNote(int voice) const
{
    return voices[static_cast<std::size_t>(std::clamp(voice, 0, voiceCount - 1))].lastNote;
}

void SynthPlayer::releaseDue(int voice, std::int64_t absStep, OdysseyLink& link)
{
    VoiceState& v = voices[static_cast<std::size_t>(voice)];
    for (Sounding& s : v.sounding) {
        if (s.pitch < 0 || s.endStep > absStep) continue;
        if (!v.divert) link.noteOff(voice, s.pitch);
        s.pitch = -1;
    }
}

void SynthPlayer::startAt(int voice, std::int64_t absStep, OdysseyLink& link)
{
    VoiceState& v = voices[static_cast<std::size_t>(voice)];
    const SynthPattern& p = patterns[static_cast<std::size_t>(voice)];
    const int step = static_cast<int>(absStep % p.length());
    v.step = step;
    if (v.mute) return;

    p.soundingAt(step, scratch);
    for (int index : scratch) {
        const SynthPattern::Note& n = p.notes()[static_cast<std::size_t>(index)];

        // A drawn note is one note whose pitch moves. The board has no way yet to bend a
        // held note, so the pitch is followed by releasing and re-pressing when the line
        // crosses into the next semitone - and only then, so a flat stretch of the line
        // is one held note rather than a note per step.
        if (n.glides() && step > n.start && step < n.end()) {
            const int now = static_cast<int>(std::lround(n.pitchAt(step)));
            const int before = static_cast<int>(std::lround(n.pitchAt(step - 1)));
            if (now == before) continue;                // the line has not moved a semitone
            for (Sounding& s : v.sounding) {
                if (s.pitch != before) continue;
                if (!v.divert) {
                    link.noteOff(voice, s.pitch);
                    link.noteOn(voice, now, n.velocity);
                } else {
                    v.lastNote = now;
                }
                s.pitch = now;
                break;
            }
            continue;
        }

        if (n.start != step) continue;                  // only notes that begin here
        if (!v.poly && !p.audibleAt(index, step)) continue;        // the board would not sound it anyway

        Sounding* slot = nullptr;
        for (Sounding& s : v.sounding)
            if (s.pitch < 0) { slot = &s; break; }
        if (slot == nullptr) continue;                  // more than the voice can hold

        const int pitch = n.glides() ? static_cast<int>(std::lround(n.pitchAt(step))) : n.pitch;
        if (v.divert)
            v.lastNote = pitch;         // the sequencer reads this as a transposition
        else
            link.noteOn(voice, pitch, n.velocity);
        slot->pitch = pitch;
        slot->endStep = absStep + n.length;
    }
}

void SynthPlayer::update(std::int64_t tick, bool running, OdysseyLink& link)
{
    if (!running) {
        if (wasRunning) stopAll(link);
        wasRunning = false;
        lastTick = -1;
        for (VoiceState& v : voices) v.step = -1;
        return;
    }

    if (!wasRunning) {          // starting: line up without firing the whole roll
        wasRunning = true;
        lastTick = tick - 1;
    }

    for (int voice = 0; voice < voiceCount; ++voice) {
        const SynthPattern& p = patterns[static_cast<std::size_t>(voice)];
        const int perStep = p.ticksPerStep();
        const std::int64_t nowStep = tick / perStep;
        const std::int64_t thenStep = lastTick < 0 ? nowStep - 1 : lastTick / perStep;
        if (nowStep == thenStep) {
            // no new step for this voice, but a note may still be due to end
            releaseDue(voice, nowStep, link);
            continue;
        }
        const std::int64_t from = std::max(thenStep + 1, nowStep - maxCatchUp);
        for (std::int64_t s = from; s <= nowStep; ++s) {
            releaseDue(voice, s, link);
            startAt(voice, s, link);
        }
    }
    lastTick = tick;
}

void SynthPlayer::stopAll(OdysseyLink& link)
{
    for (int voice = 0; voice < voiceCount; ++voice) {
        VoiceState& v = voices[static_cast<std::size_t>(voice)];
        for (Sounding& s : v.sounding) {
            if (s.pitch < 0) continue;
            if (!v.divert) link.noteOff(voice, s.pitch);
            s.pitch = -1;
        }
    }
}
