#include "AppParts.hpp"

/// @file AppDrums.cpp
/// @brief The drum tracks: steps sent out as they are due, sounds loaded, the sampler's SFZ.

double App::secondsUntilHeard(double frame) const
{
    if (!engine.isRunning())
        return 0.0;
    const double s = std::chrono::duration<double>(engine.heardAt(frame) - std::chrono::steady_clock::now()).count();
    return std::max(0.0, s);
}

std::chrono::steady_clock::time_point App::heardAt(double frame) const
{
    if (engine.isRunning())
        return engine.heardAt(frame);
    const TransportLine::Snapshot line = transport.snapshot();
    return std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                                  std::chrono::duration<double>((frame - static_cast<double>(transport.now())) / line.rate));
}

void App::triggerSteps()
{
    // Control-thread producer, a window ahead of the audio: every step whose tick falls in the
    // next stretch of the sample clock is queued with the frame it falls on, and the engine plays
    // it on that very sample. The UI's frame rate (half of it when idle) no longer moves a note;
    // it only has to come round before the window runs out.
    const std::uint64_t rendered = engine.framesRendered();
    // steps that missed their frame (the UI held up longer than the window): said in the log
    {
        const auto t = std::chrono::steady_clock::now();
        if (t >= nextLateReport) {
            nextLateReport = t + std::chrono::seconds(10);
            std::uint32_t frames = 0;
            if (const std::uint32_t late = engine.takeLateEvents(frames))
                std::printf("timing: %u events reached the audio after their frame (up to %.1f ms late)\n", late,
                            static_cast<double>(frames) * 1000.0 / std::max(1u, engine.sampleRate()));
        }
    }
    // the hits now being heard: their envelopes, for the screens and the visualizer
    if (!pendingHits.empty()) {
        std::size_t kept = 0;
        for (const PendingHit& h : pendingHits) {
            if (h.frame <= rendered) {
                if (h.track >= 0 && static_cast<std::size_t>(h.track) < trackEnv.size())
                    trackEnv[static_cast<std::size_t>(h.track)] = h.level;
                hitEnv = std::max(hitEnv, h.level);
            } else {
                pendingHits[kept++] = h;
            }
        }
        pendingHits.resize(kept);
    }
    if (!engine.isRunning())
        return;

    const TransportLine::Snapshot line = transport.snapshot();
    if (!line.running) {
        scheduling = false;
        return;
    }
    const std::int64_t now = static_cast<std::int64_t>(rendered);
    if (!scheduling) {   // a start (from tick 0) or a resume (from the tick it paused on)
        nextTick = static_cast<std::int64_t>(std::ceil(std::max(line.anchorTick, line.tickAt(now))));
        schedulingStart = nextTick;   // the steps within half a step of it are caught up there
        scheduling = true;
    }
    const std::int64_t horizon = now + static_cast<std::int64_t>(lookaheadSeconds * line.rate);
    const std::int64_t last = static_cast<std::int64_t>(std::floor(line.tickAt(horizon)));
    // after a stall longer than the window, the steps long gone are dropped, not played in a heap
    const std::int64_t oldest = static_cast<std::int64_t>(std::ceil(line.tickAt(now - static_cast<std::int64_t>(0.05 * line.rate))));
    nextTick = std::max(nextTick, oldest);

    std::vector<Track>& tracks = sequencer.tracks();
    if (trackEnv.size() != tracks.size())
        trackEnv.assign(tracks.size(), 0.0f);
    const double ticksPerFrame = line.ticksPerFrame();
    const bool held = ton4ble.hasSources();
    for (; nextTick <= last; ++nextTick) {
        const std::int64_t tick = nextTick;
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            const int ticksPerStep = Track::divisions[static_cast<std::size_t>(tracks[i].division())].ticksPerStep;
            // a step is looked at half a step before its own tick, so a nudge can put it early:
            // the step whose tick is half a step on - and, at the start, those already that close
            const std::int64_t half = ticksPerStep / 2;
            std::int64_t boundaries[8];
            int boundaryCount = 0;
            if ((tick + half) % ticksPerStep == 0) boundaries[boundaryCount++] = tick + half;
            if (tick == schedulingStart)
                for (std::int64_t b = tick; b < tick + half && boundaryCount < 8; ++b)
                    if (b % ticksPerStep == 0) boundaries[boundaryCount++] = b;
            for (int bi = 0; bi < boundaryCount; ++bi) {
            const std::int64_t boundary = boundaries[bi];
            const int step = static_cast<int>((boundary / ticksPerStep) % std::max(1, tracks[i].length()));
            const bool locked = std::any_of(tracks[i].locks().begin(), tracks[i].locks().end(),
                                            [&](const plock::Lane& l) { return l.step[static_cast<std::size_t>(step)].on; });
            if ((!tracks[i].step(step) && !locked) || tracks[i].isMuted() || !sequencer.isActive(static_cast<int>(i)))
                continue;
            if (held) {   // a clip of the TON4BLE page says when its kit is heard
                const int tab = drumTabs.tabOf(static_cast<int>(i));
                if (!ton4ble.passes("drums:" + (tab < 0 ? std::string("MAIN") : drumTabs.tabs[static_cast<std::size_t>(tab)].name), static_cast<double>(boundary))) continue;
            }

            const int track = static_cast<int>(i);
            const Track::Step data = tracks[i].playing(step, boundary);   // with its GROOVE
            // where a step sounds: its nudge, and SWING on every second step
            const auto placeOf = [&](const Track::Step& s, int which, std::int64_t tickOfIt) {
                float offset = s.nudge;
                if (which % 2 == 1) offset += static_cast<float>(tracks[i].swing() - 50) / 50.0f;
                const float limit = static_cast<float>(half) / static_cast<float>(std::max(1, ticksPerStep));
                offset = std::clamp(offset, -limit, 0.5f);
                return line.frameAt(static_cast<double>(tickOfIt) + static_cast<double>(offset) * ticksPerStep);
            };
            const auto whole = [](double f) { return f <= 0.0 ? std::uint64_t{0} : static_cast<std::uint64_t>(std::llround(f)); };
            const double at = placeOf(data, step, boundary);
            const std::uint64_t frame = whole(at);
            // through an effect on the desk it comes back late: played as much ahead, it is heard in time
            const bool ofMachine = Sequencer::kindOf(track) == Sequencer::Kind::machine;
            if (ofMachine && !machineTrackHeard(track)) continue;
            const std::uint64_t ahead = externals.earlyFrames(ofMachine ? machineStrip(track) : track);
            const std::uint64_t played = frame > ahead ? frame - ahead : 0;
            if (locked) {   // the parameter locks, before the hit: until the next step's place
                const std::int64_t after = boundary + ticksPerStep;
                const int next = static_cast<int>((after / ticksPerStep) % std::max(1, tracks[i].length()));
                const std::uint64_t end = whole(placeOf(tracks[i].playing(next, after), next, after));
                paramLocks.play(tracks[i], track, step, played, end > ahead ? end - ahead : 0);
            }
            if (!tracks[i].step(step)) continue;
            // a ratcheted step splits its length into equal sub-hits, each on its own sample
            const double stepSeconds = static_cast<double>(ticksPerStep) / Clock::ppqn * 60.0 / std::max(1.0, line.bpm);
            const double stepFrames = static_cast<double>(ticksPerStep) / ticksPerFrame;
            const int hits = std::clamp(data.ratchet, 1, Track::maxRatchet);

            float level = data.level;
            triggerMidi(track, data, stepSeconds, hits, secondsUntilHeard(at));   // its MIDI OUT, when it has one
            if (ofMachine) {
                pendingHits.push_back({frame, track, triggerMachine(track, data, stepFrames, hits, played, step)});
                continue;
            }
            if (Sequencer::kindOf(track) == Sequencer::Kind::midi) {
                pendingHits.push_back({frame, track, level});
                continue;
            }
            if (data.inputMod != 0)
                engine.inputMod(track, data.inputMod, data.inputModDepth, stepSeconds, played);
            if (Sequencer::kindOf(track) == Sequencer::Kind::sampler) {
                level = triggerSample(track, data, stepFrames, hits, played, step);
                if (level < 0.0f)
                    continue;
            } else {
                triggerDrum(track, data, stepSeconds, stepFrames, hits, played);
            }
            pendingHits.push_back({frame, track, level});
            }
        }
        if (tick % (Clock::ppqn / 4) == 0)   // a 16th: the 303s' MIDI OUT, from their patterns
            schedule303Midi(tick / (Clock::ppqn / 4), line);
    }
}

void App::playSources()
{
    // the 1601s, the Schaltwerks, the HIVEs and the Dark Times: their cells play the same stretch
    // of the transport the steps above were queued for, and say what sounds on which frame
    SeqWindow w;
    w.line = transport.snapshot();
    w.atOnce = !engine.isRunning();
    w.now = w.atOnce ? transport.now() : static_cast<std::int64_t>(engine.framesRendered());
    w.horizon = w.atOnce ? w.now : w.now + static_cast<std::int64_t>(lookaheadSeconds * w.line.rate);
    noteSources.play(w);
}

void App::schedule303Midi(std::int64_t n, const TransportLine::Snapshot& line)
{
    // What the voice's own sequencer plays on 16th n, worked out from the same pattern the same
    // way (step n % LENGTH, SHUFFLE on the odd ones), so its MIDI leaves with its sound instead
    // of a UI frame after it.
    for (int v = 0; v < Engine::tb303Count; ++v) {
        const std::string p = "tb303." + std::to_string(v + 1);
        const Parameter* dest = params.find(p + ".midi.dest");
        const Parameter* power = params.find(p + ".power");
        if (!dest || dest->intValue() == MidiHub::off || (power && !power->boolValue()))
            continue;
        const Parameter* channel = params.find(p + ".midi.channel");
        const auto knob = [&](int which) {
            const Parameter* q = params.find(p + "." + Tb303::key(which));
            return q ? Tb303::toUnits(which, q->value()) : Tb303::toUnits(which, Tb303::defaultPosition(which));
        };
        const int length = std::clamp(static_cast<int>(knob(Tb303::length)), 1, Tb303::steps);
        const double swing = knob(Tb303::shuffle);
        const int transpose = static_cast<int>(knob(Tb303::transpose));
        const int s = static_cast<int>(n % length), after = (s + 1) % length;
        const auto field = [&](int stepIndex, const char* name) {
            const Parameter* q = params.find(p + ".step." + std::to_string(stepIndex + 1) + "." + name);
            return q ? q->intValue() : 0;
        };
        if (!field(s, "gate") || field(s, "tie"))
            continue;   // a rest, or the note before held on through it
        const bool slides = field(s, "slide") && field(after, "gate");
        const double stepSeconds = 60.0 / std::max(20.0, line.bpm) / 4.0 * (n % 2 == 0 ? 1.0 + swing : 1.0 - swing);
        const double at = line.frameAt(6.0 * (static_cast<double>(n) + (n % 2 != 0 ? swing : 0.0)));
        const int note = std::clamp(48 + field(s, "key") + 12 * field(s, "oct") + transpose, 0, 127);
        midiHub.note(dest->intValue(), channel ? channel->intValue() : 1, note, field(s, "accent") ? 127 : 96, secondsUntilHeard(at),
                     stepSeconds * (slides ? 1.05 : 0.5));
    }
}

int App::machineStrip(int track) const
{
    const int slot = Sequencer::slotOf(track);
    const drm::Sound* sound = drm::soundOf(slot);
    return sound ? ChannelMixer::machineTrack(drm::machineOfTrack(slot), sound->out) : 0;
}

bool App::machineTrackHeard(int track)
{
    // its sounds share strips, so a solo among them is one of steps
    if (params.at(trackParamIndex(track, pSolo)).boolValue()) return true;
    const int machine = drm::machineOfTrack(Sequencer::slotOf(track));
    for (int t : sequencer.lane(Sequencer::Kind::machine))
        if (drm::machineOfTrack(Sequencer::slotOf(t)) == machine && params.at(trackParamIndex(t, pSolo)).boolValue()) return false;
    return true;
}

float App::triggerMachine(int track, const Track::Step& data, double stepFrames, int hits, std::uint64_t frame, int step)
{
    const int slot = Sequencer::slotOf(track);
    const drm::Sound* sound = drm::soundOf(slot);
    if (!sound) return 0.0f;
    const Parameter& hard = params.at(trackParamIndex(track, pMachineVelocity));
    const Track& steps = sequencer.tracks()[static_cast<std::size_t>(track)];
    float level = 0.0f;
    for (int h = 0; h < hits; ++h) {
        const float hit = ParamLocks::at(steps, step, hard, static_cast<double>(h) / hits).value_or(hard.value()) / 127.0f * data.level;
        level = std::max(level, hit);
        cellRack.machineNote(drm::machineOfTrack(slot), sound->note, std::clamp(static_cast<int>(std::lround(hit * 127.0f)), 1, 127),
                             frame + static_cast<std::uint64_t>(std::llround(stepFrames * h / hits)),
                             {static_cast<float>(data.pitch), data.decay, data.cutoff, data.reso});
    }
    return level;
}

float App::triggerSample(int track, const Track::Step& data, double stepFrames, int hits, std::uint64_t frame, int step)
{
    auto offset = [&](float base, float delta) { return std::clamp(base + delta, 0.0f, 1.0f); };

    // The track's sound; the track velocity picks the variation (via the SFZ velocity layers),
    // default 127 = the top variation.
    const int machine = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
    const int soundIdx = machine < 0
        ? -1 : packs.clampSound(machine, params.at(trackParamIndex(track, pSound)).intValue());
    if (soundIdx < 0)
        return -1.0f;
    const Track& steps = sequencer.tracks()[static_cast<std::size_t>(track)];
    const Parameter& hard = params.at(trackParamIndex(track, pVelocity));
    const Parameter& which = params.at(trackParamIndex(track, pSound));
    const int slot = Sequencer::slotOf(track);
    // The step's tone goes out as the track's controllers before the hit (they are per track in
    // the SFZ synth, so every hit restates them and an untouched step plays the plain track
    // sound): level, cutoff, resonance, decay and pitch bend.
    // all on the step's own frame, so a step queued ahead does not retune the one still ringing
    engine.sampleCc(slot, kCcLevel, toCc(data.level), frame);
    engine.sampleCc(slot, kCcCutoff, toCc(offset(params.at(trackParamIndex(track, pCutoff)).normalized(), data.cutoff)), frame);
    engine.sampleCc(slot, kCcReso, toCc(offset(params.at(trackParamIndex(track, pReso)).normalized(), data.reso)), frame);
    engine.sampleCc(slot, kCcDecay, toCc(offset(params.at(trackParamIndex(track, pEnvD)).normalized(), data.decay)), frame);
    engine.samplePitchBend(slot, 8192 + static_cast<int>(std::lround(data.pitch / 12.0f * 8191.0f)), frame);
    int loudest = 0;
    for (int h = 0; h < hits; ++h) {   // the locks of what a hit takes with it: looked up for each
        const double phase = static_cast<double>(h) / hits;
        const auto sound = ParamLocks::at(steps, step, which, phase);
        const int note = packs.machines()[static_cast<std::size_t>(machine)]
                             .sounds[static_cast<std::size_t>(sound ? packs.clampSound(machine, static_cast<int>(*sound)) : soundIdx)].note;
        const int velocity = static_cast<int>(ParamLocks::at(steps, step, hard, phase).value_or(hard.value()));
        loudest = std::max(loudest, velocity);
        engine.sampleNoteOnAt(slot, note, velocity, frame + static_cast<std::uint64_t>(std::llround(stepFrames * h / hits)));
    }
    return static_cast<float>(loudest) / 127.0f * data.level;
}

void App::triggerMidi(int track, const Track::Step& data, double stepSeconds, int hits, double delay)
{
    auto P = [&](int which) -> const Parameter& { return params.at(trackParamIndex(track, which)); };
    const int destination = P(pMidiDest).intValue();
    if (destination == MidiHub::off)
        return;
    const int channel = P(pMidiChannel).intValue();
    const bool midiTrack = Sequencer::kindOf(track) == Sequencer::Kind::midi;
    const std::size_t t = static_cast<std::size_t>(track);
    if (midiCutoff.size() != sequencer.tracks().size()) {
        midiCutoff.assign(sequencer.tracks().size(), -1);
        midiReso.assign(sequencer.tracks().size(), -1);
    }
    // A MIDI track's CUT and RESO offsets go out as the usual brightness and resonance
    // controllers, around their middle; a step without them puts back the middle, but only if
    // an earlier step moved it, so a synth's own knob is left alone otherwise.
    if (midiTrack) {
        auto tone = [&](int number, float offset, std::vector<int>& last) {
            const int value = std::clamp(64 + static_cast<int>(std::lround(offset * 63.0f)), 0, 127);
            if (offset != 0.0f || (last[t] >= 0 && last[t] != value)) {
                if (value != last[t])
                    midiHub.controller(destination, channel, number, value, delay);
                last[t] = value;
            }
        };
        tone(74, data.cutoff, midiCutoff);
        tone(71, data.reso, midiReso);
    }
    // the step's level scales the velocity: a MIDI track's own, a sampler track's, else 100
    const int base = midiTrack ? P(pMidiVelocity).intValue()
                     : Sequencer::kindOf(track) == Sequencer::Kind::sampler ? params.at(trackParamIndex(track, pVelocity)).intValue()
                     : Sequencer::kindOf(track) == Sequencer::Kind::machine ? params.at(trackParamIndex(track, pMachineVelocity)).intValue() : 100;
    const int velocity = std::clamp(static_cast<int>(std::lround(static_cast<float>(base) * data.level)), 1, 127);
    const int key = P(pMidiNote).intValue() + data.pitch;
    // the gate is a share of the (sub-)step; the step's DECAY lengthens or shortens it
    const float gate = std::clamp((midiTrack ? P(pMidiGate).value() : 0.5f) * (1.0f + data.decay), 0.05f, 1.0f);
    const double sub = stepSeconds / hits;
    for (int h = 0; h < hits; ++h)
        midiHub.note(destination, channel, key, velocity, delay + sub * h, sub * gate);
}

void App::playHit(const Seq1601::NoteSink::Hit& h)
{
    int index = 0;
    const std::uint64_t frame = std::max<std::uint64_t>(1, h.frame);
    Track::Step data;
    data.on = true;
    data.level = static_cast<float>(h.velocity) / 127.0f;
    switch (HiveView::targetKind(h.target, index)) {
    case HiveView::sampler: {   // the sampler track's sound, the velocity as the hit's level
        const int track = Sequencer::trackOf(Sequencer::Kind::sampler, index);
        const float level = triggerSample(track, data, h.stepFrames, 1, frame);
        if (level >= 0.0f) pendingHits.push_back({frame, track, level});
        break;
    }
    case HiveView::drum: {
        const int track = Sequencer::trackOf(Sequencer::Kind::drumSynth, index);
        triggerDrum(track, data, h.stepSeconds, h.stepFrames, 1, frame);
        pendingHits.push_back({frame, track, data.level});
        break;
    }
    case HiveView::synth:   // a note on that engine, GATE of the step long
        seqNotes.noteOnAt(index, h.note, h.velocity, frame);
        seqNotes.noteOffAt(index, h.note, frame + static_cast<std::uint64_t>(std::llround(std::max(1.0, h.stepFrames * static_cast<double>(h.gate)))));
        break;
    default: break;
    }
}

void App::tb303Outputs()
{
    for (int v = 0; v < Engine::tb303Count && v < ModSources::tb303Voices; ++v) {
        const Tb303::Status st = engine.tb303Status(v);
        modSources.setTb303(v, st.note, st.gate, st.accent, st.slide);
        // a new step: out to the voice's MIDI OUT, if it has one; a tie or a slide holds on into
        // the next step, as the voice itself plays it
        // (its MIDI OUT goes from schedule303Midi, ahead, with the sound)
    }
}

void App::triggerDrum(int track, const Track::Step& data, double stepSeconds, double stepFrames, int hits, std::uint64_t frame)
{
    DrumSynth::Hit hit;
    hit.level = data.level;
    hit.pitch = static_cast<float>(data.pitch);
    hit.cutoff = data.cutoff;
    hit.reso = data.reso;
    hit.decay = data.decay;
    for (int h = 0; h < hits; ++h)
        engine.drumHitAt(Sequencer::slotOf(track), hit, stepSeconds / hits, frame + static_cast<std::uint64_t>(std::llround(stepFrames * h / hits)));
}

void App::decayEnvelopes()
{
    // Decay the trigger envelopes once per frame so the stateless shader gets a smooth,
    // self-resetting value without needing feedback buffers of its own. ~0.90/frame at the
    // UI frame rate falls to a few percent in ~0.3 s - a snappy, musical attack-release.
    constexpr float decay = 0.90f;
    hitEnv *= decay;
    for (float& e : trackEnv)
        e *= decay;
}

void App::loadTrackMachine(int track)
{
    const int m = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
    if (m < 0)
        return;
    // bound the sound selector to this machine's sounds
    params.at(trackParamIndex(track, pSound)).setRange(0.0f, static_cast<float>(std::max(0, packs.soundCount(m) - 1)));
    if (!engine.isRunning() || !sequencer.isActive(track))  // a track out of use holds no instrument
        return;
    // Load the machine wrapped with the track's current filter type, then push the filter/
    // envelope CCs so the freshly loaded synth matches the sliders.
    const int filterType = params.at(trackParamIndex(track, pFilter)).intValue();
    const int slot = Sequencer::slotOf(track);
    if (loadedSfz.size() != static_cast<std::size_t>(Sequencer::samplerCapacity))
        loadedSfz.assign(Sequencer::samplerCapacity, {-1, -1});
    std::pair<int, int>& loaded = loadedSfz[static_cast<std::size_t>(slot)];
    if (loaded != std::make_pair(m, filterType)) {   // not when the slot holds it already
        const std::string path = writeTrackSfz(slot, m, filterType);
        if (!path.empty()) {
            engine.loadSfz(slot, path);
            loaded = {m, filterType};
        }
    }
    sendTrackSampleCc(track);
}

void App::followMachines()
{
    // a drum machine is there while one of its tracks is; gone, all of it is as new
    std::array<bool, drm::machines> now{};
    for (int t : sequencer.lane(Sequencer::Kind::machine))
        if (const int m = drm::machineOfTrack(Sequencer::slotOf(t)); m < drm::machines) now[static_cast<std::size_t>(m)] = true;
    for (int m = 0; m < drm::machines; ++m) {
        const bool here = now[static_cast<std::size_t>(m)];
        const std::string prefix = std::string(drm::list[m].id) + ".";
        if (!here && drm::here(m))
            for (int i = 0; i < params.count(); ++i)
                if (Parameter& q = params.at(i); q.id().rfind(prefix, 0) == 0 && !q.retired() && q.value() != q.defaultValue()) q.set(q.defaultValue());
        if (Parameter* q = params.find(prefix + "here"); q && q->boolValue() != here) q->set(here ? 1.0f : 0.0f);
    }
    drm::now() = now;
}

void App::followRack()
{
    const std::string p = std::string(e99::prefix) + ".", cell = p + e99::key + ".";
    const auto on = [this](const std::string& id) {
        const Parameter* q = params.find(id);
        return q && !q->retired() && q->value() > 0.5f;
    };
    e99::Now next;
    next.here = on(p + "here");
    if (e99::now().here && !next.here)   // switched off: its values, its strips' and their effects back to where they started
        for (int i = 0; i < params.count(); ++i)
            if (Parameter& q = params.at(i); q.id().rfind(p, 0) == 0 && !q.retired() && q.value() != q.defaultValue()) q.set(q.defaultValue());
    if (next.here) {
        next.in = on(cell + "io1.at");
        next.midiOut = on(cell + "cm1.at");
        for (int o = 0; o < e99::outs; ++o) {
            const std::string jack = cell + "io1.o" + std::to_string(o + 1);
            next.out[static_cast<std::size_t>(o)] = next.in && (on(jack + "l.from") || on(jack + "r.from"));
        }
    }
    if (next == e99::now()) return;
    e99::now() = next;
    for (int o = 0; o < e99::outs; ++o) engine.setRackOut(o, next.out[static_cast<std::size_t>(o)]);
    updateTrackMix();
    nameMidiDestinations();
}

void App::rackMidiOut()
{
    // each message at the moment its frame is heard, on the MIDI OUT its panel picks, from its channel on
    const Parameter* dest = params.find("e99.midi.dest");
    const Parameter* channel = params.find("e99.midi.channel");
    const int to = dest && e99::now().here ? dest->intValue() : 0, first = channel ? std::clamp(channel->intValue(), 1, 16) - 1 : 0;
    const auto letGo = [this] {   // what is held ends where it began
        for (std::size_t k = 0; k < rackHeld.size(); ++k)
            for (; rackHeld[k] > 0; --rackHeld[k])
                if (rackDest > 0) midiHub.send(rackDest, {static_cast<unsigned char>(0x80 | (k / 128)), static_cast<unsigned char>(k % 128), 64});
    };
    if (to != rackDest) letGo(), rackDest = to;
    cell::MidiEvent e{};
    while (cellRack.rackMidi(e)) {
        if (to <= 0) continue;
        const std::uint64_t now = engine.framesRendered();   // the event has the frame's low half
        const double frame = static_cast<double>(static_cast<std::int64_t>(now) + static_cast<std::int32_t>(e.frame - static_cast<std::uint32_t>(now)));
        const unsigned status = e.bytes[0] & 0xF0u, ch = (static_cast<unsigned>(first) + (e.bytes[0] & 0x0Fu)) % 16u;
        const std::size_t k = ch * 128u + (e.bytes[1] & 127u);
        if (status == 0x90 && e.bytes[2] > 0) ++rackHeld[k];
        else if (status == 0x80 || status == 0x90) rackHeld[k] = std::max(0, rackHeld[k] - 1);
        midiHub.send(to, {static_cast<unsigned char>(status | ch), e.bytes[1], e.bytes[2]}, secondsUntilHeard(frame));
    }
}

void App::resetTrack(int track)
{
    const std::string prefix = "track." + std::to_string(track) + ".";
    for (int i = 0; i < params.count(); ++i) {
        Parameter& param = params.at(i);
        if (param.id().compare(0, prefix.size(), prefix) == 0 && param.value() != param.defaultValue())
            param.set(param.defaultValue());
    }
}

void App::loadAllTracks()
{
    loadedSfz.assign(Sequencer::samplerCapacity, {-1, -1});   // the engine may have been restarted: load all
    for (int t : sequencer.lane(Sequencer::Kind::sampler))
        loadTrackMachine(t);
}

SequencerView& App::viewOfTrack(int /*track*/)
{
    return x0xView;   // every kind of track is on the x0x screen
}

std::string App::writeTrackSfz(int slot, int machine, int filterType)
{
    if (machine < 0 || machine >= static_cast<int>(packs.machines().size()))
        return {};
    const std::string& source = packs.machines()[static_cast<std::size_t>(machine)].sfzPath;
    std::ifstream in(source);
    if (!in)
        return {};

    // Copy the machine SFZ verbatim and, unless the filter is OFF, inject the chosen filter right
    // after <global> (its cutoff/resonance then follow CC 74/71). The per-track file is written into
    // the machine's own directory so the relative default_path (wav/) still resolves - liquidsfz
    // joins default_path onto the SFZ file's directory, so an absolute path there does not work.
    std::ostringstream out;
    std::string line;
    while (std::getline(in, line)) {
        out << line << '\n';
        // step level (CC 76, full by default) and a +-12 semitone pitch bend for the step pitch
        if (line == "<control>")
            out << "set_cc" << kCcLevel << "=127\n";
        if (line == "<global>")
            out << "amplitude_oncc" << kCcLevel << "=100 bend_up=1200 bend_down=-1200\n";
        if (line == "<global>" && filterType > 0) {
            const char* type = filterType == 1 ? "lpf_2p" : filterType == 2 ? "hpf_2p" : "bpf_2p";
            out << "fil_type=" << type << " cutoff=50 cutoff_oncc74=9600 resonance=0 resonance_oncc71=18\n";
        }
    }

    const std::string path =
        (std::filesystem::path(source).parent_path() / ("track" + std::to_string(slot) + ".sfz")).string();
    std::ofstream file(path);
    if (!file)
        return {};
    file << out.str();
    return file.good() ? path : std::string{};
}

void App::sendTrackSampleCc(int track)
{
    if (!engine.isRunning())
        return;
    const int slot = Sequencer::slotOf(track);
    engine.sampleCc(slot, kCcCutoff, toCc(params.at(trackParamIndex(track, pCutoff))));
    engine.sampleCc(slot, kCcReso, toCc(params.at(trackParamIndex(track, pReso))));
    engine.sampleCc(slot, kCcAttack, toCc(params.at(trackParamIndex(track, pEnvA))));
    engine.sampleCc(slot, kCcDecay, toCc(params.at(trackParamIndex(track, pEnvD))));
    engine.sampleCc(slot, kCcSustain, toCc(params.at(trackParamIndex(track, pEnvS))));
    engine.sampleCc(slot, kCcRelease, toCc(params.at(trackParamIndex(track, pEnvR))));
}

void App::liveDrums(int note, int velocity) { playTracks(x0xView.liveTracks(), note, velocity, 0); }

void App::playTracks(const std::vector<int>& tracks, int note, int velocity, std::uint64_t at)
{
    const auto noteOf = [&](int track) {
        switch (Sequencer::kindOf(track)) {
        case Sequencer::Kind::sampler: {
            const int machine = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
            const int sound = machine < 0 ? -1 : packs.clampSound(machine, params.at(trackParamIndex(track, pSound)).intValue());
            return sound < 0 ? -1 : packs.machines()[static_cast<std::size_t>(machine)].sounds[static_cast<std::size_t>(sound)].note;
        }
        case Sequencer::Kind::midi: return params.at(trackParamIndex(track, pMidiNote)).intValue();
        case Sequencer::Kind::machine: {
            const drm::Sound* sound = drm::soundOf(Sequencer::slotOf(track));
            return sound ? sound->note : -1;
        }
        default: return -1;
        }
    };
    std::vector<int> hit;
    for (int t : tracks)
        if (noteOf(t) == note) hit.push_back(t);
    if (hit.empty() && note >= 36 && note - 36 < static_cast<int>(tracks.size())) hit.push_back(tracks[static_cast<std::size_t>(note - 36)]);
    const std::uint64_t frame = at ? at : engine.framesRendered();
    for (int t : hit) {
        Track::Step data;
        data.on = true;
        data.level = static_cast<float>(std::clamp(velocity, 1, 127)) / 127.0f;
        switch (Sequencer::kindOf(t)) {
        case Sequencer::Kind::sampler:
            if (const float level = triggerSample(t, data, 0.0, 1, at); level >= 0.0f) pendingHits.push_back({frame, t, level});
            break;
        case Sequencer::Kind::drumSynth:
            triggerDrum(t, data, 0.25, 0.0, 1, at);
            pendingHits.push_back({frame, t, data.level});
            break;
        case Sequencer::Kind::midi:
            triggerMidi(t, data, 0.25, 1, at ? secondsUntilHeard(static_cast<double>(at)) : 0.0);
            break;
        case Sequencer::Kind::machine:
            pendingHits.push_back({frame, t, triggerMachine(t, data, 0.0, 1, at)});
            break;
        default: break;
        }
    }
}
