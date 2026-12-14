/// @file main.cpp
/// @brief vacmod: the vacuum-tube ring modulator board (VacMod.hpp, a circuit simulation) as a
///        cell, with a stereo input: LEFT is the carrier, RIGHT (or the board's Atari Punk
///        Console) the modulator. MIDI plays the APC: notes set its pitch (and gate it), the
///        pitch bend moves it, the mod wheel (CC 1) widens its pulse.
///
/// The board is mono: its output goes to both channels. CARRIER SINE keeps the board's own
/// sine at the CAR jack instead of LEFT (then LEFT is not used). MODULATOR APC SYNC hard-syncs
/// the APC to the carrier's rising edges. MIDI events land where they fall in the block (the
/// block is run in pieces between them).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "Cell.hpp"
#include "VacMod.hpp"

namespace {

// the values, in this order (the core binds by id anyway)
enum Value {
    vModulator, vCarrier, vClip, vDrive, vCarrierHz, vCarrierLevel, vBalance, vFeedback, vApcPitch, vApcPulse, vOutput,
    vMidi, vNotes, vBend, valueCount
};
enum Modulator { mRight, mApc, mApcSync, modulatorCount };
enum Carrier { cLeft, cSine, carrierCount };
enum Notes { nGate, nHold, notesCount };
constexpr int midiCount = 18;   ///< OFF, OMNI, 1 .. 16
enum MeterId { mInLeft, mInRight, mOut, mApcGate, meterCount };

float carrierHz(float value) { return 20.0f * std::pow(250.0f, value); }   // 20 Hz .. 5 kHz
float outputDb(float value) { return -24.0f + 36.0f * value; }             // 0.667 is 0 dB
int option(float v, int count) { return std::clamp(static_cast<int>(std::lround(v)), 0, count - 1); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "vacmod");
    d.instances = 1;
    cell::setCategory(d, "ring modulator");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::setMidi(d, cell::midiNote | cell::midiControl | cell::midiPitchBend, 0);
    cell::addOption(d, "modulator", "MODULATOR", "ROUTING", {"RIGHT IN", "APC", "APC SYNC"}, mRight, cell::combo);
    cell::addOption(d, "carrier", "CARRIER", "ROUTING", {"LEFT IN", "SINE"}, cLeft, cell::combo);
    cell::addOption(d, "clip", "CLIP", "BOARD", {"CLEAN", "SILICON", "SCHOTTKY"}, 1, cell::combo);
    cell::addParam(d, "drive", "DRIVE", "BOARD", 0.0f, 1.0f, 0.25f);
    cell::addParam(d, "car.freq", "SINE FREQ", "BOARD", 0.0f, 1.0f, 0.55f);
    cell::addParam(d, "car.level", "CAR LEVEL", "BOARD", 0.0f, 1.0f, 0.7f);
    cell::addParam(d, "balance", "BALANCE", "BOARD", 0.0f, 1.0f, 0.5f);
    cell::addParam(d, "feedback", "FEEDBACK", "BOARD", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "apc.pitch", "PITCH", "APC", 0.0f, 1.0f, 0.5f);
    cell::addParam(d, "apc.pulse", "PULSE", "APC", 0.0f, 1.0f, 0.3f);
    cell::addParam(d, "output", "OUTPUT", "BOARD", 0.0f, 1.0f, 2.0f / 3.0f);
    cell::addOption(d, "midi", "CHANNEL", "MIDI", {"OFF", "OMNI", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"},
                    0);
    cell::addOption(d, "notes", "NOTES", "MIDI", {"GATE", "HOLD"}, nGate, cell::toggle);
    cell::addOption(d, "bend", "BEND", "MIDI", {"2 SEMI", "12 SEMI"}, 0, cell::toggle);
    cell::addMeter(d, "in.left", cell::level);
    cell::addMeter(d, "in.right", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "apc", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit() { vacmod::prepareTables(); }   // before the realtime thread can need them (about 1 MB, once)
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? sampleRate : 48000.0f;
        board.prepare(fs);
        reset();
    }
    void reset() override
    {
        board.prepare(fs);
        depth = 0;
        bend = 0.0f;
        wheel = 0.0f;
        lastHz = 0.0f;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float inL = 0.0f, inR = 0.0f, outPeak = 0.0f;
        for (unsigned int i = 0; i < io.frames; ++i) {
            inL = std::max(inL, std::fabs(io.in[0][i]));
            inR = std::max(inR, std::fabs(io.in[1][i]));
        }
        // in pieces between the MIDI events, each event before the piece it starts
        unsigned int next = 0;
        for (unsigned int at = 0; at < io.frames;) {
            while (next < io.midiCount && io.midi[next].frame <= at) take(io.midi[next++]);
            const unsigned int until = next < io.midiCount ? std::min(io.frames, std::max(at + 1, io.midi[next].frame)) : io.frames;
            const unsigned int n = until - at;
            const vacmod::Settings s = settings();
            board.process(io.in[0] + at, io.out[0] + at, n, s, io.in[1] + at);
            for (unsigned int i = at; i < until; ++i) {
                io.out[1][i] = io.out[0][i];
                outPeak = std::max(outPeak, std::fabs(io.out[0][i]));
            }
            if (s.usesApc()) apcLevel = std::max(apcLevel, s.apcGate);
            at = until;
        }
        while (next < io.midiCount) take(io.midi[next++]);   // any stamped past the block
        inLeft = std::max(inLeft, inL);
        inRight = std::max(inRight, inR);
        outLevel = std::max(outLevel, outPeak);
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mInLeft] = inLeft;
        m[mInRight] = inRight;
        m[mOut] = outLevel;
        m[mApcGate] = apcLevel;
        inLeft = inRight = outLevel = apcLevel = 0.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const auto hz = [&](float f) {
            if (f >= 1000.0f) std::snprintf(out, size, "%.2f kHz", static_cast<double>(f) * 0.001);
            else std::snprintf(out, size, "%.1f Hz", static_cast<double>(f));
        };
        switch (index) {
        case vDrive: {
            const float mv = vacmod::driveVolts(value) * 1000.0f;
            if (mv >= 100.0f) std::snprintf(out, size, "%.2f V", static_cast<double>(mv) / 1000.0);
            else std::snprintf(out, size, "%.1f mV", static_cast<double>(mv));
            return;
        }
        case vCarrierHz: hz(carrierHz(value)); return;
        case vBalance: std::snprintf(out, size, "%+.0f%%", static_cast<double>(value - 0.5f) * 200.0); return;
        case vApcPitch: hz(vacmod::apcHz(value)); return;
        case vApcPulse: std::snprintf(out, size, "%.2f ms", static_cast<double>(vacmod::apcPulseSeconds(value)) * 1e3); return;
        case vOutput: std::snprintf(out, size, "%+.1f dB", static_cast<double>(outputDb(value))); return;
        case vCarrierLevel:
        case vFeedback: std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0); return;
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

private:
    /// @brief One MIDI message on the chosen channel (or any, OMNI): a note into or out of the
    ///        held stack (the last on top), the bend, the mod wheel, all notes off.
    void take(const cell::MidiEvent& e)
    {
        const int midi = option(v[vMidi], midiCount);
        if (midi == 0) return;
        const int status = e.bytes[0] & 0xF0, channel = e.bytes[0] & 0x0F;
        if (midi >= 2 && channel != midi - 2) return;
        const int d1 = e.bytes[1] & 0x7F, d2 = e.bytes[2] & 0x7F;
        if (status == 0x90 || status == 0x80) {
            for (int i = 0; i < depth; ++i)   // out of the stack first, wherever it is
                if (stack[i] == d1) {
                    for (int j = i; j + 1 < depth; ++j) stack[j] = stack[j + 1];
                    --depth;
                    break;
                }
            if (status == 0x90 && d2 > 0 && depth < stackSize) stack[depth++] = d1;
        } else if (status == 0xE0) {
            bend = static_cast<float>((d2 << 7 | d1) - 8192) / 8192.0f;
        } else if (status == 0xB0) {
            if (d1 == 1) wheel = static_cast<float>(d2) / 127.0f;
            else if (d1 == 120 || d1 == 123) depth = 0;
        }
    }
    vacmod::Settings settings()
    {
        vacmod::Settings s;
        const int modulator = option(v[vModulator], modulatorCount);
        s.source = modulator == mApc ? vacmod::Settings::apc : modulator == mApcSync ? vacmod::Settings::apcSync : vacmod::Settings::track;
        s.carrierInput = option(v[vCarrier], carrierCount) == cLeft;
        s.clip = option(v[vClip], 3);
        s.drive = v[vDrive];
        s.carrierHz = carrierHz(v[vCarrierHz]);
        s.carrierLevel = v[vCarrierLevel];
        s.balance = v[vBalance];
        s.feedback = v[vFeedback];
        s.apcPitch = v[vApcPitch];
        s.apcPulse = std::clamp(v[vApcPulse] + wheel * (1.0f - v[vApcPulse]), 0.0f, 1.0f);   // the wheel opens it up to the end
        s.outputDb = outputDb(v[vOutput]);
        if (option(v[vMidi], midiCount) > 0) {   // played: the last note held sets its rate, bent
            if (depth > 0) lastHz = 440.0f * std::pow(2.0f, (static_cast<float>(stack[depth - 1]) - 69.0f) / 12.0f);
            const float range = option(v[vBend], 2) ? 12.0f : 2.0f;
            const float base = lastHz > 0.0f ? lastHz : vacmod::apcHz(s.apcPitch);
            s.apcHzPlayed = base * std::pow(2.0f, bend * range / 12.0f);
            s.apcGate = depth > 0 || option(v[vNotes], notesCount) == nHold ? 1.0f : 0.0f;
        }
        return s;
    }

    static constexpr int stackSize = 16;
    vacmod::Circuit board;
    float fs = 48000.0f;
    float v[valueCount] = {mRight, cLeft, 1.0f, 0.25f, 0.55f, 0.7f, 0.5f, 0.0f, 0.5f, 0.3f, 2.0f / 3.0f, 0.0f, nGate, 0.0f};
    int stack[stackSize] = {};
    int depth = 0;
    float bend = 0.0f, wheel = 0.0f, lastHz = 0.0f;
    float inLeft = 0.0f, inRight = 0.0f, outLevel = 0.0f, apcLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
