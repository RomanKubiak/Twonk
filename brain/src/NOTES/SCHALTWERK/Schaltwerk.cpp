#include "Schaltwerk.hpp"

#include "json.hpp"

#include <algorithm>
#include <cstdio>

/// @file Schaltwerk.cpp
/// @brief The Schaltwerk: its front panel, its patterns and songs, its tracks running, its memory.

namespace {

constexpr const char* eventNames[Schaltwerk::eventCount] = {"NoteEv", "PolyAft", "Contrl", "MonAft", "PitchB"};
constexpr const char* eventLong[Schaltwerk::eventCount] = {"NOTE", "POLY AFTERTOUCH", "CONTROLLER", "MONO AFTERTOUCH", "PITCH BEND"};
constexpr const char* runNames[Schaltwerk::runCount] = {"Up", "Down", "Alt.", "Pend."};
constexpr const char* runLong[Schaltwerk::runCount] = {"FORWARD", "BACKWARD", "ALTERNATE", "PENDULUM"};
constexpr const char* inputNames[Schaltwerk::inputCount] = {"OFF", "IN1", "IN2", "IN12"};
constexpr int statusOf[Schaltwerk::eventCount] = {0x90, 0xa0, 0xb0, 0xd0, 0xe0};

int clampi(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }

/// @brief A number as the display has it: three digits, leading zeros.
std::string d3(int v)
{
    char t[8];
    std::snprintf(t, sizeof t, "%03d", v);
    return t;
}

/// @brief The display's 16 characters: cut, or padded with spaces.
std::string fit(std::string s)
{
    s.resize(16, ' ');
    return s;
}

}  // namespace

// ---------------------------------------------------------------- names

const char* Schaltwerk::menuLabel(int menu)
{
    static constexpr const char* labels[17] = {"", "Dec -1/<", "Inc +1/>", "Chn Event", "Note", "Veloc.", "Timing", "Run Mode", "Effects",
                                               "Edit Mode", "", "Track Tools", "Patt. Tools", "Song Tools", "Song Sequ.", "Remote", "Sync"};
    return menu >= 0 && menu <= 16 ? labels[menu] : "";
}

std::string Schaltwerk::noteName(int note)
{
    static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    note = clampi(note, 0, 127);
    return std::string(names[note % 12]) + std::to_string(note / 12 - 2);   // 36 = C1 as the Schaltwerk counts (C3 = 60)
}

std::string Schaltwerk::clocks(int c)
{
    switch (c) {
        case 96: return "1/1";  case 72: return "1/2.";  case 48: return "1/2";  case 36: return "1/4.";  case 32: return "1/2T";
        case 24: return "1/4";  case 18: return "1/8.";  case 16: return "1/4T"; case 12: return "1/8";   case 9: return "1/16.";
        case 8: return "1/8T";  case 6: return "1/16";   case 4: return "1/16T"; case 3: return "1/32";   case 2: return "1/32T";
        case 1: return "1/96";
        default: return "";
    }
}

// ---------------------------------------------------------------- construction

Schaltwerk::Schaltwerk()
{
    for (int n = 0; n < patternCount; ++n) patternProgram[static_cast<std::size_t>(n)] = n + 1;
    for (int n = 0; n < songCount; ++n) songProgram[static_cast<std::size_t>(n)] = n + 1;
    shownStep.fill(-1);
    // a first pattern to hear: four on the floor on track 1, its note C1 (a kick on most drum maps)
    for (int s = 0; s < stepCount; s += 4) edit.track[0].step[static_cast<std::size_t>(s)] = true;
    for (int t = 0; t < trackCount; ++t) edit.track[static_cast<std::size_t>(t)].note = 36 + t;
    memory[0] = edit;
    selected = 1;
}

// ---------------------------------------------------------------- the play order

std::vector<std::pair<int, int>> Schaltwerk::order(const Track& t) const
{
    // the steps a track runs through, start to end in its run mode, then again each octave up
    const int a = clampi(std::min(t.start, t.end), 1, stepCount) - 1, b = clampi(std::max(t.start, t.end), 1, stepCount) - 1;
    std::vector<int> pass;
    switch (t.run) {
        case backward: for (int s = b; s >= a; --s) pass.push_back(s); break;
        case alternate:   // there and back, the ends twice
            for (int s = a; s <= b; ++s) pass.push_back(s);
            for (int s = b; s >= a; --s) pass.push_back(s);
            break;
        case pendulum:    // there and back, the ends once
            for (int s = a; s <= b; ++s) pass.push_back(s);
            for (int s = b - 1; s > a; --s) pass.push_back(s);
            break;
        default: for (int s = a; s <= b; ++s) pass.push_back(s); break;
    }
    std::vector<std::pair<int, int>> out;
    for (int o = 0; o <= clampi(t.octaves, 0, 5); ++o)
        for (const int s : pass) out.push_back({s, o});
    return out;
}

// ---------------------------------------------------------------- the front panel

void Schaltwerk::pressStep(int t, int s)
{
    if (t < 0 || t >= trackCount || s < 0 || s >= stepCount) return;
    // in the step menus a step button picks the step to edit (and its track); else it toggles it
    if ((currentMenu == noteMenu || currentMenu == velocityMenu) && item == 1) {
        editStep = s;
        if (editMode == editSingle || !trackSelected(t)) selected = editMode == editSingle ? static_cast<std::uint8_t>(1 << t) : static_cast<std::uint8_t>(selected | (1 << t));
        return;
    }
    bool& on = edit.track[static_cast<std::size_t>(t)].step[static_cast<std::size_t>(s)];
    on = !on;
    touch();
}

void Schaltwerk::pressOn(int t)
{
    if (t < 0 || t >= trackCount) return;
    auto& tr = edit.track;
    switch (muteMode) {
        case muteSingle:          // only this one on
            for (int k = 0; k < trackCount; ++k) tr[static_cast<std::size_t>(k)].on = k == t;
            break;
        case muteSingleInverse:   // every one on but this
            for (int k = 0; k < trackCount; ++k) tr[static_cast<std::size_t>(k)].on = k != t;
            break;
        default: tr[static_cast<std::size_t>(t)].on = !tr[static_cast<std::size_t>(t)].on; break;
    }
    touch();
}

void Schaltwerk::pressSelect(int t)
{
    if (t < 0 || t >= trackCount) return;
    if (currentMenu == trackTools) {   // the tools take the tracks as their operands
        toolArg[static_cast<std::size_t>(toolPick)] = t;
        if (item != 2) toolPick ^= 1;
        report.clear();
        return;
    }
    const std::uint8_t bit = static_cast<std::uint8_t>(1 << t);
    if (editMode == editMulti) selected ^= bit;
    else selected = (selected == bit) ? 0 : bit;
}

void Schaltwerk::pressPattern(int button)
{
    if (button < 0 || button >= perBank) return;
    const int n = bank * perBank + button;
    report.clear();
    switch (currentMenu) {
        case patternTools:
            toolArg[static_cast<std::size_t>(toolPick)] = n;
            if (item == 1 || item == 2) toolPick ^= 1;
            return;
        case songSequence:
            if (item == 0) {   // the step's pattern, or a jump's target step
                if (songEdit.steps.empty() || songStepEdit >= static_cast<int>(songEdit.steps.size())) {
                    songEdit.steps.resize(static_cast<std::size_t>(songStepEdit + 1));
                }
                SongStep& st = songEdit.steps[static_cast<std::size_t>(songStepEdit)];
                if (st.repeat == 128) st.jump = n;
                else {
                    st.pattern = n;
                    if (st.repeat == 0) st.repeat = 1;
                    st.mutes = 0;
                    for (int t = 0; t < trackCount; ++t) if (memory[static_cast<std::size_t>(n)].track[static_cast<std::size_t>(t)].on) st.mutes |= static_cast<std::uint8_t>(1 << t);
                }
                touch();
            }
            return;
        case remoteMenu:
            if (item == 4) toolArg[0] = n;
            return;
        default: break;
    }
    if (armed && wasRunning) nextPattern = n;   // waits for the master track
    else recall(n, 0, nullptr);
}

void Schaltwerk::pressBank(int b)
{
    bank = clampi(b, 0, bankCount - 1);
}

void Schaltwerk::pressLink(int which)
{
    const int pair = patternNumber / 2, quad = patternNumber / 4;
    if (which == 0) {
        if (!link1234[static_cast<std::size_t>(quad)]) link12[static_cast<std::size_t>(pair)] = !link12[static_cast<std::size_t>(pair)];
    } else {
        const bool pairs = link12[static_cast<std::size_t>(quad * 2)] || link12[static_cast<std::size_t>(quad * 2 + 1)];
        if (!pairs) link1234[static_cast<std::size_t>(quad)] = !link1234[static_cast<std::size_t>(quad)];
    }
    touch();
}

bool Schaltwerk::linkLit(int which) const
{
    return which == 0 ? link12[static_cast<std::size_t>(patternNumber / 2)] : link1234[static_cast<std::size_t>(patternNumber / 4)];
}

void Schaltwerk::pressSongBank(int b)
{
    b = clampi(b, 0, 1);
    if (songOn && songBank == b) {   // the lit one again: song mode off
        songOn = false;
        return;
    }
    songBank = b;
    if (songOn) pressSong(songNumber % 8);
}

void Schaltwerk::pressSong(int button)
{
    if (button < 0 || button >= 8) return;
    const int n = songBank * 8 + button;
    report.clear();
    if (currentMenu == songTools) {
        toolArg[static_cast<std::size_t>(toolPick)] = n;
        if (item == 1 || item == 2) toolPick ^= 1;
        return;
    }
    if (currentMenu == remoteMenu && item == 5) {
        toolArg[1] = n;
        return;
    }
    if (currentMenu == songSequence) return;   // the song buttons are off while its buffer is edited
    if (songOn && n == songNumber) {   // the lit one again: song mode off
        songOn = false;
        return;
    }
    songNumber = n;
    songEdit = songs[static_cast<std::size_t>(n)];
    songOn = true;
    songPos = 0;
    if (!(armed && wasRunning)) songAdvance(0, nullptr, true);
    else nextSong = n;   // from the next pattern end
}

void Schaltwerk::pressStart()
{
    armed = true;
    fresh = true;
    stopOnce = false;
    if (songOn) {
        songPos = 0;
        songAdvance(0, nullptr, true);
    }
}

void Schaltwerk::pressContinue()
{
    armed = true;
    stopOnce = false;
    if (startEqualsContinue) fresh = true;
}

void Schaltwerk::pressStop()
{
    if (stopOnce) {   // the second press: the buffers cleared, every note let go
        heldNotes.clear();
        chordCache.clear();
        arpHold = chordHold = false;
        stopOnce = false;
    } else {
        stopOnce = true;
    }
    armed = false;
}

void Schaltwerk::pressTempo()
{
    if (currentMenu == tempoMenu) masterTempoOn = !masterTempoOn, touch();   // pressed again: MASTER TEMPO
    else {
        currentMenu = tempoMenu;
        item = 0;
    }
}

void Schaltwerk::pressClipboard()
{
    if (clipFull) {
        edit = clipboard;
        clipFull = false;
    } else {
        clipboard = edit;
        clipFull = true;
    }
    touch();
}

void Schaltwerk::pressMenu(int m)
{
    report.clear();
    if (m == decMenu || m == incMenu) {
        const int d = m == decMenu ? -1 : 1;
        if ((currentMenu == noteMenu || currentMenu == velocityMenu) && item == 1) editStep = (editStep + d + stepCount) % stepCount;
        else if (currentMenu == songSequence && item == 0) songStepEdit = clampi(songStepEdit + d, 0, songSteps - 1);
        else if (currentMenu == effectsMenu && item == 1 && d > 0) {   // record step: on a step without recording
            for (int t = 0; t < trackCount; ++t)
                if (trackSelected(t)) {
                    const Track& tr = edit.track[static_cast<std::size_t>(t)];
                    int& p = recordPos[static_cast<std::size_t>(t)];
                    p = p + 1 > tr.end - 1 ? tr.start - 1 : p + 1;
                }
        } else turn(d);
        return;
    }
    if (m == unusedMenu) return;
    if (m == currentMenu) item = (item + 1) % std::max(1, itemCount(m));
    else {
        currentMenu = m;
        item = 0;
    }
    toolPick = 0;
    if (m == trackTools) toolArg = {std::max(0, firstSelected()), (std::max(0, firstSelected()) + 1) % trackCount};
    if (m == patternTools) toolArg = {item == 0 ? patternNumber : patternNumber, (patternNumber + 1) % patternCount};
    if (m == songTools) toolArg = {std::max(0, songNumber), (std::max(0, songNumber) + 1) % songCount};
    if (m == songSequence && item >= 2) toolArg = {1, 0};
}

void Schaltwerk::chooseItem(int index)
{
    if (currentMenu == noMenu) return;
    item = clampi(index, 0, std::max(0, itemCount(currentMenu) - 1));
    toolPick = 0;
    report.clear();
}

int Schaltwerk::firstSelected() const
{
    for (int t = 0; t < trackCount; ++t)
        if (trackSelected(t)) return t;
    return -1;
}

int Schaltwerk::itemCount(int m) const
{
    switch (m) {
        case chnEvent: return 4;
        case noteMenu: case velocityMenu: return 2;
        case timingMenu: return 3;
        case runModeMenu: return 3;
        case effectsMenu: return 6;
        case editModeMenu: return 2;
        case trackTools: return 3;
        case patternTools: case songTools: return 4;
        case songSequence: return 4;
        case remoteMenu: return 6;
        case syncMenu: return 2;
        case tempoMenu: return 2;
        default: return 1;
    }
}

// --- the track parameters each menu reaches --------------------------------------------------

std::pair<int, int> Schaltwerk::range(int m, int i) const
{
    switch (m) {
        case chnEvent: return i == 0 ? std::pair{0, Seq1601::targetCount - 1} : i == 1 ? std::pair{1, 16} : i == 2 ? std::pair{0, eventCount - 1} : std::pair{0, 128};
        case noteMenu: return i == 0 ? std::pair{0, 127} : std::pair{-64, 63};
        case velocityMenu: return {0, 127};
        case timingMenu: return i == 2 ? std::pair{0, 96} : std::pair{1, 96};
        case runModeMenu: return i == 2 ? std::pair{0, runCount * 6 - 1} : std::pair{1, 16};
        case effectsMenu: return i == 4 ? std::pair{0, 1} : std::pair{0, inputCount - 1};
        default: return {0, 0};
    }
}

int Schaltwerk::value(const Track& t, int m, int i) const
{
    switch (m) {
        case chnEvent: return i == 0 ? t.target : i == 1 ? t.inChannel : i == 2 ? t.event : t.program;
        case noteMenu: return i == 0 ? t.note : t.stepNote[static_cast<std::size_t>(editStep)];
        case velocityMenu: return i == 0 ? t.velocity : t.stepVelocity[static_cast<std::size_t>(editStep)];
        case timingMenu: return i == 0 ? t.stepTime : i == 1 ? t.gateTime : t.delay;
        case runModeMenu: return i == 0 ? t.end : i == 1 ? t.start : t.run * 6 + t.octaves;
        case effectsMenu:
            switch (i) {
                case 0: return t.arpeggiator; case 1: return t.recordStep; case 2: return t.overdub;
                case 3: return t.transpose; case 4: return t.gater ? 1 : 0; default: return t.chordTrigger;
            }
        default: return 0;
    }
}

void Schaltwerk::setValue(Track& t, int m, int i, int v)
{
    const auto [lo, hi] = range(m, i);
    v = clampi(v, lo, hi);
    switch (m) {
        case chnEvent:
            if (i == 0) t.target = v; else if (i == 1) t.inChannel = v; else if (i == 2) t.event = static_cast<std::uint8_t>(v); else t.program = v;
            break;
        case noteMenu: if (i == 0) t.note = v; else t.stepNote[static_cast<std::size_t>(editStep)] = v; break;
        case velocityMenu: if (i == 0) t.velocity = v; else t.stepVelocity[static_cast<std::size_t>(editStep)] = v; break;
        case timingMenu: if (i == 0) t.stepTime = v; else if (i == 1) t.gateTime = v; else t.delay = v; break;
        case runModeMenu:
            if (i == 0) t.end = std::max(v, t.start);
            else if (i == 1) t.start = std::min(v, t.end);
            else { t.run = static_cast<std::uint8_t>(v / 6); t.octaves = v % 6; }
            break;
        case effectsMenu:
            switch (i) {
                case 0: t.arpeggiator = static_cast<std::uint8_t>(v); break;
                case 1: t.recordStep = static_cast<std::uint8_t>(v); break;
                case 2: t.overdub = static_cast<std::uint8_t>(v); break;
                case 3: t.transpose = static_cast<std::uint8_t>(v); break;
                case 4: if (t.chordTrigger == inputOff) t.gater = v != 0; break;    // the gater and the chord trigger exclude each other
                default: if (!t.gater) t.chordTrigger = static_cast<std::uint8_t>(v); break;
            }
            break;
        default: break;
    }
}

std::string Schaltwerk::itemLabel(int m, int i) const
{
    switch (m) {
        case chnEvent: { static constexpr const char* l[4] = {"Output", "InChannel", "MidiEvent", "-->PrgChange"}; return l[i]; }
        case noteMenu: return i == 0 ? "NoteNr" : "SNo-" + d3(editStep + 1);
        case velocityMenu: return i == 0 ? "MainVel" : "SVe-" + d3(editStep + 1);
        case timingMenu: { static constexpr const char* l[3] = {"StepTim", "GateTim", "DelayTi"}; return l[i]; }
        case runModeMenu: { static constexpr const char* l[3] = {"EndStep", "StartStep", "Mode"}; return l[i]; }
        case effectsMenu: { static constexpr const char* l[6] = {"Arpeggiator", "Record-Step", "Overdub-Rec", "Transpose", "Gater", "Chord-Trig"}; return l[i]; }
        default: return "";
    }
}

std::string Schaltwerk::valueText(const Track& t, int m, int i) const
{
    const int v = value(t, m, i);
    switch (m) {
        case chnEvent:
            if (i == 0) return Seq1601::targetName(v);
            if (i == 1) return d3(v);
            if (i == 2) return eventNames[v];
            return v == 0 ? "OFF" : d3(v);
        case noteMenu:
            if (i == 0) return d3(v) + "=" + (t.event == noteEvent ? noteName(v) : "");
            return (v < 0 ? "-" : "+") + std::to_string(std::abs(v)) + "=" + noteName(t.note + v);
        case velocityMenu: return d3(v) + "=" + std::to_string(v * 100 / 127) + "%";
        case timingMenu: return d3(v) + (clocks(v).empty() ? "" : "=" + clocks(v));
        case runModeMenu:
            if (i < 2) return d3(v);
            return std::string(runNames[t.run]) + (t.octaves ? " " + std::to_string(t.octaves) + "-Oct." : "");
        case effectsMenu: return i == 4 ? (t.gater ? "ON" : "OFF") : inputNames[v];
        default: return "";
    }
}

void Schaltwerk::turn(int delta)
{
    if (delta == 0) return;
    report.clear();
    switch (currentMenu) {
        case chnEvent: case noteMenu: case velocityMenu: case timingMenu: case runModeMenu: case effectsMenu: {
            const int first = firstSelected();
            if (first < 0) return;
            int v = value(edit.track[static_cast<std::size_t>(first)], currentMenu, item) + delta;
            if (currentMenu == chnEvent && item == 0)   // the outputs: past those there are not
                while (v > 0 && v < Seq1601::targetCount && !Seq1601::targetOffered(v)) v += delta > 0 ? 1 : -1;
            if (currentMenu == chnEvent && item == 0 && v >= Seq1601::targetCount) return;
            for (int t = 0; t < trackCount; ++t)   // every selected track to the same value
                if (trackSelected(t)) setValue(edit.track[static_cast<std::size_t>(t)], currentMenu, item, v);
            touch();
            return;
        }
        case editModeMenu:
            if (item == 0) editMode = static_cast<std::uint8_t>(clampi(editMode + delta, 0, 1));
            else muteMode = static_cast<std::uint8_t>(clampi(muteMode + delta, 0, 2));
            touch();
            if (editMode == editSingle && selected) selected = static_cast<std::uint8_t>(1 << firstSelected());
            return;
        case trackTools: toolArg[static_cast<std::size_t>(toolPick)] = clampi(toolArg[static_cast<std::size_t>(toolPick)] + delta, 0, trackCount - 1); return;
        case patternTools: toolArg[static_cast<std::size_t>(toolPick)] = clampi(toolArg[static_cast<std::size_t>(toolPick)] + delta, 0, patternCount - 1); return;
        case songTools: toolArg[static_cast<std::size_t>(toolPick)] = clampi(toolArg[static_cast<std::size_t>(toolPick)] + delta, 0, songCount - 1); return;
        case songSequence:
            if (item == 0) {   // the step's repeats: 0 the end, 1 - 127, 128 a jump
                if (songStepEdit >= static_cast<int>(songEdit.steps.size())) songEdit.steps.resize(static_cast<std::size_t>(songStepEdit + 1));
                SongStep& st = songEdit.steps[static_cast<std::size_t>(songStepEdit)];
                st.repeat = clampi(st.repeat + delta, 0, 128);
                touch();
            } else if (item == 1) repeatsLeft = clampi(repeatsLeft + delta, 1, 127);
            else toolArg[0] = clampi(toolArg[0] + delta, 1, songSteps);
            return;
        case remoteMenu:
            switch (item) {
                case 0: patternChannel = clampi(patternChannel + delta, 0, 16); break;
                case 1: songChannel = clampi(songChannel + delta, 0, 16); break;
                case 2: arpHoldCc = clampi(arpHoldCc + delta, 0, 127); break;
                case 3: chordHoldCc = clampi(chordHoldCc + delta, 0, 127); break;
                case 4: patternProgram[static_cast<std::size_t>(toolArg[0])] = clampi(patternProgram[static_cast<std::size_t>(toolArg[0])] + delta, 1, 128); break;
                default: songProgram[static_cast<std::size_t>(toolArg[1])] = clampi(songProgram[static_cast<std::size_t>(toolArg[1])] + delta, 1, 128); break;
            }
            touch();
            return;
        case syncMenu:
            if (item == 0) startEqualsContinue = delta > 0, touch();
            return;
        case tempoMenu:
            if (item == 0) {
                const int now = static_cast<int>(bpmNow() + 0.5);
                edit.tempo = clampi(now + delta, 50, 240);
                tempoAsked = edit.tempo;
                touch();
            } else masterTempoOn = delta > 0, touch();
            return;
        default: return;
    }
}

bool Schaltwerk::okWaiting() const
{
    return currentMenu == trackTools || currentMenu == patternTools || currentMenu == songTools ||
           (currentMenu == songSequence && item >= 2);
}

void Schaltwerk::pressOk()
{
    const int a = toolArg[0], b = toolArg[1];
    switch (currentMenu) {
        case trackTools:
            if (item == 0) { edit.track[static_cast<std::size_t>(b)] = edit.track[static_cast<std::size_t>(a)]; report = "Copied"; }
            else if (item == 1) { std::swap(edit.track[static_cast<std::size_t>(a)], edit.track[static_cast<std::size_t>(b)]); report = "Exchanged"; }
            else { edit.track[static_cast<std::size_t>(a)] = Track{}; edit.track[static_cast<std::size_t>(a)].note = 36 + a; report = "Initialized"; }
            break;
        case patternTools:
            if (item == 0) { memory[static_cast<std::size_t>(a)] = edit; patternNumber = a; report = "Stored"; }
            else if (item == 1) { memory[static_cast<std::size_t>(b)] = memory[static_cast<std::size_t>(a)]; report = "Copied"; }
            else if (item == 2) { std::swap(memory[static_cast<std::size_t>(a)], memory[static_cast<std::size_t>(b)]); report = "Exchanged"; }
            else { memory[static_cast<std::size_t>(a)] = Pattern{}; report = "Initialized"; }
            break;
        case songTools:
            if (item == 0) { songs[static_cast<std::size_t>(a)] = songEdit; report = "Stored"; }
            else if (item == 1) { songs[static_cast<std::size_t>(b)] = songs[static_cast<std::size_t>(a)]; report = "Copied"; }
            else if (item == 2) { std::swap(songs[static_cast<std::size_t>(a)], songs[static_cast<std::size_t>(b)]); report = "Exchanged"; }
            else { songs[static_cast<std::size_t>(a)] = Song{}; report = "Initialized"; }
            break;
        case songSequence: {
            auto& st = songEdit.steps;
            const int at = std::min(songStepEdit, static_cast<int>(st.size()));
            if (item == 2) {
                const int n = std::min(a, songSteps - static_cast<int>(st.size()));
                if (n > 0) st.insert(st.begin() + at, static_cast<std::size_t>(n), SongStep{});
                report = "Inserted";
            } else if (item == 3) {
                const int n = std::min(a, static_cast<int>(st.size()) - at);
                if (n > 0) st.erase(st.begin() + at, st.begin() + at + n);
                report = "Deleted";
            }
            break;
        }
        default: return;
    }
    touch();
}

// ---------------------------------------------------------------- the display

bool Schaltwerk::stepEditing(int t, int s) const
{
    return (currentMenu == noteMenu || currentMenu == velocityMenu) && item == 1 && s == editStep && trackSelected(t);
}

bool Schaltwerk::recordPosition(int t, int s) const
{
    const Track& tr = edit.track[static_cast<std::size_t>(t)];
    return tr.recordStep != inputOff && recordPos[static_cast<std::size_t>(t)] == s;
}

std::string Schaltwerk::lcdLine(int line) const
{
    const auto trackLine = [this]() {
        std::string s = "Track >";
        for (int t = 0; t < trackCount; ++t)
            s += t == masterTrack ? (trackSelected(t) ? 'M' : 'm') : (trackSelected(t) ? static_cast<char>('1' + t) : '_');
        return fit(s + "<");
    };
    const int first = firstSelected();
    switch (currentMenu) {
        case noMenu:
            return line == 0 ? fit("SCHALTWERK  P" + d3(patternNumber + 1)) : fit(songOn ? "Song" + d3(songNumber + 1) + " Step:" + d3(songPos) : "DOEPFER(c)groove");
        case chnEvent: case noteMenu: case velocityMenu: case timingMenu: case runModeMenu: case effectsMenu:
            if (line == 0) return trackLine();
            if (first < 0) return fit("No Trk. selected");
            return fit(itemLabel(currentMenu, item) + ":" + valueText(edit.track[static_cast<std::size_t>(first)], currentMenu, item));
        case editModeMenu:
            if (line == 0) return trackLine();
            if (item == 0) return fit(std::string("EditMode:") + (editMode == editSingle ? "Single" : "Multi"));
            return fit(std::string("MuteMode:") + (muteMode == muteMulti ? "Multi" : muteMode == muteSingle ? "Single" : "SingInv"));
        case trackTools: {
            if (!report.empty() && line == 1) return fit(report);
            static constexpr const char* l0[3] = {"Copy Track:", "Exch.Track:", "Init Track:"};
            if (line == 0) return fit(l0[item] + d3(toolArg[0] + 1));
            return item == 0 ? fit("to Track:" + d3(toolArg[1] + 1)) : item == 1 ? fit("with Track:" + d3(toolArg[1] + 1)) : fit("press OK");
        }
        case patternTools: {
            if (!report.empty() && line == 1) return fit(report);
            if (item == 0) return line == 0 ? fit("Store Pattern") : fit("to Pattern:" + d3(toolArg[0] + 1));
            static constexpr const char* l0[4] = {"", "Copy Pattern:", "Exch.Pattern:", "Init Pattern:"};
            if (line == 0) return fit(l0[item] + d3(toolArg[0] + 1));
            return item == 1 ? fit("to Pattern:" + d3(toolArg[1] + 1)) : item == 2 ? fit("with Pattern:" + d3(toolArg[1] + 1)) : fit("press OK");
        }
        case songTools: {
            if (!report.empty() && line == 1) return fit(report);
            if (item == 0) return line == 0 ? fit("Store Song") : fit("to Song:" + d3(toolArg[0] + 1));
            static constexpr const char* l0[4] = {"", "Copy Song:", "Exch.Song:", "Init Song:"};
            if (line == 0) return fit(l0[item] + d3(toolArg[0] + 1));
            return item == 1 ? fit("to Song:" + d3(toolArg[1] + 1)) : item == 2 ? fit("with Song:" + d3(toolArg[1] + 1)) : fit("press OK");
        }
        case songSequence: {
            if (line == 0) return fit("Song" + d3(std::max(0, songNumber) + 1) + " Step:" + d3((item == 1 ? std::max(0, songPos - 1) : songStepEdit) + 1));
            if (!report.empty()) return fit(report);
            if (item == 1) return fit("Patt." + d3(edit.tempo > 0 ? patternNumber + 1 : 0) + " >     " + d3(repeatsLeft));
            if (item >= 2) return fit(std::string(item == 2 ? "Insert-Steps:" : "Delete-Steps:") + d3(toolArg[0]));
            if (songStepEdit >= static_cast<int>(songEdit.steps.size())) return fit("Patt.END -*:000");
            const SongStep& st = songEdit.steps[static_cast<std::size_t>(songStepEdit)];
            if (st.repeat == 0) return fit("Patt.END -*:000");
            if (st.repeat == 128) return fit("Jstep" + d3(st.jump + 1) + " -*:128");
            return fit("Patt." + d3(st.pattern + 1) + " -*:" + d3(st.repeat));
        }
        case remoteMenu:
            if (line == 0) return item < 4 ? fit("Midi-Assign-Menu") : item == 4 ? fit("Pattern:" + d3(toolArg[0] + 1)) : fit("Song:" + d3(toolArg[1] + 1));
            switch (item) {
                case 0: return fit("PatternChann:" + (patternChannel ? d3(patternChannel) : std::string("OFF")));
                case 1: return fit("SongChannel:" + (songChannel ? d3(songChannel) : std::string("OFF")));
                case 2: return fit("ArpHoldCtrl :" + d3(arpHoldCc));
                case 3: return fit("ChordHoldCtr:" + d3(chordHoldCc));
                case 4: return fit("-->PrgChange:" + d3(patternProgram[static_cast<std::size_t>(toolArg[0])]));
                default: return fit("-->PrgChange:" + d3(songProgram[static_cast<std::size_t>(toolArg[1])]));
            }
        case syncMenu:
            if (line == 0) return fit("Sync-Intern/Ext.");
            return item == 0 ? fit(startEqualsContinue ? "Mode:Start=Cont" : "Mode:Start; Cont") : fit("Mode:Transport");
        case tempoMenu:
            if (line == 0) return fit(masterTempoOn ? "Tempo  (MASTER)" : "Tempo");
            return item == 0 ? fit(d3(static_cast<int>(bpmNow() + 0.5)) + " BpM") : fit(std::string("MasterTempo:") + (masterTempoOn ? "ON" : "OFF"));
        default: return fit("");
    }
}

Schaltwerk::Detail Schaltwerk::detail() const
{
    Detail d;
    const int first = firstSelected();
    const auto items = [&](int m) {
        for (int i = 0; i < itemCount(m); ++i) {
            Detail::Item it;
            it.current = i == item;
            if (first >= 0) {
                const Track& t = edit.track[static_cast<std::size_t>(first)];
                it.label = itemLabel(m, i);
                it.value = valueText(t, m, i);
            }
            d.items.push_back(it);
        }
    };
    const auto stepsOf = [&](bool velocity) {
        if (first < 0) return;
        const Track& t = edit.track[static_cast<std::size_t>(first)];
        d.steps = true;
        d.track = first;
        d.editStep = item == 1 ? editStep : -1;
        d.playing = shownStep[static_cast<std::size_t>(first)];
        for (int s = 0; s < stepCount; ++s) {
            d.stepValue[static_cast<std::size_t>(s)] = velocity ? t.stepVelocity[static_cast<std::size_t>(s)] : t.stepNote[static_cast<std::size_t>(s)];
            d.stepOn[static_cast<std::size_t>(s)] = t.step[static_cast<std::size_t>(s)];
        }
        d.stepMin = velocity ? 0 : -24;
        d.stepMax = velocity ? 127 : 24;
    };
    const auto track = [&]() { return first < 0 ? std::string("no track selected - press a SELECT") : "TRACK " + std::to_string(first + 1) + (__builtin_popcount(selected) > 1 ? " (+" + std::to_string(__builtin_popcount(selected) - 1) + " more)" : ""); };
    switch (currentMenu) {
        case chnEvent:
            d.title = "CHANNEL / EVENT  -  " + track();
            items(chnEvent);
            if (first >= 0) { d.items[0].label = "PLAYS ON"; d.items[1].label = "LISTENS ON CH"; d.items[2].label = "EVENT"; d.items[3].label = "PROGRAM CHANGE";
                d.items[2].value = eventLong[edit.track[static_cast<std::size_t>(first)].event]; }
            break;
        case noteMenu:
            d.title = "NOTE  -  " + track();
            items(noteMenu);
            if (first >= 0) { d.items[0].label = "TRACK NOTE"; d.items[1].label = "STEP " + std::to_string(editStep + 1) + " OFFSET"; }
            stepsOf(false);
            d.hint = item == 1 ? "a STEP button picks the step, DATA sets it" : "press NOTE again for the steps";
            break;
        case velocityMenu:
            d.title = "VELOCITY  -  " + track();
            items(velocityMenu);
            if (first >= 0) { d.items[0].label = "TRACK VELOCITY"; d.items[1].label = "STEP " + std::to_string(editStep + 1) + " SCALE"; }
            stepsOf(true);
            d.hint = item == 1 ? "a STEP button picks the step, DATA sets it" : "press VELOC. again for the steps";
            break;
        case timingMenu:
            d.title = "TIMING  -  " + track();
            items(timingMenu);
            if (first >= 0) { d.items[0].label = "STEP TIME"; d.items[1].label = "GATE TIME"; d.items[2].label = "START DELAY"; }
            d.hint = "MIDI clocks: 24 a beat, 6 a 16th";
            break;
        case runModeMenu:
            d.title = "RUN MODE  -  " + track();
            items(runModeMenu);
            if (first >= 0) {
                const Track& t = edit.track[static_cast<std::size_t>(first)];
                d.items[0].label = "END STEP"; d.items[1].label = "START STEP"; d.items[2].label = "DIRECTION";
                d.items[2].value = std::string(runLong[t.run]) + (t.octaves ? "  +" + std::to_string(t.octaves) + " OCT" : "");
                for (int s = 0; s < stepCount; ++s) d.stepOn[static_cast<std::size_t>(s)] = s >= t.start - 1 && s <= t.end - 1;
                d.track = first;
                d.playing = shownStep[static_cast<std::size_t>(first)];
            }
            break;
        case effectsMenu:
            d.title = "EFFECTS  -  " + track();
            items(effectsMenu);
            if (first >= 0) { static constexpr const char* l[6] = {"ARPEGGIATOR", "RECORD STEP", "OVERDUB", "TRANSPOSE", "GATER", "CHORD TRIGGER"};
                for (int i = 0; i < 6; ++i) d.items[static_cast<std::size_t>(i)].label = l[i]; }
            d.hint = "IN1 / IN2: the notes sent to the SCHALTWERK MIDI destination";
            break;
        case editModeMenu:
            d.title = "EDIT / MUTE MODE";
            d.items = {{"SELECT", editMode == editSingle ? "ONE TRACK" : "SEVERAL", item == 0}, {"ON BUTTONS", muteMode == muteMulti ? "MUTE EACH" : muteMode == muteSingle ? "SOLO" : "ALL BUT ONE", item == 1}};
            break;
        case trackTools: {
            static constexpr const char* names[3] = {"COPY", "EXCHANGE", "INIT"};
            d.title = "TRACK TOOLS";
            for (int i = 0; i < 3; ++i) d.items.push_back({names[i], "", i == item, true});
            d.items.push_back({"TRACK", std::to_string(toolArg[0] + 1), false});
            if (item < 2) d.items.push_back({item == 0 ? "TO TRACK" : "WITH TRACK", std::to_string(toolArg[1] + 1), false});
            d.hint = report.empty() ? "press SELECT buttons for the tracks, then OK" : std::string(report);
            break;
        }
        case patternTools: {
            static constexpr const char* names[4] = {"STORE", "COPY", "EXCHANGE", "INIT"};
            d.title = "PATTERN TOOLS";
            for (int i = 0; i < 4; ++i) d.items.push_back({names[i], "", i == item, true});
            d.items.push_back({item == 0 ? "STORE TO" : "PATTERN", std::string(1, static_cast<char>('A' + toolArg[0] / perBank)) + std::to_string(toolArg[0] % perBank + 1) + " (" + std::to_string(toolArg[0] + 1) + ")", false});
            if (item == 1 || item == 2) d.items.push_back({item == 1 ? "TO" : "WITH", std::string(1, static_cast<char>('A' + toolArg[1] / perBank)) + std::to_string(toolArg[1] % perBank + 1), false});
            d.hint = report.empty() ? "press PATTERN buttons (and a BANK), then OK" : std::string(report);
            break;
        }
        case songTools: {
            static constexpr const char* names[4] = {"STORE", "COPY", "EXCHANGE", "INIT"};
            d.title = "SONG TOOLS";
            for (int i = 0; i < 4; ++i) d.items.push_back({names[i], "", i == item, true});
            d.items.push_back({item == 0 ? "STORE TO" : "SONG", std::to_string(toolArg[0] + 1), false});
            if (item == 1 || item == 2) d.items.push_back({item == 1 ? "TO" : "WITH", std::to_string(toolArg[1] + 1), false});
            d.hint = report.empty() ? "press SONG buttons (and a SONG BANK), then OK" : std::string(report);
            break;
        }
        case songSequence: {
            static constexpr const char* names[4] = {"EDIT STEP", "RUNNING", "INSERT", "DELETE"};
            d.title = "SONG " + std::to_string(std::max(0, songNumber) + 1) + " SEQUENCE";
            for (int i = 0; i < 4; ++i) d.items.push_back({names[i], "", i == item, true});
            std::string chain;
            for (int s = 0; s < static_cast<int>(songEdit.steps.size()) && s < 12; ++s) {
                const SongStep& st = songEdit.steps[static_cast<std::size_t>(s)];
                if (s) chain += "  ";
                if (s == songStepEdit) chain += "[";
                chain += st.repeat == 0 ? "END" : st.repeat == 128 ? "->" + std::to_string(st.jump + 1) : std::to_string(st.pattern + 1) + "x" + std::to_string(st.repeat);
                if (s == songStepEdit) chain += "]";
            }
            d.items.push_back({"STEPS", chain.empty() ? "(empty)" : chain, false});
            d.hint = item == 0 ? "DEC / INC: the step; a PATTERN button its pattern; DATA its repeats (0 END, 128 JUMP)" : item == 1 ? "DATA changes the repeats left" : "DATA: how many, then OK";
            break;
        }
        case remoteMenu: {
            d.title = "MIDI REMOTE";
            d.items = {{"PATTERN CH", patternChannel ? std::to_string(patternChannel) : "OFF", item == 0},
                       {"SONG CH", songChannel ? std::to_string(songChannel) : "OFF", item == 1},
                       {"ARP HOLD CC", std::to_string(arpHoldCc), item == 2},
                       {"CHORD HOLD CC", std::to_string(chordHoldCc), item == 3},
                       {"PATTERN " + std::to_string(toolArg[0] + 1) + " PRG", std::to_string(patternProgram[static_cast<std::size_t>(toolArg[0])]), item == 4},
                       {"SONG " + std::to_string(toolArg[1] + 1) + " PRG", std::to_string(songProgram[static_cast<std::size_t>(toolArg[1])]), item == 5}};
            break;
        }
        case syncMenu:
            d.title = "SYNC";
            d.items = {{"START / CONTINUE", startEqualsContinue ? "CONTINUE RESTARTS" : "CONTINUE RESUMES", item == 0}, {"CLOCK", "THE TRANSPORT", item == 1}};
            break;
        case tempoMenu:
            d.title = "TEMPO";
            d.items = {{"BPM", std::to_string(static_cast<int>(bpmNow() + 0.5)), item == 0},
                       {"MASTER TEMPO", masterTempoOn ? "ON - patterns keep this tempo" : "OFF - each pattern its own", item == 1}};
            d.hint = "TEMPO again: MASTER TEMPO on / off";
            break;
        default:
            d.title = "SCHALTWERK";
            d.hint = "press a menu button, a SELECT for the track to edit";
            break;
    }
    return d;
}

// ---------------------------------------------------------------- patterns and songs

int Schaltwerk::linkNext(int n) const
{
    const int quad = n / 4;
    if (link1234[static_cast<std::size_t>(quad)]) return n % 4 == 3 ? quad * 4 : n + 1;
    if (link12[static_cast<std::size_t>(n / 2)]) return n ^ 1;
    return n;
}

int Schaltwerk::linkFirst(int n) const
{
    if (link1234[static_cast<std::size_t>(n / 4)]) return (n / 4) * 4;
    if (link12[static_cast<std::size_t>(n / 2)]) return n & ~1;
    return n;
}

void Schaltwerk::recall(int n, std::uint64_t frame, Sink* sink)
{
    n = clampi(n, 0, patternCount - 1);
    edit = memory[static_cast<std::size_t>(n)];
    ++revisions;
    patternNumber = n;
    bank = n / perBank;
    if (!masterTempoOn) tempoAsked = edit.tempo;
    if (songOn) applySongStep();
    if (sink) sendPrograms(frame, *sink);
}

void Schaltwerk::sendPrograms(std::uint64_t frame, Sink& sink)
{
    for (const Track& t : edit.track)
        if (t.program > 0 && t.target != Seq1601::off) sink.shortAt(t.target, 0xc0, t.program - 1, 0, frame);
}

void Schaltwerk::applySongStep()
{
    const int at = songPos - 1;
    if (at < 0 || at >= static_cast<int>(songEdit.steps.size())) return;
    const std::uint8_t mutes = songEdit.steps[static_cast<std::size_t>(at)].mutes;
    for (int t = 0; t < trackCount; ++t) edit.track[static_cast<std::size_t>(t)].on = (mutes >> t) & 1;
}

void Schaltwerk::songAdvance(std::uint64_t frame, Sink* sink, bool fromStart)
{
    if (fromStart) songPos = 0;
    for (int guard = 0; guard <= songSteps; ++guard) {
        if (songPos >= static_cast<int>(songEdit.steps.size()) || songEdit.steps[static_cast<std::size_t>(songPos)].repeat == 0) {
            armed = false;   // the song's end: it stops
            return;
        }
        const SongStep& st = songEdit.steps[static_cast<std::size_t>(songPos)];
        if (st.repeat == 128) {
            songPos = clampi(st.jump, 0, songSteps - 1);
            continue;
        }
        repeatsLeft = st.repeat;
        ++songPos;
        recall(st.pattern, frame, sink);
        return;
    }
    armed = false;   // jumps round in a circle with nothing to play
}

void Schaltwerk::patternEnd(std::uint64_t frame, Sink& sink)
{
    // the master track has come round: the next pattern, a link's next, or the song's
    int load = -1;
    if (nextSong >= 0) {
        nextSong = -1;
        songAdvance(frame, &sink, true);
        startTracks();
        return;
    }
    if (nextPattern >= 0) {
        load = nextPattern;
        nextPattern = -1;
    } else if (linkNext(patternNumber) != patternNumber && linkNext(patternNumber) != linkFirst(patternNumber)) {
        load = linkNext(patternNumber);   // on through the link
    } else if (songOn) {
        if (--repeatsLeft <= 0) {
            songAdvance(frame, &sink, false);
            startTracks();
            return;
        }
        load = linkFirst(patternNumber);
    } else if (linkNext(patternNumber) != patternNumber) {
        load = linkNext(patternNumber);   // the link round to its first again
    }
    if (load >= 0) {
        recall(load, frame, &sink);
        startTracks();
    } else {
        play[static_cast<std::size_t>(masterTrack)].index = 0;
    }
}

// ---------------------------------------------------------------- running

void Schaltwerk::startTracks()
{
    for (int t = 0; t < trackCount; ++t) {
        Play& p = play[static_cast<std::size_t>(t)];
        p.index = 0;
        p.wait = 0;
        p.started = false;
    }
}

void Schaltwerk::releaseTrack(int t, std::uint64_t frame, Sink& sink)
{
    Play& p = play[static_cast<std::size_t>(t)];
    sink.lane(t);
    if (p.soundingTarget != Seq1601::off) {
        if (p.soundingEvent == noteEvent) {
            if (p.soundingNote >= 0) sink.noteOffAt(p.soundingTarget, p.soundingNote, frame);
        } else if (p.soundingNote >= 0) {   // the gater: the same event at nothing
            const int status = statusOf[p.soundingEvent];
            if (p.soundingEvent == monoAftertouch) sink.shortAt(p.soundingTarget, status, 0, 0, frame);
            else if (p.soundingEvent == pitchBend) sink.shortAt(p.soundingTarget, status, 0, 0, frame);
            else sink.shortAt(p.soundingTarget, status, p.soundingNote, 0, frame);
        }
        for (const int n : p.chord) sink.noteOffAt(p.soundingTarget, n, frame);
    }
    p.chord.clear();
    p.soundingNote = -1;
    p.soundingTarget = Seq1601::off;
    p.gateLeft = -1;
}

void Schaltwerk::stepTrack(int t, std::uint64_t frame, Sink& sink)
{
    Play& p = play[static_cast<std::size_t>(t)];
    sink.lane(t);
    const Track& tr = edit.track[static_cast<std::size_t>(t)];
    const auto ord = order(tr);
    if (ord.empty()) return;
    const auto [s, octave] = ord[static_cast<std::size_t>(p.index % static_cast<int>(ord.size()))];
    p.stepNow = s;
    p.index = p.index + 1;
    if (t != masterTrack && p.index >= static_cast<int>(ord.size())) p.index = 0;
    if (p.soundingTarget != Seq1601::off) releaseTrack(t, frame, sink);   // the one before, still on: off first
    if (!tr.on || !tr.step[static_cast<std::size_t>(s)] || tr.target == Seq1601::off) return;
    // the arpeggiator with no keys held (and no hold) plays nothing
    if (tr.arpeggiator != inputOff && !arpHold) {
        const bool any = std::any_of(heldNotes.begin(), heldNotes.end(), [&](const auto& h) { return h.first == tr.inChannel - 1; });
        if (!any) return;
    }
    int transpose = 0;
    if (tr.transpose != inputOff) {   // the master track's transpose, when it has one, replaces the track's own
        const Track& master = edit.track[static_cast<std::size_t>(masterTrack)];
        transpose = (t != masterTrack && master.transpose != inputOff) ? transposeBy[static_cast<std::size_t>(master.inChannel - 1)]
                                                                       : transposeBy[static_cast<std::size_t>(tr.inChannel - 1)];
    }
    const int note = clampi(tr.note + tr.stepNote[static_cast<std::size_t>(s)] + 12 * octave + transpose, 0, 127);
    const int velocity = clampi(tr.velocity * tr.stepVelocity[static_cast<std::size_t>(s)] / 127, 0, 127);
    p.soundingTarget = tr.target;
    p.soundingEvent = tr.event;
    if (tr.chordTrigger != inputOff && tr.event == noteEvent) {   // every note held, struck in the track's rhythm
        for (const auto& c : chordCache) {
            if (c[0] != tr.inChannel - 1) continue;
            const int n = clampi(c[1] + tr.stepNote[static_cast<std::size_t>(s)] + 12 * octave, 0, 127);
            sink.noteOnAt(tr.target, n, std::max(1, c[2] * tr.stepVelocity[static_cast<std::size_t>(s)] / 127), frame);
            p.chord.push_back(n);
        }
        p.gateLeft = std::max(1, tr.gateTime);
        return;
    }
    switch (tr.event) {
        case noteEvent:
            sink.noteOnAt(tr.target, note, std::max(1, velocity), frame);
            p.soundingNote = note;
            p.gateLeft = std::max(1, tr.gateTime);
            break;
        case monoAftertouch: sink.shortAt(tr.target, 0xd0, velocity, 0, frame); break;
        case pitchBend: sink.shortAt(tr.target, 0xe0, 0, velocity, frame); break;
        default: sink.shortAt(tr.target, statusOf[tr.event], note, velocity, frame); break;
    }
    if (tr.event != noteEvent) {
        if (tr.gater) {
            p.soundingNote = note;
            p.gateLeft = std::max(1, tr.gateTime);
        } else {
            p.soundingTarget = Seq1601::off;
        }
    }
}

void Schaltwerk::recordStep(int t, int s, int note, int velocity)
{
    if (t < 0 || t >= trackCount || s < 0 || s >= stepCount) return;
    Track& tr = edit.track[static_cast<std::size_t>(t)];
    tr.event = noteEvent;
    tr.stepNote[static_cast<std::size_t>(s)] = static_cast<std::int8_t>(clampi(note - tr.note, -64, 63));
    tr.stepVelocity[static_cast<std::size_t>(s)] = static_cast<std::uint8_t>(clampi(velocity * 127 / std::max(1, tr.velocity), 1, 127));
    tr.step[static_cast<std::size_t>(s)] = true;
    touch();
}

void Schaltwerk::recordRest(int t, int s)
{
    if (t < 0 || t >= trackCount || s < 0 || s >= stepCount) return;
    edit.track[static_cast<std::size_t>(t)].step[static_cast<std::size_t>(s)] = false;
    touch();
}

void Schaltwerk::tickAt(std::int64_t tick, std::uint64_t frame, Sink& sink) { playTick(tick, frame, 0.0, (1u << trackCount) - 1u, sink); }

bool Schaltwerk::startLanes(std::uint32_t which, std::uint32_t others, std::int64_t from)
{
    (void)others;
    (void)from;
    for (int t = 0; t < trackCount; ++t) {
        if (!((which >> t) & 1u)) continue;
        Play& p = play[static_cast<std::size_t>(t)];
        p.index = 0;
        p.wait = edit.track[static_cast<std::size_t>(t)].delay;
        p.started = false;
    }
    fresh = false;
    return true;
}

void Schaltwerk::stopLanes(std::uint32_t which, std::uint32_t others)
{
    for (int t = 0; t < trackCount; ++t) {
        if (!((which >> t) & 1u)) continue;
        play[static_cast<std::size_t>(t)] = Play{};
        shownStep[static_cast<std::size_t>(t)] = -1;
    }
    if (!others) shownCount = 0;
}

std::int64_t Schaltwerk::cycleTicks(int t) const
{
    const Track& tr = edit.track[static_cast<std::size_t>(std::clamp(t, 0, trackCount - 1))];
    return static_cast<std::int64_t>(order(tr).size()) * std::max(1, tr.stepTime) + tr.delay;
}

void Schaltwerk::playTick(std::int64_t tick, std::uint64_t frame, double framesPerTick, std::uint32_t lanes, Sink& sink)
{
    (void)framesPerTick;
    const auto playing = [lanes](int t) { return ((lanes >> t) & 1u) != 0; };
    if (!armed || !wasRunning) return;
    if (fresh) {
        startTracks();
        for (int t = 0; t < trackCount; ++t) play[static_cast<std::size_t>(t)].wait = edit.track[static_cast<std::size_t>(t)].delay;
        sendPrograms(frame, sink);
        fresh = false;
    }
    // the notes due off this tick, then the steps
    for (int t = 0; t < trackCount; ++t) {
        Play& p = play[static_cast<std::size_t>(t)];
        if (playing(t) && p.gateLeft > 0 && --p.gateLeft == 0) releaseTrack(t, frame, sink);
    }
    {   // the master track first: when it has come round, the next pattern before anything steps
        Play& m = play[static_cast<std::size_t>(masterTrack)];
        const int size = static_cast<int>(order(edit.track[static_cast<std::size_t>(masterTrack)]).size());
        if (playing(masterTrack) ? m.wait == 0 && m.started && size > 0 && m.index >= size
                                 : (nextPattern >= 0 || nextSong >= 0) && tick % 96 == 0)   // no key on track 8: at the bar
            patternEnd(frame, sink);
    }
    std::array<int, trackCount> heard{};
    for (int t = 0; t < trackCount; ++t) {
        Play& p = play[static_cast<std::size_t>(t)];
        if (!playing(t)) {
        } else if (p.wait > 0) {
            --p.wait;
        } else {
            stepTrack(t, frame, sink);
            p.started = true;
            p.wait = std::max(1, edit.track[static_cast<std::size_t>(t)].stepTime) - 1;
        }
        heard[static_cast<std::size_t>(t)] = playing(t) ? p.stepNow : -1;
    }
    if (shownCount < static_cast<int>(shownQueue.size())) shownQueue[static_cast<std::size_t>(shownCount++)] = {frame, heard};
    else shownStep = heard;
}

void Schaltwerk::showUpTo(std::uint64_t frame)
{
    int k = 0;
    while (k < shownCount && shownQueue[static_cast<std::size_t>(k)].first <= frame) shownStep = shownQueue[static_cast<std::size_t>(k++)].second;
    if (k > 0) {
        for (int i = k; i < shownCount; ++i) shownQueue[static_cast<std::size_t>(i - k)] = shownQueue[static_cast<std::size_t>(i)];
        shownCount -= k;
    }
    if (!armed || !wasRunning) shownStep.fill(-1);
}

void Schaltwerk::run(bool transportRunning, Sink& sink)
{
    if (transportRunning && !wasRunning && armed && !startEqualsContinue) fresh = true;   // the transport started: from the top
    if ((!transportRunning && wasRunning) || (!armed && std::any_of(play.begin(), play.end(), [](const Play& p) { return p.soundingTarget != Seq1601::off; })))
        allNotesOff(sink);
    wasRunning = transportRunning;
}

void Schaltwerk::update(std::int64_t tick, bool transportRunning, Sink& sink)
{
    run(transportRunning, sink);
    if (!transportRunning) { lastTick = -1; return; }
    if (lastTick < 0) lastTick = tick - 1;
    for (std::int64_t k = lastTick + 1; k <= tick && k < lastTick + 96; ++k) tickAt(k, 0, sink);
    lastTick = tick;
    showUpTo(~std::uint64_t{0});
}

void Schaltwerk::allNotesOff(Sink& sink)
{
    for (int t = 0; t < trackCount; ++t) releaseTrack(t, 0, sink);
    shownCount = 0;
}

// ---------------------------------------------------------------- the effects' input

void Schaltwerk::midiIn(int status, int data1, int data2)
{
    const int type = status & 0xf0, ch = status & 0x0f;
    if (type == 0xb0) {   // the hold controllers
        if (data1 == arpHoldCc) arpHold = data2 > 63;
        if (data1 == chordHoldCc) chordHold = data2 > 63;
        return;
    }
    if (type == 0xc0) {   // remote: a pattern or a song by Program Change
        if (patternChannel && ch + 1 == patternChannel)
            for (int n = 0; n < patternCount; ++n)
                if (patternProgram[static_cast<std::size_t>(n)] == data1 + 1) {
                    if (armed && wasRunning) nextPattern = n; else recall(n, 0, nullptr);
                    break;
                }
        if (songChannel && ch + 1 == songChannel)
            for (int n = 0; n < songCount; ++n)
                if (songProgram[static_cast<std::size_t>(n)] == data1 + 1) {
                    songBank = n / 8;
                    pressSong(n % 8);
                    break;
                }
        return;
    }
    const bool on = type == 0x90 && data2 > 0, off = type == 0x80 || (type == 0x90 && data2 == 0);
    if (!on && !off) return;
    // the held notes, and the arpeggiator's step count with them
    const std::size_t heldBefore = static_cast<std::size_t>(std::count_if(heldNotes.begin(), heldNotes.end(), [ch](const auto& h) { return h.first == ch; }));
    if (on) heldNotes.push_back({ch, data1});
    else heldNotes.erase(std::remove(heldNotes.begin(), heldNotes.end(), Two<int, int>{ch, data1}), heldNotes.end());
    const int heldNow = static_cast<int>(std::count_if(heldNotes.begin(), heldNotes.end(), [ch](const auto& h) { return h.first == ch; }));
    for (int t = 0; t < trackCount; ++t) {
        Track& tr = edit.track[static_cast<std::size_t>(t)];
        if (tr.inChannel - 1 != ch) continue;
        if (tr.arpeggiator != inputOff && !arpHold && !chordHold) {   // into the next step, the end step following
            if (on && heldBefore < stepCount) {
                const int at = clampi(tr.start - 1 + static_cast<int>(heldBefore), 0, stepCount - 1);
                tr.stepNote[static_cast<std::size_t>(at)] = static_cast<std::int8_t>(clampi(data1 - tr.note, -64, 63));
                tr.stepVelocity[static_cast<std::size_t>(at)] = static_cast<std::uint8_t>(data2);
                if (heldBefore == 0) tr.step[static_cast<std::size_t>(tr.start - 1)] = true;
            }
            tr.end = clampi(tr.start - 1 + std::max(1, heldNow), tr.start, stepCount);
            touch();
        }
        if (on && tr.recordStep != inputOff) {   // into the record position, which moves on
            int& p = recordPos[static_cast<std::size_t>(t)];
            if (p < tr.start - 1 || p > tr.end - 1) p = tr.start - 1;
            tr.stepNote[static_cast<std::size_t>(p)] = static_cast<std::int8_t>(clampi(data1 - tr.note, -64, 63));
            tr.stepVelocity[static_cast<std::size_t>(p)] = static_cast<std::uint8_t>(data2);
            p = p + 1 > tr.end - 1 ? tr.start - 1 : p + 1;
            touch();
        }
        if (on && tr.overdub != inputOff) {   // onto the step playing now
            const int s = play[static_cast<std::size_t>(t)].stepNow;
            if (s >= 0) {
                tr.stepNote[static_cast<std::size_t>(s)] = static_cast<std::int8_t>(clampi(data1 - tr.note, -64, 63));
                tr.stepVelocity[static_cast<std::size_t>(s)] = static_cast<std::uint8_t>(data2);
                tr.step[static_cast<std::size_t>(s)] = true;
                touch();
            }
        }
    }
    if (on) transposeBy[static_cast<std::size_t>(ch)] = data1 - 60;   // C4 = no transpose
    // the chord trigger's cache
    if (!chordHold) {
        if (on) chordCache.push_back({ch, data1, data2});
        else chordCache.erase(std::remove_if(chordCache.begin(), chordCache.end(), [&](const auto& c) { return c[0] == ch && c[1] == data1; }), chordCache.end());
    } else if (off) {
        // held: releases of notes struck before the hold still count
    }
}

// ---------------------------------------------------------------- memory

namespace {
nlohmann::json trackJson(const Schaltwerk::Track& t)
{
    nlohmann::json j;
    j["event"] = t.event; j["target"] = t.target; j["in"] = t.inChannel; j["program"] = t.program;
    j["note"] = t.note; j["velocity"] = t.velocity; j["stepNote"] = t.stepNote; j["stepVelocity"] = t.stepVelocity;
    j["stepTime"] = t.stepTime; j["gateTime"] = t.gateTime; j["delay"] = t.delay; j["start"] = t.start; j["end"] = t.end;
    j["run"] = t.run; j["octaves"] = t.octaves; j["arp"] = t.arpeggiator; j["rec"] = t.recordStep; j["overdub"] = t.overdub;
    j["transpose"] = t.transpose; j["chord"] = t.chordTrigger; j["gater"] = t.gater; j["on"] = t.on; j["steps"] = t.step;
    return j;
}

void trackFrom(const nlohmann::json& j, Schaltwerk::Track& t)
{
    t.event = j.value("event", t.event); t.target = j.value("target", t.target); t.inChannel = j.value("in", t.inChannel);
    t.program = j.value("program", t.program); t.note = j.value("note", t.note); t.velocity = j.value("velocity", t.velocity);
    const auto steps = [&j](const char* key, auto& to, int low, int high) {
        if (!j.contains(key)) return;
        const auto from = j[key].get<std::array<int, Schaltwerk::stepCount>>();
        for (std::size_t k = 0; k < to.size(); ++k) to[k] = static_cast<std::decay_t<decltype(to[k])>>(clampi(from[k], low, high));
    };
    steps("stepNote", t.stepNote, -64, 63);
    steps("stepVelocity", t.stepVelocity, 0, 127);
    t.stepTime = j.value("stepTime", t.stepTime); t.gateTime = j.value("gateTime", t.gateTime); t.delay = j.value("delay", t.delay);
    t.start = j.value("start", t.start); t.end = j.value("end", t.end); t.run = j.value("run", t.run); t.octaves = j.value("octaves", t.octaves);
    t.arpeggiator = j.value("arp", t.arpeggiator); t.recordStep = j.value("rec", t.recordStep); t.overdub = j.value("overdub", t.overdub);
    t.transpose = j.value("transpose", t.transpose); t.chordTrigger = j.value("chord", t.chordTrigger); t.gater = j.value("gater", t.gater);
    t.on = j.value("on", t.on);
    if (j.contains("steps")) t.step = j["steps"].get<std::array<bool, Schaltwerk::stepCount>>();
}

nlohmann::json patternJson(const Schaltwerk::Pattern& p)
{
    nlohmann::json j;
    j["tempo"] = p.tempo;
    for (const auto& t : p.track) j["tracks"].push_back(trackJson(t));
    return j;
}

void patternFrom(const nlohmann::json& j, Schaltwerk::Pattern& p)
{
    p.tempo = j.value("tempo", p.tempo);
    if (j.contains("tracks"))
        for (std::size_t t = 0; t < p.track.size() && t < j["tracks"].size(); ++t) trackFrom(j["tracks"][t], p.track[t]);
}

nlohmann::json songJson(const Schaltwerk::Song& s)
{
    nlohmann::json j = nlohmann::json::array();
    for (const auto& st : s.steps) j.push_back({st.pattern, st.repeat, st.jump, st.mutes});
    return j;
}

void songFrom(const nlohmann::json& j, Schaltwerk::Song& s)
{
    s.steps.clear();
    for (const auto& st : j)
        if (st.is_array() && st.size() >= 4) s.steps.push_back({st[0].get<int>(), st[1].get<int>(), st[2].get<int>(), st[3].get<std::uint8_t>()});
}
}  // namespace

std::string Schaltwerk::save() const
{
    nlohmann::json j;
    j["format"] = "twonk-schaltwerk";
    j["version"] = 1;
    const Pattern blank;
    for (int n = 0; n < patternCount; ++n) {   // the ones changed from new, by number
        const nlohmann::json p = patternJson(memory[static_cast<std::size_t>(n)]);
        if (p != patternJson(blank)) j["patterns"][std::to_string(n)] = p;
    }
    j["edit"] = patternJson(edit);
    j["pattern"] = patternNumber;
    for (int n = 0; n < songCount; ++n)
        if (!songs[static_cast<std::size_t>(n)].steps.empty()) j["songs"][std::to_string(n)] = songJson(songs[static_cast<std::size_t>(n)]);
    j["songEdit"] = songJson(songEdit);
    j["link12"] = link12;
    j["link1234"] = link1234;
    j["remote"] = {{"patternChannel", patternChannel}, {"songChannel", songChannel}, {"arpHold", arpHoldCc}, {"chordHold", chordHoldCc},
                   {"patternPrograms", patternProgram}, {"songPrograms", songProgram}};
    j["masterTempo"] = masterTempoOn;
    j["editMode"] = editMode;
    j["muteMode"] = muteMode;
    return j.dump();
}

bool Schaltwerk::load(const std::string& text)
{
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded()) return false;
    const std::string format = j.value("format", "");
    if (format != "twonk-schaltwerk" && format != "groovecan-schaltwerk") return false;   // (saved before the rename to Twonk)
    for (Pattern& p : memory) p = Pattern{};
    if (j.contains("patterns"))
        for (auto it = j["patterns"].begin(); it != j["patterns"].end(); ++it) {
            const int n = std::atoi(it.key().c_str());
            if (n >= 0 && n < patternCount) patternFrom(it.value(), memory[static_cast<std::size_t>(n)]);
        }
    if (j.contains("edit")) { edit = Pattern{}; patternFrom(j["edit"], edit); }
    patternNumber = clampi(j.value("pattern", 0), 0, patternCount - 1);
    bank = patternNumber / perBank;
    for (Song& s : songs) s = Song{};
    if (j.contains("songs"))
        for (auto it = j["songs"].begin(); it != j["songs"].end(); ++it) {
            const int n = std::atoi(it.key().c_str());
            if (n >= 0 && n < songCount) songFrom(it.value(), songs[static_cast<std::size_t>(n)]);
        }
    if (j.contains("songEdit")) songFrom(j["songEdit"], songEdit);
    if (j.contains("link12")) link12 = j["link12"].get<decltype(link12)>();
    if (j.contains("link1234")) link1234 = j["link1234"].get<decltype(link1234)>();
    if (j.contains("remote")) {
        const auto& r = j["remote"];
        patternChannel = r.value("patternChannel", 0); songChannel = r.value("songChannel", 0);
        arpHoldCc = r.value("arpHold", 64); chordHoldCc = r.value("chordHold", 66);
        if (r.contains("patternPrograms")) patternProgram = r["patternPrograms"].get<decltype(patternProgram)>();
        if (r.contains("songPrograms")) songProgram = r["songPrograms"].get<decltype(songProgram)>();
    }
    masterTempoOn = j.value("masterTempo", true);
    editMode = j.value("editMode", static_cast<std::uint8_t>(editSingle));
    muteMode = j.value("muteMode", static_cast<std::uint8_t>(muteMulti));
    ++revisions;   // another memory: whoever keeps a copy of the last one must ask again
    changed = false;
    return true;
}
