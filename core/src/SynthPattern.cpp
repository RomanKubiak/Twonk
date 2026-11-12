#include "SynthPattern.hpp"

#include <algorithm>

void SynthPattern::setLength(int steps)
{
    stepCount = std::clamp(steps, 1, maxSteps);
}

void SynthPattern::setDivision(int index)
{
    divisionIndex = std::clamp(index, 0, static_cast<int>(divisions.size()) - 1);
}

int SynthPattern::findAt(int step, int pitch) const
{
    for (std::size_t i = 0; i < noteList.size(); ++i) {
        const Note& n = noteList[i];
        if (n.pitch != pitch) continue;
        if (step >= n.start && step < n.end()) return static_cast<int>(i);
    }
    return -1;
}

int SynthPattern::add(int step, int pitch, int length, int velocity)
{
    if (pitch < lowestPitch || pitch > highestPitch) return -1;
    if (step < 0 || step >= stepCount) return -1;
    if (noteList.size() >= maxNotes) return -1;

    length = std::max(1, std::min(length, stepCount - step));

    // Clear the row where the new note will lie, so a row never holds overlaps.
    const int from = step, to = step + length;
    for (std::size_t i = noteList.size(); i-- > 0;) {
        const Note& n = noteList[i];
        if (n.pitch != pitch) continue;
        if (n.end() <= from || n.start >= to) continue;      // no overlap
        if (n.start < from) {
            // trim the earlier note back instead of losing it
            noteList[i].length = static_cast<std::uint8_t>(from - n.start);
            continue;
        }
        noteList.erase(noteList.begin() + static_cast<std::ptrdiff_t>(i));
    }

    Note n;
    n.pitch = static_cast<std::uint8_t>(pitch);
    n.velocity = static_cast<std::uint8_t>(std::clamp(velocity, 1, 127));
    n.start = static_cast<std::uint8_t>(step);
    n.length = static_cast<std::uint8_t>(length);
    noteList.push_back(n);
    return static_cast<int>(noteList.size()) - 1;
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
    Note& n = noteList[static_cast<std::size_t>(index)];
    const int room = stepCount - n.start;
    n.length = static_cast<std::uint8_t>(std::clamp(length, 1, std::max(1, room)));

    // Shortening cannot collide; lengthening can, so clear the row ahead again.
    const int to = n.end();
    const int pitch = n.pitch;
    const int start = n.start;
    for (std::size_t i = noteList.size(); i-- > 0;) {
        if (static_cast<int>(i) == index) continue;
        const Note& other = noteList[i];
        if (other.pitch != pitch) continue;
        if (other.end() <= start || other.start >= to) continue;
        noteList.erase(noteList.begin() + static_cast<std::ptrdiff_t>(i));
        if (static_cast<int>(i) < index) --index;
    }
}

void SynthPattern::setNoteVelocity(int index, int velocity)
{
    if (index < 0 || index >= static_cast<int>(noteList.size())) return;
    noteList[static_cast<std::size_t>(index)].velocity =
        static_cast<std::uint8_t>(std::clamp(velocity, 1, 127));
}

void SynthPattern::soundingAt(int step, std::vector<int>& out) const
{
    out.clear();
    for (std::size_t i = 0; i < noteList.size(); ++i) {
        const Note& n = noteList[i];
        if (step >= n.start && step < n.end()) out.push_back(static_cast<int>(i));
    }
    std::sort(out.begin(), out.end(), [this](int a, int b) {
        return noteList[static_cast<std::size_t>(a)].pitch < noteList[static_cast<std::size_t>(b)].pitch;
    });
}

bool SynthPattern::audibleAt(int index, int step) const
{
    if (index < 0 || index >= static_cast<int>(noteList.size())) return false;
    std::vector<int> sounding;
    soundingAt(step, sounding);
    if (sounding.size() <= 2) {
        return std::find(sounding.begin(), sounding.end(), index) != sounding.end();
    }
    return index == sounding.front() || index == sounding.back();
}
