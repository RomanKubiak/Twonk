#include "ChipRack.hpp"

#include <algorithm>

ChipRack::ChipRack()
{
    for (Slot& s : rack) s.voiceKey.fill(-1);
}

ChipRack::~ChipRack() = default;

void ChipRack::setSampleRate(double r)
{
    if (r <= 0.0) return;
    const std::lock_guard<std::mutex> guard(swapLock);
    rate = r;
    for (Slot& s : rack)
        if (s.chip) s.chip->setRate(r);
}

void ChipRack::setType(int slot, chip::Type t)
{
    if (slot < 0 || slot >= slots) return;
    Slot& s = rack[static_cast<std::size_t>(slot)];
    if (s.type.load() == static_cast<int>(t)) return;
    std::unique_ptr<chip::Chip> fresh = chip::make(t);   // made here, not on the audio thread
    if (fresh) fresh->setRate(rate);
    {
        const std::lock_guard<std::mutex> guard(swapLock);
        std::swap(s.chip, fresh);
        s.type.store(static_cast<int>(t));
        s.fresh = true;
        s.voiceKey.fill(-1);
        s.sounding.store(0);
    }
    // the old chip goes here, off the audio thread
}

chip::Type ChipRack::type(int slot) const
{
    return slot >= 0 && slot < slots ? static_cast<chip::Type>(rack[static_cast<std::size_t>(slot)].type.load()) : chip::Type::none;
}

void ChipRack::setParam(int slot, int index, int value)
{
    if (slot < 0 || slot >= slots || index < 0 || index >= chip::maxParams) return;
    Slot& s = rack[static_cast<std::size_t>(slot)];
    s.values[static_cast<std::size_t>(index)].store(value, std::memory_order_relaxed);
    s.generation.fetch_add(1, std::memory_order_release);
}

void ChipRack::note(int slot, int key, int velocity, std::uint64_t frame)
{
    if (slot < 0 || slot >= slots) return;
    Slot& s = rack[static_cast<std::size_t>(slot)];
    const std::lock_guard<std::mutex> guard(s.queueLock);
    if (s.queue.size() < 256) s.queue.push_back({key, velocity, frame});
}

void ChipRack::allNotesOff(int slot)
{
    note(slot, -1, 0);   // key -1: every voice
}

int ChipRack::sounding(int slot) const
{
    return slot >= 0 && slot < slots ? rack[static_cast<std::size_t>(slot)].sounding.load(std::memory_order_relaxed) : 0;
}

void ChipRack::start(Slot& s, int key, int velocity)
{
    const int count = std::min(s.chip->voices(), static_cast<int>(s.voiceKey.size()));
    if (count <= 0) return;
    int use = -1;
    for (int v = 0; v < count && use < 0; ++v)   // the same key again: the same voice
        if (s.voiceKey[static_cast<std::size_t>(v)] == key) use = v;
    for (int v = 0; v < count && use < 0; ++v)
        if (s.voiceKey[static_cast<std::size_t>(v)] < 0) use = v;
    if (use < 0) {   // all busy: the oldest gives way
        use = 0;
        for (int v = 1; v < count; ++v)
            if (s.voiceAge[static_cast<std::size_t>(v)] < s.voiceAge[static_cast<std::size_t>(use)]) use = v;
    }
    s.voiceKey[static_cast<std::size_t>(use)] = key;
    s.voiceAge[static_cast<std::size_t>(use)] = ++s.age;
    s.chip->noteOn(use, key, velocity);
}

void ChipRack::stop(Slot& s, int key)
{
    const int count = std::min(s.chip->voices(), static_cast<int>(s.voiceKey.size()));
    for (int v = 0; v < static_cast<int>(s.voiceKey.size()); ++v) {
        int& k = s.voiceKey[static_cast<std::size_t>(v)];
        if (k < 0 || (key >= 0 && k != key)) continue;
        k = -1;
        if (v < count) s.chip->noteOff(v);
    }
}

bool ChipRack::render(int slot, float* left, float* right, unsigned int frames, std::uint64_t blockStart)
{
    std::fill(left, left + frames, 0.0f);
    std::fill(right, right + frames, 0.0f);
    if (slot < 0 || slot >= slots) return false;
    std::unique_lock<std::mutex> guard(swapLock, std::try_to_lock);
    if (!guard.owns_lock()) return false;   // a chip is being swapped in: a block of silence
    Slot& s = rack[static_cast<std::size_t>(slot)];
    if (!s.chip) return false;

    // the knobs that moved, or all of them for a new chip
    const std::uint32_t gen = s.generation.load(std::memory_order_acquire);
    if (s.fresh || gen != s.appliedGeneration) {
        const int count = static_cast<int>(chip::params(static_cast<chip::Type>(s.type.load())).size());
        for (int i = 0; i < count; ++i) {
            const int value = s.values[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
            if (s.fresh || value != s.applied[static_cast<std::size_t>(i)]) {
                s.applied[static_cast<std::size_t>(i)] = value;
                s.chip->setParam(i, value);
            }
        }
        s.appliedGeneration = gen;
        s.fresh = false;
    }

    // the notes that came in
    // (the ones for a later block go back; the queue keeps its order, so they stay in time)
    {
        std::unique_lock<std::mutex> q(s.queueLock, std::try_to_lock);
        if (q.owns_lock()) {
            s.taken.insert(s.taken.end(), s.queue.begin(), s.queue.end());
            s.queue.clear();
        }
    }
    // this block's in frame order, the chip rendered up to each one's sample
    std::stable_sort(s.taken.begin(), s.taken.end(), [](const Event& a, const Event& b) { return a.at < b.at; });
    const std::uint64_t blockEnd = blockStart + frames;
    unsigned int done = 0;
    std::size_t used = 0;
    for (; used < s.taken.size(); ++used) {
        const Event& e = s.taken[used];
        if (e.at != 0 && e.at >= blockEnd) break;
        const unsigned int at = e.at > blockStart ? static_cast<unsigned int>(e.at - blockStart) : 0u;
        if (at > done) {
            s.chip->render(left + done, right + done, at - done);
            done = at;
        }
        if (e.velocity > 0) start(s, e.key, e.velocity);
        else stop(s, e.key);
    }
    s.taken.erase(s.taken.begin(), s.taken.begin() + static_cast<std::ptrdiff_t>(used));
    if (done < frames)
        s.chip->render(left + done, right + done, frames - done);
    int on = 0;
    for (int k : s.voiceKey) on += k >= 0;
    s.sounding.store(on, std::memory_order_relaxed);
    return true;
}
