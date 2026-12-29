#include "AppParts.hpp"

/// @file AppControl.cpp
/// @brief What moves them from outside: controllers, pads, the camera, the modulation; and what goes to the C2.

void App::sendOsc()
{
    if (!osc.active())
        return;

    osc.sendFloat("/u_hit", hitEnv);                 // any-track trigger (global flash)
    // the visualizer has eight lanes; every track whose number ends in the same place shares one
    for (int lane = 0; lane < Sequencer::groupSize; ++lane) {
        float env = 0.0f;
        for (std::size_t t = static_cast<std::size_t>(lane); t < trackEnv.size(); t += Sequencer::groupSize)
            env = std::max(env, trackEnv[t]);
        osc.sendFloat("/u_trk" + std::to_string(lane), env);
    }
    osc.sendFloat("/u_bpm", static_cast<float>(transport.tempo()));
    osc.sendFloat("/u_play", transport.isPlaying() ? 1.0f : 0.0f);
}

void App::partialsVideo()
{
    Additive& a = engine.partials();
    const Parameter* on = params.find("partials.1.on");
    const Parameter* fb = params.find("partials.1.feedback");
    const bool sounding = on && on->boolValue();
    const double now = ImGui::GetTime();
    constexpr int n = Additive::videoPartials;

    // to the C2: the first 32 partials' levels, as uniform float u_part[32], -60..0 dB as 0..1
    // like the SPECTRUM - each when it moves, all of them twice a second (a C2 that restarted
    // gets them again)
    if (osc.active()) {
        const bool all = now - partialsSentAt > 0.5;
        for (int k = 0; k < n; ++k) {
            const float lv = sounding ? a.partialShown(k) : 0.0f;
            const float v = lv > 0.001f ? std::clamp(1.0f + 20.0f * std::log10(lv) / 60.0f, 0.0f, 1.0f) : 0.0f;
            float& last = partialsSent[static_cast<std::size_t>(k)];
            if (all || std::fabs(v - last) > 0.004f) {
                osc.sendFloat("/u_part[" + std::to_string(k) + "]", v);
                last = v;
            }
        }
        const float f0 = a.fundamentalShown();   // the colours: a partial's pitch class
        if (f0 > 0.0f && (all || std::fabs(f0 - partialsF0Sent) > 0.5f)) {
            osc.sendFloat("/u_f0", f0);
            partialsF0Sent = f0;
        }
        if (all) partialsSentAt = now;
    }

    // the levels from outside: the thermal camera's picture, or
    const Parameter* source = params.find("partials.1.source");
    const bool thermalSource = source && source->intValue() == 1;
    if (sounding && fb && fb->value() > 0.001f && thermalSource) {
        partialsWantVideo = false;
        partialsThermal();
        return;
    }
    // back from the grabber: each partial's spot on the picture, brightest one 1
    partialsWantVideo = sounding && fb && fb->value() > 0.001f;
    if (!partialsWantVideo) {
        if (partialsOutside) {
            for (int k = 0; k < Additive::maxPartials; ++k) a.setExternal(k, 1.0f);
            partialsOutside = false;
        }
        return;
    }
    if (!grabber.running()) grabber.start();
    const VideoCapture::Status st = grabber.status();
    if (!st.open || st.width <= 0 || st.height <= 0) return;
    const float aspect = video.pictureAspect();   // the C2's picture, however the grabber squeezes it
    std::vector<float> xy(static_cast<std::size_t>(2 * n));
    for (int k = 0; k < n; ++k)
        Additive::videoSpot(k + 1, aspect, 0.0f, xy[static_cast<std::size_t>(2 * k)], xy[static_cast<std::size_t>(2 * k + 1)]);
    grabber.setProbes(xy);
    if (!grabber.probes(partialsProbe, partialsSeen) || partialsProbe.size() != static_cast<std::size_t>(n)) return;
    const float most = *std::max_element(partialsProbe.begin(), partialsProbe.end());
    // the floor: black and the faint spiral (which runs through every spot) read up to ~0.04
    constexpr float black = 0.05f;
    if (most < 0.12f) {   // no dot anywhere (silent, black, no signal): the partials as they are
        if (partialsOutside) for (int k = 0; k < Additive::maxPartials; ++k) a.setExternal(k, 1.0f);
        partialsOutside = false;
        return;
    }
    for (int k = 0; k < n; ++k) {
        float& v = partialsProbe[static_cast<std::size_t>(k)];
        v = std::clamp((v - black) / (most - black), 0.0f, 1.0f);
        a.setExternal(k, v);
    }
    if (!partialsOutside) partialsOnSince = now, partialsLogged = false;
    if (!partialsLogged && now - partialsOnSince > 2.0) {   // for the log: what the picture gives back, once a loop
        partialsLogged = true;
        std::string line;
        for (int k = 0; k < n; ++k) line += " " + std::to_string(static_cast<int>(100.0f * partialsProbe[static_cast<std::size_t>(k)]));
        std::printf("partials: video feedback on, brightest %.2f, partials 1-32 at%s %%\n", static_cast<double>(most), line.c_str());
    }
    partialsOutside = true;   // the partials past the 32nd stay as they are (1)
}

void App::partialsThermal()
{
    Additive& a = engine.partials();
    ThermalPartials::Picture p;
    std::uint64_t seen = thermalSeen;
    const double now = ImGui::GetTime();
    if (!qwiic.picture(p, seen)) {   // no camera: the partials as they are
        if (partialsOutside) for (int k = 0; k < Additive::maxPartials; ++k) a.setExternal(k, 1.0f);
        partialsOutside = false;
        thermalPartials.reset();
        return;
    }
    if (seen != thermalSeen) {
        thermalPartials.picture(p, std::clamp(static_cast<float>(now - thermalAt), 0.0f, 1.0f));
        thermalSeen = seen;
        thermalAt = now;
    }
    thermalPartials.step(std::min(0.1f, ImGui::GetIO().DeltaTime));
    for (int k = 0; k < Additive::maxPartials; ++k) a.setExternal(k, thermalPartials.level(k));   // past the 64th: silent
    partialsOutside = true;
}

void App::pollControls()
{
    for (std::unique_ptr<ControlSource>& control : controls)
        control->poll(params);
    // parameters added since (a CTRLR instance's): taken as applied - they start where they
    // are - and offered as mod sources
    for (std::size_t i = appliedGen.size(); i < static_cast<std::size_t>(params.count()); ++i)
        appliedGen.push_back(params.at(static_cast<int>(i)).generation());
    if (params.count() > modSourcesFrom) {
        modSources.addParams(params, modSourcesFrom);
        modSourcesFrom = params.count();
    }
    // Apply whatever changed since last frame, whoever changed it (UI, MIDI, I2C-HUI). There are thousands: looked
    // through only when one has been set.
    const std::uint64_t now = Parameter::changes();
    if (now == appliedChanges) return;
    appliedChanges = now;
    for (int i = 0; i < params.count(); ++i) {
        Parameter& param = params.at(i);
        const std::uint64_t gen = param.generation();
        if (gen != appliedGen[static_cast<std::size_t>(i)] && !param.retired()) {
            appliedGen[static_cast<std::size_t>(i)] = gen;
            applyParameter(param);
        }
    }
}

void App::registerModSignals()
{
    // what the MOD matrix reads besides the controls: the core's LFOs and envelopes as they
    // move (not their settings, which are destinations), then the clock, audio, sequencer and
    // 303 signals the visualizer reads too
    std::vector<ModMatrix::Endpoint> list;
    for (int i = 0; i < ModEngine::lfoCount; ++i)
        list.push_back({"sig:lfo." + std::to_string(i + 1), "LFO " + std::to_string(i + 1)});
    for (int i = 0; i < ModEngine::envCount; ++i)
        list.push_back({"sig:env." + std::to_string(i + 1), "ENV " + std::to_string(i + 1)});
    auto signals = std::make_shared<std::unordered_map<std::string, int>>();
    for (int i = 0; i < modSources.count(); ++i) {
        const ModSource& s = modSources.at(i);
        if (s.param || !modSources.listed(i)) continue;   // the parameters: settings, not signals; a controller that has gone
        (*signals)[s.key] = i;
        const bool named = s.group == "SEQUENCER" || s.group == "303";   // "TRK 3 HIT", "303-1 NOTE" say what they are
        list.push_back({"sig:" + s.key, named ? s.label : s.group + " " + s.label});
    }
    ModMatrix::setSignals(std::move(list), [this, signals](const std::string& key) -> float {
        const std::string name = key.substr(4);
        const bool lfo = name.rfind("lfo.", 0) == 0;
        if (lfo || name.rfind("env.", 0) == 0) {
            const int n = std::atoi(name.c_str() + 4) - 1;
            if (n < 0 || n >= (lfo ? ModEngine::lfoCount : ModEngine::envCount)) return -1.0f;
            const float v = engine.mods().value(lfo ? n : ModEngine::lfoCount + n);
            if (!lfo) return std::clamp(v, 0.0f, 1.0f);
            const Parameter* uni = params.find("mod.lfo." + std::to_string(n + 1) + ".uni");
            return std::clamp(uni && uni->boolValue() ? v : 0.5f + 0.5f * v, 0.0f, 1.0f);   // -1..1 to 0..1
        }
        const auto it = signals->find(name);
        return it == signals->end() ? -1.0f : modSources.value(it->second);
    });
}

void App::pollPads()
{
    if (pads.read(padsNow, padsVersion)) {   // one came or went: its controls on the lists, or off them
        std::vector<ModSource> list;
        for (const BtPads::Device& d : padsNow) {
            std::string name = d.name;
            for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            for (const BtPads::Control& c : d.controls) list.push_back({c.key, c.label, name, nullptr, true});
        }
        modSources.setControllers(list);
        video.resolveSources();
        registerModSignals();
    }
    std::size_t i = 0;
    for (const BtPads::Device& d : padsNow)
        for (const BtPads::Control& c : d.controls) modSources.setController(i++, c.value);
}

void App::movePad()
{
    xyPad.update(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), transport.tick(),
                 transport.isPlaying(), transport.tempo());   // spring, ball, take
}

void App::runModulation()
{
    if (modMatrix.routes().empty())
        return;
    ModMatrix::ControlInputs in;
    if (modMatrix.usesControls()) {
        controlProbe.want(modMatrix.usesHat());   // keeps the buses a route needs reading, and only those
        const ControlProbe::Snapshot s = controlProbe.snapshot();
        in.neoSlider = s.neoPresent;
        in.neo = static_cast<float>(s.neoValue) / 1023.0f;
        // each input scaled from its usable range (SETTINGS > CONTROL), not the converter's span
        in.joystick = s.adcPresent;
        for (std::size_t c = 0; c < in.ads.size() && c < s.adc.size(); ++c)
            in.ads[c] = adcCalibration.normalize("ads.a" + std::to_string(c), s.adc[c].millivolts / 1000.0, s.adcFullScale);
        in.hat = s.hatPresent;
        for (std::size_t c = 0; c < in.hatIn.size() && c < s.hatVolts.size(); ++c)
            in.hatIn[c] = adcCalibration.normalize("hat.ad" + std::to_string(c), s.hatVolts[c], 5.0);
    }
    ModMatrix::ControlOutputs out;
    modMatrix.evaluate(params, in, out);
    if (out.ledSet[0] || out.ledSet[1] || out.ledSet[2]) {
        const auto byte = [&](int c) {
            return out.ledSet[static_cast<std::size_t>(c)]
                       ? static_cast<unsigned char>(std::lround(out.led[static_cast<std::size_t>(c)] * 255.0f)) : 0;
        };
        controlProbe.setNeoColour(byte(0), byte(1), byte(2));
    }
    for (int c = 0; c < 2; ++c) {
        const std::size_t i = static_cast<std::size_t>(c);
        if (out.dacSet[i] && std::fabs(out.dac[i] - dacSent[i]) > 1.0f / 65536.0f) {
            controlProbe.setDac(c, out.dac[i] * ControlProbe::dacFullScale);
            dacSent[i] = out.dac[i];
        }
    }
}

void App::updateDroneSources()
{
    // what each drone plays: a built-in table, or a loop in a rack (made again when the loop is
    // edited - an edit is a new loop - or the frame size changes)
    const float rate = static_cast<float>(engine.sampleRate() > 0 ? engine.sampleRate() : 48000);
    for (int i = 0; i < Engine::droneCount; ++i) {
        Drone& d = engine.drone(i);
        d.collect(ImGui::GetTime());
        const std::string q = "drone." + std::to_string(i + 1);
        const Parameter* src = params.find(q + ".src");
        const Parameter* frame = params.find(q + ".frame");
        if (!src || !frame) continue;
        const int pick = src->intValue();
        const int frameLen = Drone::frameSize(frame->intValue());
        Looper::LoopPtr loop;
        if (pick > Drone::builtinCount) {
            const int index = pick - Drone::builtinCount - 1, rack = index / 16, slot = index % 16;
            const std::vector<Looper::LoopPtr> list = engine.looper().loops(rack);
            if (engine.looper().rackActive(rack) && slot < static_cast<int>(list.size())) loop = list[static_cast<std::size_t>(slot)];
        }
        DroneWanted& w = droneWanted[static_cast<std::size_t>(i)];
        if (w.pick == pick && w.loop == loop.get() && w.frame == frameLen) continue;
        w.pick = pick, w.loop = loop.get(), w.frame = frameLen;
        if (pick == static_cast<int>(src->options().size()) - 1) d.setSource(nullptr);   // LIVE INPUT: the ring, not a source
        else if (pick >= 1 && pick <= Drone::builtinCount) d.setSource(Drone::builtin(pick - 1, rate));
        else if (loop) d.setSource(Drone::fromLoop(loop, frameLen, rate));
        else d.setSource(nullptr);
    }
}

void App::listenControls()
{
    // the controllers: every device whose IN is enabled and marked CONTROL
    std::vector<std::string> control;
    for (int s = 0; s < MidiHub::maxDevices; ++s)
        if (prefs.get(MidiHub::deviceKey(s, ".in")) == "1" && prefs.get(MidiHub::deviceKey(s, ".control")) == "1")
            control.push_back(prefs.get(MidiHub::deviceKey(s)));
    if (midiControl) midiControl->listen(control);
}

void App::pollEvolvers()
{
    // a value from the unit itself sets the panel and counts as applied, so it is not sent back
    const auto take = [&](int unit, int number, int value) {
        const int index = evolverParamBase + unit * evolver::spec::paramCount + number;
        if (evolverParamBase < 0 || index >= params.count())
            return;
        Parameter& p = params.at(index);
        p.set(static_cast<float>(value));
        appliedGen[static_cast<std::size_t>(index)] = p.generation();
    };
    EvolverLink::Handlers handlers;
    handlers.param = [&](int unit, int number, int value) {
        take(unit, number, value);
        evolverView.showParam(unit, number);
    };
    const auto takeStep = [&](int unit, int step, int value) {
        const int index = evolverStepBase + unit * EvolverLink::steps + step;
        if (evolverStepBase < 0 || step < 0 || step >= EvolverLink::steps || index >= params.count())
            return;
        Parameter& p = params.at(index);
        p.set(static_cast<float>(value));
        appliedGen[static_cast<std::size_t>(index)] = p.generation();
    };
    handlers.step = takeStep;
    handlers.program = [&](int unit, const std::uint8_t* program) {
        for (int n = 0; n < evolver::spec::paramCount; ++n)
            take(unit, n, program[n]);
        for (int st = 0; st < EvolverLink::steps; ++st)
            takeStep(unit, st, program[evolver::spec::paramCount + st]);
    };
    // A Teensy instance starts from the basic program, so it is given the panel's; a real
    // Evolver is asked for its own instead, so plugging one in never overwrites its sound.
    handlers.connected = [&](int unit) {
        if (!EvolverLink::automatic(unit)) {
            evolverLink.requestProgram(unit);
            return;
        }
        std::uint8_t program[EvolverLink::programBytes] = {};
        for (int n = 0; n < evolver::spec::paramCount; ++n)
            program[n] = static_cast<std::uint8_t>(params.at(evolverParamBase + unit * evolver::spec::paramCount + n).intValue());
        for (int st = 0; st < EvolverLink::steps; ++st)
            program[evolver::spec::paramCount + st] = static_cast<std::uint8_t>(params.at(evolverStepBase + unit * EvolverLink::steps + st).intValue());
        evolverLink.sendProgram(unit, program);
    };
    evolverLink.poll(handlers);
}
