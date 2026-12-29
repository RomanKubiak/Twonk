#include "LoopPlayer.hpp"

#include <cmath>

LoopPlayer::LoopPlayer() { live.fill(nullptr); }

LoopPlayer::~LoopPlayer()
{
    // whatever the audio thread was playing is ours again now that it has stopped
    for (Loop* l : live) delete l;
    Loop* back = nullptr;
    while (retired.pop(back)) delete back;
    while (incoming.pop(back)) delete back;
}

void LoopPlayer::prepare(double sampleRate) { rate = sampleRate > 0.0 ? sampleRate : 48000.0; }

bool LoopPlayer::offer(std::unique_ptr<Loop> loop)
{
    if (!loop) return true;
    Loop* raw = loop.get();
    if (!incoming.push(raw)) return false;   // full: the caller keeps it and may try again
    (void)loop.release();                    // the audio thread owns it from here
    return true;
}

void LoopPlayer::collect()
{
    Loop* done = nullptr;
    while (retired.pop(done)) delete done;
}

void LoopPlayer::takeHandovers()
{
    Loop* arriving = nullptr;
    while (incoming.pop(arriving)) {
        if (!arriving) continue;
        int n = count.load(std::memory_order_relaxed);
        bool placed = false;
        for (int i = 0; i < n; ++i)   // the same peer's older loop steps aside for this one
            if (live[static_cast<std::size_t>(i)] && live[static_cast<std::size_t>(i)]->user == arriving->user) {
                Loop* old = live[static_cast<std::size_t>(i)];
                live[static_cast<std::size_t>(i)] = arriving;
                if (!retired.push(old)) delete old;   // nowhere to send it back: freeing here is the
                                                      // lesser evil, and the queue is never that full
                placed = true;
                break;
            }
        if (placed) continue;
        if (n >= maxLoops) {   // no room: the newest loop is the one worth keeping
            if (!retired.push(arriving)) delete arriving;
            continue;
        }
        live[static_cast<std::size_t>(n)] = arriving;
        count.store(n + 1, std::memory_order_release);
    }
}

void LoopPlayer::render(juce::AudioBuffer<float>& out, double ppq, double hostBpm, bool playing, float level)
{
    takeHandovers();
    if (!playing || hostBpm <= 0.0 || level <= 0.0f) return;

    const int frames = out.getNumSamples();
    const int outChannels = out.getNumChannels();
    if (frames <= 0 || outChannels <= 0) return;

    const int n = count.load(std::memory_order_acquire);

    // Solo first, because it decides what mute even means: with one peer soloed the rest are out
    // whatever their own switch says.
    bool anySoloed = false;
    for (int i = 0; i < n; ++i)
        if (const Loop* loop = live[static_cast<std::size_t>(i)]; loop && loop->soloed.load(std::memory_order_relaxed)) {
            anySoloed = true;
            break;
        }

    for (int i = 0; i < n; ++i) {
        const Loop* loop = live[static_cast<std::size_t>(i)];
        if (!loop) continue;
        if (anySoloed ? !loop->soloed.load(std::memory_order_relaxed) : loop->muted.load(std::memory_order_relaxed))
            continue;
        const float gain = loop->gain.load(std::memory_order_relaxed) * level;
        if (gain <= 0.0f) continue;

        const int length = loop->audio.getNumSamples();
        const int channels = loop->audio.getNumChannels();
        if (length <= 1 || channels <= 0) continue;

        // Where this loop is, from the host's position alone: a loop is `beats` long whatever its
        // tempo, so the fraction through the bar grid is the fraction through the file.
        const double beats = loop->beats();
        if (beats <= 0.0) continue;
        double through = std::fmod(ppq, beats);
        if (through < 0.0) through += beats;

        // One output sample is this much of the file. At the session's tempo it is exactly one
        // sample; at another it is the ratio between them, which keeps the loop locked to the bar
        // at the cost of its pitch - better than letting it slide out of time.
        const double step = loop->bpm > 0.0 ? hostBpm / loop->bpm : 1.0;
        double at = through / beats * static_cast<double>(length);

        for (int c = 0; c < outChannels; ++c) {
            const float* from = loop->audio.getReadPointer(juce::jmin(c, channels - 1));
            float* to = out.getWritePointer(c);
            double here = at;
            for (int s = 0; s < frames; ++s) {
                const auto whole = static_cast<int>(here);
                const auto part = static_cast<float>(here - static_cast<double>(whole));
                const int a = whole % length;
                const int b = (a + 1) % length;
                to[s] += (from[a] + (from[b] - from[a]) * part) * gain;
                here += step;
                if (here >= static_cast<double>(length)) here -= static_cast<double>(length);
            }
        }
    }
}

int LoopPlayer::describe(std::array<Entry, maxLoops>& into) const
{
    const int n = count.load(std::memory_order_acquire);
    int written = 0;
    for (int i = 0; i < n && written < maxLoops; ++i) {
        const Loop* loop = live[static_cast<std::size_t>(i)];
        if (!loop) continue;
        Entry& e = into[static_cast<std::size_t>(written++)];
        e.id = loop->id;
        e.user = loop->user;
        e.bars = loop->bars;
        e.beatsPerBar = loop->beatsPerBar;
        e.bpm = loop->bpm;
        e.seconds = rate > 0.0 ? static_cast<double>(loop->audio.getNumSamples()) / rate : 0.0;
        e.gain = loop->gain.load(std::memory_order_relaxed);
        e.muted = loop->muted.load(std::memory_order_relaxed);
        e.soloed = loop->soloed.load(std::memory_order_relaxed);
    }
    return written;
}

void LoopPlayer::setGain(const std::string& user, float gain)
{
    const int n = count.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        if (Loop* loop = live[static_cast<std::size_t>(i)]; loop && loop->user == user)
            loop->gain.store(juce::jlimit(0.0f, 4.0f, gain), std::memory_order_relaxed);
}

void LoopPlayer::setMuted(const std::string& user, bool muted)
{
    const int n = count.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        if (Loop* loop = live[static_cast<std::size_t>(i)]; loop && loop->user == user)
            loop->muted.store(muted, std::memory_order_relaxed);
}

void LoopPlayer::setSoloed(const std::string& user, bool soloed)
{
    const int n = count.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        if (Loop* loop = live[static_cast<std::size_t>(i)]; loop && loop->user == user)
            loop->soloed.store(soloed, std::memory_order_relaxed);
}

bool LoopPlayer::has(const std::string& id) const
{
    const int n = count.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        if (const Loop* loop = live[static_cast<std::size_t>(i)]; loop && loop->id == id) return true;
    return false;
}
