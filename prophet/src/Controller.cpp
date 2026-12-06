// SPDX-License-Identifier: GPL-3.0-or-later
// The MIDI side of PicoFaceVS's VS_Controller (PicoVintageSynthCollection, (c) 2026 Michi71,
// GPL-3.0-or-later), carried over without the panel; the NRPN 16:n block replaces the panel.
#include "Controller.hpp"

#include <cstring>

#include "vs_params.h"

namespace prophet {

using provs::Engine;

namespace {

#if PROVS_HAS_PVM
constexpr bool haveChords = true;       // the chord sets come with the Pro VS Mini data
#else
constexpr bool haveChords = false;
#endif

int clampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

}  // namespace

int Controller::count(std::uint8_t bank) const {
    return bank == bankMini ? Engine::pvmPatchCount() : Engine::presetCount();
}

void Controller::init(const std::uint8_t* bankData, std::size_t size) {
    banks = bankData;
    banksSize = size;
    if (size) {
        Engine::loadVsSysex(bankData, size);
        Engine::loadPvmSysex(bankData, size);
        loadEmbeddedWaves(bankData, size);
    }
    store.load();           // a stored bank replaces the embedded one
    store.loadWaves();      // and stored waves the embedded ones, slot by slot
    while (Engine::buildUserWaves(1000)) {}      // nothing sounds yet: all at once
    Settings saved;
    if (hooks.loadSettings && hooks.loadSettings(saved)) set = saved;
    applyArp();
    applyMidi();
    select(set.bank, set.program);
    settingsDirty = false;
}

// ---- what plays ---------------------------------------------------------------------------

void Controller::select(std::uint8_t bank, int program) {
    if (bank == bankMini && count(bankMini) == 0) bank = bankVs;
    const int n = count(bank);
    const std::uint8_t before = set.bank, beforeProgram = set.program;
    set.bank = bank;
    set.program = static_cast<std::uint8_t>(clampInt(program, 0, n - 1));
    if (set.bank == bankVs) std::memcpy(edit, Engine::vsProgram(set.program), sizeof edit);
    editedFlag = false;
    comparing = false;
    play();
    if (set.bank != before || set.program != beforeProgram) settingsChanged();
    // a panel listening (parameters transmit) learns what it now edits
    if ((set.midiParams & 2) && set.bank == bankVs) sendEditBuffer();
}

void Controller::play() {
    if (set.bank == bankMini) engine.setPvmPatch(set.program);
    else engine.setVsProgram(comparing ? Engine::vsProgram(set.program) : edit);
    applyOverrides();
}

void Controller::applyOverrides() {
    provs::Params p = engine.params();
    p.gain = 0.7f * static_cast<float>(set.volume) * (1.f / 80.f);   // 80 = the engine's own level
    p.mixX = static_cast<float>(set.joyX) * (1.f / 64.f);
    p.mixY = static_cast<float>(set.joyY) * (1.f / 64.f);
    if (set.fx > 0) p.fxType = static_cast<provs::Fx::Type>(set.fx - 1);
    p.chordSet = haveChords ? set.chord : 0;
    engine.setParams(p);
}

void Controller::applyArp() {
    engine.setArpClocksPerStep(set.clocks);
    engine.setArpExternalClock(set.arpClock != 0);
    engine.setArpLatch(set.arp == 2);
    engine.setArp(set.arp != 0);
}

void Controller::applyMidi() {
    engine.setArpOut(set.arpChannel != 0);
    engine.setOverflow(set.overflow != 0);
}

// ---- channels: receive modes 1, 3 and 4 as on the VS ----------------------------------------

bool Controller::target(std::uint8_t ch, Target& t) const {
    const bool two = engine.params().keyMode != provs::kKeyNormal;
    t = {Engine::kAllVoices, -1, -1, false};
    ch &= 15;
    const std::uint8_t right = set.rightChannel, left = set.leftChannel;
    if (set.midiMode == 0) return true;                      // mode 1: any channel
    if (set.midiMode == 1) {                                 // mode 3
        if (!two || left == right) return ch == right;
        if (ch == right) { t.layer = 0; t.voices = engine.layerVoices(0); return true; }
        if (ch == left)  { t.layer = 1; t.voices = engine.layerVoices(1); return true; }
        return false;
    }
    // Mode 4: one voice per channel, wrapping past 16; where the two ranges of a split overlap,
    // the right program has the channel
    const int n = two ? 4 : 8;
    int d = (ch - right) & 15;
    if (d < n) { t.voice = d; t.voices = 1u << d; return true; }
    if (two) {
        d = (ch - left) & 15;
        if (d < 4) { t.voice = 4 + d; t.voices = 1u << (4 + d); return true; }
    }
    // the channel below a range is its global channel
    if (ch == ((right - 1) & 15)) { t.voices = engine.layerVoices(0); t.global = true; return true; }
    if (two && ch == ((left - 1) & 15)) { t.voices = engine.layerVoices(1); t.global = true; return true; }
    return false;
}

void Controller::noteOn(std::uint8_t ch, std::uint8_t note, std::uint8_t velocity) {
    Target t;
    if (!target(ch, t) || t.global) return;
    if (t.voice >= 0) engine.voiceOn(t.voice, note, velocity);
    else if (t.layer >= 0) engine.layerOn(t.layer, note, velocity);
    else engine.noteOn(note, velocity);
    noteSeen = true;
}

void Controller::noteOff(std::uint8_t ch, std::uint8_t note) {
    Target t;
    if (!target(ch, t) || t.global) return;
    if (t.voice >= 0) engine.voiceOff(t.voice, note);
    else if (t.layer >= 0) engine.layerOff(t.layer, note);
    else engine.noteOff(note);
}

void Controller::controlChange(std::uint8_t ch, std::uint8_t cc, std::uint8_t value) {
    Target t;
    if (!target(ch, t)) return;
    const float v = static_cast<float>(value) * (1.f / 127.f);
    switch (cc) {
    case 32: midiBank = value; break;                                // bank select LSB
    case 1:                                                          // mod wheel
    case 4: engine.setModWheel(v, t.voices); break;                  // foot pedal: the same
    case 2: engine.setPressure(v, t.voices); break;                  // breath: as pressure
    case 7: setting(static_cast<std::uint8_t>(Setting::volume), static_cast<std::uint8_t>((value * 100 + 63) / 127)); break;
    case 16:                                                         // joystick x, y: 64 = centre
    case 17:
        engine.setJoystick(cc - 16, value >= 127 ? 1.f : (static_cast<float>(value) - 64.f) * (1.f / 64.f), t.voices);
        break;
    case 64:                                                         // the alternate-release footswitch
    case 69: engine.setAltRelease(value >= 64); break;               // its second number
    case 66: engine.setHold(value >= 64); break;
    case 98: paramLsb = value; break;                                // parameter select LSB, MSB
    case 99: paramMsb = value; break;
    case 38: dataLsb = value; break;                                 // data entry LSB
    case 6: {                                                        // data entry MSB
        if (paramMsb == settingsNrpnMsb) {                           // groovecan: the panel's settings
            setting(paramLsb, value);
            dataLsb = 0;
            break;
        }
        if (!(set.midiParams & 1) || set.bank != bankVs || comparing) break;
        const vs::ParamDef* p = vs::paramByMidi((paramMsb << 7) | paramLsb);
        // @0x50BE: eight bits, the top one of the LSB below the seven of the MSB
        if (p && vs::paramSetSlider(*p, edit, (value << 1) | (dataLsb >> 6))) {
            editedFlag = true;
            play();
        }
        dataLsb = 0;
        break;
    }
    case 120:
    case 123: engine.allNotesOff(); break;
    default: break;
    }
}

void Controller::pitchBend(std::uint8_t ch, std::int16_t bend) {
    Target t;
    if (target(ch, t)) engine.pitchBend(static_cast<float>(bend) * (1.f / 8192.f), t.voices);
}

void Controller::pressure(std::uint8_t ch, std::uint8_t value) {
    Target t;
    if (target(ch, t)) engine.setPressure(static_cast<float>(value) * (1.f / 127.f), t.voices);
}

void Controller::programChange(std::uint8_t ch, std::uint8_t program) {
    Target t;
    if (!target(ch, t)) return;
    // on the left channel of a split or double: the linked program only (field 61)
    if (t.layer == 1 || (t.voice >= 4 && engine.params().keyMode != provs::kKeyNormal)) {
        if (set.bank == bankVs && program < 100 && !comparing) { edit[61] = program; editedFlag = true; play(); }
        return;
    }
    const std::uint8_t bank = midiBank == 1 ? bankMini : bankVs;
    if (program >= count(bank)) return;          // past the end: ignored, not wrapped
    select(bank, program);
}

void Controller::realtime(std::uint8_t status) {
    if (status == 0xF8) engine.arpTick();        // MIDI clock steps the arpeggiator when set to
}

// ---- groovecan's settings block (NRPN 16:n) -------------------------------------------------

void Controller::setting(std::uint8_t number, std::uint8_t value) {
    const int v = value;
    switch (static_cast<Setting>(number)) {
    case Setting::volume: set.volume = static_cast<std::uint8_t>(clampInt(v, 0, 100)); applyOverrides(); break;
    case Setting::fx: set.fx = static_cast<std::uint8_t>(clampInt(v, 0, 4)); applyOverrides(); break;
    case Setting::arp: set.arp = static_cast<std::uint8_t>(clampInt(v, 0, 2)); applyArp(); break;
    case Setting::clocks: set.clocks = static_cast<std::uint8_t>(clampInt(v, 1, 24)); applyArp(); break;
    case Setting::arpClock: set.arpClock = v ? 1 : 0; applyArp(); break;
    case Setting::chord: set.chord = static_cast<std::uint8_t>(clampInt(v, 0, 8)); applyOverrides(); break;
    case Setting::midiMode: set.midiMode = static_cast<std::uint8_t>(clampInt(v, 0, 2)); engine.allNotesOff(); break;
    case Setting::rightChannel: set.rightChannel = static_cast<std::uint8_t>(v & 15); engine.allNotesOff(); break;
    case Setting::leftChannel: set.leftChannel = static_cast<std::uint8_t>(v & 15); engine.allNotesOff(); break;
    case Setting::arpChannel: set.arpChannel = static_cast<std::uint8_t>(clampInt(v, 0, 16)); applyMidi(); break;
    case Setting::midiParams: set.midiParams = static_cast<std::uint8_t>(v & 3); break;
    case Setting::overflow: set.overflow = v ? 1 : 0; applyMidi(); break;
    case Setting::joyX: set.joyX = static_cast<std::int8_t>(clampInt(v - 64, -64, 64)); applyOverrides(); break;
    case Setting::joyY: set.joyY = static_cast<std::int8_t>(clampInt(v - 64, -64, 64)); applyOverrides(); break;
    case Setting::arpTranspose: engine.setArpTranspose(v - 64); return;     // not kept, as on the VS
    case Setting::write: if (v < 100) write(v); return;
    case Setting::compare:
        if (set.bank == bankVs) { comparing = v != 0; play(); }
        return;
    case Setting::factoryReset: if (v == 127) factoryReset(); return;
    case Setting::sendEdit: sendEditBuffer(); return;
    default: return;
    }
    settingsChanged();
}

void Controller::write(int slot) {
    if (set.bank != bankVs) return;              // the Mini's patches are played, not edited
    if (slot >= Engine::presetCount()) Engine::setVsBankCount(slot + 1);
    Engine::storeVsProgram(slot, edit);
    store.touch(slot);
    changed();
    select(bankVs, slot);
}

void Controller::factoryReset() {
    Engine::resetVsBank();
    Engine::resetPvmBank();
    Engine::clearUserWaves();
    if (banksSize) {
        Engine::loadVsSysex(banks, banksSize);
        Engine::loadPvmSysex(banks, banksSize);
        loadEmbeddedWaves(banks, banksSize);
    }
    store.touchAll();
    store.touchWaves();
    changed();
    engine.allNotesOff();
    select(bankVs, 0);
}

// ---- SysEx ----------------------------------------------------------------------------------

void Controller::sysEx(const std::uint8_t* data, std::size_t length) {
    if (length < 4 || data[0] != 0xF0) return;

    if (data[1] == 0x7E) {                               // sample dump standard
        const int wave = dump.sampleDump(data, length, set.rightChannel, nowMs);
        if (wave >= 0) {
            Engine::setUserWave(wave, dump.received());
            store.touchWaves();
            changed();
        }
        return;
    }
    if (data[1] != 0x01) return;                         // not Sequential

    if (data[2] == 0x00) {                               // dump request (@0x4BC6)
        if (length < 5) return;
        const std::uint8_t nn = data[3];
        if (nn == 0x7F) dump.sendWaves();
        else if (nn == 0x7E) sendEditBuffer();           // groovecan: the edit buffer
        else if (nn == 0x64) dump.sendBank();
        else if (nn < 100) dump.sendProgram(Engine::vsProgram(nn), nn);
        return;
    }
    if (data[2] == 0x0A && data[3] == 0x7F) {            // all user waves
        receiveWaves(data, length);
        return;
    }

    const int nVs = Engine::loadVsSysex(data, length);
    const int nMini = Engine::loadPvmSysex(data, length);
    if (nVs + nMini == 0) return;
    if (nVs) {
        store.touchAll();
        changed();
    }
    engine.allNotesOff();
    select(set.bank, set.program);
}

void Controller::receiveWaves(const std::uint8_t* data, std::size_t length) {
    if (!applyWaves(data, length)) return;
    store.touchWaves();
    changed();
}

// The user waves of a VS wave dump in the embedded .syx files (roms/), as the factory waves: a
// board that has stored waves of its own puts those over them.
void Controller::loadEmbeddedWaves(const std::uint8_t* data, std::size_t size) {
    for (std::size_t i = 0; i + 4 < size; ++i) {
        if (data[i] != 0xF0 || data[i + 1] != 0x01 || data[i + 2] != 0x0A || data[i + 3] != 0x7F) continue;
        std::size_t end = i + 4;
        while (end < size && data[end] != 0xF7) ++end;
        if (end < size) applyWaves(data + i, end - i + 1);
        i = end;
    }
}

bool Controller::applyWaves(const std::uint8_t* data, std::size_t length) {
    constexpr std::size_t nibbles = 2 * Engine::kWaveRecordBytes;
    if (length != 4 + Engine::kUserWaves * nibbles + 1) return false;
    for (std::size_t i = 4; i + 1 < length; ++i)
        if (data[i] > 15) return false;
    for (int w = 0; w < Engine::kUserWaves; ++w) {
        const std::uint8_t* nib = data + 4 + static_cast<std::size_t>(w) * nibbles;
        std::uint8_t record[Engine::kWaveRecordBytes];
        for (int k = 0; k < Engine::kWaveRecordBytes; ++k)
            record[k] = static_cast<std::uint8_t>((nib[2 * k] << 4) | nib[2 * k + 1]);
        std::int16_t samples[Engine::kWaveSamples];
        Engine::unpackWave(record, samples);
        bool any = false;
        for (std::int16_t s : samples) any |= s != 0;
        if (any) Engine::setUserWave(w, samples); else Engine::clearUserWave(w);
    }
    return true;
}

void Controller::sendEditBuffer() {
    if (set.bank != bankVs) return;
    dump.sendProgram(edit, set.program);         // F0 01 0A nn ..., nn = the selected program
}

void Controller::sendChannelMessage(std::uint8_t status, std::uint8_t d1, std::uint8_t d2) {
    if (vs_sysex_room() < 3) return;
    const std::uint8_t m[3] = {status, d1, d2};
    vs_sysex_write(m, 3);
}

// ---- main loop ------------------------------------------------------------------------------

bool Controller::poll(std::uint32_t now) {
    nowMs = now;
    dump.poll(now);

    // Notes the engine hands on: the arpeggiator's on its channel, overflow on the right one
    Engine::NoteOut e;
    while (engine.popNoteOut(e)) {
        if (e.arp && set.arpChannel == 0) continue;
        const std::uint8_t ch = e.arp ? static_cast<std::uint8_t>(set.arpChannel - 1) : set.rightChannel;
        sendChannelMessage(static_cast<std::uint8_t>((e.on ? 0x90 : 0x80) | (ch & 15)), e.note, e.on ? e.velocity : 64);
    }

    // The levels of a user wave that has changed: a few harmonics a tick
    Engine::buildUserWaves(8);

    // Flash: once things have been quiet for a while and nothing sounds, since an erase stops
    // the CPU (and the audio is held at silence meanwhile, see Audio::quiet).
    const bool idle = engine.activeVoices() == 0 && !dump.busy();
    if (idle && store.dirty() && (now - memChangedMs) > storeQuietMs) {
        if (hooks.flashBegin) hooks.flashBegin();
        store.store();
        if (hooks.flashEnd) hooks.flashEnd();
    }
    if (idle && settingsDirty && (now - settingsChangedMs) > storeQuietMs && hooks.saveSettings) {
        if (hooks.flashBegin) hooks.flashBegin();
        hooks.saveSettings(set);
        if (hooks.flashEnd) hooks.flashEnd();
        settingsDirty = false;
    }
    const bool seen = noteSeen;
    noteSeen = false;
    return seen;
}

}  // namespace prophet
