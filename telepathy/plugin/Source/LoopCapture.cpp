#include "LoopCapture.hpp"

#include <cmath>

void LoopCapture::prepare(double sampleRate, int inputChannels)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    channels = juce::jlimit(1, 2, inputChannels);
    resize(120.0, 4);
}

void LoopCapture::setBars(int count) { wantedBars.store(juce::jlimit(1, 16, count), std::memory_order_relaxed); }

void LoopCapture::setArmed(bool armed)
{
    on.store(armed, std::memory_order_relaxed);
    if (!armed) through.store(0.0, std::memory_order_relaxed);
}

void LoopCapture::resize(double bpm, int beatsPerBar)
{
    const double safeBpm = bpm > 20.0 ? bpm : 120.0;
    const int count = wantedBars.load(std::memory_order_relaxed);
    const double seconds = static_cast<double>(count) * static_cast<double>(beatsPerBar) * 60.0 / safeBpm;
    // a quarter again, so a tempo that drops a little during a take still fits
    const int frames = static_cast<int>(std::ceil(seconds * rate * 1.25)) + 64;
    for (Slot& s : slots)
        if (s.audio.getNumSamples() < frames || s.audio.getNumChannels() != channels)
            s.audio.setSize(channels, frames, false, true, false);
}

void LoopCapture::process(const juce::AudioBuffer<float>& in, double ppq, double bpm, bool playing, int beatsPerBar)
{
    if (!on.load(std::memory_order_relaxed) || !playing || bpm <= 0.0) {
        if (taking) {   // the transport stopped part way: that is not a loop
            taking = false;
            lost.fetch_add(1, std::memory_order_relaxed);
            through.store(0.0, std::memory_order_relaxed);
        }
        return;
    }

    const int frames = in.getNumSamples();
    if (frames <= 0) return;
    const double beatsPerFrame = bpm / 60.0 / rate;
    const int count = taking ? takeBars : wantedBars.load(std::memory_order_relaxed);
    const double length = static_cast<double>(count) * static_cast<double>(beatsPerBar);

    if (!taking) {
        // start on the next bar line of the grid this loop would sit on
        const double into = std::fmod(ppq, length);
        const double untilNext = into <= 0.0 ? 0.0 : length - into;
        const double framesUntil = untilNext / beatsPerFrame;
        if (framesUntil > static_cast<double>(frames)) return;   // not this block
        Slot& slot = slots[static_cast<std::size_t>(filling.load(std::memory_order_relaxed))];
        if (slot.full.load(std::memory_order_acquire)) return;   // still being sent: wait for the next one
        taking = true;
        takeBars = count;
        wrote = 0;
        startPpq = ppq + untilNext;
        slot.bpm = bpm;
        slot.bars = count;
        slot.beatsPerBar = beatsPerBar;
        slot.tick = startPpq * 24.0;   // the transport's ticks, as the protocol counts them
        const auto skip = static_cast<int>(framesUntil);
        const int take = juce::jmin(frames - skip, slot.audio.getNumSamples());
        for (int c = 0; c < channels; ++c)
            slot.audio.copyFrom(c, 0, in, juce::jmin(c, in.getNumChannels() - 1), skip, take);
        wrote = take;
        through.store(0.0, std::memory_order_relaxed);
        return;
    }

    Slot& slot = slots[static_cast<std::size_t>(filling.load(std::memory_order_relaxed))];
    const int room = slot.audio.getNumSamples() - wrote;
    const auto wanted = static_cast<int>(std::llround(length / beatsPerFrame));
    const int left = juce::jmax(0, wanted - wrote);
    const int take = juce::jmin(frames, juce::jmin(room, left));
    for (int c = 0; c < channels; ++c)
        slot.audio.copyFrom(c, wrote, in, juce::jmin(c, in.getNumChannels() - 1), 0, take);
    wrote += take;
    through.store(wanted > 0 ? static_cast<double>(wrote) / static_cast<double>(wanted) : 0.0,
                  std::memory_order_relaxed);

    if (take < frames && room <= frames - take) {   // it did not fit: the tempo moved too far
        taking = false;
        lost.fetch_add(1, std::memory_order_relaxed);
        through.store(0.0, std::memory_order_relaxed);
        return;
    }
    if (wrote >= wanted && wanted > 0) {   // a whole loop, heard from one bar line to the next
        slot.frames = wrote;
        slot.full.store(true, std::memory_order_release);
        filling.store(1 - filling.load(std::memory_order_relaxed), std::memory_order_relaxed);
        taking = false;
        wrote = 0;
        through.store(0.0, std::memory_order_relaxed);
    }
}

bool LoopCapture::finished(Take& out)
{
    for (Slot& s : slots) {
        if (!s.full.load(std::memory_order_acquire)) continue;
        out.audio = &s.audio;
        out.frames = s.frames;
        out.bpm = s.bpm;
        out.bars = s.bars;
        out.beatsPerBar = s.beatsPerBar;
        out.tick = s.tick;
        return true;
    }
    return false;
}

void LoopCapture::doneWith(const Take& take)
{
    for (Slot& s : slots)
        if (&s.audio == take.audio) s.full.store(false, std::memory_order_release);
}

double LoopCapture::progress() const { return through.load(std::memory_order_relaxed); }
