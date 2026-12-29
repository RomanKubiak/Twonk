#include "SynthPattern.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

/// @file SynthPattern.cpp
/// @brief A roll's notes: added, moved, cut to make room.

int SynthPattern::Note::end() const { return std::max(start() + 1, (finish() + fine / 2) / fine); }

float SynthPattern::Note::pitchIn(int step) const
{
    if (glide.empty()) return static_cast<float>(pitch);
    return glide[static_cast<std::size_t>(std::clamp(step, 0, static_cast<int>(glide.size()) - 1))];
}

const SynthPattern::Event* SynthPattern::Note::event(const std::string& target) const
{
    for (const Event& e : events)
        if (e.target == target) return &e;
    return nullptr;
}

void SynthPattern::Note::setEvent(const std::string& target, float value)
{
    value = std::clamp(value, 0.0f, 1.0f);
    for (Event& e : events)
        if (e.target == target) { e.value = value; return; }
    events.push_back({target, value});
}

void SynthPattern::Note::dropEvent(const std::string& target)
{
    events.erase(std::remove_if(events.begin(), events.end(), [&](const Event& e) { return e.target == target; }), events.end());
}

void SynthPattern::setLength(int steps) { stepCount = std::clamp(steps, 1, maxSteps); }

void SynthPattern::setDivision(int index) { divisionIndex = std::clamp(index, 0, static_cast<int>(divisions.size()) - 1); }

void SynthPattern::twice()
{
    const int by = fineLength();
    setLength(stepCount * 2);
    std::vector<Note> all;
    for (const Note& n : noteList)
        if (n.at < by) all.push_back(n);   // what lay past the end was not heard: it does not come in now
    for (std::size_t i = 0, count = all.size(); i < count; ++i) {
        Note n = all[i];
        if (n.finish() > by) all[i].span = std::max(shortest, by - n.at);
        n.id = 0, n.at += by;
        all.push_back(std::move(n));
    }
    replace(std::move(all));
}

SynthPattern::Note SynthPattern::fitted(Note n) const
{
    n.velocity = std::clamp(n.velocity, 1, 127);
    n.at = std::clamp(n.at, 0, fineLength() - shortest);
    n.span = std::clamp(n.span, shortest, std::max(shortest, fineLength() - n.at));
    if (n.glides()) {
        for (float& v : n.glide) v = std::clamp(v, static_cast<float>(lowestPitch), static_cast<float>(highestPitch));
        n.pitch = static_cast<int>(std::lround(n.glide.front()));
    }
    n.pitch = std::clamp(n.pitch, lowestPitch, highestPitch);
    return n;
}

void SynthPattern::replace(std::vector<Note> notes, const std::vector<std::uint32_t>& first)
{
    if (notes.size() > maxNotes) notes.resize(maxNotes);
    for (Note& n : notes) {
        // a note past the end (the roll was made shorter) keeps its place, for when it is longer again
        if (n.at < fineLength()) n = fitted(std::move(n));
        if (n.id == 0) n.id = ++lastId;
        lastId = std::max(lastId, n.id);
    }
    const auto leads = [&](const Note& n) { return std::find(first.begin(), first.end(), n.id) != first.end(); };
    // a row holds no overlaps. Drawn lines cross rows: they lie over the rest
    std::vector<bool> gone(notes.size(), false);
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < notes.size(); ++i)
        if (!notes[i].glides()) order.push_back(i);
    std::vector<char> lead(notes.size());
    for (const std::size_t i : order) lead[i] = leads(notes[i]) ? 1 : 0;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        if (notes[a].pitch != notes[b].pitch) return notes[a].pitch < notes[b].pitch;
        return notes[a].at < notes[b].at;
    });
    std::size_t last = notes.size();   // the one before on this row, that is still there
    for (const std::size_t i : order) {
        if (last < notes.size() && notes[last].pitch == notes[i].pitch && notes[last].finish() > notes[i].at) {
            Note &a = notes[last], &b = notes[i];
            if (lead[last] && !lead[i]) {   // the one that was there gives way: its head goes, or all of it
                gone[i] = true;
                continue;
            }
            if (b.at - a.at < shortest) gone[last] = true;   // on the same spot: the later of the two in the list stays
            else a.span = b.at - a.at;
        }
        last = i;
    }
    std::vector<Note> kept;
    kept.reserve(notes.size());
    for (std::size_t i = 0; i < notes.size(); ++i)
        if (!gone[i]) kept.push_back(std::move(notes[i]));
    noteList = std::move(kept);
}

std::uint32_t SynthPattern::place(Note note)
{
    if (noteList.size() >= maxNotes || note.at < 0 || note.at >= fineLength() || note.pitch < lowestPitch || note.pitch > highestPitch) return 0;
    note = fitted(std::move(note));
    if (note.id == 0 || indexOf(note.id) >= 0) note.id = ++lastId;
    lastId = std::max(lastId, note.id);
    const std::uint32_t id = note.id;
    std::vector<Note> all = noteList;
    all.push_back(std::move(note));
    replace(std::move(all), {id});
    return id;
}

int SynthPattern::indexOf(std::uint32_t id) const
{
    for (std::size_t i = 0; i < noteList.size(); ++i)
        if (noteList[i].id == id) return static_cast<int>(i);
    return -1;
}

const SynthPattern::Note* SynthPattern::find(std::uint32_t id) const
{
    const int i = indexOf(id);
    return i < 0 ? nullptr : &noteList[static_cast<std::size_t>(i)];
}

int SynthPattern::under(int at, int pitch) const
{
    for (std::size_t i = noteList.size(); i-- > 0;) {
        const Note& n = noteList[i];
        if (at < n.at || at >= n.finish()) continue;
        if (static_cast<int>(std::lround(n.pitchIn((at - n.at) / fine))) == pitch) return static_cast<int>(i);
    }
    return -1;
}

int SynthPattern::addGlide(int step, const std::vector<float>& pitches, int velocity, bool clearOverlap)
{
    if (pitches.empty() || step < 0 || step >= stepCount) return -1;
    if (noteList.size() >= maxNotes) return -1;
    const int length = std::min(static_cast<int>(pitches.size()), stepCount - step);
    if (clearOverlap) {
        // Mono: the line replaces whatever it crosses, wherever that is on the roll -
        // not just on one row, since a drawn line moves between rows.
        const int from = step * fine, to = (step + length) * fine;
        noteList.erase(std::remove_if(noteList.begin(), noteList.end(), [&](const Note& n) { return n.finish() > from && n.at < to; }), noteList.end());
    }
    Note n;
    n.velocity = velocity;
    n.at = step * fine;
    n.span = length * fine;
    n.glide.assign(pitches.begin(), pitches.begin() + length);
    n = fitted(std::move(n));
    n.id = ++lastId;
    noteList.push_back(std::move(n));
    return static_cast<int>(noteList.size()) - 1;
}

int SynthPattern::findAt(int step, int pitch) const
{
    for (std::size_t i = 0; i < noteList.size(); ++i) {
        const Note& n = noteList[i];
        if (step < n.start() || step >= n.end()) continue;
        // a drawn note is wherever its line has got to by this step
        if (static_cast<int>(std::lround(n.pitchAt(step))) == pitch) return static_cast<int>(i);
    }
    return -1;
}

int SynthPattern::add(int step, int pitch, int length, int velocity)
{
    if (pitch < lowestPitch || pitch > highestPitch) return -1;
    if (step < 0 || step >= stepCount) return -1;
    Note n;
    n.pitch = pitch;
    n.velocity = velocity;
    n.at = step * fine;
    n.span = std::max(1, std::min(length, stepCount - step)) * fine;
    // what starts under it goes, what is held into it is cut (as @ref replace does it, but for one it covers whole)
    const int from = n.at, to = n.finish();
    noteList.erase(std::remove_if(noteList.begin(), noteList.end(),
                                  [&](const Note& o) { return !o.glides() && o.pitch == pitch && o.at >= from && o.at < to; }),
                   noteList.end());
    return indexOf(place(std::move(n)));
}

void SynthPattern::removeAt(int index)
{
    if (index < 0 || index >= static_cast<int>(noteList.size())) return;
    noteList.erase(noteList.begin() + index);
}

bool SynthPattern::removeAt(int step, int pitch)
{
    const int at = findAt(step, pitch);
    if (at < 0) return false;
    removeAt(at);
    return true;
}

void SynthPattern::setNoteLength(int index, int length)
{
    if (index < 0 || index >= static_cast<int>(noteList.size())) return;
    std::vector<Note> all = noteList;
    Note& n = all[static_cast<std::size_t>(index)];
    n.span = std::max(1, std::min(length, stepCount - n.start())) * fine;
    const std::uint32_t id = n.id;
    replace(std::move(all), {id});   // lengthened, it clears the row ahead
}

void SynthPattern::setNoteVelocity(int index, int velocity)
{
    if (index < 0 || index >= static_cast<int>(noteList.size())) return;
    noteList[static_cast<std::size_t>(index)].velocity = std::clamp(velocity, 1, 127);
}

void SynthPattern::soundingAt(int step, std::vector<int>& out) const
{
    out.clear();
    for (std::size_t i = 0; i < noteList.size(); ++i)
        if (step >= noteList[i].start() && step < noteList[i].end()) out.push_back(static_cast<int>(i));
    std::sort(out.begin(), out.end(), [this, step](int a, int b) {
        return noteList[static_cast<std::size_t>(a)].pitchAt(step) < noteList[static_cast<std::size_t>(b)].pitchAt(step);
    });
}

bool SynthPattern::audibleAt(int index, int step) const
{
    if (index < 0 || index >= static_cast<int>(noteList.size())) return false;
    std::vector<int> sounding;
    soundingAt(step, sounding);
    if (sounding.size() <= 2) return std::find(sounding.begin(), sounding.end(), index) != sounding.end();
    return index == sounding.front() || index == sounding.back();
}

bool SynthPattern::audible(int index) const
{
    if (index < 0 || index >= static_cast<int>(noteList.size())) return false;
    const Note& n = noteList[static_cast<std::size_t>(index)];
    bool below = false, above = false;
    const float mine = n.pitchIn(0);
    for (std::size_t i = 0; i < noteList.size(); ++i) {
        const Note& o = noteList[i];
        if (static_cast<int>(i) == index || n.at < o.at || n.at >= o.finish()) continue;
        const float p = o.pitchIn((n.at - o.at) / fine);
        below = below || p < mine || (p == mine && static_cast<int>(i) < index);
        above = above || p > mine || (p == mine && static_cast<int>(i) > index);
    }
    return !below || !above;
}
