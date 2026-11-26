#include "Sequencer.hpp"

namespace evolver {

namespace {

/// Clock Divide (program parameter 67) in ticks of 24 a quarter: 2n 4n 8n 8H 8s 8t 16n 16H 16s
/// 16t 32n 32t 64t. The swung ones (H half swing, s full swing) alternate a long and a short
/// step around this.
constexpr int divideTicks[13] = {48, 24, 12, 12, 12, 8, 6, 6, 6, 4, 3, 2, 1};

/// Seconds without MIDI clock after which the program's tempo takes over.
constexpr double clockTimeout = 0.25;

}  // namespace

void Sequencer::setTrigger(int value) {
    trigger = static_cast<Trigger>(value < 0 ? 0 : (value > 13 ? 13 : value));
}

void Sequencer::setTempo(int bpm) { tempo = bpm < 30 ? 30 : (bpm > 250 ? 250 : bpm); }

void Sequencer::setDivide(int value) { divide = value < 0 ? 0 : (value > 12 ? 12 : value); }

void Sequencer::setStep(int index, std::uint8_t value) {
    if (index >= 0 && index < rows * steps) data[index] = value;
}

void Sequencer::midiStart() { startSeen = startSeen + 1; }
void Sequencer::midiContinue() { continueSeen = continueSeen + 1; }
void Sequencer::midiStop() { stopSeen = stopSeen + 1; }
void Sequencer::midiClock() { clockSeen = clockSeen + 1; }

bool Sequencer::keyDown() {
    keysHeld = keysHeld + 1;
    keyDownSeen = keyDownSeen + 1;
    return keysTrigger();
}

bool Sequencer::keysTrigger() const {
    switch (trigger) {
        case Trigger::all:
        case Trigger::midi:
        case Trigger::midiReset:
        case Trigger::extEnv:
        case Trigger::extEnvReset:
            return true;
        default:
            return false;   // the steps trigger; the key only says which note
    }
}

void Sequencer::keyUp() { keysHeld = keysHeld > 0 ? keysHeld - 1 : 0; }

int Sequencer::ticksPerStep() const {
    const int base = divideTicks[divide];
    switch (divide) {
        case 3: return swingLong ? 14 : 10;   // 8H
        case 4: return swingLong ? 16 : 8;    // 8s
        case 7: return swingLong ? 7 : 5;     // 16H
        case 8: return swingLong ? 8 : 4;     // 16s
        default: return base;
    }
}

bool Sequencer::clockDriven() const {
    switch (trigger) {
        case Trigger::combo:
        case Trigger::comboReset:
        case Trigger::seqOnce:
        case Trigger::seqOnceReset:
        case Trigger::extOnce:
        case Trigger::keyStep:
            return false;
        default:
            return true;
    }
}

bool Sequencer::stepsTrigger() const {
    switch (trigger) {
        case Trigger::all:
        case Trigger::seq:
        case Trigger::extSeq:
        case Trigger::extSeqReset:
            return isRunning;
        case Trigger::combo:
        case Trigger::comboReset:
            return isRunning && keysHeld > 0;
        case Trigger::seqOnce:
        case Trigger::seqOnceReset:
        case Trigger::extOnce:
            return once;
        case Trigger::keyStep:
            return true;
        default:
            return false;   // midi, midiReset, extEnv: the steps only modulate
    }
}

void Sequencer::restart() {
    for (int& p : pos) p = 0;
    tick = 0;
    swingLong = true;
}

void Sequencer::moveOn() {
    for (int r = 0; r < rows; r++) {
        int p = pos[r] + 1;
        if (p >= steps || at(r, p) == reset) p = 0;
        pos[r] = p;
    }
}

void Sequencer::startStep(Events& e) {
    e.stepped = true;
    if (!stepsTrigger() || at(0, pos[0]) == rest || at(0, pos[0]) == reset) return;
    e.gateOn = true;
    gateOpen = true;
    gateTicks = ticksPerStep() / 2 > 0 ? ticksPerStep() / 2 : 1;
}

Sequencer::Events Sequencer::advance(int frames, float fs) {
    Events e;
    // --- what the loop sent since the last block --------------------------------------
    if (stopSeen != stopTaken) {
        stopTaken = stopSeen;
        if (clockDriven()) isRunning = false;
        if (gateOpen) { gateOpen = false; e.gateOff = true; }
    }
    if (startSeen != startTaken) {
        startTaken = startSeen;
        restart();
        if (clockDriven()) {
            isRunning = true;
            startStep(e);
        }
    }
    if (continueSeen != continueTaken) {
        continueTaken = continueSeen;
        if (clockDriven()) isRunning = true;
    }
    while (keyDownSeen != keyDownTaken) {
        keyDownTaken++;
        switch (trigger) {
            case Trigger::midiReset:
            case Trigger::extEnvReset:
                restart();
                break;
            case Trigger::combo:
                if (!isRunning) { isRunning = true; startStep(e); }
                break;
            case Trigger::comboReset:
                restart();
                isRunning = true;
                startStep(e);
                break;
            case Trigger::seqOnce:
            case Trigger::seqOnceReset:
            case Trigger::extOnce:
                restart();
                isRunning = true;
                once = true;
                startStep(e);
                break;
            case Trigger::keyStep:
                moveOn();
                startStep(e);
                break;
            default:
                break;
        }
    }
    if ((trigger == Trigger::combo || trigger == Trigger::comboReset) && keysHeld == 0 && isRunning) {
        isRunning = false;
        if (gateOpen) { gateOpen = false; e.gateOff = true; }
    }

    // --- the clock: MIDI clock while it comes, the program's tempo otherwise -----------
    int ticks = 0;
    const double seconds = static_cast<double>(frames) / static_cast<double>(fs);
    if (clockSeen != clockTaken) {
        ticks = static_cast<int>(clockSeen - clockTaken);
        clockTaken = clockSeen;
        sinceMidiClock = 0.0;
        internalTicks = 0.0;
    } else {
        sinceMidiClock += seconds;
        if (sinceMidiClock > clockTimeout) {
            internalTicks += seconds * static_cast<double>(tempo) * 24.0 / 60.0;
            ticks = static_cast<int>(internalTicks);
            internalTicks -= ticks;
        }
    }

    for (int t = 0; t < ticks; t++) {
        if (gateOpen && --gateTicks <= 0) { gateOpen = false; e.gateOff = true; }
        if (!isRunning || trigger == Trigger::keyStep) continue;   // key step: keys move it, not the clock
        if (++tick < ticksPerStep()) continue;
        tick = 0;
        swingLong = !swingLong;
        const int before = pos[0];
        moveOn();
        if (once && pos[0] == 0 && before != 0) {   // the pass is through
            once = false;
            isRunning = false;
            e.stepped = true;
            continue;
        }
        startStep(e);
    }
    return e;
}

float Sequencer::value(int row) const {
    const int v = raw(row);
    return static_cast<float>(v) / 100.0f;
}

int Sequencer::raw(int row) const {
    if (row < 0 || row >= rows) return 0;
    const std::uint8_t v = at(row, pos[row]);
    return v > 100 ? 0 : v;
}

}  // namespace evolver
