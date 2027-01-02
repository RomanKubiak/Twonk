#include "AppParts.hpp"

/// @file AppParameters.cpp
/// @brief The parameters: registered, and handed to what they set.

void App::registerParameters()
{
    params.add("transport.tempo", "Tempo", ParamKind::integer, 40, 300, 1, transport.tempo(),
               ParamRole::tempo, -1);
    const int tracks = static_cast<int>(sequencer.tracks().size());
    const float maxMachine = packs.empty() ? 0.0f : static_cast<float>(packs.machines().size() - 1);
    const int startMachine = std::max(0, packs.findMachine(defaultMachine));
    constexpr int defaultSoundCount = static_cast<int>(sizeof defaultSounds / sizeof defaultSounds[0]);
    for (int i = 0; i < tracks; ++i) {
        const std::string p = "track." + std::to_string(i);
        // Order must match the layout in TrackParams.hpp.
        const Track& track = sequencer.tracks()[static_cast<std::size_t>(i)];
        params.add(p + ".length", "Length", ParamKind::integer, 1, Track::maxSteps, 1,
                   static_cast<float>(track.length()), ParamRole::trackLength, i);
        params.add(p + ".division", "Division", ParamKind::integer, 0,
                   static_cast<float>(Track::divisions.size() - 1), 1, static_cast<float>(track.division()),
                   ParamRole::trackDivision, i);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, track.isMuted() ? 1.0f : 0.0f,
                   ParamRole::trackMute, i);
        params.add(p + ".output", "Out", ParamKind::integer, 1, 8, 1, static_cast<float>(track.output()),
                   ParamRole::trackOutput, i);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::trackLevel, i);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::trackPan, i);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::trackSolo, i);
        // MIDI OUT: where the steps also go as notes. Off on the audio tracks until chosen; a
        // MIDI track starts on EXT A. A drum synth track's note starts on its voice's GM-ish key.
        {
            const Sequencer::Kind kind = Sequencer::kindOf(i);
            std::vector<std::string> destinations;
            for (int d = 0; d < MidiHub::allDestinations; ++d)
                destinations.emplace_back(MidiHub::destinationName(d));
            params.add(p + ".midi.dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::allDestinations - 1), 1,
                       kind == Sequencer::Kind::midi ? static_cast<float>(MidiHub::extA) : 0.0f, ParamRole::none, i, destinations);
            params.add(p + ".midi.channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, i);
            const drm::Sound* const ofMachine = kind == Sequencer::Kind::machine ? drm::soundOf(Sequencer::slotOf(i)) : nullptr;
            const float key = ofMachine ? static_cast<float>(ofMachine->note) : kind == Sequencer::Kind::midi ? 60.0f : static_cast<float>(36 + Sequencer::slotOf(i) % 16);
            params.add(p + ".midi.note", "MIDI Note", ParamKind::integer, 0, 127, 1, key, ParamRole::none, i);
            if (kind == Sequencer::Kind::machine) {
                params.add(p + ".velocity", "Velocity", ParamKind::integer, 1, 127, 1, 100, ParamRole::none, i);
                continue;
            }
            if (kind == Sequencer::Kind::midi) {
                params.add(p + ".midi.velocity", "Velocity", ParamKind::integer, 1, 127, 1, 100, ParamRole::none, i);
                params.add(p + ".midi.gate", "Gate", ParamKind::real, 0.05f, 1.0f, 0.05f, 0.5f, ParamRole::none, i);
                continue;
            }
        }

        if (Sequencer::kindOf(i) == Sequencer::Kind::drumSynth) {
            const int voice = Sequencer::slotOf(i);
            const int presetIndex = DrumPresets::defaultFor(voice);
            params.add(p + ".synth.preset", "Preset", ParamKind::integer, 0, static_cast<float>(DrumPresets::count() - 1), 1,
                       static_cast<float>(presetIndex), ParamRole::drumPreset, i);
            const DrumPreset& preset = DrumPresets::at(presetIndex);
            for (int s = 0; s < DrumSynth::paramCount; ++s) {
                const DrumSynth::ParamInfo& info = DrumSynth::info(s);
                params.add(p + ".synth." + info.id, info.label, info.kind, info.min, info.max,
                           info.kind == ParamKind::real ? 0.02f : 1.0f, preset.values[static_cast<std::size_t>(s)],
                           ParamRole::drumSound, voice * DrumSynth::paramCount + s, info.options);
            }
            continue;
        }

        // Machine + sound pick the note; velocity picks the variation.
        params.add(p + ".sample.machine", "Machine", ParamKind::integer, 0, maxMachine, 1,
                   static_cast<float>(startMachine), ParamRole::trackMachine, i);
        const int startSound = std::max(0, packs.findSound(startMachine, defaultSounds[Sequencer::slotOf(i) % defaultSoundCount]));
        params.add(p + ".sample.sound", "Sound", ParamKind::integer, 0,
                   static_cast<float>(std::max(0, packs.soundCount(startMachine) - 1)), 1,
                   static_cast<float>(startSound), ParamRole::trackSound, i);
        params.add(p + ".sample.velocity", "Velocity", ParamKind::integer, 0, 127, 1, 127, ParamRole::trackVelocity, i);
        params.add(p + ".sample.filter", "Filter", ParamKind::option, 0, 3, 1, 0, ParamRole::trackFilter, i,
                   {"OFF", "LP", "HP", "BP"});
        params.add(p + ".sample.cutoff", "Cutoff", ParamKind::real, 0, 1, 0.02f, 1.0f, ParamRole::trackCutoff, i);
        params.add(p + ".sample.reso", "Reso", ParamKind::real, 0, 1, 0.02f, 0.0f, ParamRole::trackReso, i);
        params.add(p + ".sample.attack", "Attack", ParamKind::real, 0, 1, 0.02f, 0.0f, ParamRole::trackEnvA, i);
        params.add(p + ".sample.decay", "Decay", ParamKind::real, 0, 1, 0.02f, 1.0f, ParamRole::trackEnvD, i);
        params.add(p + ".sample.sustain", "Sustain", ParamKind::real, 0, 1, 0.02f, 1.0f, ParamRole::trackEnvS, i);
        params.add(p + ".sample.release", "Release", ParamKind::real, 0, 1, 0.02f, 0.1f, ParamRole::trackEnvR, i);
    }
    // the views find a track's parameters by counting (TrackParams.hpp): anything registered before
    // these would have them read and write another track's
    for (int i = 0; i < tracks; ++i)
        if (params.at(trackParamIndex(i, pLength)).id() != "track." + std::to_string(i) + ".length") {
            std::fprintf(stderr, "twonk: the track parameters are not where TrackParams.hpp counts them (track %d: %s)\n", i,
                         std::string(params.at(trackParamIndex(i, pLength)).id()).c_str());
            std::abort();
        }
    registerMixerParameters(tracks);
    // the visualizer's own parameters (shader, slot bases, route amounts) go last, so the track
    // layout above stays index-stable; the mod sources then list every non-video parameter
    video.registerParameters();
    modSources.build(params, tracks);
    registerModSignals();
    registerEvolverParameters();   // after the mod sources: a SysEx stream per frame is no modulation target
    params.add("transport.song", "Song Mode", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, -1);   // the ARRANGE page's song, or round and round
    appliedGen.assign(static_cast<std::size_t>(params.count()), 0);
    modSourcesFrom = params.count();   // what is added from here on (the CTRLR instances) is a mod source again
}

void App::applyParameter(const Parameter& param)
{
    const int track = param.index();
    std::vector<Track>& tracks = sequencer.tracks();
    const bool validTrack = track >= 0 && track < static_cast<int>(tracks.size());

    switch (param.role()) {
    case ParamRole::tempo:
        if (!transport.tempoFollows()) transport.setTempo(param.value());   // else the clock coming in has it
        break;
    case ParamRole::ctrlrParam:
    case ParamRole::ctrlrProgram:   // a CTRLR instance's control: sent to where that instance sends
        ctrlrView.apply(param);
        break;
    case ParamRole::trackMachine:
        if (validTrack)
            loadTrackMachine(track);
        break;
    case ParamRole::trackFilter:
        // The filter type (OFF/LP/HP/BP) is baked into the SFZ, so switching it reloads the track.
        if (validTrack)
            loadTrackMachine(track);
        break;
    case ParamRole::trackCutoff:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcCutoff, toCc(param));
        break;
    case ParamRole::trackReso:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcReso, toCc(param));
        break;
    case ParamRole::trackEnvA:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcAttack, toCc(param));
        break;
    case ParamRole::trackEnvD:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcDecay, toCc(param));
        break;
    case ParamRole::trackEnvS:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcSustain, toCc(param));
        break;
    case ParamRole::trackEnvR:
        if (validTrack) engine.sampleCc(Sequencer::slotOf(track), kCcRelease, toCc(param));
        break;
    case ParamRole::trackLength:
        if (validTrack)
            tracks[track].setLength(param.intValue());
        break;
    case ParamRole::trackSwing:
        if (validTrack)
            tracks[track].setSwing(param.intValue());
        break;
    case ParamRole::trackGroove: {
        const int owner = param.index() / groove::fieldCount;
        if (owner >= 0 && owner < static_cast<int>(tracks.size()))
            tracks[static_cast<std::size_t>(owner)].groove().v[static_cast<std::size_t>(param.index() % groove::fieldCount)] = param.value();
        break;
    }
    case ParamRole::trackDivision:
        if (validTrack)
            tracks[track].setDivision(param.intValue());
        break;
    case ParamRole::trackMute:
        if (validTrack)
            tracks[track].setMuted(param.boolValue());
        updateTrackMix();
        break;
    case ParamRole::trackLevel:
    case ParamRole::trackPan:
    case ParamRole::trackSolo:
        updateTrackMix();
        break;
    case ParamRole::trackOutput:
        if (validTrack)
            tracks[track].setOutput(param.intValue());
        break;
    case ParamRole::drumSound:
    case ParamRole::fxType:
    case ParamRole::fxParam:
    case ParamRole::fxEnable:
    case ParamRole::trackTrim:
    case ParamRole::trackSend:
    case ParamRole::busLevel:
    case ParamRole::inputMix:
    case ParamRole::inputSend:
    case ParamRole::masterLevel:
    case ParamRole::tb303Knob:
    case ParamRole::tb303Step:
    case ParamRole::tb303Mix:
    case ParamRole::externalParam:
    case ParamRole::cellParam:
    case ParamRole::evolverParam:
    case ParamRole::evolverStep:
    case ParamRole::loopMix:
    case ParamRole::chipType:
    case ParamRole::chipParam:
    case ParamRole::chipMix:
    case ParamRole::inputTrackMix:
    case ParamRole::coreMod:
    case ParamRole::droneParam:
    case ParamRole::droneMix:
    case ParamRole::synthParam:
    case ParamRole::synthMix:
    case ParamRole::mc202Param:
    case ParamRole::mc202Mix:
    case ParamRole::partialsParam:
    case ParamRole::partialsMix:
    case ParamRole::tascamParam:
    case ParamRole::outputRoute:
        sendToEngine(param);
        break;
    default:
        break;  // the sound and variation are read when a step triggers; nothing to apply here
    }

    // Sync the change out to the control surfaces (HUI displays, motor faders, LEDs).
    for (std::unique_ptr<ControlSource>& control : controls)
        control->sync(param);
}

bool App::destinationHere(int destination)
{
    const auto shown = [this](int track) { return mixerStripShown(track); };
    switch (destination) {
    case MidiHub::oddy: return odyssey.isOpen();
    case MidiHub::evo:
        for (int u = 0; u < EvolverLink::unitCount; ++u)
            if (evolverLink.isConnected(u)) return true;
        return false;
    case MidiHub::chip:
        for (int s = 0; s < ChannelMixer::chipTracks; ++s)
            if (shown(ChannelMixer::chipTrack(s))) return true;
        return false;
    case MidiHub::droneOut: return shown(ChannelMixer::droneTrack(0)) || shown(ChannelMixer::droneTrack(1)) || shown(ChannelMixer::partialsTrack());
    case MidiHub::schaltwerkIn:
        for (const auto& s : noteSources.all())
            if (s->kind == NoteSource::schaltwerk) return true;
        return false;
    case MidiHub::mc202Out: return shown(ChannelMixer::mc202Track());
    case MidiHub::rackOut: return e99::now().here;
    case MidiHub::slicerOut: return shown(ChannelMixer::slicerTrack());
    default: {
        const synths::Id synth = MidiHub::synthOf(destination);
        return synth.kind < 0 || synths::here(synth.kind, synth.index);
    }
    }
}

bool App::mixerStripShown(int track)
{
    if (ChannelMixer::isGroupTrack(track)) {   // a group while a track is in it
        const int g = track - ChannelMixer::groupTrack(0) + 1;
        for (int t = 0; t < ChannelMixer::trackCount; ++t)
            if (const Parameter* q = params.find(mixerTrackOwner(t) + ".group"); q && q->intValue() == g) return true;
        return false;
    }
    // as MixerView lists them: the 303s always, a rack while it is there, a CHIP slot with a chip in it
    if (ChannelMixer::isLoopTrack(track)) {
        const int r = track - ChannelMixer::loopTrack(0);
        return engine.looper().rackActive(r) || (engine.stripsInUse() >> r & 1u) != 0;   // or used by the roll's notes, or the song's files
    }
    if (ChannelMixer::isChipTrack(track)) return engine.chips().type(track - ChannelMixer::chipTrack(0)) != chip::Type::none;
    if (const synths::Id synth = ChannelMixer::synthOf(track); synth.kind >= 0) return synths::here(synth.kind, synth.index);
    if (const int o = ChannelMixer::rackOutOf(track); o >= 0) return e99::now().here && e99::now().out[static_cast<std::size_t>(o)];   // the 99€ rack's outputs with a cable in
    if (const int out = track - ChannelMixer::machineTrack(0, 0); out >= 0) return drm::here(ChannelMixer::machineOf(track));   // a drum machine's outputs while it is there
    if (ChannelMixer::isSlicerTrack(track)) return !engine.slicer().empty();   // the SLICER while it has a sample
    if (ChannelMixer::isGameTrack(track)) {   // the strip's GAME once it is played
        const Parameter* on = params.find(mixerTrackOwner(track) + ".on");
        return on && on->boolValue();
    }
    if (ChannelMixer::isPartialsTrack(track)) {   // PARTIALS while it is on
        const Parameter* on = params.find("partials.1.on");
        return on && on->boolValue();
    }
    if (ChannelMixer::isMc202Track(track)) return synths::now().mc202;   // the MC-202 while it is there
    if (ChannelMixer::isDroneTrack(track)) {   // a drone while it is on
        const Parameter* on = params.find("drone." + std::to_string(track - ChannelMixer::droneTrack(0) + 1) + ".on");
        return on && on->boolValue();
    }
    if (ChannelMixer::isInputTrack(track)) {   // an input channel starting a strip, as the links have it
        bool stereo = false;
        return engine.inputStrip(ChannelMixer::inputOf(track), stereo);
    }
    return true;
}

std::uint64_t App::mixerStripsShown()
{
    std::uint64_t mask = 0;
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t)   // more of them than a word has bits: hashed
        if (mixerStripShown(t)) mask ^= 0xD6E8FEB86659FD93ull * static_cast<std::uint64_t>(t + 977);
    for (int t = 0; t < static_cast<int>(sequencer.tracks().size()); ++t)   // and the tracks in use
        if (sequencer.isActive(t)) mask ^= (0x9E3779B97F4A7C15ull * static_cast<std::uint64_t>(t + 1));
    return mask;
}

void App::updateTrackMix()
{
    const int count = static_cast<int>(sequencer.tracks().size());
    // a solo counts only while its strip is on the mixer; one whose source has gone (a track or
    // a rack removed, a CHIP slot emptied) is let go - else nothing else would sound, with no
    // strip left to take the solo off, and the source would come back soloed
    bool anySolo = false;
    for (int t = 0; t < count; ++t) {
        Parameter& solo = params.at(trackParamIndex(t, pSolo));
        if (sequencer.isActive(t)) anySolo = anySolo || solo.boolValue();
        else if (solo.boolValue()) solo.set(0.0f);
    }
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t)
        if (Parameter* solo = params.find(mixerTrackOwner(t) + ".solo")) {
            if (mixerStripShown(t)) anySolo = anySolo || solo->boolValue();
            else if (solo->boolValue()) solo->set(0.0f);
        }
    // a group soloed lets its tracks through, and a track soloed in a group its group
    std::vector<char> soloed(static_cast<std::size_t>(ChannelMixer::trackCount), 0);
    for (int t = 0; t < count && t < Sequencer::poolSize; ++t) soloed[static_cast<std::size_t>(t)] = params.at(trackParamIndex(t, pSolo)).boolValue();
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t)
        if (const Parameter* solo = params.find(mixerTrackOwner(t) + ".solo")) soloed[static_cast<std::size_t>(t)] = solo->boolValue();
    for (int t : sequencer.lane(Sequencer::Kind::machine))   // a drum machine's sound soloed: through the strip it comes out of
        if (params.at(trackParamIndex(t, pSolo)).boolValue()) soloed[static_cast<std::size_t>(machineStrip(t))] = 1;
    std::vector<char> heard = soloed;
    for (int t = 0; t < ChannelMixer::trackCount; ++t) {
        const Parameter* g = params.find(mixerTrackOwner(t) + ".group");
        if (!g || g->intValue() <= 0) continue;
        const std::size_t group = static_cast<std::size_t>(ChannelMixer::groupTrack(g->intValue() - 1));
        if (soloed[group]) heard[static_cast<std::size_t>(t)] = 1;
        if (soloed[static_cast<std::size_t>(t)]) heard[group] = 1;
    }
    for (int v = 0; v < Engine::tb303Count; ++v)   // a 303 switched off is not run at all
        if (const Parameter* power = params.find("tb303." + std::to_string(v + 1) + ".power"))
            engine.setTb303Enabled(v, power->boolValue());
    // the 303s and the racks: their level, pan and mute are their strips' fader, pan and cut
    for (int t = ChannelMixer::tb303Track(0); t < ChannelMixer::trackCount; ++t) {
        const std::string p = mixerTrackOwner(t);
        const Parameter* level = params.find(p + ".level");
        const Parameter* pan = params.find(p + ".pan");
        const Parameter* mute = params.find(p + ".mute");
        const Parameter* solo = params.find(p + ".solo");
        if (!level || !pan || !mute || !solo)
            continue;
        const bool audible = !mute->boolValue() && (!anySolo || heard[static_cast<std::size_t>(t)]);
        const float gain = audible && level->value() > level->min() + 0.05f ? std::pow(10.0f, level->value() / 20.0f) : 0.0f;
        engine.setTrackMix(t, gain * std::min(1.0f, 1.0f - pan->value()), gain * std::min(1.0f, 1.0f + pan->value()));
    }
    for (int t = 0; t < count && t < Sequencer::poolSize; ++t) {   // the drum machines' tracks have no strip of their own
        const Parameter& level = params.at(trackParamIndex(t, pLevel));
        const bool audible = sequencer.isActive(t) && !params.at(trackParamIndex(t, pMute)).boolValue() &&
                             (!anySolo || heard[static_cast<std::size_t>(t)]);
        // the bottom of the fader is off; the track keeps playing silently, so it is in time when raised
        const float makeup = static_cast<std::size_t>(t) < grooveGains.size() ? grooveGains[static_cast<std::size_t>(t)] : 1.0f;
        const float gain = audible && level.value() > level.min() + 0.05f ? makeup * std::pow(10.0f, level.value() / 20.0f) : 0.0f;
        const float pan = params.at(trackParamIndex(t, pPan)).value();
        const float left = gain * std::min(1.0f, 1.0f - pan);
        const float right = gain * std::min(1.0f, 1.0f + pan);
        engine.setTrackMix(t, left, right);
    }
}

void App::pushEngineState()
{
    for (int i = 0; i < params.count(); ++i)
        sendToEngine(params.at(i));
}

void App::sendToEngine(const Parameter& param)
{
    const int index = param.index();
    switch (param.role()) {
    case ParamRole::drumSound:
        engine.setDrumParam(index / DrumSynth::paramCount, index % DrumSynth::paramCount, param.value());
        break;
    case ParamRole::fxType:
        engine.setInsertType(index, param.intValue());
        break;
    case ParamRole::fxParam:
        engine.setInsertParam(index / fx::paramsPerSlot, index % fx::paramsPerSlot, param.value());
        break;
    case ParamRole::fxEnable:
        engine.setInsertType(index, param.boolValue() ? ChannelMixer::stripType(index) : fx::none);
        break;
    case ParamRole::trackTrim: {
        const Parameter* trim = params.find(mixerTrackOwner(index) + ".trim");
        const Parameter* phase = params.find(mixerTrackOwner(index) + ".phase");
        const float gain = trim ? std::pow(10.0f, trim->value() / 20.0f) : 1.0f;
        engine.setTrackTrim(index, phase && phase->boolValue() ? -gain : gain);
        break;
    }
    case ParamRole::trackSend:
        engine.setSend(index / ChannelMixer::busCount, index % ChannelMixer::busCount, param.value() * param.value());
        break;
    case ParamRole::busLevel:
        engine.setBusLevel(index, param.value() > param.min() + 0.05f ? std::pow(10.0f, param.value() / 20.0f) : 0.0f);
        break;
    case ParamRole::inputMix: {
        // the three are one stereo gain pair: whichever moved, work it out from all of them
        const Parameter* level = params.find("input.level");
        const Parameter* pan = params.find("input.pan");
        const Parameter* mute = params.find("input.mute");
        if (!level || !pan || !mute)
            break;
        const float gain = mute->boolValue() || level->value() <= level->min() + 0.05f
                               ? 0.0f : std::pow(10.0f, level->value() / 20.0f);
        engine.setInputMix(gain * std::min(1.0f, 1.0f - pan->value()), gain * std::min(1.0f, 1.0f + pan->value()));
        break;
    }
    case ParamRole::inputSend:
        engine.setInputSend(index, param.value() * param.value());   // the same curve as the tracks' sends
        break;
    case ParamRole::masterLevel:
        engine.setMasterLevel(param.value() > param.min() + 0.05f ? std::pow(10.0f, param.value() / 20.0f) : 0.0f);
        break;
    case ParamRole::tb303Knob:
        engine.setTb303Param(index / Tb303::paramCount, index % Tb303::paramCount,
                             Tb303::toUnits(index % Tb303::paramCount, param.value()));
        break;
    case ParamRole::tb303Step: {
        // a step is six parameters; whichever moved, send the step whole
        const int voice = index / (Tb303::steps * 6);
        const int step = (index / 6) % Tb303::steps;
        const std::string q = "tb303." + std::to_string(voice + 1) + ".step." + std::to_string(step + 1);
        const Parameter* key = params.find(q + ".key");
        const Parameter* oct = params.find(q + ".oct");
        const Parameter* accent = params.find(q + ".accent");
        const Parameter* slide = params.find(q + ".slide");
        const Parameter* gate = params.find(q + ".gate");
        const Parameter* tie = params.find(q + ".tie");
        if (key && oct && accent && slide && gate)
            engine.setTb303Step(voice, step, key->intValue(), oct->intValue(), accent->boolValue(), slide->boolValue(),
                                gate->boolValue(), tie && tie->boolValue());
        break;
    }
    case ParamRole::externalParam:
        externals.apply(index, param.value());
        break;
    case ParamRole::cellParam:   // index: slot * cell::maxParams + the slot's own
        cellRack.setParam(index / cell::maxParams, index % cell::maxParams, param.value());
        break;
    case ParamRole::evolverParam:
        evolverLink.sendParam(index / evolver::spec::paramCount, index % evolver::spec::paramCount, param.intValue());
        break;
    case ParamRole::evolverStep:
        evolverLink.sendStep(index / EvolverLink::steps, index % EvolverLink::steps, param.intValue());
        break;
    case ParamRole::tb303Mix:
    case ParamRole::loopMix:
    case ParamRole::chipMix:
    case ParamRole::inputTrackMix:
        updateTrackMix();
        break;
    case ParamRole::coreMod:
        pushCoreMods();   // the MOD page's LFOs, envelopes and routes, into the engine
        break;
    case ParamRole::droneParam:
        pushDrones();
        updateTrackMix();   // a drone switched on or off shows or hides its strip
        break;
    case ParamRole::synthParam:   // one of an ACID synth that comes and goes: the index says which
        pushSynth(param.index() / synths::each, param.index() % synths::each);
        break;
    case ParamRole::synthMix:
        updateTrackMix();
        break;
    case ParamRole::mc202Param:
        pushMc202();
        updateTrackMix();   // switched on or off: its strip shows or hides
        break;
    case ParamRole::mc202Mix:
        updateTrackMix();
        break;
    case ParamRole::partialsParam:
        pushPartials();
        updateTrackMix();   // switched on or off: its strip shows or hides
        break;
    case ParamRole::partialsMix:
        updateTrackMix();
        break;
    case ParamRole::tascamParam:
        pushTascam();
        break;
    case ParamRole::outputRoute:
        pushOutputs();
        if (param.id().size() > 6 && param.id().compare(param.id().size() - 6, 6, ".group") == 0)
            updateTrackMix();   // a track into or out of a group: the solos count the group in
        break;
    case ParamRole::droneMix:
        updateTrackMix();   // a 303's, a rack's or a chip's fader, pan, cut or solo: its strip, and every solo with it
        break;
    case ParamRole::chipType: {
        // the knobs take the chip's ranges (their values are the session's, or the screen's
        // defaults, set after the type)
        const chip::Type type = static_cast<chip::Type>(param.intValue());
        engine.chips().setType(index, type);
        const std::vector<chip::ParamSpec>& specs = chip::params(type);
        for (int k = 0; k < chip::maxParams; ++k)
            if (Parameter* knob = params.find("chip." + std::to_string(index + 1) + ".p" + std::to_string(k))) {
                if (k < static_cast<int>(specs.size())) knob->setRange(static_cast<float>(specs[static_cast<std::size_t>(k)].min),
                                                                       static_cast<float>(specs[static_cast<std::size_t>(k)].max));
                knob->setSection(k < static_cast<int>(specs.size()) ? specs[static_cast<std::size_t>(k)].group : "");
                engine.chips().setParam(index, k, knob->intValue());
            }
        break;
    }
    case ParamRole::chipParam:
        engine.chips().setParam(index / chip::maxParams, index % chip::maxParams, param.intValue());
        break;
    default:
        break;
    }
}

void App::registerMixerParameters(int tracks)
{
    std::vector<std::string> typeNames;
    for (int type = 0; type < fx::typeCount; ++type)
        typeNames.push_back(fx::typeInfo(type).name);
    auto inserts = [&](const std::string& owner, int firstSlot) {
        for (int i = 0; i < ChannelMixer::insertCount; ++i) {
            const std::string p = owner + ".fx" + std::to_string(i + 1);
            const int slot = firstSlot + i;
            Parameter& type = params.add(p + ".type", "FX", ParamKind::option, 0, static_cast<float>(fx::typeCount - 1), 1, 0,
                                         ParamRole::fxType, slot, typeNames);
            cellRack.addSlot(slot, p, &type);   // its effect's cell, whose values are its own
            externals.addSlot(slot, p, &type);
        }
    };
    // the pool's tracks, then the 303s'
    std::vector<int> mixerTracks;
    for (int t = 0; t < tracks && t < Sequencer::poolSize; ++t)
        mixerTracks.push_back(t);
    for (int v = 0; v < ChannelMixer::tb303Tracks; ++v)
        mixerTracks.push_back(ChannelMixer::tb303Track(v));
    for (int r = 0; r < ChannelMixer::loopTracks; ++r) {   // the looper's racks: a strip each, as a track has
        mixerTracks.push_back(ChannelMixer::loopTrack(r));
        const std::string p = mixerTrackOwner(ChannelMixer::loopTrack(r));
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::loopMix, r);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::loopMix, r);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::loopMix, r);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::loopMix, r);
    }
    for (int c = 0; c < ChannelMixer::inputStrips; ++c) {   // the audio inputs, then the twonk mixer's: a strip per channel or linked pair
        mixerTracks.push_back(ChannelMixer::inputTrack(c));
        const std::string p = mixerTrackOwner(ChannelMixer::inputTrack(c));
        // OFF to start: the codec's input and output are one device, and a cable from one to the
        // other would feed back the moment the app started
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, -60, ParamRole::inputTrackMix, c);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::inputTrackMix, c);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::inputTrackMix, c);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::inputTrackMix, c);
    }
    // each track's SWING (kept apart from the per-track layout, which TrackParams.hpp fixes)
    for (int i = 0; i < static_cast<int>(sequencer.tracks().size()); ++i)
        params.add("track." + std::to_string(i) + ".swing", "Swing", ParamKind::integer, 50, 75, 1, 50, ParamRole::trackSwing, i);
    // and its GROOVE; each track starts with its own unevenness
    {
        std::vector<std::string> presets, loops(groove::loopNames, groove::loopNames + groove::loopCount);
        for (int p = 0; p < groove::presetCount(); ++p) presets.emplace_back(groove::presetName(p));
        for (int i = 0; i < static_cast<int>(sequencer.tracks().size()); ++i)
            for (int f = 0; f < groove::fieldCount; ++f) {
                const groove::FieldInfo& g = groove::info(f);
                const bool option = f == groove::preset || f == groove::loop;
                const ParamKind kind = option ? ParamKind::option : f == groove::makeup ? ParamKind::boolean : f == groove::seed ? ParamKind::integer : ParamKind::real;
                params.add("track." + std::to_string(i) + ".groove." + g.key, g.label, kind, g.min, g.max, g.step, f == groove::seed ? static_cast<float>(i) : g.def,
                           ParamRole::trackGroove, i * groove::fieldCount + f,
                           f == groove::preset ? presets : f == groove::loop ? loops : std::vector<std::string>{});
            }
    }
    // where audio leaves: the master's two pairs, every strip's and bus's output, and the
    // US-16x08's hardware - its strips (on the input strips), its master and its line outs' routes
    {
        const std::vector<std::string> pairs = {"1/2", "3/4", "5/6", "7/8"};
        params.add("out.main", "Main Out", ParamKind::option, 0, 3, 1, 0, ParamRole::outputRoute, 0, pairs);
        // the US-16x08's PHONES are outputs 1/2, in the hardware: with MAIN elsewhere, the master
        // can go there as well so the headphones hear it
        params.add("out.phonesmaster", "Master On Phones", ParamKind::boolean, 0, 1, 1, 1, ParamRole::outputRoute, 1);
        {   // the master on a pair of the twonk mixer's channels as well
            std::vector<std::string> mxr = {"OFF"};
            for (int k = 0; k < ChannelMixer::mxrOutputs / 2; ++k) mxr.emplace_back(ChannelMixer::outName(ChannelMixer::mxrPairCode + k));
            params.add("out.mixermaster", "Master On Mixer", ParamKind::option, 0, static_cast<float>(mxr.size() - 1), 1, 0, ParamRole::outputRoute, 2, mxr);
        }
        for (int k = 0; k < ChannelMixer::maxOutputs / 2; ++k) {   // the output strips: a pair each
            const std::string q = "out." + std::to_string(k + 1);
            params.add(q + ".level", "Output Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::outputRoute, 10 + k);
            params.add(q + ".mute", "Output Cut", ParamKind::boolean, 0, 1, 1, 0, ParamRole::outputRoute, 20 + k);
        }
        std::vector<std::string> outs;
        for (int k = 0; k < ChannelMixer::outCodes; ++k) outs.emplace_back(ChannelMixer::outName(k));
        for (int t = 0; t < ChannelMixer::trackCount; ++t)
            params.add(mixerTrackOwner(t) + ".out", "Output", ParamKind::option, 0, static_cast<float>(ChannelMixer::outCodes - 1), 1, 0,
                       ParamRole::outputRoute, t, outs);
        // the group each strip is summed into (NONE: its own output)
        std::vector<std::string> groups = {"NONE"};
        for (int g = 0; g < ChannelMixer::groupTracks; ++g) groups.push_back("GROUP " + std::to_string(g + 1));
        for (int t = 0; t < ChannelMixer::trackCount; ++t)
            if (!ChannelMixer::isGroupTrack(t))
                params.add(mixerTrackOwner(t) + ".group", "Group", ParamKind::option, 0, static_cast<float>(ChannelMixer::groupTracks), 1, 0,
                           ParamRole::outputRoute, t, groups);
        for (int b = 0; b < ChannelMixer::busCount; ++b)
            params.add(std::string("bus.") + static_cast<char>('a' + b) + ".out", "Output", ParamKind::option, 0,
                       static_cast<float>(ChannelMixer::outCodes - 1), 1, 0, ParamRole::outputRoute, ChannelMixer::trackCount + b, outs);
        for (int c = 0; c < Tascam::channels; ++c)
            for (int f = 0; f < Tascam::fieldCount; ++f) {
                const Tascam::Field field = static_cast<Tascam::Field>(f);
                const Tascam::Range r = Tascam::range(field);
                params.add("in." + std::to_string(c + 1) + ".hw." + Tascam::fieldKey(field), Tascam::fieldName(field), ParamKind::integer,
                           static_cast<float>(r.min), static_cast<float>(r.max), 1, static_cast<float>(r.def), ParamRole::tascamParam,
                           c * Tascam::fieldCount + f);
            }
        // the hardware mix's levels in dB, as the mixer's faders (-60: off), into its steps
        for (int c = 0; c < Tascam::channels; ++c)
            params.add("in." + std::to_string(c + 1) + ".mon", "Monitor Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::tascamParam, 3000 + c);
        for (int c = 0; c < Tascam::channels; ++c)   // the monitor mixer's SOLO (the core's: the unit has none)
            params.add("in." + std::to_string(c + 1) + ".monsolo", "Monitor Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tascamParam, 3200 + c);
        params.add("tascam.mon", "Monitor Mix Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::tascamParam, 3100);
        static constexpr const char* masterKeys[Tascam::masterCount] = {"master", "mastermute", "bypass", "bussout"};
        for (int m = 0; m < Tascam::masterCount; ++m) {
            const Tascam::Range r = Tascam::masterRange(static_cast<Tascam::Master>(m));
            params.add(std::string("tascam.") + masterKeys[m], Tascam::masterName(static_cast<Tascam::Master>(m)), ParamKind::integer,
                       static_cast<float>(r.min), static_cast<float>(r.max), 1, static_cast<float>(r.def), ParamRole::tascamParam, 1000 + m);
        }
        std::vector<std::string> routes;
        for (int k = 0; k < Tascam::routeCount; ++k) routes.emplace_back(Tascam::routeName(k));
        for (int o = 0; o < Tascam::outputs; ++o)   // each line out: the core's channel of the same number
            params.add("tascam.route." + std::to_string(o + 1), "Line Out " + std::to_string(o + 1), ParamKind::option, 0,
                       static_cast<float>(Tascam::routeCount - 1), 1, static_cast<float>(o + 2), ParamRole::tascamParam, 2000 + o, routes);
    }
    // the ACID page's synths that come and go: a strip each, whether it is there, its power, its panel
    const auto addSynth = [this, &mixerTracks](int kind, int index, int count, const auto& specOf) {
        mixerTracks.push_back(ChannelMixer::synthTrack(kind, index));
        const std::string p = synths::owner(kind, index);
        const int which = kind * synths::each + index;
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::synthMix, which);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::synthMix, which);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::synthMix, which);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::synthMix, which);
        params.add(p + ".here", "Here", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, which);
        params.add(p + ".on", "Power", ParamKind::boolean, 0, 1, 1, 0, ParamRole::synthParam, which);
        for (int c = 0; c < count; ++c) {
            const auto& sp = specOf(c);
            if (sp.positions > 0)
                params.add(p + "." + sp.key, sp.name, ParamKind::integer, 0, static_cast<float>(sp.positions - 1), 1, sp.def, ParamRole::synthParam, which);
            else
                params.add(p + "." + sp.key, sp.name, ParamKind::real, 0, 1, 0.005f, sp.def, ParamRole::synthParam, which);
        }
    };
    for (int i = 0; i < synths::each; ++i) {
        addSynth(synths::proOne, i, ProOne::controlCount, [](int c) -> const ProOne::Spec& { return ProOne::spec(c); });
        addSynth(synths::wasp, i, Wasp::controlCount, [](int c) -> const Wasp::Spec& { return Wasp::spec(c); });
        addSynth(synths::pif, i, Pif::controlCount, [](int c) -> const Pif::Spec& { return Pif::spec(c); });
        addSynth(synths::laika, i, Laika::controlCount, [](int c) -> const Laika::Spec& { return Laika::spec(c); });
        addSynth(synths::lama, i, Lama::controlCount, [](int c) -> const Lama::Spec& { return Lama::spec(c); });
        addSynth(synths::vcs3, i, Vcs3::controlCount, [](int c) -> const Vcs3::Spec& { return Vcs3::spec(c); });
        addSynth(synths::mangler, i, Mangler::controlCount, [](int c) -> const Mangler::Spec& { return Mangler::spec(c); });
        addSynth(synths::avr, i, Avr::controlCount, [](int c) -> const Avr::Spec& { return Avr::spec(c); });
        // the Pro-One's memory: the sequencer's 40 notes (-1 a rest) and its two banks' lengths, as the factory left them
        const std::string p = synths::owner(synths::proOne, i);
        const auto role = ParamRole::synthParam;
        const int which = synths::proOne * synths::each + i;
        std::array<int, ProOne::memorySize> notes{};
        int l1 = 0, l2 = 0;
        engine.proOne(i).memory(notes, l1, l2);
        params.add(p + ".seq1", "Seq 1 Length", ParamKind::integer, 0, ProOne::memorySize, 1, static_cast<float>(l1), role, which);
        params.add(p + ".seq2", "Seq 2 Length", ParamKind::integer, 0, ProOne::memorySize, 1, static_cast<float>(l2), role, which);
        for (int k = 0; k < ProOne::memorySize; ++k)
            params.add(p + ".mem" + std::to_string(k + 1), "Seq Note " + std::to_string(k + 1), ParamKind::integer, -1, 127, 1,
                       static_cast<float>(notes[static_cast<std::size_t>(k)]), role, which);
    }
    {   // PARTIALS: a strip and its controls
        mixerTracks.push_back(ChannelMixer::partialsTrack());
        const std::string p = mixerTrackOwner(ChannelMixer::partialsTrack());
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::partialsMix, 0);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::partialsMix, 0);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::partialsMix, 0);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::partialsMix, 0);
        params.add(p + ".on", "Power", ParamKind::boolean, 0, 1, 1, 0, ParamRole::partialsParam, 0);
        for (int k = 0; k < Additive::knobCount; ++k)
            params.add(p + "." + Additive::spec(k).key, Additive::spec(k).name, ParamKind::real, 0, 1, 0.005f, Additive::spec(k).def, ParamRole::partialsParam, 0);
        params.add(p + ".source", "Levels From", ParamKind::option, 0, 1, 1, 0, ParamRole::partialsParam, 0, {"VIDEO", "THERMAL"});
    }
    {   // the SLICER's strip
        const int t = ChannelMixer::slicerTrack();
        mixerTracks.push_back(t);
        const std::string p = mixerTrackOwner(t);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 400);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 400);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 400);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 400);
    }
    {   // the MC-202: a strip, the panel's controls, CH-2's MIDI OUT
        mixerTracks.push_back(ChannelMixer::mc202Track());
        const std::string p = mixerTrackOwner(ChannelMixer::mc202Track());
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::mc202Mix, 0);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::mc202Mix, 0);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::mc202Mix, 0);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::mc202Mix, 0);
        const auto role = ParamRole::mc202Param;
        params.add(p + ".here", "Here", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, 0);
        params.add(p + ".on", "Power", ParamKind::boolean, 0, 1, 1, 0, role, 0);
        for (int c = 0; c < Mc202::controlCount; ++c) {
            const Mc202::Spec& sp = Mc202::spec(c);
            if (sp.positions > 0)
                params.add(p + "." + sp.key, sp.name, ParamKind::integer, 0, static_cast<float>(sp.positions - 1), 1, sp.def, role, 0);
            else
                params.add(p + "." + sp.key, sp.name, ParamKind::real, 0, 1, 0.005f, sp.def, role, 0);
        }
        std::vector<std::string> destinations;
        for (int d = 0; d < MidiHub::allDestinations; ++d) destinations.emplace_back(MidiHub::destinationName(d));
        params.add(p + ".midi.dest", "CH-2 MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::allDestinations - 1), 1, 0,
                   ParamRole::none, 0, destinations);
        params.add(p + ".midi.channel", "CH-2 MIDI Ch", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, 0);
    }
    for (int i = 0; i < ChannelMixer::droneTracks; ++i) {   // the drones: a strip each
        mixerTracks.push_back(ChannelMixer::droneTrack(i));
        const std::string p = mixerTrackOwner(ChannelMixer::droneTrack(i));
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, i);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, i);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, i);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, i);
        if (i >= Engine::droneCount) {   // past the grain drone: the SWARM synth, its panel as parameters
            const std::string q = "drone." + std::to_string(i + 1);
            const auto role = ParamRole::droneParam;
            const Swarmatron fresh;
            params.add(q + ".on", "Power", ParamKind::boolean, 0, 1, 1, 0, role, i);
            for (int k = 0; k < Swarmatron::knobCount; ++k)
                params.add(q + ".v." + Swarmatron::knobKey(k), Swarmatron::knobName(k), ParamKind::real, 0, 1, 0.005f, fresh.knob(k), role, i);
            for (int v = 0; v < Swarmatron::voiceCount; ++v) {
                params.add(q + ".voice" + std::to_string(v + 1), "Voice " + std::to_string(v + 1), ParamKind::boolean, 0, 1, 1, 1, role, i);
                params.add(q + ".trim" + std::to_string(v + 1), "Trim " + std::to_string(v + 1), ParamKind::real, -1, 1, 0.01f,
                           fresh.trim[static_cast<std::size_t>(v)].load(), role, i);
            }
            params.add(q + ".track", "Track", ParamKind::boolean, 0, 1, 1, 1, role, i);
            params.add(q + ".cross", "X", ParamKind::boolean, 0, 1, 1, 0, role, i);
            params.add(q + ".triga", "Trigger A", ParamKind::boolean, 0, 1, 1, 1, role, i);
            params.add(q + ".trigb", "Trigger B", ParamKind::boolean, 0, 1, 1, 0, role, i);
            params.add(q + ".wave", "Wave", ParamKind::option, 0, 1, 1, 0, role, i, std::vector<std::string>{"SAW", "SINE"});
            params.add(q + ".pitch", "Pitch Ribbon", ParamKind::real, 0, 1, 0.001f, 0.3f, role, i);
            params.add(q + ".swarm", "Swarm Ribbon", ParamKind::real, 0, 1, 0.001f, 0.0f, role, i);
            continue;
        }
        // the synth itself
        std::vector<std::string> modes, scans, windowNames, quants, chordNames, divs, frames, sources;
        for (int k = 0; k < Drone::modeCount; ++k) modes.emplace_back(Drone::modeName(k));
        for (int k = 0; k < Drone::scanModeCount; ++k) scans.emplace_back(Drone::scanModeName(k));
        for (int k = 0; k < Drone::windowCount; ++k) windowNames.emplace_back(Drone::windowName(k));
        for (int k = 0; k < Drone::quantizeCount; ++k) quants.emplace_back(Drone::quantizeName(k));
        for (int k = 0; k < Drone::chordCount; ++k) chordNames.emplace_back(Drone::chordName(k));
        divs = {"8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4"};
        for (int k = 0; k < Drone::frameSizes; ++k) frames.push_back(std::to_string(Drone::frameSize(k)));
        sources.emplace_back("NONE");
        for (int k = 0; k < Drone::builtinCount; ++k) sources.push_back(std::string("TABLE ") + Drone::builtinName(k));
        for (int r = 0; r < Looper::maxRacks; ++r)
            for (int l = 0; l < 16; ++l) sources.push_back("RACK " + std::to_string(r + 1) + " LOOP " + std::to_string(l + 1));
        sources.emplace_back("LIVE INPUT");   // the last: the input as it comes
        const std::string q = "drone." + std::to_string(i + 1);
        const auto role = ParamRole::droneParam;
        params.add(q + ".on", "On", ParamKind::boolean, 0, 1, 1, 0, role, i);
        params.add(q + ".mode", "Mode", ParamKind::option, 0, Drone::modeCount - 1, 1, 0, role, i, modes);
        params.add(q + ".src", "Source", ParamKind::option, 0, static_cast<float>(sources.size() - 1), 1, 1, role, i, sources);   // a table, to start
        params.add(q + ".frame", "Frame", ParamKind::option, 0, Drone::frameSizes - 1, 1, 3, role, i, frames);                   // 2048
        params.add(q + ".scanmode", "Scan", ParamKind::option, 0, Drone::scanModeCount - 1, 1, 0, role, i, scans);
        params.add(q + ".window", "Window", ParamKind::option, 0, Drone::windowCount - 1, 1, 0, role, i, windowNames);
        params.add(q + ".quantize", "Quantize", ParamKind::option, 0, Drone::quantizeCount - 1, 1, 0, role, i, quants);
        params.add(q + ".chord", "Chord", ParamKind::option, 0, Drone::chordCount - 1, 1, 2, role, i, chordNames);   // fifths
        params.add(q + ".voices", "Voices", ParamKind::integer, 1, 4, 1, 2, role, i);
        params.add(q + ".sync", "Sync", ParamKind::boolean, 0, 1, 1, 0, role, i);
        params.add(q + ".div", "Scan Length", ParamKind::option, 0, 5, 1, 1, role, i, divs);
        params.add(q + ".keys", "Keys", ParamKind::boolean, 0, 1, 1, 0, role, i);
        const Drone fresh;   // its values as they start
        for (int k = 0; k < Drone::valueCount; ++k) {
            std::string key = Drone::valueName(k);
            for (char& ch : key) ch = ch == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            params.add(q + ".v." + key, Drone::valueName(k), ParamKind::real, 0, 1, 0.005f, fresh.valueOf(k), role, i);
        }
    }
    for (int s = 0; s < ChannelMixer::chipTracks; ++s) {   // the CHIP slots: the chip, its knobs, and a strip
        mixerTracks.push_back(ChannelMixer::chipTrack(s));
        const std::string p = mixerTrackOwner(ChannelMixer::chipTrack(s));
        std::vector<std::string> types;
        for (int t = 0; t < static_cast<int>(chip::Type::count); ++t) types.push_back(chip::typeName(static_cast<chip::Type>(t)));
        params.add(p + ".type", "Chip", ParamKind::option, 0, static_cast<float>(types.size() - 1), 1, 0, ParamRole::chipType, s, types);
        for (int k = 0; k < chip::maxParams; ++k)   // ranges wide until the chip is known, so a session's values come in whole
            params.add(p + ".p" + std::to_string(k), "Chip " + std::to_string(s + 1) + " knob " + std::to_string(k + 1), ParamKind::real,
                       -128, 4095, 1, 0, ParamRole::chipParam, s * chip::maxParams + k);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::chipMix, s);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::chipMix, s);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::chipMix, s);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::chipMix, s);
    }
    {   // the strip's GAME: a strip once it is played, and its sounds' controls (the CHIP page's GAME SFX)
        const int t = ChannelMixer::gameTrack();
        mixerTracks.push_back(t);
        const std::string p = mixerTrackOwner(t);
        params.add(p + ".on", "Played", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 200);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 200);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 200);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 200);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 200);
        for (int s = 0; s < arcade::soundCount; ++s) {
            const auto sound = static_cast<arcade::Sound>(s);
            for (int c = 0; c < arcade::controlCount; ++c)
                params.add(std::string("sfx.") + arcade::soundKey(sound) + "." + arcade::controlKey(c),
                           std::string(arcade::soundName(sound)) + " " + arcade::controlName(c), ParamKind::real, 0, 1, 0.005f,
                           arcade::defaults(sound)[static_cast<std::size_t>(c)], ParamRole::none, s * arcade::controlCount + c);
        }
    }
    for (int i = 0; i < synths::each; ++i) {   // the POLY page's synths: which, and a strip; the values are its cell's
        mixerTracks.push_back(ChannelMixer::synthTrack(synths::poly, i));
        const std::string p = mixerTrackOwner(ChannelMixer::synthTrack(synths::poly, i));
        const std::vector<std::string> synths = CellRack::polyNames();
        Parameter& synth = params.add(p + ".synth", "Synth", ParamKind::option, 0, static_cast<float>(synths.size() - 1), 1, 0, ParamRole::droneMix, 201 + i, synths);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 201 + i);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 201 + i);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 201 + i);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 201 + i);
        cellRack.addPoly(i, p, &synth);
    }
    for (int m = 0; m < drm::machines; ++m) {   // the drum machines: whether each is there, and a strip for each of its outputs
        const std::string p = drm::list[m].id;
        cellRack.addMachine(m, p, &params.add(p + ".here", "Here", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, m));
        for (int o = 0; o < drm::outsOf(m); ++o) {
            const int t = ChannelMixer::machineTrack(m, o);
            mixerTracks.push_back(t);
            const std::string q = mixerTrackOwner(t);
            params.add(q + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 300 + t);
        }
    }
    {   // the 99€ page's rack: whether it is there, the strips it hears, its notes out, and a strip for each output
        const std::string p = e99::prefix;
        std::vector<std::string> names{"OFF"}, dests;
        for (int t = 0; t < ChannelMixer::trackCount; ++t) names.push_back(ChannelMixer::trackName(t));
        for (int d = 0; d < MidiHub::allDestinations; ++d) dests.emplace_back(MidiHub::destinationName(d));
        std::array<Parameter*, e99::ins> feeds{};
        for (int i = 0; i < e99::ins; ++i)
            feeds[static_cast<std::size_t>(i)] = &params.add(p + ".in." + e99::inLetter(i) + ".sc.track", std::string("99€ In ") + static_cast<char>('A' + i), ParamKind::option, 0,
                                                             static_cast<float>(ChannelMixer::trackCount), 1, 0, ParamRole::none, i, names);
        cellRack.addRack(p, &params.add(p + ".here", "99€ Rack", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, 0), feeds);
        params.add(p + ".midi.dest", "99€ MIDI Out", ParamKind::option, 0, MidiHub::allDestinations - 1, 1, 0, ParamRole::none, 0, dests);
        params.add(p + ".midi.channel", "99€ MIDI Channel", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, 0);
        for (int o = 0; o < e99::outs; ++o) {
            const int t = ChannelMixer::rackTrack(o);
            mixerTracks.push_back(t);
            const std::string q = mixerTrackOwner(t);
            params.add(q + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 300 + t);
            params.add(q + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 300 + t);
        }
    }
    for (int g = 0; g < ChannelMixer::groupTracks; ++g) {   // the groups: a strip each, FOLD hiding their tracks' strips
        const int t = ChannelMixer::groupTrack(g);
        mixerTracks.push_back(t);
        const std::string p = mixerTrackOwner(t);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::droneMix, 100 + g);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::droneMix, 100 + g);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 100 + g);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 100 + g);
        params.add(p + ".fold", "Fold", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, g);
        params.add(p + ".colour", "Colour", ParamKind::integer, 0, 11, 1, static_cast<float>(g), ParamRole::none, g);
    }
    for (int t : mixerTracks) {
        const std::string p = mixerTrackOwner(t);
        inserts(p, ChannelMixer::trackSlot(t, 0));
        for (int b = 0; b < ChannelMixer::busCount; ++b)
            params.add(p + ".send." + static_cast<char>('a' + b), "Send", ParamKind::real, 0, 1, 0.02f, 0,
                       ParamRole::trackSend, t * ChannelMixer::busCount + b);
        for (int b = 0; b < ChannelMixer::busCount; ++b)   // each send PRE (before the fader) or POST
            params.add(p + ".pre." + static_cast<char>('a' + b), "Send Pre", ParamKind::boolean, 0, 1, 1, 0, ParamRole::outputRoute, t);
        // the strip's input: trim and phase, before its inserts
        params.add(p + ".trim", "In Trim", ParamKind::real, -20, 20, 0.5f, 0, ParamRole::trackTrim, t);
        params.add(p + ".phase", "Phase", ParamKind::boolean, 0, 1, 1, 0, ParamRole::trackTrim, t);
    }
    // a channel strip: an EQ (on, flat) and a compressor (off) after the inserts
    auto strip = [&](const std::string& owner, int stripOwner, bool eqOn) {
        const char* stages[2] = {"eq", "comp"};
        for (int stage = 0; stage < 2; ++stage) {
            const int slot = ChannelMixer::stripSlot(stripOwner, stage);
            const std::string p = owner + "." + stages[stage];
            params.add(p + ".on", stage == 0 ? "EQ" : "Comp", ParamKind::boolean, 0, 1, 1, stage == 0 && eqOn ? 1.0f : 0.0f,
                       ParamRole::fxEnable, slot);
            const fx::TypeInfo& info = fx::typeInfo(ChannelMixer::stripType(slot));
            for (int v = 0; v < fx::paramsPerSlot; ++v)
                params.add(p + ".p" + std::to_string(v + 1), info.params[static_cast<std::size_t>(v)].label, ParamKind::real, 0, 1, 0.02f,
                           info.params[static_cast<std::size_t>(v)].def, ParamRole::fxParam, slot * fx::paramsPerSlot + v);
        }
    };
    for (int b = 0; b < ChannelMixer::busCount; ++b) {
        const std::string p = std::string("bus.") + static_cast<char>('a' + b);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::busLevel, b);
        inserts(p, ChannelMixer::busSlot(b, 0));
        strip(p, b, true);
    }
    inserts("master", ChannelMixer::masterSlot(0));
    strip("master", ChannelMixer::busCount, true);
    // every track's strip: off, both stages, so it costs nothing until switched on
    for (int t : mixerTracks)
        strip(mixerTrackOwner(t), ChannelMixer::trackStripOwner(t), false);
    inserts("input", ChannelMixer::inputSlot(0));
    // The input's fader starts at OFF: the codec's input and output are one device here, and
    // a cable from one to the other would otherwise feed back the moment the app started.
    params.add("input.level", "Level", ParamKind::real, -60, 6, 0.5f, -60, ParamRole::inputMix, 0);
    params.add("input.pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::inputMix, 1);
    params.add("input.mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::inputMix, 2);
    for (int b = 0; b < ChannelMixer::busCount; ++b)
        params.add(std::string("input.send.") + static_cast<char>('a' + b), "Send", ParamKind::real, 0, 1, 0.02f, 0,
                   ParamRole::inputSend, b);
    params.add("master.level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::masterLevel, 0);

    // The MOD page: the core's LFOs and envelopes, and the routes taking them to the effects
    {
        std::vector<std::string> shapes, curves, triggers, divisions;
        for (int i = 0; i < ModEngine::shapeCount; ++i) shapes.emplace_back(ModEngine::shapeName(i));
        for (int i = 0; i < ModEngine::curveCount; ++i) curves.emplace_back(ModEngine::curveName(i));
        for (int i = 0; i < ModEngine::triggerCount; ++i) triggers.emplace_back(ModEngine::triggerName(i));
        for (int i = 0; i < ModEngine::divisionCount; ++i) divisions.emplace_back(ModEngine::divisionName(i));
        const auto r = ParamRole::coreMod;
        for (int l = 0; l < ModEngine::lfoCount; ++l) {
            const std::string p = "mod.lfo." + std::to_string(l + 1);
            params.add(p + ".shape", "Shape", ParamKind::option, 0, ModEngine::shapeCount - 1, 1, 0, r, l, shapes);
            params.add(p + ".rate", "Rate", ParamKind::real, 0, 1, 0.002f, 0.3772f, r, l);   // 1 Hz
            params.add(p + ".sync", "Sync", ParamKind::boolean, 0, 1, 1, 0, r, l);
            params.add(p + ".div", "Cycle", ParamKind::option, 0, ModEngine::divisionCount - 1, 1, 9, r, l, divisions);   // 1/4
            params.add(p + ".phase", "Phase", ParamKind::real, 0, 1, 0.01f, 0, r, l);
            params.add(p + ".width", "Width", ParamKind::real, 0, 1, 0.01f, 0.5f, r, l);
            params.add(p + ".uni", "Unipolar", ParamKind::boolean, 0, 1, 1, 0, r, l);
            params.add(p + ".retrig", "Retrig", ParamKind::boolean, 0, 1, 1, 1, r, l);
        }
        const float levels[ModEngine::maxStages] = {1.0f, 0.6f, 0.6f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        const float times[ModEngine::maxStages] = {0.25f, 0.575f, 0.619f, 0.675f, 0.575f, 0.575f, 0.575f, 0.575f};   // 10, 200, 300, 500 ms...
        for (int e = 0; e < ModEngine::envCount; ++e) {
            const std::string p = "mod.env." + std::to_string(e + 1);
            params.add(p + ".stages", "Stages", ParamKind::integer, 1, ModEngine::maxStages, 1, 4, r, e);
            params.add(p + ".trigger", "Starts", ParamKind::option, 0, ModEngine::triggerCount - 1, 1, ModEngine::bar, r, e, triggers);
            params.add(p + ".loop", "Loop", ParamKind::boolean, 0, 1, 1, 0, r, e);
            params.add(p + ".loopfrom", "Loop From", ParamKind::integer, 1, ModEngine::maxStages, 1, 2, r, e);
            params.add(p + ".sync", "Sync", ParamKind::boolean, 0, 1, 1, 0, r, e);
            for (int s = 0; s < ModEngine::maxStages; ++s) {
                const std::string q = p + ".s" + std::to_string(s + 1);
                params.add(q + ".level", "Level", ParamKind::real, 0, 1, 0.01f, levels[s], r, e);
                params.add(q + ".time", "Time", ParamKind::real, 0, 1, 0.002f, times[s], r, e);
                params.add(q + ".div", "Length", ParamKind::option, 0, ModEngine::divisionCount - 1, 1, 12, r, e, divisions);   // 1/8
                params.add(q + ".bend", "Bend", ParamKind::real, -1, 1, 0.02f, 0, r, e);
                params.add(q + ".curve", "Curve", ParamKind::option, 0, ModEngine::curveCount - 1, 1, 0, r, e, curves);
            }
        }
        const std::vector<std::string> sources = {"OFF", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "ENV 1", "ENV 2", "ENV 3", "ENV 4"};
        for (int k = 0; k < ModEngine::routeCount; ++k) {
            const std::string p = "mod.route." + std::to_string(k + 1);
            params.add(p + ".src", "Source", ParamKind::option, 0, 8, 1, 0, r, k, sources);
            params.add(p + ".slot", "Effect", ParamKind::integer, -1, CellRack::polySlot(CellRack::cellCount) - 1, 1, -1, r, k);   // past the slots: the drones, the POLY page's synths, the drum machines
            params.add(p + ".param", "Value", ParamKind::integer, 0, std::max({fx::paramsPerSlot, static_cast<int>(Drone::valueCount), fx::cellParams}) - 1, 1, 0, r, k);   // a cell: its index
            params.add(p + ".depth", "Depth", ParamKind::real, -1, 1, 0.01f, 0.5f, r, k);
        }
    }

    XyPad::registerParams(params);   // the small screen's X/Y pad: its point (a MOD source) and its settings

    // The two 303s: knobs as 0..1 positions (Tb303 maps them to their units), their place in
    // the mix, and the 16 steps of each pattern, so all of it lives in a session.
    for (int v = 0; v < Engine::tb303Count; ++v) {
        const std::string p = "tb303." + std::to_string(v + 1);
        for (int k = 0; k < Tb303::paramCount; ++k) {
            if (k == Tb303::model) {
                // which 303 it is: PURE, DEVILFISH or MODDEDOUT - the same sequencer, a different
                // engine and panel. The values are the ones sessions saved as 303 (now DEVILFISH,
                // whose mods that panel had) and MO.
                static constexpr int firstModel[4] = {Tb303::pure, Tb303::devilFish, Tb303::moddedOut, Tb303::pure};
                params.add(p + ".model", "Model", ParamKind::option, 0, 2, 1, static_cast<float>(firstModel[v % 4]), ParamRole::tb303Knob,
                           v * Tb303::paramCount + k, {"DEVILFISH", "MODDEDOUT", "PURE"});
                continue;
            }
            const int n = Tb303::positions(k);   // a switch steps between its positions
            params.add(p + "." + Tb303::key(k), Tb303::label(k), ParamKind::real, 0, 1, n > 0 ? 1.0f / static_cast<float>(n - 1) : 0.005f,
                       Tb303::defaultPosition(k), ParamRole::tb303Knob, v * Tb303::paramCount + k);
        }
        // its panel, light or dark
        params.add(p + ".look", "Look", ParamKind::option, 0, 1, 1, static_cast<float>(v % 2), ParamRole::none, v, {"LIGHT", "DARK"});
        // POWER: off is not just muted - the voice is not run at all, to save the CPU
        params.add(p + ".power", "Power", ParamKind::boolean, 0, 1, 1, 1, ParamRole::none, v);
        params.add(p + ".level", "Level", ParamKind::real, -60, 6, 0.5f, 0, ParamRole::tb303Mix, v * 3);
        params.add(p + ".pan", "Pan", ParamKind::real, -1, 1, 0.02f, 0, ParamRole::tb303Mix, v * 3 + 1);
        params.add(p + ".mute", "Mute", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Mix, v * 3 + 2);
        params.add(p + ".solo", "Solo", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Mix, v * 3 + 2);   // its strip's
        for (int s = 0; s < Tb303::steps; ++s) {
            const std::string q = p + ".step." + std::to_string(s + 1);
            const int base = (v * Tb303::steps + s) * 6;
            params.add(q + ".key", "Key", ParamKind::integer, 0, 12, 1, 0, ParamRole::tb303Step, base);
            params.add(q + ".oct", "Octave", ParamKind::integer, -1, 1, 1, 0, ParamRole::tb303Step, base + 1);
            params.add(q + ".accent", "Accent", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Step, base + 2);
            params.add(q + ".slide", "Slide", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Step, base + 3);
            params.add(q + ".gate", "Gate", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Step, base + 4);
            params.add(q + ".tie", "Tie", ParamKind::boolean, 0, 1, 1, 0, ParamRole::tb303Step, base + 5);
        }
        // which of its patterns it plays, the random generator's settings, and its MIDI out
        params.add(p + ".pattern", "Pattern", ParamKind::integer, 0, Tb303Bank::patterns - 1, 1, 0, ParamRole::none, v);
        params.add(p + ".rand.root", "Root", ParamKind::integer, 0, 11, 1, 0, ParamRole::none, v);
        params.add(p + ".rand.scale", "Scale", ParamKind::integer, 0, 4095, 1, 0x5AD, ParamRole::none, v);
        params.add(p + ".rand.oct", "Octaves", ParamKind::integer, 0, 7, 1, 2, ParamRole::none, v);
        params.add(p + ".rand.note", "Note", ParamKind::real, 0, 1, 0.01f, 1.0f, ParamRole::none, v);
        params.add(p + ".rand.gate", "Gate", ParamKind::real, 0, 1, 0.01f, 0.75f, ParamRole::none, v);
        params.add(p + ".rand.slide", "Slide", ParamKind::real, 0, 1, 0.01f, 0.2f, ParamRole::none, v);
        params.add(p + ".rand.accent", "Accent", ParamKind::real, 0, 1, 0.01f, 0.3f, ParamRole::none, v);
        params.add(p + ".rand.seed", "Seed", ParamKind::integer, 1, 9999, 1, 1, ParamRole::none, v);
        std::vector<std::string> destinations;
        for (int d = 0; d < MidiHub::allDestinations; ++d)
            destinations.emplace_back(MidiHub::destinationName(d));
        params.add(p + ".midi.dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::allDestinations - 1), 1, 0,
                   ParamRole::none, v, destinations);
        params.add(p + ".midi.channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, static_cast<float>(v + 1), ParamRole::none, v);
    }

    // Each board voice's MIDI OUT: where the roll on it, and the 1601 when it plays it, send
    // their notes. ODDY is the board itself, as before; anything else takes them to MIDI hardware.
    {
        std::vector<std::string> destinations;
        for (int d = 0; d < MidiHub::allDestinations; ++d)
            destinations.emplace_back(MidiHub::destinationName(d));
        for (int v = 0; v < SynthPlayer::voiceCount; ++v) {
            const std::string p = "synth.v" + std::to_string(v + 1) + ".midi";
            params.add(p + ".dest", "MIDI Out", ParamKind::option, 0, static_cast<float>(MidiHub::allDestinations - 1), 1,
                       static_cast<float>(MidiHub::oddy), ParamRole::none, v, destinations);
            params.add(p + ".channel", "MIDI Ch", ParamKind::integer, 1, 16, 1, static_cast<float>(v + 1), ParamRole::none, v);
        }
    }
}

void App::pushDrones()
{
    for (int i = 0; i < Engine::droneCount; ++i) {
        Drone& d = engine.drone(i);
        const std::string q = "drone." + std::to_string(i + 1);
        const auto get = [&](const std::string& id, float fallback) {
            const Parameter* p = params.find(q + id);
            return p ? p->value() : fallback;
        };
        d.on.store(get(".on", 0) >= 0.5f);
        d.mode.store(static_cast<int>(get(".mode", 0)));
        d.scanMode.store(static_cast<int>(get(".scanmode", 0)));
        d.window.store(static_cast<int>(get(".window", 0)));
        d.quantize.store(static_cast<int>(get(".quantize", 0)));
        d.chord.store(static_cast<int>(get(".chord", 0)));
        d.voices.store(static_cast<int>(get(".voices", 1)));
        d.sync.store(get(".sync", 0) >= 0.5f);
        d.division.store(static_cast<int>(get(".div", 1)));
        d.keys.store(get(".keys", 0) >= 0.5f);
        const Parameter* src = params.find(q + ".src");
        d.live.store(src && src->intValue() == static_cast<int>(src->options().size()) - 1);   // LIVE INPUT
        for (int k = 0; k < Drone::valueCount; ++k) {
            std::string key = Drone::valueName(k);
            for (char& ch : key) ch = ch == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            d.setValue(k, get(".v." + key, d.valueOf(k)));
        }
    }
    // the SWARM synth, the drones' next track
    Swarmatron& s = engine.swarm();
    const std::string q = "drone." + std::to_string(Engine::droneCount + 1);
    const auto get = [&](const std::string& id, float fallback) {
        const Parameter* p = params.find(q + id);
        return p ? p->value() : fallback;
    };
    s.on.store(get(".on", 0) >= 0.5f);
    for (int k = 0; k < Swarmatron::knobCount; ++k) s.setKnob(k, get(std::string(".v.") + Swarmatron::knobKey(k), s.knob(k)));
    for (int v = 0; v < Swarmatron::voiceCount; ++v) {
        s.voiceOn[static_cast<std::size_t>(v)].store(get(".voice" + std::to_string(v + 1), 1) >= 0.5f);
        s.trim[static_cast<std::size_t>(v)].store(get(".trim" + std::to_string(v + 1), 0));
    }
    s.tracking.store(get(".track", 1) >= 0.5f);
    s.cross.store(get(".cross", 0) >= 0.5f);
    s.trigA.store(get(".triga", 1) >= 0.5f);
    s.trigB.store(get(".trigb", 0) >= 0.5f);
    s.sine.store(get(".wave", 0) >= 0.5f);
    s.pitchRibbon.store(get(".pitch", 0.3f));
    s.swarmRibbon.store(get(".swarm", 0.0f));
}

void App::pushProOneMemory(int i)
{
    ProOneCell& synth = engine.proOne(i);
    const std::string q = "proone." + std::to_string(i + 1) + ".";
    // the memory, where the parameters say something else than the synth has (a session
    // loaded) - not while what it recorded is still on its way into them, or being copied
    if (proOneSyncing || synth.memoryVersion() != proOneMemSeen[static_cast<std::size_t>(i)]) return;
    std::array<int, ProOne::memorySize> have{}, want{};
    int l1 = 0, l2 = 0;
    synth.memory(have, l1, l2);
    const Parameter* s1 = params.find(q + "seq1");
    const Parameter* s2 = params.find(q + "seq2");
    int w1 = s1 ? s1->intValue() : l1, w2 = s2 ? s2->intValue() : l2;
    for (int k = 0; k < ProOne::memorySize; ++k) {
        const Parameter* m = params.find(q + "mem" + std::to_string(k + 1));
        want[static_cast<std::size_t>(k)] = m ? m->intValue() : have[static_cast<std::size_t>(k)];
    }
    if (want != have || w1 != l1 || w2 != l2) synth.setMemory(want, w1, w2);
}

void App::pushMc202()
{
    Mc202& m = engine.mc202();
    if (const Parameter* on = params.find("mc202.1.on")) m.on.store(on->boolValue(), std::memory_order_relaxed);
    for (int c = 0; c < Mc202::controlCount; ++c)
        if (const Parameter* v = params.find(std::string("mc202.1.") + Mc202::spec(c).key)) m.set(c, v->value());
}

void App::pushPartials()
{
    Additive& a = engine.partials();
    if (const Parameter* on = params.find("partials.1.on")) {
        if (a.on.load() && !on->boolValue()) a.allNotesOff();
        a.on.store(on->boolValue(), std::memory_order_relaxed);
    }
    for (int k = 0; k < Additive::knobCount; ++k)
        if (const Parameter* v = params.find(std::string("partials.1.") + Additive::spec(k).key)) a.set(k, v->value());
}

void App::pushSynth(int kind, int index)
{
    const std::string q = synths::owner(kind, index) + ".";
    InstrumentCell& cell = engine.synth(kind, index);
    if (const Parameter* on = params.find(q + "on")) {
        if (cell.control(cell::ctlOn) >= 0.5f && !on->boolValue()) cell.allNotesOff();
        cell.control(cell::ctlOn, on->boolValue() ? 1.0f : 0.0f);
    }
    const auto push = [&](auto& synth) {
        using Synth = typename std::decay_t<decltype(synth)>::Synth;
        for (int c = 0; c < Synth::controlCount; ++c)
            if (const Parameter* v = params.find(q + Synth::spec(c).key)) synth.set(c, v->value());
    };
    switch (kind) {
    case synths::proOne:
        push(engine.proOne(index));
        pushProOneMemory(index);
        break;
    case synths::wasp: push(engine.wasp(index)); break;
    case synths::pif: push(engine.pif(index)); break;
    case synths::lama: push(engine.lama(index)); break;
    case synths::vcs3: push(engine.vcs3(index)); break;
    case synths::mangler: push(engine.mangler(index)); break;
    case synths::avr: push(engine.avr(index)); break;
    default: push(engine.laika(index)); break;
    }
}

void App::pushTascam()
{
    // the strips: a linked input pair's first strip drives both its channels
    for (int c = 0; c < Tascam::channels; ++c) {
        int from = c;
        bool stereo = false;
        if (c % 2 == 1 && engine.inputStrip(c - 1, stereo) && stereo) from = c - 1;
        const std::string q = "in." + std::to_string(from + 1) + ".hw.";
        for (int f = 0; f < Tascam::fieldCount; ++f)
            if (const Parameter* v = params.find(q + Tascam::fieldKey(static_cast<Tascam::Field>(f))))
                tascam.set(c, static_cast<Tascam::Field>(f), v->intValue());
        if (const Parameter* mon = params.find("in." + std::to_string(from + 1) + ".mon"))   // its monitor level, in dB
            tascam.set(c, Tascam::fader, Tascam::faderFromDb(mon->value()));
        // a linked pair is stereo in the hardware mix: its pan a balance - left hard left and right
        // hard right in the middle, both moving over as it turns
        if (from != c || (c % 2 == 0 && engine.inputStrip(c, stereo) && stereo)) {
            if (const Parameter* pan = params.find("in." + std::to_string(from + 1) + ".hw.pan")) {
                const int b = pan->intValue();
                tascam.set(c, Tascam::pan, c == from ? std::min(255, 2 * std::max(0, b - 127)) : std::max(0, 255 - 2 * std::max(0, 127 - b)));
            }
        }
    }
    // SOLO: while any input is soloed, the others are muted in the hardware mix
    bool anySolo = false;
    for (int c = 0; c < Tascam::channels; ++c)
        if (const Parameter* s = params.find("in." + std::to_string(c + 1) + ".monsolo")) anySolo = anySolo || s->boolValue();
    if (anySolo)
        for (int c = 0; c < Tascam::channels; ++c) {
            int from = c;
            bool stereo = false;
            if (c % 2 == 1 && engine.inputStrip(c - 1, stereo) && stereo) from = c - 1;
            const Parameter* s = params.find("in." + std::to_string(from + 1) + ".monsolo");
            const Parameter* m = params.find("in." + std::to_string(from + 1) + ".hw.mute");
            tascam.set(c, Tascam::mute, (m && m->boolValue()) || !(s && s->boolValue()) ? 1 : 0);
        }
    static constexpr const char* masterKeys[Tascam::masterCount] = {"master", "mastermute", "bypass", "bussout"};
    for (int m = 0; m < Tascam::masterCount; ++m)
        if (const Parameter* v = params.find(std::string("tascam.") + masterKeys[m])) tascam.setMaster(static_cast<Tascam::Master>(m), v->intValue());
    if (const Parameter* mon = params.find("tascam.mon")) tascam.setMaster(Tascam::masterFader, Tascam::faderFromDb(mon->value()));
    for (int o = 0; o < Tascam::outputs; ++o)
        if (const Parameter* v = params.find("tascam.route." + std::to_string(o + 1))) tascam.setRoute(o, v->intValue());
}

void App::pushOutputs()
{
    const Parameter* main = params.find("out.main");
    const Parameter* phones = params.find("out.phonesmaster");
    engine.setOutputPairs(main ? main->intValue() : 0, phones && phones->boolValue() ? 0 : -1);
    if (const Parameter* mxr = params.find("out.mixermaster")) engine.setMixerMaster(mxr->intValue() - 1);
    for (int k = 0; k < ChannelMixer::maxOutputs / 2; ++k) {   // the output strips' faders and CUT
        const Parameter* level = params.find("out." + std::to_string(k + 1) + ".level");
        const Parameter* mute = params.find("out." + std::to_string(k + 1) + ".mute");
        const float db = level ? level->value() : 0.0f;
        const float g = (mute && mute->boolValue()) || db <= -59.5f ? 0.0f : std::pow(10.0f, db / 20.0f);
        engine.setOutputGain(2 * k, g);
        engine.setOutputGain(2 * k + 1, g);
    }
    for (int t = 0; t < ChannelMixer::trackCount; ++t) {
        const std::string p = mixerTrackOwner(t);
        if (const Parameter* o = params.find(p + ".out")) engine.setTrackOut(t, o->intValue());
        const Parameter* g = params.find(p + ".group");
        engine.setTrackGroup(t, g ? g->intValue() - 1 : -1);
        for (int b = 0; b < ChannelMixer::busCount; ++b)
            if (const Parameter* pre = params.find(p + ".pre." + static_cast<char>('a' + b))) engine.setSendPre(t, b, pre->boolValue());
    }
    for (int b = 0; b < ChannelMixer::busCount; ++b)
        if (const Parameter* o = params.find(std::string("bus.") + static_cast<char>('a' + b) + ".out")) engine.setBusOut(b, o->intValue());
}

void App::proOneMemory()
{
    // what a Pro-One recorded, into its parameters - so a session keeps it
    for (int i = 0; i < synths::each; ++i) {
        ProOneCell& synth = engine.proOne(i);
        const unsigned v = synth.memoryVersion();
        if (v == proOneMemSeen[static_cast<std::size_t>(i)]) continue;
        std::array<int, ProOne::memorySize> notes{};
        int l1 = 0, l2 = 0;
        synth.memory(notes, l1, l2);
        const std::string q = "proone." + std::to_string(i + 1) + ".";
        proOneSyncing = true;
        if (Parameter* s1 = params.find(q + "seq1")) s1->set(static_cast<float>(l1));
        if (Parameter* s2 = params.find(q + "seq2")) s2->set(static_cast<float>(l2));
        for (int k = 0; k < ProOne::memorySize; ++k)
            if (Parameter* m = params.find(q + "mem" + std::to_string(k + 1))) m->set(static_cast<float>(notes[static_cast<std::size_t>(k)]));
        proOneSyncing = false;
        proOneMemSeen[static_cast<std::size_t>(i)] = v;
    }
}

void App::pushCoreMods()
{
    ModEngine& m = engine.mods();
    const auto get = [this](const std::string& id, float fallback) {
        const Parameter* q = params.find(id);
        return q ? q->value() : fallback;
    };
    for (int l = 0; l < ModEngine::lfoCount; ++l) {
        const std::string p = "mod.lfo." + std::to_string(l + 1);
        ModEngine::Lfo& o = m.lfo[static_cast<std::size_t>(l)];
        o.shape.store(static_cast<int>(get(p + ".shape", 0)));
        o.hz.store(0.01f * std::pow(200000.0f, get(p + ".rate", 0.377f)));
        o.sync.store(get(p + ".sync", 0) >= 0.5f);
        o.division.store(static_cast<int>(get(p + ".div", 9)));
        o.phase.store(get(p + ".phase", 0));
        o.width.store(get(p + ".width", 0.5f));
        o.unipolar.store(get(p + ".uni", 0) >= 0.5f);
        o.retrigger.store(get(p + ".retrig", 1) >= 0.5f);
    }
    for (int e = 0; e < ModEngine::envCount; ++e) {
        const std::string p = "mod.env." + std::to_string(e + 1);
        ModEngine::Env& o = m.env[static_cast<std::size_t>(e)];
        o.stages.store(static_cast<int>(get(p + ".stages", 4)));
        o.trigger.store(static_cast<int>(get(p + ".trigger", ModEngine::bar)));
        o.loop.store(get(p + ".loop", 0) >= 0.5f);
        o.loopFrom.store(static_cast<int>(get(p + ".loopfrom", 2)) - 1);
        o.sync.store(get(p + ".sync", 0) >= 0.5f);
        for (int s = 0; s < ModEngine::maxStages; ++s) {
            const std::string q = p + ".s" + std::to_string(s + 1);
            ModEngine::Stage& st = o.stage[static_cast<std::size_t>(s)];
            st.level.store(get(q + ".level", 0));
            st.seconds.store(0.001f * std::pow(10000.0f, get(q + ".time", 0.5f)));
            st.division.store(static_cast<int>(get(q + ".div", 12)));
            st.bendAmount.store(get(q + ".bend", 0));
            st.curve.store(static_cast<int>(get(q + ".curve", 0)));
        }
    }
    for (int k = 0; k < ModEngine::routeCount; ++k) {
        const std::string p = "mod.route." + std::to_string(k + 1);
        ModEngine::Route& o = m.route[static_cast<std::size_t>(k)];
        o.slot.store(static_cast<int>(get(p + ".slot", -1)));
        o.param.store(static_cast<int>(get(p + ".param", 0)));
        o.depth.store(get(p + ".depth", 0));
        o.source.store(static_cast<int>(get(p + ".src", 0)) - 1);   // after the rest, so a route is whole when it goes on
    }
}

void App::registerEvolverParameters()
{
    evolverParamBase = params.count();
    for (int u = 0; u < EvolverLink::unitCount; ++u)
        for (int n = 0; n < evolver::spec::paramCount; ++n) {
            const evolver::spec::Param& info = evolver::spec::params[n];
            params.add("evo." + std::to_string(u + 1) + "." + std::to_string(n), info.name, ParamKind::integer, info.min, info.max, 1,
                       info.def, ParamRole::evolverParam, u * evolver::spec::paramCount + n);
        }
    // each unit's four sequences of sixteen steps: 0 - 100, 101 rst (back to step 1), 102 off (a rest)
    evolverStepBase = params.count();
    for (int u = 0; u < EvolverLink::unitCount; ++u)
        for (int st = 0; st < EvolverLink::steps; ++st)
            params.add("evo." + std::to_string(u + 1) + ".s" + std::to_string(st), "Seq Step", ParamKind::integer, 0, 102, 1, 0,
                       ParamRole::evolverStep, u * EvolverLink::steps + st);
}
