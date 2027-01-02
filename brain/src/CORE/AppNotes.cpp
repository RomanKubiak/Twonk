#include "AppParts.hpp"

/// @file AppNotes.cpp
/// @brief Notes: the sequencers' and arpeggiators' to what they play, the MIDI controllers' to the page on screen.

void App::mc202Out()
{
    // CH-2 (or CH-1, swapped): each note at the moment its frame is heard, on its MIDI OUT
    Mc202& m = engine.mc202();
    const Parameter* dest = params.find("mc202.1.midi.dest");
    const Parameter* channel = params.find("mc202.1.midi.channel");
    const int d = dest ? dest->intValue() : 0;
    const int ch = channel ? std::clamp(channel->intValue(), 1, 16) : 1;
    Mc202::OutEvent e;
    while (m.popOut(e)) {
        if (d <= 0) continue;
        const unsigned char status = static_cast<unsigned char>((e.velocity ? 0x90 : 0x80) | (ch - 1));
        midiHub.send(d, {status, e.note, static_cast<unsigned char>(e.velocity ? e.velocity : 64)}, secondsUntilHeard(static_cast<double>(e.frame)));
    }
}

namespace {
/// @brief Where a 1601 output on VACMOD or DRONE sends its notes: the hub's internal
///        destination and the channel (-1: not one of those).
std::pair<int, int> hubTarget(int target)
{
    if (target >= Seq1601::vacmod1 && target <= Seq1601::vacmod4) return {MidiHub::vacmodOut, target - Seq1601::vacmod1};
    if (target >= Seq1601::drone1 && target <= Seq1601::drone2) return {MidiHub::droneOut, target - Seq1601::drone1};
    if (const synths::Id s = Seq1601::synthOf(target); s.kind >= 0) return {MidiHub::synthOut(s.kind, s.index), 0};
    if (target == Seq1601::proOne2) return {MidiHub::proOneOut, 0};   // an old session's: it plays the first
    if (target == Seq1601::mc202) return {MidiHub::mc202Out, 0};
    if (target == Seq1601::partials) return {MidiHub::droneOut, Engine::droneCount + 1};
    if (target == Seq1601::slicer) return {MidiHub::slicerOut, 0};
    if (target >= Seq1601::rack1 && target < Seq1601::rack1 + e99::channels) return {MidiHub::rackOut, target - Seq1601::rack1};
    if (target >= Seq1601::fx1 && target < Seq1601::moreSynths) return {MidiHub::fxOut + target - Seq1601::fx1, 0};
    return {-1, 0};
}
}  // namespace

void App::SeqNotes::shortAt(int target, int status, int data1, int data2, std::uint64_t frame)
{
    const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
    const auto d1 = static_cast<unsigned char>(std::clamp(data1, 0, 127)), d2 = static_cast<unsigned char>(std::clamp(data2, 0, 127));
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
        std::vector<unsigned char> bytes = {static_cast<unsigned char>((status & 0xf0) | channel), d1};
        if ((status & 0xf0) != 0xc0 && (status & 0xf0) != 0xd0) bytes.push_back(d2);
        app.midiHub.send(dest, bytes, delay);
        return;
    }
    if (target >= Seq1601::evoA && target <= Seq1601::evoD)   // an Evolver: on its own channel
        app.evolverLink.sendShort(target - Seq1601::evoA, status & 0xf0, d1, d2);
    // the board, the 303s and the CHIP slots take notes only
}

void App::systemMessage(int target, const std::vector<unsigned char>& bytes, double delay)
{
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) midiHub.send(dest, bytes, delay);
}

void App::ArpNotes::on(const KeyArp& arp, int note, int velocity, std::uint64_t frame)
{
    if (arp.target >= 0) {
        app.seqNotes.noteOnAt(arp.target, note, velocity, frame);
        return;
    }
    if (arp.hubDestination <= 0) return;
    const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
    app.midiHub.send(arp.hubDestination, {static_cast<unsigned char>(0x90 | arp.hubChannel), static_cast<unsigned char>(note),
                                          static_cast<unsigned char>(std::clamp(velocity, 1, 127))}, delay);
}

void App::ArpNotes::off(const KeyArp& arp, int note, std::uint64_t frame)
{
    if (arp.target >= 0) {
        app.seqNotes.noteOffAt(arp.target, note, frame);
        return;
    }
    if (arp.hubDestination <= 0) return;
    const double delay = frame == 0 || !app.engine.isRunning() ? 0.0 : app.secondsUntilHeard(static_cast<double>(frame));
    app.midiHub.send(arp.hubDestination, {static_cast<unsigned char>(0x80 | arp.hubChannel), static_cast<unsigned char>(note), 0}, delay);
}

void App::pumpArps()
{
    // a short window ahead (letting go of a key stops the arp within it), the frames as the steps'
    const TransportLine::Snapshot line = transport.snapshot();
    if (!engine.isRunning()) {
        for (KeyArp* a : KeyArp::all())
            if (!a->takes()) a->silence(arpNotes);
        for (int i = 0; i < PolySeq::count; ++i) PolySeq::of(i).silence(polyNotes);
        synthPlayer.silence(rollNotes);
        return;
    }
    const std::int64_t now = static_cast<std::int64_t>(engine.framesRendered());
    const std::int64_t horizon = now + static_cast<std::int64_t>(0.06 * line.rate);
    for (KeyArp* a : KeyArp::all()) a->pump(arpNotes, now, horizon, line);
    for (int i = 0; i < PolySeq::count; ++i) PolySeq::of(i).pump(polyNotes, now, horizon, line);
    synthPlayer.pump(rollNotes, now, horizon, line);
    rollNotes.frame(synthPlayer);
}

void App::SeqNotes::noteOn(int target, int note, int velocity)
{
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
        app.midiHub.send(dest, {static_cast<unsigned char>(0x90 | channel), static_cast<unsigned char>(note), static_cast<unsigned char>(std::clamp(velocity, 1, 127))});
        return;
    }
    if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3)
        app.odyssey.noteOn(target - Seq1601::oddy1, note, velocity);
    else if (target >= Seq1601::evoA && target <= Seq1601::evoD)
        app.evolverLink.sendShort(target - Seq1601::evoA, 0x90, note, velocity);
    else if (target >= Seq1601::tb1 && target <= Seq1601::tb4)
        app.engine.tb303Note(target - Seq1601::tb1, note, true);
    else if (target >= Seq1601::chip1 && target <= Seq1601::chip8)
        app.engine.chips().note(target - Seq1601::chip1, note, std::max(1, velocity));
}

void App::SeqNotes::noteOnAt(int target, int note, int velocity, std::uint64_t frame)
{
    if (frame == 0 || !app.engine.isRunning()) {
        noteOn(target, note, velocity);
        return;
    }
    const double delay = app.secondsUntilHeard(static_cast<double>(frame));
    const auto vel = static_cast<unsigned char>(std::clamp(velocity, 1, 127));
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {   // on time, through the hub
        app.midiHub.send(dest, {static_cast<unsigned char>(0x90 | channel), static_cast<unsigned char>(note), vel}, delay);
        return;
    }
    if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3) {
        const int voice = target - Seq1601::oddy1;
        // a voice set to play over MIDI instead of on the board, as OdysseyLink's route does
        const std::string p = "synth.v" + std::to_string(voice + 1) + ".midi";
        const Parameter* dest = app.params.find(p + ".dest");
        const Parameter* channel = app.params.find(p + ".channel");
        if (dest && dest->intValue() != MidiHub::off)
            app.midiHub.send(dest->intValue(), {static_cast<unsigned char>(0x90 | ((channel ? channel->intValue() : 1) - 1)), static_cast<unsigned char>(note), vel}, delay);
        else
            app.midiHub.send(MidiHub::oddy, {static_cast<unsigned char>(0x90 | voice), static_cast<unsigned char>(note), vel}, delay);
    } else if (target >= Seq1601::evoA && target <= Seq1601::evoD) {
        EvolverLink* link = &app.evolverLink;
        const int unit = target - Seq1601::evoA;
        app.midiHub.callAt(delay, [link, unit, note, vel] { link->sendShort(unit, 0x90, note, vel); });
    } else if (target >= Seq1601::tb1 && target <= Seq1601::tb4) {
        app.engine.tb303Note(target - Seq1601::tb1, note, true, frame);
    } else if (target >= Seq1601::chip1 && target <= Seq1601::chip8) {
        app.engine.chips().note(target - Seq1601::chip1, note, vel, frame);
    }
}

void App::SeqNotes::noteOffAt(int target, int note, std::uint64_t frame)
{
    if (frame == 0 || !app.engine.isRunning()) {
        noteOff(target, note);
        return;
    }
    const double delay = app.secondsUntilHeard(static_cast<double>(frame));
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
        app.midiHub.send(dest, {static_cast<unsigned char>(0x80 | channel), static_cast<unsigned char>(note), 0}, delay);
        return;
    }
    if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3) {
        const int voice = target - Seq1601::oddy1;
        const std::string p = "synth.v" + std::to_string(voice + 1) + ".midi";
        const Parameter* dest = app.params.find(p + ".dest");
        const Parameter* channel = app.params.find(p + ".channel");
        if (dest && dest->intValue() != MidiHub::off)
            app.midiHub.send(dest->intValue(), {static_cast<unsigned char>(0x80 | ((channel ? channel->intValue() : 1) - 1)), static_cast<unsigned char>(note), 0}, delay);
        else
            app.midiHub.send(MidiHub::oddy, {static_cast<unsigned char>(0x80 | voice), static_cast<unsigned char>(note), 0}, delay);
    } else if (target >= Seq1601::evoA && target <= Seq1601::evoD) {
        EvolverLink* link = &app.evolverLink;
        const int unit = target - Seq1601::evoA;
        app.midiHub.callAt(delay, [link, unit, note] { link->sendShort(unit, 0x80, note, 0); }, true);
    } else if (target >= Seq1601::tb1 && target <= Seq1601::tb4) {
        app.engine.tb303Note(target - Seq1601::tb1, note, false, frame);
    } else if (target >= Seq1601::chip1 && target <= Seq1601::chip8) {
        app.engine.chips().note(target - Seq1601::chip1, note, 0, frame);
    }
}

void App::SeqNotes::noteOff(int target, int note)
{
    if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
        app.midiHub.send(dest, {static_cast<unsigned char>(0x80 | channel), static_cast<unsigned char>(note), 0});
        return;
    }
    if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3)
        app.odyssey.noteOff(target - Seq1601::oddy1, note);
    else if (target >= Seq1601::evoA && target <= Seq1601::evoD)
        app.evolverLink.sendShort(target - Seq1601::evoA, 0x80, note, 0);
    else if (target >= Seq1601::tb1 && target <= Seq1601::tb4)
        app.engine.tb303Note(target - Seq1601::tb1, note, false);
    else if (target >= Seq1601::chip1 && target <= Seq1601::chip8)
        app.engine.chips().note(target - Seq1601::chip1, note, 0);
}

LivePlay::Route App::liveRoute(const View::LiveTarget& t) const
{
    LivePlay::Route r;
    switch (t.kind) {
    case View::LiveTarget::drums:
        r.kind = LivePlay::Route::queued;
        r.unit = -1;
        break;
    case View::LiveTarget::device:
        r.kind = LivePlay::Route::hub;
        r.destination = t.destination;
        r.channel = std::clamp(t.channel, 1, 16) - 1;
        break;
    case View::LiveTarget::instrument: {
        const int target = t.target;
        if (const auto [dest, channel] = hubTarget(target); dest >= 0) {
            r.kind = LivePlay::Route::hub;
            r.destination = dest;
            r.channel = channel;
        } else if (target >= Seq1601::chip1 && target <= Seq1601::chip8) {
            r.kind = LivePlay::Route::hub;
            r.destination = MidiHub::chip;
            r.channel = target - Seq1601::chip1;
        } else if (target >= Seq1601::oddy1 && target <= Seq1601::oddy3) {
            // the board's voice, or the MIDI OUT the voice is set to play on instead
            const int voice = target - Seq1601::oddy1;
            const std::string p = "synth.v" + std::to_string(voice + 1) + ".midi";
            const Parameter* dest = params.find(p + ".dest");
            const Parameter* channel = params.find(p + ".channel");
            r.kind = LivePlay::Route::hub;
            if (dest && dest->intValue() != MidiHub::off && dest->intValue() != MidiHub::oddy) {
                r.destination = dest->intValue();
                r.channel = std::clamp(channel ? channel->intValue() : 1, 1, 16) - 1;
            } else {
                r.destination = MidiHub::oddy;
                r.channel = voice;
            }
        } else if (target >= Seq1601::evoA && target <= Seq1601::evoD) {
            r.kind = LivePlay::Route::evolver;
            r.unit = target - Seq1601::evoA;
        } else if (target >= Seq1601::tb1 && target <= Seq1601::tb4) {
            r.kind = LivePlay::Route::queued;   // the 303s take their notes on the control thread
            r.unit = target - Seq1601::tb1;
        }
        break;
    }
    default: break;
    }
    return r;
}

void App::liveFrame()
{
    const View::LiveTarget shown = menuBar.current().liveTarget();
    if (shown.kind != View::LiveTarget::none) liveShown = shown;
    livePlay.setRoute(liveRoute(liveShown));
    // a controller's knobs, delivered to a device CTRLR shows: its controls follow (not sent again)
    for (const LivePlay::Forwarded& f : livePlay.takeForwarded())
        ctrlrView.forwarded(f.destination, f.channel, {f.bytes[0], f.bytes[1], f.bytes[2]});
    live::setShown(liveShown);

    if (++liveListenAge > 120) {   // every two seconds or so: the inputs, less those spoken for
        liveListenAge = 0;
        std::vector<std::string> exclude, include;
        for (const std::string& port : midiThru.ports())
            if (midiThru.destination(port) != MidiHub::off) exclude.push_back(port);   // patched on ROUTING
        exclude.push_back(prefs.get(Prefs::odysseyIn));
        for (const char* k : {"evolver.a.in", "evolver.b.in", "evolver.c.in", "evolver.d.in"}) exclude.push_back(prefs.get(k));
        for (const std::string& port : ctrlrView.instanceInputs()) exclude.push_back(port);
        for (int s = 0; s < MidiHub::maxDevices; ++s) {
            const std::string name = prefs.get(MidiHub::deviceKey(s));
            if (name.empty()) continue;
            const std::string play = prefs.get(MidiHub::deviceKey(s, ".play"));
            if (play == "0") exclude.push_back(name);
            else if (play == "1") include.push_back(name);
        }
        livePlay.listen(exclude, include);
        rec::Recorder::get().keyboard = !livePlay.ports().empty();
    }

    // every note as it was played: for what records
    rec::Recorder& recorder = rec::Recorder::get();
    const NoteSource* const onScreen = &menuBar.current() == &notesView ? notesView.current() : nullptr;
    const TransportLine::Snapshot line = transport.snapshot();
    const std::int64_t frameNow = engine.isRunning() ? static_cast<std::int64_t>(engine.framesRendered()) : transport.now();
    const auto clockNow = std::chrono::steady_clock::now();
    for (const LivePlay::Heard& h : livePlay.takeHeard()) {
        recorder.push({h.on, h.note, h.velocity, std::chrono::duration<double>(h.at.time_since_epoch()).count()});
        // ... and for the note sequencers a keyboard starts, on the tick it was struck at
        const double ago = std::max(0.0, std::chrono::duration<double>(clockNow - h.at).count());
        noteSources.key(h.on, h.note, h.channel, line.tickAt(static_cast<double>(frameNow) - ago * line.rate), onScreen);
    }
    recorder.idle(rec::Recorder::now());
    for (int k = 0; k < synths::poly; ++k)   // recorded, a key held plays the voice
        for (int i = 0; i < synths::each; ++i)
            engine.synth(k, i).control(cell::ctlMonitor, recorder.mode(synths::owner(k, i)) != rec::off ? 1.0f : 0.0f);

    for (const LivePlay::Queued& q : livePlay.take()) {
        const int status = q.bytes[0] & 0xf0, note = q.bytes[1], velocity = q.bytes[2];
        const bool on = status == 0x90 && velocity > 0, off = status == 0x80 || (status == 0x90 && velocity == 0);
        if (q.route.unit < 0) {
            if (on) liveDrums(note, velocity);
        } else if (q.route.unit < Engine::tb303Count && (on || off)) {
            engine.tb303Note(q.route.unit, note, on);
        }
    }
}
