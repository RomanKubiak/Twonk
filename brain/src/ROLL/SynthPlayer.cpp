#include "SynthPlayer.hpp"

#include <algorithm>
#include <cmath>

/// @file SynthPlayer.cpp
/// @brief The rolls played on the audio clock.

namespace {
std::size_t clampVoice(int voice) { return static_cast<std::size_t>(std::clamp(voice, 0, SynthPlayer::voiceCount - 1)); }
}  // namespace

SynthPattern& SynthPlayer::pattern(int voice) { return patterns[clampVoice(voice)]; }
const SynthPattern& SynthPlayer::pattern(int voice) const { return patterns[clampVoice(voice)]; }
double SynthPlayer::heard(int voice) const { return voices[clampVoice(voice)].position; }
int SynthPlayer::currentStep(int voice) const { return static_cast<int>(std::floor(heard(voice))); }
bool SynthPlayer::muted(int voice) const { return voices[clampVoice(voice)].mute; }
void SynthPlayer::setMuted(int voice, bool mute) { voices[clampVoice(voice)].mute = mute; }
void SynthPlayer::setPoly(int voice, bool on) { voices[clampVoice(voice)].poly = on; }
bool SynthPlayer::poly(int voice) const { return voices[clampVoice(voice)].poly; }

bool SynthPlayer::sounding(int voice, std::uint32_t id) const
{
    const auto& on = voices[clampVoice(voice)].on;
    return std::any_of(on.begin(), on.end(), [&](const Sounding& s) { return s.id == id; });
}

void SynthPlayer::letGo(int voice, const Sounding& s, std::int64_t frame, std::int64_t now, Out& out)
{
    // never before its own start, which may still be on its way
    frame = std::max(frame, s.frame + 32);
    const std::uint64_t at = frame <= now ? 0 : static_cast<std::uint64_t>(frame);
    if (s.pitch >= 0) out.off(voice, s.pitch, at);
    if (s.key != 0) out.end(voice, s.key, at);
}

/// Ends and the steps of drawn lines up to @p tick.
void SynthPlayer::advance(int voice, double tick, Out& out, std::int64_t now, const TransportLine::Snapshot& line)
{
    const SynthPattern& p = patterns[static_cast<std::size_t>(voice)];
    std::vector<Sounding>& on = voices[static_cast<std::size_t>(voice)].on;
    const double tps = p.ticksPerStep(), perFine = tps / SynthPattern::fine, hair = 0.001 * line.rate;
    for (std::size_t i = 0; i < on.size();) {
        Sounding& s = on[i];
        const SynthPattern::Note* n = p.find(s.id);
        const double end = n ? s.from + n->span * perFine : -1.0;   // deleted: it ends now
        // A drawn note is one note whose pitch moves. The board has no way yet to bend a held note, so the pitch is
        // followed by releasing and re-pressing when the line crosses into the next semitone - and only then, so a flat
        // stretch of the line is one held note rather than a note per step.
        if (n && n->glides() && s.pitch >= 0)
            while (s.from + (s.glided + 1) * tps <= std::min(tick, end - 1e-6) + 1e-9) {
                ++s.glided;
                const int to = static_cast<int>(std::lround(n->pitchIn(s.glided)));
                if (to == s.pitch) continue;
                const auto frame = static_cast<std::int64_t>(std::llround(line.frameAt(s.from + s.glided * tps)));
                const std::uint64_t at = frame <= now ? 0 : static_cast<std::uint64_t>(frame);
                out.off(voice, s.pitch, at == 0 ? 0 : static_cast<std::uint64_t>(std::max<std::int64_t>(1, frame - static_cast<std::int64_t>(hair))));
                out.on(voice, to, s.velocity, at);
                s.pitch = to;
            }
        if (end > tick + 1e-6) {
            ++i;
            continue;
        }
        letGo(voice, s, n ? static_cast<std::int64_t>(std::llround(line.frameAt(end) - hair)) : 0, now, out);
        on.erase(on.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

void SynthPlayer::pump(Out& out, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line)
{
    lastNow = now;
    if (!line.running) {
        if (going) silence(out);
        for (VoiceState& v : voices) v.position = -1.0;
        return;
    }
    const double nowTick = line.tickAt(now), until = line.tickAt(horizon), slack = 0.1 * line.rate * line.ticksPerFrame();
    if (going && (doneTo > until + slack || doneTo < nowTick - slack)) silence(out);   // a jump, a stall
    if (!going) doneTo = nowTick - 1e-5;
    going = true;
    for (int voice = 0; voice < voiceCount; ++voice) {
        const SynthPattern& p = patterns[static_cast<std::size_t>(voice)];
        VoiceState& v = voices[static_cast<std::size_t>(voice)];
        const double perFine = static_cast<double>(p.ticksPerStep()) / SynthPattern::fine, period = static_cast<double>(p.fineLength()) * perFine;
        v.position = nowTick < 0.0 ? -1.0 : std::fmod(nowTick, period) / p.ticksPerStep();
        hits.clear();
        if (!v.mute && until > doneTo)
            for (int i = 0; i < static_cast<int>(p.notes().size()); ++i) {
                const SynthPattern::Note& n = p.notes()[static_cast<std::size_t>(i)];
                if (n.at >= p.fineLength()) continue;   // past the roll's end
                const double at = n.at * perFine;
                for (double k = std::max(0.0, std::floor((doneTo - at) / period)); k * period + at <= until; k += 1.0)
                    if (const double tick = k * period + at; tick > doneTo) hits.push_back({tick, i});
            }
        std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.tick < b.tick; });
        for (const Hit& h : hits) {
            advance(voice, h.tick, out, now, line);
            if (lets && !lets(voice, h.tick)) continue;
            const SynthPattern::Note& n = p.notes()[static_cast<std::size_t>(h.index)];
            const bool plays = !(n.sound.on() && n.sound.alone);
            if (plays && !v.poly && !p.audible(h.index) && !n.sound.on() && n.events.empty()) continue;   // the board would not sound it
            const auto frame = std::max<std::int64_t>(1, std::llround(line.frameAt(h.tick)));
            Sounding s;
            s.id = n.id, s.velocity = n.velocity, s.from = h.tick, s.frame = frame;
            s.pitch = plays && (v.poly || p.audible(h.index)) ? static_cast<int>(std::lround(n.pitchIn(0))) : -1;
            if (v.on.size() >= static_cast<std::size_t>(maxSounding)) continue;   // more than the voice can hold
            for (std::size_t i = 0; i < v.on.size();) {   // the same key, or the note's last time round
                Sounding& o = v.on[i];
                if (o.id != n.id && (s.pitch < 0 || o.pitch != s.pitch)) { ++i; continue; }
                letGo(voice, o, frame - static_cast<std::int64_t>(0.001 * line.rate), now, out);
                v.on.erase(v.on.begin() + static_cast<std::ptrdiff_t>(i));
            }
            if (n.sound.on() || !n.events.empty()) out.begin(voice, n, s.key = ++keys, static_cast<std::uint64_t>(frame));
            if (s.pitch >= 0) out.on(voice, s.pitch, n.velocity, static_cast<std::uint64_t>(frame));
            v.on.push_back(s);
        }
        advance(voice, until, out, now, line);
    }
    doneTo = std::max(doneTo, until);
}

void SynthPlayer::silence(Out& out)
{
    for (int voice = 0; voice < voiceCount; ++voice) {
        for (const Sounding& s : voices[static_cast<std::size_t>(voice)].on) letGo(voice, s, 0, lastNow, out);
        voices[static_cast<std::size_t>(voice)].on.clear();
    }
    going = false;
}
